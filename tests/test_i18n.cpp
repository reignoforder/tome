// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/embedded_languages.h"
#include "core/i18n.h"
#include "core/mod_menu_model.h"
#include "core/tome_settings.h"
#include "test.h"

#include <memory>
#include <string>
#include <vector>

using namespace tome;

namespace {

std::shared_ptr<const i18n::Catalog> catalog(const char* text) {
    auto c = std::make_shared<i18n::Catalog>();
    std::vector<std::string> errors, warnings;
    CHECK(i18n::parse_catalog_text(text, *c, errors, warnings));
    CHECK(errors.empty());
    CHECK(warnings.empty());
    return c;
}

// Sets a catalog for one test and puts English back after it.
struct UseCatalog {
    explicit UseCatalog(std::shared_ptr<const i18n::Catalog> c) { i18n::set_current(std::move(c)); }
    ~UseCatalog() { i18n::set_current(nullptr); }
};

} // namespace

TEST(i18n_normalize_code) {
    CHECK_EQ(i18n::normalize_code("de"), std::string("de"));
    CHECK_EQ(i18n::normalize_code("pt_br"), std::string("pt-BR"));
    CHECK_EQ(i18n::normalize_code("PT-br"), std::string("pt-BR"));
    CHECK_EQ(i18n::normalize_code("zh-hans-cn"), std::string("zh-Hans-CN"));
    CHECK_EQ(i18n::normalize_code("es-419"), std::string("es-419"));
    CHECK(i18n::normalize_code("").empty());
    CHECK(i18n::normalize_code("d").empty());
    CHECK(i18n::normalize_code("de-").empty());
    CHECK(i18n::normalize_code("de DE").empty());
    CHECK(i18n::normalize_code("1e").empty());
    CHECK(i18n::normalize_code("../x").empty());
}

TEST(i18n_plural_rules) {
    CHECK_EQ(i18n::plural_forms("de").size(), size_t(2));
    CHECK_EQ(i18n::plural_index("de", 1), size_t(0));
    CHECK_EQ(i18n::plural_index("de", 0), size_t(1));
    CHECK_EQ(i18n::plural_index("de", 2), size_t(1));
    CHECK_EQ(i18n::plural_index("fr", 0), size_t(0));
    CHECK_EQ(i18n::plural_index("pt-BR", 0), size_t(0));
    CHECK_EQ(i18n::plural_index("pt-PT", 0), size_t(1));
    CHECK_EQ(i18n::plural_forms("ru").size(), size_t(3));
    const size_t ru[][2] = {{1, 0}, {21, 0}, {11, 2}, {2, 1}, {4, 1}, {22, 1}, {12, 2}, {14, 2}, {5, 2}, {0, 2}, {111, 2}};
    for (const auto& [n, form] : ru) CHECK_EQ(i18n::plural_index("ru", n), form);
    CHECK_EQ(i18n::plural_index("pl", 1), size_t(0));
    CHECK_EQ(i18n::plural_index("pl", 21), size_t(2));  // unlike Russian
    CHECK_EQ(i18n::plural_index("pl", 22), size_t(1));
    CHECK_EQ(i18n::plural_index("cs", 3), size_t(1));
    CHECK_EQ(i18n::plural_index("cs", 22), size_t(2));
    CHECK_EQ(i18n::plural_forms("zh-CN").size(), size_t(1));
    CHECK_EQ(i18n::plural_index("zh-CN", 5), size_t(0));
}

TEST(i18n_format) {
    CHECK_EQ(i18n::format("{0} of {1}", {"a", "b"}), std::string("a of b"));
    CHECK_EQ(i18n::format("{1} before {0}", {"a", "b"}), std::string("b before a"));
    CHECK_EQ(i18n::format("{2} {x} {", {"a"}), std::string("{2} {x} {"));  // left as they are
    CHECK_EQ(i18n::format("{0}{0}", {"ab"}), std::string("abab"));
    CHECK_EQ(i18n::placeholders("{0} and {2}"), 5u);
    CHECK_EQ(i18n::placeholders("{a} {"), 0u);
}

TEST(i18n_tr_and_plurals) {
    auto c = catalog(R"({"language": "ru", "name": "Русский", "strings": {
        "Enable": "Включить",
        "{0} installed, {1} active": "Установлено: {0}, включено: {1}",
        "{0} keybinds": ["{0} клавиша", "{0} клавиши", "{0} клавиш"],
        "{1} apply their changes": ["{1}: изменения", "{1}: изменения", "{1}: изменения"]}})");
    CHECK_EQ(i18n::tr(c.get(), "Enable"), std::string("Включить"));
    CHECK_EQ(i18n::tr(c.get(), "Disable"), std::string("Disable"));  // missing: English
    CHECK_EQ(i18n::tr(nullptr, "Enable"), std::string("Enable"));
    CHECK_EQ(i18n::tr_n(c.get(), "{0} keybind", "{0} keybinds", 1), std::string("1 клавиша"));
    CHECK_EQ(i18n::tr_n(c.get(), "{0} keybind", "{0} keybinds", 3), std::string("3 клавиши"));
    CHECK_EQ(i18n::tr_n(c.get(), "{0} keybind", "{0} keybinds", 11), std::string("11 клавиш"));
    CHECK_EQ(i18n::tr_n(nullptr, "{0} keybind", "{0} keybinds", 1), std::string("1 keybind"));
    CHECK_EQ(i18n::tr_n(nullptr, "{0} keybind", "{0} keybinds", 2), std::string("2 keybinds"));
    CHECK_EQ(i18n::tr_n(c.get(), "{1} applies its changes", "{1} apply their changes", 2, {"A, B"}),
             std::string("A, B: изменения"));
    {
        UseCatalog use(c);
        CHECK_EQ(i18n::tr("{0} installed, {1} active", {"3", "2"}), std::string("Установлено: 3, включено: 2"));
        CHECK(i18n::current() == c.get());
    }
    CHECK(i18n::current() == nullptr);
    CHECK_EQ(i18n::tr("{0} installed, {1} active", {"3", "2"}), std::string("3 installed, 2 active"));
}

// Entries that can't be used are left out, each with a warning; the rest stay.
TEST(i18n_catalog_problems) {
    i18n::Catalog c;
    std::vector<std::string> errors, warnings;
    CHECK(i18n::parse_catalog_text(R"({"language": "de", "strings": {
        "Good": "Gut",
        "{0} installed": "installiert",
        "Plain": "{0} extra",
        "{0} keybinds": ["{0} Taste"],
        "Number": 5,
        "Mixed": ["a", 1]}})",
                                   c, errors, warnings));
    CHECK(errors.empty());
    CHECK_EQ(c.strings.size(), size_t(1));
    CHECK_EQ(i18n::tr(&c, "Good"), std::string("Gut"));
    CHECK_EQ(i18n::tr(&c, "Plain"), std::string("Plain"));
    CHECK_EQ(warnings.size(), size_t(5));
    CHECK_EQ(c.name, std::string("de"));  // the code when it has no name

    // A plural form may leave out the count, but not the other values.
    CHECK(i18n::parse_catalog_text(R"({"language": "de", "strings": {
        "{1} apply": ["eins: {1}", "{0} und {1}"],
        "{1} lose": ["{0}", "{0} {1}"]}})",
                                   c, errors, warnings));
    CHECK_EQ(c.strings.size(), size_t(1));
    CHECK_EQ(i18n::tr_n(&c, "{1} applies", "{1} apply", 1, {"x"}), std::string("eins: x"));

    for (const char* bad : {"[]", R"({"strings": {}})", R"({"language": "x y", "strings": {}})",
                            R"({"language": "de"})", R"({"language": "de", "strings": []})", "{"}) {
        errors.clear();
        CHECK(!i18n::parse_catalog_text(bad, c, errors, warnings));
        CHECK(!errors.empty());
    }
}

TEST(i18n_choose) {
    const std::vector<std::string> available{"de", "pt-BR", "zh-CN", "zh-TW", "ru"};
    // The setting wins when a catalog has it.
    CHECK_EQ(i18n::choose("ru", available, {"de-DE"}), std::string("ru"));
    CHECK_EQ(i18n::choose("en", available, {"de-DE"}), std::string("en"));
    CHECK_EQ(i18n::choose("pt_br", available, {}), std::string("pt-BR"));
    // auto, or a language that's gone: the system's.
    CHECK_EQ(i18n::choose("auto", available, {"de-AT"}), std::string("de"));
    CHECK_EQ(i18n::choose("", available, {"de-DE"}), std::string("de"));
    CHECK_EQ(i18n::choose("fr", available, {"de-DE"}), std::string("de"));
    CHECK_EQ(i18n::choose("auto", available, {"pt-PT"}), std::string("pt-BR"));
    CHECK_EQ(i18n::choose("auto", available, {"zh-Hans-CN"}), std::string("zh-CN"));
    CHECK_EQ(i18n::choose("auto", available, {"zh-SG"}), std::string("zh-CN"));
    CHECK_EQ(i18n::choose("auto", available, {"zh-HK"}), std::string("zh-TW"));
    CHECK_EQ(i18n::choose("auto", available, {"zh-Hant"}), std::string("zh-TW"));
    // In the order the player prefers them; English before a later one.
    CHECK_EQ(i18n::choose("auto", available, {"fr-FR", "ru-RU"}), std::string("ru"));
    CHECK_EQ(i18n::choose("auto", available, {"en-US", "de-DE"}), std::string("en"));
    CHECK_EQ(i18n::choose("auto", available, {"fr-FR"}), std::string("en"));
    CHECK_EQ(i18n::choose("auto", {}, {"de-DE"}), std::string("en"));
}

// Every catalog built into tome.mix reads without a warning (tools/i18n.py
// checks its texts against the code).
TEST(i18n_built_in_catalogs) {
    CHECK(language::kEmbeddedLanguageCount > 0);
    for (size_t i = 0; i < language::kEmbeddedLanguageCount; ++i) {
        i18n::Catalog c;
        std::vector<std::string> errors, warnings;
        const bool ok = i18n::parse_catalog_text(language::kEmbeddedLanguages[i].text, c, errors, warnings);
        CHECK(ok);
        for (const std::string& w : warnings) test::fail(__FILE__, __LINE__, language::kEmbeddedLanguages[i].name + (": " + w));
        CHECK(c.language != "en");
        CHECK(!c.name.empty() && c.name != c.language);
        CHECK(!c.english_name.empty());
        // The file is named after its language.
        CHECK_EQ(std::string(language::kEmbeddedLanguages[i].name), c.language + ".json");
    }
}

TEST(i18n_menu_in_another_language) {
    UseCatalog use(catalog(R"j({"language": "de", "name": "Deutsch", "strings": {
        "Mods": "Mods", "{0} installed, {1} active": "{0} installiert, {1} aktiv",
        "Enable": "Aktivieren", "Details": "Details", "Done": "Fertig",
        "{0} keybinds": ["{0} Taste", "{0} Tasten"], "Restart Now": "Jetzt neu starten",
        "{1} apply their changes after Warcraft III restarts. Restart now?": ["{1} eins", "{1} mehrere"],
        "Language": "Sprache", "Automatic ({0})": "Automatisch ({0})", "Widescreen": "Breitbild",
        "On": "An", "Patch: {0}": "Korrektur: {0}"}})j"));
    menu::Data data;
    ModStatus m;
    m.folder = m.id = "hello";
    m.state = "disabled";
    data.mods.push_back(m);
    menu::State state;
    menu::View v = menu::build(state, data, 4);
    CHECK_EQ(v.summary, std::string("1 installiert, 0 aktiv"));
    CHECK_EQ(v.rows[0].button, std::string("Aktivieren"));
    CHECK_EQ(v.footer[3], std::string("Fertig"));
    CHECK_EQ(v.footer[2], std::string("Tome"));

    state.page = menu::Page::Keybinds;
    v = menu::build(state, data, 4);
    CHECK_EQ(v.summary, std::string("0 Tasten"));

    popup::Spec p = menu::restart_prompt({"A"}, false);
    CHECK_EQ(p.text, std::string("A eins"));
    CHECK_EQ(p.options[0], std::string("Jetzt neu starten"));
    CHECK_EQ(p.options[1], std::string("Later"));  // not translated: English

    // Tome's own settings: the language's first, with its own name kept.
    settings::Schema s = tome_settings::translated(tome_settings::with_language(
        tome_settings::with_patches(tome_settings::schema(), {{"blp-guard", "refuses malformed BLP textures", ""}}),
        {{"en", "English"}, {"de", "Deutsch (German)"}}, "Deutsch"));
    CHECK_EQ(s.settings[0].key, std::string(tome_settings::kLanguage));
    CHECK_EQ(s.settings[0].title, std::string("Sprache (Language)"));
    CHECK_EQ(s.settings[0].choices.size(), size_t(3));
    CHECK_EQ(s.settings[0].choices[0].title, std::string("Automatisch (Deutsch)"));
    CHECK_EQ(s.settings[0].choices[2].title, std::string("Deutsch (German)"));
    CHECK_EQ(s.find("widescreen")->title, std::string("Breitbild"));
    CHECK_EQ(s.find("patch.blp-guard")->title, std::string("Korrektur: blp-guard"));
    CHECK_EQ(s.find("update_check")->title, std::string("Check for Updates"));

    menu::Data with_settings;
    with_settings.tome.settings = s;
    std::vector<std::string> warnings;
    with_settings.tome.settings_values = settings::load_values(s, json::Value::object(), warnings);
    CHECK_EQ(with_settings.tome.settings_values.find("language")->as_string(), std::string("auto"));
    state.page = menu::Page::TomeSettings;
    v = menu::build(state, with_settings, 8);
    CHECK_EQ(v.rows[2].name, std::string("Breitbild"));
    CHECK_EQ(v.rows[2].button, std::string("An"));
}
