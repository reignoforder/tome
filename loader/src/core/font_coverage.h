// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Which characters a TrueType font has (its Unicode cmap), so Tome can give
// its own frames a font that draws the current language (ui_font.h,
// docs/translating.md). The game draws a character through FreeType's
// Unicode charmap and leaves it out when the font has no glyph for it:
// Friz Quadrata, the English game's font, has no Cyrillic or Chinese.
//
// The fonts come from the game's archives, which a map can override, so
// the parser takes any bytes (fuzz/fuzz_font.cpp).

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tome::i18n {
struct Catalog;
}

namespace tome::font_coverage {

// The code points a font has a glyph for.
struct Coverage {
    // Inclusive, sorted, disjoint and not adjacent.
    std::vector<std::pair<uint32_t, uint32_t>> ranges;

    bool has(uint32_t code_point) const;
    // How many of `needed` (sorted, unique) it lacks.
    size_t missing(const std::vector<uint32_t>& needed) const;
};

// Reads a TrueType/OpenType font's Unicode cmap (format 4 or 12, as
// FreeType picks it: a format 12 one first) and keeps the code points
// whose glyph is neither 0 nor past the font's glyph count. False, with
// `error`, if it isn't a font or has no Unicode cmap it can read.
bool read(std::string_view font, Coverage& out, std::string& error);

// Adds the code points of UTF-8 `text` to `out` (sorted and unique after),
// skipping control characters (line breaks), which aren't drawn.
void add_code_points(std::string_view text, std::vector<uint32_t>& out);

// What a catalog shows: its name and every translation.
std::vector<uint32_t> catalog_code_points(const i18n::Catalog& catalog);

// The font for text needing `needed`: -1 for `current` if it lacks none of
// them (or isn't known: null), else the index of the candidate lacking the
// fewest (the first of equals), if that's fewer than `current` lacks. Null
// candidates (fonts that couldn't be read) are skipped.
int choose(const Coverage* current, const std::vector<const Coverage*>& candidates,
           const std::vector<uint32_t>& needed);

} // namespace tome::font_coverage
