// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The font of Tome's own frames (the mod menu, popups), so they draw the
// current language's letters (docs/translating.md, "Which languages work").
//
// The game draws a frame's text in the font its definition names
// (FrameFont "MasterFont": a skin key, Fonts\FRIZQT__.TTF on the English
// game) and leaves out each character the font has no glyph for. Friz
// Quadrata has Western European letters only, but the game's archives hold
// other fonts (Nimrod MT: Latin and Cyrillic; Song Light: Chinese and
// Cyrillic). While Tome makes its own frames (Scope), the skin lookup that
// gives a definition its font file (FrameDef::SkinString) answers with the
// first of those that has every letter of the current catalog, if the
// skin's own font lacks some (core/font_coverage.h). The game's own frames,
// and Tome's in English or German, keep the skin's font.

#include "core/mappings.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace tome::ui_font {

// Points FrameDef::SkinString's call to Skin::GetString at Tome's check.
// False, with `report`, if the build doesn't map it (Tome's frames then
// keep the game's font) or the call isn't what the mapping says.
bool install(uintptr_t game_base, const BuildMappings& build, std::string& report);

// While one exists, frames made from definitions are Tome's own (main
// thread; nests).
class Scope {
public:
    Scope();
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

// The font file Tome's frames get for the current language in place of
// the skin's MasterFont: that font itself if it has every letter, or if
// install failed (Tome's frames then always get it).
std::string current();

// Gives a text frame Tome made the font `file` at its size and flags
// (after a language change). False if it isn't a text frame with a font
// of its own, or the build doesn't map what that needs.
bool set_font(void* text_frame, const std::string& file);

// Whether Tome's frames can draw every character of `text` in the current
// font (if it can't be read: whether it's all Latin-1).
bool can_draw(std::string_view text);

} // namespace tome::ui_font
