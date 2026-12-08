# Testing mods

Starting the game to try each change is slow. The SDK has two tools that
run Tome itself, the same code as in `tome.mix`, against a fake Warcraft
III 1.27b, so they find in seconds what would otherwise take a start of the
game:

- **`tome-check`** checks a built mod after every build.
- **`tome_test.dll`** with `tome_test.h` runs tests that drive the mod as
  the game would: call its natives, send chat commands, raise events,
  press keybinds and change settings.

Both are in the SDK zip (`bin/tome-check.exe`, `bin/tome_test.dll` and
`lib/libtome_test.dll.a`); Tome's own build makes them too. Both are
Windows programs: on Linux they run under Wine, which `TomeMod.cmake` finds
by itself. What they can't show, test in the game ([below](#in-the-game)).

## tome-check

`tome_add_mod`, `tome_add_rust_mod` and `tome_add_wasm_mod` run
`tome-check` on the mod folder after each build that changed it. It:

1. installs the mod in a Tome folder of its own,
2. allows it,
3. loads it and turns it on,
4. binds its natives as a map load does,
5. turns it off and unloads it,

and prints what Tome found on the way:

```
my-mod: error: tome.mod.json: needs "CUnit.wings", which isn't mapped for 1.27b
my-mod 0.1.0: warning: native MyForgotten is in tome.mod.json, but the mod didn't register it (register_native in tome_mod_enable): it returns 0
my-mod 0.1.0: ok (native, 2 natives)
```

**Errors fail the build**:

- `tome.mod.json` or the settings schema has an error;
- a name in `"requires"` isn't mapped;
- the DLL is missing, or has no `tome_mod_load`;
- `tome_mod_load` returned nonzero;
- the mod crashed in load, enable or disable;
- the icon is unsafe.

**Warnings** are printed and don't fail the build: every warning Tome
logged, the mod's own included.

### Options in CMake

| Option | Does |
|--------|------|
| `TOME_CHECK` | A cache variable: `AUTO` (the default) runs `tome-check` when it and a way to run it (Wine on Linux) are there, and says once that mods aren't checked otherwise; `ON` requires them and fails to configure without them; `OFF` never runs it. |
| `CHECK_WITH <mods>...` | For a mod that needs others: their targets (from `tome_add_*mod`) or mod folders, loaded with it. |
| `NO_CHECK` | Skips the check for this mod. |

```sh
cmake -S . -B build -DTOME_CHECK=ON ...
```

```cmake
tome_add_mod(my_addon SOURCES addon.c METADATA tome.mod.json FOLDER my-addon CHECK_WITH my_lib)
```

### By hand

```sh
tome-check [--strict] [--edition roc|tft] <mod folder or .tome> [<the mods it needs>...]
```

- `--strict` fails on warnings too.
- `--edition` picks the game it runs as: Reign of Chaos (`roc`) or The
  Frozen Throne (`tft`). By default it's the mod's own `"edition"`, else
  The Frozen Throne.

On Linux, run it with Wine: `wine <sdk>/bin/tome-check.exe build/mods/my-mod`.

## Tests with tome_test.h

A test is a small C or C++ program, 32-bit like the mods, linked with
`tome_test.dll`. It starts Tome with your built mod installed and allowed,
drives it, and checks what the mod did, mostly by the lines it logged. The
mod can be in any language: C, C++, Rust or WebAssembly. The test drives
the built mod folder.

### Build and run

`tome_add_mod_test` in `TomeMod.cmake`:

```cmake
enable_testing()
tome_add_mod_test(my_mod_tests SOURCES test_mod.c MODS my_mod)
```

```cmake
tome_add_mod_test(<target> SOURCES ... [MODS <mod targets>...])
```

It builds the test, links it with `tome_test.dll` (copied next to it), and
adds it to CTest, which runs it under Wine on Linux. `MODS` are built
first. The test finds the built mods in `TOME_TEST_MODS_DIR`, a macro set
to `<build>/mods`. Without `tome_test.dll` in the SDK, the test isn't built
and CMake says so.

```sh
ctest --test-dir build
```

Each case runs in a process of its own, because Tome keeps its state for
the whole process. A failed case keeps its Tome folder, with `tome.log`,
and prints where it is. To run only some cases, run the test program with
a word: `<program> <text>` runs the cases whose name contains `<text>`.

### A test

The C template's `test_mod.c`:

```c
#include <tome/tome_test.h>

static void adds(void) {
    uint32_t args[2] = {2, 3}, result = 0;
    TOME_EXPECT(tome_test_install(TOME_TEST_MODS_DIR "/my-c-mod"));
    TOME_EXPECT(tome_test_start());
    if (!TOME_EXPECT_STATE("my-c-mod", "active")) return;
    tome_test_load_map();
    TOME_EXPECT(tome_test_call("MyCModAdd", args, 2, &result));
    TOME_EXPECT(result == 5);
}

static void logs_the_game_start(void) {
    tome_event_info info;
    TOME_EXPECT(tome_test_install(TOME_TEST_MODS_DIR "/my-c-mod"));
    TOME_EXPECT(tome_test_start());
    tome_test_event_defaults(TOME_EVENT_GAME_START, &info);
    info.map_name = "Echo Isles";
    tome_test_event_info(&info);
    TOME_EXPECT_LOGGED("[my-c-mod] game started on Echo Isles");
    TOME_EXPECT(tome_test_chat("/mycmod hi") == 1);
}

static const tome_test_case cases[] = {
    {"adds", adds},
    {"logs_the_game_start", logs_the_game_start},
};

int main(int argc, char** argv) {
    return TOME_TEST_MAIN(argc, argv, cases);
}
```

Every case follows the same shape: install the mod, start Tome, check the
mod is active, then drive it. A check that fails records the failure and
the case goes on; return early when the rest makes no sense, as `adds`
does when the mod isn't active.

Strings are UTF-8. Strings these functions return stay valid until the
next call that returns one, unless the function says otherwise. Call
everything from the test's own thread: it plays the game's main thread.

### Setting up

| Function | Does |
|----------|------|
| `int tome_test_install(const char* path)` | Copies a mod (a built mod folder such as `TOME_TEST_MODS_DIR "/my-mod"`, or a `.tome`) into the test's `tome/mods/`, before `tome_test_start`. Install the mods it depends on too. A Unix path works under Wine. 1 if copied. |
| `const char* tome_test_folder(void)` | The test's game folder (a Windows path). Installed mods are in `<it>\tome\mods\<folder>`, for a test that adds a file to one before starting. |
| `int tome_test_set_edition(int32_t edition)` | Which game the fake runs as, before `tome_test_start`: `TOME_EDITION_FROZEN_THRONE` (the default) or `TOME_EDITION_REIGN_OF_CHAOS`, for a mod with `"edition": "roc"`. 1 if set. |
| `int tome_test_start(void)` | Starts Tome: it finds the installed mods, allows each one and turns it on, so `tome_mod_load` and `tome_mod_enable` run. 1 if Tome started; whether each mod did is `tome_test_state`. Once per process. |
| `void tome_test_stop(void)` | The game exits: every mod is disabled and unloaded. `tome_test_main` calls it after each case that didn't. |

### Mods

| Function | Does |
|----------|------|
| `const char* tome_test_state(const char* id)` | The mod's state as the Mods menu shows it: `"active"`, `"disabled"`, `"error"` (a problem with it, a missing dependency or a crash), `"approval"` (not allowed: a changed `.tome`), `"waiting"` (a multiplayer game's lock), or `"missing"` if no installed mod has that id. |
| `const char* tome_test_reason(const char* id)` | Why it's in that state: an error in its `tome.mod.json`, a missing dependency, the crash. `""` if there's nothing to say. |
| `int tome_test_enable(const char* id, int enabled)` | Turns a mod off (0) or on (1), as the Mods menu does. 1 if it's known. |
| `int tome_test_reload(const char* id)` | Reloads a running mod as a rebuild would: disable, unload, load, enable. |

### The log

| Function | Does |
|----------|------|
| `int tome_test_logged(const char* text)` | 1 if a line of `tome.log` since the start (or the last `tome_test_clear_log`) contains `text`. Mods' lines start with their id: `"[my-mod] ..."`. |
| `unsigned tome_test_log_count(const char* text)` | How many such lines contain `text`. |
| `void tome_test_clear_log(void)` | Forgets the lines so far; later checks only see what's logged after this. |
| `const char* tome_test_log(void)` | The whole `tome.log` of this test. |

### JASS

| Function | Does |
|----------|------|
| `void tome_test_load_map(void)` | A map loads: the game binds every native, and from then on a map script runs, so natives can return strings and run code values. It raises no event: follow it with `tome_test_event(TOME_EVENT_MAP_LOAD)` and `TOME_EVENT_GAME_START` if the mod waits for them. |
| `int tome_test_has_native(const char* name)` | 1 if the game bound a native of that name (a mod's or Tome's own). |
| `int tome_test_call(const char* name, const uint32_t* args, size_t count, uint32_t* result)` | Calls a native the way a map script does, with up to 16 arguments of 32 bits: integers and booleans as they are, handles as their ids, and reals, strings and code values from the helpers below. `result` (may be NULL) gets the return value. 1 if the native is bound. A call that crashes still returns 1, with a result of 0, and the mod is turned off as in the game. |
| `uint32_t tome_test_real(float value)` | A real argument. |
| `uint32_t tome_test_string(const char* text)` | A string argument (the text is copied). |
| `const char* tome_test_string_result(uint32_t value)` | The text of a string result, or NULL for a null string or a value that isn't one. |
| `float tome_test_real_result(uint32_t bits)` | A real result. |
| `unsigned tome_test_code_runs(uint32_t code)` | How many times the mod ran a code value. A code argument is any nonzero number the test picks, standing for a function of the map script. |
| `void tome_test_set_code_result(uint32_t code, int result)` | What a code value returns as a condition (default 1). |

Values from `tome_test_real`, `tome_test_string` and
`tome_test_string_result` stay valid for the rest of the test.

### Playing

| Function | Does |
|----------|------|
| `int tome_test_chat(const char* line)` | A line typed in the in-game chat (`"/my-command a b"`). 1 if a chat command (a mod's or `/tome`) took it; 0 if it would have gone to the game. |
| `void tome_test_event(int32_t event)` | Raises an event for the mods that listen to it, with the fields a real one has when the game says nothing more (map `""`, players -1, no units). |
| `void tome_test_event_defaults(int32_t event, tome_event_info* out)` | Those default fields, to fill some in before `tome_test_event_info`. |
| `void tome_test_event_info(const tome_event_info* info)` | Raises `info->event` with these fields. Pointers in it need only stay valid during the call. |
| `int tome_test_press(const char* mod, const char* id)` | Presses a mod's keybind (by its id in `"keybinds"`), whatever key it's bound to. 1 if the mod had a callback on it. |
| `tome_result tome_test_set_setting(const char* mod, const char* key, const char* json)` | Changes a setting as the Mods menu does: validated, saved, then the mod's `on_setting_changed` runs. `json` is the value: `"true"`, `"3"`, `"0.5"`, `"\"text\""`. A number out of range is clamped. `TOME_ERR_INVALID_ARGUMENT` for an unknown setting or the wrong type. |
| `const char* tome_test_setting(const char* mod, const char* key)` | A setting's value as JSON, or NULL if there's no such setting. |

Timers follow the fake game's events: a `TOME_EVENT_TICK` moves real time
and a `TOME_EVENT_GAME_TICK` game time by its `delta` (0 in the defaults:
set it with `tome_test_event_info`). `TOME_EVENT_GAME_START` starts the
game clock and `TOME_EVENT_GAME_END` ends its timers.

### Running cases and checks

| Name | Does |
|------|------|
| `tome_test_case` | `{ const char* name; void (*run)(void); }` |
| `TOME_TEST_MAIN(argc, argv, cases)` | Runs every case of the array in a process of its own and reports each one. Returns the exit code: 0 if all passed. |
| `tome_test_main(argc, argv, cases, count)` | The same, with the count given. |
| `TOME_EXPECT(cond)` | Records a failure if `cond` is false. Evaluates to 1 or 0. |
| `TOME_EXPECT_LOGGED(text)` | A line of the log contains `text`; on failure it prints the log's lines. |
| `TOME_EXPECT_STATE(id, state)` | The mod is in that state; on failure it prints the reason. |
| `TOME_EXPECT_STR(got, expected)` | Two strings are equal (NULL only equals NULL). |
| `tome_test_fail(file, line, message)` | Records a failure of the running case. |

`tome_test_check_logged`, `tome_test_check_state` and `tome_test_check_str`
are the functions behind the `TOME_EXPECT_*` macros.

### More examples

The `hello` example's tests (`<sdk>/examples/hello/test_hello.c`) cover
most of what a test can do. A native with a string argument and result:

```c
args[0] = tome_test_string("Ζεύς");
TOME_EXPECT(tome_test_call("HelloGreet", args, 1, &result));
TOME_EXPECT_STR(tome_test_string_result(result), "Hello, Ζεύς! (4 letters)");
```

Code values, run by the mod now and later:

```c
uint32_t args[1] = {7};  /* a function of the map script */
/* ... */
tome_test_set_code_result(7, 0);
TOME_EXPECT(tome_test_call("HelloCall", args, 1, &result));
TOME_EXPECT(result == 0);

TOME_EXPECT(tome_test_call("HelloRun", args, 1, NULL));
TOME_EXPECT(tome_test_code_runs(7) == 2);

/* Kept until the game starts. */
TOME_EXPECT(tome_test_call("HelloOnGameStart", args, 1, NULL));
tome_test_event(TOME_EVENT_GAME_START);
TOME_EXPECT(tome_test_code_runs(7) == 3);
```

Settings, clamped and refused as the Mods menu would:

```c
TOME_EXPECT(tome_test_set_setting("hello", "repeat", "9") == TOME_OK);
TOME_EXPECT_STR(tome_test_setting("hello", "repeat"), "5");
TOME_EXPECT(tome_test_set_setting("hello", "repeat", "\"twice\"") == TOME_ERR_INVALID_ARGUMENT);
```

Disabling, and what still works afterwards:

```c
TOME_EXPECT(tome_test_enable("hello", 0));
TOME_EXPECT_STATE("hello", "disabled");
/* Its natives are still bound, and do nothing. */
tome_test_clear_log();
TOME_EXPECT(tome_test_call("HelloLog", args, 1, NULL));
TOME_EXPECT(!tome_test_logged("HelloLog(1)"));
TOME_EXPECT(tome_test_chat("/hello") == 0);
```

### What the fake game has, and hasn't

It has:

- JASS natives: integer, real, boolean, handle, string and code arguments;
  integer, real, boolean and string results;
- chat commands;
- every event, raised by the test with the fields it fills in;
- keybinds and settings;
- assets: they mount, but nothing reads them;
- hooks: they install, but the game's functions never run;
- services and messages between mods;
- the mod lifecycle: allowing, enabling, disabling, reloading, crashes.

It hasn't:

- the game's own natives;
- frames and screens;
- popups;
- units and other game objects;
- the game's files;
- a running map script.

API functions that need those return an error, as in the game before a map
loads. The fake is 1.27b only. Test those parts, and other game versions,
in the game.

## In the game

For your own test setups:

- **`TOME_HOME=<a Windows path>`** keeps `tome/` (and so the mods, their
  settings, `state.json` and `tome.log`) outside the game folder. Use a
  folder of its own for tests, so they never touch your real `tome/mods/`.
- **`TOME_DEBUG_APPROVE=<ids>`** (comma-separated, or `*`) allows those
  mods' code without the Mods menu; `tome.log` says `code allowed
  (TOME_DEBUG_APPROVE)`. Only a developer build of Tome reads it (built with
  `-DTOME_DEV=ON`, the default of `make` in Tome's repository); released
  builds ignore it.
- **`-tomesafe`** on the command line, or Shift held at launch, starts with
  every mod off ([The mod lifecycle](lifecycle.md#safe-mode)).

Set the variables in the environment the game starts in, for example:

```sh
TOME_HOME='C:\tome-test' TOME_DEBUG_APPROVE='my-mod' wine war3.exe
```

Then watch `tome.log` in that folder, use `/tome list`, `/tome reload` and
your mod's commands in a game's chat, and call its natives from a map
([Your first mod](first-mod.md#call-the-native-from-a-map)).
