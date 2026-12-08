// SPDX-License-Identifier: GPL-3.0-or-later
#include "font_coverage.h"

#include "i18n.h"

#include <tome/utf8.h>

#include <algorithm>

namespace tome::font_coverage {
namespace {

constexpr uint32_t kMaxCodePoint = 0x10FFFF;

uint32_t u16(std::string_view d, size_t at) {
    if (at > d.size() || d.size() - at < 2) return 0;
    return static_cast<uint32_t>(static_cast<uint8_t>(d[at])) << 8 | static_cast<uint8_t>(d[at + 1]);
}

uint32_t u32(std::string_view d, size_t at) {
    if (at > d.size() || d.size() - at < 4) return 0;
    return u16(d, at) << 16 | u16(d, at + 2);
}

bool fits(std::string_view d, size_t at, size_t size) {
    return at <= d.size() && d.size() - at >= size;
}

// The table `tag` of the font, or empty.
std::string_view table(std::string_view font, const char* tag) {
    const uint32_t count = u16(font, 4);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t record = 12 + size_t{i} * 16;
        if (!fits(font, record, 16)) break;
        if (font.compare(record, 4, tag, 4) != 0) continue;
        const uint32_t offset = u32(font, record + 8), length = u32(font, record + 12);
        if (!fits(font, offset, length)) return font.substr(std::min<size_t>(offset, font.size()));
        return font.substr(offset, length);
    }
    return {};
}

// Builds sorted ranges from code points added in increasing order.
struct Builder {
    std::vector<std::pair<uint32_t, uint32_t>>& ranges;
    void add(uint32_t first, uint32_t last) {
        if (!ranges.empty() && ranges.back().second + 1 >= first) {
            ranges.back().second = std::max(ranges.back().second, last);
        } else {
            ranges.emplace_back(first, last);
        }
    }
};

void normalize(std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
    std::sort(ranges.begin(), ranges.end());
    std::vector<std::pair<uint32_t, uint32_t>> merged;
    Builder b{merged};
    for (const auto& r : ranges) b.add(r.first, r.second);
    ranges = std::move(merged);
}

bool read_format4(std::string_view sub, uint32_t glyphs, Coverage& out) {
    const uint32_t seg_count = u16(sub, 6) / 2;
    const size_t ends = 14, starts = ends + 2 * size_t{seg_count} + 2, deltas = starts + 2 * size_t{seg_count},
                 range_offsets = deltas + 2 * size_t{seg_count};
    if (seg_count == 0 || !fits(sub, range_offsets, 2 * size_t{seg_count})) return false;
    // Segments are sorted and don't overlap; a code point is read once even
    // where they do (so a crafted table can't make it slow).
    uint32_t floor = 0;
    for (uint32_t i = 0; i < seg_count; ++i) {
        const uint32_t end = u16(sub, ends + 2 * i), start = u16(sub, starts + 2 * i);
        const uint32_t delta = u16(sub, deltas + 2 * i), range_offset = u16(sub, range_offsets + 2 * i);
        if (start > end || end < floor) continue;
        const size_t range_at = range_offsets + 2 * size_t{i};
        const uint32_t first = std::max(start, floor);
        floor = end + 1;
        for (uint32_t c = first; c <= end && c < 0xFFFF; ++c) {
            uint32_t glyph;
            if (range_offset == 0) {
                glyph = (c + delta) & 0xFFFF;
            } else {
                const size_t at = range_at + range_offset + 2 * size_t{c - start};
                if (!fits(sub, at, 2)) break;
                glyph = u16(sub, at);
                if (glyph != 0) glyph = (glyph + delta) & 0xFFFF;
            }
            if (glyph != 0 && glyph < glyphs) out.ranges.emplace_back(c, c);
        }
    }
    return true;
}

bool read_format12(std::string_view sub, uint32_t glyphs, Coverage& out) {
    const uint32_t groups = u32(sub, 12);
    if (!fits(sub, 16, 0) || groups > (sub.size() - 16) / 12) return false;
    for (uint32_t i = 0; i < groups; ++i) {
        const size_t at = 16 + size_t{i} * 12;
        uint32_t first = u32(sub, at), last = std::min(u32(sub, at + 4), kMaxCodePoint);
        uint32_t glyph = u32(sub, at + 8);
        if (first > last || glyph >= glyphs) continue;
        if (glyph == 0) {  // the first code point gets glyph 0: missing
            if (first == last) continue;
            ++first;
            glyph = 1;
        }
        // Glyphs past the font's count are missing.
        const uint64_t room = uint64_t{glyphs} - glyph;
        if (room == 0) continue;  // glyph 0 was the font's only one
        if (uint64_t{last} - first >= room) last = static_cast<uint32_t>(first + room - 1);
        out.ranges.emplace_back(first, last);
    }
    return true;
}

} // namespace

bool Coverage::has(uint32_t code_point) const {
    auto it = std::upper_bound(ranges.begin(), ranges.end(), code_point,
                               [](uint32_t cp, const std::pair<uint32_t, uint32_t>& r) { return cp < r.first; });
    return it != ranges.begin() && code_point <= std::prev(it)->second;
}

size_t Coverage::missing(const std::vector<uint32_t>& needed) const {
    size_t count = 0;
    for (uint32_t cp : needed) count += has(cp) ? 0 : 1;
    return count;
}

bool read(std::string_view font, Coverage& out, std::string& error) {
    out.ranges.clear();
    const uint32_t version = u32(font, 0);
    if (version != 0x00010000 && version != 0x4F54544F /* OTTO */ && version != 0x74727565 /* true */) {
        error = "not a TrueType or OpenType font";
        return false;
    }
    const std::string_view cmap = table(font, "cmap");
    const std::string_view maxp = table(font, "maxp");
    if (cmap.empty() || maxp.size() < 6) {
        error = "no cmap or maxp table";
        return false;
    }
    const uint32_t glyphs = u16(maxp, 4);
    // FreeType's FT_Select_Charmap(FT_ENCODING_UNICODE): a full (format 12)
    // Unicode subtable if there is one, else the first Unicode one.
    std::string_view chosen;
    uint32_t chosen_format = 0;
    const uint32_t count = u16(cmap, 2);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t record = 4 + size_t{i} * 8;
        if (!fits(cmap, record, 8)) break;
        const uint32_t platform = u16(cmap, record), encoding = u16(cmap, record + 2);
        const uint32_t offset = u32(cmap, record + 4);
        const bool unicode = platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10));
        if (!unicode || !fits(cmap, offset, 4)) continue;
        const uint32_t format = u16(cmap, offset);
        if (format != 4 && format != 12) continue;
        const size_t length = format == 4 ? u16(cmap, offset + 2) : u32(cmap, offset + 4);
        const std::string_view sub = cmap.substr(offset, std::min(length, cmap.size() - offset));
        if (format == 12 && chosen_format != 12) {
            chosen = sub;
            chosen_format = 12;
        } else if (chosen_format == 0) {
            chosen = sub;
            chosen_format = format;
        }
    }
    bool ok = chosen_format == 12 ? read_format12(chosen, glyphs, out)
              : chosen_format == 4 ? read_format4(chosen, glyphs, out)
                                   : false;
    if (!ok) {
        out.ranges.clear();
        error = chosen_format ? "its Unicode cmap is damaged" : "no Unicode cmap (format 4 or 12)";
        return false;
    }
    normalize(out.ranges);
    return true;
}

void add_code_points(std::string_view text, std::vector<uint32_t>& out) {
    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = 0;
        i += tome_utf8_decode(text.data() + i, text.size() - i, &cp);
        if (cp >= 0x20 && cp != 0x7F) out.push_back(cp);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

std::vector<uint32_t> catalog_code_points(const i18n::Catalog& catalog) {
    std::string all = catalog.name;
    for (const auto& [english, forms] : catalog.strings) {
        for (const std::string& form : forms) all += form;
    }
    std::vector<uint32_t> out;
    add_code_points(all, out);
    return out;
}

int choose(const Coverage* current, const std::vector<const Coverage*>& candidates,
           const std::vector<uint32_t>& needed) {
    if (!current) return -1;
    size_t best_missing = current->missing(needed);
    int best = -1;
    for (size_t i = 0; i < candidates.size() && best_missing > 0; ++i) {
        if (!candidates[i]) continue;
        const size_t m = candidates[i]->missing(needed);
        if (m < best_missing) {
            best_missing = m;
            best = static_cast<int>(i);
        }
    }
    return best;
}

} // namespace tome::font_coverage
