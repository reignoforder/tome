# Overview

This part of the book is for people who write mods. It covers what a mod
is, how to build, test and publish one, and every part of the API Tome
gives mods. If you only want to play with mods, read
[Using mods](../players/using-mods.md) instead.

## What a mod is

A mod is a folder in the game's `tome/mods/`, or a `.tome` file, which is a
zip of that folder. It holds:

- **`tome.mod.json`** (required): the mod's id, version, the game builds and
  Tome versions it works with, and what it provides. Every field is in
  [tome.mod.json](tome-mod-json.md).
- **Code** (optional): either a 32-bit Windows DLL (`"entry"`), or a
  WebAssembly module (`"wasm"`). Not both.
- **`assets/`** (optional): game files to add or replace, such as textures,
  models, FDF files and scripts.
- **`config.schema.json`** (optional): the mod's settings. Tome builds a
  settings page for it in the Mods menu.
- **`mappings/`** (optional): the mod's own entries for Tome's mapping
  database, one file per game build, for game functions Tome doesn't map
  ([Hooks and mappings](api/hooks.md)).
- **An icon** (optional): a `.blp` or `.tga` named by `"icon"`, shown in the
  Mods menu's list.

## Kinds of mods

| Kind | What it is | Written in | Trust |
|------|------------|------------|-------|
| Native | A 32-bit DLL that exports `tome_mod_load` and gets the `tome_api` table | C, C++, Rust, or any language that makes a plain C DLL | Full access to the player's computer |
| WebAssembly | A `.wasm` module that Tome runs in a sandbox | C (clang), Rust | Only what Tome's imports allow |
| Assets | Only `tome.mod.json` and an `assets/` folder | No code | The game's own file loaders read the files |
| Scripts | Assets that include game scripts, such as `Scripts\Blizzard.j` | JASS | The scripts run in every game |

Every kind except a mod with nothing but `tome.mod.json` and settings waits
until the player allows it once in the Mods menu. A native mod is told to
the player as code that "runs native code", a WebAssembly mod as one that
"runs sandboxed code", an asset mod as one that "adds game files", and a
script mod as one that "replaces game scripts".

The pages for each kind:

- [Your first mod](first-mod.md): a native mod in C, step by step.
- [C++ and Rust](cpp-and-rust.md): the same with the C++ helpers or the Rust
  crates.
- [WebAssembly mods](wasm.md): sandboxed mods.
- [Asset and script mods](assets.md): mods without code.

## What mods can do

Everything a mod does goes through the `tome_api` table that Tome hands to
`tome_mod_load`. The number in brackets is the API version that added it
(see [API versions](api-versions.md)).

- **JASS natives** [1, 6]: new natives that maps call, with integer, real,
  boolean, handle, string and `code` arguments. A `code` argument is a
  function of the map script the mod can run later.
  [JASS natives](api/natives.md).
- **Game events** [5, 8, 12]: map load, game start and end, ticks,
  selection, chat, pause, unit events (deaths, training, spells, damage,
  orders and more), players, resources, day and night, saved games.
  [Events](api/events.md).
- **Chat commands** [5]: `/name ...` in games.
  [Chat commands](api/chat-commands.md).
- **UI** [3, 5]: frames from the mod's own FDF files on every menu screen
  and in games, button clicks, and popups [10].
  [Frames and popups](api/ui.md).
- **Settings and keybinds** [7]: pages in the Mods menu, generated from the
  mod's files. [Settings](api/settings.md), [Keybinds](api/keybinds.md).
- **Hooks** [4, 9]: run code before, after or instead of a mapped game
  function, or a function game.dll imports. **The mapping database** [2]:
  addresses of game functions and data by name (`resolve`), so a mod needs
  no build-specific numbers. [Hooks and mappings](api/hooks.md).
- **Game objects** [16]: read and change units, items, destructables and
  players by property name (life, mana, position, gold and more), list
  them, turn JASS handle ids into objects and back, and call any JASS
  native by name (`jass_call`). [Game objects](api/objects.md).
- **Multiplayer** [17, 18, 19]: the game's host (`host_player`), messages
  to your mod on every player's computer (`net_send`, `on_net_message`),
  timers on game time (`timer_start`), and desync checks (`on_checksum`).
  [Multiplayer and sync](api/multiplayer.md).
- **Other mods** [11, 20]: offer and use tables of functions (services),
  publish and subscribe to messages, list the installed mods, compare
  versions by Tome's rules. [Other mods](api/other-mods.md).
- **Files** [1, 14]: the mod's folder and its own config folder, and any
  game file read as the game reads it (`read_game_file`).
  [Files and folders](api/files.md).
- **Logging** [1]: lines in `tome/tome.log`, tagged with the mod's id. Tome
  also times every call into a mod. [Logging and performance](api/logging.md).

## The API table

A native mod exports one required function:

```c
TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* tome, tome_mod* mod);
```

`tome` points at the `tome_api` struct, a table of function pointers that
lives as long as the process. `mod` is an opaque handle that identifies
your mod; most functions take it as their first argument, so Tome knows
whose registration it is and can take it back when the mod is turned off.

The table starts with three fields:

```c
typedef struct tome_api {
    uint32_t size;               /* sizeof(tome_api) as known to Tome */
    uint32_t api_version;        /* TOME_API_VERSION of the running Tome */
    const char* tome_version;    /* e.g. "0.1.0" */
    ...
```

The table is **append-only**. Nothing released is moved, removed or
changed; new functions go at the end, and `TOME_API_VERSION` goes up by one
each time `tome.h` gains functions or fields. So:

- a mod built against an older `tome.h` keeps working with every later
  Tome;
- a mod built against a newer `tome.h` may run on an older Tome, whose
  table is shorter. Before you call a function added after the version you
  require, check `api_version` and `size`. `tome.h` has helpers for this,
  such as `tome_has_events(api)` and `tome_has_timers(api)`; the C++ and
  Rust helpers check for you.

Structs Tome fills in, such as `tome_event_info` and `tome_game_info`, also
start with a `size` field. Check it before you read a field added in a
later API version.

In `tome.h` and in this book, parts added after the first version are
marked with their API version, such as "(API version 16)" or `[16]`.
[API versions](api-versions.md) lists them all and shows how to check.

## The SDK

The SDK holds everything for building mods:

| Path | What it is |
|------|------------|
| `include/tome/tome.h` | The API in C. Every function is documented there. |
| `include/tome/tome.hpp` | C++17 helpers ([C++ and Rust](cpp-and-rust.md)). |
| `include/tome/utf8.h` | UTF-8 helpers (JASS strings are UTF-8). |
| `include/tome/tome_wasm.h` | The C API for WebAssembly mods ([WebAssembly mods](wasm.md)). |
| `include/tome/tome_test.h` | Tests without the game ([Testing mods](testing.md)). |
| `rust/` | The Rust crates `tome-sys`, `tome` and `tome-wasm`. |
| `TomeMod.cmake`, `cmake/` | `tome_add_mod()`, `tome_add_rust_mod()`, `tome_add_wasm_mod()`, `tome_package()`, `tome_add_mod_test()`, and the MinGW toolchain file. |
| `templates/` | The smallest useful mod in C, C++, Rust, and WebAssembly (C and Rust). |
| `examples/` | A full example in C (`hello`), C++ (`hello-cpp`), WebAssembly C (`hello-wasm`); Rust ones are in `rust/examples/hello-rs` and `rust/wasm/examples/hello-wasm-rs`. |
| `docs/tome-mod-json.md`, `schemas/` | The `tome.mod.json` and settings reference, and JSON Schemas for your editor. |
| `support/` | `fpreset.c` (linked into C and C++ mods), `tome_wasm.c` (the WebAssembly runtime), `make_blp.py` (a placeholder icon), `tome_sign.py` (signing). |
| `bin/`, `lib/` | Only in the SDK zip: `tome-check.exe` and `tome_test.dll` ([Testing mods](testing.md)). |

You can get it two ways:

- **The SDK zip**, `tome-sdk-<version>.zip`, published with each release
  next to the player zip. It has everything above, including `tome-check`
  and `tome_test.dll`.
- **Tome's repository**: its `sdk/` folder. To make the zip yourself, run
  `make sdk` (or `cmake --build build --target sdk-dist` in Tome's build);
  the result is `build/tome-sdk-<version>.zip`.

The SDK builds on its own: nothing in it uses files outside it. Building
the SDK folder itself (`cmake -S <sdk> -B build
-DCMAKE_TOOLCHAIN_FILE=<sdk>/cmake/toolchain-i686-mingw.cmake`) builds every
example and template. In this book, `<sdk>` means the SDK folder, whichever
way you got it.

## Which language to choose

- **C** is what the API is written in. The template and the `hello`
  example are the most complete reference, and the tests' helpers
  (`tome_test.h`) are C too.
- **C++** uses the same DLL and toolchain, with `tome.hpp`: lambdas for
  callbacks, and C++ exceptions turned into crashes Tome reports instead of
  ending the game.
- **Rust** uses the `tome` crate: closures, `Result`s, version checks done
  for you, and panics reported as crashes. It needs rustup's
  `i686-pc-windows-gnu` target and MinGW's linker.
- **WebAssembly** (experimental) in C or Rust, for mods that don't need
  hooks, raw addresses or memory access. Players still allow it once, but
  it can't reach their computer, and a bug disables the mod instead of
  crashing the game.
- **No code**: if your mod only replaces textures, models, UI files or
  scripts, it needs no code at all ([Asset and script mods](assets.md)).

Start with a native mod if you need hooks or `resolve`. Otherwise a
WebAssembly mod asks less trust from players.

## Rules worth knowing

- **Main thread.** Tome calls mods on the game's main thread: lifecycle,
  natives, events, UI, commands. Hooks are the exception and run on the
  thread that called the game function. The game isn't thread-safe: change
  it only from those calls. Each function in `tome.h` says where it may be
  called. The first enable at startup is special
  ([The mod lifecycle](lifecycle.md)).
- **Crashes stay contained.** A fault in a mod call, or a C++ exception or
  Rust panic the helpers catch, stops that call, logs where it happened and
  disables the mod. Threads a mod starts itself aren't guarded.
- **Multiplayer.** A mod that changes the game's simulation needs
  `"sync": "required"`, so every player runs the same version.
- **No build-specific numbers.** Use `resolve`, and list what you need in
  `"requires"`, so Tome refuses the mod on builds where a name isn't
  mapped.
- **Legal.** Don't ship the game's files, don't suggest Blizzard is
  involved, say what your mod does, and don't make cheats for online play
  ([Packaging, signing and publishing](publishing.md)).
