// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The catalogs in lang/ (Tome's interface in other languages, i18n.h),
// compiled into tome.mix. Generated at configure time by
// cmake/embed_languages.cmake.

#include <cstddef>

namespace tome::language {

struct EmbeddedLanguage {
    const char* name;  // e.g. "de.json"
    const char* text;
};

extern const EmbeddedLanguage kEmbeddedLanguages[];
extern const size_t kEmbeddedLanguageCount;

} // namespace tome::language
