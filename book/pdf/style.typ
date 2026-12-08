// SPDX-License-Identifier: GPL-3.0-or-later
// The PDF's layout (make book pdf: tools/book-pdf.py). Only Typst's own
// fonts (Libertinus Serif, DejaVu Sans Mono), so the PDF comes out the same
// on every machine (the script passes --ignore-system-fonts).
//
// tools/book-pdf.py writes the book as calls of `part` and `chapter` below:
// parts are outlined level 1 headings, chapters level 2 and the API's
// chapters level 3 (each with its number as a fixed numbering). A chapter's
// page is Markdown (mdBook's, includes expanded), typeset by cmarker; its
// own sections are headings that aren't outlined, at the level Markdown gave
// them (2 for ##). Links between pages arrive as "tome:<label>".

#import "@preview/cmarker:0.1.10"

#let ink = rgb("#1d1a16")
#let accent = rgb("#8a6414")       // dark gold: rules, part and chapter labels
#let heading-ink = rgb("#3b2a0e")
#let link-ink = rgb("#7a3b0c")
#let code-bg = rgb("#f6f3ec")
#let rule-ink = rgb("#d8ccb0")

#let serif = "Libertinus Serif"
#let mono = "DejaVu Sans Mono"

#let ornament(width: 100%) = align(center, box(width: width, {
  set align(horizon)
  grid(columns: (1fr, auto, 1fr), column-gutter: 6pt,
    line(length: 100%, stroke: 0.6pt + accent),
    text(fill: accent, size: 9pt)[◆],
    line(length: 100%, stroke: 0.6pt + accent))
}))

// Whether a part or chapter starts on this page (no running header there).
#let opens-here() = {
  let this = here().page()
  query(heading.where(outlined: true)).any(h => h.location().page() == this)
}

// The chapter (or API chapter) the page is in.
#let current-chapter() = {
  let before = query(heading.where(outlined: true).before(here())).filter(h => h.level >= 2)
  if before.len() == 0 { none } else { before.last().body }
}

#let page-number-of(loc) = {
  let style = loc.page-numbering()
  if style == none { "" } else { numbering(style, ..counter(page).at(loc)) }
}

#let contents() = {
  heading(level: 1, outlined: false, bookmarked: true, numbering: none)[Contents]
  show link: set text(fill: ink)
  context {
    for entry in query(heading.where(outlined: true)) {
      let loc = entry.location()
      let num = if entry.numbering == none { none } else { numbering(entry.numbering, 1) }
      let target = page-number-of(loc)
      if entry.level == 1 {
        v(0.95em, weak: true)
        link(loc, grid(columns: (3.2em, 1fr, auto),
          text(fill: accent, weight: "semibold", smallcaps[#num]),
          text(weight: "semibold", size: 11.5pt, smallcaps(entry.body)),
          text(weight: "semibold", target)))
        v(0.45em, weak: true)
      } else {
        let indent = if entry.level == 2 { 0em } else { 2.2em }
        let width = if entry.level == 2 { 2.2em } else { 2.8em }
        v(0.34em, weak: true)
        link(loc, pad(left: 3.2em + indent, grid(columns: (width, 1fr, auto),
          text(fill: heading-ink, num),
          box(width: 100%)[#entry.body #box(width: 1fr, repeat(gap: 0.35em)[.])],
          h(0.3em) + target)))
      }
    }
  }
}

#let book(title: "", subtitle: "", version: "", date: "", commit: "", url: "", paper: "a4", body) = {
  set document(title: title + " " + version, author: "The Tome contributors",
    description: subtitle)
  set text(font: serif, size: 10.5pt, fill: ink, lang: "en", region: "gb",
    hyphenate: true, number-type: "old-style")
  set par(justify: true, leading: 0.62em, spacing: 0.95em)

  // Code: DejaVu Sans Mono, inline on a light tint, blocks in a framed panel.
  show raw: set text(font: mono, size: 0.8em, number-type: auto)
  // A highlight, not a box: long inline code can still wrap.
  show raw.where(block: false): it => highlight(fill: code-bg, extent: 1.2pt,
    top-edge: 0.9em, bottom-edge: -0.3em, radius: 1.5pt, it)
  show raw.where(block: true): it => {
    set text(size: 7.6pt)
    set par(justify: false, leading: 0.5em)
    // Short blocks stay on one page.
    block(width: 100%, fill: code-bg, inset: (x: 9pt, y: 8pt), radius: 2pt,
      stroke: (left: 2pt + accent.lighten(35%)), breakable: it.lines.len() > 14, it)
  }

  show link: set text(fill: link-ink)

  // Tables: rules only (header, then hairlines), small text, header tinted.
  set table(inset: (x: 5pt, y: 4.2pt), stroke: (x, y) => (
    top: if y == 0 { 0.9pt + heading-ink } else if y == 1 { 0.6pt + heading-ink } else { 0pt },
    bottom: 0.4pt + rule-ink),
    fill: (x, y) => if y == 0 { rgb("#efe7d4") })
  show table: set text(size: 8.8pt, number-type: auto)
  show table: set par(justify: false, leading: 0.5em)
  show table: it => block(width: 100%, it)

  set list(indent: 0.4em, body-indent: 0.55em, marker: ([•], [–], [·]))
  set enum(indent: 0.4em, body-indent: 0.55em)

  show quote.where(block: true): it => block(width: 100%, inset: (left: 11pt, y: 5pt),
    stroke: (left: 2pt + accent), fill: rgb("#faf6ec"), it.body)

  // A chapter's own sections.
  show heading.where(outlined: false): set text(fill: heading-ink, hyphenate: false, number-type: auto)
  show heading.where(outlined: false): set par(justify: false)
  show heading.where(outlined: false, level: 1): it => block(above: 1.8em, below: 0.9em,
    text(size: 15pt, weight: "semibold", it.body))
  show heading.where(outlined: false, level: 2): it => block(above: 1.7em, below: 0.75em, sticky: true, {
    text(size: 14pt, weight: "semibold", it.body)
    v(-0.45em)
    line(length: 100%, stroke: 0.4pt + rule-ink)
  })
  show heading.where(outlined: false, level: 3): it => block(above: 1.4em, below: 0.6em, sticky: true,
    text(size: 11.8pt, weight: "semibold", it.body))
  show heading.where(outlined: false, level: 4): it => block(above: 1.2em, below: 0.5em, sticky: true,
    text(size: 10.5pt, weight: "semibold", style: "italic", it.body))
  show heading.where(outlined: false, level: 5): it => block(above: 1.1em, below: 0.5em, sticky: true,
    text(size: 10.5pt, style: "italic", it.body))

  // Parts: a page of their own.
  show heading.where(outlined: true, level: 1): it => {
    pagebreak(weak: true)
    v(30%)
    align(center, {
      text(size: 12pt, fill: accent, tracking: 0.2em, smallcaps[Part #numbering(it.numbering, 1)])
      v(0.9em)
      text(size: 34pt, weight: "semibold", fill: heading-ink, number-type: "lining", smallcaps(it.body))
      v(1.2em)
      ornament(width: 45%)
    })
    pagebreak(weak: true)
  }

  // Chapters: a new page, the number above the title, a rule below.
  show heading.where(outlined: true): it => {
    if it.level == 1 { return it }
    pagebreak(weak: true)
    v(9%)
    block(below: 2.2em, {
      if it.numbering != none {
        text(size: 11pt, fill: accent, tracking: 0.16em,
          smallcaps[Chapter #numbering(it.numbering, 1)])
        v(0.5em)
      }
      set par(justify: false)
      text(size: if it.level == 2 { 25pt } else { 23pt }, weight: "semibold", fill: heading-ink,
        hyphenate: false, number-type: "lining", it.body)
      v(0.3em)
      line(length: 100%, stroke: 0.9pt + accent)
    })
  }

  set page(paper: paper, margin: (top: 26mm, bottom: 24mm, inside: 25mm, outside: 21mm),
    numbering: none)

  // Cover.
  page(margin: (x: 25mm, y: 30mm), {
    v(22%)
    align(center, {
      text(size: 62pt, weight: "bold", fill: heading-ink, tracking: 0.06em, smallcaps(title))
      v(0.6em)
      ornament(width: 60%)
      v(1.1em)
      text(size: 15pt, fill: heading-ink, subtitle)
      v(0.5em)
      text(size: 11pt, style: "italic", fill: ink.lighten(25%))[Playing with mods · Making mods · How Tome works]
    })
    v(1fr)
    align(center, {
      text(size: 11pt, number-type: "lining")[Version #version]
      linebreak()
      text(size: 9.5pt, fill: ink.lighten(30%), number-type: "lining", date)
      v(2.2em)
      text(size: 8pt, fill: ink.lighten(35%))[An unofficial fan project, not affiliated with or endorsed by
        Blizzard Entertainment. Warcraft is a trademark of Blizzard Entertainment, Inc.]
    })
  })

  // Colophon.
  page({
    v(1fr)
    set text(size: 8.8pt, fill: ink.lighten(15%), number-type: "lining")
    set par(justify: false, spacing: 0.8em)
    [*#title #version* · #date \ Built from commit #raw(commit) of #link(url)[#url.replace("https://", "")].]
    parbreak()
    [Tome is free software: you can redistribute it and modify it under the
    terms of the GNU General Public License, version 3 or (at your option) any
    later version. The SDK is under the MIT license, and what mods are built from
    (templates, API headers, the Rust crates) under MIT No Attribution.]
    parbreak()
    [This book is made from the Markdown pages in the repository's `docs/`
    folder, which are also published as a website, with mdBook,
    mdbook-typst-pdf and Typst. Set in Libertinus Serif and DejaVu Sans Mono.]
  })

  // Contents, numbered in roman.
  set page(numbering: "i", header: none, footer: context align(center,
    text(size: 9pt, number-type: "lining", counter(page).display())))
  counter(page).update(1)
  {
    show heading: it => block(below: 1.6em, {
      text(size: 25pt, weight: "semibold", fill: heading-ink, it.body)
      v(0.3em)
      line(length: 100%, stroke: 0.9pt + accent)
    })
    v(4%)
    contents()
  }

  // The book itself.
  pagebreak(weak: true)
  set page(numbering: "1",
    header: context {
      if opens-here() { return }
      let chapter = current-chapter()
      if chapter == none { return }
      set text(size: 8.6pt, fill: ink.lighten(25%), number-type: "lining")
      grid(columns: (1fr, auto),
        smallcaps(title),
        emph(chapter))
      v(-0.55em)
      line(length: 100%, stroke: 0.4pt + rule-ink)
    },
    footer: context {
      let this = here().page()
      if query(heading.where(outlined: true, level: 1)).any(h => h.location().page() == this) { return }
      align(center, text(size: 9pt, number-type: "lining", counter(page).display()))
    })
  counter(page).update(1)
  body
}

#let part(number, title, key) = [
  #heading(level: 1, outlined: true, bookmarked: true, numbering: (..) => number, title) #label(key)
]

// A link to a label of the book, or to its page if the label isn't there
// (an anchor whose heading id came out differently).
#let book-link(dest, body) = {
  if type(dest) != str or not dest.starts-with("tome:") { return link(dest, body) }
  let name = dest.slice(5)
  let page = name.split("--").first()
  context {
    if query(label(name)).len() > 0 {
      link(label(name), body)
    } else {
      // tools/book-pdf.py lists these: an anchor without its heading.
      [#metadata(name) <tome-missing-anchor>]
      link(label(page), body)
    }
  }
}

#let chapter(number: none, level: 2, title: "", key: "", markdown: "") = {
  [#heading(level: level, outlined: true, bookmarked: true,
    numbering: if number == none { none } else { (..) => number }, title) #label(key)]
  {
    set heading(outlined: false, bookmarked: false)
    cmarker.render(markdown, raw-typst: false, set-document-title: false,
      label-prefix: key + "--", scope: (link: book-link))
  }
}
