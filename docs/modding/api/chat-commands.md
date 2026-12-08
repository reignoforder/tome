# Chat commands

A mod can add commands that the player types in the in-game chat box, like
`/hello Jaina`. Tome runs the mod's callback and doesn't send the line to
anyone.

## register_command

```c
tome_result (TOME_CALL *register_command)(tome_mod* mod, const char* name, tome_command_fn fn, void* user);

/* `args` is the rest of the line after "/name", trimmed. */
typedef void (TOME_CALL *tome_command_fn)(tome_mod* mod, const char* args, void* user);
```

**API version 5 (`tome_has_events`). Any thread. Revoked on disable.**

Adds the command `/name`. When the local player sends a chat line that
starts with `/name` followed by a space or the end of the line, `fn` runs on
the main thread with the rest of the line, and the line isn't sent.

- **Names** are 1 to 32 characters from `a`-`z`, `0`-`9`, `_` and `-`.
  They're compared ignoring case: `/Hello` and `/HELLO` both run `hello`.
- **`args`** is the rest of the line after the name, with spaces trimmed
  from both ends, possibly `""`. It's UTF-8, valid during the call. Tome
  doesn't split it: parse it yourself.
- **Registering the same name again** from the same mod replaces the
  callback.
- There's no function to remove a command. It goes away when the mod is
  disabled.

| Result | When |
|--------|------|
| `TOME_OK` | Registered. |
| `TOME_ERR_INVALID_ARGUMENT` | `mod`, `name` or `fn` is `NULL`; the name isn't valid; or it's reserved (below). |
| `TOME_ERR_NOT_OWNER` | Another mod has this command. The log names it. |
| `TOME_ERR_UNAVAILABLE` | Tome's event hooks aren't installed on this game build. |

```c
/* /hello [text] in the in-game chat. */
static void TOME_CALL on_hello_command(tome_mod* mod, const char* args, void* user) {
    (void)user;
    api->display_text(*args ? args : "Hello, world.", 5.0f);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->register_command(mod, "hello", on_hello_command, NULL);
}
```

## Reserved names

A mod can't register:

- `tome`, Tome's own command (below);
- the game's own chat commands, which it handles itself: `mapname`,
  `squelch`, `unsquelch`, `ignore`, `unignore`, `fps`,
  `showminimapsignals`, `hideminimapsignals`;
- a name another mod has already registered. The first mod to register
  it keeps it while it's enabled; the second gets `TOME_ERR_NOT_OWNER`.
  Load order decides who is first, so pick a name that is your own, such as
  your mod's id.

Tome's own `/tome` command has the subcommands `help`, `list`, `enable <id>`,
`disable <id>`, `reload [id]`, `logs [warn|error] [count]` and `perf`
([Chat commands](../../players/chat-commands.md) for players).

## Where commands work

- **In games only:** single player, LAN, saved games. The chat box doesn't
  exist in the menus. Lobby chat and Battle.net chat aren't covered.
- **For the local player only.** The line is never sent, so the command
  runs on the computer of the player who typed it, and on no one else's.
  Other players don't see the line either.
- In replays, untested.

That makes a chat command a local action, like a click or a keybind.
Showing something to the player is fine; changing the game from it isn't:
in a multiplayer game only one computer would make the change, and the game
desyncs. To act on a command for every player, send a message with
`net_send` from the callback and make the change when it arrives on every
computer ([Multiplayer and sync](multiplayer.md)).

The `TOME_EVENT_CHAT` [event](events.md) is the other side: it reports chat
lines that were sent and shown, from any player. Lines with a command never
reach it.

**Focus.** After a click on a mod's in-game button, Tome takes the keyboard
focus back from the button, so the next Enter opens the chat box as usual.

## Replying

A command usually answers in the game's message area with `display_text`:

```c
tome_result (TOME_CALL *display_text)(const char* text, float seconds);
```

**API version 5. Main thread.**

Shows `text` (UTF-8; the game's color codes `|cffRRGGBB ... |r` work) to the
local player for `seconds`, like `DisplayTimedTextToPlayer`. Only the local
player sees it.

| Result | When |
|--------|------|
| `TOME_OK` | Shown. |
| `TOME_ERR_INVALID_ARGUMENT` | `text` is `NULL`, or `seconds` isn't positive. |
| `TOME_ERR_UNAVAILABLE` | Not in a game. |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |

A chat command's callback runs on the main thread in a game, so
`display_text` always works there.

## Crashes

The callback runs under Tome's crash guard. If it crashes, the line still
counts as handled (it isn't sent), and the mod is disabled.

## C++, Rust and WebAssembly

**C++:**

```cpp
mod.call(&tome_api::register_command, "hellocpp", [mod](const char* args) {
    std::string text = std::string("Hello, ") + (*args ? args : "world") + ".";
    mod.call(&tome_api::display_text, text, 5.0f);
});
```

An exception that leaves the lambda is logged and disables the mod, as a
crash does.

**Rust:**

```rust
let _ = tome.register_command("hellors", move |args| {
    let _ = tome.display_text(if args.is_empty() { "Hello from Rust" } else { args }, 5.0);
});
```

**WebAssembly:**

```c
static void on_command(const char* args, void* user) {
    tome_display_text(args[0] ? args : "Hello from Wasm", 5.0f);
}

void tome_mod_enable(void) {
    tome_register_command("hellowasm", on_command, 0);
}
```

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `register_command` | 5 | Adds a `/name` chat command |
| `display_text` | 5 | Shows a message to the local player in a game |
