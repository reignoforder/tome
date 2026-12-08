# Hooks and mappings

A hook runs your code when the game calls one of its own functions: before
it, after it, or in its place. Tome finds the function through its mapping
database, patches it once, and runs every mod's handlers for that function
as one chain. This page covers the mapping database, `resolve`, a mod's own
mapping files, and hooks on functions and on game.dll's imports.

Hooks are the lowest level of the API. Most mods don't need them: look at
[events](events.md), [JASS natives](natives.md) and
[game objects](objects.md) first. Use a hook when the game does something
none of those report or change.

| Function | API version | Thread |
|----------|-------------|--------|
| `resolve` | 2 | not stated in `tome.h`; it only reads Tome's tables |
| `hook` | 4 (imports since 9) | any |
| `unhook` | 4 | any |
| `hook_call_next` | 4 | the thread running the hooked call |

WebAssembly mods have neither hooks nor `resolve`: a mod that needs them is
a DLL ([WebAssembly mods](../wasm.md)).

## The mapping database

Game addresses change from one game version to the next, and game.dll 1.27a
and 1.27b load at a random address. So Tome never hard-codes an address.
Each game version Tome supports has a mapping file, `mappings/<build>.json`
in Tome's repository, that gives every game function, global, struct
offset and constant Tome knows a stable name. CMake compiles the files into
`tome.mix`.

Tome has a mapping for each of 1.21b, 1.22a, 1.23a, 1.24a, 1.24b, 1.24c, 1.24d,
1.24e, 1.25b, 1.26a, 1.27a and 1.27b. The names are the same in all of
them, and every build has every name 1.27b's or 1.26a's file has, except
what isn't in that build's code: game.dll's crash handler and the command
card's position checks came with 1.27b, `CameraPresets` is a table only
from 1.27a, 1.27a split `JassVarDesc::ctor` into one constructor per kind
(`JassLocalVarDesc::ctor` for locals, only from 1.27a), and 1.21b has no
Always Show Health Bars option, no `/GS` checks (`__report_gsfailure`) and
no max-fps option (no `Scheduler::SetPeriod`). `JassVarDesc::ctor` takes
one argument more on 1.21b (its `sig` says which).
A name a build lacks is missing from its file, and `resolve` returns null
for it there.

A file looks like this (schema 2; the entry is copied from
`mappings/1.27b.json`):

```json
{
  "schema": 2, "name": "1.27b", "file_version": "1.27.1.7085",
  "pe_timestamp": "0x584a499e", "size_of_image": "0x00e6e000", "sha256": "…",
  "symbols": {
    "CTextFrame::SetText": {"kind": "function", "rva": "0x000fde90", "conv": "thiscall",
                            "sig": "void(CTextFrame* this, const char* text)",
                            "bytes": "55 8b ec 53 56 57 8b 7d 08 8b f1 85 ff 74 5f 57"}
  }
}
```

The same function in `mappings/1.22a.json` has another RVA
(`0x00601dc0`) and other first bytes. Your mod uses the name and gets the
right address on each build.

### Kinds of symbol

| `kind` in the file | `tome_symbol_kind` | What it is | `value` from `resolve` |
|--------------------|--------------------|------------|------------------------|
| `function` | `TOME_SYMBOL_FUNCTION` | Code, with `conv`, `sig` and `bytes` | absolute address |
| `data` | `TOME_SYMBOL_DATA` | A global or a vtable | absolute address |
| `call` | `TOME_SYMBOL_CALL` | An `E8 rel32` call instruction; `target` names the function it calls | absolute address |
| `offset` | `TOME_SYMBOL_OFFSET` | A byte offset inside a struct or vtable | the number |
| `constant` | `TOME_SYMBOL_CONSTANT` | Any other build-specific number | the number |
| `import` | `TOME_SYMBOL_IMPORT` (API version 9) | A function game.dll imports from another DLL; `target` is `"module!function"` | address of its import table slot |

Fields of an entry:

- `rva`: the address relative to game.dll's base, for `function`, `data`,
  `call` and `import`. `offset` and `constant` have a `value` instead.
  Numbers are JSON integers or `"0x…"` strings.
- `conv`: `cdecl`, `stdcall`, `fastcall` or `thiscall`. Functions and
  imports.
- `sig`: a C-style prototype, e.g. `"void(CTextFrame* this, const char* text)"`.
  It tells Tome how many arguments there are and how big each is.
- `bytes`: the function's first 5 to 64 bytes as lowercase hex, with `??`
  for bytes Windows changes when it relocates the DLL. Tome checks every
  function's `bytes` against the loaded game before it patches anything.
  A mismatch leaves the game unmodified and logs the symbol.
- `size` (optional): the function's length in bytes.
- `doc` (optional): a note for people.

Names follow a pattern: `Class::Method` for functions, `Class.field` and
`Class.vtable.Method` for offsets, `Thing.call.where` for call sites,
`Import.<function>` for imports (`Import.GetTickCount`).

What each name is and how it was found is in
[Reverse engineering](../../reverse-engineering.md).

## `resolve` (API version 2)

```c
const tome_symbol* (TOME_CALL *resolve)(const char* name);
```

Looks `name` up in the mapping database of the running build. Returns
`NULL` if the name isn't mapped there. The pointer stays valid for the
session.

```c
typedef struct tome_symbol {
    uint32_t size;               /* sizeof(tome_symbol) as known to Tome */
    const char* name;
    int32_t kind;                /* tome_symbol_kind */
    uintptr_t value;             /* FUNCTION, DATA, CALL, IMPORT: game_base + rva.
                                    OFFSET, CONSTANT: the number itself. */
    uint32_t rva;                /* 0 for OFFSET and CONSTANT */
    const char* convention;      /* "" unless FUNCTION or IMPORT */
    const char* signature;       /* C-style prototype, or "" */
} tome_symbol;
```

`tome.h` also has `tome_resolve(api, name)`, which returns `value` directly,
or 0 if the name isn't mapped or the running Tome is older than API
version 2.

The `hello` example resolves a function in `tome_mod_load` and logs what it
got (`sdk/examples/hello/hello.c`):

```c
TOME_EXPORT int TOME_CALL tome_mod_load(const tome_api* tome, tome_mod* mod) {
    const tome_symbol* set_text;
    if (tome->api_version < 2 || tome->size < offsetof(tome_api, resolve) + sizeof(tome->resolve)) {
        return 1; /* needs resolve (API version 2) */
    }
    api = tome;
    /* Listed in "requires", so Tome only loads this mod where it's mapped. */
    set_text = api->resolve("CTextFrame::SetText");
    if (!set_text) return 1;
    tome_logf(api, mod, TOME_LOG_INFO, "%s is a %s function at 0x%08lx (%s)", set_text->name,
              set_text->convention, (unsigned long)set_text->value, set_text->signature);
    return 0;
}
```

To call a resolved function, cast `value` to a function pointer with the
same calling convention. The `hook-b` test mod calls `RCString::GetText`,
a `thiscall` function (`tests/e2e/mods/hook-b/hook_b.c`):

```c
typedef const char*(__attribute__((thiscall)) * get_text_fn)(const probe_string* self);

get_text = (get_text_fn)tome_resolve(api, "RCString::GetText");
```

GCC warns that `thiscall` is for class methods, but applies it.

An `offset` reads a field of a game struct:

```c
uintptr_t layout = tome_resolve(api, "CFrame.layout");  /* the number, not an address */
```

In Rust, `Tome::resolve` returns an `Option<Symbol>` with the same fields
(`sdk/rust/tome/src/lib.rs`):

```rust
if let Some(sym) = tome.resolve("CTextFrame::SetText") {
    tome::info!("{} at {:#x} ({})", sym.name, sym.value, sym.signature);
}
```

In C++, `mod.call(&tome_api::resolve, "CTextFrame::SetText")` returns the
pointer, or `nullptr` on a Tome older than API version 2.

## `requires` in tome.mod.json

List every name your mod can't work without in `"requires"`:

```json
"requires": ["CTextFrame::SetText", "Import.GetTickCount"]
```

Tome checks the list before it loads the mod's DLL. On a build where a name
isn't mapped, the mod doesn't load, and its Details page says which name is
missing. Without the entry, `resolve` returns `NULL` and `hook` fails at
run time, and the player doesn't learn why.

`"requires"` also takes a mod's own names (`"mymod/CUnit::Foo"`, next
section) and game object properties (`"property:mana"`,
[Game objects](objects.md)). Other names with one `:` are capabilities;
Tome doesn't check those yet. See [tome.mod.json](../tome-mod-json.md).

## A mod's own mappings

When Tome doesn't map a function you need, map it yourself. Put a mapping
file per build in your mod's `mappings` folder, named after the build:
`mappings/1.27b.json`, `mappings/1.26a.json`. The folder's name can be
changed with `"mappings"` in `tome.mod.json`; the default is `mappings`.

The format is Tome's own. The build header (`name`, `file_version`,
`pe_timestamp`, `size_of_image`, `sha256`) is optional; a field that is
there must be the running build's, so a file under the wrong name is
refused. This example is from `sdk/docs/tome-mod-json.md`; its RVA and bytes
are made up:

```json
{
  "schema": 2,
  "symbols": {
    "CUnit::Foo": {
      "kind": "function", "rva": "0x00123450", "conv": "thiscall",
      "sig": "int(void* this, int amount)",
      "bytes": "55 8b ec 83 ec 10 56 8b f1"
    },
    "CUnit.foo_count": { "kind": "offset", "value": "0x1A4" }
  }
}
```

- **Names.** Your symbols are named `"<mod id>/<name>"` everywhere outside
  the file: `api->hook(mod, "mymod/CUnit::Foo", ...)`,
  `api->resolve("mymod/CUnit.foo_count")`, `"requires": ["mymod/CUnit::Foo"]`.
  The file itself uses the bare names. Any mod can use them, so a library
  mod can map functions for others, who list it in `"depends"`.
- **Checks.** Tome checks the whole file against game.dll as it was before
  any patch: every function's `bytes`, every `call`'s target, every
  `import`'s slot. RVAs must fall inside the running build's image. One
  wrong symbol stops the whole file, and with it the mod; the error is on
  the mod's Details page. So what `resolve` returns was checked.
- **`bytes`.** Every function needs them. They must cover whole
  instructions past the first 5 bytes, because a hook moves those
  instructions. `??` matches any byte, but not the first one.
- **War3.exe.** Before 1.22a much of the engine is War3.exe's code, which
  game.dll imports. A function, data or import symbol there has
  `"module": "war3.exe"`: its `rva` counts from War3.exe (always at
  `0x400000`), and its `bytes` (an import: its slot) are checked against
  War3.exe. War3.exe imports Miles there, so 1.21b's
  `Import.AIL_open_digital_driver` is War3.exe's slot.
- **Missing builds.** No file for the running build means the mod maps
  nothing there. List what the mod can't do without in `"requires"`, so
  Tome says so instead of loading it.
- **Shared functions.** If Tome or another mod maps the same function
  under another name, both names share one patch and one chain, as long as
  they pass the arguments the same way (`conv` and the argument sizes in
  `sig`). A mapping that disagrees fails, and `tome.log` shows both. So
  does a patch that would overlap another hook's first bytes.
- **Approval.** A mapping file decides where other mods' hooks go, so it
  counts as code: a mod with one, even without a DLL, waits until the
  player allows it, and a changed file asks again like a changed DLL.
  Until then, and while the mod is off, its names map nothing: `hook`
  fails with "not mapped now" and the reason.
- **Changes while the game runs.** New `resolve` and `hook` calls get the
  new addresses. Hooks already in place stay where they are (the mods that
  use the file aren't reloaded), and `unhook` by the name still removes
  them.
- **Multiplayer.** The handshake compares a `"sync": "required"` mod's own
  mapping file and those of the mods it names in `"depends"` or in
  `"requires"` (`"lib/Name"`). A mod that hooks a library's names should
  name the library in one of them, so players with different library files
  are told, even if the library is `"sync": "client"`.

Finding a function, its convention and its signature is reverse
engineering; Tome's [Reverse engineering](../../reverse-engineering.md)
page lists the tools Tome uses (`tools/re/signatures.py` makes the `bytes`
field). Read the next section before you write a `sig`.

## Signatures and `ret N`

The `sig` decides how many bytes Tome's stub takes off the stack when the
hooked function returns. For `stdcall`, `thiscall` and `fastcall`, the
function pops its own stack arguments with `ret N`, and the hook pops what
the signature says. One stack argument too few or too many leaves the stack
off by 4 bytes, and the game crashes later, somewhere unrelated. This has
crashed the game in Tome's own work.

Before you map a function, find its `ret` instruction:

| Convention | Arguments on the stack | Check |
|------------|------------------------|-------|
| `cdecl` | all | plain `ret`; the caller cleans up. A wrong count still gives handlers wrong arguments. |
| `stdcall` | all | `ret N`: N / 4 stack words |
| `thiscall` | all but `this` (in ecx) | `ret N`: N / 4 words after `this` |
| `fastcall` | all but the first two 32-bit non-float arguments (ecx, edx) | `ret N`: N / 4 words after those |

More rules Tome applies to `sig`:

- Pointers and type names Tome doesn't know count as 32 bits. A struct
  passed by value needs its fields spelled out.
- `double` and 64-bit integers take two words, low half first, and are
  never passed in a fastcall register.
- `float` and `double` results come back in `st(0)`; 64-bit results in
  edx:eax.
- A function ending in `...` is variadic. MSVC makes those caller-cleaned
  with every argument on the stack, whatever the declared convention.

A function can also differ between builds: on 1.22a and 1.23a, for
example, `Jass::compile` takes one stack argument fewer than on 1.24 and
later. Check `ret N` on each build you map.

## Hooking a function (API version 4)

```c
tome_result (TOME_CALL *hook)(tome_mod* mod, const char* name, int32_t phase, int32_t priority,
                              tome_hook_fn fn, void* user);
typedef void (TOME_CALL *tome_hook_fn)(tome_mod* mod, tome_hook_call* call, void* user);
```

Adds `fn` to the chain of the mapped function `name` in `phase`. `name` is
a `function` from Tome's mappings, an `import` (API version 9), or a name
from a mod's own mapping file (`"<mod id>/<name>"`). Takes effect for calls
that start afterwards. Any thread.

| Result | When |
|--------|------|
| `TOME_OK` | Added. |
| `TOME_ERR_INVALID_ARGUMENT` | `mod`, `name` or `fn` is `NULL`, or `phase` isn't one of the three. |
| `TOME_ERR_NOT_OWNER` | The function is reserved by one of Tome's built-in patches (below). |
| `TOME_ERR_UNAVAILABLE` | The name isn't mapped (or a mod's mapping isn't published now), Tome can't hook the function (an instruction it can't move), the function's bytes don't match, a second name passes the arguments another way, or the patch would overlap another hook. `tome.log` says which. |

Check for API version 4 with `tome_has_hooks(api)` and for imports with
`tome_has_import_hooks(api)`.

The `hook-a` test mod hooks `RCString::GetText` before and after the game's
function, at priority 0 (`tests/e2e/mods/hook-a/hook_a.c`):

```c
static void TOME_CALL before(tome_mod* mod, tome_hook_call* call, void* user) {
    (void)user;
    if (!probe_text(call)) return;
    api->log(mod, TOME_LOG_INFO, "hook: a-before");
    call->args[0] = (uint32_t)(uintptr_t)&own_string;  /* the game's function reads this string instead */
}

static void TOME_CALL after(tome_mod* mod, tome_hook_call* call, void* user) {
    (void)user;
    if (!probe_text(call)) return;
    api->log(mod, TOME_LOG_INFO, "hook: a-after");
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (api->hook(mod, "RCString::GetText", TOME_HOOK_BEFORE, 0, before, NULL) == TOME_OK &&
        api->hook(mod, "RCString::GetText", TOME_HOOK_AFTER, 0, after, NULL) == TOME_OK) {
        api->log(mod, TOME_LOG_INFO, "hooked RCString::GetText");
    }
}
```

Its `tome.mod.json` lists the name:

```json
"requires": ["RCString::GetText"]
```

### Phases and chain order

Every mod's handlers for one function form one chain:

1. **`TOME_HOOK_BEFORE`** handlers run first. They may change `args`, or
   set `skip_original` and `result`.
2. **`TOME_HOOK_REPLACE`** handlers nest: each runs in place of everything
   below it and calls `hook_call_next` to run the next REPLACE handler or,
   after the last one, the game's function.
3. **The game's function.**
4. **`TOME_HOOK_AFTER`** handlers may read and change `result`.

Within a phase, higher priorities run first (for REPLACE: outermost).
Equal priorities run in the order they were registered. Tome's own
built-in patches that replace only the game's body run innermost, after
every mod's REPLACE handler, even one at `INT32_MIN`.

If a BEFORE handler sets `skip_original`, the REPLACE handlers and the
game's function don't run, and `result` (or `result_float`) is returned.
Later BEFORE handlers still run and see it set, and so do the AFTER
handlers.

The `hook-b` test mod hooks the same function in all three phases at
priority 10, so its BEFORE and AFTER handlers run ahead of `hook-a`'s
(priority 0). The order in the e2e test is: b-before, a-before, b-replace
(which calls `hook_call_next`, so the game's function runs with `hook-a`'s
changed argument), b-after, a-after.

```c
static void TOME_CALL replace(tome_mod* mod, tome_hook_call* call, void* user) {
    (void)user;
    if (!probe_text(call)) {
        api->hook_call_next(call);  /* not ours: run the rest unchanged */
        return;
    }
    api->log(mod, TOME_LOG_INFO, "hook: b-replace");
    api->hook_call_next(call);
    tome_logf(api, mod, TOME_LOG_INFO, "hook: b-next-returned \"%s\"", (const char*)(uintptr_t)call->result);
}

api->hook(mod, "RCString::GetText", TOME_HOOK_REPLACE, 10, replace, NULL);
```

A REPLACE handler runs for every call of the function, so it must call
`hook_call_next` for the calls it doesn't mean to replace.

### The call: arguments and results

```c
typedef struct tome_hook_call {
    uint32_t size;               /* sizeof(tome_hook_call) as known to Tome */
    const char* name;            /* the name this handler hooked by */
    uint32_t* args;              /* the arguments as 32-bit words */
    int32_t arg_count;           /* words of the fixed arguments */
    uint32_t result;             /* eax */
    uint32_t result_high;        /* edx: the upper half of a 64-bit result */
    int32_t skip_original;
    uintptr_t return_address;    /* where the game's function returns to */
    double result_float;         /* float and double results (st(0)) */
    int32_t extra_count;         /* variadic functions: extra words after the fixed ones */
} tome_hook_call;
```

- **`args`** holds the arguments in the order of the mapping's signature,
  `this` first for thiscall. A change made before the game's function
  runs is what it receives.
- **Floats** are their bits: `tome_hook_arg_float(call, i)` and
  `tome_hook_set_arg_float(call, i, v)`.
- **`double` and 64-bit integers** take two words, low half first, which
  shifts the index of every later argument by one:
  `tome_hook_arg_double`, `tome_hook_set_arg_double`, `tome_hook_arg_u64`,
  `tome_hook_set_arg_u64`.
- **Pointers** are words too: cast `args[i]` to the pointer type, as
  `hook-a` does with `(uint32_t)(uintptr_t)&own_string`.
- **`result`** is eax; `result_high` is edx for a 64-bit result;
  `result_float` holds a `float` or `double` result instead of `result`.
  AFTER handlers see the game's result and may change it.
- **Variadic functions:** Tome can't know how many arguments the caller
  passed, so `args[arg_count]` onwards holds the next `extra_count` words
  of the caller's stack. Read them as the fixed arguments describe (a
  format string, a count). They're passed on unchanged.
- **Registers.** The caller gets its ecx and edx back as it passed them.
  A `void` function whose original is skipped returns the caller's eax.

### `hook_call_next`

```c
void (TOME_CALL *hook_call_next)(tome_hook_call* call);
```

From a REPLACE handler: runs the rest of the chain (lower REPLACE handlers,
then the game's function) with the current `args`, and stores the return
value in `result` (or `result_float`). Not calling it skips them. It can be
called more than once. Anywhere else it does nothing: Tome compares the
pointer with the calls running on the calling thread, so a copied or stale
`tome_hook_call*` has no effect.

### Threads

Handlers run on whatever thread called the game function, usually the main
thread but not always. Imports like `GetTickCount` run very often and on
many threads. Keep handlers short and their state thread-safe, and don't
change game state from a handler that isn't on the main thread.

`hook` and `unhook` may be called from any thread. A call keeps the chain
it started with, so adding or removing a handler never breaks a call in
progress.

## Hooking imports (API version 9)

game.dll calls functions of other DLLs (kernel32, Storm, Miles) through its
import table. Tome maps some of those slots as `import` symbols, named
`Import.<function>`. Tome's mappings have `Import.GetTickCount` and
`Import.AIL_open_digital_driver` on every build. From
`mappings/1.27b.json`:

```json
"Import.GetTickCount": {"kind": "import", "rva": "0x00a7c148", "conv": "stdcall",
                        "sig": "uint32_t(void)", "target": "kernel32.dll!GetTickCount"}
```

Hooking one works like hooking a function. Nothing is moved: Tome puts its
stub's address in the slot. Every call game.dll makes through that import
runs the chain, and the "original" is the imported function (or whatever
another tool put in the slot). Calls from other DLLs aren't affected.

```c
static void TOME_CALL after_tick(tome_mod* mod, tome_hook_call* call, void* user) {
    (void)mod;
    (void)user;
    /* Runs on many threads, many times a second: no logging, no locks held for long. */
    (void)call->result;  /* the tick count game.dll gets */
}

if (tome_has_import_hooks(api)) {
    api->hook(mod, "Import.GetTickCount", TOME_HOOK_AFTER, 0, after_tick, NULL);
}
```

A mod's own mapping file can add imports too: `"kind": "import"` with
`conv`, `sig` and `target` (`"module!function"`).

## Reserved functions

Some of Tome's built-in patches are security fixes, such as the JASS
memhack guard. They reserve the functions they hook while they are in
force. `hook` and `unhook` refuse a reserved function with
`TOME_ERR_NOT_OWNER`, so a mod can't remove a fix or slip a handler in
front of it. The reservation holds by address too: a mod's own name for a
reserved function, or for a place inside one, is refused the same way.

A patch the player turned off doesn't reserve anything. Not every patch
reserves its functions: a few that guard against maps leave theirs open to
mods. `tome.log` names the function and says it is reserved.

## Unhooking

```c
tome_result (TOME_CALL *unhook)(tome_mod* mod, const char* name, int32_t phase, tome_hook_fn fn, void* user);
```

Removes every handler this mod added with the same `name`, `phase`, `fn`
and `user`. Returns `TOME_ERR_INVALID_ARGUMENT` if there was none (or an
argument is `NULL`), `TOME_ERR_NOT_OWNER` for a reserved function. Any
thread. A handler hooked by another name of the same function stays.

```c
api->unhook(mod, "RCString::GetText", TOME_HOOK_BEFORE, before, NULL);
```

You rarely need it: Tome removes all of a mod's handlers when the mod is
disabled.

## What happens on disable

- Tome removes each of the mod's handlers. No new call of a removed
  handler starts, even on another thread with an older copy of the chain.
- The patch stays in the game for the session. With an empty chain the
  stub calls the game's function directly.
- The mod's DLL is freed only once none of its handlers is running. If one
  still is, Tome retries later from the main thread. `tome_mod_unload`
  runs right away.
- If a handler crashes, Tome abandons it, logs where, and disables the mod
  and the mods that depend on it. A REPLACE handler that crashed before
  calling `hook_call_next` is skipped.

## C++ and Rust

In C++, `Mod::call` takes a lambda for the handler and its `user` pointer
(`sdk/examples/hello-cpp/hello_cpp.cpp`):

```cpp
tome_result hooked = mod.call(&tome_api::hook, "CTextFrame::SetText", TOME_HOOK_AFTER, 0,
                              [mod](tome_hook_call* call) {
                                  if (set_text_calls++ != 0) return;
                                  // const char* text, after `this`.
                                  auto text = reinterpret_cast<const char*>(call->args[1]);
                                  mod.log(TOME_LOG_INFO, "first CTextFrame::SetText after enable: \"%s\"",
                                          text ? text : "");
                              });
```

The lambda is kept until the mod is disabled. Hooks run on other threads,
so keep its state thread-safe. A lambda can't be unhooked by itself, since
its `user` pointer is internal; to unhook one handler early, pass a plain
`tome_hook_fn` and your own `user` pointer to `call` instead.

In Rust, handlers are plain `fn(&mut HookCall)` (no closures, since they
run on other threads), and `HookCall` has typed accessors: `arg`,
`set_arg`, `arg_f32`, `arg_f64`, `arg_u64`, `arg_str`, `result`,
`set_result`, `result_f64`, `skip_original`, `call_next`
(`sdk/rust/tome/src/hooks.rs`). From `sdk/rust/examples/hello-rs/src/lib.rs`:

```rust
static SET_TEXT_CALLS: AtomicU32 = AtomicU32::new(0);

fn after_set_text(call: &mut tome::HookCall) {
    if SET_TEXT_CALLS.fetch_add(1, Ordering::Relaxed) == 0 {
        // const char* text, after `this`.
        let text = unsafe { call.arg_str(1) }.unwrap_or_default().into_owned();
        tome::info!("first CTextFrame::SetText after enable: {text:?}");
    }
}

if let Err(e) = tome.hook("CTextFrame::SetText", Phase::AFTER, 0, after_set_text) {
    tome::warn!("couldn't hook CTextFrame::SetText: {e}");
}
```

`Tome::unhook(name, phase, f)` removes it. The logging macros work on any
thread.

## Supporting several game versions

Tome runs on 1.21b to 1.27b, and each has a mapping. A mod that uses only
names from Tome's mappings works on every build where those names are
mapped:

- **`"game"`** in `tome.mod.json` says which builds the mod is for, e.g.
  `"1.27b"` or `">=1.22a <1.28"` ([version ranges](../tome-mod-json.md)).
- **`"requires"`** lists the names the mod can't do without, so Tome
  refuses it on a build that lacks one, with a reason.
- **Optional names:** for a feature the mod can do without, call
  `resolve` (or check `hook`'s result) and turn the feature off when the
  name is missing.
- **Your own names** need a mapping file per build you support. Builds
  without one map nothing for your mod.
- **Different DLLs per build:** `"entry"` can be a map from game ranges to
  DLLs; the first matching range wins.
- **At run time,** `api->game_info()->build_name` is the running build
  (`"1.27b"`) and `file_version` its four-part version.

Struct layouts differ between builds too. Read fields through `offset`
symbols, never with numbers in your code.

## Safety advice

- Prefer events, natives and properties. A hook depends on the game's
  internals and is the easiest way to crash the game.
- List every name you hook in `"requires"`.
- Check `ret N` and the argument sizes before you write a `sig`. Test the
  hook in the game on each build you claim in `"game"`.
- Keep handlers short. Some functions run thousands of times a second.
- Filter early: a handler sees every call of the function, not only the
  ones you care about (`hook-a` and `hook-b` check for their own probe
  string first).
- Don't keep `tome_hook_call*` or `args` after the handler returns.
- Handlers on other threads must not touch game state or call API
  functions that need the main thread.
- A hook that changes the game's simulation desyncs a multiplayer game
  unless every player runs it. Tome doesn't check what hooks do: such a
  mod must be `"sync": "required"` ([Multiplayer and sync](multiplayer.md)).
- Test with the fake game too: hooks install there, but the game's
  functions never run ([Testing mods](../testing.md)).
