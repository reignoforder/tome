// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The language of Tome's own interface (core/i18n.h, docs/translating.md):
// the catalogs compiled into tome.mix (lang/*.json) and the player's own in
// tome/lang/*.json (which replace a built-in one of the same language), and
// the Language setting (core/tome_settings.h) choosing among them.

#include "core/settings.h"
#include "paths.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace tome::language {

// Reads the catalogs, without logging: safe in DllMain (Tome's own folder
// only). Null `paths`: the built-in ones only.
void load(const Paths* paths);

// Logs what load found wrong and the language in use.
void init();

// Whether Tome's menu can show a text (ui_font::can_draw); null: any.
using CanDraw = std::function<bool(std::string_view)>;

// "en" and every catalog's code, with its title for the Language setting
// ("Deutsch (German)"), English first. A name `can_draw` refuses is left
// out for the English one ("Russian" when the font has no Cyrillic).
std::vector<settings::Choice> choices(const CanDraw& can_draw = nullptr);

// What "auto" picks: the language's own name ("English", "Deutsch"), or
// its English name if `can_draw` refuses that.
std::string automatic_name(const CanDraw& can_draw = nullptr);

// Uses the language the setting's value names ("auto": the system's), from
// now on. `log_change`: logs it if it changed (not in DllMain: init does).
void apply(const std::string& setting, bool log_change);

// The code in use ("en", "de").
std::string current_code();

} // namespace tome::language
