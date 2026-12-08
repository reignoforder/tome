# Files and folders

A mod has three places to read and write files: its own folder (what it
shipped), its config folder (what it writes), and the game's own files
(through the game's archives). This chapter covers the functions for each,
and the facts about the mod and the game that come with them.

## The folders

```text
<game folder>/
  tome/
    mods/                    mods_dir(): one folder or .tome package per mod
      hello/                 mod_dir() of a folder mod: tome.mod.json, the DLL, ui/, assets/...
      hello-pkg.tome         a package mod (its mod_dir() is where Tome unpacked it)
      config/
        hello.json           the mod's settings (Settings)
        hello/               config_dir(): the mod's own files
    tome.log
```

`<game folder>` is the folder of `war3.exe`. (Tests set `TOME_HOME` to use
another folder instead.)

All paths Tome returns are UTF-8, without a trailing backslash. The game
folder may contain letters outside ASCII (a player's name in the path), so
convert them with `tome_utf8_to_utf16` and use Windows' wide (`W`)
functions, or `_wfopen`, rather than the `A` functions.

## mod_dir

```c
const char* (TOME_CALL *mod_dir)(tome_mod* mod);
```

**API version 1. Any thread.**

The mod's folder: where its `tome.mod.json`, DLL and other files are. For a
mod installed as a `.tome` package, it's the folder Tome unpacked it into
(under `tome/packages/`), which changes when the package is updated.

**Read from it; don't write into it.** Tome watches every file in each
mod's folder: a change there makes Tome refresh the mods, as for an update
(assets are rebuilt, a changed DLL is reloaded). A package's unpacked folder is Tome's own. Write into
`config_dir` instead.

```c
wchar_t path[MAX_PATH];
char utf8[MAX_PATH * 3];
snprintf(utf8, sizeof(utf8), "%s\\data\\waves.txt", api->mod_dir(mod));
tome_utf8_to_utf16(path, MAX_PATH, utf8);
FILE* f = _wfopen(path, L"rb");
```

Paths in `tome.mod.json` are relative to this folder and can't leave it (no
absolute paths, drive letters or `..`). The same goes for the paths
`load_fdf` takes ([Frames and popups](ui.md)).

## config_dir

```c
const char* (TOME_CALL *config_dir)(tome_mod* mod);
```

**API version 1. Any thread.**

`tome/mods/config/<id>`, created on demand (the first call creates it). It
belongs to the mod: write whatever you need there. It's outside the mod's
folder, so it survives updates of the mod, and Tome doesn't watch it for
changes.

Use it for state that isn't a setting the player edits: saved data per
game, caches, history. For values the player should see and change, use
[settings](settings.md); they're stored next to this folder, in
`tome/mods/config/<id>.json`.

**Saved games.** The `TOME_EVENT_GAME_SAVE` [event](events.md) gives the
saved game's name: write the mod's state for it into a file in
`config_dir` named after it, and read it back on `TOME_EVENT_GAME_LOADED`.

Write a file whole and atomically where it matters: write a temporary file,
then rename it over the old one (`MoveFileExW` with
`MOVEFILE_REPLACE_EXISTING`). The game can be closed, or crash, at any time.

## mods_dir

```c
const char* (TOME_CALL *mods_dir)(void);
```

**API version 20 (`tome_has_mod_list`). Any thread.**

The folder mods are installed in, `tome/mods`. It holds a folder with a
`tome.mod.json`, or a `.tome` package file, per mod. Tome notices what's
added, changed or removed there and applies it. A mod that installs other
mods puts a new mod together elsewhere (in `config_dir`) and moves it in
whole, so Tome never reads half of it. See [Other mods](other-mods.md) for
`list_mods` and installing.

## The mod and the game

These come with the table and need no checks.

```c
const char* (TOME_CALL *mod_id)(tome_mod* mod);       /* tome.mod.json "id" */
const char* (TOME_CALL *mod_version)(tome_mod* mod);  /* tome.mod.json "version" */
const tome_game_info* (TOME_CALL *game_info)(void);
```

**API version 1. Any thread.** The strings stay valid until
`tome_mod_unload` returns.

`game_info` describes the running game:

| Field | Type | What it is |
|-------|------|------------|
| `size` | `uint32_t` | `sizeof(tome_game_info)` as Tome knows it |
| `build_name` | `const char*` | the game version's common name, e.g. `"1.27b"` |
| `file_version` | `const char*` | `game.dll`'s file version, e.g. `"1.27.1.7085"` |
| `game_base` | `uintptr_t` | where `game.dll` is loaded; add RVAs to it ([Hooks and mappings](hooks.md)) |
| `edition` (15) | `int32_t` | `TOME_EDITION_REIGN_OF_CHAOS`, `TOME_EDITION_FROZEN_THRONE`, or `TOME_EDITION_UNKNOWN` if the game hadn't decided yet. Check `size` first |

One `game.dll` runs both Reign of Chaos and The Frozen Throne; `war3.exe
-classic` is Reign of Chaos. A mod for only one of them says so with
`"edition"` in `tome.mod.json` rather than checking at runtime.

```c
const tome_game_info* game = api->game_info();
tome_logf(api, mod, TOME_LOG_INFO, "Warcraft III %s, game.dll at 0x%08lx", game->build_name,
          (unsigned long)game->game_base);
if (game->size >= offsetof(tome_game_info, edition) + sizeof(game->edition) &&
    game->edition == TOME_EDITION_REIGN_OF_CHAOS) {
    /* ... */
}
```

## read_game_file

```c
size_t (TOME_CALL *read_game_file)(const char* name, void* buffer, size_t size);
```

**API version 14. Main thread.**

Reads a file as the game would: through its MPQ archives and Tome's asset
overlay, highest priority first. `name` is the path inside the archives,
with backslashes: `"Units\\HumanUnitFunc.txt"`, `"UI\\FrameDef\\FrameDef.toc"`.

It copies up to `size` bytes into `buffer` and returns the file's whole
size. Nothing is added: no terminating NUL. It returns 0 if there's no such
file or it's empty. Pass `NULL` and 0 to ask for the size first:

```c
size_t n = api->read_game_file("Units\\HumanUnitFunc.txt", NULL, 0);
if (n > 0) {
    char* text = malloc(n + 1);
    api->read_game_file("Units\\HumanUnitFunc.txt", text, n);
    text[n] = '\0';
    /* ... */
    free(text);
}
```

Since API version 14 isn't covered by a `tome_has_*` helper, check it by
hand:

```c
if (api->api_version >= 14 &&
    api->size >= offsetof(tome_api, read_game_file) + sizeof(api->read_game_file)) { /* ... */ }
```

### What it sees

`read_game_file` sees what the game would load at that moment:

| Source | Priority |
|--------|----------|
| a map's own archive, while a map is open | highest |
| Tome's generated archive (its menu FDF, mods' `load_fdf` files) | |
| the enabled mods' `assets` folders, merged | |
| the game's patch and base archives | lowest |

So a file a mod replaces through its `assets` folder reads as the mod's
version, and a map's own imports win over both. When two mods ship the same
path, the one later in the load order wins. A mod's asset changes apply as
its `"reload"` says (`live`, `map` or `restart`), and `read_game_file` sees
them from then on. See [Asset and script mods](../assets.md).

Storm, the game's archive library, reads a loose file from the game folder
before the archives when the game's "Allow Local Files" option is on.

## WebAssembly mods

A sandboxed module has no paths: no `mod_dir`, `config_dir` or `mods_dir`.
Instead:

- `tome_config_read(name, out, size)` and `tome_config_write(name, data,
  size)` read and write the mod's own files in `tome/mods/config/<id>/`.
  Names are plain (`"state.json"`: letters, digits, `.`, `_`, `-`), files
  at most 1 MiB. `tome_config_read` returns the file's size, or `UINT32_MAX`
  if there's none.
- `tome_read_game_file(name, out, size)` works like `read_game_file`, but the
  name is checked: no `..`, drive, root or device, at most 259 bytes, nothing
  under Tome's own folder (`tome\...`), and files over 64 MiB are refused.

## C++ and Rust

**C++:** `mod.call(&tome_api::config_dir)` and so on, as for any function.

**Rust:** `tome.dir()`, `tome.config_dir()`, `tome.id()`,
`tome.mod_version()`, `tome.mods_dir()` and `tome.game_info()` return owned
values. The crate doesn't wrap `read_game_file` yet: use `Tome::raw()`, and
check `tome.has(14)` first.

## Reference

| Function | API version | What it does |
|----------|-------------|--------------|
| `mod_id` | 1 | The mod's id |
| `mod_version` | 1 | The mod's version |
| `mod_dir` | 1 | The mod's folder (read only) |
| `config_dir` | 1 | The mod's own folder for files it writes |
| `game_info` | 1 (edition: 15) | The game version, `game.dll`'s address, the edition |
| `read_game_file` | 14 | Reads a file through the game's archives and the mods' assets |
| `mods_dir` | 20 | The folder mods are installed in |
