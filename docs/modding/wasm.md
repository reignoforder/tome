# WebAssembly mods

**Experimental.** A mod can be a WebAssembly module instead of a DLL. Tome
runs it inside the game in a sandbox. This page is about writing one; how
Tome runs it is in [WebAssembly internals](../wasm-mods.md).

## What the sandbox means

A DLL mod is native code in the game's process, with the same access to
the player's computer as the game. A WebAssembly mod isn't:

- it reads and writes only its own memory. Every access is bounds-checked;
- it can call only Tome's functions (its imports), and each one checks its
  arguments first;
- what Tome hands it is copied into its memory. It gets handles, small
  numbers, instead of pointers to frames, units or other game objects;
- a bug in it (an out-of-bounds access, `unreachable`, a panic, a call
  that runs too long) is a trap. Tome abandons the call and disables the
  mod, as for a crash in a DLL mod, and the game keeps running.

Players still allow a WebAssembly mod once before it runs, because its
natives can be called from map scripts and its assets and FDF files go to
the game's own parsers. The Mods menu says it "runs sandboxed code"
instead of saying it gets full access to the computer. Signatures work as
for any mod ([Packaging, signing and publishing](publishing.md)).

## What it can and can't do

It can use almost all of the API: settings, chat commands, game events,
screens, frames and clicks, keybinds, popups, the selection, messages
between mods (`publish`, `subscribe`), JASS natives and code values, game
objects and `jass_call`, the game's files (`read_game_file`), files of its
own, the game's host, messages between players, timers, desync checks, and
version checks.

It can't use the functions that would hand it a pointer or an address:

| Not available | Why | Instead |
|---------------|-----|---------|
| `resolve`, `hook`, `unhook`, `hook_call_next` | Addresses and raw arguments | A DLL mod |
| `service_register`, `service_get`, `on_service` | Tables of function pointers | `publish` and `subscribe` |
| `mod_dir`, `config_dir`, `mods_dir` | Paths | `config_read`, `config_write` for its own files |
| `list_mods` | Structs of pointers | `TOME_EVENT_MODS_CHANGED` still arrives through `on_event` |
| `jass_string`, `jass_string_create` | Not needed | Strings arrive and return as text |

If a mod needs hooks, addresses or raw memory, it's a DLL mod.

## Limits

- Each call into the module may run about 200 million instructions,
  about half a second. Past that it traps. A call also traps at its next
  import or nested callback once 5 seconds have passed since it began.
- 64 MiB of memory, a 64 KiB operand stack, and modules up to 16 MiB.
- No threads. Every call is on the game's main thread, except the first
  load and enable at startup ([The mod lifecycle](lifecycle.md#threads)).
- At most 1024 callback registrations per module in the C SDK (each enable
  registers again).
- Strings passed to Tome are UTF-8 without NUL bytes, at most 4096 bytes;
  file names at most 64.
- Natives can't return `code`, and a native that returns a handle may only
  return one of its own arguments of the same type; anything else becomes
  null.
- No libc in C. `tome_wasm.h` has what a mod needs for text
  (`tome_append`, `tome_append_int`), and the SDK's runtime provides
  `memcpy` and `memset`. C++ works without exceptions, RTTI or a standard
  library.
- Nothing may run while the module is instantiated: a start function or
  global constructors refuse the module. Do that work in `tome_mod_load`.

## In C

### Tools

You need clang (any recent version, with its WebAssembly target) and a
WebAssembly linker: LLVM's `wasm-ld`, or the `rust-lld` that comes with
every Rust toolchain, which `TomeMod.cmake` finds in `~/.rustup` by
itself. No MinGW and no toolchain file.

### The template

`<sdk>/templates/wasm` has `CMakeLists.txt`, `mod.c` and `tome.mod.json`:

```sh
cp -r <sdk>/templates/wasm my-mod && cd my-mod
cmake -S . -B build -DTOME_SDK_DIR=<sdk>    # no MinGW, no toolchain file
cmake --build build                         # build/mods/my-wasm-mod/, build/packages/my-wasm-mod.tome
```

Rename `my-wasm-mod` in `CMakeLists.txt` and `tome.mod.json` as for a C
mod ([Your first mod](first-mod.md#rename-the-id)). `tome.mod.json` names
the module in `"wasm"` instead of `"entry"`:

```json
  "wasm": "my_wasm_mod.wasm",
```

The module is named after the CMake target: `tome_add_wasm_mod(my_wasm_mod
...)` makes `my_wasm_mod.wasm`.

`mod.c`:

```c
#include <tome/tome_wasm.h>

/* native MyWasmModAdd takes integer a, integer b returns integer */
static uint32_t my_add(const uint32_t* args, void* user) {
    (void)user;
    return (uint32_t)((int32_t)args[0] + (int32_t)args[1]);
}

static void on_game_start(const tome_wasm_event* info, void* user) {
    (void)user;
    char line[128] = "game started on ";
    tome_append(line, sizeof(line), info->map_name);
    tome_log(TOME_LOG_INFO, line);
}

/* /mywasmmod <text> in the in-game chat. */
static void on_command(const char* args, void* user) {
    (void)user;
    tome_display_text(*args ? args : "Hello from my-wasm-mod", 5.0f);
}

int tome_mod_load(void) {
    tome_log(TOME_LOG_INFO, "loaded");
    return 0;
}

void tome_mod_enable(void) {
    tome_register_native("MyWasmModAdd", my_add, 0);
    tome_on_event(TOME_EVENT_GAME_START, on_game_start, 0);
    tome_register_command("mywasmmod", on_command, 0);
}
```

`CMakeLists.txt` uses `tome_add_wasm_mod`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_wasm_mod NONE)

set(TOME_SDK_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Tome's sdk folder")
include("${TOME_SDK_DIR}/TomeMod.cmake")

tome_add_wasm_mod(my_wasm_mod SOURCES mod.c METADATA tome.mod.json FOLDER my-wasm-mod)
tome_package(my_wasm_mod)
```

`tome_add_wasm_mod(<target> SOURCES <.c/.cpp>... METADATA <tome.mod.json>
[FOLDER <name>] [FILES ...] [CHECK_WITH <mods>...] [NO_CHECK])` compiles
the sources and the SDK's runtime (`support/tome_wasm.c`) with clang for
wasm32 without libc, links the module into `build/mods/<FOLDER>/`, copies
`tome.mod.json` and the `FILES` there, and runs `tome-check` on the folder
like the other helpers ([Testing mods](testing.md)). `project(... NONE)`
works because CMake needs no C compiler of its own for it.

### How it differs from tome.h

`tome_wasm.h` mirrors `tome.h`: functions have the same names with a
`tome_` prefix (`tome_on_event`, `tome_register_command`,
`tome_frame_get`), and `tome.h` documents what each one does. The
differences:

- **No API table and no mod handle.** The module is one mod; the functions
  are imports. `tome_mod_load` takes nothing and returns 0 for success;
  `tome_mod_enable`, `tome_mod_disable` and `tome_mod_unload` are optional,
  as for DLL mods.
- **Callbacks** are plain functions with a `void* user` last, registered
  with the wrappers (`tome_register_command`, `tome_on_event`,
  `tome_on_ui`, `tome_frame_on_click`, `tome_on_keybind`, `tome_subscribe`,
  `tome_timer_start`...). Data they get (event fields, strings) is valid
  during the call only: copy what you keep.
- **Events** arrive as a `tome_wasm_event`, with the fields of
  `tome_event_info`. Units in it are `tome_wasm_unit`s, whose `object` is a
  handle for the game objects functions.
- **Frames** are `tome_frame_t` handles (0 is none). Tome looks the frame
  up by name again on every use, so a handle to a frame that's gone fails
  with `TOME_ERR_INVALID_ARGUMENT` instead of touching freed memory.
- **Natives** get one 32-bit word per argument and return one:
  integers, booleans, handle ids and code values as they are, a real as
  float bits (`tome_real(word)`, `tome_real_bits(value)`), a string as a
  pointer to a copy (`tome_string(word)`, NULL for a null string). A string
  result is a pointer to a NUL-terminated string in the module's memory
  (`tome_string_result(text)`); Tome copies it into the game.
- **Files of its own**: `tome_config_read(name, out, size)` and
  `tome_config_write(name, data, size)`, in `tome/mods/config/<id>/`, plain
  names (letters, digits, `.`, `_`, `-`), up to 1 MiB each.
- **Game info** is a `tome_wasm_game_info` without `game_base`.

Natives from the `hello-wasm` example (`<sdk>/examples/hello-wasm`), with a
real and a string:

```c
static uint32_t native_half(const uint32_t* args, void* user) {
    (void)user;
    return tome_real_bits(tome_real(args[0]) / 2.0f);
}

static char g_greeting[128];

static uint32_t native_greet(const uint32_t* args, void* user) {
    (void)user;
    const char* name = tome_string(args[0]);
    g_greeting[0] = 0;
    tome_append(g_greeting, sizeof(g_greeting), "Hello, ");
    tome_append(g_greeting, sizeof(g_greeting), name ? name : "nobody");
    return tome_string_result(g_greeting);
}
```

The string result points at a global, not a local: the native has returned
by the time Tome reads it.

## In Rust

The `tome-wasm` crate (`<sdk>/rust/wasm/tome-wasm`) is the same API with
closures, `Result`s and `String`s. It needs nothing but the target:

```sh
rustup target add wasm32-unknown-unknown   # no MinGW, no C compiler
```

The template, `<sdk>/templates/rust-wasm`:

```sh
cp -r <sdk>/templates/rust-wasm my-mod && cd my-mod   # point tome-wasm at the SDK in Cargo.toml
cargo build --release                                  # target/wasm32-unknown-unknown/release/my_rust_wasm_mod.wasm
```

```toml
[dependencies]
tome-wasm = { path = "<sdk>/rust/wasm/tome-wasm" }

[profile.release]
strip = true
lto = true
opt-level = "s"
```

Its `.cargo/config.toml` sets `target = "wasm32-unknown-unknown"`.
`tome.mod.json` names the module in `"wasm"`: the crate's name with `-`
turned into `_`, plus `.wasm`.

```rust
use tome_wasm::{Args, Event};

fn load() {
    tome_wasm::info!("loaded");
}

// Register everything here: Tome revokes it when the mod is disabled.
fn enable() {
    let _ = tome_wasm::register_native("MyRustWasmModAdd", |a: &Args| {
        a.integer(0).wrapping_add(a.integer(1))
    });
    let _ = tome_wasm::on_event(Event::GAME_START, |info| {
        tome_wasm::info!("game started on {}", info.map_name())
    });
    // /myrustwasmmod <text> in the in-game chat.
    let _ = tome_wasm::register_command("myrustwasmmod", |args| {
        let _ = tome_wasm::display_text(
            if args.is_empty() {
                "Hello from my-rust-wasm-mod"
            } else {
                args
            },
            5.0,
        );
    });
}

tome_wasm::export_mod! { load: load, enable: enable }
```

With CMake, `tome_add_rust_mod(<target> CRATE <dir> METADATA <tome.mod.json>
WASM)` builds it for `wasm32-unknown-unknown` and assembles the folder; it
needs no C compiler.

How it differs from the `tome` crate for DLL mods:

- **Free functions**, not methods of a `Tome` handle: a module is one mod.
- **Callbacks** are `Fn` closures, and they all go when the mod is
  disabled.
- **A panic is a trap** (`wasm32-unknown-unknown` aborts). The panic is
  logged (`panicked: ...`) first, then Tome abandons the call and disables
  the mod.
- **Data Tome hands over** (event fields, a native's string arguments) is
  valid during the callback. Use `Unit::to_owned` and `String`s to keep it.
- **Natives** take `&Args` (`integer`, `real`, `boolean`, `string`,
  `handle`, `code`, by index) and return anything that converts into
  `Ret`: `()`, integers, `bool`, `f32`, `Handle` (only one of the call's own
  arguments), or text (`&str`, `String`, `Option<String>` for null).
- **Constants** are in `tome_wasm::consts`, and `Event::*`, `UiEvent::*`,
  `FramePoint::*`.

## Register main-thread functions from a callback

Callbacks run on the game's main thread, but a mod's first enable at
startup runs on Tome's bootstrap thread, before the game does. Functions
that work only on the main thread, such as `subscribe`, fail there.
Register them from a callback instead. The `hello-wasm-rs` example
subscribes from the main menu's callback, once:

```rust
tome_wasm::on_ui(UiEvent::MAIN_MENU, |_| {
    // ...
    // Here, not in enable: subscribe works on the game's main thread, and a
    // mod's first enable runs before the game does.
    if !SUBSCRIBED.replace(true) {
        tome_wasm::subscribe("hello-wasm.greeted", |topic, data| {
            info!("{topic}: {}", String::from_utf8_lossy(data));
        })
        .ok();
    }
})
.ok();
```

## Examples

- `<sdk>/examples/hello-wasm` (C): lifecycle, game events, the main menu,
  a `/hellowasm` command with settings, a key, messages to other mods,
  natives with integer, real, string, handle and code arguments, and game
  objects through handles.
- `<sdk>/rust/wasm/examples/hello-wasm-rs` (Rust): the same in Rust, and it
  subscribes to `hello-wasm`'s messages.

`tome_test.h` tests WebAssembly mods too: the test is a small C program
that drives the built mod folder ([Testing mods](testing.md)).
