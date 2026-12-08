// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Translations of Tome's own interface (the mod menu, Tome's settings, its
// popups): docs/translating.md.
//
// The English text is the key, as in gettext: code writes tr("Enable"), and
// a language's catalog (lang/<code>.json, compiled into tome.mix; or
// tome/lang/<code>.json, which replaces a built-in one of the same code)
// maps it to that language. Text a catalog doesn't have stays English, so a
// half-done translation still works.
//
//   {
//     "language": "de",              BCP 47 code: "de", "pt-BR", "zh-CN"
//     "name": "Deutsch",             in the language itself (the Language setting)
//     "english_name": "German",
//     "translators": ["..."],        optional, shown nowhere yet
//     "strings": {
//       "Enable": "Aktivieren",
//       "{0} installed, {1} active": "{0} installiert, {1} aktiv",
//       "{0} keybinds": ["{0} Tastenkürzel", "{0} Tastenkürzel"]
//     }
//   }
//
// {0}, {1}... stand for values filled in by the code; a translation must
// use the same ones as its English text or it's left out (warning). A text
// that depends on a count (tr_n) is keyed by its English plural and has an
// array of the language's plural forms, in the order plural_forms() gives.
// Logs stay English: tests and bug reports read them.

#include "json.h"

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tome::i18n {

struct Catalog {
    std::string language;      // normalized code (normalize_code)
    std::string name;          // in the language itself
    std::string english_name;
    std::vector<std::string> translators;
    // English text -> its translation; plural entries have every form.
    std::unordered_map<std::string, std::vector<std::string>> strings;
};

// Reads a catalog. False (with errors) if it can't be used at all: not an
// object, no "language", "strings" not an object. Entries that can't be
// used (not a string or an array of strings, the wrong number of plural
// forms, other placeholders than their English text) are left out with a
// warning each.
bool parse_catalog(const json::Value& root, Catalog& out, std::vector<std::string>& errors,
                   std::vector<std::string>& warnings);
bool parse_catalog_text(std::string_view text, Catalog& out, std::vector<std::string>& errors,
                        std::vector<std::string>& warnings);

// "pt_br" and "PT-br" -> "pt-BR", "zh-hans-cn" -> "zh-Hans-CN": lowercase
// language, title-case script, uppercase region. "" if it isn't one.
std::string normalize_code(std::string_view code);

// The plural categories language `code` has (CLDR names: "one", "few",
// "many", "other"), in the order its catalog lists the forms.
std::vector<std::string> plural_forms(std::string_view code);

// The form of `code` that count `n` takes: an index into plural_forms().
size_t plural_index(std::string_view code, uint64_t n);

// The language to use: `setting` ("auto" or "" for the system's) if a
// catalog has it, else the first of `system` (the player's languages,
// preferred first, e.g. "de-DE") that one has, also by its base language
// ("de") and Chinese by script (zh-Hans, zh-SG -> zh-CN; zh-Hant, zh-HK,
// zh-MO -> zh-TW); else "en". `available`: the catalogs' codes, normalized.
std::string choose(std::string_view setting, const std::vector<std::string>& available,
                   const std::vector<std::string>& system);

// The catalog in use: null for English. Any thread; set_current keeps every
// catalog it was given alive, so text another thread is reading stays valid.
void set_current(std::shared_ptr<const Catalog> catalog);
const Catalog* current();

// `english` in the current language.
std::string tr(std::string_view english);

// ...with {0}, {1}... replaced by `args`.
std::string tr(std::string_view english, std::initializer_list<std::string_view> args);

// A text that depends on count `n` ({0} is n, {1}... `args`): `one` and
// `other` are English's two forms; `other` is the key.
std::string tr_n(std::string_view one, std::string_view other, uint64_t n,
                 std::initializer_list<std::string_view> args = {});

// The same with an explicit catalog (null: English), for tests and tools.
std::string tr(const Catalog* catalog, std::string_view english);
std::string tr_n(const Catalog* catalog, std::string_view one, std::string_view other, uint64_t n,
                 std::initializer_list<std::string_view> args = {});

// Replaces {0}..{9} in `pattern` with `args` (a missing one stays as it is).
std::string format(std::string_view pattern, std::initializer_list<std::string_view> args);
std::string format(std::string_view pattern, const std::vector<std::string>& args);

// The placeholders `text` uses, as a bit set ({0} is bit 0).
uint32_t placeholders(std::string_view text);

} // namespace tome::i18n
