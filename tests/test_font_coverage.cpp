// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/font_coverage.h"
#include "core/i18n.h"
#include "test.h"

#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace tome;
using font_coverage::Coverage;

namespace {

std::string be16(uint32_t v) {
    return {char(v >> 8 & 0xff), char(v & 0xff)};
}

std::string be32(uint32_t v) {
    return be16(v >> 16) + be16(v & 0xffff);
}

// An sfnt file with these tables (checksums left 0: nothing reads them).
std::string sfnt(const std::vector<std::pair<std::string, std::string>>& tables) {
    std::string head = be32(0x00010000) + be16(uint32_t(tables.size())) + be16(0) + be16(0) + be16(0);
    std::string body;
    size_t offset = 12 + 16 * tables.size();
    for (const auto& [tag, data] : tables) {
        head += tag + be32(0) + be32(uint32_t(offset + body.size())) + be32(uint32_t(data.size()));
        body += data;
    }
    return head + body;
}

std::string maxp(uint32_t glyphs) {
    return be32(0x00005000) + be16(glyphs);
}

struct Segment {
    uint32_t start, end, delta;
    std::vector<uint16_t> glyphs;  // empty: glyph = code + delta
};

std::string format4(const std::vector<Segment>& segs) {
    const uint32_t n = uint32_t(segs.size());
    std::string ends, starts, deltas, offsets, glyph_array;
    uint32_t glyphs_before = 0;
    for (uint32_t i = 0; i < n; ++i) {
        ends += be16(segs[i].end);
        starts += be16(segs[i].start);
        deltas += be16(segs[i].delta);
        if (segs[i].glyphs.empty()) {
            offsets += be16(0);
        } else {
            offsets += be16(2 * (n - i) + 2 * glyphs_before);
            for (uint16_t g : segs[i].glyphs) glyph_array += be16(g);
            glyphs_before += uint32_t(segs[i].glyphs.size());
        }
    }
    std::string body = be16(2 * n) + be16(0) + be16(0) + be16(0) + ends + be16(0) + starts + deltas + offsets + glyph_array;
    return be16(4) + be16(uint32_t(6 + body.size())) + be16(0) + body;
}

std::string format12(const std::vector<std::vector<uint32_t>>& groups) {
    std::string body;
    for (const auto& g : groups) body += be32(g[0]) + be32(g[1]) + be32(g[2]);
    return be16(12) + be16(0) + be32(uint32_t(16 + body.size())) + be32(0) + be32(uint32_t(groups.size())) + body;
}

// A cmap with (platform, encoding, subtable) entries.
std::string cmap(const std::vector<std::tuple<uint32_t, uint32_t, std::string>>& subs) {
    std::string head = be16(0) + be16(uint32_t(subs.size())), body;
    const size_t base = 4 + 8 * subs.size();
    for (const auto& [platform, encoding, data] : subs) {
        head += be16(platform) + be16(encoding) + be32(uint32_t(base + body.size()));
        body += data;
    }
    return head + body;
}

// 'A'-'C' by delta (glyphs 1-3); U+0410-0412 through the glyph array: 5,
// 0 (missing), 9 (past the 8 glyphs: missing); the 0xFFFF end segment.
std::string latin_cyrillic_format4() {
    return format4({{0x41, 0x43, 0x10000 - 0x40, {}}, {0x410, 0x412, 0, {5, 0, 9}}, {0xFFFF, 0xFFFF, 1, {}}});
}

} // namespace

TEST(font_coverage_format4) {
    std::string font = sfnt({{"cmap", cmap({{3, 1, latin_cyrillic_format4()}})}, {"maxp", maxp(8)}});
    Coverage c;
    std::string error;
    CHECK(font_coverage::read(font, c, error));
    CHECK(c.has('A') && c.has('B') && c.has('C'));
    CHECK(!c.has('@') && !c.has('D'));
    CHECK(c.has(0x410));
    CHECK(!c.has(0x411));  // glyph 0
    CHECK(!c.has(0x412));  // glyph 9 of 8
    CHECK(!c.has(0xFFFF));
    CHECK_EQ(c.ranges.size(), size_t{2});
    CHECK_EQ(c.missing({'A', 'C', 0x410, 0x411, 0x4E00}), size_t{2});
}

TEST(font_coverage_prefers_format12) {
    // FreeType takes the full (format 12) Unicode cmap over the BMP one.
    std::string font = sfnt({{"maxp", maxp(10)},
                             {"cmap", cmap({{3, 1, latin_cyrillic_format4()},
                                            {3, 10, format12({{0x4E00, 0x4E02, 0}, {0x1F600, 0x1F6FF, 5}})}})}});
    Coverage c;
    std::string error;
    CHECK(font_coverage::read(font, c, error));
    CHECK(!c.has('A'));
    CHECK(!c.has(0x4E00));  // glyph 0
    CHECK(c.has(0x4E01) && c.has(0x4E02));
    CHECK(c.has(0x1F600) && c.has(0x1F604));
    CHECK(!c.has(0x1F605));  // glyph 10 of 10
}

TEST(font_coverage_rejects) {
    Coverage c;
    std::string error;
    CHECK(!font_coverage::read("", c, error));
    CHECK(!font_coverage::read("not a font at all", c, error));
    // Only a Macintosh cmap: FreeType's Unicode charmap isn't there.
    CHECK(!font_coverage::read(sfnt({{"cmap", cmap({{1, 0, latin_cyrillic_format4()}})}, {"maxp", maxp(8)}}), c, error));
    CHECK(c.ranges.empty());
    CHECK(!font_coverage::read(sfnt({{"maxp", maxp(8)}}), c, error));
    // Every truncation of a good font reads or fails without reading past it.
    std::string font = sfnt({{"maxp", maxp(10)},
                             {"cmap", cmap({{3, 1, latin_cyrillic_format4()}, {0, 4, format12({{0x20, 0x7E, 1}})}})}});
    for (size_t n = 0; n <= font.size(); ++n) font_coverage::read(std::string_view(font).substr(0, n), c, error);
    CHECK(font_coverage::read(font, c, error));
    CHECK(c.has(0x20) && !c.has(0x7E));  // glyphs 1-95 of 10: 0x20-0x28
    CHECK(c.has(0x28) && !c.has(0x29));
}

TEST(font_coverage_overlapping_segments) {
    // Segments that overlap (a crafted table) read each code point once.
    std::vector<Segment> segs;
    for (int i = 0; i < 200; ++i) segs.push_back({0x0000, 0xFFFE, 1, {}});
    segs.push_back({0xFFFF, 0xFFFF, 1, {}});
    Coverage c;
    std::string error;
    CHECK(font_coverage::read(sfnt({{"cmap", cmap({{0, 3, format4(segs)}})}, {"maxp", maxp(0xFFFF)}}), c, error));
    CHECK(c.has(0x20) && c.has(0xFFFD));
}

TEST(font_coverage_code_points) {
    std::vector<uint32_t> cps;
    font_coverage::add_code_points("Да\nда {0}", cps);
    // Sorted, unique, without the line break.
    CHECK_EQ(cps, (std::vector<uint32_t>{' ', '0', '{', '}', 0x414, 0x430, 0x434}));
    i18n::Catalog catalog;
    catalog.name = "中文";
    catalog.strings["{0} keybinds"] = {"{0} 个"};
    cps = font_coverage::catalog_code_points(catalog);
    CHECK_EQ(cps, (std::vector<uint32_t>{' ', '0', '{', '}', 0x4E2A, 0x4E2D, 0x6587}));
}

TEST(font_coverage_choose) {
    Coverage latin, cyrillic, cjk;
    latin.ranges = {{0x20, 0xFF}};
    cyrillic.ranges = {{0x20, 0x17F}, {0x400, 0x45F}};
    cjk.ranges = {{0x20, 0x7E}, {0x400, 0x44F}, {0x4E00, 0x9FFF}};
    const std::vector<uint32_t> german = {'a', 0xE4}, russian = {'a', 0x430, 0x451}, chinese = {'a', 0x4E2D};
    CHECK_EQ(font_coverage::choose(&latin, {&cyrillic, &cjk}, german), -1);
    CHECK_EQ(font_coverage::choose(&latin, {&cyrillic, &cjk}, russian), 0);
    CHECK_EQ(font_coverage::choose(&latin, {&cyrillic, &cjk}, chinese), 1);
    CHECK_EQ(font_coverage::choose(&latin, {nullptr, &cjk}, russian), 1);  // lacks ё, but less than Latin
    CHECK_EQ(font_coverage::choose(&latin, {nullptr, nullptr}, russian), -1);
    CHECK_EQ(font_coverage::choose(nullptr, {&cyrillic}, russian), -1);  // the game's own font unknown: keep it
    CHECK_EQ(font_coverage::choose(&cjk, {&latin}, german), 0);
    CHECK_EQ(font_coverage::choose(&latin, {&cjk}, {0x10000}), -1);  // none lacks fewer
}
