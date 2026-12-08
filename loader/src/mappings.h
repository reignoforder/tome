// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Per-build addresses in game.dll, loaded from the mapping database
// (mappings/*.json, compiled into tome.mix). RVAs: add the module base at runtime.

#include "core/mappings.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

namespace tome {

// Cheap identification from the in-memory PE header only (no file I/O), so it
// can run inside DllMain. The SHA-256 check happens later, off the loader lock.
const BuildMappings* find_build_by_header(HMODULE game);

const BuildMappings* find_build_by_sha256(const char* sha256);

// By the build's community name ("1.27b"): for the fake game image of
// tome_test.dll and tome-check (testing/fake_game.h), which has no file to hash.
const BuildMappings* find_build_by_name(const char* name);

// The mapping of a loaded blizzard.ax build (module "blizzard.ax"), by its
// PE header; null if it isn't one.
const BlizzardAxMappings* find_blizzard_ax_by_header(HMODULE ax);

// Checks the loaded module's code against the build's byte signatures and
// call sites (mappings::verify_code). Memory only, so it can run inside
// DllMain; it must run before Tome patches anything. Each error names a symbol.
bool verify_loaded_build(HMODULE game, const BuildMappings& build, std::vector<std::string>& errors);

// Where a symbol's RVA counts from: game.dll's base, or that of the module
// it names (Symbol::module); 0 if that module isn't loaded. Inline: the
// hook engine's tests compile without the mapping database.
inline uintptr_t symbol_base(const mappings::Symbol& sym, uintptr_t game_base) {
    if (sym.module.empty()) return game_base;
    return reinterpret_cast<uintptr_t>(GetModuleHandleA(sym.module.c_str()));
}

// The modules other than the file's that a build's symbols are in.
inline std::vector<std::string> other_modules(const mappings::Build& build) {
    std::vector<std::string> out;
    for (const mappings::Symbol& sym : build.symbols) {
        if (!sym.module.empty() && std::find(out.begin(), out.end(), sym.module) == out.end()) out.push_back(sym.module);
    }
    return out;
}

// The same for another loaded module and its mapping.
bool verify_loaded_module(HMODULE module, const mappings::Build& build, std::vector<std::string>& errors);

// Problems found while loading the mapping files ("1.27b.json: ..."). A file
// with any problem is skipped, so its build counts as unsupported.
const std::vector<std::string>& mapping_errors();

} // namespace tome
