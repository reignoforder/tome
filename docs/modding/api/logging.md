# Logging and performance

Tome writes one log, `tome/tome.log` in the game folder. A mod's lines go
there too, tagged with its id, next to Tome's own lines about the mod:
loading, enabling, errors in its `tome.mod.json`, refused calls, crashes.
When something goes wrong, read it first.

This chapter covers writing to the log, what Tome logs when a mod crashes,
and how Tome measures the time each mod takes.

## log

```c
void (TOME_CALL *log)(tome_mod* mod, tome_log_level level, const char* message);
```

**API version 1. Any thread.**

Writes one line to `tome.log`, tagged with the mod's id. `level` is one of:

| Level | Use it for |
|-------|------------|
| `TOME_LOG_DEBUG` | Detail only useful while developing |
| `TOME_LOG_INFO` | What the mod did: loaded, enabled, a command run |
| `TOME_LOG_WARN` | Something unexpected the mod worked around |
| `TOME_LOG_ERROR` | Something failed |

`message` is UTF-8. A `NULL` message logs `(null)`.

`tome.h` also has `tome_logf`, which formats on the mod's side like
`printf` (up to 1023 bytes) and then calls `log`:

```c
tome_logf(api, mod, TOME_LOG_INFO, "loaded (Tome %s, Warcraft III %s)", api->tome_version,
          api->game_info()->build_name);
```

Define `TOME_NO_LOGF` before including `tome.h` to leave it out (it pulls in
`<stdio.h>`).

### What a line looks like

```text
[12:34:56.789] [ 1234] [INFO ] [hello] loaded (Tome 0.1.0, Warcraft III 1.27b)
[12:34:56.801] [ 1234] [INFO ] [hello] enabled (1 time this session)
[12:35:10.112] [ 1234] [WARN ] [hello] couldn't hook CTextFrame::SetText (4)
```

The local time, the thread id, the level, `[<mod id>]` and the message. The
thread id tells the main thread's lines from others' (the bootstrap thread
at startup, hooks on other threads, your own threads).

- Every line goes to the file at once, so the lines before a crash are
  there. That also makes each line cost a file write: see
  [Hot events](#hot-events).
- Each line is a line: a message is cut at about 2 KB.
- Debug lines are written like the others; there's no level filter.
- `tome.log` stops taking info and debug lines at 32 MiB, and all lines at
  33 MiB, with a notice the first time.
- Lines from a map's script (`TomeLogInteger`, `TomeLogString`) are tagged
  `[map]` and limited ([JASS natives](natives.md#built-in-natives)).

### Reading the log in the game

In a game, the player can type `/tome logs` in the chat: the last 10 lines
of `tome.log`, with the levels colored. `/tome logs warn` shows only
warnings and errors, `/tome logs error` only errors, and a number (up to
30) asks for more lines: `/tome logs warn 20`.

### C++, Rust and WebAssembly

```cpp
mod.log(TOME_LOG_INFO, "first CTextFrame::SetText after enable: \"%s\"", text);  // printf-style
```

```rust
tome::info!("loaded (Tome {})", tome.version());
tome::warn!("couldn't hook CTextFrame::SetText: {e}");
// also tome::debug!, tome::error!, and tome::log(Level, &str)
```

In Rust the macros work anywhere once the mod is loaded, natives and threads
included, and do nothing before.

```c
tome_log(TOME_LOG_INFO, "100 ticks");  /* WebAssembly */
```

## Crashes

Every call Tome makes into a mod runs under a guard: the four lifecycle
functions, natives, hook handlers, event, UI, click, command, keybind,
popup and timer callbacks. If the mod faults there (an access violation, a
division by zero, a stack overflow, an uncaught C++ exception), Tome:

1. abandons the call: a native returns 0, a chat command's line still isn't
   sent, a hook chain goes on without the handler;
2. logs where it happened;
3. stops calling the mod, and disables it, together with the mods that
   depend on it. `tome_mod_disable` and `tome_mod_unload` still run, so the
   mod can undo what Tome can't;
4. keeps the game running.

The log line names the mod, the call and the place:

```text
[ERROR] crash crashed in native CrashNative: access violation writing 0x00000000 at crash.3.dll+0x14a2; Tome stopped the call and disables the mod
[ERROR]   called from (likely): crash.3.dll+0x1510 <- game.dll+0x...
```

- `crash.3.dll` is the copy of the mod's DLL that Tome loaded: Tome loads a
  copy (`<id>.<n>.dll`, laid out like the original) so the original can be
  replaced while the game runs.
- `+0x14a2` is the offset from where that DLL was loaded. Add your DLL's
  image base to it and look the address up in your build with debug
  information (`addr2line -e mymod.dll <address>`, or your debugger's
  equivalent).
- "called from (likely)" lists up to 8 return addresses found on the
  stack: the functions that led to the crash, as far as Tome can tell.
- For a failure the mod raised itself (`TOME_EXCEPTION_MOD_FAILED`, below)
  there's no "at": the exception is raised inside Windows, and the "called
  from" line has the mod's address.

The mod's status in the Mods menu then says `error: crashed in ...`. It
stays off until its DLL changes (a new build loads at once), or the player
turns it off and on again.

**Failing on purpose.** A mod that catches its own failure (a Rust panic, a
C++ exception) and logs why can hand it to Tome the same way:

```c
RaiseException(TOME_EXCEPTION_MOD_FAILED, EXCEPTION_NONCONTINUABLE, 0, NULL);
```

from inside the callback Tome called. The C++ helpers (`tome.hpp`) and the
Rust crate do this for exceptions and panics that leave a callback: they log
`uncaught exception: <what>` (or the panic's message and place) and raise
it.

**Threads a mod starts itself** aren't guarded: a crash there ends the game.
For a fault outside the guarded calls (a mod's own thread, the game's own
code), Tome writes a **crash report** before the game's own error handling
runs: `tome/crashes/crash-<date>-<time>.txt` and a `.dmp` minidump (the five
newest are kept). Its summary line names the module and, when the module is
a mod's DLL, the mod:

```text
access violation writing 0x00000000 at crash.1.dll+0x1420 (mod crash)
```

The report also has the registers, likely callers, the mods that were
running (with whose DLL is whose), and the last 80 lines of `tome.log`.
Errors that end the process without an exception (`__fastfail`, `/GS`
failures, the heap's corruption check) bypass both the guard and the
report. A WebAssembly mod can't crash the game: a trap disables the mod.

## How much time a mod takes

Tome times every call it makes into a mod: lifecycle functions, natives,
hooks, events, commands, UI callbacks, timers, checksums. Each mod is
charged its own time only:

- A call into another mod made from yours (a `publish` reaching its
  subscribers, the next handler in a hook chain) counts for that mod.
- The game's own function, when your hook's REPLACE handler hands on to it,
  counts for no one. A game function your mod calls itself counts for your
  mod.
- `tome_mod_load`, enable, disable and unload count in the totals and in
  "starting and stopping", not per frame: a slow load isn't a slow frame.

Tome adds the times up per frame over the last 128 frames (about 2 s at 60
frames a second), and keeps the number of calls, the total time and the
slowest call since the DLL was loaded.

**Where to see it:**

- **The mod's Details page** in the Mods menu has a "Time:" line: the
  average and the most per frame over the last 128 frames, the slowest call
  and what it was, and the time spent starting and stopping. It's yellow
  when the average is over 4 ms a frame.
- **`/tome perf`** in the game's chat lists the 8 busiest running mods:
  `hello: 0.42 ms a frame, 3.10 ms at most; slowest call: event handler
  (tick), 3.05 ms`.
- **`tome.log`**: a mod that averages more than 4 ms a frame over a full
  window is named once, as a warning:

```text
[WARN ] hello takes 5.12 ms a frame on average (9.80 ms at most) over the last 128 frames; slowest call: event handler (tick), 9.80 ms. The mod menu's Details page and /tome perf show its times
```

A frame at 60 frames a second is 16.7 ms for everything: the game, Tome and
every mod. A mod over 4 ms a frame is a noticeable share of it.

The measurement itself costs two clock reads and a lock per call.

## Hot events

Some callbacks run very often. Their cost adds up per frame, and in
multiplayer, a slow simulation step slows every player's game.

| Callback | How often |
|----------|-----------|
| `TOME_EVENT_TICK` | every frame drawn, everywhere (60 or more a second) |
| `TOME_EVENT_GAME_TICK` | every simulation step: 200 a second at normal speed, more at higher speeds |
| `TOME_EVENT_UNIT_DAMAGED`, `UNIT_ATTACKED` | every hit and every attack, in every fight on the map |
| `TOME_EVENT_UNIT_ORDER` | every order, including the AI's and creeps' |
| `TOME_EVENT_UNIT_CREATED` | every unit the map places while loading |
| Hooks on frequent game functions or imports (`Import.GetTickCount`) | many times a frame, possibly on several threads |

Advice:

- **Register only what you use.** Tome skips work for events nobody listens
  to: it doesn't run its tick dispatch, build `tome_unit`s, or poll player
  resources without a handler. Registering a handler that returns at once
  still costs every call.
- **Return early.** Check `info->event`, the unit's owner or type first, and
  leave before doing anything expensive.
- **Don't log per call.** Each log line is a file write. Count, and log a
  summary, or log the first few (the `hello` example logs the 100th tick,
  its first 20 orders per game, and its first 20 damage events).
- **No file I/O or blocking** in these callbacks. Read files at load or
  enable, write them at game end or on save.
- **Use a timer** (`timer_start`, API version 19) for work that should run
  every second or so, instead of counting ticks. Game timers fire in the
  same step on every computer ([Multiplayer and sync](multiplayer.md)).
- **Cache what doesn't change per call.** A setting read takes a lock and
  copies; read it in `on_setting_changed` and keep the value if a tick
  handler needs it.
- **Allocate little.** Reuse buffers.
- **Check `/tome perf`** in a busy game (a big fight, many units) while you
  develop, not only on an empty map.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `log` | 1 | Writes a line to `tome.log`, tagged with the mod's id |
| `tome_logf` (helper) | 1 | `printf`-style `log` |
