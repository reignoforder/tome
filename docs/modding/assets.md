# Asset and script mods

A mod doesn't need code. A folder with `tome.mod.json` and an `assets/`
folder can replace or add game files: textures, models, sounds, FDF and
TOC files, and game scripts such as `Blizzard.j`. Tome merges the assets of
every enabled mod into the game's files while the game runs, without
touching the game's own archives.

## A minimal asset mod

```
my-skin/
  tome.mod.json
  assets/
    UI/
      FrameDef/
        MyFrames.fdf
    Scripts/
      Blizzard.j
```

```json
{
  "schema": 1,
  "id": "my-skin",
  "version": "1.0.0",
  "name": "My Skin",
  "description": "What it changes, in a sentence.",
  "game": "1.27b",
  "tome": ">=0.1.0 <0.2.0",
  "sync": "client",
  "reload": "live"
}
```

There's no `"entry"` or `"wasm"`. `"assets"` names the folder if it isn't
`assets`. Put the folder (or a `.tome` of it) in `tome/mods/`, as any mod
([Your first mod](first-mod.md#install-it)).

## Paths

Files in `assets/` go at the same paths they have inside the game's MPQ
archives. A file at `assets/Scripts/Blizzard.j` replaces the game's
`Scripts\Blizzard.j`; a file at a path the game doesn't have adds a new
one, which the game, a map or a mod can then read by that path.

Use your own work. Don't copy the game's files into `assets/`, edited or
not ([Packaging, signing and publishing](publishing.md#legal)).

## What can be overridden

Anything the game reads through its archives, for example:

- **Textures and models**: `.blp`, `.tga`, `.mdx`, at the game's paths.
- **UI files**: FDF and TOC files. FDF files the game already loads apply
  through their own path. A new FDF needs a TOC that something loads: a
  code mod's `load_toc`, or the map script's `BlzLoadTOCFile`, one of the
  frame natives Tome gives maps ([Frames and popups](api/ui.md)).
- **Game scripts**: `Scripts\Blizzard.j` and `Scripts\common.j` can be
  overridden this way, and the game reads them on each map load.

## How it works

Tome writes every enabled mod's assets into one archive in `tome/cache/`
and opens it through the game's own archive library (Storm) at priority
12:

| Priority | Archive |
|----------|---------|
| 0 to 3 | The game's base archives |
| 8 | `War3Patch.mpq` |
| 12 | The mods' assets |
| 13, 14, 16 | Campaign and map archives |

So mod assets override the game's files, but a map's own imported files
still win over them.

**Load order.** Mods' assets are written into the archive in load order.
When two mods ship the same path, the later one wins, and `tome.log` counts
the overridden files. A mod that must come after another without depending
on it can say so in `tome.mod.json`:
`"load": { "after": ["other-mod"] }`. A mod in `"depends"` always loads
first ([tome.mod.json](tome-mod-json.md)).

**Order with code.** Assets are applied before mods are enabled, so a code
mod's `tome_mod_enable` can already load a TOC from its own assets. If a
mod's DLL then fails to load, its assets are removed again.

## When changes apply: `reload`

When you change, add or remove a file in a mod's `assets/` while the game
runs, Tome notices and rebuilds the archive. `"reload"` in `tome.mod.json`
decides when the change reaches the game:

| `reload` | Applies |
|----------|---------|
| `live` (default) | At once: when the mod is turned on or off, or a file in `assets/` changes. |
| `map` | When no map is running: at once from the main menu if no map has loaded since it was shown, otherwise at the next map load (before the map reads its files) or on returning to the main menu. |
| `restart` | At the next start of the game. |

Until then the mod keeps what it had, in its place in the order, and the
Mods menu shows that it's waiting.

"Applies" means later reads see the new files. Files the game has already
loaded stay in its own caches: textures and models already in use
generally update on the next map or after a restart. Use `map` for files
read at a map's start, such as scripts, and `restart` for files the game
reads only once.

Asset changes don't reload a mod's DLL, which follows its own lifecycle
([The mod lifecycle](lifecycle.md)).

## Approval

The game reads models, textures, sounds and FDF files with its own
parsers, which trust sizes stored in the file. A crafted file could make
them run code. So asset mods wait for the player to allow them once, like
mods with code. The Mods menu says what the mod does:

| The mod has | The menu says |
|-------------|---------------|
| Only `tome.mod.json` (and settings) | Nothing to allow |
| Assets, or an icon | "adds game files" |
| Game scripts among its assets (`.j`, `.ai`, `.pld`) | "replaces game scripts" |
| A mapping file (`mappings/`) | Counts as code |

A script mod runs JASS in every game, which is why it's told apart. Until
the player allows the mod, its assets aren't mounted and its icon isn't
shown. Tome records a hash of the mod's files: a folder mod in the folder
it was allowed in never asks again, while a `.tome` asks again when its
files change, unless it's signed with the same key as before
([Packaging, signing and publishing](publishing.md#signing)).

## Multiplayer

The archive is local: other players see your assets only if they have the
same mod. A mod whose files change how the game plays, such as a changed
`Blizzard.j` or `common.j`, needs `"sync": "required"`, so every player in
a multiplayer game runs the same version. The lobby compares a required
mod's files ([Multiplayer and sync](api/multiplayer.md)). Textures and
models that only change how things look can stay `"client"`.

## An icon for the Mods menu

`"icon"` in `tome.mod.json` names a `.blp` or `.tga` in the mod folder; the
game can't show PNG. The Mods menu shows it left of the mod's name.

```json
  "icon": "icon.blp",
```

`<sdk>/support/make_blp.py` makes a plain placeholder icon of one color:

```sh
python3 <sdk>/support/make_blp.py icon.blp 32 3070d0
```

The icon counts as a game file for approval, and `tome-check` fails on an
icon it finds unsafe. Tome names each icon's UI definition after the
file's contents, so a changed icon is loaded as a new one.

## Limits

- Files the game has already loaded stay in its caches until the next map
  or a restart.
- A map's imported files win over mod assets.
- The whole archive is rebuilt on every change, on the main thread.
  `tome.log` shows how long it took. Large asset folders make that longer.
- At startup, the archive from the last session is used again if it was
  built from the same mods and files.
- An asset-only mod can't run code of its own, so it can't load a new FDF
  by itself: a code mod or the map has to load its TOC.

## Testing

`tome-check` checks an asset mod like any other: its `tome.mod.json`, its
settings schema and its icon. `tome_test.h`'s fake game mounts assets, but
nothing reads them; check how they look in the game itself
([Testing mods](testing.md)).
