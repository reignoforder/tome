# Other mods

Mods can work together. One mod can offer a table of functions to others
(a service), and any mod can publish messages that other mods subscribe to
(API version 11). Since API version 20 a mod can also see every installed
mod with its version and state, compare versions by Tome's own rules, and
check a release's `tome.mod.json` before installing it: what a mod
downloader or updater needs.

| Function | API version | Thread |
|----------|-------------|--------|
| `service_register` | 11 | main |
| `service_unregister` | 11 | main |
| `service_get` | 11 | main |
| `on_service` | 11 | main |
| `subscribe` | 11 | main |
| `publish` | 11 | main |
| `version_compare` | 20 | any |
| `version_match` | 20 | any |
| `list_mods` | 20 | any |
| `mods_dir` | 20 | any |
| `check_metadata` | 20 | any |
| `TOME_EVENT_MODS_CHANGED` | 20 | event (main) |

Check for them with `tome_has_services(api)` (11) and
`tome_has_mod_list(api)` (20). The API 11 functions return
`TOME_ERR_WRONG_THREAD` (or `NULL`, or 0) off the main thread.

## Dependencies in tome.mod.json

Before any code, `tome.mod.json` says how mods relate
([tome.mod.json](../tome-mod-json.md)):

| Field | Meaning |
|-------|---------|
| `depends` | `{ "id": "range" }`: mods that must be installed and enabled. They load first. When one is disabled, this mod is disabled first. |
| `recommends` | A warning when one is missing. |
| `conflicts` | A warning when both run. |
| `breaks` | Can't run together: one of them stays off. |
| `provides` | Other ids this mod stands in for in other mods' `depends`. |
| `load` | `{ "after": [ids], "before": [ids] }`: order among mods that don't depend on each other. |

Ranges are semver ranges: `"^1.2"`, `">=1.2 <2"`, `"*"`.

`provides` meets a dependency only when that dependency accepts any
version (`"*"`): a mod that provides `ui-lib` satisfies
`"depends": { "ui-lib": "*" }` but not `{ "ui-lib": "^1.0" }`.

Turning a mod off turns off the enabled mods that depend on it, unless
another running mod still provides what they need. Turning it back on
doesn't bring them back.

## Services

A service is a table of function pointers (any struct you define) that a
mod offers under a name. Other mods get the table and call through it.
There's one provider per name.

### Names

1 to 64 characters of `a`-`z`, `0`-`9`, `.`, `-` and `_`. By convention
they start with the mod's id: `hp-bars.api`. Topics for messages follow the
same rules.

### `service_register`

```c
tome_result (TOME_CALL *service_register)(tome_mod* mod, const char* name, uint32_t version, const void* table);
```

Offers `table` under `name`. Keep the table alive until the mod is
disabled. `version` is a compatibility level: raise it when you change the
table in a way old users can't handle. For compatible additions, give the
struct a first field `size` (or document its size) and add fields at the
end.

| Result | When |
|--------|------|
| `TOME_OK` | Offered. |
| `TOME_ERR_INVALID_ARGUMENT` | A bad name or a `NULL` table. |
| `TOME_ERR_NOT_OWNER` | Another mod offers `name`. |
| `TOME_ERR_WRONG_THREAD` | Not on the main thread. |

Withdrawn when the mod is disabled; listeners from `on_service` are told
afterwards, with `service_get` already returning `NULL`.

### `service_unregister`

```c
tome_result (TOME_CALL *service_unregister)(tome_mod* mod, const char* name);
```

Withdraws one of the mod's own services before it's disabled.
`TOME_ERR_INVALID_ARGUMENT` if it isn't the mod's.

### `service_get`

```c
const void* (TOME_CALL *service_get)(tome_mod* mod, const char* name, uint32_t version);
```

Returns the table offered under `name`, or `NULL` if no enabled mod offers
it or its version isn't `version` (0 accepts any version).

How long you may keep the pointer:

- If the provider is in your `"depends"`, Tome disables your mod before the
  provider, so you may keep the pointer.
- Otherwise drop it when `on_service` says the service went away.

Calls through the table run on your thread and under your mod's crash
guard: if the provider's function crashes, your mod is the one Tome
disables.

### `on_service`

```c
tome_result (TOME_CALL *on_service)(tome_mod* mod, const char* name, tome_service_fn fn, void* user);
typedef void (TOME_CALL *tome_service_fn)(tome_mod* mod, const char* name, int32_t available, void* user);
```

Calls `fn` on the main thread when the service appears (`available` 1) or
goes away (0), whatever order the mods load in. If it exists already, `fn`
runs at once. Removed when the mod is disabled.

### Example

A provider:

```c
/* counter_api.h, shared with the mods that use it */
typedef struct counter_api {
    uint32_t size;                          /* sizeof(counter_api) */
    int32_t (TOME_CALL *add)(int32_t n);    /* returns the new total */
} counter_api;

/* counter.c */
static int32_t total;

static int32_t TOME_CALL counter_add(int32_t n) {
    return total += n;
}

static const counter_api k_api = {sizeof(counter_api), counter_add};

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (tome_has_services(api)) api->service_register(mod, "counter.api", 1, &k_api);
}
```

A user that doesn't depend on the provider, so it follows `on_service`:

```c
static const counter_api* counter;

static void TOME_CALL on_counter(tome_mod* mod, const char* name, int32_t available, void* user) {
    (void)user;
    counter = available ? (const counter_api*)api->service_get(mod, name, 1) : NULL;
}

TOME_EXPORT void TOME_CALL tome_mod_enable(tome_mod* mod) {
    if (tome_has_services(api)) api->on_service(mod, "counter.api", on_counter, NULL);
}

/* later, on the main thread */
if (counter && counter->size >= sizeof(counter_api)) counter->add(1);
```

Tables have a C layout, so mods in C, C++ and Rust can use each other's.
WebAssembly mods have no services: a table is a pointer into a DLL.

## Messages between mods

Publish and subscribe, for news that any number of mods may want.

```c
tome_result (TOME_CALL *subscribe)(tome_mod* mod, const char* topic, tome_message_fn fn, void* user);
int32_t (TOME_CALL *publish)(tome_mod* mod, const char* topic, const void* data, size_t size);
typedef void (TOME_CALL *tome_message_fn)(tome_mod* mod, const char* topic, const void* data, size_t size,
                                          void* user);
```

- **`subscribe`** calls `fn` on the main thread for every message another
  mod publishes on `topic`, in subscription order, until the mod is
  disabled.
- **`publish`** sends `size` bytes to the other mods' subscribers of
  `topic`, one at a time, before it returns. It returns the number of
  subscribers reached, or 0 for none or an error. A mod doesn't receive
  its own messages.
- **The data isn't copied.** Subscribers get the publisher's buffer, valid
  only during the call. Define a stable layout, document it, and keep it
  small.
- A subscriber must not publish the same topic again from its callback:
  Tome refuses that.
- A subscriber that crashes is disabled and skipped; the others still get
  the message.

```c
/* The publisher: a wave started. */
typedef struct wave_message {
    uint32_t size;    /* sizeof(wave_message) */
    int32_t number;
} wave_message;

wave_message m = {sizeof(m), wave};
api->publish(mod, "waves.started", &m, sizeof(m));

/* A subscriber. */
static void TOME_CALL on_wave(tome_mod* mod, const char* topic, const void* data, size_t size, void* user) {
    const wave_message* m = (const wave_message*)data;
    (void)topic;
    (void)user;
    if (size < sizeof(*m)) return;
    tome_logf(api, mod, TOME_LOG_INFO, "wave %d", (int)m->number);
}

api->subscribe(mod, "waves.started", on_wave, NULL);
```

These messages stay on one computer. To reach the same mod on other
players' computers, use `net_send` ([Multiplayer and sync](multiplayer.md)).

### Locks

Callbacks of `on_service` and `subscribe` run with Tome's own lock
released, but they can run while a mod is being enabled or disabled (yours,
when the service already exists, or the provider's), under the mod
manager's lock. Keep them short: store the pointer or copy the data, and do
the work later.

## Versions (API version 20)

Tome checks `"version"`, `"depends"`, `"tome"` and `"game"` with its own
version rules. A mod that picks releases (an updater) should use the same
rules, so it agrees with Tome about what will run.

```c
typedef enum tome_version_kind {
    TOME_VERSION_MOD = 0,   /* semantic versions: mods' "version", "depends", Tome's own */
    TOME_VERSION_GAME = 1   /* game versions: "1.27.1.7085" or a known name like "1.27b" */
} tome_version_kind;
```

| Kind | Versions | Ranges |
|------|----------|--------|
| `TOME_VERSION_MOD` | `"1.2.3"`, `"1.0.0-beta.1"` (all three numbers) | `"*"`, `"1.2.3"`, `">=1.2 <2"`, `"^1.2"`, `"~1.2"`, `"1.2"` (1.2.x), `"a \|\| b"` |
| `TOME_VERSION_GAME` | `"1.27.1.7085"` or a known name (`"1.27b"`) | `"*"`, `">=1.26a <1.28"`, `"1.27"` (1.27.x.x), `"a \|\| b"` |

### `version_compare`

```c
tome_result (TOME_CALL *version_compare)(int32_t kind, const char* a, const char* b, int32_t* order);
```

Sets `*order` (not `NULL`) to -1 if `a` comes first, 0 if they're equal, 1
if `b` does. Pre-releases come before their release (`"1.0.0-beta"` <
`"1.0.0"`). Build metadata (`"+build.5"`) doesn't count. Game versions
compare by number, so `"1.27b"` equals `"1.27.1.7085"`.
`TOME_ERR_INVALID_ARGUMENT` (and `*order` 0) if either isn't a version of
that kind, or `kind` is unknown. Any thread.

```c
int32_t order;
if (api->version_compare(TOME_VERSION_MOD, installed, offered, &order) == TOME_OK && order < 0) {
    /* the offered release is newer */
}
```

### `version_match`

```c
int32_t (TOME_CALL *version_match)(int32_t kind, const char* range, const char* version);
```

1 if `version` is in `range`, 0 if it isn't, -1 if either can't be parsed.
Ranges compare in version order, so pre-releases inside one count
(`"^1.2.0"` takes `"1.3.0-beta"`), but not those of the version a range
ends before (`"^1.2.0"` doesn't take `"2.0.0-beta"`, nor `"1.2"`
`"1.3.0-beta"`). Any thread.

```c
/* Does the running game fit a release's "game" range? */
const char* game = api->game_info()->file_version;
if (api->version_match(TOME_VERSION_GAME, ">=1.26a <1.28", game) == 1) { /* ... */ }

/* Does Tome itself fit its "tome" range? */
if (api->version_match(TOME_VERSION_MOD, ">=0.1.0 <0.2.0", api->tome_version) == 1) { /* ... */ }
```

## Listing installed mods

```c
int32_t (TOME_CALL *list_mods)(tome_mod* mod, tome_mod_info* out, uint32_t info_size, int32_t max);
static inline int32_t tome_list_mods(const tome_api* api, tome_mod* mod, tome_mod_info* out, int32_t max);
```

Every mod in `mods_dir()` as of Tome's last look: the mod menu's list, this
mod included, in the order Tome found them. Fills up to `max` entries and
returns how many there are, which may be more than `max`. Pass
`out = NULL` and `max = 0` to count. Returns -1 for bad arguments. Use
`tome_list_mods`, which passes the struct's size. Any thread.

- At startup the list is empty until Tome's first look is done: it returns
  0 in `tome_mod_enable`. Wait for `TOME_EVENT_MODS_CHANGED`.
- The strings stay valid until this mod calls `list_mods` again with
  `max > 0`.

```c
typedef struct tome_mod_info {
    uint32_t size;
    const char* id;           /* "" if its tome.mod.json couldn't be read */
    const char* name;         /* its folder's name if its tome.mod.json couldn't be read */
    const char* version;      /* what runs; "" if tome.mod.json couldn't be read */
    const char* folder;       /* its entry in mods_dir(): a folder, or a package file ("hello.tome") */
    const char* dir;          /* where its files are; a package's is where Tome unpacked it */
    int32_t state;            /* tome_mod_state */
    const char* reason;       /* why it isn't running, for people; "" if it is or was turned off */
    int32_t enabled;          /* the player wants it on and its code is allowed */
    int32_t package;          /* a .tome package file */
    int32_t sync_required;    /* "sync": "required" */
    int32_t restart_pending;  /* changes to its assets wait for a restart */
    const char* const* provides;
    int32_t provides_count;
} tome_mod_info;
```

| `state` | Meaning |
|---------|---------|
| `TOME_MOD_ACTIVE` | Running. |
| `TOME_MOD_DISABLED` | Turned off by the player, or safe mode (`reason` "safe mode"). |
| `TOME_MOD_APPROVAL` | Its code waits for the player to allow it in the mod menu. |
| `TOME_MOD_WAITING` | Held off by a multiplayer game until it ends. |
| `TOME_MOD_ERROR` | Can't run: `tome.mod.json` can't be read, a dependency is missing, it's for another game or Tome, its DLL failed or crashed. `reason` says which. |

A mod that a multiplayer game keeps running shows the version it started
with until the game ends, even if its folder now holds another. Two entries
may have the same id; then one of them is an error.

### `TOME_EVENT_MODS_CHANGED`

Raised when what `list_mods` returns changed: a mod was installed, removed,
updated, turned on or off, allowed, or stopped by an error. On any screen,
once Tome has applied the change. Also right after the change that enabled
the listening mod itself, Tome's first look at startup included (once the
game's window is up). The event has no fields.

From `sdk/examples/hello/hello.c`:

```c
static void TOME_CALL on_mods_changed(tome_mod* mod, const tome_event_info* info, void* user) {
    tome_mod_info mods[32];
    int32_t count, i, active = 0, newer = 0;
    (void)info;
    (void)user;
    count = tome_list_mods(api, mod, mods, 32);
    for (i = 0; i < count && i < 32; ++i) {
        if (mods[i].state == TOME_MOD_ACTIVE) ++active;
        if (api->version_match(TOME_VERSION_MOD, ">=1.0.0", mods[i].version) == 1) ++newer;
    }
    tome_logf(api, mod, TOME_LOG_INFO, "mods changed: %d installed, %d active, %d at 1.0.0 or later", (int)count,
              (int)active, (int)newer);
}

if (tome_has_mod_list(api)) api->on_event(mod, TOME_EVENT_MODS_CHANGED, on_mods_changed, NULL);
```

## The mods folder

```c
const char* (TOME_CALL *mods_dir)(void);
```

The folder mods are installed in (`tome/mods` under the game folder), in
UTF-8, without a trailing backslash. Each mod is a folder with a
`tome.mod.json`, or a `.tome` package file. Tome notices what's added,
changed or removed there and applies it. Any thread.

`tome/mods/config/` inside it isn't a mod: it holds each mod's settings and
its `config_dir`.

## Checking a release before installing it

```c
int32_t (TOME_CALL *check_metadata)(const char* text, size_t size, char* reason, size_t reason_size);
```

Checks `size` bytes of a `tome.mod.json` (a release's, before you install
it) as Tome checks an installed one. Any thread.

| Return | Meaning |
|--------|---------|
| 1 | It would run here. |
| 0 | Valid, but not for this game, edition or Tome; or `"requires"` names this build doesn't map; or its DLL can't run here. |
| -1 | Not a valid `tome.mod.json`. |

`reason` (may be `NULL`) gets why not: every problem, separated by `"; "`,
NUL-terminated, cut short to fit `reason_size`. `""` for 1.

It doesn't check `"depends"`, which needs the installed set: compare
`list_mods` with `version_match` for that.

```c
char why[512];
int32_t fits = api->check_metadata(json, json_size, why, sizeof(why));
if (fits != 1) tome_logf(api, mod, TOME_LOG_INFO, "release skipped: %s", why);
```

## A mod downloader or updater

Tome has no download function: a downloader fetches releases with its own
code (on a thread of its own, since the main thread runs the game). The
API above covers the rest:

1. **What's installed:** `list_mods` gives each mod's id, version, state
   and folder. Listen to `TOME_EVENT_MODS_CHANGED` to keep the list
   current.
2. **What's newer:** `version_compare(TOME_VERSION_MOD, ...)` between the
   installed version and a release's.
3. **What fits:** `check_metadata` on the release's `tome.mod.json` (game,
   edition, Tome, mapped names), then each of its `"depends"` against
   `list_mods` with `version_match`.
4. **Install:** put the new mod together outside `mods_dir()`, e.g. in the
   downloader's own `config_dir` (which lies inside `tome/mods/config/`),
   then move it into `mods_dir()` whole (`MoveFileExW`; in Rust
   `std::fs::rename`), so Tome never reads half of it. Remove or replace
   the old entry: two entries with the same id make one of them an error.
5. **Tome does the rest:** the folder watcher notices the change a moment
   later, Tome loads the mod (or reloads the updated one), and
   `TOME_EVENT_MODS_CHANGED` follows.

Approval still applies. A mod with code waits for the player to allow it
in the mod menu (`TOME_MOD_APPROVAL`). For an update:

- a replaced `.tome` package, or the same id in another folder or package,
  runs only if its code is what the player allowed, or if what the player
  allowed was signed and the update is signed by the same key
  ([Packaging, signing and publishing](../publishing.md));
- a folder mod changed inside the folder it was allowed in isn't asked
  about again (this is what lets a mod under development reload).

So ship releases as signed `.tome` packages and install them as package
files: then the player is asked again whenever the code comes from someone
else.

While a multiplayer game runs, updates to required mods wait for it to
end (`TOME_MOD_WAITING`), and the list shows the version that runs.

## C++ and Rust

**C++:** every function goes through `Mod::call`. Callbacks can be lambdas:

```cpp
mod.call(&tome_api::on_service, "counter.api", [mod](const char* name, int32_t available) {
    counter = available ? static_cast<const counter_api*>(mod.call(&tome_api::service_get, name, 1u)) : nullptr;
});
mod.call(&tome_api::subscribe, "waves.started", [](const char*, const void* data, size_t size) {
    /* ... */
});
```

**Rust:** `sdk/rust/tome/src/intermod.rs` and `sdk/rust/tome/src/mods.rs`
wrap all of it:

| Method | Notes |
|--------|-------|
| `service_register<T: Sync>(name, version, &'static T)` | The table is a `#[repr(C)]` struct. |
| `service_unregister(name)` | |
| `unsafe service_get<T>(name, version) -> Option<&'static T>` | `T` must be the layout the provider documents. |
| `on_service(name, Fn(bool))` | |
| `subscribe(topic, Fn(&str, &[u8]))` | |
| `publish(topic, &[u8]) -> usize` | |
| `version_compare(VersionKind, a, b) -> Result<Ordering>` | |
| `version_match(VersionKind, range, version) -> Option<bool>` | `None`: can't be parsed. |
| `list_mods() -> Result<Vec<ModInfo>>` | Copies the strings. |
| `mods_dir() -> String` | |
| `check_metadata(json) -> Result<MetadataCheck>` | `Runs`, `NotHere(why)`, `Invalid(why)`. |

```rust
#[repr(C)]
pub struct CounterApi {
    pub size: u32,
    pub add: extern "C" fn(n: i32) -> i32,
}
static API: CounterApi = CounterApi { size: size_of::<CounterApi>() as u32, add };
tome.service_register("counter.api", 1, &API)?;

tome.on_event(tome::Event::MODS_CHANGED, move |_| {
    if let Ok(mods) = tome.list_mods() {
        for m in mods.iter().filter(|m| m.state == tome::ModState::Error) {
            tome::warn!("{} can't run: {}", m.id, m.reason);
        }
    }
})?;
```

`extern "C"` is cdecl on 32-bit Windows, as `TOME_CALL` is.

**WebAssembly:** `tome_subscribe`, `tome_publish`, `tome_version_compare`,
`tome_version_match` and `tome_check_metadata` (up to 64 KiB of text) are
in `tome_wasm.h`. Services, `list_mods` and `mods_dir` aren't, since they
hand out pointers and paths ([WebAssembly mods](../wasm.md)).
