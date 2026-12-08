# SPDX-License-Identifier: GPL-3.0-or-later
"""Port a mapping file to another build of game.dll by matching code.

usage: python3 tools/re/port_mappings.py <from-game.dll> <from-mapping.json>
           <to-game.dll> <name> <out.json> [--report report.txt]

Needs capstone (`pip install capstone`, in a venv). Finds functions in both
builds by a linear sweep (call targets, vtable slots, code after padding),
pairs them from anchors that don't depend on addresses, then spreads the
pairs through the code:

- strings: a string only one function uses, in both builds;
- imports: an import only one function calls;
- RTTI: the vtables of the same class, slot by slot, when they have the
  same length;
- callbacks: a function pointer next to a string (the JASS natives: the
  BindNative calls in InitNatives pair 1,291 natives by name);
- propagation: each pair's instructions are aligned (mnemonics), and the
  callees, function pointers and globals at aligned places vote for new
  pairs, until nothing changes.

Each symbol then gets the target's address: functions through the pairs,
call sites and places inside code through the aligned instructions of
their function, globals through the votes. Offsets and constants are
copied, and the report lists every place a struct offset a mapped
function uses changed between the builds (check those by hand). `bytes`
are left out: run signatures.py --write on the result. Everything in the
result needs the checks of docs/reverse-engineering.md ("Methods and
tools") before it's trusted; the report says what to look at first.
"""
import argparse
import bisect
import collections
import difflib
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

try:
    import capstone
except ImportError:  # pragma: no cover
    sys.exit("port_mappings.py needs capstone: pip install capstone (in a venv)")

HEX = re.compile(r"0x[0-9a-f]+")
PADDING = (0xCC, 0x90)


def imports(pe):
    """{iat_slot_va: 'dll!name'}"""
    d = pe.data
    nt = struct.unpack_from("<I", d, 0x3C)[0]
    opt = nt + 24
    imp_rva, imp_size = struct.unpack_from("<II", d, opt + 96 + 1 * 8)
    out = {}
    if not imp_rva:
        return out
    pos = pe.va_to_offset(pe.image_base + imp_rva)
    while True:
        lookup, _, _, name_rva, iat = struct.unpack_from("<IIIII", d, pos)
        if not name_rva:
            break
        dll = pe.cstr(pe.image_base + name_rva).lower()
        table = lookup or iat
        i = 0
        while True:
            entry = pe.u32(pe.image_base + table + 4 * i)
            if not entry:
                break
            if entry & 0x80000000:
                name = "#%d" % (entry & 0xFFFF)
            else:
                name = pe.cstr(pe.image_base + entry + 2)
            out[pe.image_base + iat + 4 * i] = dll + "!" + name
            i += 1
        pos += 20
    return out


def class_list(bin_, vtable):
    """A vtable's classes, itself first: from RTTI, or for a source without
    it from its mapping's "is" list (seeded in main)."""
    return rtti_bases(bin_.pe, vtable) or getattr(bin_, "is_by_va", {}).get(vtable, [])


def rtti_bases(pe, vtable):
    """A class's name and its bases' (all of them, itself first), from the
    RTTI before its vtable; [] without."""
    try:
        col = pe.u32(vtable - 4)
        hier = pe.u32(col + 16)
        count, bases = pe.u32(hier + 8), pe.u32(hier + 12)
        out = []
        for i in range(min(count, 64)):
            td = pe.u32(pe.u32(bases + 4 * i))
            name = pe.cstr(td + 8)
            if name.startswith(".?AV") and name.endswith("@@"):
                out.append(name[4:-2])
        return out
    except Exception:
        return []


def rtti_vtables(pe):
    """{(class, this_offset): vtable_va} for every class with RTTI."""
    out = {}
    rdata = [s for s in pe.sections if s[0] == ".rdata"]
    data = [s for s in pe.sections if s[0] == ".data"]
    if not rdata or not data:
        return out
    # Type descriptors live in .data: ".?AV" names.
    td_by_va = {}
    for off in pe.find_all(b".?AV"):
        va = pe.offset_to_va(off - 8)
        if va is None or pe.section_of_va(va) != ".data":
            continue
        end = pe.data.find(b"\0", off)
        td_by_va[va] = pe.data[off + 4:end - 2].decode("latin-1")
    _, rva_, rsize, rraw, rrawsize = rdata[0]
    blob = pe.data[rraw:rraw + rrawsize]
    # Complete object locators: sig 0, offset, cdOffset, pTypeDescriptor, pClassHierarchy.
    cols = {}
    for i in range(0, len(blob) - 20, 4):
        sig, off, cd, td, ch = struct.unpack_from("<IIIII", blob, i)
        if sig == 0 and td in td_by_va and pe.section_of_va(ch) == ".rdata":
            cols[rva_ + i] = (td_by_va[td], off)
    for i in range(0, len(blob) - 4, 4):
        v = struct.unpack_from("<I", blob, i)[0]
        if v in cols:
            out.setdefault(cols[v], rva_ + i + 4)
    return out


class Binary:
    def __init__(self, path, extra_starts=()):
        self.pe = pe = PE(path)
        self.base = pe.image_base
        text = pe.section(".text")
        self.text_lo, self.text_hi = text[1], text[1] + text[4]
        self.code = pe.data[text[3]:text[3] + text[4]]
        self.imports = imports(pe)
        self.vtables = rtti_vtables(pe)
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.skipdata = False
        self._sweep(extra_starts)

    def in_text(self, va):
        return self.text_lo <= va < self.text_hi

    def in_image(self, va):
        return self.base <= va < self.base + self.pe.size_of_image

    def byte(self, va):
        return self.code[va - self.text_lo]

    def _sweep(self, extra_starts):
        starts = set(self.base + r for r in extra_starts)
        code_refs = set()
        calls_at = {}  # insn va -> target (direct calls)
        refs = []      # (insn va, value): absolute addresses in operands
        icalls = {}    # insn va -> import name
        va = self.text_lo
        code = self.code
        md = self.md
        n = len(code)
        pos = 0
        while pos < n:
            progressed = False
            for addr, size, mnem, ops in md.disasm_lite(code[pos:pos + 0x10000], self.text_lo + pos):
                progressed = True
                pos = addr + size - self.text_lo
                if mnem == "call":
                    if ops.startswith("0x"):
                        t = int(ops, 16)
                        if self.in_text(t):
                            calls_at[addr] = t
                            starts.add(t)
                        continue
                    if "dword ptr [0x" in ops:
                        slot = int(HEX.search(ops).group(0), 16)
                        if slot in self.imports:
                            icalls[addr] = self.imports[slot]
                            continue
                if mnem == "jmp" and "dword ptr [0x" in ops and "[0x" in ops and "*" not in ops:
                    slot = int(HEX.search(ops).group(0), 16)
                    if slot in self.imports:
                        icalls[addr] = self.imports[slot]
                        continue
                for h in HEX.findall(ops):
                    v = int(h, 16)
                    if v >= 0x10000 and self.in_image(v):
                        if mnem.startswith("j") and ops.startswith("0x"):
                            break  # a branch inside the code
                        refs.append((addr, v))
                        if self.in_text(v):
                            code_refs.add(v)
                if pos >= n:
                    break
            if not progressed:
                pos += 1
        # Function pointers in data (vtables, callback tables).
        for name, sva, size, raw, raw_size in self.pe.sections:
            if name in (".rdata", ".data"):
                blob = self.pe.data[raw:raw + raw_size]
                for i in range(0, len(blob) - 3, 4):
                    v = struct.unpack_from("<I", blob, i)[0]
                    if self.in_text(v):
                        code_refs.add(v)
        for v in code_refs:
            if self._after_padding(v):
                starts.add(v)
        # Functions nothing refers to: after a run of padding, and right
        # after a ret when a frame prologue (push ebp; mov ebp, esp) follows.
        for m_ in re.finditer(rb"\xcc\xcc+", code):
            v = self.text_lo + m_.end()
            if v % 16 == 0 and v < self.text_hi:
                starts.add(v)
        # MSVC 6 (1.21b and before) pads with nops instead: a function's last
        # ret or jmp, then nops to the next 16 bytes.
        for m_ in re.finditer(rb"(?:\xc3|\xc2..|\xe9....|\xeb.)\x90+", code, re.S):
            v = self.text_lo + m_.end()
            if v % 16 == 0 and v < self.text_hi:
                starts.add(v)
        for m_ in re.finditer(rb"(?:\xc3|\xc2..)(?=\x55\x8b\xec)", code, re.S):
            starts.add(self.text_lo + m_.end())
        self.starts = sorted(starts)
        self.calls_at = calls_at
        self.icalls = icalls
        self.refs = refs
        # Per function: ordered calls, import calls, refs.
        self.fcalls = collections.defaultdict(list)
        self.fimports = collections.defaultdict(list)
        self.frefs = collections.defaultdict(list)
        for a, t in calls_at.items():
            self.fcalls[self.func_of(a)].append((a, t))
        for a, name in icalls.items():
            self.fimports[self.func_of(a)].append((a, name))
        for a, v in refs:
            self.frefs[self.func_of(a)].append((a, v))
        for d in (self.fcalls, self.fimports, self.frefs):
            for k in d:
                d[k].sort()

    def _after_padding(self, va):
        if va == self.text_lo:
            return True
        if va - 1 < self.text_lo:
            return False
        p = self.byte(va - 1)
        if p in PADDING or p == 0xC3:
            return True
        if va - 3 >= self.text_lo and self.byte(va - 3) == 0xC2:
            return True
        return False

    def func_of(self, va):
        i = bisect.bisect_right(self.starts, va) - 1
        return self.starts[i] if i >= 0 else None

    def func_end(self, start):
        i = bisect.bisect_right(self.starts, start)
        end = self.starts[i] if i < len(self.starts) else self.text_hi
        return min(end, start + 0x20000)

    def func_size(self, start):
        end = self.func_end(start)
        while end > start and self.byte(end - 1) in PADDING:
            end -= 1
        return end - start

    def insns(self, start):
        end = self.func_end(start)
        lo = start - self.text_lo
        return list(self.md.disasm_lite(self.code[lo:end - self.text_lo], start))

    def string_at(self, va):
        if self.in_text(va):
            return None
        s = self.pe.cstr(va, 512)
        if s is None or len(s) < 3:
            return None
        if any(ord(c) < 9 or (13 < ord(c) < 32) or ord(c) > 126 for c in s):
            return None
        return s

    def rets(self, start):
        out = set()
        for a, size, mnem, ops in self.insns(start):
            if mnem == "ret":
                out.add(int(ops, 16) if ops else 0)
        return out


def token(mnem, ops):
    """An instruction's shape, for aligning two builds' code."""
    if not ops:
        return mnem
    kinds = []
    for op in ops.split(", "):
        if "ptr" in op or "[" in op:
            kinds.append("m")
        elif op.startswith("0x") or op.lstrip("-").isdigit():
            kinds.append("i")
        else:
            kinds.append("r")
    return mnem + " " + ",".join(kinds)


class Matcher:
    def __init__(self, a, b, log):
        self.a, self.b, self.log = a, b, log
        self.s2t, self.t2s = {}, {}
        self.data_votes = collections.defaultdict(collections.Counter)
        self.offset_votes = collections.defaultdict(collections.Counter)
        self.offset_values = set()
        self.align_cache = {}

    def pair(self, s, t, why):
        if s in self.s2t or t in self.t2s:
            return False
        if s is None or t is None:
            return False
        sa, sb = self.a.func_size(s), self.b.func_size(t)
        # Sizes say nothing when the name does: another compiler inlines a
        # native's callee (1.22a's 0x17-byte TriggerExecute is 0xd8 on 1.21b).
        if why not in ("callback", "pin") and min(sa, sb) * 4 < max(sa, sb) and max(sa, sb) > 64:
            return False
        self.s2t[s] = t
        self.t2s[t] = s
        return True

    def unique_index(self, binary, key_fn):
        idx = collections.defaultdict(set)
        for f, items in key_fn(binary):
            idx[items].add(f)
        return {k: next(iter(v)) for k, v in idx.items() if len(v) == 1}

    def anchors(self):
        a, b = self.a, self.b

        def strings(bin_):
            for f, refs in bin_.frefs.items():
                for _, v in refs:
                    s = bin_.string_at(v)
                    if s is not None:
                        yield f, s

        def imps(bin_):
            for f, items in bin_.fimports.items():
                for _, name in items:
                    yield f, name

        n = 0
        for kind, fn in (("string", strings), ("import", imps)):
            ua, ub = self.unique_index(a, fn), self.unique_index(b, fn)
            for k, s in ua.items():
                t = ub.get(k)
                if t is not None and self.pair(s, t, kind):
                    n += 1
        self.log("anchors from strings and imports: %d" % n)
        # RTTI vtables, slot by slot.
        n = 0
        for key, vt in a.vtables.items():
            wt = b.vtables.get(key)
            if wt is None:
                continue
            sa = self._slots(a, vt)
            sb = self._slots(b, wt)
            if len(sa) != len(sb):
                continue
            for s, t in zip(sa, sb):
                if self.pair(s, t, "vtable"):
                    n += 1
        self.log("anchors from vtables: %d" % n)
        # Function pointers next to strings (native registrations).
        n = 0
        pa, pb = self._callbacks(a), self._callbacks(b)
        for k, s in pa.items():
            t = pb.get(k)
            if t is not None and self.pair(s, t, "callback"):
                n += 1
        self.log("anchors from callbacks next to strings: %d" % n)

    def find_vtables(self):
        """Vtables of the source's RTTI classes in a target without RTTI:
        runs of code pointers in .rdata, paired by their paired slots."""
        a, b = self.a, self.b
        if len(b.vtables) * 2 >= len(a.vtables):
            return 0
        name, sva, size, raw, raw_size = b.pe.section(".rdata")
        blob = b.pe.data[raw:raw + raw_size]
        referenced = {v for _, v in b.refs}
        where = collections.defaultdict(list)  # function -> [(vtable, index)]
        runs = {}
        i = 0
        while i < len(blob) - 3:
            v = struct.unpack_from("<I", blob, i)[0]
            if b.in_text(v) and sva + i in referenced:
                start = sva + i
                slots = []
                j = i
                while j < len(blob) - 3:
                    w = struct.unpack_from("<I", blob, j)[0]
                    if not b.in_text(w):
                        break
                    if slots and sva + j in referenced:
                        break  # the next vtable
                    slots.append(w)
                    j += 4
                runs[start] = slots
                for k, f in enumerate(slots):
                    where[f].append((start, k))
                i = j
            else:
                i += 4
        found = 0
        for key, va in a.vtables.items():
            if key in b.vtables:
                continue
            sa = self._slots(a, va)
            votes = collections.Counter()
            for k, f in enumerate(sa):
                t = self.s2t.get(f)
                if t is None:
                    continue
                for vt, idx in where.get(t, ()):
                    if idx == k:
                        votes[vt] += 1
            # The constructors' stores of the vtable (mov [reg], vtable), in
            # aligned code: the data votes.
            for vt, n in self.data_votes.get(va, {}).items():
                if vt in runs:
                    votes[vt] += 3 * n
            if not votes:
                continue
            (vt, n), *rest = votes.most_common(2)
            clear = n >= 2 and (not rest or n > 2 * rest[0][1])
            if not clear:
                # Close votes (slots inherited by sibling classes): the one
                # whose constructor stores the same fields.
                close = [c for c, k in votes.most_common(12) if k * 5 >= n * 4]
                pick = self.layout_choice(va, close) if n >= 2 else None
                if pick is not None:
                    vt, clear = pick, True
            if clear and vt in b.vtables.values():
                clear = False  # another class's already
            if clear:
                b.vtables[key] = vt
                b._vt_slots = getattr(b, "_vt_slots", {})
                b._vt_slots[vt] = runs[vt]
                found += 1
                sb = runs[vt]
                # Slot by slot, unless a slot paired already says the two
                # don't line up (another compiler's added or merged slot).
                agree = all(self.s2t.get(f, t) == t for f, t in zip(sa, sb))
                if agree and abs(len(sb) - len(sa)) <= max(2, len(sa) // 10):
                    for f, t in zip(sa, sb):
                        self.pair(f, t, "vtable")
        self.log("vtables found without RTTI: %d" % found)
        return found

    def store_offsets(self, bin_, vt):
        """The field offsets the functions storing vtable vt write (its
        constructors and destructors): a class's layout, whatever the
        compiler."""
        if not hasattr(bin_, "_by_value"):
            bin_._by_value = collections.defaultdict(list)
            for addr, v in bin_.refs:
                bin_._by_value[v].append(addr)
            bin_._store_cache = {}
        if vt in bin_._store_cache:
            return bin_._store_cache[vt]
        out = set()
        for addr in bin_._by_value.get(vt, ()):
            f = bin_.func_of(addr)
            if f is None:
                continue
            for _, _, mnem, ops in bin_.insns(f):
                if mnem == "mov" and ops.startswith(("dword ptr [e", "word ptr [e", "byte ptr [e")):
                    mm = re.match(r"\w+ ptr \[e(?:s|d|b|c|a)[ixp] \+ (0x[0-9a-f]+)\]", ops)
                    if mm:
                        out.add(int(mm.group(1), 16))
        bin_._store_cache[vt] = frozenset(out)
        return bin_._store_cache[vt]

    def layout_choice(self, va, candidates):
        """The candidate vtable whose class stores the same fields as the
        source's, if one does clearly better than the rest."""
        sa = self.store_offsets(self.a, va)
        if len(sa) < 4:
            return None
        scored = []
        for vt in candidates:
            sb = self.store_offsets(self.b, vt)
            if sb:
                scored.append((len(sa & sb) / len(sa | sb), vt))
        scored.sort(reverse=True)
        if not scored or scored[0][0] < 0.5:
            return None
        if len(scored) > 1 and scored[0][0] - scored[1][0] < 0.2:
            return None
        return scored[0][1]

    def _slots(self, bin_, vt):
        cached = getattr(bin_, "_vt_slots", {}).get(vt)
        if cached is not None:
            return cached
        out = []
        for i in range(1024):
            v = bin_.pe.u32(vt + 4 * i)
            if v is None or not bin_.in_text(v):
                break
            out.append(v)
        return out

    def _callbacks(self, bin_):
        """{string: function} for a code pointer within 3 instructions before a
        unique string (the natives: fn, name, signature, call BindNative)."""
        seen = collections.defaultdict(set)
        starts = set(bin_.starts)
        for f, refs in bin_.frefs.items():
            for i, (addr, v) in enumerate(refs):
                s = bin_.string_at(v)
                if s is None:
                    continue
                # the nearest code pointer on either side, within a few bytes
                near = [(abs(addr - paddr), pv) for paddr, pv in refs[max(0, i - 2):i + 3]
                        if bin_.in_text(pv) and pv in starts and abs(addr - paddr) < 24]
                if near:
                    seen[s].add((f, min(near)[1]))
        # A name registered in several tables (the natives are, twice): one
        # key per table, in the order of the functions that register it.
        out = {}
        for s, regs in seen.items():
            by_func = collections.defaultdict(set)
            for f, pv in regs:
                by_func[f].add(pv)
            for k, f in enumerate(sorted(by_func)):
                if len(by_func[f]) == 1:
                    out[(s, k, len(by_func))] = next(iter(by_func[f]))
        return out

    def align(self, s, t):
        key = (s, t)
        if key in self.align_cache:
            return self.align_cache[key]
        ia, ib = self.a.insns(s), self.b.insns(t)
        ta = [token(m, o) for _, _, m, o in ia]
        tb = [token(m, o) for _, _, m, o in ib]
        sm = difflib.SequenceMatcher(None, ta, tb, autojunk=False)
        pairs = []
        for blk in sm.get_matching_blocks():
            for k in range(blk.size):
                pairs.append((ia[blk.a + k], ib[blk.b + k]))
        ratio = 2.0 * len(pairs) / max(1, len(ta) + len(tb))
        res = (pairs, ratio, ia, ib)
        if len(self.align_cache) < 4000:
            self.align_cache[key] = res
        return res

    def events(self, binary, f):
        """What a function does, in order, whatever the compiler: calls,
        imports, strings, globals, code pointers and constants."""
        out = []
        for addr, size, mnem, ops in binary.insns(f):
            if mnem == "call":
                if ops.startswith("0x"):
                    t = int(ops, 16)
                    if binary.in_text(t):
                        out.append(("C", t))
                elif "dword ptr [0x" in ops:
                    slot = int(HEX.search(ops).group(0), 16)
                    if slot in binary.imports:
                        out.append(("M", binary.imports[slot]))
                continue
            if mnem.startswith("j") or mnem in ("ret", "lea") and "esp" in ops:
                continue
            for op in ops.split(", "):
                for h in HEX.findall(op):
                    v = int(h, 16)
                    if v >= 0x10000 and binary.in_image(v):
                        if binary.in_text(v):
                            out.append(("F", v))
                        else:
                            st = binary.string_at(v)
                            out.append(("S", st) if st is not None else ("D", v))
                    elif "[" not in op and 0x100 <= v < 0xFFFF0000:
                        out.append(("I", v))
        return out

    def event_tokens(self, side, evs):
        mapped_data = self._mapped_data_targets()
        toks = []
        for kind, v in evs:
            if kind in ("C", "F"):
                if side == "a":
                    toks.append("%s:%x" % (kind, self.s2t[v]) if v in self.s2t else kind + "?")
                else:
                    toks.append("%s:%x" % (kind, v) if v in self.t2s else kind + "?")
            elif kind == "D":
                if side == "a":
                    y = self.data(v)[0]
                    toks.append("D:%x" % y if y is not None else "D?")
                else:
                    toks.append("D:%x" % v if v in mapped_data else "D?")
            else:
                toks.append("%s:%s" % (kind, v))
        return toks

    def _mapped_data_targets(self):
        if getattr(self, "_mdt_version", None) != len(self.data_votes):
            self._mdt = {c.most_common(1)[0][0] for c in self.data_votes.values() if c}
            self._mdt_version = len(self.data_votes)
        return self._mdt

    def event_votes(self, s, t, votes):
        ea, eb = self.events(self.a, s), self.events(self.b, t)
        if not ea or not eb:
            return
        ta, tb = self.event_tokens("a", ea), self.event_tokens("b", eb)
        sm = difflib.SequenceMatcher(None, ta, tb, autojunk=False)
        blocks = sm.get_matching_blocks()
        matched = sum(blk.size for blk in blocks)
        if matched * 2 < min(len(ta), len(tb)):
            return
        for blk in blocks:
            for k in range(blk.size):
                (ka, x), (kb, y) = ea[blk.a + k], eb[blk.b + k]
                if ka in ("C", "F") and x not in self.s2t and y not in self.t2s:
                    votes[x][y] += 1
                elif ka == "D":
                    self.data_votes[x][y] += 1
        # Unmatched stretches of the same length between matched ones: their
        # calls pair up in order (another compiler, the same calls).
        prev_a = prev_b = 0
        for blk in blocks:
            ga, gb = ea[prev_a:blk.a], eb[prev_b:blk.b]
            ca = [x for kx, x in ga if kx == "C" and x not in self.s2t]
            cb = [y for ky, y in gb if ky == "C" and y not in self.t2s]
            if ca and len(ca) == len(cb):
                for x, y in zip(ca, cb):
                    votes[x][y] += 1
            prev_a, prev_b = blk.a + blk.size, blk.b + blk.size

    def propagate(self, use_events=True):
        a, b = self.a, self.b
        starts_a, starts_b = set(a.starts), set(b.starts)
        for sweep in range(4):
            before = len(self.s2t)
            self._propagate_once(starts_a, starts_b, use_events and sweep > 0)
            if not use_events or len(self.s2t) == before and sweep > 0:
                break
            self.log("sweep %d with event alignment: %d pairs" % (sweep + 1, len(self.s2t)))

    def _propagate_once(self, starts_a, starts_b, use_events):
        a, b = self.a, self.b
        done = set()
        rounds = 0
        while True:
            rounds += 1
            votes = collections.defaultdict(collections.Counter)
            todo = [(s, t) for s, t in self.s2t.items() if s not in done]
            if not todo:
                break
            for s, t in todo:
                done.add(s)
                ca, cb = a.fcalls.get(s, []), b.fcalls.get(t, [])
                if len(ca) == len(cb) and ca:
                    for (_, x), (_, y) in zip(ca, cb):
                        votes[x][y] += 2
                if use_events:
                    self.event_votes(s, t, votes)
                pairs, ratio, _, _ = self.align(s, t)
                if ratio < 0.3:
                    continue
                alike = ratio >= 0.6  # struct offsets only from code this alike
                for (aa, _, am, ao), (ba, _, bm, bo) in pairs:
                    if am == "call" and ao.startswith("0x") and bo.startswith("0x"):
                        x, y = int(ao, 16), int(bo, 16)
                        if a.in_text(x) and b.in_text(y):
                            votes[x][y] += 1
                        continue
                    if am.startswith("j"):
                        continue
                    ha, hb = HEX.findall(ao), HEX.findall(bo)
                    if len(ha) != len(hb):
                        continue
                    for x, y in zip(ha, hb):
                        x, y = int(x, 16), int(y, 16)
                        if x >= 0x10000 and a.in_image(x) and b.in_image(y):
                            if a.in_text(x):
                                if x in starts_a and y in starts_b:
                                    votes[x][y] += 1
                            else:
                                self.data_votes[x][y] += 1
                        elif alike and x in self.offset_values and y < 0x10000 and "[" in ao and "+" in ao:
                            self.offset_votes[x][(y, s)] += 1
            added = 0
            # Strongest first; a target taken by a stronger vote is skipped.
            ranked = []
            for x, c in votes.items():
                if x in self.s2t:
                    continue
                (y, n), *rest = c.most_common(2) + [(None, 0)]
                second = rest[0][1] if rest else 0
                if n > second:
                    ranked.append((n - second, x, y))
            ranked.sort(reverse=True)
            for _, x, y in ranked:
                if self.pair(x, y, "propagated"):
                    added += 1
            self.log("round %d: %d pairs (+%d)" % (rounds, len(self.s2t), added))
            if not added and all(s in done for s in self.s2t):
                break

    def callers(self, binary, f):
        if not hasattr(binary, "_callers"):
            binary._callers = collections.defaultdict(set)
            for a_, t_ in binary.calls_at.items():
                binary._callers[t_].add(binary.func_of(a_))
        return binary._callers.get(f, set())

    def confidence(self, s, t):
        """(alignment ratio, callers that agree, callers paired) for a pair."""
        _, ratio, _, _ = self.align(s, t)
        ca = self.callers(self.a, s)
        cb = self.callers(self.b, t)
        paired = [c for c in ca if c in self.s2t]
        agree = sum(1 for c in paired if self.s2t[c] in cb)
        return ratio, agree, len(paired)

    def fallback(self, s, pattern=None):
        """A target for an unpaired function: the call sites in paired
        callers, its neighbours in a vtable, or its unique byte signature."""
        a, b = self.a, self.b
        votes = collections.Counter()
        for site, callee in a.calls_at.items():
            if callee != s:
                continue
            tv, _ = self.place(site)
            if tv is not None and b.in_text(tv) and b.code[tv - b.text_lo] == 0xE8:
                votes[tv + 5 + struct.unpack_from("<i", b.code, tv - b.text_lo + 1)[0]] += 1
        if votes:
            (t, n), *rest = votes.most_common(2)
            if not rest or n > 2 * rest[0][1]:
                return t, "call sites (%d)" % n
        for key, vt in a.vtables.items():
            wt = b.vtables.get(key)
            if wt is None:
                continue
            sa, sb = self._slots(a, vt), self._slots(b, wt)
            for k, f in enumerate(sa):
                if f != s:
                    continue
                # the paired slot before it, and the same distance in the target
                for d in (1, 2, 3):
                    if k - d >= 0 and sa[k - d] in self.s2t and self.s2t[sa[k - d]] in sb:
                        j = sb.index(self.s2t[sa[k - d]]) + d
                        if j < len(sb) and sb[j] not in self.t2s:
                            return sb[j], "vtable %s slot %d" % (key[0], j)
                        break
        # Laid out the same way: the nearest paired functions on each side
        # have as many functions between them in both builds.
        i = bisect.bisect_left(a.starts, s)
        lo = next((j for j in range(i - 1, max(-1, i - 64), -1) if a.starts[j] in self.s2t), None)
        hi = next((j for j in range(i + 1, min(len(a.starts), i + 64)) if a.starts[j] in self.s2t), None)
        if lo is not None and hi is not None and i < len(a.starts) and a.starts[i] == s:
            blo = bisect.bisect_left(b.starts, self.s2t[a.starts[lo]])
            bhi = bisect.bisect_left(b.starts, self.s2t[a.starts[hi]])
            if bhi - blo == hi - lo:
                t = b.starts[blo + (i - lo)]
                if t not in self.t2s:
                    _, ratio, _, _ = self.align(s, t)
                    if ratio >= 0.6:
                        return t, "layout between paired neighbours (code alike %.2f)" % ratio
        # The same globals (mapped by the votes) and the same code.
        globals_ = [v for _, v in a.frefs.get(s, []) if not a.in_text(v)]
        mapped = [self.data(v)[0] for v in globals_]
        if globals_ and all(mapped):
            if not hasattr(b, "_users"):
                b._users = collections.defaultdict(set)
                for f, refs in b.frefs.items():
                    for _, v in refs:
                        b._users[v].add(f)
            cands = set.intersection(*(b._users.get(v, set()) for v in mapped))
            scored = sorted(((self.align(s, t)[1], t) for t in cands if t not in self.t2s), reverse=True)
            if scored and scored[0][0] >= 0.9 and (len(scored) == 1 or scored[1][0] < scored[0][0]):
                return scored[0][1], "same globals and code (alike %.2f)" % scored[0][0]
        if pattern:
            hits = find_pattern(b, pattern)
            if len(hits) == 1:
                return hits[0], "byte signature"
        return None, None

    def data(self, x):
        c = self.data_votes.get(x)
        if not c:
            return None, 0, 0
        (y, n), *rest = c.most_common(2)
        return y, n, (rest[0][1] if rest else 0)

    def place(self, va):
        """Where an address inside a mapped function is in the target, by the
        aligned instructions (same offset into the instruction)."""
        s = self.a.func_of(va)
        t = self.s2t.get(s)
        if t is None:
            return None, "its function %#x isn't paired" % (s - self.a.base)
        pairs, ratio, ia, ib = self.align(s, t)
        for (aa, asz, am, ao), (ba, bsz, bm, bo) in pairs:
            if aa <= va < aa + asz:
                return ba + (va - aa), None
        # Not in an aligned instruction: the nearest aligned one before it.
        before = [(aa, ba) for (aa, _, _, _), (ba, _, _, _) in pairs if aa <= va]
        if before:
            aa, ba = before[-1]
            return None, "not in an aligned instruction (nearest: %#x -> %#x)" % (aa - self.a.base, ba - self.b.base)
        return None, "not in an aligned instruction"


def find_pattern(binary, text):
    pat = [None if t == "??" else int(t, 16) for t in text.split()]
    lead = bytes(pat[:next((i for i, v in enumerate(pat) if v is None), len(pat))])
    if len(lead) < 4:
        return []
    out, code, i = [], binary.code, binary.code.find(lead)
    while i != -1 and len(out) < 2:
        if all(v is None or code[i + k] == v for k, v in enumerate(pat) if i + k < len(code)):
            out.append(binary.text_lo + i)
        i = code.find(lead, i + 1)
    return out


def parse_num(v):
    return int(v, 16) if isinstance(v, str) else int(v)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src_dll")
    ap.add_argument("src_json")
    ap.add_argument("dst_dll")
    ap.add_argument("name")
    ap.add_argument("out")
    ap.add_argument("--report")
    ap.add_argument("--pins", help="a JSON file of symbols checked by hand on the target ({name: {rva or value, "
                    "and any key to replace}}): used as they are, and the functions as anchors")
    ap.add_argument("--pairs", help="write every function pair (source rva, target rva) to this file")
    args = ap.parse_args()

    report = []

    def log(msg):
        print(msg, file=sys.stderr)
        report.append(msg)

    src = json.load(open(args.src_json, encoding="utf-8"))
    syms = src["symbols"]
    extra = [parse_num(s["rva"]) for s in syms.values() if s["kind"] == "function"]
    log("disassembling %s" % args.src_dll)
    a = Binary(args.src_dll, extra)
    log("disassembling %s" % args.dst_dll)
    b = Binary(args.dst_dll)
    target_has_rtti = len(b.vtables) > 16  # (MSVC 6 builds: a few, exception handling's)
    # A source without RTTI (1.21b and before): its mapping's vtables and
    # their classes stand in for it.
    if any("is" in s for s in syms.values()):
        a.vtables = {}
        a.is_by_va = {}
        for name, s in syms.items():
            if s["kind"] == "data" and name.endswith(".vtable") and "is" in s:
                va = a.base + parse_num(s["rva"])
                a.vtables[(name[:-len(".vtable")], 0)] = va
                a.is_by_va[va] = s["is"]
    log("functions: %d / %d, vtables %d / %d" % (len(a.starts), len(b.starts), len(a.vtables), len(b.vtables)))
    m = Matcher(a, b, log)
    m.offset_values = {parse_num(s["value"]) for s in syms.values() if s["kind"] == "offset"}
    pins = json.load(open(args.pins, encoding="utf-8")) if args.pins else {}
    for name, pin in pins.items():
        sym = syms.get(name)
        if sym and pin and sym["kind"] == "function" and "rva" in pin and "module" not in pin:
            m.pair(a.base + parse_num(sym["rva"]), b.base + parse_num(pin["rva"]), "pin")
    m.anchors()
    m.propagate()
    # Without RTTI on one side: each round of vtables (from the paired
    # constructors) pairs virtual functions, which pair more constructors.
    for _ in range(6):
        if not m.find_vtables():
            break
        m.propagate()

    if args.pairs:
        with open(args.pairs, "w") as f:
            for x, y in sorted(m.s2t.items()):
                f.write("%x %x\n" % (x - a.base, y - b.base))

    out_syms = {}
    problems = []
    rva = lambda va, binary: va - binary.base
    for name, sym in syms.items():
        kind = sym["kind"]
        new = {k: v for k, v in sym.items() if k not in ("doc", "bytes")}
        if kind in ("offset", "constant"):
            out_syms[name] = new
            continue
        if "module" in sym:
            # In another module (War3.exe before 1.22a): its code there,
            # found by the bytes around it.
            t, why = port_in_module(sym, args.src_dll, args.dst_dll)
            if t is None:
                problems.append("%s: in %s: %s" % (name, sym["module"], why))
                continue
            new["rva"] = "0x%08x" % t
            out_syms[name] = new
            continue
        va = a.base + parse_num(sym["rva"])
        if kind == "function":
            t = m.s2t.get(va)
            if t is None:
                t, how = m.fallback(va, sym.get("bytes"))
                if t is None:
                    problems.append("%s: function %#x not paired" % (name, va - a.base))
                    continue
                problems.append("%s: paired by %s only: %#x -> %#x (check)" % (name, how, va - a.base, t - b.base))
                if t not in m.t2s:
                    m.s2t[va] = t
                    m.t2s[t] = va
            # Matched just after a frame prologue the source doesn't have
            # (MSVC 6 keeps frame pointers): the function starts at the push.
            if b.byte(t - 3) == 0x55 and b.byte(t - 2) == 0x8B and b.byte(t - 1) == 0xEC and \
                    not (a.byte(va) == 0x55 and a.byte(va + 1) == 0x8B):
                problems.append("%s: %#x is after a prologue: %#x" % (name, t - b.base, t - 3 - b.base))
                t -= 3
            ratio, agree, paired = m.confidence(va, t)
            if ratio < 0.6 or (paired and agree * 2 < paired):
                problems.append("%s: LOW CONFIDENCE %#x -> %#x: code alike %.2f, callers agree %d/%d"
                                % (name, va - a.base, t - b.base, ratio, agree, paired))
            ra, rb = a.rets(va), b.rets(t)
            if ra != rb:
                problems.append("%s: ret differs: %s -> %s (check sig)" % (name, sorted(ra), sorted(rb)))
            new["rva"] = "0x%08x" % rva(t, b)
            if "size" in sym:
                old_size = parse_num(sym["size"])
                measured = a.func_size(va)
                size = b.func_size(t)
                if measured != old_size:
                    problems.append("%s: size %#x isn't the sweep's %#x on the source; target's %#x (check)"
                                    % (name, old_size, measured, size))
                new["size"] = "0x%x" % size
            out_syms[name] = new
        elif kind == "call":
            target_name = sym["target"]
            tv, why = m.place(va)
            if tv is None:
                problems.append("%s: call site: %s" % (name, why))
                continue
            if b.code[tv - b.text_lo] != 0xE8:
                problems.append("%s: %#x isn't a call" % (name, tv - b.base))
                continue
            new["rva"] = "0x%08x" % rva(tv, b)
            out_syms[name] = new
        elif kind == "import":
            dll_fn = sym["target"].lower()
            slots = [v for v, n in b.imports.items() if n.lower() == dll_fn]
            if len(slots) != 1:
                problems.append("%s: import %s: %d slots" % (name, sym["target"], len(slots)))
                continue
            new["rva"] = "0x%08x" % rva(slots[0], b)
            out_syms[name] = new
        elif kind == "data":
            if a.in_text(va):
                if va in m.s2t:  # a function used as data (a callback)
                    new["rva"] = "0x%08x" % rva(m.s2t[va], b)
                    out_syms[name] = new
                    continue
                tv, why = m.place(va)
                if tv is None:
                    problems.append("%s: code place: %s" % (name, why))
                    continue
                new["rva"] = "0x%08x" % rva(tv, b)
                out_syms[name] = new
                continue
            # A vtable?
            vt_key = next((k for k, v in a.vtables.items() if v == va), None)
            if vt_key is not None and vt_key in b.vtables:
                new["rva"] = "0x%08x" % rva(b.vtables[vt_key], b)
                out_syms[name] = new
                continue
            y, n, second = m.data(va)
            if y is None:
                # inside a vtable (a slot)?
                hit = None
                for k, v in a.vtables.items():
                    if v <= va < v + 4096 and k in b.vtables:
                        if hit is None or v > hit[1]:
                            hit = (k, v)
                if hit is not None:
                    y = b.vtables[hit[0]] + (va - hit[1])
                    problems.append("%s: placed in vtable %s at +%#x (check)" % (name, hit[0][0], va - hit[1]))
                else:
                    problems.append("%s: global %#x: no votes" % (name, va - a.base))
                    continue
            elif n <= 2 * second or n < 2:
                problems.append("%s: global %#x -> %#x on weak votes (%d vs %d)" % (name, va - a.base, y - b.base, n, second))
            new["rva"] = "0x%08x" % rva(y, b)
            out_syms[name] = new
        else:
            problems.append("%s: kind %s not handled" % (name, kind))

    # Struct offsets: a vtable slot from the paired vtables; a field from
    # the displacements at aligned places in its class's own functions (its
    # RTTI vtable's, and the mapping's Class::Method ones).
    named = {a.base + parse_num(s["rva"]) for s in syms.values() if s["kind"] == "function"}
    unchecked = []
    for name, sym in syms.items():
        if sym["kind"] != "offset":
            continue
        x = parse_num(sym["value"])
        cls = name.split(".")[0]
        if ".vtable." in name:
            y, why = vtable_slot(m, a, b, cls, x)
            if y is None:
                unchecked.append(name)
                if why:
                    problems.append("%s: %s" % (name, why))
                continue
            if y != x:
                problems.append("%s: vtable slot %#x -> %#x" % (name, x, y))
                out_syms[name]["value"] = "0x%x" % y
            continue
        funcs = {a.base + parse_num(s["rva"]) for k, s in syms.items()
                 if s["kind"] == "function" and k.startswith(cls + "::")}
        for (c, this_off), vt in a.vtables.items():
            if c == cls and this_off == 0:
                funcs.update(m._slots(a, vt))
        votes = collections.Counter()
        for (y, f), n in m.offset_votes.get(x, {}).items():
            if f in funcs:
                votes[y] += n
        scope = "class"
        if not votes:
            scope = "mapped functions"
            for (y, f), n in m.offset_votes.get(x, {}).items():
                if f in named:
                    votes[y] += n
            if votes and votes[x] * 4 < sum(votes.values()) * 3:
                # other fields with this value vote here too: report only
                problems.append("%s: %#x UNRESOLVED: no use in its class; in mapped functions %s"
                                % (name, x, ", ".join("%#x x%d" % (y, n) for y, n in votes.most_common(4))))
                continue
        if not votes:
            unchecked.append(name)
            continue
        (y, n), *rest = votes.most_common(2)
        total = sum(votes.values())
        if scope != "class" and y == x:
            continue
        if y != x or rest:
            if n * 4 >= total * 3:
                if y != x:
                    out_syms[name]["value"] = "0x%x" % y
                problems.append("%s: %#x -> %#x by its %s (%s)" % (
                    name, x, y, scope, ", ".join("%#x x%d" % (v, c) for v, c in votes.most_common(4))))
            else:
                problems.append("%s: %#x UNRESOLVED by its %s (%s)" % (
                    name, x, scope, ", ".join("%#x x%d" % (v, c) for v, c in votes.most_common(4))))
    if unchecked:
        problems.append("offsets with no evidence (copied): " + ", ".join(unchecked))
    order = list(syms)
    # Without RTTI on the target (1.21b and before): each frame class's
    # vtable with its classes ("is"), for Tome's class checks.
    if not target_has_rtti:
        unnamed = target_hierarchy(m, problems)
        classes = 0
        for v, ancestor in sorted(unnamed.items()):
            cls = next(c for (c, off), vt in b.vtables.items() if vt == ancestor and off == 0)
            bases = class_list(a, a.vtables[(cls, 0)])
            if "CLayoutFrame" not in bases:
                continue
            # A class of the target the source has no name for: its own
            # name unknown, it is a kind of its named ancestor.
            name = "Unnamed_%08x.vtable" % rva(v, b)
            out_syms[name] = {"kind": "data", "rva": "0x%08x" % rva(v, b), "is": bases}
            order.append(name)
            classes += 1
        for (cls, off), va in sorted(a.vtables.items()):
            if off != 0 or (cls, off) not in b.vtables:
                continue
            bases = class_list(a, va)
            if "CLayoutFrame" not in bases:
                continue
            name = cls + ".vtable"
            new = dict(out_syms.get(name) or {"kind": "data", "rva": "0x%08x" % rva(b.vtables[(cls, off)], b)})
            new["is"] = bases
            if name not in order:
                order.append(name)
            out_syms[name] = new
            classes += 1
        problems.append("frame classes for a target without RTTI: %d (\"is\")" % classes)
    for name, pin in pins.items():
        if pin is None:  # not on the target build
            out_syms.pop(name, None)
            continue
        if name not in syms:
            if "kind" not in pin:
                problems.append("%s: pinned, but not a symbol of the source (give its kind to add it)" % name)
                continue
            order.append(name)
            out_syms[name] = dict(pin)
            continue
        new = dict(out_syms.get(name) or {k: v for k, v in syms[name].items() if k not in ("doc", "bytes")})
        new.update(pin)
        out_syms[name] = new
    out_syms = {n: out_syms[n] for n in order if n in out_syms}
    # A class the source had no name for is named by its vtable's RVA: the
    # target's own.
    renamed = {}
    named_vtables = {s.get("rva") for n, s in out_syms.items() if "is" in s and not n.startswith("Unnamed_")}
    for n, s in out_syms.items():
        if n.startswith("Unnamed_") and n.endswith(".vtable") and "rva" in s:
            if s["rva"] in named_vtables:
                continue  # a class with a name
            n = "Unnamed_%08x.vtable" % parse_num(s["rva"])
        if n not in renamed:
            renamed[n] = s
    out_syms = renamed
    if pins:
        problems.append("pinned by hand: %d (%s)" % (len(pins), ", ".join(pins)))

    dst = PE(args.dst_dll)
    sha = __import__("hashlib").sha256(dst.data).hexdigest()
    version = file_version(dst)
    result = {
        "schema": src["schema"],
        "name": args.name,
        "file_version": version,
        "pe_timestamp": "0x%08x" % dst.timestamp,
        "size_of_image": "0x%08x" % dst.size_of_image,
        "sha256": sha,
        "symbols": out_syms,
    }
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(dump(result))
    log("mapped %d of %d symbols; %d notes" % (len(out_syms), len(syms), len(problems)))
    for p in problems:
        log("  " + p)
    if args.report:
        open(args.report, "w").write("\n".join(report) + "\n")


def target_hierarchy(m, problems):
    """For a target without RTTI: each vtable's base, from its own code. A
    constructor calls its base's (which stores the base's vtable at [this])
    and then stores its own; the first call before that store to a function
    that stores a vtable is the base's constructor. Names the target's
    vtables the matcher didn't by their base and their length (a class of
    the source deriving from the same base, with as many slots), and returns
    {vtable: (named ancestor's vtable or None, its base vtable)} for the
    rest."""
    a, b = m.a, m.b
    is_vtable = lambda v: b.pe.section_of_va(v) == ".rdata" and b.in_text(b.pe.u32(v) or 0)
    events = collections.defaultdict(list)  # function -> [(va, kind, value)]
    for x in re.finditer(rb"(?=\xc7[\x00-\x03\x06\x07](....))", b.code, re.S):
        v = struct.unpack("<I", x.group(1))[0]
        if is_vtable(v):
            va = b.text_lo + x.start()
            events[b.func_of(va)].append((va, "store", v))
    own = {f: evs[-1][2] for f, evs in events.items()}
    for x in re.finditer(rb"(?=\xe8(....))", b.code, re.S):
        va = b.text_lo + x.start()
        t = (va + 5 + struct.unpack("<i", x.group(1))[0]) & 0xFFFFFFFF
        if t in own:
            events[b.func_of(va)].append((va, "call", t))
    votes = collections.defaultdict(collections.Counter)
    for f, evs in events.items():
        if f not in own:
            continue
        evs.sort()
        last = max(va for va, kind, v in evs if kind == "store")
        for va, kind, t in evs:
            if va < last and kind == "call" and own[t] != own[f]:
                votes[own[f]][own[t]] += 1
                break
    parent = {v: c.most_common(1)[0][0] for v, c in votes.items()}
    named = {vt: cls for (cls, off), vt in b.vtables.items() if off == 0}
    bases_of = {cls: class_list(a, va) for (cls, off), va in a.vtables.items() if off == 0}
    # Check the matcher's names against the hierarchy.
    agree = disagree = 0
    for v, p in parent.items():
        if v in named and p in named:
            bs = bases_of.get(named[v], [])
            if len(bs) > 1 and bs[1] == named[p]:
                agree += 1
            else:
                disagree += 1
                problems.append("hierarchy: %s's base is %s by the code, not %s (check)" % (
                    named[v], named[p], bs[1] if len(bs) > 1 else "none"))
    # Name the rest by their base and length, as long as that's unique.
    taken = set(named.values())
    by_length = 0
    changed = True
    while changed:
        changed = False
        for v, p in sorted(parent.items()):
            if v in named or p not in named:
                continue
            n = len(m._slots(b, v))
            cands = [c for c, bs in bases_of.items()
                     if c not in taken and len(bs) > 1 and bs[1] == named[p]]
            exact = [c for c in cands if len(m._slots(a, a.vtables[(c, 0)])) == n]
            if len(exact) == 1 and len(cands) <= 4:
                named[v] = exact[0]
                taken.add(exact[0])
                b.vtables[(exact[0], 0)] = v
                by_length += 1
                changed = True
    problems.append("hierarchy: %d bases agree with the names, %d don't; %d vtables named by base and length"
                    % (agree, disagree, by_length))
    unnamed = {}
    for v in parent:
        if v in named:
            continue
        up, seen = parent.get(v), set()
        while up is not None and up not in named and up not in seen:
            seen.add(up)
            up = parent.get(up)
        if up in named:
            unnamed[v] = up
    return unnamed


def vtable_slot(m, a, b, cls, x):
    """The offset of the same method in the target's vtable of cls."""
    va = a.vtables.get((cls, 0))
    vb = b.vtables.get((cls, 0))
    if va is None or vb is None:
        return None, None
    sa, sb = m._slots(a, va), m._slots(b, vb)
    k = x // 4
    if k >= len(sa):
        return None, "slot %d past the vtable (%d slots)" % (k, len(sa))
    if len(sa) == len(sb):
        f = sa[k]
        if f not in m.s2t or m.s2t[f] == sb[k]:
            return x, None
    f = sa[k]
    t = m.s2t.get(f)
    if t is None:
        return None, "UNRESOLVED: slot %d's function %#x isn't paired" % (k, f - a.base)
    hits = [i for i, g in enumerate(sb) if g == t]
    if len(hits) == 1:
        return hits[0] * 4, None
    if k in hits:
        return x, None
    return None, "UNRESOLVED: slot %d's function is in slots %s of the target" % (k, hits)


def module_file(dll, module):
    """The file of a module next to dll, its name in any case."""
    folder = os.path.dirname(os.path.abspath(dll))
    for f in os.listdir(folder):
        if f.lower() == module.lower():
            return os.path.join(folder, f)
    return None


def port_in_module(sym, src_dll, dst_dll):
    """(rva, None) of a function of another module on the target: the
    source's code at its RVA, absolute addresses and call targets masked,
    found once in the target module's code; (None, why) otherwise."""
    paths = [module_file(d, sym["module"]) for d in (src_dll, dst_dll)]
    if None in paths:
        return None, "no %s next to game.dll" % sym["module"]
    src, dst = PE(paths[0]), PE(paths[1])
    lo, hi = src.image_base, src.image_base + src.size_of_image
    start = src.va_to_offset(src.image_base + parse_num(sym["rva"]))
    if start is None:
        return None, "%s isn't in the source's file" % sym["rva"]
    name, sva, size, raw, raw_size = dst.section(".text")
    text = dst.data[raw:raw + raw_size]
    for length in (16, 24, 32, 48, 64):
        code = src.data[start:start + length]
        mask = [True] * len(code)
        i = 0
        while i < len(code):
            if code[i] in (0xE8, 0xE9) and i + 5 <= len(code):
                for k in range(i + 1, i + 5):
                    mask[k] = False
                i += 5
                continue
            if i + 4 <= len(code) and lo <= struct.unpack_from("<I", code, i)[0] < hi:
                for k in range(i, i + 4):
                    mask[k] = False
                i += 4
                continue
            i += 1
        pattern = b"".join(re.escape(bytes([c])) if keep else b"." for c, keep in zip(code, mask))
        hits = [x.start() for x in re.finditer(pattern, text, re.S)]
        if len(hits) == 1:
            return sva - dst.image_base + hits[0], None
        if not hits:
            return None, "the code isn't in the target's %s" % sym["module"]
    return None, "the code is in the target's %s %d times" % (sym["module"], len(hits))


def file_version(pe):
    d = pe.data
    i = d.find("VS_VERSION_INFO".encode("utf-16-le"))
    j = d.find(struct.pack("<I", 0xFEEF04BD), i)
    ms, ls = struct.unpack_from("<II", d, j + 8)
    return "%d.%d.%d.%d" % (ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF)


def dump(result):
    """The mapping files' layout: one symbol a line (long ones wrap)."""
    lines = ["{"]
    for k in ("schema", "name", "file_version", "pe_timestamp", "size_of_image", "sha256"):
        lines.append("  %s: %s," % (json.dumps(k), json.dumps(result[k])))
    lines.append('  "symbols": {')
    items = list(result["symbols"].items())
    for i, (name, sym) in enumerate(items):
        body = ", ".join("%s: %s" % (json.dumps(k), json.dumps(v)) for k, v in sym.items())
        lines.append("    %s: { %s }%s" % (json.dumps(name), body, "," if i + 1 < len(items) else ""))
    lines.append("  }")
    lines.append("}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    sys.exit(main())
