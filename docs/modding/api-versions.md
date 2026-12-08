# API versions

The API version is a number that goes up by one whenever `tome.h` gains
functions or fields, and never for anything else. It moves on its own,
apart from Tome's release version (`0.1.0`) and the mapping schema. The
current API version is **20** (`TOME_API_VERSION` in `tome.h`).

`tome.h` is append-only: nothing released is moved, removed or changed, and
a test in Tome's repository pins the offset of every released field. So a
mod built against an older API version keeps working with every later
Tome. A mod built against a newer `tome.h` can run on an older Tome too, if
it checks before it uses what the older Tome lacks.

## What each version added

| Version | Added |
|---------|-------|
| 1 | The initial table: `size`, `api_version`, `tome_version`, `log`, `game_info`, `mod_id`, `mod_version`, `mod_dir`, `config_dir`, and `register_native` for natives with integer, real, boolean and handle arguments. |
| 2 | `resolve`: the mapping database, game functions and data by name. |
| 3 | Frames: `on_ui` (the main menu only), `load_fdf`, `load_toc`, `frame_get`, `frame_create`, `frame_set_point`, `frame_set_text`, `frame_set_visible`, `frame_set_animation`, `frame_on_click`. |
| 4 | Hooks: `hook`, `unhook`, `hook_call_next`. |
| 5 | Events, chat commands and every screen: `on_event`, `register_command`, `display_text`, `ui_root`; `on_ui` for the other menu screens, the loading and score screens, and the in-game UI. Events: map load, game start and end, ticks, game ticks. |
| 6 | JASS strings and code: `jass_string`, `jass_string_create`, `jass_code_call`, `jass_code_execute`. |
| 7 | Settings and keybinds: `setting_bool`, `setting_int`, `setting_number`, `setting_string`, the `set_setting_*` functions, `on_setting_changed`, `on_keybind`, `keybind_name`. |
| 8 | Gameplay events (selection, chat, pause and resume, unit and item events, results, saved games) with unit fields in `tome_event_info`, and `selection`. |
| 9 | Hooks on functions game.dll imports from other DLLs (`TOME_SYMBOL_IMPORT`, names such as `"Import.GetTickCount"`). No new functions. |
| 10 | Popups and restarting: `popup`, `popup_close`, `restart_game`. |
| 11 | Services and messages between mods: `service_register`, `service_unregister`, `service_get`, `on_service`, `subscribe`, `publish`. |
| 12 | More events: spells, damage, target acquired, decay, detection, Esc and arrow keys, destructable and item deaths, dialog clicks, skill and build menus, level end, units created and removed, hero experience, player resources, day and night; new fields in `tome_event_info`. No new functions. |
| 13 | The map script's memhack pattern: `tome_event_info.script_shadows`, `map_script_shadows`. |
| 14 | The game's files: `read_game_file`. |
| 15 | The game's edition: `tome_game_info.edition` (Reign of Chaos or The Frozen Throne). No new functions. |
| 16 | Game objects: `object_type`, `object_of`, `handle_of`, `player_object`, `unit_info`, `get_property`, `set_property`, `jass_call`, `get_keyed_property`, `set_keyed_property`, `list_objects`. |
| 17 | The game's host: `host_player`. |
| 18 | Messages between players: `net_send`, `on_net_message`. |
| 19 | Timers and desync checks: `timer_start`, `timer_stop`, `on_checksum`. |
| 20 | Versions and the installed mods: `version_compare`, `version_match`, `list_mods`, `mods_dir`, `check_metadata`, and `TOME_EVENT_MODS_CHANGED`. |

Each release names the API version it ships in Tome's `CHANGELOG.md`:
0.1.0 has API version 16, and versions 17 to 20 came after it.

`tome.h` marks each later addition with a comment such as `/* --- API
version 16: game objects --- */` in the table, or `/* API version 15:
check size before reading this. */` on a struct field. This book marks
them as "(API version N)".

## Checking at runtime

The table starts with:

```c
typedef struct tome_api {
    uint32_t size;               /* sizeof(tome_api) as known to Tome */
    uint32_t api_version;        /* TOME_API_VERSION of the running Tome */
    const char* tome_version;    /* e.g. "0.1.0" */
    ...
```

Check both before you call a function added after the version your mod
requires: `api_version` for the version, and `size` for whether the
running Tome's table reaches that far. `tome.h` has helpers that check
both:

| Helper | True if the running Tome has |
|--------|------------------------------|
| `tome_has_frames(api)` | Frames (3) |
| `tome_has_hooks(api)` | Hooks (4) |
| `tome_has_events(api)` | Events and chat commands (5) |
| `tome_has_jass_values(api)` | JASS strings and code (6) |
| `tome_has_settings(api)` | Settings and keybinds (7) |
| `tome_has_units(api)` | Gameplay events and `selection` (8) |
| `tome_has_import_hooks(api)` | Import hooks (9) |
| `tome_has_popups(api)` | Popups and `restart_game` (10) |
| `tome_has_services(api)` | Services and messages between mods (11) |
| `tome_has_more_events(api)` | The version 12 events; `on_event` refuses them before |
| `tome_has_script_shadows(api)` | `map_script_shadows` (13) |
| `tome_has_objects(api)` | Game objects (16) |
| `tome_has_host_player(api)` | `host_player` (17) |
| `tome_has_net_messages(api)` | Messages between players (18) |
| `tome_has_timers(api)` | Timers and desync checks (19) |
| `tome_has_mod_list(api)` | Versions and the installed mods (20) |

`tome_resolve(api, name)` checks for `resolve` (2) itself and returns 0 if
it's missing.

A mod can refuse to load on a Tome that's too old, as the C template does:

```c
TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* tome, tome_mod* mod) {
    api = tome;
    if (!tome_has_events(api)) return 1; /* needs API version 5 */
    ...
```

Or it can use newer parts only where they exist, as the `hello` example
does in `tome_mod_enable`:

```c
if (tome_has_jass_values(api)) {
    api->register_native(mod, "HelloGreet", (void*)hello_greet);
    /* ... */
}
if (tome_has_objects(api)) api->register_command(mod, "helloobj", on_objects_command, NULL);
if (tome_has_mod_list(api)) api->on_event(mod, TOME_EVENT_MODS_CHANGED, on_mods_changed, NULL);
```

For a version without a helper, compare `api_version` and check that
`size` covers the field, as `tome.h`'s helpers do:

```c
if (tome->api_version < 2 || tome->size < offsetof(tome_api, resolve) + sizeof(tome->resolve)) {
    return 1; /* needs resolve (API version 2) */
}
```

### Struct fields

Structs Tome fills in (`tome_event_info`, `tome_game_info`, `tome_unit`,
`tome_mod_info`) start with their own `size`. A field added in a later API
version is only there if `size` reaches it:

```c
const tome_game_info* game = api->game_info();
int32_t edition = TOME_EDITION_UNKNOWN;
if (game->size >= offsetof(tome_game_info, edition) + sizeof(game->edition)) {
    edition = game->edition;  /* API version 15 */
}
```

Structs a mod fills in for Tome, such as `tome_popup`, also start with
`size`: set it to `sizeof` the struct you built against, so Tome knows
which fields you set.

### In C++ and Rust

- C++: `mod.call(&tome_api::<function>, ...)` checks the table first and
  returns `TOME_ERR_UNAVAILABLE` (or 0) on an older Tome.
  `mod.has(&tome_api::popup)` asks, `tome::has_field(info,
  &tome_event_info::amount)` checks a struct field, and
  `tome::sized<tome_popup>()` sets `size` for you.
- Rust: every method of the `tome` crate checks the version and returns
  `Error::UNAVAILABLE` (or nothing) when the running Tome lacks the
  function. `tome.has(N)` asks, `tome.api_version()` gives the number,
  and `tome::API_VERSION` is the version the crate was built for. Event
  fields an older Tome doesn't fill read as empty, 0 or `None`.

See [C++ and Rust](cpp-and-rust.md).

### WebAssembly mods

A WebAssembly module imports each function by name. Tome refuses a module
that imports a function it doesn't have, so a module built against a newer
SDK doesn't load on an older Tome ([WebAssembly internals](../wasm-mods.md)).
`tome_wasm_game_info` carries its own `size` for `edition` (API version
15).
