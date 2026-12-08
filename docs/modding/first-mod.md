# Your first mod

This page builds a native mod in C from the SDK's C template
(`<sdk>/templates/c`), installs it in the game and changes it while the
game runs. The mod adds a JASS native, logs when a game starts, and adds a
chat command. `<sdk>` is the SDK folder: the SDK zip unpacked, or `sdk/` in
Tome's repository ([Overview](overview.md#the-sdk)).

## Install the tools

A native mod is a 32-bit Windows DLL, because Warcraft III is a 32-bit
program. You need:

- **CMake** 3.20 or later.
- **MinGW's i686 cross compiler**. On Fedora, `mingw32-gcc` (and
  `mingw32-gcc-c++` for C++); on Debian and Ubuntu, `gcc-mingw-w64-i686`
  (and `g++-mingw-w64-i686`).
- **Wine** on Linux, to run `tome-check` and the tests. They're Windows
  programs; without Wine the build works but skips them.

```sh
# Fedora
sudo dnf install cmake mingw32-gcc wine
# Debian, Ubuntu
sudo apt install cmake gcc-mingw-w64-i686 wine
```

On Windows, Visual Studio with `-A Win32` should work as well, but it isn't
tested yet.

## Copy the template

```sh
cp -r <sdk>/templates/c my-mod
cd my-mod
```

The folder has four files:

| File | What it is |
|------|------------|
| `tome.mod.json` | The mod's metadata: id, version, the game and Tome versions, its DLL and natives. |
| `mod.c` | The code: a native, an event handler, a chat command, and the lifecycle functions. |
| `CMakeLists.txt` | Builds the DLL, assembles the mod folder, packs a `.tome`, and builds the test. |
| `test_mod.c` | Tests that run the built mod against a fake game ([Testing mods](testing.md)). |

## Rename the id

The template's id is `my-c-mod`. Pick your own: 2 to 64 characters, a
lowercase letter first, then lowercase letters, digits, `-` or `_`. The id
must stay the same forever: settings, approval and other mods' `depends`
are keyed by it.

Change it in each place it appears:

- `tome.mod.json`: `"id"`, and `"entry"` (the DLL's file name).
- `CMakeLists.txt`: `FOLDER my-c-mod` and `OUTPUT_NAME my-c-mod`. The target
  names (`my_c_mod`, `my_c_mod_tests`) and `project(my_c_mod C)` are only
  CMake's names; rename them if you like, consistently.
- `test_mod.c`: the path `TOME_TEST_MODS_DIR "/my-c-mod"`, the id in
  `TOME_EXPECT_STATE("my-c-mod", "active")`, and the expected log line
  `"[my-c-mod] game started on Echo Isles"`.

Native names are global across every mod and map, so give yours a prefix
of their own (the template's is `MyCMod`). If you rename the native, rename
it in `tome.mod.json`'s `"natives"`, in `mod.c` and in `test_mod.c`.

## tome.mod.json

```json
{
  "$schema": "../../schemas/tome.mod.schema.json",
  "schema": 1,
  "id": "my-c-mod",
  "version": "0.1.0",
  "name": "My C Mod",
  "description": "A Tome mod in C, from sdk/templates/c.",
  "authors": ["You"],
  "game": "1.27b",
  "tome": ">=0.1.0 <0.2.0",
  "entry": "my-c-mod.dll",
  "sync": "client",
  "natives": ["native MyCModAdd takes integer a, integer b returns integer"]
}
```

- `$schema` lets your editor complete and check the file. Tome ignores it.
  Once the folder is outside the SDK, change the path to
  `<sdk>/schemas/tome.mod.schema.json`.
- `schema` is the file format's version, always `1`.
- `version` is a [semantic version](https://semver.org).
- `game` is the game builds the mod works on. Tome runs on 1.21b to 1.27b,
  and `">=1.22a"` takes all of them; the template says `"1.27b"` only.
  Widen it once you've tried your mod on the others.
- `tome` is the range of Tome versions the mod works with.
- `entry` is the DLL, relative to the mod folder.
- `sync` is `client` for a mod that only matters to this player, or
  `required` for one every player in a multiplayer game must have.
- `natives` declares each native as a map would declare it. Tome binds
  every declared native into the game when a map loads, whether or not the
  mod is on, so maps that use them keep loading.

[tome.mod.json](tome-mod-json.md) has every field.

## mod.c

The whole file:

```c
#include <tome/tome.h>

static const tome_api* api;

/* native MyCModAdd takes integer a, integer b returns integer */
static int32_t my_add(tome_jass_integer a, tome_jass_integer b) {
    return a + b;
}

static void TOME_CALL on_game_start(tome_mod* mod, const tome_event_info* info, void* user) {
    (void)user;
    tome_logf(api, mod, TOME_LOG_INFO, "game started on %s", info->map_name);
}

/* /mycmod <text> in the in-game chat. */
static void TOME_CALL on_command(tome_mod* mod, const char* args, void* user) {
    (void)mod;
    (void)user;
    api->display_text(*args ? args : "Hello from my-c-mod", 5.0f);
}

TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* tome, tome_mod* mod) {
    api = tome;
    if (!tome_has_events(api)) return 1; /* needs API version 5 */
    tome_logf(api, mod, TOME_LOG_INFO, "loaded (Tome %s)", api->tome_version);
    return 0;
}

/* Register everything here: Tome revokes it when the mod is disabled. */
TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->register_native(mod, "MyCModAdd", (void*)my_add);
    api->on_event(mod, TOME_EVENT_GAME_START, on_game_start, NULL);
    api->register_command(mod, "mycmod", on_command, NULL);
}
```

### The lifecycle functions

Tome finds these by name in the DLL. `TOME_EXPORT` exports a function with
C linkage, and `TOME_CALL` is `__cdecl`, the calling convention of every
function between Tome and a mod.

- **`tome_mod_load`** (required) runs once after the DLL is loaded. It gets
  the API table and the mod's handle. Keep the table in a global: it stays
  valid for the whole session. Return 0 for success; any other value means
  the mod failed and stays unloaded. The template refuses to load on a
  Tome older than API version 5, which it needs for `on_event` and
  `register_command`.
- **`tome_mod_enable`** (optional) runs each time the mod is turned on,
  which may be many times in a session. Register everything here: natives,
  event handlers, commands, hooks, UI callbacks.
- **`tome_mod_disable`** (optional) runs each time the mod is turned off.
  Tome takes back everything the mod registered by itself, so this only
  has to undo what Tome can't, such as units the mod created.
- **`tome_mod_unload`** (optional) runs before the DLL is unloaded: free
  memory there.

The template needs neither `disable` nor `unload`. The `hello` example
(`<sdk>/examples/hello/hello.c`) uses all four. [The mod
lifecycle](lifecycle.md) explains when each one runs and on which thread.

### The native

A native is a `__cdecl` function with one 32-bit argument per JASS
parameter. Integers and booleans are `int32_t` (`tome_jass_integer`,
`tome_jass_boolean`), handles are `uint32_t` ids, and a `real` arrives as a
pointer to the value (`tome_jass_real_arg`). The result goes back as a
32-bit value.

`register_native` attaches the function to the name declared in
`tome.mod.json`. It fails with `TOME_ERR_NOT_DECLARED` for a name that
isn't declared there. While the mod is off, the native returns 0. Strings
and `code` arguments need API version 6: see [JASS natives](api/natives.md).

### The event and the command

`on_event` calls a function each time an event happens; the template
listens to `TOME_EVENT_GAME_START`, which comes once loading has finished.
The `info` struct carries the event's details, here the map's name.

`register_command` adds a chat command: when the player sends `/mycmod
hello` in a game's chat, `on_command` runs with `args` set to `"hello"`,
and the line isn't sent to anyone. `display_text` shows the text in the
game's message area for 5 seconds.

Both callbacks get a `void* user`: whatever you passed when you registered
them (`NULL` here). See [Events](api/events.md) and [Chat
commands](api/chat-commands.md).

### Logging

`api->log(mod, level, text)` writes one line to `tome/tome.log`, tagged
with the mod's id. `tome_logf` from `tome.h` does the same with a
`printf`-style format:

```c
tome_logf(api, mod, TOME_LOG_INFO, "game started on %s", info->map_name);
```

In `tome.log` that line reads `[my-c-mod] game started on Echo Isles`. The
levels are `TOME_LOG_DEBUG`, `TOME_LOG_INFO`, `TOME_LOG_WARN` and
`TOME_LOG_ERROR`. See [Logging and performance](api/logging.md).

## CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_c_mod C)
enable_testing()

set(TOME_SDK_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Tome's sdk folder")
include("${TOME_SDK_DIR}/TomeMod.cmake")

tome_add_mod(my_c_mod SOURCES mod.c METADATA tome.mod.json FOLDER my-c-mod)
set_target_properties(my_c_mod PROPERTIES OUTPUT_NAME my-c-mod)
tome_package(my_c_mod)
tome_add_mod_test(my_c_mod_tests SOURCES test_mod.c MODS my_c_mod)
```

- `TOME_SDK_DIR` points at the SDK. Its default works only while the
  template is inside the SDK; for your copy, pass it when you configure.
- `include(TomeMod.cmake)` brings in the helpers.
- `tome_add_mod(<target> SOURCES ... METADATA <tome.mod.json> [FOLDER
  <name>] [FILES ...] [CHECK_WITH <mods>...] [NO_CHECK])` builds the DLL
  and assembles a folder ready to install at `build/mods/<FOLDER>/`, with
  the DLL, `tome.mod.json` and the `FILES` (paths relative to the source
  folder, kept as they are, such as `ui/my.fdf` or `config.schema.json`).
  It links the compiler's runtime statically, because the game has no
  MinGW runtime DLLs, and adds `support/fpreset.c`, which keeps game
  threads at the x87 precision Windows gives them. It then checks the
  folder with `tome-check` ([below](#build)).
- `OUTPUT_NAME` makes the DLL `my-c-mod.dll`, the name in `"entry"`.
- `tome_package(<target>)` packs the folder into
  `build/packages/<FOLDER>.tome` ([Packaging, signing and
  publishing](publishing.md)).
- `tome_add_mod_test` builds `test_mod.c` and adds it to CTest
  ([Testing mods](testing.md)).

## Build

```sh
cmake -S . -B build -DTOME_SDK_DIR=<sdk> \
      -DCMAKE_TOOLCHAIN_FILE=<sdk>/cmake/toolchain-i686-mingw.cmake
cmake --build build
```

The result:

- `build/mods/my-c-mod/`: `my-c-mod.dll` and `tome.mod.json`, the mod
  folder to install.
- `build/packages/my-c-mod.tome`: the same mod as one file.

After each build that changed the mod, `tome-check` installs it in a Tome
folder of its own, against a fake game, allows it, loads and enables it,
binds its natives as a map load does, then disables and unloads it, and
prints what Tome found:

```
my-mod 0.1.0: ok (native, 2 natives)
```

An error fails the build, such as a broken `tome.mod.json`, a missing DLL
or one without `tome_mod_load`, a `tome_mod_load` that returns nonzero, or a
crash in load, enable or disable. Warnings are printed and don't fail it,
for example a native declared in `tome.mod.json` that the mod never
registers:

```
my-mod 0.1.0: warning: native MyForgotten is in tome.mod.json, but the mod didn't register it (register_native in tome_mod_enable): it returns 0
```

`tome-check` comes with the SDK zip (`bin/tome-check.exe`). Without it, or
without Wine on Linux, CMake says once that mods aren't checked and builds
anyway. [Testing mods](testing.md) has the details and the `TOME_CHECK`
option.

Run the tests too:

```sh
ctest --test-dir build
```

## Install it

Tome itself has to be installed: `tome.mix` next to `war3.exe`
([Installing Tome](../players/installing.md)). Then copy the mod folder
into the game's `tome/mods/`:

```sh
cp -r build/mods/my-c-mod "<game folder>/tome/mods/"
```

The `.tome` works too: copy `build/packages/my-c-mod.tome` into
`tome/mods/` instead. Install one or the other, not both; if both are
there, the folder wins and the package shows an error saying so.

## Allow it

Start the game. Open **Mods** on the main menu (or press Ctrl+F10) and find
your mod. A new mod with code doesn't run until the player allows it once,
because a DLL runs with full access to the computer. Its status says
"New code". Turn it on, and Tome loads and enables it.

Tome records a hash of the mod's files when you allow it. A folder mod
never asks again in the folder it was allowed in, so rebuilding into it
keeps working. A `.tome` asks again when its files change, unless the new
one is signed with the same key ([Packaging, signing and
publishing](publishing.md)). [The Mods menu](../players/mods-menu.md) shows
the menu from the player's side.

## Watch tome.log

`tome/tome.log` is in the game folder. Every line your mod logs starts with
its id:

```
[my-c-mod] loaded (Tome 0.1.0)
[my-c-mod] game started on Echo Isles
```

Tome writes its own problems with your mod there too: an error in
`tome.mod.json`, a native that isn't declared, a crash with the module and
offset where it happened. The same problems show on the mod's Details page
in the Mods menu.

To see the mod work, start a game (any map), then type `/mycmod hi` in the
chat. The text appears in the message area.

## Change it while the game runs

Tome watches `tome/mods/`. When a mod's DLL changes, Tome disables it,
unloads it, loads the new one and enables it again, without a restart.
Tome loads each DLL from a copy in `tome/cache/`, so the file in
`tome/mods/` isn't locked and you can overwrite it while the game runs.

1. Change `mod.c`, for example the text in `on_command`.
2. Rebuild: `cmake --build build`.
3. Copy the folder over the installed one again.

`tome.log` shows the reload, and the next `/mycmod` uses the new code.
Mods that depend on yours are reloaded with it. Changes to assets follow
the mod's `"reload"` setting ([Asset and script mods](assets.md)).

In a game's chat, these do what the Mods menu does:

| Command | Does |
|---------|------|
| `/tome list` | Lists the installed mods and their states. |
| `/tome enable <id>` | Turns a mod on (and allows it). |
| `/tome disable <id>` | Turns a mod off. |
| `/tome reload [<id>]` | Reloads one running mod with a DLL, or all of them, as a rebuild would. |

See [Chat commands](../players/chat-commands.md) for the rest.

## Call the native from a map

A map calls a mod's native like any other: it declares the native in its
script and calls it. Tome binds the native on every map load. The
declaration is the same line as in `tome.mod.json`, placed in the map's
`war3map.j` before its `globals` block:

```jass
native MyCModAdd takes integer a, integer b returns integer
```

Then any function of the script can call it, for example from `main`:

```jass
call BJDebugMsg(I2S(MyCModAdd(2, 3)))
```

Tome also has natives of its own that every map can declare:
`TomeIsLoaded takes nothing returns boolean` (to check that Tome is
there), `TomeLogInteger takes integer value returns nothing` and
`TomeLogString takes string value returns nothing` (lines in `tome.log`).
A map that uses a mod's native without Tome or without the mod won't
work: without Tome the game doesn't know the native, and without the mod
it returns 0. See [JASS natives](api/natives.md).

For most checks a test is faster than a map: `test_mod.c` calls the
native the way a map does, without starting the game ([Testing
mods](testing.md)).

## Next

- [C++ and Rust](cpp-and-rust.md) if you'd rather write in those.
- [The mod lifecycle](lifecycle.md) for what happens when.
- [The API](api/README.md) for everything else a mod can do.
- The `hello` example (`<sdk>/examples/hello`) uses most of the API in one
  mod: natives with strings and code values, buttons on the menus, events,
  a hook, settings, keybinds and popups.
