#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The texts of Tome's interface that catalogs translate (docs/translating.md).

    tools/i18n.py list                  every English text, one JSON string a line
    tools/i18n.py template <code>       a catalog for a new language, every text untranslated
    tools/i18n.py check [file...]       for each catalog (default lang/*.json and
                                        lang/drafts/*.json): texts it
                                        lacks, and texts no longer in the code; with
                                        --strict, fails on texts no longer in the code
    tools/i18n.py update <file>         adds the missing texts (as null) and drops the old

The texts are the string literals given to i18n::tr and tr_n in loader/src
(tr_n's second, its English plural, is the key), and the titles,
descriptions and enumTitles of Tome's own settings (core/tome_settings.cpp).
"""

import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = os.path.join(ROOT, "loader", "src")
LANG = os.path.join(ROOT, "lang")

LITERAL = r'"(?:[^"\\\n]|\\.)*"'
LITERALS = r"(?:%s\s*)+" % LITERAL
TR = re.compile(r"\btr\(\s*(%s)\s*[,)]" % LITERALS)
TR_N = re.compile(r"\btr_n\(\s*(%s),\s*(%s)\s*," % (LITERALS, LITERALS))
SCHEMA = re.compile(r'kSchema = R"\((.*?)\)";', re.S)

ESCAPES = {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "'": "'"}


def decode(literals):
    out = []
    for lit in re.findall(LITERAL, literals):
        body = lit[1:-1]
        out.append(re.sub(r"\\(.)", lambda m: ESCAPES.get(m.group(1), m.group(1)), body))
    return "".join(out)


def strip_comments(text):
    # Line comments outside strings; enough for this code base.
    return re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*', lambda m: m.group(1) or "", text)


def texts():
    """{text: kind} for every translatable text, kind "text" or "plural"."""
    found = {}
    for folder, _, files in sorted(os.walk(SOURCES)):
        for name in sorted(files):
            if not name.endswith((".cpp", ".h")):
                continue
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                code = f.read()
            if name == "tome_settings.cpp":
                for schema in SCHEMA.findall(code):
                    for setting in json.loads(schema)["properties"].values():
                        for key in ("title", "description"):
                            if key in setting:
                                found.setdefault(setting[key], "text")
                        for title in setting.get("enumTitles", []):
                            found.setdefault(title, "text")
            code = strip_comments(code)
            for m in TR_N.finditer(code):
                found[decode(m.group(2))] = "plural"
            for m in TR.finditer(code):
                found.setdefault(decode(m.group(1)), "text")
    return found


def placeholders(text):
    return set(re.findall(r"\{\d\}", text))


def check(path, known, strict, out):
    with open(path, encoding="utf-8") as f:
        catalog = json.load(f)
    strings = catalog.get("strings", {})
    name = os.path.relpath(path, ROOT)
    missing = [t for t in known if strings.get(t) is None]
    old = [t for t in strings if t not in known]
    wrong = []
    for text, value in strings.items():
        if text not in known or value is None:
            continue
        plural = known[text] == "plural"
        if plural != isinstance(value, list):
            wrong.append("%s: should be %s" % (json.dumps(text), "a list of plural forms" if plural else "a string"))
            continue
        for form in value if plural else [value]:
            extra = placeholders(form) - placeholders(text)
            lacking = placeholders(text) - placeholders(form) - ({"{0}"} if plural else set())
            if extra or lacking:
                wrong.append("%s: placeholders differ from the English" % json.dumps(text))
                break
    done = len(known) - len(missing)
    out.write("%s: %d of %d texts translated\n" % (name, done, len(known)))
    for t in old:
        out.write("  not in the code any more: %s\n" % json.dumps(t))
    for w in wrong:
        out.write("  %s\n" % w)
    if "--verbose" in sys.argv:
        for t in missing:
            out.write("  missing: %s\n" % json.dumps(t))
    return not wrong and not (strict and old)


def main(argv):
    if len(argv) < 2:
        sys.stderr.write(__doc__)
        return 2
    command, args = argv[1], [a for a in argv[2:] if not a.startswith("--")]
    known = texts()
    if command == "list":
        for t in sorted(known):
            print(json.dumps(t, ensure_ascii=False))
        return 0
    if command == "template":
        if len(args) != 1:
            sys.stderr.write("usage: tools/i18n.py template <code>\n")
            return 2
        catalog = {
            "language": args[0],
            "name": "",
            "english_name": "",
            "translators": [],
            "strings": {t: None for t in sorted(known)},
        }
        print(json.dumps(catalog, ensure_ascii=False, indent=2))
        return 0
    if command == "check":
        files = args or sorted(os.path.join(folder, f) for folder in (LANG, os.path.join(LANG, "drafts"))
                               if os.path.isdir(folder) for f in os.listdir(folder) if f.endswith(".json"))
        ok = all([check(f, known, "--strict" in argv, sys.stdout) for f in files])
        return 0 if ok else 1
    if command == "update":
        if len(args) != 1:
            sys.stderr.write("usage: tools/i18n.py update <file>\n")
            return 2
        with open(args[0], encoding="utf-8") as f:
            catalog = json.load(f)
        old = catalog.get("strings", {})
        catalog["strings"] = {t: old.get(t) for t in sorted(known)}
        with open(args[0], "w", encoding="utf-8") as f:
            f.write(json.dumps(catalog, ensure_ascii=False, indent=2) + "\n")
        return 0
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
