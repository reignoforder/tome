# Frames and popups

Warcraft III draws its menus and its in-game interface from **frames**:
buttons, text, backdrops, models, defined in FDF files and laid out by
anchor points. Patch 1.31 opened them to maps through the `Blz*Frame*`
natives. Tome gives mods the same frames on the older game versions it
supports, on every menu screen and in games, plus **popups**: a title, a
message and buttons over any screen, without writing an FDF file.

## Frames

A `tome_frame*` is the game's own frame object. Frames come from
definitions: a definition is a named `Frame` block in an FDF file, and
creating a frame from it makes a frame with that name and all its children.
Each created frame is registered under its name and a **create context**, a
number you choose, so the same definition can be created several times
(context 0, 1, 2...) and each copy found again by name.

```text
// ui/hello.fdf, in the mod's folder
IncludeFile "UI\FrameDef\Glue\StandardTemplates.fdf",

Frame "GLUETEXTBUTTON" "HelloButton" INHERITS WITHCHILDREN "StandardSmallButtonTemplate" {
    Width 0.12,
    Height 0.03,

    ButtonText "HelloButtonText",
    Frame "TEXT" "HelloButtonText" INHERITS "StandardButtonTextTemplate" {
        Text "Hello",
    }
}
```

**Coordinates.** The screen is 0.8 units wide and 0.6 high, whatever its
resolution, with y going up. Offsets in `frame_set_point` use these units.

**Threads.** Every frame function must be called on the game's main thread:
in UI and click callbacks, event handlers, natives, and lifecycle calls
after startup. Elsewhere they fail with `TOME_ERR_WRONG_THREAD` (or return
`NULL`). That includes your first `tome_mod_enable` at startup, which runs on
Tome's bootstrap thread: create frames in an `on_ui` callback instead.

**Classes.** Tome reads each frame's class from the game before it acts, and
refuses the wrong kind with `TOME_ERR_INVALID_ARGUMENT` instead of
corrupting memory: `frame_set_text` needs a text frame, `frame_set_animation`
a sprite frame, `frame_on_click` a control (a button, a checkbox...).

## Screens

Each screen is built anew every time the player opens it, and its frames
go with it when the player leaves. So a mod creates its frames from a
callback that runs every time a screen is built.

| `tome_ui_event` | Value | API | The screen |
|-----------------|---|-----|------------|
| `TOME_UI_MAIN_MENU` | 1 | 3 | the main menu, at startup and every time the player returns to it |
| `TOME_UI_SINGLE_PLAYER` | 2 | 5 | Single Player |
| `TOME_UI_CUSTOM_GAME` | 3 | 5 | Custom Game |
| `TOME_UI_OPTIONS` | 4 | 5 | Options |
| `TOME_UI_CAMPAIGN` | 5 | 5 | the campaign screen |
| `TOME_UI_CUSTOM_CAMPAIGN` | 6 | 5 | Custom Campaign |
| `TOME_UI_LOAD_SAVED_GAME` | 7 | 5 | Load Saved Game |
| `TOME_UI_VIEW_REPLAY` | 8 | 5 | View Replay |
| `TOME_UI_LAN` | 9 | 5 | Local Area Network |
| `TOME_UI_BATTLE_NET` | 10 | 5 | Battle.net |
| `TOME_UI_LOADING` | 11 | 5 | a map's loading screen |
| `TOME_UI_SCORE_SCREEN` | 12 | 5 | the score screen after a game |
| `TOME_UI_GAME` | 13 | 5 | the in-game UI, once loading has finished, right before `TOME_EVENT_GAME_START` |

### on_ui

```c
tome_result (TOME_CALL *on_ui)(tome_mod* mod, int32_t event, tome_ui_fn fn, void* user);

typedef void (TOME_CALL *tome_ui_fn)(tome_mod* mod, int32_t event, void* user);
```

**API version 3; screens other than the main menu since 5. Any thread.
Revoked on disable.**

Calls `fn` on the main thread every time the screen `event` is built. If the
screen already exists, `fn` also runs right away, or, from another thread,
as soon as Tome reaches the main thread. So a mod enabled while the player
is on the main menu, or in a game, gets its frames at once.

`TOME_ERR_INVALID_ARGUMENT` for an unknown screen (before API version 5,
anything but `TOME_UI_MAIN_MENU`).

### ui_root

```c
tome_frame* (TOME_CALL *ui_root)(int32_t ui_event);
```

**API version 5. Main thread.**

The root frame of a screen while it's showing, else `NULL`: the menu
screen's own frame, or for `TOME_UI_GAME` the in-game UI. A good parent for
`frame_create`. On the main menu, the examples use the game's named frames
instead: `ControlLayer` as the parent and `MainMenuFrame` as the anchor.

## FDF and TOC files

### load_fdf

```c
tome_result (TOME_CALL *load_fdf)(tome_mod* mod, const char* path);
```

**API version 3. Main thread.**

Loads the frame definitions of an FDF file in the mod's folder, on top of
the game's own. `path` is relative, ends in `.fdf`, and stays inside the
mod's folder: `"ui/hello.fdf"`.

- Tome adds the file to its generated archive under
  `UI\FrameDef\Tome\<mod id>\`, so `IncludeFile` of the game's files works
  as it does in the game's own FDF files.
- Each file is loaded once per session; calling `load_fdf` again for it
  does nothing and returns `TOME_OK`. Call it in every `on_ui` callback.
- **A definition can't be replaced.** Like the game, the first definition
  of a name wins. A changed FDF file applies after a restart (Tome logs a
  warning when it notices the change).

| Result | When |
|--------|------|
| `TOME_OK` | Loaded, now or earlier. |
| `TOME_ERR_INVALID_ARGUMENT` | Not a relative `.fdf` path inside the mod's folder. |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |
| `TOME_ERR_FAILED` | The file can't be read, or the archive couldn't be updated. |

### load_toc

```c
tome_result (TOME_CALL *load_toc)(const char* path);
```

**API version 3. Main thread.**

Loads a TOC file (a list of FDF files) from the game's archives, like
1.31's `BlzLoadTOCFile`. Files in a mod's `assets` folder are in the game's
archives already, so use `load_toc` for FDF files you ship there rather than
through `load_fdf` ([Asset and script mods](../assets.md)). Returns
`TOME_ERR_FAILED` if the game couldn't load it.

**Don't load `UI\FrameDef\FrameDef.toc` again** after startup. Reloading the
game's whole frame list makes later map loads crash. Load a TOC of your own
that lists only your files.

## Getting and creating frames

### frame_get

```c
tome_frame* (TOME_CALL *frame_get)(const char* name, int32_t context);
```

**API version 3. Main thread.**

The frame registered under `name` and `context`, or `NULL`. Works for the
game's frames (`"ControlLayer"`, `"SinglePlayerButton"`) as well as yours.

### frame_create

```c
tome_frame* (TOME_CALL *frame_create)(tome_mod* mod, const char* name, tome_frame* parent, int32_t priority,
                                      int32_t context);
```

**API version 3. Main thread.**

Creates a frame from the definition `name` as a child of `parent`, which
owns it. The frame and its children are registered with `context`. Returns
`NULL` if:

- the definition doesn't exist (load its FDF first);
- `parent` is `NULL`;
- **a frame with that name and context exists already.** The game can't tell
  two frames with the same name and context apart, and crashes when their
  screen is destroyed, so Tome refuses. Get the existing one with
  `frame_get` instead. This happens when a mod is disabled and enabled again
  on the same screen: its frames are still there, hidden.

Give each copy of a definition its own context, for example one per screen,
so the names never collide.

### frame_set_point

```c
tome_result (TOME_CALL *frame_set_point)(tome_frame* frame, int32_t point, tome_frame* relative,
                                         int32_t relative_point, float x, float y);
```

**API version 3. Main thread.**

Anchors `point` of the frame to `relative_point` of `relative`, offset by
`x`, `y` screen units. It replaces that point's earlier anchor. Points are
`tome_frame_point`, numbered like 1.31's `FRAMEPOINT_*`:

| | left | middle | right |
|-|------|--------|-------|
| top | `TOPLEFT` 0 | `TOP` 1 | `TOPRIGHT` 2 |
| middle | `LEFT` 3 | `CENTER` 4 | `RIGHT` 5 |
| bottom | `BOTTOMLEFT` 6 | `BOTTOM` 7 | `BOTTOMRIGHT` 8 |

(Each prefixed `TOME_FRAMEPOINT_`.) `TOME_ERR_INVALID_ARGUMENT` for a
`NULL` frame or a point out of range.

### frame_set_text

```c
tome_result (TOME_CALL *frame_set_text)(tome_frame* frame, const char* text);
```

**API version 3. Main thread.**

Sets the text of a text frame (FDF `TEXT`). `text` is UTF-8 and is copied;
the game's color codes work. For a text button, set the text of its text
child (`HelloButtonText` above), not the button.

### frame_set_visible

```c
tome_result (TOME_CALL *frame_set_visible)(tome_frame* frame, int32_t visible);
```

**API version 3. Main thread.**

Shows (1) or hides (0) the frame. Showing a frame also shows all its
children, including ones you hid before: hide those again after.

### frame_set_animation

```c
tome_result (TOME_CALL *frame_set_animation)(tome_frame* sprite, const int32_t* tags, int32_t count);
```

**API version 3. Main thread.**

Plays the sequence of a sprite frame's model that matches a set of animation
tags, for example *stand alternate*. Tag ids differ between game builds:
resolve `"AnimTag.<name>"` (a constant in the mapping database) to get each
one. The mapped tags include `stand`, `birth`, `death`, `morph`,
`alternate`.

```c
int32_t tags[2];
tags[0] = (int32_t)tome_resolve(api, "AnimTag.stand");
tags[1] = (int32_t)tome_resolve(api, "AnimTag.alternate");
api->frame_set_animation(sprite, tags, 2);
```

List the tags you use in `"requires"` so Tome doesn't load the mod where
they aren't mapped ([Hooks and mappings](hooks.md)).

## Clicks

### frame_on_click

```c
tome_result (TOME_CALL *frame_on_click)(tome_mod* mod, tome_frame* button, tome_click_fn fn, void* user);

typedef void (TOME_CALL *tome_click_fn)(tome_mod* mod, tome_frame* button, void* user);
```

**API version 3; on every screen and in games since 5 (before that, main
menu buttons with context 0 only). Main thread. Revoked on disable.**

Calls `fn` on the main thread when the button is clicked. Any control
works: FDF `GLUEBUTTON`, `GLUETEXTBUTTON`, `CHECKBOX`, and so on.

- **Register again in each `on_ui` callback.** A screen's buttons are new
  each time it is built.
- **Registering the same button again** replaces its callback.
- `button` must be a frame you got through Tome (`frame_get`,
  `frame_create`), and a control: `TOME_ERR_INVALID_ARGUMENT` otherwise.
- **In games**, a clicked button keeps the keyboard focus, and would take
  the next Enter instead of the chat box. Tome takes the focus back after
  your callback.

## A complete example

From `sdk/examples/hello`: a button on the main menu, the Single Player
screen and in games, with a click counter.

```c
static int clicks;

/* `user` carries the button's create context: one per screen. */
static void TOME_CALL on_hello_clicked(tome_mod* mod, tome_frame* button, void* user) {
    char text[32];
    int32_t context = (int32_t)(intptr_t)user;
    snprintf(text, sizeof(text), "Clicked %d", ++clicks);
    api->frame_set_text(api->frame_get("HelloButtonText", context), text);
}

/* Runs each time one of the screens is built, so the button comes back with it. */
static void TOME_CALL on_screen(tome_mod* mod, int32_t event, void* user) {
    /* A context per screen, so the frame names never collide. */
    int32_t context = event == TOME_UI_MAIN_MENU ? 0 : event;
    tome_frame* parent;
    tome_frame* anchor;
    tome_frame* button;
    float y = 0.05f;
    if (event == TOME_UI_MAIN_MENU) {
        parent = api->frame_get("ControlLayer", 0);
        anchor = api->frame_get("MainMenuFrame", 0);
    } else {
        parent = anchor = api->ui_root(event);
        if (event == TOME_UI_GAME) y = 0.3f; /* above the console, over the map */
    }
    if (!parent || !anchor || api->load_fdf(mod, "ui/hello.fdf") != TOME_OK) return;

    /* After a disable and enable on the same screen, the hidden button is
     * still there: a name and context can only be created once. */
    button = api->frame_get("HelloButton", context);
    if (button) {
        api->frame_set_visible(button, 1);
    } else {
        button = api->frame_create(mod, "HelloButton", parent, 0, context);
    }
    if (!button) return;
    api->frame_set_point(button, TOME_FRAMEPOINT_BOTTOM, anchor, TOME_FRAMEPOINT_BOTTOM, 0.0f, y);
    api->frame_on_click(mod, button, on_hello_clicked, (void*)(intptr_t)context);
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (tome_has_frames(api)) api->on_ui(mod, TOME_UI_MAIN_MENU, on_screen, NULL);
    if (tome_has_events(api)) {
        api->on_ui(mod, TOME_UI_SINGLE_PLAYER, on_screen, NULL);
        api->on_ui(mod, TOME_UI_GAME, on_screen, NULL);
    }
}
```

## Lifetimes and pitfalls

- **Frame pointers die with their screen.** A main menu frame is valid until
  the next `TOME_UI_MAIN_MENU` callback; an in-game frame until the game
  ends. Look frames up again by name in each screen's callback instead of
  keeping pointers.
- **Disabling a mod hides its frames; it doesn't destroy them.** Tome
  removes the mod's UI callbacks and clicks (a click on a disabled mod's
  button does nothing) and hides the frames it created, if the game still
  finds them under their names. They go away with their screen. Frames
  can't be destroyed yet.
- **A name and context can be created once per screen.** See
  `frame_create`.
- **UI shown from code right after the main menu is built** may not show
  until the menu has finished sliding in, about 3 seconds after it was
  built. Tome's own tests wait for the menu to settle before they open
  anything.
- **Don't reload `FrameDef.toc`** (see `load_toc`).
- **Main menu buttons:** any frame on top of the main menu's buttons, even
  an empty one, takes their clicks. Keep your frames small, or away from the
  game's buttons.

## Frames from JASS

Maps can use the same frames through Tome's `BlzGetFrameByName`,
`BlzCreateFrame`, `BlzFrameSetPoint`, `BlzFrameSetText`,
`BlzFrameSetVisible` and `BlzLoadTOCFile` natives, with integer frame ids
instead of 1.31's `framehandle`. See [JASS natives](natives.md#frame-natives).

## Popups

A popup is a title, a message and buttons, shown over whatever screen is
up: the main menu, other menus, or a game. It needs no FDF file. Tome shows
one popup at a time and queues the rest (any mod's and its own), first come
first shown.

### popup

```c
tome_result (TOME_CALL *popup)(tome_mod* mod, const tome_popup* popup, tome_popup_fn fn, void* user,
                               uint32_t* id);

typedef void (TOME_CALL *tome_popup_fn)(tome_mod* mod, uint32_t popup, int32_t choice, void* user);
```

**API version 10 (`tome_has_popups`). Any thread.**

Shows a popup, or queues it behind those already waiting. It stays until
the player picks a button. Then `fn` (may be `NULL`) runs on the main thread
with the id and the index of the chosen option. `*id` (`id` may be `NULL`)
gets the popup's id, for `popup_close`.

The popup is described by a `tome_popup`:

| Field | Type | What it is |
|-------|------|------------|
| `size` | `uint32_t` | `sizeof(tome_popup)` |
| `title` | `const char*` | the title; `NULL` or `""` for none |
| `text` | `const char*` | the message; `NULL` or `""` for none. `\n` starts a new line |
| `options` | `const char* const*` | the buttons' labels |
| `option_count` | `int32_t` | at least 1, as many as needed |
| `default_option` | `int32_t` | the option Enter picks; -1 for none |
| `cancel_option` | `int32_t` | the option Esc picks; -1 for none |

- Strings are UTF-8 and copied: free your buffers when `popup` returns. The
  game's color codes (`|cffRRGGBB ... |r`) work in them.
- **Layout:** up to three short labels share a row. More options stack in a
  column, six to a page, with Previous and Next buttons (and the Left and
  Right keys). A long message is cut after about 16 lines.
- **While it shows,** the popup takes the mouse and the keyboard, except Alt
  combinations (Alt+F4 still works). Mods' keybinds don't run. A game keeps
  running behind it: single player isn't paused.
- **Screen changes:** if the screen changes, the popup moves to the next
  one. The loading screen has none: a popup waits there and shows on the
  next screen.

| Result | When |
|--------|------|
| `TOME_OK` | Shown or queued. |
| `TOME_ERR_INVALID_ARGUMENT` | No options, `size` too small, or `default_option` or `cancel_option` out of range. |
| `TOME_ERR_UNAVAILABLE` | The game's UI isn't ready yet (too early at startup). |

### popup_close

```c
tome_result (TOME_CALL *popup_close)(tome_mod* mod, uint32_t id);
```

**API version 10. Any thread.**

Takes away one of the mod's popups, shown or waiting. Its `fn` runs with
`TOME_POPUP_CLOSED` (-1). `TOME_ERR_INVALID_ARGUMENT` if it's already gone
or another mod's.

**When the mod is disabled,** its popups go away without calling `fn`.

### Example

```c
static void TOME_CALL on_restart_chosen(tome_mod* mod, uint32_t popup, int32_t choice, void* user) {
    if (choice == 0) api->restart_game(mod);
}

static void ask_restart(tome_mod* mod) {
    static const char* const options[] = {"Restart Now", "Later"};
    tome_popup p = {0};
    p.size = sizeof(p);
    p.title = "Restart Required";
    p.text = "Warcraft III closes and starts again with the same command line. Restart now?";
    p.options = options;
    p.option_count = 2;
    p.default_option = 0;
    p.cancel_option = 1;
    api->popup(mod, &p, on_restart_chosen, NULL, NULL);
}
```

### restart_game

```c
tome_result (TOME_CALL *restart_game)(tome_mod* mod);
```

**API version 10. Any thread.**

Restarts Warcraft III: closes it as if the player had (a game in progress
is left, every mod is disabled and unloaded), then starts it again with the
same command line. Ask the player first, for example with a popup.
`TOME_ERR_UNAVAILABLE` without a game window. For a WebAssembly mod it only
asks the player.

Popups and restarting aren't in Tome's end-to-end test yet. Once, a popup
shown right after a click in the Mods menu stayed hidden (1 in 13 tries, cause
unknown); Tome now shows a showing popup again every 250 ms so it can't stay
hidden.

## C++, Rust and WebAssembly

**C++.** Lambdas for `on_ui`, `frame_on_click` and `popup`; `tome::sized<T>()`
makes a zeroed struct with `size` set:

```cpp
mod.call(&tome_api::on_ui, TOME_UI_MAIN_MENU, [mod](int32_t) { add_button(mod); });

tome_result clicked = mod.call(&tome_api::frame_on_click, button, [mod](tome_frame*) {
    mod.log(TOME_LOG_INFO, "clicked");
});

static const char* const options[] = {"Greet", "Close"};
tome_popup popup = tome::sized<tome_popup>();
popup.title = "Hello from C++";
popup.options = options;
popup.option_count = 2;
popup.default_option = 0;
popup.cancel_option = 1;
mod.call(&tome_api::popup, &popup, [mod](uint32_t, int32_t choice) { /* ... */ }, nullptr);
```

The last `nullptr` is the `id` out-parameter.

**Rust.** Frames are `Frame` values with methods; `Tome` has `on_ui`,
`frame(name, context)`, `create_frame`, `ui_root`, `load_fdf`, `load_toc`
and `on_click`. A popup is built with `Popup::new`:

```rust
let button = match tome.frame("HelloRsButton", 0) {
    Some(button) => { let _ = button.set_visible(true); button }
    None => match tome.create_frame("HelloRsButton", parent, 0, 0) {
        Some(button) => button,
        None => return,
    },
};
let _ = button.set_point(FramePoint::TOPLEFT, anchor, FramePoint::TOPLEFT, 0.02, -0.02);
let _ = tome.on_click(button, move |_| tome::info!("clicked"));

let popup = Popup::new("Hello from Rust", "A popup.", &["Greet", "Close"])
    .default_option(0)
    .cancel_option(1);
let _ = tome.popup(&popup, move |choice| {
    if choice == Some(0) { /* Greet */ }
});
```

The popup callback gets `None` for `TOME_POPUP_CLOSED`.

**WebAssembly.** Frames are `tome_frame_t` handles (a name and context,
looked up again on every use), so a frame that's gone makes the call fail
instead of touching freed memory. `tome_popup(title, text, options, count,
default_option, cancel_option, fn, user, &id)` takes the fields as
arguments.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `on_ui` | 3 (all screens: 5) | Calls a function every time a screen is built |
| `load_fdf` | 3 | Loads an FDF file from the mod's folder |
| `load_toc` | 3 | Loads a TOC file from the game's archives |
| `frame_get` | 3 | A frame by name and create context |
| `frame_create` | 3 | Creates a frame from a definition |
| `frame_set_point` | 3 | Anchors a point of a frame |
| `frame_set_text` | 3 | Sets a text frame's text |
| `frame_set_visible` | 3 | Shows or hides a frame and its children |
| `frame_set_animation` | 3 | Plays a sprite frame's animation |
| `frame_on_click` | 3 (all screens: 5) | Calls a function when a button is clicked |
| `ui_root` | 5 | The root frame of a screen |
| `popup` | 10 | Shows a popup |
| `popup_close` | 10 | Takes away one of the mod's popups |
| `restart_game` | 10 | Restarts Warcraft III |
