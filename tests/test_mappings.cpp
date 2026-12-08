// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/embedded_mappings.h"
#include "core/mappings.h"
#include "test.h"

#include <algorithm>

using namespace tome;
using mappings::Kind;

namespace {

mappings::ParseResult parse_text(const std::string& text, mappings::Build& out) {
    json::Value root;
    auto r = json::parse(text, root);
    if (!r.ok) {
        test::fail(__FILE__, __LINE__, "bad JSON in test: " + r.error);
        return {};
    }
    return mappings::parse_build(root, out);
}

// A build header followed by the given symbols.
std::string with_symbols(const std::string& symbols) {
    return R"({"schema": 2, "name": "test", "file_version": "1.2.3.4",
               "pe_timestamp": "0x584a499e", "size_of_image": "0x1000",
               "sha256": "d51e5680243fc90e19c9d6074f7fac433c466d3cf5f46e2364291725574d8236",
               "symbols": {)" + symbols + "}}";
}

bool has_error_containing(const mappings::ParseResult& r, const char* text) {
    for (const std::string& e : r.errors) {
        if (e.find(text) != std::string::npos) return true;
    }
    return false;
}

} // namespace

TEST(mappings_parse_every_kind) {
    mappings::Build b;
    auto r = parse_text(with_symbols(R"j(
        "Foo::Bar": {"kind": "function", "rva": "0x0100", "conv": "thiscall", "sig": "int(Foo* this)",
                     "bytes": "55 8b ec ?? ?? 00", "doc": "d"},
        "Foo.vtable": {"kind": "data", "rva": "0x200"},
        "Foo::Bar.call.startup": {"kind": "call", "rva": "0x300", "target": "Foo::Bar"},
        "Foo.field": {"kind": "offset", "value": "0xB4"},
        "Tag.stand": {"kind": "constant", "value": 23},
        "Import.Sleep": {"kind": "import", "rva": "0x400", "conv": "stdcall", "sig": "void(uint32_t ms)",
                         "target": "kernel32.dll!Sleep"}
    )j"), b);
    CHECK(r.ok);
    CHECK(r.errors.empty());
    CHECK_EQ(b.name, std::string("test"));
    CHECK_EQ(b.pe_timestamp, 0x584a499eu);
    CHECK_EQ(b.size_of_image, 0x1000u);
    CHECK_EQ(b.symbols.size(), size_t(6));

    const mappings::Symbol* fn = b.find("Foo::Bar");
    CHECK(fn && fn->kind == Kind::Function && fn->value == 0x100);
    CHECK(fn && fn->convention == mappings::Convention::Thiscall);
    CHECK(fn && fn->signature == "int(Foo* this)" && fn->doc == "d");
    CHECK(fn && fn->bytes == std::vector<int16_t>({0x55, 0x8b, 0xec, -1, -1, 0x00}));
    const mappings::Symbol* call = b.find("Foo::Bar.call.startup");
    CHECK(call && call->kind == Kind::Call && call->target == "Foo::Bar");
    const mappings::Symbol* offset = b.find("Foo.field");
    CHECK(offset && offset->kind == Kind::Offset && offset->value == 0xb4);
    const mappings::Symbol* constant = b.find("Tag.stand");
    CHECK(constant && constant->kind == Kind::Constant && constant->value == 23);
    const mappings::Symbol* import = b.find("Import.Sleep");
    CHECK(import && import->kind == Kind::Import && import->value == 0x400);
    CHECK(import && import->convention == mappings::Convention::Stdcall && import->signature == "void(uint32_t ms)");
    CHECK(import && import->target == "kernel32.dll!Sleep" && import->bytes.empty());
    CHECK(b.find("Missing") == nullptr);
}

TEST(mappings_reject_bad_symbols) {
    mappings::Build b;
    auto r = parse_text(with_symbols(R"j(
        "NoConv": {"kind": "function", "rva": "0x100", "sig": "void(void)", "bytes": "55 8b ec 83 ec"},
        "BadConv": {"kind": "function", "rva": "0x100", "conv": "pascal", "sig": "void(void)", "bytes": "55 8b ec 83 ec"},
        "NoBytes": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)"},
        "BadBytes": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)", "bytes": "55 8B ec 83 ec"},
        "ShortBytes": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)", "bytes": "55 8b ec"},
        "WildStart": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)", "bytes": "?? 8b ec 83 ec"},
        "PastEnd": {"kind": "function", "rva": "0xffc", "conv": "cdecl", "sig": "void(void)", "bytes": "55 8b ec 83 ec"},
        "DataBytes": {"kind": "data", "rva": "0x100", "bytes": "55 8b ec 83 ec"},
        "Outside": {"kind": "data", "rva": "0x1000"},
        "Zero": {"kind": "data", "rva": 0},
        "BadHex": {"kind": "data", "rva": "0x10g"},
        "Negative": {"kind": "constant", "value": -1},
        "Fraction": {"kind": "constant", "value": 1.5},
        "WrongField": {"kind": "offset", "rva": "0x10"},
        "Typo": {"kind": "constant", "value": 1, "comment": "x"},
        "Mystery": {"kind": "struct", "value": 1},
        "Bad name": {"kind": "constant", "value": 1},
        "Orphan": {"kind": "call", "rva": "0x100", "target": "Nowhere"},
        "NotCode": {"kind": "call", "rva": "0x100", "target": "Negative2"},
        "Negative2": {"kind": "constant", "value": 2},
        "ImportNoTarget": {"kind": "import", "rva": "0x100", "conv": "stdcall", "sig": "void(void)"},
        "ImportBadTarget": {"kind": "import", "rva": "0x100", "conv": "stdcall", "sig": "void(void)", "target": "Sleep"},
        "ImportBytes": {"kind": "import", "rva": "0x100", "conv": "stdcall", "sig": "void(void)",
                        "target": "kernel32.dll!Sleep", "bytes": "55 8b ec 83 ec"},
        "DataTarget": {"kind": "data", "rva": "0x100", "target": "kernel32.dll!Sleep"}
    )j"), b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "\"NoConv\": missing \"conv\""));
    CHECK(has_error_containing(r, "\"BadConv\": unknown calling convention \"pascal\""));
    CHECK(has_error_containing(r, "\"NoBytes\": missing \"bytes\""));
    CHECK(has_error_containing(r, "\"BadBytes\": \"bytes\" must be hex bytes"));
    CHECK(has_error_containing(r, "\"ShortBytes\": \"bytes\" must have 5 to 64 bytes"));
    CHECK(has_error_containing(r, "\"WildStart\": \"bytes\" must not start"));
    CHECK(has_error_containing(r, "\"PastEnd\": \"bytes\" run past the end"));
    CHECK(has_error_containing(r, "\"DataBytes\": only functions have \"bytes\""));
    CHECK(has_error_containing(r, "\"Outside\": rva is outside the image"));
    CHECK(has_error_containing(r, "\"Zero\": rva is outside the image"));
    CHECK(has_error_containing(r, "\"BadHex\": \"rva\" must be"));
    CHECK(has_error_containing(r, "\"Negative\": \"value\" must be"));
    CHECK(has_error_containing(r, "\"Fraction\": \"value\" must be"));
    CHECK(has_error_containing(r, "\"WrongField\": a offset has a \"value\""));
    CHECK(has_error_containing(r, "\"Typo\": unknown field \"comment\""));
    CHECK(has_error_containing(r, "\"Mystery\": unknown kind \"struct\""));
    CHECK(has_error_containing(r, "\"Bad name\": names use"));
    CHECK(has_error_containing(r, "\"Orphan\": target \"Nowhere\" isn't defined"));
    CHECK(has_error_containing(r, "\"NotCode\": target \"Negative2\" isn't a function"));
    CHECK(has_error_containing(r, "\"ImportNoTarget\": missing \"target\""));
    CHECK(has_error_containing(r, "\"ImportBadTarget\": an import's \"target\" is \"module!function\""));
    CHECK(has_error_containing(r, "\"ImportBytes\": only functions have \"bytes\""));
    CHECK(has_error_containing(r, "\"DataTarget\": only calls and imports have a target"));
}

TEST(mappings_reject_bad_header) {
    mappings::Build b;
    auto r = parse_text(R"({"schema": 2, "name": "x", "pe_timestamp": 5, "size_of_image": "big",
                            "sha256": "ABC", "symbols": {}})", b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "missing \"file_version\""));
    CHECK(has_error_containing(r, "\"size_of_image\" must be"));
    CHECK(has_error_containing(r, "\"sha256\" must be 64 lowercase hex digits"));

    r = parse_text(R"({"schema": 1, "symbols": {}})", b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "unsupported schema 1"));
    // Too big for an integer (fuzz/regressions/json/huge-mapping-schema.json: casting it was undefined).
    r = parse_text(R"({"schema": 2222222222222222222222222222222222222221, "symbols": {}})", b);
    CHECK(has_error_containing(r, "unsupported schema out of range"));
}

TEST(mappings_parse_bytes) {
    std::vector<int16_t> b;
    CHECK(mappings::parse_bytes("55", b) && b == std::vector<int16_t>({0x55}));
    CHECK(mappings::parse_bytes("00 ?? ff", b) && b == std::vector<int16_t>({0x00, -1, 0xff}));
    CHECK(!mappings::parse_bytes("", b));
    CHECK(!mappings::parse_bytes("5", b));
    CHECK(!mappings::parse_bytes("55 ", b));
    CHECK(!mappings::parse_bytes("55  8b", b));
    CHECK(!mappings::parse_bytes("558b", b));
    CHECK(!mappings::parse_bytes("55 ?8", b));
    CHECK(!mappings::parse_bytes("55 FF", b));
}

TEST(mappings_bind_reports_missing_names) {
    mappings::Build b;
    auto r = parse_text(with_symbols(R"j(
        "BindNative": {"kind": "data", "rva": "0x100"}
    )j"), b);
    CHECK(r.ok);
    BuildMappings bound;
    std::vector<std::string> errors;
    CHECK(!bind_build(b, bound, errors));
    bool wrong_kind = false, missing = false;
    for (const std::string& e : errors) {
        wrong_kind = wrong_kind || e == "\"BindNative\" is a data, expected a function";
        missing = missing || e == "\"CTextFrame::SetText\" isn't mapped";
    }
    CHECK(wrong_kind);
    CHECK(missing);
}

// The real data files, as compiled into tome.mix.
TEST(mappings_embedded_files_are_complete) {
    CHECK(mappings::kEmbeddedFileCount > 0);
    bool found_127b = false, found_ax = false;
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        const mappings::EmbeddedFile& file = mappings::kEmbeddedFiles[i];
        mappings::Build b;
        auto r = parse_text(file.text, b);
        for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, std::string(file.name) + ": " + e);
        CHECK_EQ(std::string(file.name), b.name + ".json");
        std::vector<std::string> errors;
        if (b.module == "blizzard.ax") {
            found_ax = true;
            BlizzardAxMappings ax;
            CHECK(bind_blizzard_ax(b, ax, errors));
            for (const std::string& e : errors) test::fail(__FILE__, __LINE__, std::string(file.name) + ": " + e);
            CHECK_EQ(ax.transform, 0x4020u);
            CHECK_EQ(ax.transform_slot, 0x623e4u);
            CHECK_EQ(ax.output_width_offset, 0x1ecu);
            continue;
        }
        CHECK_EQ(b.module, std::string("game.dll"));
        BuildMappings bound;
        CHECK(bind_build(b, bound, errors));
        for (const std::string& e : errors) test::fail(__FILE__, __LINE__, std::string(file.name) + ": " + e);

        if (b.name == "1.27b") {
            found_127b = true;
            CHECK_EQ(b.sha256, std::string("d51e5680243fc90e19c9d6074f7fac433c466d3cf5f46e2364291725574d8236"));
            CHECK_EQ(bound.jass.bind_native, 0x0090d120u);
            CHECK_EQ(bound.jass.init_natives_calls[2], 0x001e37a2u);
            CHECK_EQ(bound.ui.layout_offset, 0xb4u);
            CHECK_EQ(bound.ui.main_menu_event_offset, 3u * 4);
            CHECK_EQ(bound.ui.main_menu_setup_offset, 55u * 4);
            CHECK_EQ(bound.ui.anim_tag_options, 0x17u);
            CHECK_EQ(bound.play.selection_units_offset, 0x1e8u);
            CHECK_EQ(bound.play.unit_flag_structure, 0x10000u);
            CHECK_EQ(bound.play.handle_first, 0x100000u);
            CHECK_EQ(bound.play.spell_target_x_slot, 243u * 4);
            CHECK_EQ(bound.play.player_state_size, 0x10u);
            CHECK(bound.blp.open != 0);
            CHECK_EQ(bound.d3d.device_offset, 0x584u);
            CHECK_EQ(bound.gl.create_context, 0x0013af40u);
            CHECK_EQ(bound.gl.destroy_context, 0x0013afa0u);
            CHECK_EQ(bound.gl.fullscreen_offset, 0x9cu);
            CHECK_EQ(bound.sound.create_midi, 0x00356c90u);
            CHECK_EQ(bound.sound.sound_offset, 0x24u);
            CHECK_EQ(bound.sound.midi_offset, 0x28u);
            CHECK_EQ(bound.sound.ambient_category, 8u);
        }
    }
    CHECK(found_127b);
    CHECK(found_ax);
}

// A build without RTTI (1.21b) knows a frame's class only from the vtables
// its file lists ("is"): every class Tome checks by name (frames::is_a,
// is_class) must be in one, or that check is false on that build (the
// handshake didn't see 1.21b's lobby, typing() missed its chat box).
TEST(mappings_classes_tome_checks_are_known_without_rtti) {
    static const char* const kChecked[] = {"CGameChatroom", "CEditBox", "CControl", "CTextFrame", "CSpriteFrame",
                                           "CChatEditBar"};
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        mappings::Build b;
        if (!parse_text(mappings::kEmbeddedFiles[i].text, b).ok || b.name >= "1.22a") continue;  // 1.22a on has RTTI
        for (const char* name : kChecked) {
            bool known = false;
            for (const mappings::Symbol& sym : b.symbols) {
                known = known || std::find(sym.classes.begin(), sym.classes.end(), name) != sym.classes.end();
            }
            if (!known) test::fail(__FILE__, __LINE__, b.name + ": no vtable lists " + name);
        }
    }
}

// Every build maps what 1.27b and 1.26a map, but for what isn't in that
// build's code: each name missing from a file is listed here with the
// builds that lack it and the reason. A symbol added to either file without
// the other builds' fails here until they map it too or it's listed.
TEST(mappings_every_build_maps_what_127b_and_126a_do) {
    struct Absent {
        const char* name;
        const char* from;   // the first build that lacks it
        const char* until;  // and the first after it that has it again ("" none)
        const char* why;    // (versions compare as text: 1.21b < 1.27a)
    };
    static const Absent kAbsent[] = {
        {"CCommandCard::AddButton.pos_check", "", "1.27b", "the position check came with 1.27b"},
        {"CGameUI::SetCommandButtonPos.pos_check_button", "", "1.27b", "the position check came with 1.27b"},
        {"CGameUI::SetCommandButtonPos.pos_check_data", "", "1.27b", "the position check came with 1.27b"},
        {"CrashHandler::Filter", "", "1.27b", "game.dll's own crash handler came with 1.27b (1.27a uses Storm's)"},
        {"CrashHandler::Install", "", "1.27b", "game.dll's own crash handler came with 1.27b (1.27a uses Storm's)"},
        {"CrashHandler::Remove", "", "1.27b", "game.dll's own crash handler came with 1.27b (1.27a uses Storm's)"},
        {"CameraPresets", "", "1.27a",
         "the wheel's zoom table came with 1.27a; older getters build other presets on the stack from constants"},
        {"JassLocalVarDesc::ctor", "", "1.27a",
         "one constructor for every variable kind (JassVarDesc::ctor; 1.26a's local-only wrapper has no callers)"},
        {"JassVarDesc::ctor", "1.27a", "", "split into one constructor per kind (JassLocalVarDesc::ctor for locals)"},
        {"__report_gsfailure", "", "1.22a", "MSVC 6 has no /GS checks"},
        {"CGameUI.healthbars", "", "1.22a", "no Always Show Health Bars option yet (no healthbars string in either file)"},
        {"CNetEventSyncStoredInteger::Init", "", "1.22a", "inlined: CNetEventGameCache::Init and the vtable instead"},
        {"NetSendAction", "", "1.22a", "its callers serialize the action inline, then NetScheduleAction"},
        {"NetSendLobbyEvent", "", "1.22a",
         "its callers serialize the message inline: NetSendLobbyMessage and its parts instead"},
        {"Scheduler::SetPeriod", "", "1.22a",
         "no maxfps option, and no settable frame period: War3.exe's scheduler keeps none"},
    };
    auto lacks = [](const Absent& a, const std::string& build) {
        return build >= a.from && (!*a.until || build < a.until);
    };
    std::vector<mappings::Build> references;
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        std::string name = mappings::kEmbeddedFiles[i].name;
        if (name != "1.27b.json" && name != "1.26a.json") continue;
        references.emplace_back();
        CHECK(parse_text(mappings::kEmbeddedFiles[i].text, references.back()).ok);
    }
    CHECK_EQ(references.size(), size_t(2));
    std::vector<std::string> wanted;
    for (const mappings::Build& r : references) {
        for (const mappings::Symbol& sym : r.symbols) {
            if (std::find(wanted.begin(), wanted.end(), sym.name) == wanted.end()) wanted.push_back(sym.name);
        }
    }
    std::vector<std::string> used;
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        mappings::Build b;
        if (!parse_text(mappings::kEmbeddedFiles[i].text, b).ok || b.module != "game.dll") continue;
        for (const std::string& name : wanted) {
            if (b.find(name)) continue;
            bool listed = false;
            for (const Absent& a : kAbsent) {
                if (name == a.name && lacks(a, b.name)) {
                    listed = true;
                    used.push_back(a.name);
                }
            }
            if (!listed) test::fail(__FILE__, __LINE__, b.name + " doesn't map \"" + name + "\" (1.27b or 1.26a does)");
        }
        // A listed name a build maps after all: the list is out of date.
        for (const Absent& a : kAbsent) {
            if (lacks(a, b.name) && b.find(a.name)) {
                test::fail(__FILE__, __LINE__, b.name + " maps \"" + a.name + "\", listed as missing: " + a.why);
            }
        }
    }
    for (const Absent& a : kAbsent) {
        if (std::find(used.begin(), used.end(), a.name) == used.end()) {
            test::fail(__FILE__, __LINE__, std::string("\"") + a.name + "\" is listed as missing, but no build lacks it");
        }
    }
}

// "module": a file can describe another DLL; each binds only as its own.
TEST(mappings_module_field) {
    mappings::Build b;
    CHECK(parse_text(with_symbols(""), b).ok);
    CHECK_EQ(b.module, std::string("game.dll"));
    std::string text = with_symbols(R"j("BlzFilter.width": {"kind": "offset", "value": 1})j");
    text.insert(1, R"("module": "blizzard.ax", )");
    CHECK(parse_text(text, b).ok);
    CHECK_EQ(b.module, std::string("blizzard.ax"));
    BuildMappings bound;
    std::vector<std::string> errors;
    CHECK(!bind_build(b, bound, errors));
    CHECK(!errors.empty() && errors[0].find("not game.dll") != std::string::npos);
    BlizzardAxMappings ax;
    errors.clear();
    CHECK(!bind_blizzard_ax(b, ax, errors));  // only BlzFilter.width mapped
    CHECK(!errors.empty());

    text = with_symbols("");
    text.insert(1, R"("module": "Game.DLL", )");
    CHECK(has_error_containing(parse_text(text, b), "lowercase file name"));
    text = with_symbols("");
    text.insert(1, R"("module": 5, )");
    CHECK(has_error_containing(parse_text(text, b), "lowercase file name"));
}

// A function's checked bytes stay inside it: a pattern that runs into the
// next mapped function stops matching once that one is hooked (its first
// bytes become a jmp), and the first function can't be hooked any more.
TEST(mappings_byte_patterns_end_before_the_next_function) {
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        mappings::Build b;
        parse_text(mappings::kEmbeddedFiles[i].text, b);
        std::vector<const mappings::Symbol*> functions;
        for (const mappings::Symbol& sym : b.symbols) {
            if (sym.kind == mappings::Kind::Function) functions.push_back(&sym);
        }
        std::sort(functions.begin(), functions.end(),
                  [](const mappings::Symbol* x, const mappings::Symbol* y) { return x->value < y->value; });
        for (size_t f = 0; f + 1 < functions.size(); ++f) {
            const mappings::Symbol& sym = *functions[f];
            const mappings::Symbol& next = *functions[f + 1];
            if (sym.value + sym.bytes.size() > next.value) {
                test::fail(__FILE__, __LINE__, b.name + ": " + sym.name + "'s bytes run into " + next.name);
            }
        }
    }
}

// blp-guard's symbols are optional: a build without them still binds (the
// patch is skipped), but a mistyped one is still an error.
TEST(mappings_bind_blp_symbols_are_optional) {
    for (size_t i = 0; i < mappings::kEmbeddedFileCount; ++i) {
        const mappings::EmbeddedFile& file = mappings::kEmbeddedFiles[i];
        if (std::string(file.name) != "1.27b.json") continue;
        mappings::Build b;
        CHECK(parse_text(file.text, b).ok);
        std::vector<mappings::Symbol> all = b.symbols;
        std::erase_if(b.symbols, [](const mappings::Symbol& s) { return s.name.starts_with("CBLPFile"); });
        CHECK(b.symbols.size() + 4 == all.size());
        BuildMappings bound;
        std::vector<std::string> errors;
        CHECK(bind_build(b, bound, errors));
        CHECK(errors.empty());
        CHECK_EQ(bound.blp.open, 0u);
        CHECK_EQ(bound.blp.header_copy, 0u);

        b.symbols = all;
        for (mappings::Symbol& s : b.symbols) {
            if (s.name == "CBLPFile.size") s.kind = mappings::Kind::Constant;
        }
        errors.clear();
        CHECK(!bind_build(b, bound, errors));
        CHECK_EQ(errors.size(), size_t(1));
    }
}

namespace {

mappings::ParseResult parse_mod_text(const std::string& text, const mappings::Build& running, mappings::Build& out) {
    json::Value root;
    auto r = json::parse(text, root);
    if (!r.ok) {
        test::fail(__FILE__, __LINE__, "bad JSON in test: " + r.error);
        return {};
    }
    return mappings::parse_mod_build(root, running, out);
}

mappings::Build running_build() {
    mappings::Build b;
    b.name = "1.27b";
    b.file_version = "1.27.1.7085";
    b.pe_timestamp = 0x584a499e;
    b.size_of_image = 0x1000;
    b.sha256 = "d51e5680243fc90e19c9d6074f7fac433c466d3cf5f46e2364291725574d8236";
    return b;
}

} // namespace

// A mod's own file: no header needed, and the running build's is filled in.
TEST(mappings_mod_file_without_a_header) {
    const mappings::Build running = running_build();
    mappings::Build b;
    auto r = parse_mod_text(R"j({"schema": 2, "symbols": {
        "CUnit::Foo": {"kind": "function", "rva": "0x100", "conv": "thiscall", "sig": "int(void* this, int a)",
                       "bytes": "55 8b ec 83 ec 10"},
        "CUnit.bar": {"kind": "offset", "value": "0x48"}
    }})j", running, b);
    for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, e);
    CHECK(r.ok);
    CHECK_EQ(b.name, std::string("1.27b"));
    CHECK_EQ(b.module, std::string("game.dll"));
    CHECK_EQ(b.size_of_image, 0x1000u);
    CHECK_EQ(b.sha256, running.sha256);
    const mappings::Symbol* fn = b.find("CUnit::Foo");
    CHECK(fn && fn->kind == Kind::Function && fn->value == 0x100 && fn->bytes.size() == 6);
    CHECK(b.find("CUnit.bar") && b.find("CUnit.bar")->value == 0x48);

    // The same checks on symbols as Tome's own files, with the running build's size.
    r = parse_mod_text(R"j({"schema": 2, "symbols": {
        "Far": {"kind": "data", "rva": "0x2000"},
        "NoBytes": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)"},
        "has/slash": {"kind": "constant", "value": 1}
    }})j", running, b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "symbol \"Far\": rva is outside the image"));
    CHECK(has_error_containing(r, "symbol \"NoBytes\": missing \"bytes\""));
    CHECK(has_error_containing(r, "symbol \"has/slash\": names use"));
}

// "size": a function's length, optional; at least its bytes, inside the image.
TEST(mappings_function_size) {
    const mappings::Build running = running_build();
    mappings::Build b;
    auto r = parse_mod_text(R"j({"schema": 2, "symbols": {
        "Sized": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)",
                  "bytes": "55 8b ec 83 ec 10", "size": "0x40"},
        "Unsized": {"kind": "function", "rva": "0x200", "conv": "cdecl", "sig": "void(void)",
                    "bytes": "55 8b ec 83 ec 10"}
    }})j", running, b);
    for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, e);
    CHECK(b.find("Sized") && b.find("Sized")->size == 0x40);
    CHECK(b.find("Unsized") && b.find("Unsized")->size == 0);

    r = parse_mod_text(R"j({"schema": 2, "symbols": {
        "Short": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)",
                  "bytes": "55 8b ec 83 ec 10", "size": 4},
        "Long": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)",
                 "bytes": "55 8b ec 83 ec 10", "size": "0x1000"},
        "Data": {"kind": "data", "rva": "0x300", "size": 4}
    }})j", running, b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "symbol \"Short\": \"size\" must be at least as long as \"bytes\""));
    CHECK(has_error_containing(r, "symbol \"Long\": \"size\" runs past the end of the image"));
    CHECK(has_error_containing(r, "symbol \"Data\": only functions have a \"size\""));
}

// "is": a vtable's classes, for builds without RTTI; "module": a symbol in
// War3.exe (game.dll imports much of the engine from it before 1.22a), its
// RVA not bounded by game.dll's image.
TEST(mappings_classes_and_symbol_module) {
    mappings::Build b;
    auto r = parse_text(with_symbols(R"j(
        "CMainMenu.vtable": {"kind": "data", "rva": "0x100", "is": ["CMainMenu", "CFrame", "CLayoutFrame"]},
        "UITimer::Fire": {"kind": "function", "rva": "0x410d0", "conv": "fastcall", "sig": "int(void* a, void* b)",
                          "module": "war3.exe", "bytes": "8b 42 18 a3 ac f7 45 00"},
        "Timers": {"kind": "data", "rva": "0x5f7ac", "module": "war3.exe"},
        "Import.AIL_open_digital_driver": {"kind": "import", "rva": "0x4b744", "conv": "stdcall",
                                           "sig": "void*(uint32_t a, int32_t b, int32_t c, uint32_t d)",
                                           "target": "mss32.dll!_AIL_open_digital_driver@16", "module": "war3.exe"}
    )j"), b);
    for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, e);
    const mappings::Symbol* vt = b.find("CMainMenu.vtable");
    CHECK(vt && vt->classes.size() == 3 && vt->classes[1] == "CFrame" && vt->module.empty());
    const mappings::Symbol* fire = b.find("UITimer::Fire");
    CHECK(fire && fire->module == "war3.exe" && fire->value == 0x410d0);
    CHECK(b.find("Timers") && b.find("Timers")->module == "war3.exe");
    const mappings::Symbol* open = b.find("Import.AIL_open_digital_driver");
    CHECK(open && open->module == "war3.exe" && open->kind == mappings::Kind::Import);

    r = parse_text(with_symbols(R"j(
        "NoClasses": {"kind": "data", "rva": "0x100", "is": []},
        "BadName": {"kind": "data", "rva": "0x100", "is": ["CFrame", "not a name"]},
        "OnFunction": {"kind": "function", "rva": "0x100", "conv": "cdecl", "sig": "void(void)", "is": ["CFrame"]},
        "OtherModule": {"kind": "data", "rva": "0x100", "module": "storm.dll"},
        "ModuleOffset": {"kind": "offset", "value": "0x10", "module": "war3.exe"},
        "Outside": {"kind": "data", "rva": "0x2000"}
    )j"), b);
    CHECK(!r.ok);
    for (const char* name : {"NoClasses", "BadName", "OnFunction"}) {
        CHECK(has_error_containing(r, (std::string("\"") + name + "\": \"is\" must be a list").c_str()));
    }
    for (const char* name : {"OtherModule", "ModuleOffset"}) {
        CHECK(has_error_containing(r, (std::string("\"") + name + "\": \"module\" can only be").c_str()));
    }
    CHECK(has_error_containing(r, "\"Outside\": rva is outside the image"));
}

// A symbol in War3.exe binds none of Tome's fields: they're game.dll RVAs.
TEST(mappings_bind_refuses_other_modules) {
    mappings::Build b;
    auto r = parse_text(with_symbols(R"j(
        "RCString::GetText": {"kind": "function", "rva": "0x100", "conv": "thiscall", "sig": "void(void* s)",
                              "module": "war3.exe", "bytes": "55 8b ec 83 ec"}
    )j"), b);
    for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, e);
    std::vector<std::string> errors;
    BuildMappings bound;
    CHECK(!bind_build(b, bound, errors));
    bool found = false;
    for (const std::string& e : errors) found = found || e == "\"RCString::GetText\" is mapped in war3.exe; Tome needs it in game.dll";
    CHECK(found);
}

// A header field it does have must be the running build's.
TEST(mappings_mod_file_header_must_match) {
    const mappings::Build running = running_build();
    mappings::Build b;
    auto r = parse_mod_text(R"({"schema": 2, "name": "1.27b", "file_version": "1.27.1.7085",
        "pe_timestamp": "0x584a499e", "size_of_image": 4096,
        "sha256": "d51e5680243fc90e19c9d6074f7fac433c466d3cf5f46e2364291725574d8236", "symbols": {}})", running, b);
    for (const std::string& e : r.errors) test::fail(__FILE__, __LINE__, e);
    CHECK(r.ok);

    r = parse_mod_text(R"({"schema": 2, "name": "1.26a", "file_version": 3, "pe_timestamp": "0x1",
        "sha256": "00", "module": "blizzard.ax", "symbols": {}})", running, b);
    CHECK(!r.ok);
    CHECK(has_error_containing(r, "build: \"name\" isn't this build's (1.27b: \"1.27b\")"));
    CHECK(has_error_containing(r, "build: \"file_version\" isn't this build's"));
    CHECK(has_error_containing(r, "build: \"pe_timestamp\" isn't this build's (1.27b: \"0x584a499e\")"));
    CHECK(has_error_containing(r, "build: \"sha256\" isn't this build's"));
    CHECK(has_error_containing(r, "build: \"module\" must be \"game.dll\""));

    r = parse_mod_text(R"({"schema": 3, "symbols": {}})", running, b);
    CHECK(has_error_containing(r, "unsupported schema 3"));
    r = parse_mod_text(R"({"schema": 2})", running, b);
    CHECK(has_error_containing(r, "missing \"symbols\" object"));
}

TEST(mappings_split_mod_symbol) {
    std::string_view id, local;
    CHECK(mappings::split_mod_symbol("mymod/CUnit::Foo", id, local));
    CHECK(id == "mymod" && local == "CUnit::Foo");
    CHECK(!mappings::split_mod_symbol("CUnit::Foo", id, local));
    CHECK(!mappings::split_mod_symbol("/Foo", id, local));
    CHECK(!mappings::split_mod_symbol("mymod/", id, local));
    CHECK(!mappings::split_mod_symbol("a/b/c", id, local));
}
