# Multiplayer and sync

Warcraft III multiplayer is lockstep: every player's computer simulates the
same game from the same inputs, and only the players' actions travel over
the network. A mod that changes the simulation on one computer and not on
the others makes the game go out of sync (desync), and the game then drops
players without saying why. Replays are played back the same way, so they
break too.

This page is what a mod maker needs for multiplayer: the `"sync"` field and
the lobby handshake, the rules that keep a game in sync, and the API for
messages between players, timers and desync checks. What players see is in
[Multiplayer](../../players/multiplayer.md).

| Function | API version | Thread |
|----------|-------------|--------|
| `net_send` | 18 | main |
| `on_net_message` | 18 | any (callbacks on the main thread) |
| `timer_start` | 19 | any for `TOME_CLOCK_REAL`; main for `TOME_CLOCK_GAME` |
| `timer_stop` | 19 | any |
| `on_checksum` | 19 | any (callback on the main thread) |
| `host_player` | 17 | main ([Game objects](objects.md#the-games-host-api-version-17)) |

Check for them with `tome_has_net_messages(api)` (18) and
`tome_has_timers(api)` (19).

## `"sync"`: client or required

Every mod's `tome.mod.json` says which kind it is:

```json
"sync": "required"
```

- **`"client"`**: only matters to this player. UI, visuals, sounds,
  information, quality of life. Each player can run it or not. It must not
  change the game's simulation.
- **`"required"`**: changes the simulation (units, resources, natives a
  map calls, gameplay hooks). Every player in a multiplayer game needs the
  same version, and Tome checks that in the lobby.

The difference also shows in the API. In a multiplayer game or a replay,
only a required mod may:

- change game objects (`set_property`, `set_keyed_property`) and run
  natives (`jass_call`): [Game objects](objects.md#multiplayer);
- send messages between players (`net_send`);
- have desync checks (`on_checksum` is called only for required mods).

Tome doesn't check what hooks do. A mod that hooks game functions to change
gameplay must be `"required"` too.

## The lobby handshake

A running required mod is known to the others as `id version #hash`. The
hash covers its `tome.mod.json`, its DLL and every asset file (names and
contents), plus its own mapping file for this build and those of the mods
it names in `"depends"` or in `"requires"`. Two players with the same
version but different files differ.

In the lobby (LAN and other games with a lobby):

- The host, if it has required mods, sends its set to each player who
  joins, as chat lines Tome hides from Tome players. Each Tome client
  answers with its own set. A host without required mods sends nothing.
- Each side writes a note into the lobby's chat, starting with "Tome:":
  "Your required mods match the host's (...)", or what differs: missing,
  extra, or a different version or hash.
- The host can't start the game while a player's set differs or hasn't
  arrived. Its lobby lists each player and what differs. Pressing Start a
  second time within 10 seconds starts anyway, with a warning in the lobby
  and the log.
- A client with required mods that hears nothing from the host within
  5 seconds is told the host may not run Tome, and sends its set to the
  host unasked.
- Players without Tome see the lines as chat text.

In the game, on its first step, each player with required mods sends its
set once more as game actions, which every player and the replay receive.
After 2 seconds of game time every human player is compared with the local
set; a player who sent nothing counts as having none. Differences are shown
in the game's message area: "The players' required mods differ; the game
may desync."

### Built-in patches count too

Some of Tome's built-in patches change what map scripts do:
memhack-guard, execute-func-guard, global-string-guard, jass-token-guard
and path-sanitizer. A player who turned one off differs from players who
didn't, so each one that isn't in force joins the set like a required mod
(`patch:<name> off #0`). A patch that isn't for the game's version
(memhack-guard before 1.24a: the bug isn't in those builds) counts as in
force. When only patches differ, the lobby says so in
yellow: such a game only desyncs on maps that use what those patches
close. The host can start anyway, as for mods.

### The game lock

A game with more than one person playing, or a replay, locks the required
mods until it ends. They keep running as they were when the game started:

- turning them off, `/tome reload`, a changed DLL or `tome.mod.json`, or
  a removed folder takes effect after the game;
- required mods that weren't running wait (state `TOME_MOD_WAITING` in
  [`list_mods`](other-mods.md#listing-installed-mods)), and so do mods a
  locked mod depends on that weren't running;
- only a crash stops a locked mod, which may desync the game.

Single player games, alone or against computers, aren't locked.

## Rules for staying in sync

Every computer must compute the same game. A required mod that changes the
game must do it the same way, at the same point of the game, on every
computer.

1. **Change the game only from synced points.** These happen at the same
   point of the game on every computer: `TOME_EVENT_GAME_TICK`, unit and
   item events, `TOME_EVENT_GAME_START`, `TOME_EVENT_CHAT`, game timers
   (`TOME_CLOCK_GAME`), and messages from `net_send`. JASS natives the map
   calls run at synced points too.
2. **Never from local ones.** These happen on one computer only, or at a
   different moment on each: the selection, keybinds, clicks, popups, chat
   commands (the typed line isn't sent to anyone), `TOME_EVENT_TICK`, real
   time timers, settings changes. To act on one in gameplay, send a
   message with `net_send` and act when it arrives, on every computer.
3. **No real time.** Not `TOME_EVENT_TICK`'s `delta`, not
   `TOME_CLOCK_REAL`, not `GetTickCount` or the wall clock, not a random
   generator seeded from them. Use game time: `game_time` in
   `GAME_TICK` events, which Tome counts in whole microseconds, the same on
   every computer.
4. **No local-only state in gameplay.** Settings, keybinds, the language,
   screen size, files in `config_dir` and anything else one player chose or
   has differ between computers. Use them for UI only. If a setting must
   change gameplay, send it to everyone with `net_send` and use what
   arrives.
5. **Don't depend on pointers.** Object pointers are addresses on one
   computer. Ordering or hashing by them gives each computer a different
   result. Use JASS handle ids, unit types, or the order the game gives
   (`list_objects`).
6. **Watch floating point.** In 32-bit code, float arithmetic goes through
   the x87 FPU, whose rounding follows a per-thread precision setting:
   Direct3D sets single precision, the game's `-opengl` option leaves
   double. Two players can get different results from the same float
   computation. Keep state that must match in integers (or fixed point);
   this is why Tome's clocks count integer microseconds.
7. **No handles made on one computer.** `handle_of` never makes one, but a
   native that returns a handle (`CreateUnit`, `GetUnitLoc`) may. Run such
   natives only from synced points.
8. **Same start.** Reset the mod's game state at `TOME_EVENT_GAME_START`,
   not when the mod is enabled: a player may have turned it on in another
   game before.

A `"client"` mod follows rules 1 to 7 by changing nothing in the game.

## Messages between players (API version 18)

A mod's message reaches the same mod on every player's computer, the
sender's included, at the same point of the game. The game's own synced
actions carry it, so every player can act on it alike, and the replay
records it.

```c
#define TOME_NET_MAX_MESSAGE 1024

tome_result (TOME_CALL *net_send)(tome_mod* mod, const void* data, uint32_t size);
tome_result (TOME_CALL *on_net_message)(tome_mod* mod, tome_net_message_fn fn, void* user);

typedef struct tome_net_message {
    uint32_t size;       /* sizeof(tome_net_message) as Tome built it */
    int32_t player;      /* the sender's player slot (0 = Player 1), as the host's game saw it */
    const void* data;    /* valid only during the call */
    uint32_t data_size;  /* 0 .. TOME_NET_MAX_MESSAGE */
    int32_t replay;      /* 1 while a replay plays it back */
} tome_net_message;

typedef void (TOME_CALL *tome_net_message_fn)(tome_mod* mod, const tome_net_message* message, void* user);
```

**`net_send`** sends `size` bytes (0 to 1024) to this mod on every player's
computer. Each copy gets it through `on_net_message`, in the same order, a
moment later (a game turn). Main thread.

| Result | When |
|--------|------|
| `TOME_OK` | Sent. |
| `TOME_ERR_INVALID_ARGUMENT` | More than `TOME_NET_MAX_MESSAGE` bytes, or `NULL` data with a size. |
| `TOME_ERR_UNAVAILABLE` | Not in a game; before the game's first step (the first `GAME_TICK`; not yet at `GAME_START`, when the players may not all be in place); while watching a replay; in a multiplayer game from a mod that isn't `"sync": "required"`; more than 16 messages in the last second (real time). Logged once each. |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |

**`on_net_message`** calls `fn` on the main thread for each message this
mod's copies send, from any player, until the mod is disabled. Register it
in `tome_mod_enable` (any thread). `player` is stamped by the host's game,
so a player can't send in another's name. A message whose mod isn't
required in a multiplayer game is dropped, since no player could have sent
it legitimately.

**A message from another player is untrusted input.** Check its size and
every value before you use it, as you would a file from the internet.

From the `sync-test` test mod (`tests/e2e/mods/sync-test/sync_test.c`),
which every player of the e2e LAN game runs. `/synctest <text>` sends the
text; every computer logs and hashes what arrives:

```c
static void TOME_CALL on_message(tome_mod* mod, const tome_net_message* m, void* user) {
    (void)user;
    g_state = tome_hash_u32(tome_hash_bytes(g_state, m->data, m->data_size), (uint32_t)m->player);
    tome_logf(api, mod, TOME_LOG_INFO, "message from player %d (%u bytes, replay %d)", (int)m->player,
              (unsigned)m->data_size, (int)m->replay);
}

static void TOME_CALL on_command(tome_mod* mod, const char* args, void* user) {
    (void)user;
    /* A chat command runs on the typing player's computer only: send it to everyone. */
    tome_result r = api->net_send(mod, args, (uint32_t)strlen(args));
    tome_logf(api, mod, TOME_LOG_INFO, "sent \"%s\": %d", args, (int)r);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->register_command(mod, "synctest", on_command, NULL);
    api->on_net_message(mod, on_message, NULL);
}
```

Its `tome.mod.json` has `"sync": "required"`.

Messages work in single player games too, for any mod. They are for games
only: there's no channel in the lobby yet.

## Timers (API version 19)

A timer runs a callback on the main thread after a delay, once or
repeatedly, on one of two clocks.

```c
tome_result (TOME_CALL *timer_start)(tome_mod* mod, int32_t clock, double delay, double interval,
                                     tome_timer_fn fn, void* user, uint32_t* timer);
tome_result (TOME_CALL *timer_stop)(tome_mod* mod, uint32_t timer);
typedef void (TOME_CALL *tome_timer_fn)(tome_mod* mod, uint32_t timer, void* user);
```

| Clock | What it follows | For |
|-------|-----------------|-----|
| `TOME_CLOCK_REAL` | Real time, checked once per frame drawn, in menus, loading screens and games. Goes on across games. | UI |
| `TOME_CLOCK_GAME` | Game time, as `GAME_TICK` counts it. Only in a game; follows the game speed; stops while the game is paused; the timer ends with the game. | gameplay |

**`timer_start`** runs `fn` `delay` seconds from now (0: the next frame or
game step), then every `interval` seconds until `timer_stop` (0: only
once). It puts the timer's id (never 0) in `*timer` if `timer` isn't
`NULL`. Times are rounded to whole microseconds of the clock.

| Result | When |
|--------|------|
| `TOME_OK` | Started. |
| `TOME_ERR_INVALID_ARGUMENT` | Another clock, or a delay or interval that's negative or not a finite number. |
| `TOME_ERR_UNAVAILABLE` | `TOME_CLOCK_GAME` outside a game. |
| `TOME_ERR_WRONG_THREAD` | `TOME_CLOCK_GAME` off the main thread. |

**`timer_stop`** stops one of the mod's timers; it doesn't fire again, also
when called from its own callback. `TOME_ERR_INVALID_ARGUMENT` if it isn't
running: it was stopped, fired for the last time, or its game ended. Any
thread; from another thread, a callback the main thread had already started
may still run once after `timer_stop` returns, so keep `user` alive until
it can't.

A timer fires at most once per frame or game step. One that falls behind
(an interval shorter than a frame) fires once and goes on from then, never
in a burst. Tome stops all of a mod's timers when it's disabled.

### Game timers and determinism

A game timer fires in a game step, after that step's `GAME_TICK` handlers.
If every computer started it in the same step, it fires in the same step on
every computer. So start game timers from synced points: `GAME_START`, a
`GAME_TICK`, a game event, another game timer, or a `net_send` message.
Not from a `TICK`, a click or a key.

```c
static uint32_t wave_timer;

static void TOME_CALL on_wave(tome_mod* mod, uint32_t timer, void* user) {
    (void)timer;
    (void)user;
    /* Same step on every computer: safe to change the game here (a required mod). */
    api->log(mod, TOME_LOG_INFO, "next wave");
}

static void TOME_CALL on_game_start(tome_mod* mod, const tome_event_info* info, void* user) {
    (void)info;
    (void)user;
    /* First wave after 30 s of game time, then every 45 s. Ends with the game. */
    api->timer_start(mod, TOME_CLOCK_GAME, 30.0, 45.0, on_wave, NULL, &wave_timer);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (tome_has_timers(api)) api->on_event(mod, TOME_EVENT_GAME_START, on_game_start, NULL);
}
```

A real time timer for UI, from any thread (`tome_mod_enable` may run on
Tome's startup thread):

```c
api->timer_start(mod, TOME_CLOCK_REAL, 5.0, 0, hide_banner, NULL, NULL);  /* once, 5 s from now */
```

### Timers in tests

In the fake game (`tome_test.dll`, [Testing mods](../testing.md)),
`tome_test_event(TOME_EVENT_TICK)` moves real time and
`tome_test_event(TOME_EVENT_GAME_TICK)` game time, each by the event's
`delta` (0 in the defaults: set it with `tome_test_event_info`).
`GAME_START` starts the game clock and `GAME_END` ends its timers. So a
mod's own tests drive its timers.

## Desync checks (API version 19)

A required mod can give Tome a hash of its game state. Tome compares it
between the players and tells them which mod differs from whose computer,
instead of the game dropping players without saying why.

```c
tome_result (TOME_CALL *on_checksum)(tome_mod* mod, tome_checksum_fn fn, void* user);
typedef uint64_t (TOME_CALL *tome_checksum_fn)(tome_mod* mod, void* user);
```

One callback per mod: registering again replaces it, `NULL` removes it. Any
thread. Removed when the mod is disabled.

Tome calls it every 3 seconds of game time, in the same game step on every
computer (after that step's `GAME_TICK` handlers and game timers), on the
main thread. Only for a running `"sync": "required"` mod, only in a
multiplayer game or its replay. It sends the result to the other players as
a game action and compares.

The callback returns a hash of what must be equal on every computer: the
units the mod made, its counters, its decisions. Not UI, settings, or
anything per player. Keep it cheap.

### What players are told

The first difference per mod and player is shown in the game's message
area:

> Tome: sync-test differs between you and Guest at 1:24: the game may go
> out of sync. Details in tome.log.

The player is named as the game names them ("Player 2" if it has no
name), and the time is game time.

`tome.log` has every difference, with both hashes and the time (after the
first, at debug level). The first match per mod and player is logged too,
so the log shows the checks ran. In a replay of a multiplayer game, the
recorded hashes are compared with the replay's: "sync-test plays this
replay differently from the recorded game".

### Hashing

`tome.h` has a 64-bit FNV-1a hash. Start from `TOME_HASH_INIT` and add
values in an order every computer shares; the same bytes give the same hash
everywhere.

| Function | Adds |
|----------|------|
| `tome_hash_bytes(h, data, size)` | bytes |
| `tome_hash_u32(h, v)` | a 32-bit number (little-endian) |
| `tome_hash_u64(h, v)` | a 64-bit number |
| `tome_hash_double(h, v)` | a double's bits (0.0 and -0.0 differ, as they do to the game) |
| `tome_hash_string(h, text)` | a string with its NUL; `NULL` hashes as a 0 word |

From `sync-test`, whose state is every message it received, in order:

```c
static uint64_t g_state = TOME_HASH_INIT;  /* updated in on_message */

static uint64_t TOME_CALL checksum(tome_mod* mod, void* user) {
    (void)mod;
    (void)user;
    return tome_hash_u32(g_state, g_skew);  /* g_skew: "/synctest skew" changes it on one computer */
}

api->on_checksum(mod, checksum, NULL);
```

Don't hash pointers, and hash floats only if every computer computed them
the same way (rule 6 above).

## Replays and saved games

**Replays.** Watching a replay re-simulates the game. Required mods run
during it and see the same events.

- A replay is locked like a multiplayer game: only required mods may
  change objects or run natives.
- `net_send` is refused while watching a replay; the recorded messages are
  played back to `on_net_message` with `replay` set to 1. Act on them as
  in the live game, so the replay plays the same.
- The required mods recorded in the replay are compared with the viewer's:
  "This replay was recorded with other required mods than yours; it may
  not play back correctly."
- Desync checks compare the recorded hashes with the replay's.

**Saved games.** Tome doesn't put a mod's state into saved games.

- `TOME_EVENT_GAME_SAVE` (with `save_name`) is the moment to write the
  mod's own state for that save, e.g. a file named after it in
  `config_dir`. `TOME_EVENT_GAME_LOADED` comes before the loaded game's
  `TOME_EVENT_GAME_START`: read it there ([Events](events.md)).
- Game timers end with the game; start them again at `GAME_START`.
- `game_time` counts from the start of the loaded game, not of the
  original one.
- A file in `config_dir` is one computer's. A required mod in a
  multiplayer saved game must end up in the same state on every computer
  after a load, or it desyncs.
- The handshake has nothing for saved games yet.

## C++ and Rust

**C++:** `Mod::call` takes lambdas for the callbacks:

```cpp
mod.call(&tome_api::on_net_message, [mod](const tome_net_message* m) {
    mod.log(TOME_LOG_INFO, "%u bytes from player %d", (unsigned)m->data_size, (int)m->player);
});
mod.call(&tome_api::timer_start, TOME_CLOCK_GAME, 30.0, 45.0, [mod](uint32_t) {
    mod.log(TOME_LOG_INFO, "next wave");
}, nullptr);
mod.call(&tome_api::on_checksum, []() -> uint64_t { return tome_hash_u32(TOME_HASH_INIT, g_wave); });
```

`tome.hpp` keeps each lambda until the mod is disabled, also after its
timer has fired for the last time. For a timer started over and over, pass
a plain function and `user` pointer instead.

**Rust:** the `tome` crate has no wrappers for these yet. Use `Tome::raw()`
and the `tome-sys` bindings, after `tome.has(19)`, and run callback bodies
under `tome::guard`:

```rust
use core::ffi::c_void;
use tome::sys;

unsafe extern "C" fn on_wave(_: *mut sys::tome_mod, _timer: u32, _: *mut c_void) {
    tome::guard(|| tome::info!("next wave"));
}

fn start_waves(tome: tome::Tome) {
    if !tome.has(19) {
        return;
    }
    let (api, raw) = tome.raw();
    if let Some(start) = api.timer_start {
        let clock = sys::tome_clock::TOME_CLOCK_GAME.0 as i32;
        unsafe { start(raw, clock, 30.0, 45.0, Some(on_wave), core::ptr::null_mut(), core::ptr::null_mut()) };
    }
}
```

The `tome_hash_*` helpers are C inline functions; a Rust mod writes the
same FNV-1a (start from `sys::TOME_HASH_INIT as u64`, then for each byte
`h ^= b; h = h.wrapping_mul(0x100000001b3)`).

**WebAssembly:** `tome_net_send`, `tome_on_net_message`,
`tome_timer_start`, `tome_timer_stop` and `tome_on_checksum` in
`tome_wasm.h`, with the same rules ([WebAssembly mods](../wasm.md)).
