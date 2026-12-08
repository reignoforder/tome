# Tome

Tome is a mod loader for Warcraft III, versions 1.21b to 1.27b
([the list](players/game-versions.md)): Reign of Chaos and The Frozen Throne. You unpack it into your game folder and start
the game as usual. A **Mods** button appears on the main menu, where you
turn mods on and off, change their settings and keyboard shortcuts, and see
what went wrong when a mod has a problem.

Tome changes the game while it runs, never its files: delete `tome.mix` and
the game is as it was. It also fixes a number of the game's own bugs and
security holes, with or without mods ([Built-in fixes](players/fixes.md)).

Mods can be written in C, C++ or Rust (as DLLs), as experimental
WebAssembly modules, or be plain game files and scripts. They can add
settings pages, keyboard shortcuts, chat commands and new functions for map
scripts.

> **Unofficial.** Tome is a fan project, not affiliated with or endorsed by
> Blizzard Entertainment. It includes no game files: you need your own copy
> of Warcraft III. Mods with code can do anything a program on your
> computer can. Read the [Disclaimer](players/disclaimer.md).

## Who this book is for

- **Players** who want to install Tome and use mods: start with
  [Installing Tome](players/installing.md), then
  [Using mods](players/using-mods.md). When something goes wrong, see
  [Troubleshooting](players/troubleshooting.md).
- **Mod makers**: [Making mods](modding/overview.md) covers the SDK, the
  `tome.mod.json` file, the API and how to package and publish a mod.
- **Translators**: [Translating Tome](translating.md) shows how to put
  Tome's menus into another language.
- **People working on Tome itself**: [Contributing](contributing.md),
  [Building](building.md) and [Architecture](architecture.md), which
  explains how Tome works inside.
