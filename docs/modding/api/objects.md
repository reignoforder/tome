# Game objects

Units, items, destructables and players are the game's own objects. Since
API version 16 a mod can read and change them by property name, list them,
turn JASS handle ids into objects and back, and call any JASS native by
name. Tome checks each object before it touches it, so a unit that died
and was removed fails the call instead of crashing the game.

The same code works on every game version Tome maps (1.21b to 1.27b):
Tome calls the functions the JASS natives call, found on each build.

| Function | API version | Thread |
|----------|-------------|--------|
| `object_type` | 16 | main |
| `object_of` | 16 | main |
| `handle_of` | 16 | main |
| `player_object` | 16 | main |
| `unit_info` | 16 | main |
| `get_property`, `get_keyed_property` | 16 | main |
| `set_property`, `set_keyed_property` | 16 | main |
| `list_objects` | 16 | main |
| `jass_call` | 16 | main, in a game |
| `host_player` | 17 | main |

Check for them with `tome_has_objects(api)` and `tome_has_host_player(api)`.
"Main" means the game's main thread: Tome's callbacks (events, commands,
timers, natives) run there; hook handlers may not.

## Where objects come from

Objects are passed as `void*`. You get them from:

- events: `tome_unit.object` in `info->unit`, `info->other`, `info->third`
  and the selection; `info->item` and `info->destructable`
  ([Events](events.md));
- `selection()` and `unit_info`;
- `object_of(handle)` for a JASS handle id;
- `player_object(slot)` for a player;
- `list_objects` for every object of a kind.

## Checking an object

```c
int32_t (TOME_CALL *object_type)(const void* object);
```

Returns what `object` is right now (`tome_object_type`):

| Value | Meaning |
|-------|---------|
| `TOME_OBJECT_NONE` | `NULL`, gone, or not an object Tome knows |
| `TOME_OBJECT_UNIT` | a unit |
| `TOME_OBJECT_ITEM` | an item |
| `TOME_OBJECT_DESTRUCTABLE` | a destructable |
| `TOME_OBJECT_PLAYER` | a player |
| `TOME_OBJECT_OTHER` | another handle's object (trigger, timer, group...); only from `object_of` |

Every function on this page runs the same check on the objects it's given:
the object's class, and that the game still counts it as alive. An object
that's gone, or of the wrong kind, fails the call with
`TOME_ERR_INVALID_ARGUMENT`.

**Don't keep pointers for long.** An object keeps its pointer while it
exists, but the check reads that pointer: once a unit is removed, its
memory can be reused for a new object. To follow an object over time, keep
its JASS handle id (`handle_of`, then `object_of` when you need it again),
where the map script has one, and get pointers again from events and the
selection.

## Handles and objects

```c
void* (TOME_CALL *object_of)(tome_jass_handle handle, int32_t* type);
tome_jass_handle (TOME_CALL *handle_of)(const void* object);
void* (TOME_CALL *player_object)(int32_t slot);
```

- **`object_of`** returns the object a JASS handle id stands for, or `NULL`
  if it isn't a live handle. `*type` (may be `NULL`) gets its
  `tome_object_type`. Tome checks the id against the game's handle table
  and its reference count.
- **`handle_of`** returns the handle id the map script has for a unit,
  item, destructable or player, or 0. It never makes one: a handle made on
  one computer only would shift every later handle id there and desync a
  multiplayer game. A unit has a handle once the script created it or got
  it from an event or a group; not yet in `TOME_EVENT_UNIT_CREATED`.
- **`player_object`** returns the player in a slot (0 = Player 1, up to 15
  for the neutral players), or `NULL` outside a game.

From `sdk/examples/hello/hello.c`:

```c
handle = api->handle_of(unit);
tome_logf(api, mod, TOME_LOG_INFO, "/helloobj: handle 0x%x, back to the unit: %s", (unsigned)handle,
          ok(handle && api->object_of(handle, &type) == unit && type == TOME_OBJECT_UNIT));
```

## Describing a unit

```c
tome_result (TOME_CALL *unit_info)(const void* unit, tome_unit* out, uint32_t unit_size);
```

Fills a `tome_unit` as `selection()` does: `object`, `handle`, `type_id`
(`'hpea'`), `name` in the game's language, `owner` (slot) and `flags`
(`TOME_UNIT_STRUCTURE`, `TOME_UNIT_HERO`, `TOME_UNIT_DEAD`). Use the helper,
which passes the size:

```c
tome_unit info;
if (tome_get_unit_info(api, unit, &info) == TOME_OK) {
    char code[5];
    tome_logf(api, mod, TOME_LOG_INFO, "%s (%s), player %d", info.name, tome_type_code(info.type_id, code),
              (int)info.owner);
}
```

`TOME_ERR_INVALID_ARGUMENT` if it isn't a live unit. The name stays valid
until the game ends.

## Properties

```c
tome_result (TOME_CALL *get_property)(const void* object, int32_t property, double* value);
tome_result (TOME_CALL *set_property)(tome_mod* mod, void* object, int32_t property, double value);
tome_result (TOME_CALL *get_keyed_property)(const void* object, int32_t property, uint32_t key, double* value);
tome_result (TOME_CALL *set_keyed_property)(tome_mod* mod, void* object, int32_t property, uint32_t key,
                                            double value);
```

Every value is a `double`. `set_property` changes a property as its JASS
native would; integers are rounded toward zero. `tome_property_value(api,
object, property, fallback)` returns the value, or `fallback` if it can't
be read.

| Result | When |
|--------|------|
| `TOME_OK` | Done. |
| `TOME_ERR_INVALID_ARGUMENT` | The object is gone or doesn't have the property; a set on a property that can only be read; a value that isn't a finite number; a missing key (0) for a property that needs one, or a key for one that takes none. |
| `TOME_ERR_UNAVAILABLE` | This build doesn't map the property; or a set in a multiplayer game or replay by a mod that isn't `"sync": "required"` (below). |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |

### The list

The name is what `"requires"` takes (`"property:mana"`). "Heroes" means
units that are heroes; other units fail with `TOME_ERR_INVALID_ARGUMENT`.

| Property | Name | On | Access | Notes |
|----------|------|----|--------|-------|
| `TOME_PROPERTY_LIFE` | `life` | units, items, destructables | get, set | Set to 0 or less kills, like `SetWidgetLife`. |
| `TOME_PROPERTY_MAX_LIFE` | `max_life` | units | get | |
| `TOME_PROPERTY_MANA` | `mana` | units | get, set | |
| `TOME_PROPERTY_MAX_MANA` | `max_mana` | units | get | |
| `TOME_PROPERTY_X` | `x` | units, items, destructables | get; set on units | Like `SetUnitX`: no pathing check. |
| `TOME_PROPERTY_Y` | `y` | units, items, destructables | get; set on units | |
| `TOME_PROPERTY_MOVE_SPEED` | `move_speed` | units | get, set | Does nothing for a unit that can't move. |
| `TOME_PROPERTY_LEVEL` | `level` | units | get | A hero's level; the unit type's level for others. |
| `TOME_PROPERTY_TYPE_ID` | `type_id` | units, items, destructables | get | `'hpea'`; `tome_type_code` makes `"hpea"`. |
| `TOME_PROPERTY_OWNER` | `owner` | units | get | The owner's slot, 0 = Player 1. |
| `TOME_PROPERTY_CHARGES` | `charges` | items | get | |
| `TOME_PROPERTY_SLOT` | `slot` | players | get | 0 = Player 1. |
| `TOME_PROPERTY_GOLD` | `gold` | players | get, set | |
| `TOME_PROPERTY_LUMBER` | `lumber` | players | get, set | |
| `TOME_PROPERTY_FOOD_CAP` | `food_cap` | players | get, set | Food provided, as `GetPlayerState` says. |
| `TOME_PROPERTY_FOOD_USED` | `food_used` | players | get, set | |
| `TOME_PROPERTY_FACING` | `facing` | units | get, set | Degrees. A set turns the unit at once; `SetUnitFacing` turns it at its turn speed. |
| `TOME_PROPERTY_FLY_HEIGHT` | `fly_height` | units | get | |
| `TOME_PROPERTY_ACQUIRE_RANGE` | `acquire_range` | units | get, set | |
| `TOME_PROPERTY_HERO_XP` | `hero_xp` | heroes | get | |
| `TOME_PROPERTY_STRENGTH` | `strength` | heroes | key 0: get, set; key 1: get | Key 0 (the default) is the hero's own value; key 1 includes bonuses from items and auras. |
| `TOME_PROPERTY_AGILITY` | `agility` | heroes | as strength | |
| `TOME_PROPERTY_INTELLIGENCE` | `intelligence` | heroes | as strength | |
| `TOME_PROPERTY_ABILITY_LEVEL` | `ability_level` | units | get, set; key required | Key: the ability's type id (`'AHbz'`). Get: its level, 0 if the unit doesn't have it. Set: 1 to the ability's last level, clamped as `SetUnitAbilityLevel` does. |
| `TOME_PROPERTY_ARMOR` | `armor` | units | get | With a hero's agility, as the info panel's first number. |
| `TOME_PROPERTY_ARMOR_TYPE` | `armor_type` | units | get | 0 small, 1 medium, 2 large, 3 fortified, 4 normal, 5 hero, 6 divine, 7 none (`UnitBalance.slk` `defType`). |
| `TOME_PROPERTY_DAMAGE_BASE` | `damage_base` | units | get; key: weapon | Includes a hero's primary attribute. |
| `TOME_PROPERTY_DAMAGE_DICE` | `damage_dice` | units | get; key: weapon | An attack does base + dice rolls of 1 to sides each. |
| `TOME_PROPERTY_DAMAGE_SIDES` | `damage_sides` | units | get; key: weapon | |
| `TOME_PROPERTY_ATTACK_COOLDOWN` | `attack_cooldown` | units | get; key: weapon | Seconds between attacks. |
| `TOME_PROPERTY_ATTACK_RANGE` | `attack_range` | units | get; key: weapon | |

The weapon key is 0 (the first weapon, the default) or 1. A unit without
an attack fails the attack properties with `TOME_ERR_INVALID_ARGUMENT`.

`get_property` and `set_property` are the keyed functions with key 0. New
properties are added at the end of `tome_property`; numbers never change.

### Examples

From `sdk/examples/hello/hello.c` (its `/helloobj` command):

```c
/* Move speed and position on a unit. */
api->set_property(mod, unit, TOME_PROPERTY_MOVE_SPEED, 200);
value = tome_property_value(api, unit, TOME_PROPERTY_MOVE_SPEED, -1);
api->set_property(mod, unit, TOME_PROPERTY_X, x + 64);

/* Read-only properties refuse a set: this returns TOME_ERR_INVALID_ARGUMENT. */
api->set_property(mod, unit, TOME_PROPERTY_MAX_LIFE, 1);

/* A hero's strength with bonuses (key 1). */
api->get_keyed_property(unit, TOME_PROPERTY_STRENGTH, 1, &total);

/* An ability's level: the key is its type id ('AHtb', Storm Bolt). */
api->set_keyed_property(mod, unit, TOME_PROPERTY_ABILITY_LEVEL, 0x41487462 /* 'AHtb' */, 3);

/* The second weapon's damage. */
api->get_keyed_property(unit, TOME_PROPERTY_DAMAGE_BASE, 1, &base);

/* The owner's gold. */
player = api->player_object(info.owner);
gold = tome_property_value(api, player, TOME_PROPERTY_GOLD, -1);
api->set_property(mod, player, TOME_PROPERTY_GOLD, gold + 100);
```

### Builds and `requires`

Each property depends on a few mapped names. A build that lacks one fails
only that property with `TOME_ERR_UNAVAILABLE`, and `tome.log` says
"Game objects: N of M properties mapped" at startup. Every build Tome maps
today has every property. List the properties your mod can't do without,
so Tome tells the player why it won't load on a build or an older Tome:

```json
"requires": ["property:mana", "property:ability_level"]
```

## Listing objects

```c
int32_t (TOME_CALL *list_objects)(int32_t type, void** out, int32_t max);
```

Lists every object of a kind there is now:

- `TOME_OBJECT_UNIT`, `TOME_OBJECT_ITEM`, `TOME_OBJECT_DESTRUCTABLE`:
  every live one in the game, whether or not the map script has a handle
  for it, in the game's own order (the walker `GroupEnumUnitsOfPlayer`
  uses);
- `TOME_OBJECT_PLAYER`: every player slot in use.

Fills up to `max` pointers and returns how many there are, which may be
more than `max`. Pass `out = NULL` and `max = 0` to count. Returns -1 for
another type or a build that doesn't map it, 0 outside a game. The pointers
are good until the game goes on (the next frame or game tick). No mod code
runs during the walk.

```c
static void* all[4096];
int32_t units = api->list_objects(TOME_OBJECT_UNIT, all, 4096);
for (int32_t i = 0; i < units && i < 4096; ++i) {
    double life = tome_property_value(api, all[i], TOME_PROPERTY_LIFE, 0);
    /* ... */
}
int32_t items = api->list_objects(TOME_OBJECT_ITEM, NULL, 0);  /* count only */
```

## Calling JASS natives

```c
tome_result (TOME_CALL *jass_call)(tome_mod* mod, const char* native, const tome_jass_value* args,
                                   int32_t count, tome_jass_value* result);
```

Runs any JASS native by name: the game's, Tome's or a mod's. Use it for
everything properties don't cover yet. Only in a game, on the main thread.

Each argument and the result is a `tome_jass_value`; use the member the
native's signature says:

```c
typedef union tome_jass_value {
    int32_t integer;
    int32_t boolean;          /* 0 or 1 */
    float real;               /* the value itself, not a pointer */
    tome_jass_handle handle;  /* 0 is null */
    tome_jass_code code;      /* a code value the map script passed to a Tome native */
    const char* string;       /* UTF-8; NULL is JASS null */
} tome_jass_value;
```

Helpers make arguments: `tome_jass_int`, `tome_jass_bool`, `tome_jass_real`,
`tome_jass_handle_value`, `tome_jass_str`. `result` may be `NULL`; for a
native returning nothing it's zeroed. A string result stays valid until the
next map loads.

| Result | When |
|--------|------|
| `TOME_OK` | The native ran. |
| `TOME_ERR_INVALID_ARGUMENT` | Unknown native; wrong number of arguments; a handle argument that isn't 0 or a live handle, or doesn't fit its parameter; a code value the map script didn't pass to a Tome native. |
| `TOME_ERR_UNAVAILABLE` | Outside a game, before the first map load, or in a multiplayer game or replay for a mod that isn't `"sync": "required"`. |

Argument rules:

- **Handles** are JASS handle ids (`handle_of`), not object pointers. A
  unit, item, destructable or player fits only where the native takes that
  type, a `widget`, a `handle` or an `agent`. Between other types (a timer
  passed as a group) the game's own conversion checks, and the native
  then does nothing.
- **Handle types that are integers** pass as they are: those a `Convert*`
  native makes (`unitstate`, `playerstate`, `race`...) and `texttag`.
  `UNIT_STATE_MANA` is `tome_jass_int(2)`.
- **Natives that return a handle** (`GetUnitLoc`, `CreateUnit`...) may make
  a new handle id. Made on one computer only, it desyncs a multiplayer
  game, as changing the game does.
- **Event natives** (`GetTriggerUnit`...) only mean something while the
  map's trigger runs.

From `sdk/examples/hello/hello.c`:

```c
tome_jass_value a[3], r;

a[0] = tome_jass_handle_value(handle);                 /* a unit's handle id */
if (api->jass_call(mod, "GetUnitName", a, 1, &r) == TOME_OK) {
    tome_logf(api, mod, TOME_LOG_INFO, "GetUnitName: %s", r.string ? r.string : "(null)");
}
a[1] = tome_jass_int(2);                               /* UNIT_STATE_MANA: an integer */
if (api->jass_call(mod, "GetUnitState", a, 2, &r) == TOME_OK) {
    tome_logf(api, mod, TOME_LOG_INFO, "mana: %.0f", r.real);
}
a[1] = tome_jass_real(270.0f);
api->jass_call(mod, "SetUnitFacing", a, 2, NULL);

/* A texttag is an index (0 to 99), not a handle table id: it passes as it is. */
if (api->jass_call(mod, "CreateTextTag", a, 0, &r) == TOME_OK) {
    a[0] = tome_jass_handle_value(r.handle);
    a[1] = tome_jass_str("hello");
    a[2] = tome_jass_real(0.023f);
    api->jass_call(mod, "SetTextTagText", a, 3, NULL);
}
```

For adding and removing abilities, use `jass_call` with `UnitAddAbility`
and `UnitRemoveAbility`; `ability_level` only changes the level of one the
unit has. To declare natives of your own that maps call, see
[JASS natives](natives.md).

## The game's host (API version 17)

```c
int32_t (TOME_CALL *host_player)(void);
```

Returns the player slot (0 = Player 1) of the current game's host: the
player who created the game, whose computer the others' traffic goes
through. In a replay, the recorded game's host; in single player, the local
player. -1 outside a game, off the main thread, or where Tome can't tell.
The answer is the same on every player's computer, so gameplay code may use
it.

```c
if (tome_has_host_player(api)) {
    tome_logf(api, mod, TOME_LOG_INFO, "the host is player %d", (int)api->host_player());
}
```

## Multiplayer

Changing the game must happen the same way on every computer in a
multiplayer game, or the game desyncs. So:

- In a multiplayer game (more than one person playing) or a replay,
  `set_property`, `set_keyed_property` and `jass_call` refuse mods that
  aren't `"sync": "required"` with `TOME_ERR_UNAVAILABLE`, and log a
  warning once per mod. `jass_call` is refused even for natives that only
  read, since Tome can't tell which natives only read.
- `get_property`, `get_keyed_property`, `list_objects`, `object_of`,
  `handle_of` and `unit_info` work at any time, for every mod.
- A required mod should change the game only in response to synced
  events: unit events, game ticks, game timers, messages from `net_send`.
  Never from local ones: the selection, keybinds, clicks, popups, chat
  commands, `TICK`.

Single player games, alone or against computers, have no such limit.
[Multiplayer and sync](multiplayer.md) has the whole picture.

## C++, Rust and WebAssembly

**C++:** `Mod::call` passes the mod where a function takes one:

```cpp
double mana = 0;
if (mod.call(&tome_api::get_property, unit, TOME_PROPERTY_MANA, &mana) == TOME_OK) {
    mod.call(&tome_api::set_property, unit, TOME_PROPERTY_MANA, mana + 10);
}
tome_jass_value args[2] = {tome_jass_handle_value(handle), tome_jass_real(90.0f)};
mod.call(&tome_api::jass_call, "SetUnitFacing", args, 2, nullptr);
```

On a Tome older than API version 16, `call` returns
`TOME_ERR_UNAVAILABLE` (or 0 and `NULL`).

**Rust:** the `tome` crate has no wrappers for game objects yet. Use
`Tome::raw()` and the `tome-sys` bindings, after `tome.has(16)`:

```rust
use tome::sys;

fn mana_of(tome: tome::Tome, unit: *mut core::ffi::c_void) -> Option<f64> {
    if !tome.has(16) {
        return None;
    }
    let (api, _) = tome.raw();
    let get = api.get_property?;
    let mut value = 0.0;
    let r = unsafe { get(unit, sys::tome_property::TOME_PROPERTY_MANA.0 as i32, &mut value) };
    (r == sys::tome_result::TOME_OK).then_some(value)
}
```

A unit's pointer in Rust is `Unit::object()` in events.

**WebAssembly:** a Wasm module gets all of it, `jass_call` included
(`tome_wasm.h`: `tome_object_type_of`, `tome_object_of`, `tome_handle_of`,
`tome_player_object`, `tome_get_property`, `tome_set_property`,
`tome_get_keyed_property`, `tome_set_keyed_property`, `tome_list_objects`,
`tome_host_player`, `tome_jass_call`). Objects are 32-bit handles of
Tome's, like `tome_wasm_unit.object`, not pointers; `jass_call` still takes
JASS handle ids (`tome_handle_of`). See [WebAssembly mods](../wasm.md).

## Known limits

- **Armor and attack values are read only.** The game rewrites base damage
  from a hero's attribute, so writes need checking against everything that
  reads them first.
- **Abilities** can't be added or removed as properties yet
  (`UnitAddAbility` does four calls inside the game); `jass_call` with
  `UnitAddAbility` and `UnitRemoveAbility` works.
- **Handle ids are never made** by `handle_of`. A unit the script never
  touched has none (`list_objects` lists it anyway), so `jass_call` can't
  take it until some native gives it one, and in a multiplayer game that
  native must run on every computer.
- **Images and ubersplats** are indices whose natives don't check them, so
  `jass_call` refuses them as handle arguments.
- **The fake game** (`tome_test.dll`) has no units, so these functions
  return errors there, as in the game before a map loads
  ([Testing mods](../testing.md)).

The open questions are in the [roadmap](../../ROADMAP.md).
