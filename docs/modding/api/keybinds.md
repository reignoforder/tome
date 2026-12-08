# Keybinds

A keybind is a key the mod reacts to, in menus and in games, that the player
can change. The mod declares its keybinds in `tome.mod.json` with a default
key each; the player rebinds them on the Keybinds page of the Mods menu; the
mod gets a callback when the key is pressed, whatever it's bound to now.

## Declaring keybinds

```json
"keybinds": [
  { "id": "greet", "label": "Greet", "default": "Ctrl+G" },
  { "id": "popup", "label": "Show a popup", "default": "Ctrl+Shift+P" }
]
```

| Field | Meaning |
|-------|---------|
| `id` | 1 to 64 lowercase letters, digits, `-`, `_` or `.`, unique within the mod. The name `on_keybind` uses. |
| `label` | Shown on the Keybinds page. Default: the id. |
| `default` | The key until the player changes it, or `"None"` for no key. |

## Key names

A key is written as modifiers and a key joined with `+`: `"Ctrl+H"`,
`"Alt+Shift+F5"`, `"Num7"`. Modifiers can come in any order, and names
ignore case. Tome writes them back in its own form: `Ctrl`, `Shift`, `Alt`,
then the key.

| Kind | Names |
|------|-------|
| Modifiers | `Ctrl`, `Shift`, `Alt` |
| Letters and digits | `A`-`Z`, `0`-`9` |
| Function keys | `F1`-`F24` |
| Number pad | `Num0`-`Num9`, `NumAdd`, `NumSubtract`, `NumMultiply`, `NumDivide`, `NumDecimal` |
| Others | `Space`, `Enter`, `Esc`, `Tab`, `Backspace`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`, `Left`, `Up`, `Right`, `Down`, `Pause`, `PrintScreen` |
| Punctuation | `;` `=` `,` `-` `.` `/` `` ` `` `[` `\` `]` `'` |
| No key | `None` (or `""`) |

A modifier on its own (`"Ctrl"`) isn't a key. The modifiers must match
exactly: a keybind on `Ctrl+H` doesn't fire for `Ctrl+Shift+H`.

## on_keybind

```c
tome_result (TOME_CALL *on_keybind)(tome_mod* mod, const char* id, tome_keybind_fn fn, void* user);

typedef void (TOME_CALL *tome_keybind_fn)(tome_mod* mod, const char* id, void* user);
```

**API version 7 (`tome_has_settings`). Any thread. Revoked on disable.**

Calls `fn` on the main thread when the player presses the key bound to `id`.

- It works in menus and in games, but not while the player is typing in the
  chat box or another text box, and not while a popup or the Mods menu is
  taking the keys (the Mods menu's Keybinds page waiting for a new key, for
  example).
- **A key that runs a callback doesn't reach the game.** If a mod binds
  `A`, the game no longer sees `A` while the mod is enabled.
- A held key fires once: auto-repeat is ignored.
- If several mods' keybinds are on the same key, each of their callbacks
  runs. Tome's own "Open the mod menu" key is checked first, and takes the
  key if it opens the menu.
- **Registering the same id again** replaces its callback.

| Result | When |
|--------|------|
| `TOME_OK` | Registered. |
| `TOME_ERR_INVALID_ARGUMENT` | `mod`, `id` or `fn` is `NULL`. |
| `TOME_ERR_NOT_DECLARED` | `id` isn't in this mod's `"keybinds"`. |

```c
/* The Greet key (tome.mod.json "keybinds"). */
static void TOME_CALL on_greet_key(tome_mod* mod, const char* id, void* user) {
    greet(mod, NULL, "Greet key");
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (tome_has_settings(api)) api->on_keybind(mod, "greet", on_greet_key, NULL);
}
```

A keybind is local: only the player who pressed it runs the callback.
Don't change the game from it in a multiplayer game; send a message to every
player instead ([Multiplayer and sync](multiplayer.md)).

## keybind_name

```c
size_t (TOME_CALL *keybind_name)(tome_mod* mod, const char* id, char* buffer, size_t size);
```

**API version 7. Any thread.**

The key bound to `id` right now (`"Ctrl+H"`, or `"None"`), copied like
`setting_string`: NUL-terminated, cut to fit, and the full length returned.
Returns 0 (and an empty buffer) if the mod didn't declare `id`. Use it to
show the key in your own UI ("Press Ctrl+H to hide the bars").

```c
char key[32];
api->keybind_name(mod, "greet", key, sizeof(key));
```

## What the player sees

The **Keybinds** page lists the mods' keybinds, with Tome's own first: "Open the mod menu", `Ctrl+F10` by default. The
player reaches it from Tome > Settings in the Mods menu
([The Mods menu](../../players/mods-menu.md)).

- Clicking a keybind's key waits for a new key: Esc cancels, Backspace
  clears it (`None`).
- **Reset** puts one keybind back to its default; **Defaults** puts them all
  back.
- The player's changes are saved in `tome/keybinds.json`, only for keys that
  differ from their default. Entries for mods that aren't installed right
  now are kept, so removing and reinstalling a mod keeps the player's keys.
- The mod's Details page lists its keybinds with their current keys.

### Conflicts

The page warns about two kinds of conflict, but doesn't refuse them:

- two keybinds on the same key (two mods, or a mod and Tome);
- a key the game uses, as far as Tome knows: control groups, hero
  selection, the F9 to F12 menus, camera keys, command card hotkeys. If the
  player has a `CustomKeys.txt` next to `war3.exe`, the hotkeys it lists are
  checked too, with the section that uses them.

Choose defaults that don't collide with the game: the game uses most plain
letters and digits as hotkeys. `Ctrl`, `Ctrl+Shift` or `Alt` with a letter
are usually free. The examples use `Ctrl+G`, `Ctrl+Shift+J`,
`Ctrl+Shift+H`, `Ctrl+Shift+P`.

### Arrow keys and maps

A keybind on `Left` or `Up` takes those keys from the game's camera while
the mod is enabled. To watch a player's arrow keys without taking them, use
the `TOME_EVENT_ARROW_KEY` [event](events.md) (only while the map listens
for them).

## C++, Rust and WebAssembly

**C++:**

```cpp
mod.call(&tome_api::on_keybind, "greet", [mod](const char*) {
    greet(mod, "", "Greet key");
});
std::string key = mod.text(&tome_api::keybind_name, "greet");  // "Ctrl+Shift+J"
```

**Rust.** The callback takes no arguments; `keybind_name` returns an
`Option<String>`:

```rust
let _ = tome.on_keybind("greet", move || greet(tome, "", "Greet key"));
let key = tome.keybind_name("greet").unwrap_or_default();
```

**WebAssembly:** `tome_on_keybind("greet", fn, user)`, whose `fn` gets the
id, and `tome_keybind_name(id, out, size)`.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `on_keybind` | 7 | Calls a function when the key bound to a declared keybind is pressed |
| `keybind_name` | 7 | The key bound to a keybind right now |
