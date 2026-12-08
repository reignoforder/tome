#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the book (docs/, mdBook: book.toml) without mdBook.

- every page in docs/ is in docs/SUMMARY.md, and every page it lists exists;
- every relative link in a page leads to a page of the book (a link out of
  docs/ breaks on the website: link to the repository's URL instead), and
  its #anchor to a heading there;
- every {{#include}} names a file that exists.

Exit status 1 with one line per problem.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")

LINK = re.compile(r"(?<!!)\[(?:[^\]\[]|\[[^\]]*\])*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
INCLUDE = re.compile(r"\{\{#include\s+([^}\s:]+)(?::[^}]*)?\s*\}\}")
HEADING = re.compile(r"^(#{1,6})\s+(.*?)\s*#*\s*$")
FENCE = re.compile(r"^\s*(```|~~~)")


def prose_lines(text, keep_code=False):
    """The lines outside fenced code blocks, with inline code removed."""
    fenced = False
    for number, line in enumerate(text.split("\n"), 1):
        if FENCE.match(line):
            fenced = not fenced
            continue
        if not fenced:
            yield number, line if keep_code else re.sub(r"`[^`]*`", "", line)


def slug(heading):
    """mdBook's id for a heading."""
    text = re.sub(r"(?<!\\)<[^>]*>", "", heading)  # HTML tags, not an escaped \<name\>
    text = re.sub(r"\\(.)", r"\1", text)
    text = re.sub(r"`|\*|\[|\]\([^)]*\)|\]", "", text)
    out = []
    for c in text.strip().lower():
        if c.isalnum() or c in "-_":
            out.append(c)
        elif c.isspace():
            out.append("-")
    return "".join(out)


def page_text(path, seen=None):
    """A page with its {{#include}}s put in, as mdBook renders it."""
    seen = seen or set()
    with open(path, encoding="utf-8") as f:
        text = f.read()

    def put(m):
        target = os.path.normpath(os.path.join(os.path.dirname(path), m.group(1)))
        if target in seen or not os.path.isfile(target):
            return ""
        return page_text(target, seen | {target})

    return INCLUDE.sub(put, text)


def anchors(path, cache={}):
    if path not in cache:
        ids, counts = set(), {}
        for _, line in prose_lines(page_text(path), keep_code=True):
            m = HEADING.match(line)
            if not m:
                continue
            base = slug(m.group(2))
            n = counts.get(base, 0)
            counts[base] = n + 1
            ids.add(base if n == 0 else "%s-%d" % (base, n))
        # Explicit anchors: <a id="..."> or {#id}.
        for m in re.finditer(r"<a\s+(?:id|name)=\"([^\"]+)\"|\{#([\w-]+)\}", page_text(path)):
            ids.add(m.group(1) or m.group(2))
        cache[path] = ids
    return cache[path]


def main():
    problems = []
    pages = set()
    for folder, _, files in os.walk(DOCS):
        for name in files:
            if name.endswith(".md"):
                pages.add(os.path.normpath(os.path.join(folder, name)))
    summary = os.path.join(DOCS, "SUMMARY.md")
    listed = set()
    with open(summary, encoding="utf-8") as f:
        for number, line in prose_lines(f.read()):
            for target in LINK.findall(line):
                path = os.path.normpath(os.path.join(DOCS, target))
                listed.add(path)
                if path not in pages:
                    problems.append("docs/SUMMARY.md:%d: %s doesn't exist" % (number, target))
    for page in sorted(pages - listed - {summary}):
        problems.append("%s: not in docs/SUMMARY.md" % os.path.relpath(page, ROOT))

    for page in sorted(pages):
        name = os.path.relpath(page, ROOT)
        with open(page, encoding="utf-8") as f:
            raw = f.read()
        for m in INCLUDE.finditer(raw):
            if not os.path.isfile(os.path.join(os.path.dirname(page), m.group(1))):
                problems.append("%s: {{#include %s}}: no such file" % (name, m.group(1)))
        if page == summary:
            continue
        # Links as rendered: an included file's links are relative to the page.
        for number, line in prose_lines(page_text(page)):
            for target in LINK.findall(line):
                if re.match(r"^[a-z][a-z0-9+.-]*:", target) or target.startswith("<"):
                    continue  # http:, mailto:...
                path_part, _, anchor = target.partition("#")
                if path_part:
                    path = os.path.normpath(os.path.join(os.path.dirname(page), path_part))
                    if not path.startswith(DOCS + os.sep):
                        problems.append("%s:%d: %s leaves docs/ (a broken link on the website)" % (name, number, target))
                        continue
                    if path not in pages:
                        problems.append("%s:%d: %s: no such page" % (name, number, target))
                        continue
                else:
                    path = page
                if anchor and anchor not in anchors(path):
                    problems.append("%s:%d: %s: no heading with that anchor" % (name, number, target))
    for p in problems:
        print(p)
    if not problems:
        print("book: %d pages, links ok" % len(pages))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
