# SPDX-License-Identifier: GPL-3.0-or-later
"""Check each mapped function's signature against the stack its code pops.

usage: python3 -I tools/re/check_rets.py <game.dll> <mappings/build.json> [<War3.exe>]
       python3 -I tools/re/check_rets.py --all <repository>   (a test: every build in input/)

A hook pops what the symbol's "conv" and "sig" say (stdcall, thiscall and
fastcall functions pop their stack arguments; cdecl ones don't), so a
signature with one stack argument too few or too many corrupts the stack
when Tome calls the function or hooks it. This follows each function's
branches from its entry (capstone) and collects its returns: every `ret N`
must pop what the signature says. A jump far outside the function (a tail
call) ends that path. Symbols with "module": "war3.exe" are checked in the
War3.exe given (skipped without one). Needs capstone (input/_tools/venv or
`pip install capstone`). Exit status 1 if a signature disagrees; with --all,
77 (skipped) without capstone or without any build's files in input/.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

try:
    from capstone import CS_ARCH_X86, CS_MODE_32, Cs
    from capstone.x86 import X86_OP_IMM
except ImportError:
    print("check_rets.py needs capstone (pip install capstone)")
    sys.exit(77 if "--all" in sys.argv else 2)

REACH = 0x3000  # a jump further than this from the entry is a tail call
MAX_INSNS = 20000


def split_args(params):
    """Top-level parameters of a C parameter list (no nested parentheses split)."""
    out, depth, cur = [], 0, ""
    for c in params:
        if c in "(<":
            depth += 1
        elif c in ")>":
            depth -= 1
        if c == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += c
    if cur.strip():
        out.append(cur.strip())
    return [a for a in out if a and a != "void"]


def arg_size(arg):
    t = arg.replace("const ", "").strip()
    if "*" in t or "&" in t:
        return 4
    for wide in ("double", "int64_t", "uint64_t", "long long", "__int64"):
        if t.startswith(wide):
            return 8
    return 4


def expected_pop(conv, sig):
    """Bytes the callee pops, or None when the signature can't say (varargs)."""
    params = sig[sig.index("(") + 1 : sig.rindex(")")]
    args = split_args(params)
    if "..." in args or conv == "cdecl":
        return 0
    regs = {"stdcall": 0, "thiscall": 1, "fastcall": 2}.get(conv)
    if regs is None:
        return None
    stack = args[:]
    # thiscall: the first argument in ecx; fastcall: the first two that fit in
    # a register, in ecx and edx.
    taken = 0
    rest = []
    for a in stack:
        if taken < regs and arg_size(a) == 4:
            taken += 1
        else:
            rest.append(a)
    return sum(arg_size(a) for a in rest)


def returns(md, pe, rva):
    """The `ret` immediates reachable from rva (a set), and whether the walk was cut short."""
    base = pe.image_base
    seen, todo, rets = set(), [rva], set()
    count = 0
    while todo:
        at = todo.pop()
        while at not in seen:
            if count > MAX_INSNS:
                return rets, True
            seen.add(at)
            off = pe.va_to_offset(base + at)
            insn = next(md.disasm(pe.data[off : off + 16], base + at), None)
            if insn is None:
                break
            count += 1
            m = insn.mnemonic
            nxt = at + insn.size
            if m == "ret":
                rets.add(insn.operands[0].imm if insn.operands else 0)
                break
            if m in ("int3", "hlt", "ud2"):
                break
            if m.startswith("j"):
                op = insn.operands[0] if insn.operands else None
                target = op.imm - base if op is not None and op.type == X86_OP_IMM else None
                if target is not None and abs(target - rva) < REACH and target >= rva - 0x40:
                    todo.append(target)
                if m == "jmp":  # a tail call, an indirect jump (a table) or the target queued
                    break
            at = nxt
    return rets, False


def check(game_dll, mapping, war3_exe=None):
    """Prints each disagreement; returns how many there were."""
    pes = {"game.dll": PE(game_dll)}
    if war3_exe:
        pes["war3.exe"] = PE(war3_exe)
    symbols = json.load(open(mapping, encoding="utf-8"))["symbols"]
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    bad = 0
    checked = 0
    for name, sym in symbols.items():
        if sym.get("kind") != "function" or "sig" not in sym or "conv" not in sym:
            continue
        pe = pes.get(sym.get("module", "game.dll"))
        if pe is None:
            continue
        want = expected_pop(sym["conv"], sym["sig"])
        if want is None:
            continue
        rets, cut = returns(md, pe, int(sym["rva"], 16))
        checked += 1
        if not rets:
            continue  # only tail calls (a thunk or a wrapper): nothing to compare
        if rets != {want}:
            bad += 1
            got = ", ".join(f"ret {r:#x}" if r else "ret" for r in sorted(rets))
            print(f"{name}: {sym['conv']} {sym['sig']} pops {want:#x}, but the code has {got}"
                  + (" (walk cut short)" if cut else ""))
    print(f"{os.path.basename(mapping)}: {checked} functions checked, {bad} disagree")
    return bad


def find_file(folder, name):
    """`name` in `folder`, whatever its case (the game's files vary)."""
    for entry in os.listdir(folder):
        if entry.lower() == name:
            return os.path.join(folder, entry)
    return None


def main():
    args = sys.argv[1:]
    if args[:1] == ["--all"] and len(args) == 2:
        root = args[1]
        bad, builds = 0, 0
        for entry in sorted(os.listdir(os.path.join(root, "mappings"))):
            version = entry[: -len(".json")]
            folder = os.path.join(root, "input", version)
            if not entry.endswith(".json") or not os.path.isdir(folder):
                continue
            game_dll = find_file(folder, "game.dll")
            if not game_dll:
                continue
            builds += 1
            bad += check(game_dll, os.path.join(root, "mappings", entry), find_file(folder, "war3.exe"))
        if not builds:
            print("no build's game.dll in input/: skipped")
            return 77
        return 1 if bad else 0
    if len(args) not in (2, 3):
        sys.exit(__doc__)
    return 1 if check(*args) else 0


if __name__ == "__main__":
    sys.exit(main())
