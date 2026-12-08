# Settings

A mod describes its settings in a schema file. Tome builds a settings page
for the mod in the Mods menu from it, keeps the player's values, and gives
them to the mod. The mod writes no UI code and no file handling.

## The schema

Name the schema file in `tome.mod.json`:

```json
"config": "config.schema.json"
```

The schema is a small subset of JSON Schema: an object whose `properties`
are the settings, in the order the page shows them.

```json
{
  "$schema": "../../schemas/config.schema.schema.json",
  "type": "object",
  "properties": {
    "greeting": {
      "type": "string", "title": "Greeting", "maxLength": 32, "default": "Hello",
      "description": "What /hello and the Greet key say"
    },
    "shout": { "type": "boolean", "title": "Shout", "description": "Adds an exclamation mark", "default": false },
    "repeat": {
      "type": "integer", "title": "Repeat", "minimum": 1, "maximum": 5, "default": 1,
      "description": "How many times the greeting is shown"
    },
    "seconds": {
      "type": "number", "title": "Seconds on screen", "minimum": 1, "maximum": 10, "step": 0.5, "default": 5
    },
    "audience": {
      "type": "string", "title": "Audience", "enum": ["world", "friends", "tome"],
      "enumTitles": ["World", "Friends", "Tome"], "default": "world"
    }
  }
}
```

(`sdk/examples/hello/config.schema.json`.) The `$schema` line is for your
editor: the SDK's `schemas/config.schema.schema.json` checks the file as you
type.

- **Keys** (the property names) are 1 to 64 letters, digits, `-`, `_` or
  `.`. They're what the API functions and `on_setting_changed` use. A mod
  can have up to 64 settings.
- **Unknown keywords** are ignored with a warning, so a schema written for
  full JSON Schema tools still works as far as Tome understands it.
- **A bad schema** (a wrong type, a `step` that isn't positive) is shown on
  the mod's Details page. The mod still runs, without settings.

### Keywords

| Keyword | For | Meaning |
|---------|-----|---------|
| `type` | all | `boolean`, `integer`, `number` or `string` |
| `title` | all | The label on the page. Default: the key |
| `description` | all | Help under the label: about three lines show; longer text is cut |
| `default` | all | The value until the player changes it |
| `minimum`, `maximum` | integer, number | The range; values are kept in it |
| `step` | integer, number | What the - and + buttons change the value by |
| `input` | integer, number | `"buttons"` (the default) or `"text"`: a box to type the value in |
| `enum` | string | The choices |
| `enumTitles` | string | How each choice is shown, one per `enum` entry |
| `maxLength` | string | The longest value in bytes, 1 to 4096 (default 256) |

### The kinds of setting

| Kind | Schema | On the page |
|------|--------|-------------|
| On/off | `"type": "boolean"` | One button, On or Off |
| Whole number | `"type": "integer"`, with `minimum`, `maximum`, `step` | - and + buttons; with `"input": "text"`, a text box |
| Number | `"type": "number"`, with `minimum`, `maximum`, `step` | - and + buttons; with `"input": "text"`, a text box |
| Choice | `"type": "string"` with `enum` (and `enumTitles`) | One button that cycles through the choices |
| Free text | `"type": "string"`, optionally `maxLength` | A text box |

Details:

- **Defaults when `default` is missing:** `false`, the minimum (or 0), the
  first choice, or `""`.
- **`step` when missing:** 1 for integers (a step is rounded to a whole
  number, at least 1). For numbers, a twentieth of the range if both ends
  are given, else 0.1.
- **Typed numbers** (`"input": "text"`) are saved when the player presses
  Enter or leaves the page, rounded for integers and clamped to the range.
  Text that isn't a number is dropped, and the box shows the value again.
- **Free text** is saved on Enter, and before any other click or Esc on the
  panel. It's cut to `maxLength` bytes.
- The page has a Defaults button that puts every setting back to its
  default.

The player reaches the page from the Mods menu: the mod's Details page, then
Settings ([The Mods menu](../../players/mods-menu.md)).

## Where values are stored

Tome keeps the values in `tome/mods/config/<id>.json`, outside the mod's
folder, so replacing or updating the mod keeps them.

- The file holds every setting's value, plus any keys the schema doesn't
  know. Those are kept for other versions of the mod, so a downgrade
  doesn't lose a newer version's settings.
- An invalid value in the file falls back to the default, with a warning
  in `tome.log`.
- **Editing the file by hand** while the game runs works: Tome notices the
  change, applies the valid values, and calls `on_setting_changed` for each
  key that changed. A file that doesn't parse keeps the current values.

## Reading values

**API version 7 (`tome_has_settings`). Any thread.**

```c
int32_t (TOME_CALL *setting_bool)(tome_mod* mod, const char* key, int32_t fallback);
int32_t (TOME_CALL *setting_int)(tome_mod* mod, const char* key, int32_t fallback);
double  (TOME_CALL *setting_number)(tome_mod* mod, const char* key, double fallback);
size_t  (TOME_CALL *setting_string)(tome_mod* mod, const char* key, char* buffer, size_t size);
```

- Each returns the setting's current value, or `fallback` if the schema has
  no such setting or it has another type. `setting_int` and
  `setting_number` read integer and number settings alike (`setting_int`
  rounds).
- `setting_string` copies the value (UTF-8, NUL-terminated, cut to fit)
  into `buffer` and returns its full length in bytes, like `snprintf`. It
  returns 0 and an empty buffer if there's no such string setting. Pass
  `NULL` and 0 to ask for the length first.

Read settings when you need them rather than copying them once at load:
the player can change them at any time.

```c
static void greet(tome_mod* mod, const char* who) {
    char greeting[64] = "Hello", audience[32] = "world", text[256];
    int repeat = 1, shout = 0, i;
    double seconds = 5;
    if (tome_has_settings(api)) {
        api->setting_string(mod, "greeting", greeting, sizeof(greeting));
        api->setting_string(mod, "audience", audience, sizeof(audience));
        shout = api->setting_bool(mod, "shout", 0);
        repeat = api->setting_int(mod, "repeat", 1);
        seconds = api->setting_number(mod, "seconds", 5);
    }
    snprintf(text, sizeof(text), "%s, %s%s", greeting, who && *who ? who : audience, shout ? "!" : ".");
    for (i = 0; i < repeat; ++i) api->display_text(text, (float)seconds);
}
```

## Changing values

**API version 7. Any thread.**

```c
tome_result (TOME_CALL *set_setting_bool)(tome_mod* mod, const char* key, int32_t value);
tome_result (TOME_CALL *set_setting_int)(tome_mod* mod, const char* key, int32_t value);
tome_result (TOME_CALL *set_setting_number)(tome_mod* mod, const char* key, double value);
tome_result (TOME_CALL *set_setting_string)(tome_mod* mod, const char* key, const char* value);
```

Changes a setting as if the player had, and saves it. Numbers are clamped
to the schema's range and rounded for integers; strings are cut to
`maxLength`. `on_setting_changed` callbacks hear of the change.

| Result | When |
|--------|------|
| `TOME_OK` | Changed and saved. |
| `TOME_ERR_INVALID_ARGUMENT` | An unknown setting, the wrong type for it, a string that isn't one of its choices, or `NULL`. |

Use these for state the player should be able to see and change on the
settings page. For a mod's own data, use files in `config_dir`
([Files and folders](files.md)).

## on_setting_changed

```c
tome_result (TOME_CALL *on_setting_changed)(tome_mod* mod, tome_setting_fn fn, void* user);

typedef void (TOME_CALL *tome_setting_fn)(tome_mod* mod, const char* key, void* user);
```

**API version 7. Any thread. Revoked on disable.**

Calls `fn` on the main thread with the key of each setting that changes,
one call per key: from the Mods menu, from `set_setting_*` (the mod's own
calls included), or from an edit of the settings file on disk.

```c
static void TOME_CALL on_setting_changed(tome_mod* mod, const char* key, void* user) {
    if (strcmp(key, "show") == 0) update_visibility(mod);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->on_setting_changed(mod, on_setting_changed, NULL);
}
```

## Locks and threads

Settings have a lock of their own, separate from the mod manager's. So you
can read and change settings from `tome_mod_enable`, `tome_mod_disable` and
any other callback, including those that run while the mod manager is busy
starting or stopping mods. The values are loaded before any mod starts, so
they're already there in the first `tome_mod_enable`.

## Multiplayer

Settings are per player: each player's computer has its own values. A
setting that changes how the game plays (rather than what one player sees)
would make the players' games differ. In a `"sync": "required"` mod, don't
let a setting change the game's simulation, or agree on one value first with
a message between players ([Multiplayer and sync](multiplayer.md)).

## C++, Rust and WebAssembly

**C++.** `mod.text(&tome_api::setting_string, "greeting")` returns the
whole string as a `std::string` (`""` if there's none):

```cpp
std::string greeting = mod.text(&tome_api::setting_string, "greeting");
double seconds = mod.call(&tome_api::setting_number, "seconds", 5.0);
mod.call(&tome_api::on_setting_changed, [mod](const char* key) {
    mod.log(TOME_LOG_INFO, "setting changed: %s", key);
});
```

**Rust.** `setting_bool`, `setting_int`, `setting_number` take a fallback;
`setting_string` returns an `Option<String>`; the setters return a
`Result`:

```rust
let greeting = tome.setting_string("greeting").unwrap_or_else(|| "Hello".into());
let seconds = tome.setting_number("seconds", 5.0);
let _ = tome.on_setting_changed(|key| tome::info!("setting changed: {key}"));
```

**WebAssembly.** The same functions without the `tome_mod*`:
`tome_setting_int("repeat", 1)`, `tome_setting_string("greeting", out,
size)`, `tome_on_setting_changed(fn, user)`.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `setting_bool` | 7 | A boolean setting's value |
| `setting_int` | 7 | An integer or number setting's value, as an integer |
| `setting_number` | 7 | An integer or number setting's value, as a double |
| `setting_string` | 7 | A string setting's value, copied into a buffer |
| `set_setting_bool` | 7 | Changes and saves a boolean setting |
| `set_setting_int` | 7 | Changes and saves an integer or number setting |
| `set_setting_number` | 7 | Changes and saves an integer or number setting |
| `set_setting_string` | 7 | Changes and saves a string setting |
| `on_setting_changed` | 7 | Calls a function for each setting that changes |
