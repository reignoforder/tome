# JASS natives

A mod can add JASS natives: functions a map's script calls like the game's
own `CreateUnit` or `DisplayTextToPlayer`, whose code is in the mod. This is
how maps use a mod's features. A native takes and returns the usual JASS
types: `integer`, `real`, `boolean`, `string`, `code` and handles.

A native has two halves:

1. its **declaration**, in the mod's `tome.mod.json`. Tome binds every
   declared native into the engine whenever a map loads;
2. its **code**, attached with `register_native` in `tome_mod_enable`.

## Declaring natives

List them in `"natives"`, written exactly as a map's script declares them:

```json
"natives": [
  "native HelloLog takes integer value returns nothing",
  "native HelloDouble takes real value returns real",
  "native HelloGreet takes string name returns string",
  "native HelloCall takes code callback returns boolean"
]
```

- **Types:** `integer`, `real`, `boolean`, `string` and `code` are what
  they are in JASS. Any other type name is a handle type (`unit`, `player`,
  `trigger`, ...). `nothing` is for no parameters or no result. A leading
  `constant` is accepted.
- **Every installed mod's natives are declared**, enabled or not, at every
  map load, as long as the mod is for this game build and edition. Safe mode
  declares them too. So a map that uses a mod's natives still loads when the
  player has turned the mod off; the natives return 0 then (below).
- **Names are unique.** If two mods declare the same native, or a mod
  declares one of Tome's built-ins, the second declaration is an error: that
  mod doesn't load, and its Details page in the Mods menu says
  `native <name> is already declared by "<id>"`. Prefix your natives with
  something of your own (`HpBarsSetColor`, not `SetColor`).
- **Changing a declaration** while the game runs (a new `tome.mod.json`)
  takes effect at the next map load. A map that is already running keeps
  calling the native with the old signature until then.

## register_native

```c
tome_result (TOME_CALL *register_native)(tome_mod* mod, const char* name, void* fn);
```

**API version 1. Any thread; call it from `tome_mod_enable`.**

Attaches `fn` as the code of the declared native `name`. `fn` must have the
engine's calling convention and one parameter per JASS parameter (next
section).

| Result | When |
|--------|------|
| `TOME_OK` | Attached. |
| `TOME_ERR_INVALID_ARGUMENT` | `mod`, `name` or `fn` is `NULL`. |
| `TOME_ERR_NOT_DECLARED` | `name` isn't in this mod's `"natives"`. |
| `TOME_ERR_NOT_OWNER` | Another mod (or Tome) declared `name`. |

Registering the same native again replaces its code. When the mod is
disabled (by the player, or because it crashed), Tome detaches the code, and
the native returns 0 until `tome_mod_enable` registers it again. For the
map that's `0`, `0.0`, `false`, a null string or a null handle, so maps keep
running.

## The native ABI

The engine calls a native as a `__cdecl` function with one 32-bit argument
per JASS parameter, and takes the result from `eax`. `tome.h` has a type for
each:

| JASS type | Parameter | Result |
|-----------|-----------|--------|
| `integer` | `tome_jass_integer` (`int32_t`) | `int32_t` |
| `boolean` | `tome_jass_boolean` (`int32_t`, 0 or 1) | `int32_t`, 0 or 1 |
| `real` | `tome_jass_real_arg` (`const float*`: a **pointer** to the value) | `tome_jass_real_ret` (`uint32_t`: the float's bits, from `tome_jass_real_bits`) |
| handle types | `tome_jass_handle` (`uint32_t`, the handle id) | `uint32_t` handle id |
| `string` | `tome_jass_string` (the engine's string object; read it with `jass_string`) | `tome_jass_string_ret` (`uint32_t`, made with `jass_string_create`) |
| `code` | `tome_jass_code` (`uint32_t`; run it with `jass_code_call`) | not supported |
| `nothing` | | return `0` |

Two things catch people out:

- A `real` **argument** is a pointer to the float, not the float. Read it
  with `*value`.
- A `real` **result** is the float's bits in an integer register. Return
  `tome_jass_real_bits(x)`. Returning a `float` from a C function puts it on
  the x87 stack, where the engine doesn't look.

The functions don't need `TOME_CALL` written out if your compiler's default
is `__cdecl` (MinGW's and MSVC's are), but it does no harm.

```c
/* native HelloLog takes integer value returns nothing */
static int32_t hello_log(tome_jass_integer value) {
    tome_logf(api, self, TOME_LOG_INFO, "HelloLog(%d) called from JASS", (int)value);
    return 0;
}

/* native HelloDouble takes real value returns real */
static tome_jass_real_ret hello_double(tome_jass_real_arg value) {
    return tome_jass_real_bits(*value * 2.0f);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->register_native(mod, "HelloLog", (void*)hello_log);
    api->register_native(mod, "HelloDouble", (void*)hello_double);
}
```

A native has no `tome_mod*` parameter. Keep the one `tome_mod_load` gave you
in a static variable if the native needs it (`self` above).

**Thread and crashes.** Natives run on the game's main thread, while the map
script runs. Each call runs under Tome's crash guard: a native that faults
returns 0 to the map, and the mod is disabled.

## Strings

**API version 6** (`tome_has_jass_values`).

```c
const char* (TOME_CALL *jass_string)(tome_jass_string value);
tome_jass_string_ret (TOME_CALL *jass_string_create)(const char* text);
```

- **`jass_string`** returns the UTF-8 text of a `string` argument, or `NULL`
  for a null string. The text belongs to the game and may go away once the
  native returns: copy it to keep it. Any thread, while the native runs.
- **`jass_string_create`** makes the value a native returns for `text`
  (UTF-8; invalid sequences become U+FFFD), the way the game's own `I2S` and
  `SubString` make theirs. Use it only as your native's return value, from
  inside the native. Main thread, while a map script runs. It returns 0 (a
  null string) for `NULL`, off the main thread, or when no map is running.

```c
/* native HelloGreet takes string name returns string */
static tome_jass_string_ret hello_greet(tome_jass_string name) {
    char text[256];
    const char* who = api->jass_string(name);
    if (!who || !*who) who = "world";
    /* Letters, not bytes: JASS's StringLength would count "Ζεύς" as 8. */
    snprintf(text, sizeof(text), "Hello, %s! (%u letters)", who, (unsigned)tome_utf8_length(who));
    return api->jass_string_create(text);
}
```

## Code values

A `code` argument is a function of the map script (`function MyCallback` in
JASS). The mod can run it right away or keep it and run it later. **API
version 6.**

```c
tome_result (TOME_CALL *jass_code_call)(tome_jass_code code, int32_t* result);
tome_result (TOME_CALL *jass_code_execute)(tome_jass_code code);
```

- **`jass_code_call`** runs the function now, the way `TriggerEvaluate`
  runs a condition, and stores the boolean it returns in `*result` (0 for a
  function that returns nothing; `result` may be `NULL`). Like a condition,
  the function can't wait (`TriggerSleepAction`, `PolledWait`).
- **`jass_code_execute`** runs it the way `TriggerExecute` runs an action:
  on a JASS thread of its own, which may wait. It returns once the function
  finishes or first waits; the rest runs after the wait. There's no result.

Both work from inside a native, and later from event handlers, clicks, chat
commands and timers, as long as the same map is still running.

| Result | When |
|--------|------|
| `TOME_OK` | The function ran (or started, for `jass_code_execute`). |
| `TOME_ERR_INVALID_ARGUMENT` | `code` is 0, or the current map script never passed this value to a Tome native. |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |
| `TOME_ERR_UNAVAILABLE` | No map script is running. |
| `TOME_ERR_FAILED` | The game couldn't make the trigger. |

**Code values belong to one map.** A code value is an index into the map
script's table of functions, and that table starts over with every map. A
value kept from an earlier map would run a different function. So Tome only
accepts values that the *current* map script passed to a Tome native (any
mod's), and refuses the rest. Drop the values you keep when the game ends:

```c
static tome_jass_code game_start_callback; /* from HelloOnGameStart, for this game only */

/* native HelloOnGameStart takes code callback returns nothing */
static int32_t hello_on_game_start(tome_jass_code callback) {
    game_start_callback = callback; /* called from the GAME_START handler */
    return 0;
}

static void TOME_CALL on_game_event(tome_mod* mod, const tome_event_info* info, void* user) {
    if (info->event == TOME_EVENT_GAME_START && game_start_callback) {
        int32_t result = 0;
        api->jass_code_call(game_start_callback, &result);
    }
    if (info->event == TOME_EVENT_GAME_END) {
        game_start_callback = 0; /* the map's functions go away with the game */
    }
}
```

A native can't return `code`.

## Handles

A handle argument is the JASS handle id (`uint32_t`) of a unit, player,
trigger and so on. To work with the object behind it, turn it into the
game's object with `object_of` (API version 16) and use the game object
functions. See [Game objects](objects.md).

You can return a handle id from a native declared to return a handle type.
Return only ids the map gave you or got from the game. A made-up id typed as
a `unit` is what memory-hacking maps use, and the engine can't tell it from
a real one.

## How maps use a mod's natives

A map's script (`war3map.j`) declares the natives it calls, with the same
line as the mod's `tome.mod.json`, before its `globals` block:

```jass
native HelloLog takes integer value returns nothing
native HelloDouble takes real value returns real

function main takes nothing returns nothing
    // ...
    call HelloLog(42)
endfunction
```

The World Editor has no place for native declarations: add them to the
map's `war3map.j` with an MPQ tool. Tome's own end-to-end test does this
(`tests/e2e/patch_map_script.py`, and the developer tool `tome-mpq`, in
Tome's repository).

**A map that declares a native the engine doesn't know doesn't load.**
Without Tome, or without the mod installed, the game has no such native.
So a map that uses a mod's natives needs Tome and that mod (enabled or not)
on every player's computer. In multiplayer, give the mod `"sync":
"required"` so the lobby checks that every player has it
([Multiplayer and sync](multiplayer.md)).

**Telling whether the mod is on.** A disabled mod's natives return 0. Give
the map a native that returns something nonzero while the mod runs, and
check it:

```jass
// HelloDouble returns 0.0 while the hello mod is disabled.
if HelloDouble(1.0) == 0.0 then
    // the mod is off: do without it
endif
```

**Feature detection.** Tome's built-in `TomeIsLoaded` returns `true`. Since
a map that declares it only loads where Tome is installed, it can't tell a
map that Tome is missing; it confirms that the native call path works.
There are no natives yet that ask whether a given mod is installed or which
version it is.

## Built-in natives

Tome declares these on every install. Maps declare them like any other
native.

| Native | What it does |
|--------|--------------|
| `native TomeIsLoaded takes nothing returns boolean` | Returns `true`. |
| `native TomeLogInteger takes integer value returns nothing` | Writes `[map] TomeLogInteger(<value>)` to `tome/tome.log`. |
| `native TomeLogString takes string value returns nothing` | Writes `[map] TomeLogString("<text>")` (or `(null)`). |

A map's log lines are untrusted: each map load logs at most 1000 of them
(then one line saying the rest aren't), each string is cut to 1000 bytes,
and control characters become `?`, so a map can't fake a line of Tome's.

### Frame natives

1.31 added natives that create and change UI frames from JASS
(`BlzCreateFrame` and others). Tome provides six of them on the game
versions it supports, with 1.31's names and parameters, except that a frame
is an `integer` id instead of a `framehandle` (the older games have no such
type).

| Native | What it does |
|--------|--------------|
| `native BlzGetFrameByName takes string name, integer createContext returns integer` | The frame registered under that name and create context, as an id; 0 if there's none. |
| `native BlzCreateFrame takes string name, integer owner, integer priority, integer createContext returns integer` | Creates a frame from an FDF definition as a child of the frame `owner`; 0 if the definition doesn't exist, `owner` isn't a frame, or a frame with that name and context exists already. |
| `native BlzFrameSetPoint takes integer frame, integer point, integer relative, integer relativePoint, real x, real y returns nothing` | Anchors a point of the frame to a point of `relative` (points numbered like `FRAMEPOINT_*`: 0 top left to 8 bottom right). |
| `native BlzFrameSetText takes integer frame, string text returns nothing` | Sets a text frame's text. |
| `native BlzFrameSetVisible takes integer frame, boolean visible returns nothing` | Shows or hides the frame (showing also shows its children). |
| `native BlzLoadTOCFile takes string TOCFile returns boolean` | Loads a TOC file of FDF files from the game's archives. Refuses a path, or a TOC listing a path, outside the game's data folder. |

Every use checks that the game still finds the frame under its name and
context, so a stale or made-up id does nothing. Frames a map creates have
the same limits as a mod's ([Frames and popups](ui.md)): a name and context
can be created once, and frames can't be destroyed.

```jass
if BlzLoadTOCFile("UI\\FrameDef\\MyMap.toc") then
    set f = BlzCreateFrame("MyMapPanel", BlzGetFrameByName("CinematicScenePanel", 0), 0, 0)
    call BlzFrameSetPoint(f, 4, BlzGetFrameByName("CinematicScenePanel", 0), 4, 0.0, 0.0)
    call BlzFrameSetText(BlzGetFrameByName("MyMapPanelText", 0), "Hello")
endif
```

## Calling natives from a mod

The other direction, a mod running a native (the game's, Tome's or another
mod's) by name, is `jass_call` (API version 16):

```c
tome_jass_value args[] = {tome_jass_handle_value(handle), tome_jass_real(270.0f)};
api->jass_call(mod, "SetUnitFacing", args, 2, NULL);
```

It's described with the game objects, because the same rules apply: checked
handles, and in a multiplayer game only for `"sync": "required"` mods. See
[Game objects](objects.md).

## C++, Rust and WebAssembly

**C++.** Write the native as a plain function and register
`tome::native<f>`, which adds the calling convention and turns an exception
that leaves the native into a crash Tome reports:

```cpp
/* native HelloCppGreet takes string name returns string */
tome_jass_string_ret hello_greet(tome_jass_string name) {
    tome::Mod mod = tome::mod();
    const char* who = mod.call(&tome_api::jass_string, name);
    if (!who || !*who) who = "world";
    std::string text = std::string("Hello from C++, ") + who + "!";
    return mod.call(&tome_api::jass_string_create, text);
}

void enable(tome::Mod mod) {
    mod.call(&tome_api::register_native, "HelloCppGreet", tome::native<hello_greet>);
}
```

`tome::mod()` gives the mod's handle anywhere once it's loaded, natives
included.

**Rust.** The `tome::native!` macro takes typed parameters (`Integer`,
`Boolean`, `Real`, `JString`, `Code`, `Handle`) and results (`Integer`,
`Boolean`, `RealRet`, `StringRet`, `Handle`), and catches panics:

```rust
tome::native! {
    /// native HelloRsDouble takes real value returns real
    fn hello_double(value: Real) -> RealRet {
        (value.get() * 2.0).into()
    }

    /// native HelloRsGreet takes string name returns string
    fn hello_greet(name: JString) -> StringRet {
        let name = name.get().filter(|n| !n.is_empty()).unwrap_or("world".into());
        StringRet::new(&format!("Hello from Rust, {name}!"))
    }

    /// native HelloRsCall takes code callback returns boolean
    fn hello_call(callback: Code) -> tome::Boolean {
        callback.call().unwrap_or(false).into()
    }
}

fn enable(tome: Tome) {
    let _ = tome.register_native("HelloRsDouble", hello_double);
    let _ = tome.register_native("HelloRsGreet", hello_greet);
    let _ = tome.register_native("HelloRsCall", hello_call);
}
```

`Code::call()` is `jass_code_call`, `Code::execute()` is
`jass_code_execute`.

**WebAssembly.** A Wasm native gets its arguments as an array of words,
already converted: integers, booleans, handle ids and code values as they
are, reals as float bits (`tome_real`), strings as pointers to
NUL-terminated copies (`tome_string`, `NULL` for null). It returns one word:
a real's bits (`tome_real_bits`), or for a string a pointer to text in the
module's memory (`tome_string_result`), which Tome turns into a JASS string
itself. A handle result must be 0 or one of that call's own arguments of the
same type; anything else becomes null. Natives returning `code` can't be
registered.

```c
static uint32_t native_half(const uint32_t* args, void* user) {
    return tome_real_bits(tome_real(args[0]) / 2.0f);
}

void tome_mod_enable(void) {
    tome_register_native("HelloWasmHalf", native_half, 0);
}
```

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `register_native` | 1 | Attaches the code of a native declared in `tome.mod.json` |
| `jass_string` | 6 | The text of a `string` argument |
| `jass_string_create` | 6 | Makes a `string` result |
| `jass_code_call` | 6 | Runs a `code` value as a condition, with its boolean result |
| `jass_code_execute` | 6 | Runs a `code` value as an action, which may wait |
| `jass_call` | 16 | Runs any native by name ([Game objects](objects.md)) |
