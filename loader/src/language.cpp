// SPDX-License-Identifier: GPL-3.0-or-later
#include "language.h"

#include "core/embedded_languages.h"
#include "core/i18n.h"
#include "core/tome_settings.h"
#include "log.h"
#include "unwind.h"

#include <windows.h>

#include <memory>

namespace tome::language {
namespace {

struct Entry {
    std::shared_ptr<const i18n::Catalog> catalog;
    std::string source;  // "built in" or "tome/lang/<file>"
};

SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<Entry> g_catalogs;      // by code, one per language
std::vector<std::string> g_notes;   // load's warnings, for init to log
std::vector<std::string> g_system;  // the player's languages, preferred first
std::string g_code = "en";
std::string g_why;                  // how g_code was chosen, for the log

// Adds or replaces (a player's file over a built-in catalog) one.
void add(std::string_view text, const std::string& source) {
    auto catalog = std::make_shared<i18n::Catalog>();
    std::vector<std::string> errors, warnings;
    if (!i18n::parse_catalog_text(text, *catalog, errors, warnings)) {
        for (const std::string& e : errors) g_notes.push_back(source + ": " + e + "; not used");
        return;
    }
    for (const std::string& w : warnings) g_notes.push_back(source + ": " + w);
    if (catalog->language == "en") {
        g_notes.push_back(source + ": English is Tome's own text; not used");
        return;
    }
    for (Entry& e : g_catalogs) {
        if (e.catalog->language == catalog->language) {
            e = {std::move(catalog), source};
            return;
        }
    }
    g_catalogs.push_back({std::move(catalog), source});
}

std::vector<std::string> system_languages() {
    std::vector<std::string> out;
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 0) {
        std::wstring buffer(size, L'\0');
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size)) {
            // A list of names, each ended by a null, the list by another.
            for (const wchar_t* p = buffer.c_str(); *p; p += wcslen(p) + 1) out.push_back(narrow(p));
        }
    }
    if (out.empty()) {
        wchar_t name[LOCALE_NAME_MAX_LENGTH];
        if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0)) {
            out.push_back(narrow(name));
        }
    }
    return out;
}

std::vector<std::string> codes_locked() {
    std::vector<std::string> codes;
    for (const Entry& e : g_catalogs) codes.push_back(e.catalog->language);
    return codes;
}

const Entry* find_locked(const std::string& code) {
    for (const Entry& e : g_catalogs) {
        if (e.catalog->language == code) return &e;
    }
    return nullptr;
}

std::string name_locked(const std::string& code, const CanDraw& can_draw) {
    const Entry* e = find_locked(code);
    if (!e) return "English";
    const i18n::Catalog& c = *e->catalog;
    if (can_draw && !c.english_name.empty() && !can_draw(c.name)) return c.english_name;
    return c.name;
}

// Chooses and sets the language for `setting`; true if it changed.
bool apply_locked(const std::string& setting) {
    const std::string code = i18n::choose(setting, codes_locked(), g_system);
    const bool automatic = setting.empty() || setting == tome_settings::kLanguageAuto;
    if (automatic) {
        g_why = "from Windows' language (" + (g_system.empty() ? std::string("unknown") : g_system[0]) + ")";
    } else if (code == i18n::normalize_code(setting)) {
        g_why = "from Tome > Settings";
    } else {
        g_why = "no catalog for \"" + setting + "\" in Tome > Settings, so from Windows' language";
    }
    const Entry* e = find_locked(code);
    const bool changed = code != g_code;
    g_code = code;
    i18n::set_current(e ? e->catalog : nullptr);
    return changed;
}

} // namespace

void load(const Paths* paths) {
    ExclusiveLock hold(g_lock);
    g_catalogs.clear();
    g_notes.clear();
    for (size_t i = 0; i < kEmbeddedLanguageCount; ++i) {
        add(kEmbeddedLanguages[i].text, std::string("built-in ") + kEmbeddedLanguages[i].name);
    }
    if (paths) {
        const std::wstring dir = paths->tome_dir + L"\\lang";
        WIN32_FIND_DATAW fd;
        HANDLE find = FindFirstFileW((dir + L"\\*.json").c_str(), &fd);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                std::string text;
                const std::string source = "tome/lang/" + narrow(fd.cFileName);
                if (read_file(dir + L"\\" + fd.cFileName, text)) add(text, source);
                else g_notes.push_back(source + ": couldn't be read");
            } while (FindNextFileW(find, &fd));
            FindClose(find);
        }
    }
    g_system = system_languages();
}

void init() {
    ExclusiveLock hold(g_lock);
    for (const std::string& note : g_notes) TOME_WARN("Language: %s", note.c_str());
    std::string list;
    for (const Entry& e : g_catalogs) {
        list += (list.empty() ? "" : ", ") + e.catalog->language + " (" + e.source + ", " +
                std::to_string(e.catalog->strings.size()) + " texts)";
    }
    TOME_INFO("Language: %s, %s; catalogs: %s", g_code.c_str(), g_why.c_str(), list.empty() ? "none" : list.c_str());
}

std::vector<settings::Choice> choices(const CanDraw& can_draw) {
    SharedLock hold(g_lock);
    std::vector<settings::Choice> out{{"en", "English"}};
    for (const Entry& e : g_catalogs) {
        const i18n::Catalog& c = *e.catalog;
        std::string title = c.name;
        if (!c.english_name.empty() && c.english_name != c.name) {
            title = can_draw && !can_draw(c.name) ? c.english_name : title + " (" + c.english_name + ")";
        }
        out.push_back({c.language, title});
    }
    return out;
}

std::string automatic_name(const CanDraw& can_draw) {
    SharedLock hold(g_lock);
    return name_locked(i18n::choose(tome_settings::kLanguageAuto, codes_locked(), g_system), can_draw);
}

void apply(const std::string& setting, bool log_change) {
    std::string code, why;
    bool changed;
    {
        ExclusiveLock hold(g_lock);
        changed = apply_locked(setting);
        code = g_code;
        why = g_why;
    }
    if (changed && log_change) TOME_INFO("Language: %s, %s", code.c_str(), why.c_str());
}

std::string current_code() {
    SharedLock hold(g_lock);
    return g_code;
}

} // namespace tome::language
