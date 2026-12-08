// SPDX-License-Identifier: GPL-3.0-or-later
// The loader against the real game.dll, loaded into this process but never
// run: every check here is deterministic (no window, no clock, no rendering).
// Needs a local install of a build Tome maps (input/<version>: game_dir.h);
// each test says "skipped" without it. game.dll is loaded from the install
// as it is (only read); its Mss32.dll doesn't load .mix files until the game
// starts its sound, so a tome.mix deployed there stays out (checked).
#include "game_dir.h"
#include "harness.h"
#include "test.h"

#include "core/command_card.h"
#include "core/widescreen.h"
#include "events.h"
#include "frames.h"
#include "game_build.h"
#include "handshake.h"
#include "hooks.h"
#include "mappings.h"
#include "mod_manager.h"
#include "mod_menu.h"
#include "mods_ready.h"
#include "natives.h"
#include "patches.h"
#include "ui_font.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

using host::Home;
using host::Session;
using tome::mod_manager;

namespace {

std::vector<uint8_t> read_file(const std::wstring& path) {
    std::vector<uint8_t> bytes;
    std::FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return bytes;
    uint8_t chunk[65536];
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) bytes.insert(bytes.end(), chunk, chunk + n);
    std::fclose(f);
    return bytes;
}

// Whether a PE file's import table names `dll` (lower case). Every game.dll
// has the text "War3.exe" somewhere, so a byte search isn't enough.
bool imports_from(const std::vector<uint8_t>& file, const char* dll) {
    auto u32 = [&](size_t at) -> uint32_t {
        uint32_t v = 0;
        if (at + 4 <= file.size()) std::memcpy(&v, file.data() + at, 4);
        return v;
    };
    auto u16 = [&](size_t at) -> uint16_t {
        uint16_t v = 0;
        if (at + 2 <= file.size()) std::memcpy(&v, file.data() + at, 2);
        return v;
    };
    size_t nt = u32(0x3C);
    if (nt + 0xF8 > file.size() || u32(nt) != IMAGE_NT_SIGNATURE) return false;
    size_t sections = nt + 24 + u16(nt + 20);
    unsigned count = u16(nt + 6);
    auto offset_of = [&](uint32_t rva) -> size_t {
        for (unsigned i = 0; i < count; ++i) {
            size_t s = sections + i * 40;
            uint32_t size = std::max(u32(s + 8), u32(s + 16)), va = u32(s + 12), raw = u32(s + 20);
            if (rva >= va && rva < va + size) return raw + (rva - va);
        }
        return 0;
    };
    size_t desc = offset_of(u32(nt + 24 + 104));  // the import directory
    for (; desc && desc + 20 <= file.size() && u32(desc + 12); desc += 20) {
        size_t name = offset_of(u32(desc + 12));
        std::string text;
        for (; name && name < file.size() && file[name] && text.size() < 64; ++name) {
            text += static_cast<char>(std::tolower(file[name]));
        }
        if (text == dll) return true;
    }
    return false;
}

// Before 1.22a game.dll imports from War3.exe. Loaded as a library, an exe's
// own imports aren't resolved (its first call into Kernel32 jumps to the
// name's RVA), so War3.exe is loaded first and its import table filled
// here. It has no relocations: host_main.cpp keeps 0x400000 free for it.
// Wine 11 maps an exe loaded as a library elsewhere even then (a DLL
// without relocations still goes to its base), so what's loaded is a copy
// marked as a DLL, under the same name: game.dll's import finds it by name.
// Nothing of War3.exe's startup runs; the tests don't run the game.
bool load_war3_exe(const std::wstring& dir) {
    std::vector<uint8_t> image = read_file(dir + L"\\game.dll");
    if (!imports_from(image, "war3.exe")) return true;

    std::vector<uint8_t> exe_file = read_file(dir + L"\\War3.exe");
    if (exe_file.size() < 0x40) {
        test::fail(__FILE__, __LINE__, "game.dll imports from War3.exe, which isn't in the game folder");
        return false;
    }
    uint32_t nt_at = 0;
    std::memcpy(&nt_at, exe_file.data() + 0x3C, 4);
    if (nt_at + sizeof(IMAGE_NT_HEADERS32) > exe_file.size()) {
        test::fail(__FILE__, __LINE__, "War3.exe isn't a PE file");
        return false;
    }
    reinterpret_cast<IMAGE_NT_HEADERS32*>(exe_file.data() + nt_at)->FileHeader.Characteristics |= IMAGE_FILE_DLL;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    std::wstring copy_dir = std::wstring(temp) + L"tome-war3-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(copy_dir.c_str(), nullptr);
    std::wstring copy = copy_dir + L"\\War3.exe";
    std::FILE* out = _wfopen(copy.c_str(), L"wb");
    bool written = out && std::fwrite(exe_file.data(), 1, exe_file.size(), out) == exe_file.size();
    if (out) std::fclose(out);
    if (!written) {
        test::fail(__FILE__, __LINE__, "couldn't write a copy of War3.exe in the temp folder");
        return false;
    }
    // host_main.cpp's reservation goes only now, with nothing left to
    // allocate before the load: freed earlier, the heap could take the
    // place first (reading the file did, now and then: error 487).
    MEMORY_BASIC_INFORMATION low = {};
    if (VirtualQuery(reinterpret_cast<void*>(0x400000), &low, sizeof(low)) && low.State == MEM_RESERVE &&
        low.Type == MEM_PRIVATE && low.AllocationBase == reinterpret_cast<void*>(0x400000)) {
        VirtualFree(low.AllocationBase, 0, MEM_RELEASE);
    }
    HMODULE exe = LoadLibraryExW(copy.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    // Mapped, the copy can't be deleted now: it goes when Windows restarts.
    MoveFileExW(copy.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    MoveFileExW(copy_dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    if (!exe) {
        const DWORD error = GetLastError();
        MEMORY_BASIC_INFORMATION at = {};
        char why[200];
        for (uintptr_t a = 0x400000; a < 0x400000 + 0x100000; a += at.RegionSize ? at.RegionSize : 0x1000) {
            if (!VirtualQuery(reinterpret_cast<void*>(a), &at, sizeof(at)) || at.State != MEM_FREE) break;
        }
        snprintf(why, sizeof(why),
                 "LoadLibrary(War3.exe) failed: error %lu; in its place: %p, state 0x%lx, type 0x%lx, allocated at "
                 "%p, %lu bytes",
                 static_cast<unsigned long>(error), at.BaseAddress, static_cast<unsigned long>(at.State),
                 static_cast<unsigned long>(at.Type), at.AllocationBase, static_cast<unsigned long>(at.RegionSize));
        test::fail(__FILE__, __LINE__, why);
        return false;
    }
    if (exe != reinterpret_cast<HMODULE>(0x400000)) {
        MEMORY_BASIC_INFORMATION at = {};
        VirtualQuery(reinterpret_cast<void*>(0x400000), &at, sizeof(at));
        char why[160];
        snprintf(why, sizeof(why),
                 "War3.exe didn't load at 0x400000 (it has no relocations): at %p; 0x400000 is state 0x%lx, "
                 "type 0x%lx, allocated at %p",
                 static_cast<void*>(exe), static_cast<unsigned long>(at.State), static_cast<unsigned long>(at.Type),
                 at.AllocationBase);
        test::fail(__FILE__, __LINE__, why);
        return false;
    }
    auto* base = reinterpret_cast<uint8_t*>(exe);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dirent = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    uint32_t initterm_slot = 0;  // the IAT slot of msvcrt's _initterm
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dirent.VirtualAddress); d->Name; ++d) {
        const char* dll = reinterpret_cast<const char*>(base + d->Name);
        HMODULE m = LoadLibraryA(dll);
        if (!m) {
            test::fail(__FILE__, __LINE__, std::string("War3.exe imports from ") + dll + ", which didn't load");
            return false;
        }
        auto* names = reinterpret_cast<uint32_t*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto* iat = reinterpret_cast<uint32_t*>(base + d->FirstThunk);
        for (size_t i = 0; names[i]; ++i) {
            const char* what = (names[i] & IMAGE_ORDINAL_FLAG32)
                                   ? reinterpret_cast<const char*>(static_cast<uintptr_t>(names[i] & 0xFFFF))
                                   : reinterpret_cast<const char*>(base + names[i] + 2);
            FARPROC fn = GetProcAddress(m, what);
            if (!(names[i] & IMAGE_ORDINAL_FLAG32) && std::strcmp(what, "_initterm") == 0) {
                initterm_slot = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&iat[i]));
            }
            DWORD old = 0;
            VirtualProtect(&iat[i], 4, PAGE_READWRITE, &old);
            iat[i] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(fn));
            VirtualProtect(&iat[i], 4, old, &old);
        }
    }
    // War3.exe's static initializers, as its startup runs them: each table
    // goes to _initterm as `push end; push start; call <jmp [_initterm]>`
    // (C initializers, then C++ constructors). Game.dll's own constructors
    // use War3.exe's objects.
    if (initterm_slot) {
        const uint8_t* code = base + nt->OptionalHeader.BaseOfCode;
        const size_t size = nt->OptionalHeader.SizeOfCode;
        auto is_initterm = [&](const uint8_t* target) {
            return target >= base && target + 6 <= base + nt->OptionalHeader.SizeOfImage && target[0] == 0xFF &&
                   target[1] == 0x25 && std::memcmp(target + 2, &initterm_slot, 4) == 0;
        };
        for (size_t i = 0; i + 15 <= size; ++i) {
            const uint8_t* p = code + i;
            if (p[0] != 0x68 || p[5] != 0x68 || p[10] != 0xE8) continue;
            uint32_t end, start;
            int32_t rel;
            std::memcpy(&end, p + 1, 4);
            std::memcpy(&start, p + 6, 4);
            std::memcpy(&rel, p + 11, 4);
            if (!is_initterm(p + 15 + rel) || start >= end || end - start > 0x10000) continue;
            for (uint32_t at = start; at < end; at += 4) {
                auto fn = *reinterpret_cast<void (**)()>(static_cast<uintptr_t>(at));
                if (fn) fn();
            }
        }
    }
    return true;
}

// game.dll loaded from the install, identified and verified; null (and the
// test skipped or failed) otherwise.
HMODULE load_game(tome::GameBuild& build) {
    std::wstring dir = host::win_path(test::game_dir());
    if (GetFileAttributesW((dir + L"\\game.dll").c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::printf("  skipped: no game.dll in %s\n", test::game_dir().c_str());
        return nullptr;
    }
    SetDllDirectoryW(dir.c_str());
    if (!load_war3_exe(dir)) return nullptr;
    HMODULE game = LoadLibraryW((dir + L"\\game.dll").c_str());
    if (!game) {
        test::fail(__FILE__, __LINE__, "LoadLibrary(game.dll) failed: error " + std::to_string(GetLastError()));
        return nullptr;
    }
    if (GetModuleHandleW(L"tome.mix")) {
        test::fail(__FILE__, __LINE__, "a tome.mix got loaded along with game.dll");
        return nullptr;
    }
    if (!tome::identify_game_build(game, build) || !build.known) {
        std::printf("  skipped: game.dll isn't a build Tome maps (sha256 %s)\n", build.sha256.c_str());
        return nullptr;
    }
    return game;
}

} // namespace

TEST(game_dll_matches_its_mapping) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    CHECK_EQ(build.file_version, build.known->data->file_version);
    // The folder's name is the build's (`make test 1.26a` reads input/1.26a).
    // Only when make chose the folder too: GAME_VERSION alone (left in the
    // shell, say) doesn't change what the tests read.
    const char* version = std::getenv("GAME_VERSION");
    const char* dir = std::getenv("TOME_GAME_DIR");
    if (version && *version && dir && *dir) CHECK_EQ(build.known->data->name, std::string(version));
    // Loaded where Windows put it, usually not 0x6F000000: the RVAs have to hold.
    std::vector<std::string> errors;
    CHECK(tome::verify_loaded_build(game, *build.known, errors));
    for (const std::string& e : errors) test::fail(__FILE__, __LINE__, e);
    CHECK(tome::find_build_by_header(game) == build.known);
}

// Everything start_bootstrap (bootstrap.cpp) patches from DllMain, on the
// real code, in its order: every report must say it applied. The one step
// left out, mod_menu::reload_frame_definitions, runs game code (it loads
// Tome's TOC through the game) and needs the game running.
TEST(game_startup_patches_apply) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    Home home;
    host::open_log(home);
    const uintptr_t base = reinterpret_cast<uintptr_t>(game);
    const tome::BuildMappings& known = *build.known;
    std::string report;

    CHECK(tome::natives::install_hooks(base, known, report));
    CHECK_EQ(report, std::string("redirected 3 of 3 InitNatives call sites"));

    CHECK(tome::patches::install(base, known, report));
    // On 1.27b every patch applies; another build may leave one out only
    // because the patch's variant for it says it isn't for that build (the
    // bug isn't there). Every build maps what each patch needs.
    const std::string& name = known.data->name;
    if (name == "1.27b") CHECK(report.rfind(" applied, 0 skipped: ", std::string::npos) != std::string::npos);
    for (const char* patch : {"memhack-guard", "path-sanitizer", "blp-guard", "d3d-reset-lights", "gl-context-restore",
                              "background-mute", "widescreen", "ambient-sound", "movie-display-reset",
                              "movie-frame-length", "execute-func-guard", "global-string-guard",
                              "lan-map-guard", "jass-token-guard", "command-card-guard"}) {
        const std::string applied = std::string(patch) + " applied";
        const std::string not_for = std::string(patch) + " skipped (not for " + name + ": ";  // its variant says why
        if (report.find(applied) == std::string::npos && report.find(not_for) == std::string::npos) {
            test::fail(__FILE__, __LINE__, applied + ": " + report);
        }
        // The handshake counts a patch not for this build as in force.
        CHECK_EQ(tome::patches::outcome(patch).not_for_build, report.find(not_for) != std::string::npos);
    }
    CHECK(report.find("failed") == std::string::npos);
    {
        // The widescreen patch's 2D part, on every build: the conversions
        // read Tome's width, not the game's 0.8, which stays as it was (other
        // code reads it); and CreateJassString calls the string guard. Before
        // 1.22a the conversions and their constants are War3.exe's, and they
        // multiply by 1/0.8 (DDCWidthInverse) where later builds divide.
        if (report.find("the UI's proportions") == std::string::npos) {
            test::fail(__FILE__, __LINE__, "widescreen: " + report);
        }
        auto address = [&](const char* name) -> uintptr_t {
            const tome::mappings::Symbol* sym = known.data->find(name);
            return sym ? tome::symbol_base(*sym, base) + sym->value : 0;
        };
        const uintptr_t ddc_width = address("DDCWidth");
        const uintptr_t inverse = address("DDCWidthInverse");
        CHECK(ddc_width != 0);
        for (const char* conversion : {"DDCToNDCRect", "NDCToDDCRect", "DDCToNDC", "NDCToDDC", "DDCToNDCWidth",
                                       "NDCToDDCWidth"}) {
            for (uintptr_t constant : {ddc_width, inverse}) {
                if (!constant) continue;
                std::vector<size_t> at;
                CHECK(tome::widescreen::constant_operands(reinterpret_cast<const uint8_t*>(address(conversion)), 0x60,
                                                          static_cast<uint32_t>(constant), at));
                if (!at.empty()) test::fail(__FILE__, __LINE__, std::string(conversion) + " still reads the game's width");
            }
        }
        if (ddc_width) {
            uint32_t low = 0, high = 0;
            std::memcpy(&low, reinterpret_cast<const void*>(ddc_width), 4);
            std::memcpy(&high, reinterpret_cast<const void*>(ddc_width + 4), 4);
            CHECK(low == 0x3F4CCCCDu || (low == 0xA0000000u && high == 0x3FE99999u));  // 0.8f, or 0.8f as a double
        }
        if (inverse) CHECK_EQ(*reinterpret_cast<const uint32_t*>(inverse), 0x3FA00000u);  // 1.25f, unchanged
        const uintptr_t call = base + known.strings.create_string_call;
        int32_t rel = 0;
        std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), 4);
        CHECK(*reinterpret_cast<const uint8_t*>(call) == 0xE8);
        CHECK(call + 5 + rel != base + known.strings.create_string);
    }
    if (report.find("unclamped") != std::string::npos) test::fail(__FILE__, __LINE__, "BLP header copy: " + report);
    if (report.find("gamma ramp left") != std::string::npos || report.find("gamma restore left") != std::string::npos) {
        test::fail(__FILE__, __LINE__, "movie gamma: " + report);
    }

    // Every build maps the sound device's import. Before 1.22a it's War3.exe's
    // slot (game.dll doesn't import Miles), which these tests can't hook: they
    // load War3.exe without resolving its imports. The e2e test checks it.
    const tome::mappings::Symbol* open_sound = known.data->find("Import.AIL_open_digital_driver");
    CHECK(open_sound != nullptr);
    if (open_sound && open_sound->module.empty()) CHECK(tome::mods_ready::install_sound_wait(report));

    tome::frames::init(base, known, GetCurrentThreadId());
    if (!tome::mod_menu::install_hooks(base, known, report)) test::fail(__FILE__, __LINE__, "mod menu: " + report);
    // The frames' font lookup (1.27b, 1.26a; other builds don't map it yet).
    if (known.fonts.skin_string_call) {
        if (!tome::ui_font::install(base, known, report)) test::fail(__FILE__, __LINE__, "fonts: " + report);
        CHECK(report.find("(when they're made") == std::string::npos);  // set_font is mapped too
    }

    if (!tome::events::install(base, known, report)) test::fail(__FILE__, __LINE__, "events: " + report);
    CHECK_EQ(report, std::string("hooked screens, map load, game start and end, frames, game ticks, shutdown, chat, "
                                 "pause, units, spells, damage, experience, players, resources, keys, menus, "
                                 "dialogs, levels and saved games"));
    if (!tome::handshake::install(base, known, report)) test::fail(__FILE__, __LINE__, "handshake: " + report);
    if (!tome::mod_menu::install_game_hooks(report)) test::fail(__FILE__, __LINE__, "Esc menu: " + report);
}

// ui_font's check in the frame definitions' skin lookup: FrameDef::SkinString
// still copies Skin::GetString's answer through it, inside a ui_font::Scope
// and outside (the skin tables aren't loaded here: every key is empty, so
// nothing is replaced, but the call goes through the check and back).
TEST(game_frame_font_lookup_goes_through_tome) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    const tome::BuildMappings& known = *build.known;
    if (!known.fonts.skin_string_call) {
        std::printf("  skipped: %s doesn't map FrameDef::SkinString.call.skin_get_string\n", known.data->name.c_str());
        return;
    }
    Home home;
    host::open_log(home);
    const uintptr_t base = reinterpret_cast<uintptr_t>(game);
    const uintptr_t call = base + known.fonts.skin_string_call;
    auto target = [&] {
        int32_t rel = 0;
        std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), 4);
        return call + 5 + rel;
    };
    CHECK(*reinterpret_cast<const uint8_t*>(call) == 0xE8);
    std::string report;
    // game_startup_patches_apply may have patched it already (one process).
    if (target() == base + known.ui.skin_get_string) CHECK(tome::ui_font::install(base, known, report));
    CHECK(target() != base + known.ui.skin_get_string);
    const auto* fn = known.data->find("FrameDef::SkinString");
    CHECK(fn != nullptr);
    if (!fn) return;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
    using SkinStringFn = void(__fastcall*)(void* unused, const char* key, char* out, uint32_t size);
#pragma GCC diagnostic pop
    auto skin_string = reinterpret_cast<SkinStringFn>(base + fn->value);
    for (int scoped = 0; scoped < 2; ++scoped) {
        std::unique_ptr<tome::ui_font::Scope> scope(scoped ? new tome::ui_font::Scope : nullptr);
        char out[260];
        std::memset(out, 'x', sizeof(out));
        skin_string(nullptr, "MasterFont", out, sizeof(out));
        CHECK_EQ(std::string(out), std::string());
    }
}

// lan-map-guard on the game's own check of a host's map path
// (MapTransfer::IsValidName).
// The check reads only its transfer object's lock (+0x2C2, a
// CRITICAL_SECTION) and extension list (+0x2DA, ".w3m;.w3x" as the game
// registers it), so a zeroed object with those two will do.
TEST(game_lan_map_guard_refuses_host_paths) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    const tome::mappings::Symbol* sym = build.known->data->find("MapTransfer::IsValidName");
    if (!sym) {
        std::printf("  skipped: %s doesn't map MapTransfer::IsValidName\n", build.known->data->name.c_str());
        return;
    }
    using IsValidName = int(__thiscall*)(void* self, const char* name);
    const auto is_valid = reinterpret_cast<IsValidName>(reinterpret_cast<uintptr_t>(game) + sym->value);
    alignas(16) static char transfer[0x600];
    std::memset(transfer, 0, sizeof(transfer));
    auto* lock = reinterpret_cast<CRITICAL_SECTION*>(transfer + 0x2C2);
    InitializeCriticalSection(lock);
    std::strcpy(transfer + 0x2DA, ".w3m;.w3x");

    // The game alone (each test is a process of its own: nothing hooked yet)
    // lets '..' and a device name with a second dot through.
    CHECK(!tome::hooks::find("MapTransfer::IsValidName"));
    CHECK_EQ(is_valid(transfer, "..\\..\\Users\\x.w3x"), 1);
    CHECK_EQ(is_valid(transfer, "Maps\\com1.x.w3x"), 1);
    CHECK_EQ(is_valid(transfer, "Maps\\con.w3x"), 0);

    Home home;
    host::open_log(home);
    std::string report;
    CHECK(tome::patches::install(reinterpret_cast<uintptr_t>(game), *build.known, report));
    if (report.find("lan-map-guard applied") == std::string::npos) {
        test::fail(__FILE__, __LINE__, "lan-map-guard: " + report);
        DeleteCriticalSection(lock);
        return;
    }

    // A host's real paths, and the game's own refusals (unchanged).
    CHECK_EQ(is_valid(transfer, "Maps\\FrozenThrone\\(2)EchoIsles.w3x"), 1);
    CHECK_EQ(is_valid(transfer, "Maps\\Download\\my map.w3m"), 1);
    CHECK_EQ(is_valid(transfer, "Maps\\x.txt"), 0);       // extension
    CHECK_EQ(is_valid(transfer, "C:\\Maps\\x.w3x"), 0);   // absolute
    CHECK_EQ(is_valid(transfer, "Maps\\con.w3x"), 0);     // device
    // What only the guard refuses: the game lets these through.
    CHECK_EQ(is_valid(transfer, "..\\..\\Users\\x.w3x"), 0);
    CHECK_EQ(is_valid(transfer, "Maps\\..\\..\\x.w3x"), 0);
    CHECK_EQ(is_valid(transfer, "Maps\\com1.x.w3x"), 0);
    CHECK_EQ(is_valid(transfer, "Maps\\conout$.w3x"), 0);
    CHECK_EQ(is_valid(transfer, ("Maps\\" + std::string(300, 'a') + ".w3x").c_str()), 0);
    CHECK_LOG("lan-map-guard: refused the map path \"..\\..\\Users\\x.w3x\" from a game's host");
    DeleteCriticalSection(lock);
}

// The hook engine on every mapped function's real prologue: each one is
// patched (bytes checked, instructions moved, short branches widened). A
// prologue the x86 decoder gets wrong would crash the game the first time a
// mod hooks it.
TEST(game_every_mapped_function_hooks) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    Home home;
    host::open_log(home);
    const tome::mappings::Build& data = *build.known->data;
    tome::hooks::init(reinterpret_cast<uintptr_t>(game), &data);
    int hooked = 0;
    for (const tome::mappings::Symbol& sym : data.symbols) {
        if (sym.kind != tome::mappings::Kind::Function) continue;
        std::string error;
        if (tome::hooks::find_or_install(sym.name, error)) {
            ++hooked;
        } else {
            test::fail(__FILE__, __LINE__, sym.name + ": " + error);
        }
    }
    int functions = 0;
    for (const tome::mappings::Symbol& sym : data.symbols) functions += sym.kind == tome::mappings::Kind::Function;
    std::printf("  %d of %d mapped functions hooked\n", hooked, functions);
    CHECK_EQ(hooked, functions);
}

// Two mods' handlers around the game's own RCString::GetText (real code, run
// through Tome's hook): the same order the e2e test checks in the game.
TEST(game_hooks_run_around_real_code) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    Home home;
    CHECK(home.install_mod("hook-a"));
    CHECK(home.install_mod("hook-b"));
    Session session;
    CHECK(session.start(home, build));
    mod_manager().set_enabled("hook-a", true);
    mod_manager().set_enabled("hook-b", true);
    CHECK_LOG("[hook-b] probe returned \"TomeHookProbe from hook-a\"");
    // 5 bytes moved on most builds; 6 where the function is game.dll's
    // `jmp [import]` into War3.exe (1.21b and before).
    CHECK_LOG(" bytes moved, 1 arguments)");

    mod_manager().set_enabled("hook-a", false);
    mod_manager().set_enabled("hook-b", false);
    mod_manager().set_enabled("hook-b", true);
    CHECK_LOG("[hook-b] probe returned \"TomeHookProbe\"");
}

// A mod's crash in a REPLACE handler of real game code: the original runs.
TEST(game_crash_in_hook_runs_the_real_original) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    Home home;
    CHECK(home.install_mod("crash"));
    CHECK(home.write(L"tome\\mods\\crash\\mode.txt", "hook"));
    Session session;
    CHECK(session.start(home, build));
    mod_manager().set_enabled("crash", true);
    CHECK_LOG("crash crashed in replace hook RCString::GetText: access violation");
    CHECK_LOG("[crash] probe returned \"TomeCrashProbe\"");
}

namespace {

// A JASS scanner (made by JassScanner::ctor) reading `text`: our own vtable (read a character,
// wrap at the end) and token buffers of kBuffer bytes, larger than the
// scanner's capacity + 1, so what it writes past capacity + 1 lands in them
// and can be seen.
struct Scanner {
    static constexpr size_t kBuffer = 8192;
    alignas(16) uint8_t object[0x400] = {};
    void* vtable[2] = {};
    uint8_t text_buffer[kBuffer];
    uint8_t state_buffer[kBuffer];
    const char* text = "";
    size_t at = 0;
};

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
Scanner* g_scanner = nullptr;
int __thiscall scanner_read(void*) {
    Scanner& s = *g_scanner;
    return s.text[s.at] ? static_cast<unsigned char>(s.text[s.at++]) : -1;
}
int __thiscall scanner_wrap(void*) { return 1; }
#pragma GCC diagnostic pop

// Reads one token of `text` with the real scanner; `past` gets how many
// bytes it wrote past capacity + 1 in either buffer.
uint32_t scan_one(HMODULE game, const tome::BuildMappings& known, Scanner& s, const char* text, size_t& past) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(game);
    using Ctor = void(__thiscall*)(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t);
    using Ctor123 = void(__thiscall*)(void*, void*, uint32_t, uint32_t, uint32_t);  // 1.23a and before
    using NextToken = uint32_t(__thiscall*)(void*);
    const tome::mappings::Symbol* ctor = known.data->find("JassScanner::ctor");
    void* files[4] = {const_cast<char*>("war3map.j"), const_cast<char*>(text), nullptr, nullptr};
    constexpr uint32_t kCapacity = 0x834;
    // The capacity is the last argument: one argument fewer before 1.24.
    const size_t params = static_cast<size_t>(std::count(ctor->signature.begin(), ctor->signature.end(), ','));
    if (params == 4) {
        reinterpret_cast<Ctor123>(base + ctor->value)(s.object, files, 0, 0, kCapacity);
    } else {
        reinterpret_cast<Ctor>(base + ctor->value)(s.object, files, 0, 0, 0, kCapacity);
    }
    s.vtable[0] = reinterpret_cast<void*>(&scanner_read);
    s.vtable[1] = reinterpret_cast<void*>(&scanner_wrap);
    void** vt = s.vtable;
    std::memcpy(s.object, &vt, 4);
    std::memset(s.text_buffer, 0xCC, sizeof s.text_buffer);
    std::memset(s.state_buffer, 0xCC, sizeof s.state_buffer);
    uint8_t* text_ptr = s.text_buffer;
    uint8_t* state_ptr = s.state_buffer;
    // the scanner's own buffers stay allocated, unused
    std::memcpy(s.object + known.data->find("JassScanner.text_buffer")->value, &text_ptr, 4);
    std::memcpy(s.object + known.data->find("JassScanner.state_buffer")->value, &state_ptr, 4);
    s.text = text;
    s.at = 0;
    g_scanner = &s;
    const uint32_t token = reinterpret_cast<NextToken>(base + known.data->find("JassScanner::nextToken")->value)(s.object);
    past = 0;
    for (size_t i = kCapacity + 1; i < Scanner::kBuffer; ++i) {
        if (s.text_buffer[i] != 0xCC || s.state_buffer[i] != 0xCC) past = i - kCapacity;
    }
    return token;
}

} // namespace

// jass-token-guard on the real scanner: a 3000-character string literal
// writes past the scanner's 2101-byte buffers without it, and with it the
// scanner returns -2 (the parser stops the compile) and writes nothing past
// them; a short one still scans.
TEST(game_jass_token_guard_stops_long_tokens) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    const tome::BuildMappings& known = *build.known;
    if (!known.data->find("JassScanner::nextToken.overflow_check") || !known.data->find("JassScanner::ctor") ||
        !known.data->find("JassScanner.text_buffer") || !known.data->find("JassScanner.state_buffer")) {
        std::printf("  skipped: %s doesn't map the scanner's length check, constructor and buffers\n",
                    known.data->name.c_str());
        return;
    }
    const std::string literal = "\"" + std::string(3000, 'a') + "\"\n";
    static Scanner s;
    size_t past = 0;
    // The game alone (each test is a process of its own: nothing patched yet).
    scan_one(game, known, s, literal.c_str(), past);
    CHECK(past > 0);

    Home home;
    host::open_log(home);
    std::string report;
    CHECK(tome::patches::install(reinterpret_cast<uintptr_t>(game), known, report));
    if (report.find("jass-token-guard applied") == std::string::npos) {
        test::fail(__FILE__, __LINE__, "jass-token-guard: " + report);
        return;
    }
    CHECK_EQ(scan_one(game, known, s, literal.c_str(), past), 0xFFFFFFFEu);
    CHECK_EQ(past, size_t{0});
    CHECK_LOG("jass-token-guard: a script has a token (a string, comment or name) longer than the JASS scanner's "
              "2100 characters");
    // Up to the capacity, a string is a token as before.
    const std::string fits = "\"" + std::string(2000, 'a') + "\"\n";
    const uint32_t token = scan_one(game, known, s, fits.c_str(), past);
    CHECK(token != 0xFFFFFFFEu && token != 0);
    CHECK_EQ(past, size_t{0});
}

namespace {

// What run_site saw after the site ran.
struct SiteRegs {
    uint32_t eax, ecx, esi, esp_before, esp_after;
};
SiteRegs g_site_regs;
constexpr uint32_t kEsiMarker = 0x5E5E5E5E;

void emit(std::vector<uint8_t>& code, std::initializer_list<uint8_t> bytes) { code.insert(code.end(), bytes); }
void emit32(std::vector<uint8_t>& code, const void* p) {
    const uint32_t v = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
    for (int i = 0; i < 4; ++i) code.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void emit32(std::vector<uint8_t>& code, uint32_t v) {
    for (int i = 0; i < 4; ++i) code.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

// Runs the `size` bytes of game.dll code at `site` (copied, as they are now:
// patched or not) the way their function reaches them: ebp at `frame`, eax
// and ecx given, and for a site that ends in the function's pop esi, a pushed
// esi (kEsiMarker) for it to pop. Then falls through to code that records the
// registers and the stack pointer (g_site_regs) and returns. Only for sites
// whose jumps stay inside them.
void run_site(uintptr_t site, size_t size, uint32_t* frame, uint32_t eax, uint32_t ecx, bool pops_esi) {
    std::vector<uint8_t> code;
    emit(code, {0x55, 0x53, 0x56, 0x57});              // push ebp, ebx, esi, edi
    emit(code, {0xbd}); emit32(code, frame);           // mov ebp, frame
    emit(code, {0xb8}); emit32(code, eax);             // mov eax, ...
    emit(code, {0xb9}); emit32(code, ecx);             // mov ecx, ...
    emit(code, {0x89, 0x25}); emit32(code, &g_site_regs.esp_before);  // mov [esp_before], esp
    if (pops_esi) {
        emit(code, {0xbe}); emit32(code, kEsiMarker);  // mov esi, kEsiMarker
        emit(code, {0x56});                            // push esi
    }
    emit(code, {0xbe}); emit32(code, 0u);              // mov esi, 0
    const auto* bytes = reinterpret_cast<const uint8_t*>(site);
    code.insert(code.end(), bytes, bytes + size);
    emit(code, {0xa3}); emit32(code, &g_site_regs.eax);              // mov [eax_out], eax
    emit(code, {0x89, 0x0d}); emit32(code, &g_site_regs.ecx);        // mov [ecx_out], ecx
    emit(code, {0x89, 0x35}); emit32(code, &g_site_regs.esi);        // mov [esi_out], esi
    emit(code, {0x89, 0x25}); emit32(code, &g_site_regs.esp_after);  // mov [esp_after], esp
    if (pops_esi) emit(code, {0x8b, 0x25}), emit32(code, &g_site_regs.esp_before);  // mov esp, [esp_before]
    emit(code, {0x5f, 0x5e, 0x5b, 0x5d, 0xc3});        // pop edi, esi, ebx, ebp; ret
    void* exec = VirtualAlloc(nullptr, code.size(), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!exec) return;
    std::memcpy(exec, code.data(), code.size());
    FlushInstructionCache(GetCurrentProcess(), exec, code.size());
    reinterpret_cast<void (*)()>(exec)();
    VirtualFree(exec, 0, MEM_RELEASE);
}

} // namespace

// command-card-guard's setter rewrites (1.27b), run as game.dll has them:
// each of the three store sequences, copied out of the patched game.dll,
// stores what core/command_card.h's stored() says (the hiding positions
// (0, -11) and (INT_MIN, INT_MIN) too), keeps the registers the function
// uses after it and leaves the stack as it found it. The game's own
// sequences, before the patch, drop the hiding positions.
TEST(game_command_card_guard_rewrites_the_setters) {
    tome::GameBuild build;
    HMODULE game = load_game(build);
    if (!game) return;
    const tome::BuildMappings& known = *build.known;
    const auto& card = known.command_card;
    if (!card.add_check || !card.move_check_button || !card.move_check_data) {
        std::printf("  skipped: %s's setters keep any position (nothing to rewrite)\n", known.data->name.c_str());
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(game);
    constexpr size_t kAddSize = 28, kMoveButtonSize = 43, kMoveDataSize = 30;  // the sites (mappings/1.27b.json)
    constexpr uint32_t kUnset = 0x77777777;
    constexpr uint32_t kButtonData = 0x190;  // CCommandButton.data
    static uint8_t data[0x800];
    static uint8_t button[0x200];
    static uint32_t frame[16];
    static uint32_t pos[2];
    const uint32_t data_addr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
    std::memcpy(button + kButtonData, &data_addr, 4);
    auto get = [&](uint32_t offset) {
        uint32_t v = 0;
        std::memcpy(&v, data + offset, 4);
        return v;
    };
    // Runs one site with (x, y) and checks what it stored and left.
    enum Which { kAdd, kMoveButton, kMoveData };
    auto check = [&](Which which, uint32_t x, uint32_t y, bool patched) {
        std::memcpy(data + card.x_offset, &kUnset, 4);
        std::memcpy(data + card.y_offset, &kUnset, 4);
        std::memset(frame, 0, sizeof frame);
        frame[7] = x;  // [ebp+0x1C]
        frame[8] = y;  // [ebp+0x20]
        pos[0] = x;
        pos[1] = y;
        frame[4] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pos));  // [ebp+0x10]
        const char* name = which == kAdd ? "AddButton" : which == kMoveButton ? "SetCommandButtonPos (button)"
                                                                              : "SetCommandButtonPos (data)";
        if (which == kAdd) run_site(base + card.add_check, kAddSize, frame, 0, data_addr, false);
        if (which == kMoveButton) {
            run_site(base + card.move_check_button, kMoveButtonSize, frame,
                     static_cast<uint32_t>(reinterpret_cast<uintptr_t>(button)), 0, true);
        }
        if (which == kMoveData) run_site(base + card.move_check_data, kMoveDataSize, frame, data_addr, 0, false);
        const tome::command_card::Stored want =
            patched ? tome::command_card::stored(x, y) : tome::command_card::Stored{x < 4, y < 3};
        char what[160];
        std::snprintf(what, sizeof what, "%s%s at (%d, %d)", name, patched ? "" : " (the game's)",
                      static_cast<int>(x), static_cast<int>(y));
        if (get(card.x_offset) != (want.x ? x : kUnset) || get(card.y_offset) != (want.y ? y : kUnset)) {
            test::fail(__FILE__, __LINE__, std::string(what) + ": stored (" + std::to_string(get(card.x_offset)) +
                                               ", " + std::to_string(get(card.y_offset)) + ")");
        }
        if (!patched) return;
        // What the function reads after the site: AddButton the data in
        // ecx; SetCommandButtonPos the data in eax and its saved esi popped.
        if (which == kAdd && g_site_regs.ecx != data_addr) test::fail(__FILE__, __LINE__, std::string(what) + ": ecx");
        if (which != kAdd && g_site_regs.eax != data_addr) test::fail(__FILE__, __LINE__, std::string(what) + ": eax");
        if (which == kMoveButton && g_site_regs.esi != kEsiMarker) {
            test::fail(__FILE__, __LINE__, std::string(what) + ": esi not popped");
        }
        if (g_site_regs.esp_after != g_site_regs.esp_before) test::fail(__FILE__, __LINE__, std::string(what) + ": esp");
    };
    struct Pos {
        uint32_t x, y;
    };
    const Pos positions[] = {{2, 1}, {0, 0}, {3, 2}, {0, static_cast<uint32_t>(-11)}, {0x80000000u, 0x80000000u},
                             {5, 1}, {1, 7}, {0xFFFFFFFFu, 0}, {0x80000000u, 0}, {0, 0x80000000u}};
    // The game's own: (its button path jumps out of the site for a position
    // outside the grid, so only the other two run here).
    for (const Pos& p : positions) {
        check(kAdd, p.x, p.y, false);
        check(kMoveData, p.x, p.y, false);
    }

    Home home;
    host::open_log(home);
    std::string report;
    CHECK(tome::patches::install(base, known, report));
    if (report.find("command-card-guard applied") == std::string::npos ||
        report.find("keeps the hiding positions") == std::string::npos) {
        test::fail(__FILE__, __LINE__, "command-card-guard: " + report);
        return;
    }
    for (const Pos& p : positions) {
        for (Which w : {kAdd, kMoveButton, kMoveData}) check(w, p.x, p.y, true);
    }
}
