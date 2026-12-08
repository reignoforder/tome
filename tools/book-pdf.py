#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the book (docs/, book.toml) into a PDF: make book pdf.

1. mdBook writes the pages as Markdown, its preprocessors applied
   ({{#include}} put in): book.toml with its output replaced by mdBook's
   markdown renderer.
2. This script puts them in docs/SUMMARY.md's order with its parts and
   numbers, takes each page's title (the chapter heading replaces it), and
   turns links between pages into "tome:<label>" links inside the PDF.
3. Typst typesets it with book/pdf/style.typ: cmarker (a Typst package, the
   same Markdown parser as mdBook's) reads the Markdown, and only Typst's own
   fonts are used.

Needs mdbook and typst (docs/building.md, "The book"); Typst downloads
cmarker once (to its package cache). Output: build/book-pdf/tome-<version>.pdf
(or --output). The date and commit come from git (SOURCE_DATE_EPOCH if
set), so the same commit gives the same PDF.
"""

import argparse
import datetime
import json
import os
import posixpath
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(ROOT, "build", "book-pdf")
SUMMARY_LINK = re.compile(r"\[([^\]]*)\]\(([^)\s]+)\)")
# An inline link's destination: ](dest) or ](dest "title").
LINK_DEST = re.compile(r"\]\(\s*<?([^)\s>]+)>?((?:\s+\"[^\"]*\")?\s*)\)")
FENCE = re.compile(r"^\s*(```|~~~)")
ROMAN = ["I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"]


def fail(message):
    print("book-pdf: " + message, file=sys.stderr)
    sys.exit(1)


def need(tool):
    path = shutil.which(tool)
    if not path:
        fail("needs %s (docs/building.md, \"The book\")" % tool)
    return path


def git(*args):
    return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True).stdout.strip()


def version():
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r"project\(tome VERSION ([0-9.]+)", f.read())
    return m.group(1) if m else "unknown"


def summary():
    """The pages in order: (part or None, title, path, depth)."""
    entries, part = [], None
    with open(os.path.join(ROOT, "docs", "SUMMARY.md"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("# ") and line.strip() != "# Summary":
                part = line[2:].strip()
                continue
            m = SUMMARY_LINK.search(line)
            if m:
                depth = (len(line) - len(line.lstrip(" "))) // 2
                entries.append((part, m.group(1), m.group(2), depth))
    return entries


def key_of(path):
    """A page's label: players/settings.md -> players:settings."""
    return re.sub(r"\.md$", "", path).replace("/", ":")


def render_markdown():
    """mdBook's Markdown of every page, in WORK/md."""
    out = os.path.join(WORK, "md")
    shutil.rmtree(out, ignore_errors=True)
    env = dict(os.environ, MDBOOK_OUTPUT=json.dumps({"markdown": {}}), MDBOOK_BUILD__BUILD_DIR=out)
    run = subprocess.run([need("mdbook"), "build", ROOT], env=env, capture_output=True, text=True)
    if run.returncode != 0:
        fail("mdbook failed:\n" + run.stdout + run.stderr)
    return out


def rendered_path(path):
    """mdBook writes a README.md as index.md."""
    return re.sub(r"(^|/)README\.md$", r"\1index.md", path)


def take_title(text):
    """The page without its first # heading (and comments before it)."""
    lines = text.split("\n")
    for i, line in enumerate(lines):
        stripped = line.strip()
        if not stripped or stripped.startswith("<!--"):
            continue
        if line.startswith("# "):
            return "\n".join(lines[i + 1:]).lstrip("\n")
        break
    return text


def rewrite_links(text, path, pages):
    """Links to pages of the book become tome:<page>[--<anchor>]."""
    problems = []

    def fix(m):
        dest = m.group(1)
        if re.match(r"^[a-z][a-z0-9+.-]*:", dest):
            return m.group(0)
        target, _, anchor = dest.partition("#")
        page = path if not target else posixpath.normpath(posixpath.join(posixpath.dirname(path), target))
        if page not in pages:
            problems.append("%s: a link to %s, which isn't a page of the book" % (path, dest))
            return m.group(0)
        name = key_of(page) + ("--" + anchor if anchor else "")
        return "](tome:%s%s)" % (name, m.group(2))

    out, fenced = [], False
    for line in text.split("\n"):
        if FENCE.match(line):
            fenced = not fenced
        elif not fenced:
            # Not inside inline code either.
            parts = re.split(r"(`+[^`]*`+)", line)
            line = "".join(p if p.startswith("`") else LINK_DEST.sub(fix, p) for p in parts)
        out.append(line)
    return "\n".join(out), problems


def typst_string(s):
    return json.dumps(s, ensure_ascii=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--output", help="the PDF (default build/book-pdf/tome-<version>.pdf)")
    parser.add_argument("--paper", default=os.environ.get("BOOK_PAPER") or "a4",
                        help="a Typst paper size: a4 (default), us-letter...")
    args = parser.parse_args()

    typst = need("typst")
    os.makedirs(WORK, exist_ok=True)
    md = render_markdown()
    entries = summary()
    pages = {path for _, _, path, _ in entries}

    calls, problems, seen_parts = [], [], []
    chapter, sub = 0, 0
    for part, title, path, depth in entries:
        if part and part not in seen_parts:
            seen_parts.append(part)
            calls.append("#part(%s, %s, %s)" % (typst_string(ROMAN[len(seen_parts) - 1]), typst_string(part),
                                                 typst_string("part:" + part.lower().replace(" ", "-"))))
        if part is None:
            number = None  # the introduction
        elif depth == 0:
            chapter, sub = chapter + 1, 0
            number = str(chapter)
        else:
            sub += 1
            number = "%d.%d" % (chapter, sub)
        with open(os.path.join(md, rendered_path(path)), encoding="utf-8") as f:
            text = take_title(f.read())
        text, link_problems = rewrite_links(text, path, pages)
        problems += link_problems
        name = os.path.join("pages", path)
        os.makedirs(os.path.dirname(os.path.join(WORK, name)), exist_ok=True)
        with open(os.path.join(WORK, name), "w", encoding="utf-8") as f:
            f.write(text)
        calls.append("#chapter(number: %s, level: %d, title: %s, key: %s, markdown: read(%s))" % (
            typst_string(number) if number else "none", depth + 2, typst_string(title),
            typst_string(key_of(path)), typst_string(name)))
    for p in problems:
        print("book-pdf: warning: " + p, file=sys.stderr)

    epoch = os.environ.get("SOURCE_DATE_EPOCH") or git("log", "-1", "--format=%ct") or "0"
    when = datetime.datetime.fromtimestamp(int(epoch), datetime.timezone.utc)
    commit = git("rev-parse", "--short=12", "HEAD") or "unknown"
    if git("status", "--porcelain", "--", "docs", "book", "book.toml", "CONTRIBUTING.md", "SECURITY.md",
           "DISCLAIMER.md", "sdk/docs"):
        commit += " (with changes)"
    ver = version()
    with open(os.path.join(WORK, "book.typ"), "w", encoding="utf-8") as f:
        f.write('#import "/book/pdf/style.typ": book, part, chapter\n')
        f.write("#show: book.with(title: %s, subtitle: %s, version: %s, date: %s, commit: %s, url: %s, paper: %s)\n"
                % tuple(typst_string(s) for s in (
                    "Tome", "A mod loader for Warcraft III", ver, when.strftime("%-d %B %Y"), commit,
                    "https://github.com/reignoforder/tome", args.paper)))
        f.write("\n".join(calls) + "\n")

    output = os.path.abspath(args.output or os.path.join(WORK, "tome-%s.pdf" % ver))
    run = subprocess.run([typst, "compile", "--root", ROOT, "--ignore-system-fonts",
                          "--creation-timestamp", str(epoch), os.path.join(WORK, "book.typ"), output])
    if run.returncode != 0:
        fail("typst failed (its input: %s)" % WORK)
    # Links whose anchor has no heading (they go to the page instead).
    query = subprocess.run([typst, "query", "--root", ROOT, "--ignore-system-fonts", os.path.join(WORK, "book.typ"),
                            "<tome-missing-anchor>", "--field", "value"], capture_output=True, text=True)
    if query.returncode == 0:
        for name in sorted(set(json.loads(query.stdout or "[]"))):
            print("book-pdf: warning: no heading for the link to %s: it goes to the page" % name, file=sys.stderr)
    print("book: %s" % os.path.relpath(output, os.getcwd()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
