# C++ and Rust

A C++ or Rust mod is the same kind of mod as a C one: a 32-bit Windows DLL
that exports `tome_mod_load` and the other lifecycle functions, and calls
Tome through the `tome_api` table. Read [Your first mod](first-mod.md)
first; this page covers what's different.

## C++

`<sdk>/include/tome/tome.hpp` is a header-only set of helpers on top of
`tome.h`, for C++17 or later. It wraps no API function in particular: one
generic call reaches every function of the table, including those added to
`tome.h` later, so the header needs no change when the API grows.

### The template

`<sdk>/templates/cpp` is the C template's mod in C++:

```cpp
#include <tome/tome.hpp>

#include <string>

namespace {

/* native MyCppModAdd takes integer a, integer b returns integer */
int32_t my_add(tome_jass_integer a, tome_jass_integer b) {
    return a + b;
}

bool load(tome::Mod mod) {
    mod.log(TOME_LOG_INFO, "loaded (Tome %s)", mod.api()->tome_version);
    return true;
}

// Register everything here: Tome revokes it when the mod is disabled.
void enable(tome::Mod mod) {
    mod.call(&tome_api::register_native, "MyCppModAdd", tome::native<my_add>);
    mod.call(&tome_api::on_event, TOME_EVENT_GAME_START, [mod](const tome_event_info* info) {
        mod.log(TOME_LOG_INFO, "game started on %s", info->map_name);
    });
    // /mycppmod <text> in the in-game chat.
    mod.call(&tome_api::register_command, "mycppmod", [mod](const char* args) {
        std::string text = *args ? args : "Hello from my-cpp-mod";
        mod.call(&tome_api::display_text, text, 5.0f);
    });
}

}  // namespace

TOME_EXPORT_MOD(load, enable, nullptr, nullptr)
```

Its `CMakeLists.txt` is the C one with `project(my_cpp_mod CXX)`, no test,
and C++17 set on the target:

```cmake
tome_add_mod(my_cpp_mod SOURCES mod.cpp METADATA tome.mod.json FOLDER my-cpp-mod)
set_target_properties(my_cpp_mod PROPERTIES OUTPUT_NAME my-cpp-mod CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
tome_package(my_cpp_mod)
```

Build it as in [Your first mod](first-mod.md#build), with MinGW's C++
compiler (`mingw32-gcc-c++` on Fedora, `g++-mingw-w64-i686` on Debian).
`tome_add_mod` links the C++ runtime statically and adds
`support/fpreset.c`; a mod built some other way needs both.

### The lifecycle

Write the functions you need and export them with `TOME_EXPORT_MOD`:

```cpp
bool load(tome::Mod mod);          // false: the mod stays unloaded
void enable(tome::Mod mod);        // and disable, unload; or nullptr
TOME_EXPORT_MOD(load, enable, nullptr, nullptr)
```

The macro defines all four `tome_mod_*` exports. Pass `nullptr` for the
ones you don't need. `tome::Mod` holds the API table and the mod's handle:
`mod.api()` and `mod.handle()` give them back. `tome::mod()` returns the
same handle from anywhere once the mod has loaded, such as inside a native.

### `Mod::call`

```cpp
mod.call(&tome_api::<function>, args...)
```

calls any function of the table. It:

- checks that the running Tome's table has the function. If it doesn't
  (an older Tome), it returns `TOME_ERR_UNAVAILABLE`, or 0 or `nullptr` for
  functions that return something else. `mod.has(&tome_api::popup)` asks
  first;
- passes the mod's `tome_mod*` where the function takes one, so you leave
  it out;
- accepts a `std::string` for a `const char*`;
- takes a lambda (or any callable) wherever the function takes a callback
  and its `user` pointer. The lambda gets the callback's arguments without
  `user`, with or without the leading `tome_mod*`.

```cpp
mod.call(&tome_api::on_event, TOME_EVENT_GAME_START, [](const tome_event_info* info) { /* ... */ });
mod.call(&tome_api::register_command, "hi", [mod](const char* args) { /* ... */ });
```

A lambda is kept while Tome may call it: until the mod is disabled, until
a registration of the same button (`frame_on_click`) or key (`on_keybind`)
replaces it, until a popup's callback has run, or not at all if Tome
refused the registration. Register lambdas in `enable`, on the main thread.
The helpers keep them in process-wide storage, not in thread-local storage,
so the first enable on Tome's bootstrap thread is safe
([The mod lifecycle](lifecycle.md#threads)).

Hooks run on whatever thread calls the hooked function, not only the main
thread: keep a hook's state thread-safe.

### More helpers

| Helper | Does |
|--------|------|
| `tome::native<fn>` | A native in the engine's ABI with exceptions caught: `mod.call(&tome_api::register_native, "MyLog", tome::native<my_log>)`. |
| `mod.text(&tome_api::setting_string, "key")` | A whole string from the `snprintf`-style getters (`setting_string`, `keybind_name`); `""` if there's none or the running Tome lacks the function. |
| `tome::sized<tome_popup>()` | A versioned struct, zeroed, with its `size` set. |
| `tome::has_field(info, &tome_event_info::amount)` | True if the running Tome filled that field of a versioned struct. |
| `mod.log(level, fmt, ...)` | A `printf`-style line in `tome.log`, tagged with the mod's id. |
| `tome::mod()` | The mod's handle anywhere once it has loaded. |
| `tome::guard(f)` | Runs `f()`, turning an exception that leaves it into a crash Tome reports. |

A popup from the `hello-cpp` example (`<sdk>/examples/hello-cpp`) shows
`sized` and a lambda for the choice:

```cpp
tome_popup popup = tome::sized<tome_popup>();
popup.title = "Hello from C++";
popup.text = "A popup from the |cffffcc00hello-cpp|r example.";
popup.options = options;
popup.option_count = 2;
popup.default_option = 0;
popup.cancel_option = 1;
tome_result shown = mod.call(&tome_api::popup, &popup,
                             [mod](uint32_t, int32_t choice) {
                                 if (choice == 0) greet(mod, "", "popup");
                             },
                             nullptr);
```

### Exceptions

An exception that leaves a lambda, a native or a lifecycle function would
end the game: MinGW calls `std::terminate`. The helpers catch it in every
lambda, every `tome::native`, and the functions `TOME_EXPORT_MOD` exports,
log `what()` and raise `TOME_EXCEPTION_MOD_FAILED`. Tome then stops the call
and disables the mod, as for a fault. A plain function pointer you pass
yourself isn't wrapped: use `tome::native` for natives, or `tome::guard`.
Threads a mod starts itself aren't guarded.

`<sdk>/examples/hello-cpp/README.md` has a short guide to the header, and
`hello_cpp.cpp` uses most of the API.

## Rust

Three crates live in `<sdk>/rust`:

- **`tome-sys`**: raw bindings to `tome.h`, generated with bindgen and
  committed, so building a mod needs neither bindgen nor libclang.
- **`tome`**: a safe layer. The lifecycle as plain functions, closures for
  callbacks, `Result`s, version checks, and panics turned into crashes Tome
  reports.
- **`tome-wasm`** (`rust/wasm/tome-wasm`): the API for WebAssembly mods
  ([WebAssembly mods](wasm.md)).

### Setup

```sh
rustup target add i686-pc-windows-gnu    # Warcraft III is a 32-bit process
# and MinGW's i686 cross compiler (Fedora: mingw32-gcc, Debian: gcc-mingw-w64-i686)
```

The Rust standard library needs Windows 10 or later on this target.

### The template

`<sdk>/templates/rust` has `Cargo.toml`, `.cargo/config.toml`,
`src/lib.rs` and `tome.mod.json`. Copy it, rename `my-rust-mod` in
`Cargo.toml` and `tome.mod.json`, and point the `tome` dependency at the
SDK, as a path or a git dependency:

```toml
[package]
name = "my-rust-mod"
version = "0.1.0"
edition = "2024"
publish = false

[lib]
crate-type = ["cdylib"]

[dependencies]
tome = { path = "<sdk>/rust/tome" }

[profile.release]
strip = true
lto = true
```

The DLL is named after the crate with `-` turned into `_`: `my-rust-mod`
makes `my_rust_mod.dll`, which goes in `tome.mod.json`'s `"entry"`.

`.cargo/config.toml` is what makes a DLL the game can load:

```toml
# Warcraft III is a 32-bit process, so every mod is a PE32 DLL.
[build]
target = "i686-pc-windows-gnu"

[target.i686-pc-windows-gnu]
linker = "i686-w64-mingw32-gcc"
# A mod loads into a process without MinGW's runtime DLLs (libgcc_s_dw2-1,
# libwinpthread-1): link them in, as TomeMod.cmake does for C mods.
rustflags = ["-C", "link-arg=-static", "-C", "link-arg=-static-libgcc"]
# cargo test runs the tests under Wine.
runner = "wine"
```

Keep that file in your mod's repository. `src/lib.rs`:

```rust
use tome::{Event, Integer, Tome};

tome::native! {
    /// native MyRustModAdd takes integer a, integer b returns integer
    fn my_add(a: Integer, b: Integer) -> Integer {
        a.wrapping_add(b)
    }
}

fn load(tome: Tome) {
    tome::info!("loaded (Tome {})", tome.version());
}

// Register everything here: Tome revokes it when the mod is disabled.
fn enable(tome: Tome) {
    let _ = tome.register_native("MyRustModAdd", my_add);
    let _ = tome.on_event(Event::GAME_START, |info| tome::info!("game started on {}", info.map_name()));
    // /myrustmod <text> in the in-game chat.
    let _ = tome.register_command("myrustmod", move |args| {
        let _ = tome.display_text(if args.is_empty() { "Hello from my-rust-mod" } else { args }, 5.0);
    });
}

tome::export_mod! { load: load, enable: enable }
```

Build it:

```sh
cargo build --release    # target/i686-pc-windows-gnu/release/my_rust_mod.dll
```

Then make a folder in `tome/mods/` with the DLL and `tome.mod.json`, and
continue as in [Your first mod](first-mod.md#install-it).

### Building with CMake

`tome_add_rust_mod` from `TomeMod.cmake` runs cargo for you, assembles the
mod folder and runs `tome-check` on it, as `tome_add_mod` does for C:

```cmake
tome_add_rust_mod(<target> CRATE <dir> METADATA <tome.mod.json> [FOLDER <name>] [FILES ...] [WASM]
                  [CHECK_WITH <mods>...] [NO_CHECK])
```

`METADATA` and `FILES` are relative to the crate's folder. It uses the
build's MinGW compiler as the linker, so configure with the MinGW toolchain
file. `tome_package(<target>)` then packs it. The SDK builds its own Rust
example this way (`<sdk>/rust/CMakeLists.txt`):

```cmake
tome_add_rust_mod(hello_rs
    CRATE examples/hello-rs
    METADATA tome.mod.json
    FOLDER hello-rs
    FILES ui/hello_rs.fdf config.schema.json
)
tome_package(hello_rs)
```

Without CMake, a `.tome` is a zip of the folder with `tome.mod.json` at the
top:

```sh
cmake -E tar cf my-mod.tome --format=zip tome.mod.json my_mod.dll
```

### The lifecycle

`tome::export_mod!` exports the four lifecycle functions. `load` is
required; `enable`, `disable` and `unload` are optional, in that order, and
take a `Tome`:

```rust
tome::export_mod! { load: load, enable: enable, disable: disable, unload: unload }
```

`load` returns `()` or a `Result<(), E>` where `E` implements `Display`.
An `Err` is logged (`failed to load: ...`) and the mod stays unloaded. From
the `hello-rs` example:

```rust
fn load(tome: Tome) -> Result<(), String> {
    // Listed in "requires", so Tome only loads this mod where it's mapped.
    let set_text = tome
        .resolve("CTextFrame::SetText")
        .ok_or("CTextFrame::SetText isn't mapped")?;
    // ...
    Ok(())
}
```

### How the crate fits Tome

- **`Tome`** is the mod's handle. It's `Copy` but not `Send`: Tome calls
  mods on the main thread, so closures registered through it don't need to
  be `Send`. Capture `tome` in a closure to call Tome from it, and keep
  state in `Cell`s, `RefCell`s or `Rc`s.
- **Closures** are `Fn`, because a callback can run again while it's still
  running (JASS calling back into a native). Each one is kept while Tome
  may call it: until the mod is disabled, until the same button
  (`on_click`) or key (`on_keybind`) is registered again, until a popup's
  has run, or not at all if Tome refused the registration. They're freed
  once none of the mod's code is running, so registering a button again
  from its own click is fine.
- **Where closures live.** The crate keeps them in process-wide statics
  (`rust/tome/src/rt.rs`), not in thread-local storage. Tome runs a mod's
  first load and enable on its bootstrap thread, which ends once the game
  runs, and a thread's storage is dropped with it. An earlier version kept
  closures in thread-local storage, and Tome later called closures that had
  been freed. Keep your own callback state out of `thread_local!` for the
  same reason ([The mod lifecycle](lifecycle.md#threads)).
- **Panics** are caught at every call from Tome. The message and where it
  happened go to `tome.log` (`panicked at src/lib.rs:12: ...`), and the mod
  raises `TOME_EXCEPTION_MOD_FAILED`, so Tome abandons the call and
  disables the mod, as for a fault in C; a native returns 0. An unwind never
  crosses into the game. Threads a mod starts itself aren't guarded: a
  panic there ends only that thread.
- **Hooks** run on whatever thread calls the hooked function, so they're
  plain `fn(&mut HookCall)` with state in atomics. The logging macros
  (`tome::debug!`, `info!`, `warn!`, `error!`) work on any thread.
- **Natives** come from `tome::native!`: `extern "C"` functions in the
  engine's ABI. `Integer`, `Boolean` and `Handle` are the JASS values,
  `Real` a pointer to the float and `RealRet` its bits, `JString` and
  `StringRet` the game's strings, `Code` a script function to run later.
  `register_native` accepts only functions with JASS types.
- **Older Tome versions.** Each method checks the API version and the
  table's size, and returns `Error::UNAVAILABLE` (or nothing) when the
  running Tome lacks the function. `tome.has(version)` asks first, and
  `tome.api_version()` gives the number. Event fields an older Tome doesn't
  fill read as empty, 0 or `None`.

A native with strings, from `hello-rs`:

```rust
tome::native! {
    /// native HelloRsGreet takes string name returns string
    fn hello_greet(name: JString) -> StringRet {
        let name = name.get().filter(|n| !n.is_empty()).unwrap_or("world".into());
        // Letters, not bytes: JASS's StringLength would count "Ζεύς" as 8.
        StringRet::new(&format!("Hello from Rust, {name}! ({} letters)", name.chars().count()))
    }
}
```

A hook, also from `hello-rs`:

```rust
static SET_TEXT_CALLS: AtomicU32 = AtomicU32::new(0);

fn after_set_text(call: &mut tome::HookCall) {
    if SET_TEXT_CALLS.fetch_add(1, Ordering::Relaxed) == 0 {
        // const char* text, after `this`.
        let text = unsafe { call.arg_str(1) }.unwrap_or_default().into_owned();
        tome::info!("first CTextFrame::SetText after enable: {text:?}");
    }
}

// in enable:
if let Err(e) = tome.hook("CTextFrame::SetText", Phase::AFTER, 0, after_set_text) {
    tome::warn!("couldn't hook CTextFrame::SetText: {e}");
}
```

### Functions the crate doesn't wrap

The `tome` crate gets a wrapper for a function when a mod needs one. Until
then, call the raw table: `tome.raw()` returns `(&tome_api, *mut tome_mod)`
from `tome-sys` (re-exported as `tome::sys`). Check `tome.has(N)` first,
run callbacks you pass under `tome::guard`, and keep closures you hand over
as `user` with `tome::keep_until_disabled`, which returns their address and
keeps them until Tome has revoked the mod's callbacks after a disable.

At the time of writing, the game objects (API version 16), `read_game_file`
(14), `host_player` (17), messages between players (18), and timers and
desync checks (19) have no wrapper in the `tome` crate. A call without a
callback looks like this:

```rust
fn host(tome: Tome) -> Option<i32> {
    if !tome.has(17) {
        return None;
    }
    let (api, _) = tome.raw();
    let host_player = api.host_player?;
    let slot = unsafe { host_player() };
    (slot >= 0).then_some(slot)
}
```

`tome.h` documents each function: thread, return values, and what is
revoked on disable.

### The examples

- `<sdk>/rust/examples/hello-rs`: natives, a main menu button from its own
  FDF, events, a hook, a chat command (`/hellors panic` panics on purpose,
  to show the crash handling), settings, a keybind and a popup.
- `<sdk>/templates/rust`: the smallest mod to start from.

`<sdk>/rust/README.md` covers the crates in more detail, and the `tome`
crate's documentation (`cargo doc`) has every method.
