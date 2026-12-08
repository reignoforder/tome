# The mod lifecycle

This page explains when Tome calls a mod, on which thread, and what it
does around those calls: approval, dependencies, hot reload, crashes and
safe mode. It applies to native mods; WebAssembly mods follow the same
lifecycle ([WebAssembly mods](wasm.md)).

## The four functions

| Function | Required | Runs | Do there |
|----------|----------|------|----------|
| `tome_mod_load(const tome_api*, tome_mod*)` | yes | Once, after the DLL is loaded | Keep the API table; check the API version; set up what lives as long as the DLL. Return 0, or nonzero to fail. |
| `tome_mod_enable(tome_mod*)` | no | Each time the mod is turned on | Register everything: natives, events, commands, UI callbacks, hooks, keybinds, timers. |
| `tome_mod_disable(tome_mod*)` | no | Each time the mod is turned off | Undo what Tome can't: units the mod created, values it changed in the game. |
| `tome_mod_unload(tome_mod*)` | no | Once, before the DLL is unloaded | Free memory. |

A session can run `enable` and `disable` many times: each time the player
turns the mod off and on, and around every reload. Write `enable` so it
works the second time too. The `hello` example counts its enables to show
this:

```c
TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    int32_t i;
    ++times_enabled;
    api->register_native(mod, "HelloLog", (void*)hello_log);
    /* ... */
    tome_logf(api, mod, TOME_LOG_INFO, "enabled (%d time%s this session)", times_enabled,
              times_enabled == 1 ? "" : "s");
}

TOME_EXPORT void TOME_CALL tome_mod_disable(tome_mod* mod) {
    /* Tome detaches the natives, the callbacks and the command itself and
     * hides the buttons; the natives return 0 until re-enabled. */
    api->log(mod, TOME_LOG_INFO, "disabled");
}
```

When the game exits normally, Tome disables every running mod (the mods
that depend on others first), then calls `tome_mod_unload` on every loaded
mod. It doesn't free the DLLs then, since the game keeps tearing itself
down afterwards. A killed or crashed game calls neither.

## What Tome takes back on disable

Every registration a mod makes through the API records how to undo it.
Right after `tome_mod_disable` returns, Tome undoes them in reverse order:

- **Natives** stay bound in the game, because maps declared them, but
  return 0 (null, false, 0.0) until the mod is enabled again. Maps that use
  them keep running.
- **Callbacks** for events, screens (`on_ui`), clicks, chat commands,
  settings changes and keybinds are removed. A click on a disabled mod's
  button does nothing.
- **Hooks** are removed.
- **Timers** are stopped.
- **Services** are withdrawn and **subscriptions** end.
- **Frames** the mod created are hidden, not destroyed: their screen owns
  them. A name and context can only be created once per screen, so when
  the mod is enabled again on the same screen, get its frame back with
  `frame_get` and show it, instead of creating it again
  ([Frames and popups](api/ui.md)).

What Tome doesn't take back: changes the mod made to the game through
`set_property`, `jass_call` or its own memory writes, units and items it
created, files it wrote. That's what `tome_mod_disable` is for. The mod's
settings and its `config_dir` stay as they are.

An event handler registered while a game runs (the mod was enabled
mid-game) gets `TOME_EVENT_GAME_START` once for that game, on the main
thread, after `tome_mod_enable` returns. So a mod turned on in a game sees
the game start like one that was on from the beginning.

## Threads

Tome calls mods on the game's main thread, one call at a time: natives,
events, UI and click callbacks, chat commands, and the lifecycle after
startup. Hooks are the exception: they run on whatever thread calls the
hooked function. The game isn't thread-safe, so change it only from those
calls.

### The first load and enable run on another thread

At startup, Tome loads and enables the mods on a thread of its own, the
bootstrap thread, before the game's main loop runs. That thread ends once
the game runs. After that, everything runs on the main thread. This has
three consequences.

**Don't keep callbacks or their state in thread-local storage.** A
thread's storage is freed when the thread ends, so anything your first
`enable` puts there is gone while Tome still calls the callbacks that use
it. This caused an intermittent crash in Tome's own Rust example: the
`tome` crate kept its closures in thread-local storage. It now keeps them
in process-wide statics (`sdk/rust/tome/src/rt.rs`), and so do the C++
helpers. Use globals or heap memory for state, not `thread_local`,
`__thread` or `thread_local!`.

**Some functions work only on the main thread.** Each function in `tome.h`
says where it may be called. Functions marked "Main thread", such as the
frame functions (which fail with `TOME_ERR_WRONG_THREAD` elsewhere),
`subscribe`, `publish` and the service functions, don't work during the
first enable at startup. Call them from a callback instead. `on_ui` works
from any thread and runs its callback on the main thread as soon as the
screen exists, so create frames there. The `hello-wasm-rs` example
subscribes from its main menu callback for this reason. `register_native`
and the functions marked "Any thread", such as `on_event`,
`register_command`, `on_keybind` and `on_setting_changed`, work in every
`enable`.

**`list_mods` returns nothing** in `tome_mod_enable` at startup, because
Tome's first look at the installed mods hasn't finished. Wait for
`TOME_EVENT_MODS_CHANGED` (API version 20).

### Before the sound device opens

The first load and enable finish before the game opens its sound device:
Tome holds the game until then, for at most 10 seconds. Code that must run
before the sound device opens, such as choosing it, goes in
`tome_mod_load`. Keep both functions short: the game waits for them.

### Getting back to the main thread

Mods have no function to post work to the main thread. If a thread of your
own needs to change the game, start a real-time timer from it:
`timer_start` with `TOME_CLOCK_REAL` may be called from any thread, and its
callback runs on the main thread (API version 19). Otherwise use an event
the main thread raises, such as `TOME_EVENT_TICK`. Threads a mod starts
itself aren't guarded against crashes ([below](#crashes)).

### The mod manager's lock

Tome runs `tome_mod_load` and `tome_mod_enable` while it holds the lock of
its mod manager. The API functions a mod may call there are made for that:
settings have a lock of their own, and so does the mod list. Don't make
`load` or `enable` wait for another thread of yours that calls into Tome:
it may need that lock.

## When Tome loads and enables a mod

Tome looks at `tome/mods/` at startup and again whenever something there
changes: a file in a mod's folder, a `.tome`, a toggle in the Mods menu, a
`/tome` command. Each look (a refresh):

1. finds the mods and declares their natives;
2. reads `tome/state.json` (which mods the player turned on, and what they
   allowed) and resolves dependencies;
3. stops mods that should no longer run, with the mods that depend on
   them, in reverse enable order, and unloads changed or removed DLLs;
4. loads and enables the mods that should run, in load order;
5. remembers load failures per DLL, so a DLL that failed to load isn't
   retried until it changes.

A mod runs when the player wants it on, it's allowed, it fits the game
build, edition and Tome version, everything in its `"requires"` is mapped,
and its `"depends"` are met. Otherwise the Mods menu shows why, and so does
`tome.log`.

### Approval and state.json

A new mod with code doesn't run until the player turns it on once in the
Mods menu (or with `/tome enable <id>`). Until then Tome doesn't even load
its DLL. `tome/state.json` records, for each mod, whether the player wants
it on and the hash of the files they allowed (with the signing key, for a
signed mod). New mods start wanted, but waiting for approval.

A folder mod never asks again in the folder it was allowed in, so you can
rebuild into it. A `.tome`, or the same id in another folder, runs only if
its files hash to what was allowed, or it's signed by the key the player
allowed before ([Packaging, signing and publishing](publishing.md#signing)).

For test setups, a developer build of Tome reads `TOME_DEBUG_APPROVE=<ids>`
(or `*`) and allows those mods without the menu
([Testing mods](testing.md#in-the-game)).

### Dependencies and load order

- `"depends"`: mods that must be installed and enabled, with a version
  range. They load and enable first. When one is disabled, the mods that
  depend on it are disabled first. Turning a mod off in the Mods menu also
  turns off the enabled mods that depend on it (unless another running mod
  provides what they need); turning it back on doesn't bring them back.
- `"provides"`: other ids this mod stands in for in other mods' `depends`.
- `"load": { "after": [...], "before": [...] }`: order among mods that
  don't depend on each other.
- `"breaks"`: can't run together; one of them stays off. `"conflicts"` and
  `"recommends"` are warnings only.

[tome.mod.json](tome-mod-json.md) has the details.

## Hot reload

When a running mod's DLL changes, Tome disables it, unloads it, loads the
new DLL and enables it again. The mods that depend on it are disabled
before and enabled after, too. `/tome reload [<id>]` does the same without
a change.

Tome never loads the DLL in `tome/mods/` itself. It copies it to
`tome/cache/` first (a shadow copy, named `<id>.<n>.dll`) and loads the
copy, so the original isn't locked and a build can overwrite it while the
game runs. Each reload loads a new copy, so the DLL's globals start fresh:
keep what must survive a reload in the mod's settings or in files in its
`config_dir`.

Asset changes follow the mod's `"reload"` setting instead
([Asset and script mods](assets.md#when-changes-apply-reload)).

During a multiplayer game (or a replay), Tome locks the running `"sync":
"required"` mods and what they depend on: toggles, reloads and changed
files don't stop or reload them until the game ends. Mods that would need
to start meanwhile wait.

## Crashes

Every call Tome makes into a mod runs under a guard: the four lifecycle
functions, natives, hook handlers, and event, UI, click and command
callbacks. If the mod faults there (an access violation, a division by
zero, a stack overflow, an uncaught C++ exception), Tome:

1. abandons the call. A native returns 0. A `REPLACE` hook handler that
   hadn't called `hook_call_next` is skipped and the next handler or the
   game's function runs. A crashed chat command still counts as handled;
2. logs where it happened:
   `<mod> crashed in <what> <detail>: <exception> at <module>+0x<offset>`,
   then the likely callers;
3. stops calling the mod, and disables it with the mods that depend on it.
   `tome_mod_disable` and `tome_mod_unload` still run, so the mod can undo
   what Tome can't. The DLL stays loaded for the rest of the session, since
   a thread or a pointer may still lead into it.

The game keeps running. The mod's status shows the crash in the Mods menu,
and it stays off until its DLL changes (a rebuild reloads it) or the
player turns it off and on again.

A crashed call skips the rest of whatever ran inside it: memory those
frames owned leaks, and a lock one of them held stays held.

The C++ helpers and the Rust crate turn an exception or a panic into the
same kind of crash. A mod in another language that catches its own failure
can hand it to Tome's guard too, from the callback Tome called:

```c
RaiseException(TOME_EXCEPTION_MOD_FAILED, EXCEPTION_NONCONTINUABLE, 0, NULL);
```

Not covered: threads a mod starts itself, faults in the game's own code
outside a mod call, and errors that end the process without an exception
(such as `__fastfail`). Those end the game. Tome writes a crash report in
`tome/crashes/` first, naming the module where it happened.

## Safe mode

Safe mode starts the game with every mod off: no DLL loads and no assets
mount. Maps still load, since mods' natives are still declared and return
0. It turns on with:

- `-tomesafe` on the game's command line;
- Shift held while the game starts;
- a `tome/safe` file;
- three starts in a row that didn't reach the main menu. Tome then offers
  to keep safe mode on.

In safe mode, mods turned on during the session run as usual, so you can
find a mod that breaks the game by turning them on one at a time.
`state.json` isn't changed by safe mode itself. The Mods menu's Tome page
turns safe mode on and off during a session. See
[Safe mode and crashes](../players/safe-mode.md).
