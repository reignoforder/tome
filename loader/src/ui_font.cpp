// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui_font.h"

#include "core/font_coverage.h"
#include "core/i18n.h"
#include "core/text.h"
#include "frames.h"
#include "log.h"
#include "patch.h"
#include "storm.h"

#include <map>
#include <memory>
#include <utility>
#include <vector>

// GCC warns that __thiscall/__fastcall on a free function or pointer type is
// ignored, but applies it (see mod_menu.cpp).
#pragma GCC diagnostic ignored "-Wattributes"

namespace tome::ui_font {
namespace {

using SkinGetStringFn = const char*(__fastcall*)(const char* key, const char* section);
using SetFontFn = void(__thiscall*)(void* frame, const char* font, float height, int flags);
using FontHeightFn = float(__thiscall*)(void* frame);
using FontFlagsFn = int(__thiscall*)(void* font);

// Everything here runs on the main thread: the game makes and draws frames there.
SkinGetStringFn g_skin_get_string = nullptr;
SetFontFn g_set_font = nullptr;
FontHeightFn g_font_height = nullptr;
FontFlagsFn g_font_flags = nullptr;
uint32_t g_font_offset = 0;
int g_scope = 0;
bool g_installed = false;  // the skin lookup answers Tome's frames (install)

// Fonts in the game's archives (the English 1.27b's war3.mpq has them all;
// one that can't be read is skipped), in the order Tome prefers them:
// Nimrod MT has Latin and Cyrillic, Song Light Simplified Chinese, Cyrillic
// and kana, DFKGothic Korean, the last two other sets of Chinese.
const char* const kCandidates[] = {"Fonts\\NIM_____.ttf", "Fonts\\dfst-m3u.ttf", "Fonts\\DFHeiMd.ttf",
                                   "Fonts\\tt5500m_.ttf", "Fonts\\dffn_b31.ttf"};
constexpr size_t kMaxFontFile = 32u << 20;

// Fonts read so far, by lowercase file name: null if they can't be read.
std::map<std::string, std::unique_ptr<font_coverage::Coverage>> g_coverage;
// The code points of each catalog used so far (catalogs live for the session).
std::map<const i18n::Catalog*, std::vector<uint32_t>> g_needed;
// What each font is replaced with for each catalog.
std::map<std::pair<const i18n::Catalog*, std::string>, std::string> g_chosen;

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = text::ascii_lower(c);
    return out;
}

bool is_font_file(std::string_view file) {
    if (file.size() < 4) return false;
    const std::string ext = lower(file.substr(file.size() - 4));
    return ext == ".ttf" || ext == ".otf" || ext == ".ttc";
}

const font_coverage::Coverage* coverage(const std::string& file) {
    const std::string key = lower(file);
    auto it = g_coverage.find(key);
    if (it != g_coverage.end()) return it->second.get();
    std::unique_ptr<font_coverage::Coverage> c;
    std::string data, error;
    bool too_large = false;
    if (!storm::init() || !storm::read_file(file.c_str(), data, kMaxFontFile, &too_large)) {
        TOME_INFO("Fonts: %s can't be read from the game's files%s", file.c_str(), too_large ? " (too large)" : "");
    } else {
        c = std::make_unique<font_coverage::Coverage>();
        if (!font_coverage::read(data, *c, error)) {
            TOME_WARN("Fonts: %s: %s", file.c_str(), error.c_str());
            c.reset();
        }
    }
    return g_coverage.emplace(key, std::move(c)).first->second.get();
}

const std::vector<uint32_t>& needed(const i18n::Catalog* catalog) {
    auto it = g_needed.find(catalog);
    if (it == g_needed.end()) it = g_needed.emplace(catalog, font_coverage::catalog_code_points(*catalog)).first;
    return it->second;
}

// The font Tome's frames get in place of `file` for the current catalog.
const std::string& font_for(const std::string& file) {
    const i18n::Catalog* catalog = i18n::current();
    auto key = std::make_pair(catalog, lower(file));
    auto it = g_chosen.find(key);
    if (it != g_chosen.end()) return it->second;
    std::string chosen = file;
    if (catalog) {
        const std::vector<uint32_t>& letters = needed(catalog);
        const font_coverage::Coverage* own = coverage(file);
        if (own && own->missing(letters) > 0) {
            std::vector<const font_coverage::Coverage*> candidates;
            for (const char* c : kCandidates) candidates.push_back(coverage(c));
            const int best = font_coverage::choose(own, candidates, letters);
            if (best >= 0) {
                chosen = kCandidates[best];
                TOME_INFO("Fonts: %s lacks %zu of the letters of Tome's %s text; Tome's frames use %s (lacks %zu)",
                          file.c_str(), own->missing(letters), catalog->language.c_str(), chosen.c_str(),
                          candidates[best]->missing(letters));
            } else {
                TOME_WARN("Fonts: %s lacks %zu of the letters of Tome's %s text, and no font in the game's files "
                          "has more of them",
                          file.c_str(), own->missing(letters), catalog->language.c_str());
            }
        }
    }
    return g_chosen.emplace(std::move(key), std::move(chosen)).first->second;
}

// In place of FrameDef::SkinString's call to Skin::GetString: a font file
// for a frame Tome is making becomes the one for its language.
const char* __fastcall skin_get_string(const char* key, const char* section) {
    const char* value = g_skin_get_string(key, section);
    if (g_scope <= 0 || !value || !is_font_file(value)) return value;
    // The caller copies the value at once; the chosen name stays in g_chosen.
    return font_for(value).c_str();
}

} // namespace

bool install(uintptr_t game_base, const BuildMappings& build, std::string& report) {
    g_skin_get_string = reinterpret_cast<SkinGetStringFn>(game_base + build.ui.skin_get_string);
    const auto& f = build.fonts;
    if (f.text_set_font && f.frame_font_height && f.frame_font_offset && f.font_flags) {
        g_set_font = reinterpret_cast<SetFontFn>(game_base + f.text_set_font);
        g_font_height = reinterpret_cast<FontHeightFn>(game_base + f.frame_font_height);
        g_font_flags = reinterpret_cast<FontFlagsFn>(game_base + f.font_flags);
        g_font_offset = f.frame_font_offset;
    }
    if (!f.skin_string_call) {
        report = "FrameDef::SkinString.call.skin_get_string isn't mapped; Tome's frames keep the game's font";
        return false;
    }
    std::string error;
    if (!patch_call(game_base + f.skin_string_call, game_base + build.ui.skin_get_string,
                    reinterpret_cast<const void*>(&skin_get_string), error)) {
        report = "FrameDef::SkinString.call.skin_get_string: " + error + "; Tome's frames keep the game's font";
        return false;
    }
    g_installed = true;
    report = std::string("Tome's frames get a font with the letters of its language") +
             (g_set_font ? "" : " (when they're made: a language change reaches them on the next screen)");
    return true;
}

Scope::Scope() {
    ++g_scope;
}

Scope::~Scope() {
    --g_scope;
}

std::string current() {
    const char* master = g_skin_get_string ? g_skin_get_string("MasterFont", nullptr) : nullptr;
    if (!master || !*master) return "";
    // Without the hook Tome's frames have the skin's font, whatever the language.
    return g_installed ? font_for(master) : std::string(master);
}

bool set_font(void* text_frame, const std::string& file) {
    if (!g_set_font || file.empty() || !frames::is_text_frame(text_frame)) return false;
    void* font = *reinterpret_cast<void**>(static_cast<char*>(text_frame) + g_font_offset);
    if (!font) return false;
    const float height = g_font_height(text_frame);
    g_set_font(text_frame, file.c_str(), height, g_font_flags(font));
    return true;
}

bool can_draw(std::string_view text) {
    std::vector<uint32_t> letters;
    font_coverage::add_code_points(text, letters);
    const std::string file = current();
    const font_coverage::Coverage* c = file.empty() ? nullptr : coverage(file);
    if (c) return c->missing(letters) == 0;
    for (uint32_t cp : letters) {
        if (cp >= 0x100) return false;
    }
    return true;
}

} // namespace tome::ui_font
