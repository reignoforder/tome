# Using mods

## Adding a mod

Put the mod into the `tome/mods/` folder in your Warcraft III folder. A mod
comes in one of two forms, and both work as they are:

- **A `.tome` file**: one file per mod, the usual way mods are shared.
  Don't unpack it. Tome unpacks a working copy itself.
- **A folder** with a `tome.mod.json` file at its top. Put the whole folder
  into `tome/mods/`, so you get `tome/mods/<folder>/tome.mod.json`.

You can add mods while the game is running: Tome notices new and changed
files in `tome/mods/` and updates the Mods menu.

If a folder and a `.tome` file contain the same mod (the same id), the
folder is used and the package shows an error saying so. Two folders, or
two packages, with the same id are an error too: remove one.

## Turning a mod on

1. Open the **Mods** menu: the **Mods** button on the main menu,
   **Ctrl+F10**, or in a game the **Mods** button in the game menu (F10).
2. Find the mod in the list. **Details** shows what it is and what it does.
3. Click **Enable**.

Click **Disable** to turn it off again. Tome remembers your choice for the
next start. [The Mods menu](mods-menu.md) describes every page and button.

You can also turn mods on and off with the chat commands
`/tome enable <id>` and `/tome disable <id>` during a game
([Chat commands](chat-commands.md)).

## Why new mods start turned off

A mod can contain code that runs on your computer. Tome doesn't run any
part of a new mod until you turn it on yourself. Until then its DLL isn't
loaded, its game files aren't given to the game, and its icon isn't shown.

The mod's row in the list says why it's waiting:

| Row says | The mod contains |
| --- | --- |
| **New code: not allowed yet** | A DLL (native code), or a WebAssembly module, or game scripts (`.j`, `.ai`, `.pld`). |
| **New files: not allowed yet** | Game files only: models, textures, sounds, interface files. |

What each kind can do, as the **Details** page explains:

- **Native code (a DLL)** has full access to your computer, like any
  program you run.
- **Game scripts** replace the game's own scripts, which run in every game.
- **WebAssembly code** runs in a sandbox that can only use what Tome gives
  it. WebAssembly mods are experimental.
- **Game files** are read by the game's own loaders, which trust them. Tome
  guards against one known problem (malformed textures), but not against
  every bad file.

Turn on a mod only if you trust where it came from. A mod with nothing but
a `tome.mod.json` and settings needs no permission.

### What Tome remembers when you allow a mod

When you turn a mod on, Tome records a SHA-256 hash of all its files. The
**Details** page shows it as **Code SHA-256** (or **Files SHA-256**), so you
can compare it with one the author published.

- **A folder mod** that you allowed in its folder isn't checked again. If
  you change files in it, it keeps running.
- **A `.tome` file** that changes (you replaced it with a new version) or a
  mod with the same id in another folder runs only if its files are exactly
  the ones you allowed. Otherwise its row says **Code changed: not allowed
  yet** (or **Files changed**), and you allow the new version with
  **Enable** again.

### Signed mods

An author can sign a mod. The **Details** page shows who signed it under
**Signed by**, or "not signed".

- If the version you allowed was signed, a new version **signed with the
  same key** runs without asking. That's an update from the same author.
- If a new version is signed with **another key**, or isn't signed at all,
  the row says **Signer changed: not allowed yet** in red, and the
  **Details** page warns that it may not be from the same author. Allow it
  only if you know why the signature changed, for example because the
  author told you they changed keys.
- A mod you allowed while it was unsigned asks again on every change, even
  if the new version is signed.

A signature tells you who made a mod, not that it's safe.

### What approval doesn't protect against

Approval is about mods that you download or that people pass around. It
doesn't protect you from a mod you allowed, or from programs that are
already on your computer: anything that can write to `tome/mods/` can also
change Tome's own files. More in [Security](../security.md).

## When changes apply

Each mod says when turning it on or off takes effect. The **Details** page
shows it on the line **Turning it on or off**:

- **applies at once**: the default.
- **applies at the next map**: the change waits until the next map loads.
  The row shows "asset changes apply at the next map or menu" meanwhile.
- **needs a restart**: the change waits until you restart the game. Tome
  asks with a **Restart Required** prompt: **Restart Now** closes the game
  and starts it again with the same command line; **Later** leaves it for
  your next start. In a game, restarting leaves the game in progress.

A mod's code (its DLL) is loaded and unloaded at once. The timing above is
about its game files.

When a running mod's DLL is replaced with a new build, Tome reloads it
while the game runs. `/tome reload` does the same on request.

## Dependencies

A mod can need other mods. If one is missing or turned off, the mod stays
off and its row says why, for example:

- `needs "lib" ^1.2, which isn't installed`
- `needs "lib", which is disabled`
- `needs "lib" ^1.2, but version 1.0.0 is installed`
- `needs "lib", which is unable to load (...)`: the mod it needs has a
  problem of its own.

Install or turn on what it needs and the mod starts.

Turning a mod off also turns off the mods that depend on it (unless another
running mod provides the same thing). Turning it back on doesn't turn them
back on: enable them again yourself. `/tome disable` says which mods it
also turned off.

Other messages you may see:

- `can't run together with "other" ...`: the two mods don't work
  together, so one of them stays off.
- `may conflict with "other"` or `recommends "other"`: a warning only;
  the mod still runs.
- `load order cycle among: ...`: the mods each want to load after the
  other. Tell their authors.

## Mods for other game versions or another Tome

A mod lists the game versions and Tome versions it works with. If yours
doesn't fit, the mod stays off and its row says so:

- `supports game 1.27b, this is 1.26a`: the mod isn't made for your game
  version.
- `is for Reign of Chaos, this is The Frozen Throne` (or the other way
  around): the mod is for the other game. Start that one to use it.
- `needs Tome >=0.2.0, this is 0.1.0`: update Tome ([Updates](updates.md)).
- `needs "<name>", which isn't mapped for <version>`: the mod uses a part
  of the game that Tome doesn't know on your game version.

## Waiting during multiplayer games

In a multiplayer game, or while watching a replay, mods that every player
needs ("required" mods, below) can't change. If you turn one on or off
then, the change is saved and applies when the game ends. The row shows
**Waiting** with the reason, for example:

- `starts when the multiplayer game ends`
- `locked during this multiplayer game; turns off when it ends`
- `locked during this multiplayer game; changes apply when it ends`

Single player games, alone or against the computer, aren't locked.

## Required mods and client mods

Each mod says whether other players need it. The **Details** page shows it
on the **Sync** line:

- **client, only you**: the mod changes things only for you (an interface
  tweak, for example). Other players don't need it.
- **required, every player needs it**: the mod changes the game itself.
  In a multiplayer game, every player needs the same version, and Tome
  checks this in the lobby. See [Multiplayer](multiplayer.md).

## When a mod has a problem

A mod that can't start shows the reason in red in its row, and every
problem in full on its **Details** page under **Problems**.

If a mod crashes, Tome stops it and turns it off instead of letting the
game crash. Its status says `crashed in ...`. It stays off until its DLL
changes, or until you turn it off and on again. See
[Safe mode and crashes](safe-mode.md).

## Settings and keyboard shortcuts

Mods can have settings and keyboard shortcuts. You change them in the Mods
menu ([The Mods menu](mods-menu.md)). Settings are kept in
`tome/mods/config/<id>.json`, outside the mod's own folder, so they stay
when you update or replace the mod.

## Removing a mod

Turn it off, then delete its folder or `.tome` file from `tome/mods/`. Its
settings stay in `tome/mods/config/`; delete `<id>.json` and the `<id>`
folder there too if you don't want them.
