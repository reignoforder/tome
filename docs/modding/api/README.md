# The API

Everything a code mod does goes through one table of functions, the
`tome_api` that Tome hands to `tome_mod_load`. Because every registration
goes through it, Tome can undo all of a mod's registrations when the mod is
disabled. These chapters describe the table function by function, grouped
by topic.

The reference for every function is the header itself,
`sdk/include/tome/tome.h`. These chapters follow it and add how the pieces
fit together, examples, and what has and hasn't been tested in the game.
When this book and the header disagree, the header is right.

## How to read these chapters

Each function is listed with:

- its signature, as the field of `tome_api` declares it;
- the **API version** it arrived in (see [API versions](../api-versions.md));
- the **thread** it may be called from;
- what it returns, and the errors it can give.

Most chapters end with a table: function, API version, what it does.

Examples are in C unless the C++ or Rust helpers change how the call looks.
Most are taken from the SDK's examples (`sdk/examples/hello`,
`hello-cpp`, `sdk/rust/examples/hello-rs`, `hello-wasm`) and templates
(`sdk/templates/*`).

## The table a mod receives

A DLL mod exports `tome_mod_load`; Tome calls it once after loading the DLL:

```c
TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* api, tome_mod* mod);
```

- `api` is the function table. It stays valid for the whole session: keep
  the pointer in a static variable.
- `mod` is an opaque handle that identifies your mod. Most functions take it
  as their first argument, so Tome knows who is calling (for logging,
  ownership and undoing registrations). It is the same pointer in every
  lifecycle call and callback.
- Return 0 for success. Any other value means the mod failed to load, and it
  stays unloaded.

The other three lifecycle exports (`tome_mod_enable`, `tome_mod_disable`,
`tome_mod_unload`) are optional. Register natives, events, commands, UI
callbacks and keybinds in `tome_mod_enable`: Tome revokes all of them when the
mod is disabled, and calls `tome_mod_enable` again if the mod is turned back
on. [The mod lifecycle](../lifecycle.md) covers the order of these calls,
reloading and crashes.

```c
#include <tome/tome.h>

static const tome_api* api;

TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* tome, tome_mod* mod) {
    api = tome;
    if (!tome_has_events(api)) return 1; /* needs API version 5 */
    tome_logf(api, mod, TOME_LOG_INFO, "loaded (Tome %s)", api->tome_version);
    return 0;
}

/* Register everything here: Tome revokes it when the mod is disabled. */
TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->on_event(mod, TOME_EVENT_GAME_START, on_game_start, NULL);
    api->register_command(mod, "mycmod", on_command, NULL);
}
```

### The first fields

| Field | Type | What it is |
|-------|------|------------|
| `size` | `uint32_t` | `sizeof(tome_api)` as the running Tome knows it |
| `api_version` | `uint32_t` | `TOME_API_VERSION` of the running Tome |
| `tome_version` | `const char*` | Tome's own version, e.g. `"0.1.0"` |

The table only grows: new functions are added at the end, nothing is
removed or reordered. A mod built against an older `tome.h` works with a
newer Tome unchanged.

The other way round needs a check. A mod built against a newer `tome.h` may
run on an older Tome whose table ends before the function it wants. Reading
a field past `size` reads memory that isn't part of the table. Before you call
a function newer than the oldest API version your mod accepts, check both
numbers:

```c
/* By hand: the table is long enough to hold the field. */
if (api->api_version >= 10 &&
    api->size >= offsetof(tome_api, restart_game) + sizeof(api->restart_game)) {
    api->restart_game(mod);
}

/* Or with the helper tome.h has for each version. */
if (tome_has_popups(api)) {
    api->popup(mod, &p, on_chosen, NULL, NULL);
}
```

`tome.h` has a helper for each group: `tome_has_frames` (3), `tome_has_hooks`
(4), `tome_has_events` (5), `tome_has_jass_values` (6), `tome_has_settings`
(7), `tome_has_units` (8), `tome_has_import_hooks` (9), `tome_has_popups`
(10), `tome_has_services` (11), `tome_has_more_events` (12),
`tome_has_script_shadows` (13), `tome_has_objects` (16), `tome_has_host_player`
(17), `tome_has_net_messages` (18), `tome_has_timers` (19),
`tome_has_mod_list` (20). For versions without a helper (14, 15), compare
`api_version` and `size` as above.

A simpler rule: check once in `tome_mod_load` for the newest version you
use, and return 1 if it's missing. The player then sees on the mod's Details
page that it didn't load. Better still, set `"tome"` in
[tome.mod.json](../tome-mod-json.md) to the Tome versions that have what you
need, so Tome doesn't load the mod on an older one at all.

### Versioned structs

Structs that Tome fills in (`tome_game_info`, `tome_event_info`, `tome_unit`,
`tome_symbol`, `tome_mod_info`, ...) start with a `uint32_t size`: how many
bytes this Tome filled. Before you read a field added in a later API version,
check that `size` covers it. The header marks those fields ("API version 8:
check `size` before reading these").

```c
if (info->event == TOME_EVENT_MAP_LOAD &&
    info->size >= offsetof(tome_event_info, map_description) + sizeof(info->map_description)) {
    tome_logf(api, mod, TOME_LOG_INFO, "map description: %.60s", info->map_description);
}
```

Structs you hand to Tome (`tome_popup`) also start with `size`: set it to
`sizeof` the struct you built.

## Strings

- **UTF-8 everywhere.** Every string Tome and the game exchange is UTF-8:
  JASS strings, frame text, chat, settings, paths.
- **Owned by Tome** unless a function says otherwise. Strings Tome returns
  (`mod_id`, `mod_dir`, `config_dir`, `tome_version`, ...) stay valid until
  `tome_mod_unload` returns. Strings in a callback's arguments (event
  fields, chat command arguments, setting keys) are valid during the call
  only: copy what you need to keep.
- **Strings you pass** are copied by Tome where it keeps them (popups,
  frame text). You can free or reuse your buffer when the call returns.
- **Functions that copy into your buffer** (`setting_string`,
  `keybind_name`, `read_game_file`) work like `snprintf`: they write as much
  as fits and return the full length. Call once with `NULL` and size 0 to ask
  for the length.
- **Counting letters.** JASS's own `StringLength` and `SubString` count
  bytes, so a name in Greek or Chinese has more "characters" than letters.
  `<tome/utf8.h>`, included by `tome.h`, counts and cuts by code point
  (`tome_utf8_length`, `tome_utf8_offset`), checks and repairs UTF-8
  (`tome_utf8_valid`, `tome_utf8_sanitize`), and converts to and from the
  UTF-16 of Windows' wide functions (`tome_utf8_to_utf16`,
  `tome_utf16_to_utf8`).

## Handles and pointers

- `tome_mod*` identifies your mod. It's opaque: pass it back, never look inside.
- `tome_frame*` is the game's own frame object. It's valid while its screen
  exists. Look frames up by name in each screen's callback instead of
  keeping the pointer ([Frames and popups](ui.md)).
- Game objects (units, items, destructables, players) are `void*` pointers to
  the game's own objects. Tome checks each one before it uses it. Don't keep
  them for long: keep the JASS handle id instead ([Game objects](objects.md)).
- JASS values in natives (`tome_jass_handle`, `tome_jass_code`, ...) are
  32-bit numbers in the engine's ABI ([JASS natives](natives.md)).
- Ids Tome gives you (popups, timers) are `uint32_t` numbers, never 0 for a
  valid one.

## Callbacks

Every registration takes a C function pointer and a `void* user` that comes
back to the function unchanged. Use it for your own state, or pass `NULL`.

```c
typedef void (TOME_CALL *tome_event_fn)(tome_mod* mod, const tome_event_info* info, void* user);
```

All callbacks are `__cdecl` (`TOME_CALL`). Each one gets the calling
`tome_mod*` first.

**Lifetime.** A registration lasts until the mod is disabled. Then Tome
revokes all of them: natives return 0, events and commands stop, UI callbacks
and clicks are removed, frames the mod created are hidden. There is no
function to unregister an event, a chat command or a UI callback. Keep a
flag of your own if a handler should stop doing something earlier. A few
registrations replace an earlier one for the same thing (`frame_on_click` on
the same button, `on_keybind` with the same id, `register_command` with the
same name, `on_checksum`).

**Crashes.** Every call Tome makes into a mod runs under a guard. If your code
faults there (an access violation, a stack overflow, an uncaught C++
exception), Tome abandons that call, logs where it happened, and disables the
mod. The game keeps running. [Logging and performance](logging.md) shows
what the log says.

### Threads

The game isn't thread-safe. Tome calls mods on the game's main thread, one
call at a time: lifecycle functions, natives, event handlers, UI and click
callbacks, chat commands, keybinds, popups, timers. The exceptions:

- **Hooks** run on whatever thread called the hooked game function, usually
  but not always the main thread ([Hooks and mappings](hooks.md)).
- **The first load.** At startup, Tome loads and enables mods on a thread of
  its own (the bootstrap thread), which ends once the game runs. After
  that, everything runs on the main thread. So in your first
  `tome_mod_enable`, functions that need the main thread fail with
  `TOME_ERR_WRONG_THREAD` (frames, `display_text`). Register callbacks there
  and do the work in them: `on_ui` runs its callback on the main thread once
  the screen exists. Don't keep anything a callback needs in thread-local
  storage: it is freed when the bootstrap thread ends.
- **Threads you start yourself** aren't guarded, and must not touch the game.

Each function's entry in these chapters says where it may be called:

| Thread rule | Meaning |
|-------------|---------|
| Any thread | Safe from anywhere, including the bootstrap thread and your own threads. |
| Main thread | Only from Tome's calls into the mod after startup (callbacks, natives, later enables). Elsewhere: `TOME_ERR_WRONG_THREAD`, `NULL` or 0. |
| While a native runs | Only from inside your native, while the engine is calling it. |

**Locks.** Some callbacks (`tome_mod_enable`, `tome_mod_disable`) run while
Tome's mod manager holds its lock. The API functions a mod calls there
don't take that lock again (settings have their own lock, keybinds get their
list pushed to them), so they are safe. Don't wait in a callback for another
thread that is calling Tome.

## Errors

Functions that can fail return a `tome_result`:

| Value | Name | Meaning |
|-------|------|---------|
| 0 | `TOME_OK` | It worked. |
| 1 | `TOME_ERR_INVALID_ARGUMENT` | A `NULL` or malformed argument, an unknown name, a gone object, a value out of range. |
| 2 | `TOME_ERR_NOT_DECLARED` | A native or keybind your `tome.mod.json` doesn't declare. |
| 3 | `TOME_ERR_NOT_OWNER` | It belongs to another mod (a native, a command name, a service), or to Tome itself. |
| 4 | `TOME_ERR_UNAVAILABLE` | Not on this game build, or not right now (outside a game, before the UI is ready, in a multiplayer game for a mod that isn't `"sync": "required"`). |
| 5 | `TOME_ERR_WRONG_THREAD` | Must be called on the game's main thread. |
| 6 | `TOME_ERR_FAILED` | The game or the file system reported an error. `tome.log` says more. |

Functions that return a pointer return `NULL` on failure. Functions that
return a count return 0, or -1 where the header says so. Most failures also
write a line to `tome/tome.log` saying why, tagged with your mod's id.

## C, C++, Rust and WebAssembly

The C header is the API. The other languages wrap it.

| Language | Files | How calls look |
|----------|-------|----------------|
| C | `sdk/include/tome/tome.h` (and `utf8.h`) | `api->on_event(mod, TOME_EVENT_GAME_START, fn, NULL)` |
| C++17 | `sdk/include/tome/tome.hpp` | `mod.call(&tome_api::on_event, TOME_EVENT_GAME_START, [](const tome_event_info* info) {...})` |
| Rust | `sdk/rust/tome` (the `tome` crate), raw bindings in `sdk/rust/tome-sys` | `tome.on_event(Event::GAME_START, \|info\| {...})` |
| WebAssembly (C) | `sdk/include/tome/tome_wasm.h` | `tome_on_event(TOME_EVENT_GAME_START, fn, user)` |
| WebAssembly (Rust) | `sdk/rust/wasm/tome-wasm` | `tome_wasm::on_event(Event::GAME_START, \|info\| {...})` |

- **C++** (`tome.hpp`): `tome::Mod::call(&tome_api::<function>, args...)`
  calls any function of the table. It checks that the running Tome has the
  function first (and returns `TOME_ERR_UNAVAILABLE`, or a zero result, if
  not), fills in the `tome_mod*`, takes a `std::string` for a `const char*`,
  and takes a lambda wherever the C function takes a callback and its
  `user`. The lambda is kept while Tome may call it. `tome::native<f>` wraps
  a native. An exception that leaves a lambda or native is logged and turned
  into a crash Tome reports. `TOME_EXPORT_MOD(load, enable, disable, unload)`
  exports the lifecycle. Since nothing in `tome.hpp` is specific to one
  function, new functions work from C++ with no change to it.
- **Rust** (`tome` crate): `Tome` is the mod's handle, a `Copy` type you
  capture in closures. Callbacks are closures (`Fn`), except hooks, which are
  plain functions because they may run on any thread. Each method checks
  that the running Tome has the function and returns `Error::UNAVAILABLE`
  if not. Panics are caught, logged and reported as a crash. Write natives
  with `tome::native!` and export the lifecycle with `tome::export_mod!`.
  Functions the crate doesn't wrap yet (game objects, timers, files...) are
  reachable through `Tome::raw()`, which gives the raw table.
- **WebAssembly** (experimental): a sandboxed module that can only call
  Tome's imports. The functions mirror `tome.h`'s, with frames and game
  objects as handles instead of pointers, and without the functions that
  would hand the module an address (`resolve`, hooks, services, `mod_dir`,
  `config_dir`, `mods_dir`, `list_mods`). See [WebAssembly mods](../wasm.md).

Each chapter notes where a language differs in a way that matters.

## The chapters

- [JASS natives](natives.md): natives your mod adds for maps to call;
  strings, `code` values, the built-in `Tome*` and `Blz*` natives.
- [Events](events.md): map load, game start and end, ticks, selection,
  chat, pause, unit, item, player and saved game events.
- [Chat commands](chat-commands.md): `/name args` in the in-game chat.
- [Frames and popups](ui.md): the game's UI frames on every screen, FDF
  files, clicks, and popups.
- [Settings](settings.md): `config.schema.json`, the generated settings
  page, reading and changing values.
- [Keybinds](keybinds.md): keys the player can rebind.
- [Hooks and mappings](hooks.md): run code before, after or instead of a
  game function; `resolve` and the mapping database.
- [Game objects](objects.md): units, items, destructables and players;
  properties and `jass_call`.
- [Multiplayer and sync](multiplayer.md): messages between players, the
  host, timers on game time, desync checks.
- [Other mods](other-mods.md): services, messages between mods, the list
  of installed mods.
- [Files and folders](files.md): the mod's folder, `config_dir`, the game's
  files.
- [Logging and performance](logging.md): `tome.log`, crash reports,
  profiling.
