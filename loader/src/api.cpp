// SPDX-License-Identifier: GPL-3.0-or-later
#include "api.h"

#include "core/metadata_check.h"
#include "core/package_verify.h"
#include "core/version.h"
#include "desync.h"
#include "events.h"
#include "frames.h"
#include "guard.h"
#include "handshake.h"
#include "hooks.h"
#include "intermod.h"
#include "keybinds.h"
#include "log.h"
#include "mod_manager.h"
#include "mod_mappings.h"
#include "natives.h"
#include "lobby_messages.h"
#include "net_messages.h"
#include "objects.h"
#include "packages.h"
#include "paths.h"
#include "sha256.h"
#include "popups.h"
#include "settings_api.h"
#include "shade.h"
#include "storm.h"
#include "timers.h"
#include "units.h"
#include "unwind.h"

#include <windows.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace tome {
namespace {

std::string g_build_name;
std::string g_file_version;
tome_game_info g_game_info;
const mappings::Build* g_mappings = nullptr;  // the running build's, or null (check_metadata)
std::vector<tome_symbol> g_symbols;  // the running build's mapping database
tome_api g_api;

void TOME_CALL api_log(tome_mod* mod, tome_log_level level, const char* message) {
    const char* id = mod ? mod->id.c_str() : "?";
    if (!message) message = "(null)";
    switch (level) {
    case TOME_LOG_DEBUG: TOME_DEBUG("[%s] %s", id, message); break;
    case TOME_LOG_INFO:  TOME_INFO("[%s] %s", id, message); break;
    case TOME_LOG_WARN:  TOME_WARN("[%s] %s", id, message); break;
    default:             TOME_ERROR("[%s] %s", id, message); break;
    }
}

const tome_game_info* TOME_CALL api_game_info() {
    return &g_game_info;
}

const char* TOME_CALL api_mod_id(tome_mod* mod) {
    return mod ? mod->id.c_str() : "";
}

const char* TOME_CALL api_mod_version(tome_mod* mod) {
    return mod ? mod->version.c_str() : "";
}

const char* TOME_CALL api_mod_dir(tome_mod* mod) {
    return mod ? mod->dir.c_str() : "";
}

const char* TOME_CALL api_config_dir(tome_mod* mod) {
    if (!mod) return "";
    CreateDirectoryW(mod->config_dir_w.c_str(), nullptr);
    return mod->config_dir.c_str();
}

tome_result TOME_CALL api_register_native(tome_mod* mod, const char* name, void* fn) {
    if (!mod || !name || !fn) return TOME_ERR_INVALID_ARGUMENT;
    switch (natives::attach(mod->id, name, fn, mod)) {
    case natives::AttachResult::Ok:
        break;
    case natives::AttachResult::NotDeclared:
        TOME_ERROR("[%s] register_native(%s): not declared in tome.mod.json \"natives\"", mod->id.c_str(), name);
        return TOME_ERR_NOT_DECLARED;
    case natives::AttachResult::NotOwner:
        TOME_ERROR("[%s] register_native(%s): declared by another mod", mod->id.c_str(), name);
        return TOME_ERR_NOT_OWNER;
    }
    std::string owner = mod->id, native = name;
    mod->add_revoker([owner, native] { natives::detach(owner, native); });
    return TOME_OK;
}

const tome_symbol* TOME_CALL api_resolve(const char* name) {
    if (!name) return nullptr;
    for (const tome_symbol& sym : g_symbols) {
        if (std::strcmp(sym.name, name) == 0) return &sym;
    }
    return mod_mappings::resolve(name);  // "<mod id>/<name>": a mod's own mapping file
}

int32_t TOME_CALL api_host_player() {
    if (!frames::on_main_thread()) return -1;
    return handshake::host_slot();
}

tome_result TOME_CALL api_version_compare(int32_t kind, const char* a, const char* b, int32_t* order) {
    if (order) *order = 0;
    if (!a || !b || !order || (kind != TOME_VERSION_MOD && kind != TOME_VERSION_GAME)) return TOME_ERR_INVALID_ARGUMENT;
    int result = 0;
    if (!compare_versions(kind == TOME_VERSION_GAME, a, b, result)) return TOME_ERR_INVALID_ARGUMENT;
    *order = result;
    return TOME_OK;
}

int32_t TOME_CALL api_version_match(int32_t kind, const char* range, const char* version) {
    if (!range || !version || (kind != TOME_VERSION_MOD && kind != TOME_VERSION_GAME)) return -1;
    return match_version(kind == TOME_VERSION_GAME, range, version);
}

int32_t TOME_CALL api_list_mods(tome_mod* mod, tome_mod_info* out, uint32_t info_size, int32_t max) {
    if (!mod || max < 0 || (max > 0 && (!out || info_size < sizeof(uint32_t)))) return -1;
    std::shared_ptr<const mod_list::Snapshot> list = mod_manager().mod_list();
    if (!list) return 0;
    if (max > 0) {
        // Keeps the strings alive; the snapshot it held before goes now.
        ExclusiveLock hold(mod->lock);
        mod->listed_mods = list;
    }
    return list->fill(out, info_size, max);
}

int32_t TOME_CALL api_check_metadata(const char* text, size_t size, char* reason, size_t reason_size) {
    MetadataCheck check;
    if (!text && size > 0) {
        check.reason = "no text";
    } else {
        check = check_metadata_text(std::string_view(text ? text : "", size), mod_manager().environment(), g_mappings,
                                    !shade::active() || shade::can_load_dlls());
    }
    copy_text(check.reason, reason, reason_size);
    return check.result;
}

void copy_field(const std::string& text, char* out, size_t size) {
    copy_text(text, out, size);
}

int32_t TOME_CALL api_verify_package(const char* path, tome_package_info* out, char* error, size_t error_size) {
    if (error && error_size) error[0] = '\0';
    if (!path || !path[0] || !out || out->size < sizeof(tome_package_info)) return -1;
    const uint32_t size = out->size;
    std::memset(out, 0, sizeof(*out));
    out->size = size < sizeof(tome_package_info) ? size : static_cast<uint32_t>(sizeof(tome_package_info));
    std::string archive, problem;
    if (!packages::read_package(widen(std::string(path)), archive, problem)) {
        copy_text(problem, error, error_size);
        return 0;
    }
    package_verify::Result r = package_verify::analyze(archive, [](std::string_view data) { return sha256_bytes(data); });
    if (!r.ok) {
        copy_text(r.error, error, error_size);
        return 0;
    }
    MetadataCheck check = check_metadata_text(r.metadata, mod_manager().environment(), g_mappings,
                                              !shade::active() || shade::can_load_dlls());
    out->compatible = check.result;
    out->signature = r.signature == package_verify::Signature::Valid     ? TOME_SIGNATURE_VALID
                     : r.signature == package_verify::Signature::Invalid ? TOME_SIGNATURE_INVALID
                                                                         : TOME_SIGNATURE_NONE;
    copy_field(r.id, out->id, sizeof(out->id));
    copy_field(r.version, out->version, sizeof(out->version));
    copy_field(r.signer, out->signer, sizeof(out->signer));
    copy_field(r.code_hash, out->code_hash, sizeof(out->code_hash));
    copy_field(r.metadata_sha256, out->metadata_sha256, sizeof(out->metadata_sha256));
    std::string reason = check.reason;
    if (!r.signature_problem.empty()) reason += (reason.empty() ? "" : "; ") + r.signature_problem;
    copy_field(reason, out->reason, sizeof(out->reason));
    return 1;
}

const char* TOME_CALL api_mods_dir() {
    return mod_manager().mods_dir_utf8().c_str();
}

size_t TOME_CALL api_read_game_file(const char* name, void* buffer, size_t size) {
    std::string data;
    if (!name || !storm::init() || !storm::read_file(name, data)) return 0;
    if (buffer && size) std::memcpy(buffer, data.data(), data.size() < size ? data.size() : size);
    return data.size();
}

bool valid_phase(int32_t phase) {
    return phase == TOME_HOOK_BEFORE || phase == TOME_HOOK_REPLACE || phase == TOME_HOOK_AFTER;
}

tome_result TOME_CALL api_hook(tome_mod* mod, const char* name, int32_t phase, int32_t priority, tome_hook_fn fn,
                               void* user) {
    if (!mod || !name || !fn || !valid_phase(phase)) return TOME_ERR_INVALID_ARGUMENT;
    if (hooks::is_reserved(name)) {
        TOME_ERROR("[%s] hook(%s): reserved by a built-in Tome patch; mods can't hook it", mod->id.c_str(), name);
        return TOME_ERR_NOT_OWNER;
    }
    std::string error;
    hooks::Target* target = hooks::find_or_install(name, error);
    if (!target) {
        TOME_ERROR("[%s] hook(%s): %s", mod->id.c_str(), name, error.c_str());
        return TOME_ERR_UNAVAILABLE;
    }
    hooks::Handler handler;
    handler.mod = mod;
    handler.phase = phase;
    handler.priority = priority;
    handler.fn = fn;
    handler.user = user;
    handler.name = hooks::handler_name(target, name);
    handler.gate = std::make_shared<hooks::Gate>();
    // The mod's DLL is freed only once no handler of it runs (ModManager::unload).
    // Under the mod's lock: hook() may run on any thread, alongside disable.
    ExclusiveLock hold(mod->lock);
    std::erase_if(mod->hook_gates, [](const auto& g) { return g->revoked && g->busy == 0; });
    mod->hook_gates.push_back(handler.gate);
    hooks::add(target, handler);
    // Removes exactly this registration (the same fn and user may be hooked twice).
    const hooks::Gate* gate = handler.gate.get();
    mod->revokers.push_back({[target, gate] { hooks::remove_gate(target, gate); }, gate});
    return TOME_OK;
}

tome_result TOME_CALL api_unhook(tome_mod* mod, const char* name, int32_t phase, tome_hook_fn fn, void* user) {
    if (!mod || !name || !fn || !valid_phase(phase)) return TOME_ERR_INVALID_ARGUMENT;
    if (hooks::is_reserved(name)) return TOME_ERR_NOT_OWNER;  // a built-in patch owns it; nothing of the mod's to remove
    // Where the name hooks now, and where it did before a mod's file moved it.
    std::vector<const void*> removed;
    const std::string by_name = name;
    size_t count = 0;
    for (hooks::Target* target : hooks::targets_of(by_name)) {
        count += hooks::remove(target, mod, phase, fn, user, &removed, &by_name);
    }
    if (count == 0) return TOME_ERR_INVALID_ARGUMENT;
    mod->drop_revokers(removed);
    return TOME_OK;
}

void TOME_CALL api_hook_call_next(tome_hook_call* call) {
    hooks::call_next(call);
}

} // namespace

void init_api(const GameBuild& build) {
    g_build_name = build.known ? build.known->data->name : "unknown";
    g_file_version = build.file_version;

    g_game_info = {};
    g_game_info.size = sizeof(g_game_info);
    g_game_info.build_name = g_build_name.c_str();
    g_game_info.file_version = g_file_version.c_str();
    g_game_info.game_base = build.base;
    static_assert(static_cast<int32_t>(Edition::Unknown) == TOME_EDITION_UNKNOWN &&
                  static_cast<int32_t>(Edition::ReignOfChaos) == TOME_EDITION_REIGN_OF_CHAOS &&
                  static_cast<int32_t>(Edition::FrozenThrone) == TOME_EDITION_FROZEN_THRONE);
    g_game_info.edition = static_cast<int32_t>(build.edition);

    g_mappings = build.known ? build.known->data : nullptr;

    // The strings point into the database, which lives as long as the process.
    g_symbols.clear();
    if (build.known) {
        for (const mappings::Symbol& sym : build.known->data->symbols) {
            g_symbols.push_back(mod_mappings::to_api_symbol(sym, sym.name.c_str(), build.base));
        }
    }

    guard::set_frame_counter(events::frames);

    g_api = {};
    g_api.size = sizeof(g_api);
    g_api.api_version = TOME_API_VERSION;
    g_api.tome_version = TOME_VERSION;
    g_api.log = api_log;
    g_api.game_info = api_game_info;
    g_api.mod_id = api_mod_id;
    g_api.mod_version = api_mod_version;
    g_api.mod_dir = api_mod_dir;
    g_api.config_dir = api_config_dir;
    g_api.register_native = api_register_native;
    g_api.resolve = api_resolve;
    g_api.read_game_file = api_read_game_file;
    g_api.host_player = api_host_player;
    g_api.version_compare = api_version_compare;
    g_api.version_match = api_version_match;
    g_api.list_mods = api_list_mods;
    g_api.mods_dir = api_mods_dir;
    g_api.check_metadata = api_check_metadata;
    g_api.verify_package = api_verify_package;
    net_messages::fill_api(g_api);
    lobby_messages::fill_api(g_api);
    frames::fill_api(g_api);
    hooks::init(build.base, build.known ? build.known->data : nullptr);
    mod_mappings::init(build.base);
    g_api.hook = api_hook;
    g_api.unhook = api_unhook;
    g_api.hook_call_next = api_hook_call_next;
    events::fill_api(g_api);
    natives::fill_api(g_api);
    settings_api::fill_api(g_api);
    keybinds::fill_api(g_api);
    units::fill_api(g_api);
    popups::fill_api(g_api);
    intermod_api::fill_api(g_api);
    objects::fill_api(g_api);
    timers_api::fill_api(g_api);
    desync_api::fill_api(g_api);
}

const tome_api* api_table() {
    return &g_api;
}

} // namespace tome
