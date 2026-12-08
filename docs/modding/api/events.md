# Events

Events tell a mod what happens in the game: a map loads, a game starts or
ends, a frame is drawn, a unit dies, a player chats. A mod subscribes with
`on_event`, and Tome calls the handler each time the event fires.

Tome sees these events from its own hooks on the game's functions, so they
work on any map, whether or not the map's script listens for them, and
without the map's cooperation.

## on_event

```c
tome_result (TOME_CALL *on_event)(tome_mod* mod, int32_t event, tome_event_fn fn, void* user);

typedef void (TOME_CALL *tome_event_fn)(tome_mod* mod, const tome_event_info* info, void* user);
```

**API version 5. Any thread. Revoked on disable.**

Calls `fn` whenever `event` (a `tome_event`) happens.

- Handlers run on the game's main thread, in the order they were registered
  (across all mods).
- One handler can serve several events: `info->event` says which one fired.
- There's no function to unsubscribe. A registration lasts until the mod is
  disabled. To stop reacting earlier, check a flag of your own in the
  handler.
- `info` and everything it points to (strings, units) is valid during the
  call only. Copy what you want to keep.

| Result | When |
|--------|------|
| `TOME_OK` | Registered. |
| `TOME_ERR_INVALID_ARGUMENT` | `mod` or `fn` is `NULL`, or `event` isn't an event this Tome knows (an event from a newer API version on an older Tome). |
| `TOME_ERR_UNAVAILABLE` | Tome's event hooks aren't installed (a game build where they couldn't be). |

```c
TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    api->on_event(mod, TOME_EVENT_MAP_LOAD, on_game_event, NULL);
    api->on_event(mod, TOME_EVENT_GAME_START, on_game_event, NULL);
    api->on_event(mod, TOME_EVENT_GAME_END, on_game_event, NULL);
}

static void TOME_CALL on_game_event(tome_mod* mod, const tome_event_info* info, void* user) {
    if (info->event == TOME_EVENT_GAME_END) {
        tome_logf(api, mod, TOME_LOG_INFO, "game end: %s (%s) after %.1f s of game time",
                  info->map_name, info->map_path, info->game_time);
    }
}
```

Events arrived in three groups. Check for the group before you register
its events, or `on_event` refuses them on an older Tome:

| Group | API version | Check |
|-------|-------------|-------|
| Map load, game start and end, ticks | 5 | `tome_has_events` |
| Selection, chat, pause, unit and item events, results, saved games | 8 | `tome_has_units` |
| Spells, damage, keys, dialogs, deaths of destructables and items, units created and removed, experience, resources, day and night | 12 | `tome_has_more_events` |
| `TOME_EVENT_MODS_CHANGED` | 20 | `tome_has_mod_list` |

## tome_event_info

Every handler gets one `tome_event_info`. Which fields an event fills is
listed with each event below; the others are 0, `NULL` or `""`.

The struct grew with the API (fields from versions 8, 12 and 13). Check
`info->size` before you read a field newer than the oldest Tome you support:

```c
if (info->size >= offsetof(tome_event_info, amount) + sizeof(info->amount)) {
    /* API version 12 fields are there */
}
```

| Field | Type | Filled by |
|-------|------|-----------|
| `size` | `uint32_t` | always: the size Tome filled |
| `event` | `int32_t` | always: the `tome_event` |
| `map_name`, `map_path` | `const char*` | MAP_LOAD, GAME_START, GAME_END: e.g. `"Dustwallow Keys"`, `"Maps\(10)DustwallowKeys.w3m"` |
| `delta` | `double` | TICK: real seconds since the previous tick (0 for the first). GAME_TICK: game seconds this step advances |
| `frame` | `uint32_t` | TICK: frames drawn so far, from 1 |
| `game_time` | `double` | GAME_TICK, GAME_END: seconds of game time since the game started or the saved game was loaded |
| `map_description` (8) | `const char*` | MAP_LOAD, GAME_START, GAME_END |
| `units`, `unit_count`, `leader` (8) | | SELECTION: the selected units (at most 12) and the index of the active one, or -1 |
| `player`, `player_name` (8) | `int32_t`, `const char*` | the player an event is about: a slot from 0 (Player 1); -1 and `""` for a trigger or the game |
| `text`, `recipient` (8) | | CHAT: the message and who it went to (`tome_chat_recipient`) |
| `unit`, `other`, `third` (8) | `const tome_unit*` | unit events: the unit, the other unit involved, a third one (see each event) |
| `item` (8) | `void*` | item events, orders on an item: the game's item object |
| `object_id`, `object_name` (8) | `uint32_t`, `const char*` | the type an event is about: a research, item, unit type or ability, e.g. `'Rhme'`, and its name in the game's language |
| `level` (8) | `int32_t` | HERO_LEVEL, HERO_XP: the new level. HERO_SKILL: the skill's level |
| `save_name` (8) | `const char*` | GAME_SAVE, GAME_LOADED |
| `order_id`, `order_type`, `x`, `y` (8) | | UNIT_ORDER; `x`, `y` also for spells' target points |
| `amount` (12) | `double` | UNIT_DAMAGED: the damage. HERO_XP: the experience gained. PLAYER_RESOURCE: the new value. DAY, NIGHT: the time of day |
| `destructable` (12) | `void*` | a destructable an event is about |
| `item_handle`, `destructable_handle` (12) | `uint32_t` | JASS handle ids of `item` and `destructable`, if the map script has one |
| `key`, `pressed` (12) | `int32_t` | ARROW_KEY |
| `dialog`, `button` (12) | `uint32_t` | DIALOG_CLICK: JASS handle ids |
| `resource`, `previous` (12) | | PLAYER_RESOURCE: which one, and the value before |
| `script_shadows` (13) | `uint32_t` | MAP_LOAD, GAME_START, GAME_END: see [The memhack pattern](#the-memhack-pattern) |

### tome_unit

Unit events and the selection describe units as `tome_unit`s:

| Field | Type | What it is |
|-------|------|------------|
| `size` | `uint32_t` | `sizeof(tome_unit)` as Tome knows it |
| `object` | `void*` | the game's unit object: the same unit keeps the same pointer while it exists, so you can compare it; don't keep it ([Game objects](objects.md)) |
| `handle` | `uint32_t` | the unit's JASS handle id if the map script has one, else 0. Tome never makes one: a handle made on one computer only would shift every later handle id there and desync a multiplayer game |
| `type_id` | `uint32_t` | the unit type, e.g. `'hpea'`; `tome_type_code` turns it into `"hpea"` |
| `name` | `const char*` | the type's name in the game's language, e.g. `"Peasant"` |
| `owner` | `int32_t` | the owner's player slot (0 = Player 1) |
| `flags` | `uint32_t` | `TOME_UNIT_STRUCTURE`, `TOME_UNIT_HERO`, `TOME_UNIT_DEAD` |

```c
/* "Footman (hfoo) of player 1" */
static const char* unit_text(const tome_unit* u, char* buffer, size_t size) {
    char code[5];
    if (!u) return "nobody";
    snprintf(buffer, size, "%s (%s) of player %d", u->name, tome_type_code(u->type_id, code), (int)u->owner + 1);
    return buffer;
}
```

## When events fire

### A game, from start to end

Every way into a game goes through the same steps: single player from the
menus, a map started with `-loadfile`, a LAN game, a saved game, a replay.

1. **`TOME_EVENT_MAP_LOAD`** when the loading screen appears. The map's
   natives are bound, but its script hasn't run yet. The script is already
   compiled (`war3map.j`, `common.j` and `Blizzard.j` were read when the map
   was picked); none of the map's other files have been read. Mods' asset
   changes with `"reload": "map"` apply right before this.
2. **`TOME_EVENT_UNIT_CREATED`** for each unit placed on the map, while it
   loads. Unit events in general fire from the loading screen on, because
   the map's script sets units up while loading.
3. For a saved game: **`TOME_EVENT_GAME_LOADED`** with `save_name`.
4. **`TOME_EVENT_GAME_START`** once loading has finished and the game runs.
   The `TOME_UI_GAME` callbacks ([Frames and popups](ui.md)) have run right
   before.
5. **`TOME_EVENT_GAME_TICK`** for every step of the simulation, and
   gameplay events as they happen.
6. **`TOME_EVENT_GAME_END`** when the player leaves the game: quitting to the
   menus, loading another map, or exiting the program. Exactly once per
   `GAME_START`, before the game is torn down. Not when the process is killed
   or crashes.

**A mod enabled mid-game.** A `GAME_START` handler registered while a game
is running (the player turned the mod on from the Mods menu, or with `/tome
enable`) is called once for that game, on the main thread, right after
`tome_mod_enable` returns. Other events start arriving. To learn the
current state, ask for it: `selection()` for the selection, the [game
object](objects.md) functions for the rest.

### Two clocks

| | `TOME_EVENT_TICK` | `TOME_EVENT_GAME_TICK` |
|-|-------------------|------------------------|
| Follows | the screen: once per frame drawn | the game's simulation: once per step |
| Where | menus, loading screens, games | games only |
| Paused game | keeps firing | stops |
| Game speed | doesn't change it | follows it |
| Fields | `delta` (real seconds since the last frame), `frame` | `delta` (game seconds of this step), `game_time` |
| Use it for | UI, animations | gameplay, anything that must match on every player's computer |

In 1.27b a game step is 0.005 s of game time: 200 steps a second at normal
speed. `game_time` is counted in whole microseconds, so it is the same on
every player's computer.

Tome only does the work of either tick while at least one handler is
registered. Both are hot paths: see [Logging and
performance](logging.md#hot-events). For code that should run every so
often rather than every tick, use a timer (`timer_start`, API version 19,
[Multiplayer and sync](multiplayer.md)).

```c
static void TOME_CALL on_tick(tome_mod* mod, const tome_event_info* info, void* user) {
    /* Once, to show the tick runs; it fires every frame. */
    if (++ticks == 100) tome_logf(api, mod, TOME_LOG_INFO, "100 ticks (frame %u)", (unsigned)info->frame);
}
```

### Unit events and multiplayer

Unit, item and player events run inside the game's simulation, the same
way on every player's computer, for every player's units, whether or not
the map listens. Reading the game from them is safe. **Changing** the game
from them on one computer only (a mod some players don't have, or a choice
only one player made) desyncs a multiplayer game. A mod that changes the
game must be `"sync": "required"` ([Multiplayer and sync](multiplayer.md)).

Local events differ per computer: `TICK`, `SELECTION` (the local player's
own), and anything from clicks, keybinds and popups. Don't change the game
from those.

## The events

The table lists every event with its value, the API version it arrived in,
the fields it fills, and whether Tome's end-to-end test has seen it fire in
the game ("yes"), or it's mapped but not yet seen in a test ("not yet").
Events not yet seen are expected to work the same way as their tested
neighbors, but nobody has watched them fire.

### Maps, games and frames

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_MAP_LOAD` | 1 | 5 | `map_name`, `map_path`, `map_description`, `script_shadows` | yes |
| `TOME_EVENT_GAME_START` | 2 | 5 | `map_name`, `map_path`, `map_description`, `script_shadows` | yes |
| `TOME_EVENT_GAME_END` | 3 | 5 | `map_name`, `map_path`, `map_description`, `game_time`, `script_shadows` | yes |
| `TOME_EVENT_TICK` | 4 | 5 | `delta`, `frame` | yes |
| `TOME_EVENT_GAME_TICK` | 5 | 5 | `delta`, `game_time` | yes |
| `TOME_EVENT_LEVEL_END` | 63 | 12 | none: the current level ends (`ChangeLevel`, a script's `LoadGame`, a restart), before the game is torn down | yes (a script's `LoadGame`) |
| `TOME_EVENT_MODS_CHANGED` | 70 | 20 | none: see [Other mods](other-mods.md) | yes |

`TOME_EVENT_MODS_CHANGED` fires on any screen when what `list_mods`
returns has changed: a mod was installed, removed, updated, turned on or
off, allowed, or stopped by an error. It also fires right after the change
that enabled the listening mod itself, including Tome's first look at
startup (once the game's window is up: `list_mods` returns nothing yet in
the first `tome_mod_enable`).

### The local player

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_SELECTION` | 6 | 8 | `units`, `unit_count`, `leader` | yes |
| `TOME_EVENT_CHAT` | 7 | 8 | `player`, `player_name`, `text`, `recipient` | yes (single player, LAN) |
| `TOME_EVENT_PAUSE` | 8 | 8 | `player` (-1 for a trigger or the game) | yes (Esc menu, `PauseGame`); a LAN player's pause not yet |
| `TOME_EVENT_RESUME` | 9 | 8 | `player` | yes |

- **SELECTION** fires when the local player's selection changes, however it
  happened (clicks, drag boxes, control groups, Tab, triggers, a selected
  unit dying), including to nothing. Tome checks once per frame, in games
  only. A handler registered mid-game hears of the next change; read the
  current selection with `selection()` (below). Only the local player's
  selection: the game doesn't share it with other players' computers.
- **CHAT** fires when a player's chat message is shown in the message
  area, the local player's own included. `recipient` is
  `TOME_CHAT_ALL`, `TOME_CHAT_ALLIES`, `TOME_CHAT_OBSERVERS` or
  `TOME_CHAT_PRIVATE`. Lines with a chat command (`/tome`, a mod's) aren't
  sent, so they don't show and don't fire this event. Chat in replays and in
  lobby or Battle.net chat isn't covered.
- **PAUSE**, **RESUME** fire when the game is paused (a player's pause, the
  Esc menu in single player, a trigger's `PauseGame`) or resumed.

### Units

All of these fill `unit`; `other` and `third` where the event says.

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_UNIT_DEATH` | 10 | 8 | `other` = the killer (`NULL` if none) | yes |
| `TOME_EVENT_UNIT_TRAINED` | 11 | 8 | `unit` = the new unit, `other` = the building | yes |
| `TOME_EVENT_CONSTRUCTION_FINISHED` | 12 | 8 | | yes |
| `TOME_EVENT_UPGRADE_FINISHED` | 13 | 8 | `unit` with its new type | yes |
| `TOME_EVENT_RESEARCH_FINISHED` | 14 | 8 | `unit` = where, `object_id`, `object_name` = the research | not yet |
| `TOME_EVENT_HERO_LEVEL` | 15 | 8 | `level` | yes |
| `TOME_EVENT_UNIT_SUMMONED` | 16 | 8 | `unit` = the summoned unit, `other` = the summoner | yes |
| `TOME_EVENT_UNIT_ATTACKED` | 25 | 8 | `unit` = the target, `other` = the attacker | yes |
| `TOME_EVENT_UNIT_RESCUED` | 26 | 8 | `other` = the rescuer | not yet |
| `TOME_EVENT_CONSTRUCTION_STARTED` | 27 | 8 | | yes |
| `TOME_EVENT_CONSTRUCTION_CANCELLED` | 28 | 8 | | not yet |
| `TOME_EVENT_UPGRADE_STARTED` | 29 | 8 | `object_id` = the type it upgrades to | yes |
| `TOME_EVENT_UPGRADE_CANCELLED` | 30 | 8 | `object_id` | not yet |
| `TOME_EVENT_TRAINING_STARTED` | 31 | 8 | `object_id` = the unit type | yes |
| `TOME_EVENT_TRAINING_CANCELLED` | 32 | 8 | `object_id` | yes |
| `TOME_EVENT_RESEARCH_STARTED` | 33 | 8 | `object_id` = the research | not yet |
| `TOME_EVENT_RESEARCH_CANCELLED` | 34 | 8 | `object_id` | not yet |
| `TOME_EVENT_HERO_SKILL` | 35 | 8 | `object_id` = the ability, `level` = its level | yes |
| `TOME_EVENT_HERO_REVIVABLE` | 36 | 8 | a dead hero can be revived | yes |
| `TOME_EVENT_HERO_REVIVE_STARTED` | 37 | 8 | | yes (`ReviveHero`); at an altar not yet |
| `TOME_EVENT_HERO_REVIVE_CANCELLED` | 38 | 8 | | not yet |
| `TOME_EVENT_HERO_REVIVED` | 39 | 8 | | yes (`ReviveHero`) |
| `TOME_EVENT_UNIT_ORDER` | 40 | 8 | `order_id`, `order_type`, `x`, `y`; the target as `other`, `item` or (12) `destructable` | yes (all three kinds) |
| `TOME_EVENT_UNIT_LOADED` | 41 | 8 | `other` = the transport | yes |
| `TOME_EVENT_UNIT_SOLD` | 42 | 8 | `unit` = the unit sold, `other` = the shop, `third` = the buyer | not yet |
| `TOME_EVENT_UNIT_OWNER_CHANGED` | 45 | 8 | `unit` with its new owner, `player` = the previous owner | yes |
| `TOME_EVENT_SPELL_CHANNEL` | 46 | 12 | see below | not checked |
| `TOME_EVENT_SPELL_CAST` | 47 | 12 | see below | yes |
| `TOME_EVENT_SPELL_EFFECT` | 48 | 12 | see below | yes |
| `TOME_EVENT_SPELL_FINISH` | 49 | 12 | see below | not checked |
| `TOME_EVENT_SPELL_END_CAST` | 50 | 12 | see below | yes |
| `TOME_EVENT_UNIT_DAMAGED` | 51 | 12 | `unit` = the target, `other` = the source (`NULL` if none), `amount` | yes |
| `TOME_EVENT_UNIT_ACQUIRED_TARGET` | 52 | 12 | the target as `other`, `item` or `destructable` | yes |
| `TOME_EVENT_UNIT_DECAY` | 53 | 12 | a dead unit's corpse began to decay | yes |
| `TOME_EVENT_UNIT_DETECTED` | 54 | 12 | `player` = the detecting player | not yet |
| `TOME_EVENT_UNIT_HIDDEN` | 55 | 12 | `player` (the game's `EVENT_PLAYER_UNIT_HIDDEN`) | not yet |
| `TOME_EVENT_UNIT_CREATED` | 64 | 12 | see below | yes |
| `TOME_EVENT_UNIT_REMOVED` | 65 | 12 | `RemoveUnit`, abilities that replace units; not a corpse finishing its decay | yes (`RemoveUnit`) |
| `TOME_EVENT_HERO_XP` | 66 | 12 | `amount` = the experience gained, `level` = the level after it | yes |

- **Orders** (`UNIT_ORDER`) come from players, the AI and triggers.
  `order_id` is the game's number for the order (851986 is move; JASS
  `OrderId2String` names them). `order_type` is `TOME_ORDER_IMMEDIATE` (no
  target: stop, hold position, train), `TOME_ORDER_POINT` (`x`, `y`) or
  `TOME_ORDER_TARGET` (a unit in `other`, an item in `item`, or since API
  version 12 a destructable in `destructable`; `x`, `y` are the target's
  position when the game records it, else 0, 0).
- **Spells** (`SPELL_*`): the unit began channeling a spell, began casting
  it, the spell took effect, finished, or the unit stopped casting (finished
  or not). `unit` is the caster, `object_id` and `object_name` the ability;
  the target is in `other` (a unit), `item` or `destructable`, else none;
  `x`, `y` is the target point (0, 0 for spells without one). Item abilities
  count too: drinking a potion casts its ability.
- **Damage** (`UNIT_DAMAGED`) fires before the unit's life goes down.
- **Unit created** (`UNIT_CREATED`) fires for units made by a script,
  training, a summon, or the map as it loads. `unit->handle` is usually 0
  here: the event comes while the game creates the unit, before a script's
  `CreateUnit` gets its handle. Compare `unit->object` in later events
  instead.
- `UNIT_ATTACKED`, `UNIT_ORDER` and `UNIT_DAMAGED` are frequent in fights,
  and the AI and creeps give orders too. Keep their handlers cheap.

### Items and destructables

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_ITEM_PICKUP` | 17 | 8 | `unit`, `item`, `object_id`, `object_name` = the item's type; also when an item is given to the unit | yes |
| `TOME_EVENT_ITEM_DROP` | 18 | 8 | same; also when the unit loses an item | yes |
| `TOME_EVENT_ITEM_USE` | 19 | 8 | same | yes |
| `TOME_EVENT_ITEM_SOLD` | 43 | 8 | `unit` = the shop, `other` = the buyer, `item` | not yet |
| `TOME_EVENT_ITEM_PAWNED` | 44 | 8 | `unit` = the seller, `other` = the shop, `item` | not yet |
| `TOME_EVENT_DESTRUCTABLE_DEATH` | 58 | 12 | `destructable`, `destructable_handle`, `object_id`, `object_name` | yes |
| `TOME_EVENT_ITEM_DEATH` | 59 | 12 | `item`, `item_handle`, `object_id`, `object_name`; its life ran out, not used up or removed | yes |

### Players

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_PLAYER_VICTORY` | 20 | 8 | `player`, `player_name` | yes (melee) |
| `TOME_EVENT_PLAYER_DEFEAT` | 21 | 8 | `player`, `player_name` | not yet |
| `TOME_EVENT_PLAYER_LEFT` | 22 | 8 | `player`, `player_name` | not yet |
| `TOME_EVENT_ESC_PRESSED` | 56 | 12 | `player`, `player_name` | yes |
| `TOME_EVENT_ARROW_KEY` | 57 | 12 | `player`, `player_name`, `key`, `pressed` | yes |
| `TOME_EVENT_DIALOG_CLICK` | 60 | 12 | `player`, `player_name`, `dialog`, `button` | yes |
| `TOME_EVENT_SKILL_MENU` | 61 | 12 | `player`, `player_name` | yes |
| `TOME_EVENT_BUILD_MENU` | 62 | 12 | `player`, `player_name` | yes |
| `TOME_EVENT_PLAYER_RESOURCE` | 67 | 12 | `player`, `player_name`, `resource`, `amount`, `previous` | yes (gold) |

- **Results:** victory, defeat and leaving fire once per player and game.
- **Esc** (`ESC_PRESSED`, the JASS `EVENT_PLAYER_END_CINEMATIC`) fires for
  every player's press on every computer, in a cinematic or not.
- **Arrow keys** (`ARROW_KEY`): `key` is `TOME_ARROW_LEFT`, `RIGHT`, `DOWN`
  or `UP`, `pressed` 1 or 0. The game only sends a player's arrow keys while
  the map listens for them. For the local player's keys on any map, use a
  [keybind](keybinds.md).
- **Dialogs** (`DIALOG_CLICK`): a player clicked a button of a
  `DialogCreate` dialog; `dialog` and `button` are their JASS handle ids.
- **Skill and build menus**: a player opened a hero's skill menu or a
  worker's build menu on the command card.
- **Resources** (`PLAYER_RESOURCE`): `resource` is `TOME_RESOURCE_GOLD`,
  `LUMBER`, `FOOD_CAP` (food provided) or `FOOD_USED`. Tome compares each
  player's values every game tick while a handler is registered, so several
  changes within one tick come as one. The first reading after a game
  starts, or after a mod starts listening, sets the baseline without an
  event.

### Day and night

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_DAY` | 68 | 12 | `amount` = the time of day in hours | yes |
| `TOME_EVENT_NIGHT` | 69 | 12 | `amount` | yes |

The time of day passed 6:00 (day) or 18:00 (night), or a script set it
across one. Checked every game tick.

### Saved games

| Event | Value | API | Fields | Seen in tests |
|-------|---|-----|--------|---------------|
| `TOME_EVENT_GAME_SAVE` | 23 | 8 | `save_name` | yes (the script's `SaveGame`); the Esc menu's Save Game not yet |
| `TOME_EVENT_GAME_LOADED` | 24 | 8 | `save_name` | yes (the script's `LoadGame`); the Load Saved Game screen not yet |

A mod that keeps state for a game can save it with the game:

- On **GAME_SAVE**, the game is about to be saved: write your state for that
  save now, for example to a file named after it in `config_dir`
  ([Files and folders](files.md)).
- On **GAME_LOADED**, a saved game was loaded: read your state for it. Then
  `GAME_START` follows. `game_time` counts from the load.

## Where events have been tested

Tome's events are verified in single player games (from the menus and with
`-loadfile`), in hosted LAN games, with saved games, and in replays. Not
tested: joining another host's game, Battle.net games, and chat in replays.
Events marked "not yet" in the tables are mapped on every game version Tome
supports, but haven't been seen to fire in a test. If you rely on one,
check it in the game and report what you find.

Not covered at all: hovering over units, alliance changes, buffs and
missiles, a corpse that finishes decaying, regions and ranges, timers of the
map's own (use Tome's timers), and the synced selection events
(`EVENT_PLAYER_UNIT_SELECTED`: the game only shares a selection while a
trigger listens).

## The selection

```c
int32_t (TOME_CALL *selection)(tome_unit* units, uint32_t unit_size, int32_t max, int32_t* leader);

static inline int32_t tome_get_selection(const tome_api* api, tome_unit* units, int32_t max, int32_t* leader);
```

**API version 8 (`tome_has_units`). Main thread.**

The local player's current selection. Fills up to `max` units, sets
`*leader` (may be `NULL`) to the index of the active unit or -1, and returns
how many units are selected (possibly more than `max`). Returns 0 outside a
game. The names stay valid until the game ends. Pass `sizeof(tome_unit)` as
`unit_size`, or use `tome_get_selection`, which does.

```c
tome_unit selected[12];
int32_t leader = -1;
if (tome_get_selection(api, selected, 12, &leader) > 0) {
    const tome_unit* u = &selected[leader >= 0 ? leader : 0];
    tome_logf(api, mod, TOME_LOG_INFO, "selected: %s", u->name);
}
```

The selection is local: each player has their own. Don't change the game
from it in a multiplayer game.

## The memhack pattern

Some maps read and write the game's memory from JASS by declaring a local
variable with the name of a global and another type. Tome's built-in guard
stops this from working, so such a map doesn't load. A mod can see whether a map tries it:

- `info->script_shadows` (API version 13) in MAP_LOAD, GAME_START and
  GAME_END: how many such locals the map script has. Nonzero only says the
  map tries it.
- `map_script_shadows` lists them:

```c
int32_t (TOME_CALL *map_script_shadows)(tome_script_shadow* out, uint32_t item_size, int32_t max);
```

**API version 13 (`tome_has_script_shadows`). Main thread.** Fills up to
`max` entries (use `tome_get_map_script_shadows`, which passes the size) and
returns how many there are; 0 before the first map load. Each
`tome_script_shadow` has the local's `name`, `local_type`, `global_type` and
`line` in `war3map.j`. The strings stay valid until the next map loads.

```c
if (info->event == TOME_EVENT_MAP_LOAD && tome_has_script_shadows(api) &&
    info->size >= offsetof(tome_event_info, script_shadows) + sizeof(info->script_shadows) &&
    info->script_shadows > 0) {
    tome_script_shadow first;
    tome_get_map_script_shadows(api, &first, 1);
    tome_logf(api, mod, TOME_LOG_INFO, "local %s %s on line %d shadows a global %s",
              first.local_type, first.name, (int)first.line, first.global_type);
}
```

## C++, Rust and WebAssembly

**C++.** Pass a lambda; it gets the callback's arguments without `user`, with
or without the leading `tome_mod*`:

```cpp
mod.call(&tome_api::on_event, TOME_EVENT_UNIT_DEATH, [mod](const tome_event_info* info) {
    char code[5];
    if (!info->unit) return;
    mod.log(TOME_LOG_INFO, "%s (%s) died", info->unit->name, tome_type_code(info->unit->type_id, code));
});
```

`tome::has_field(info, &tome_event_info::amount)` checks `size` for a field.

**Rust.** `Event` has a constant per event (`Event::MAP_LOAD`,
`Event::UNIT_DEATH`, ...). The handler gets an `EventInfo` whose methods
check `size` for you and return a default for a field the running Tome
didn't fill: `map_name()`, `frame()`, `unit()` (an `Option<Unit>`),
`units()`, `leader()`, `amount()` and so on.

```rust
let _ = tome.on_event(Event::UNIT_DEATH, |info| {
    if let Some(unit) = info.unit() {
        let killer = info.other().map(|k| k.to_string()).unwrap_or_else(|| "nobody".into());
        tome::info!("{unit} died, killed by {killer}");
    }
});
```

`Tome::selection()` returns the selected units and the leader's index.

**WebAssembly.** `tome_on_event(event, fn, user)`; the handler gets a
`tome_wasm_event` with the same fields, where units are `tome_wasm_unit`s and
`object`, `item` and `destructable` are handles instead of pointers.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `on_event` | 5 | Calls a handler whenever an event happens |
| `selection` | 8 | The local player's current selection |
| `map_script_shadows` | 13 | The current map's locals that shadow globals |
