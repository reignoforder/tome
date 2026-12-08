# Supported game versions

Tome supports twelve versions of Warcraft III, in Reign of Chaos and The
Frozen Throne:

| Version | `game.dll` file version |
|---|---|
| 1.21b | 1.21.1.6300 |
| 1.22a | 1.22.0.6328 |
| 1.23a | 1.23.0.6352 |
| 1.24a | 1.24.0.6372 |
| 1.24b | 1.24.1.6374 |
| 1.24c | 1.24.2.6378 |
| 1.24d | 1.24.3.6384 |
| 1.24e | 1.24.4.6387 |
| 1.25b | 1.25.1.6397 |
| 1.26a | 1.26.0.6401 |
| 1.27a | 1.27.0.52240 |
| 1.27b | 1.27.1.7085 |

Your version is shown at the bottom right of the main menu. Tome finds it
by itself when the game starts: `tome/tome.log` says `Recognized Warcraft
III 1.26a` (or whichever it is) near the top.

## What works on each version

Everything works on every version, as on 1.27b:

- mods, the Mods menu, settings and keyboard shortcuts
- [multiplayer](multiplayer.md): the required-mods check in the lobby,
  messages between mods, desync checks and replays
- crash reports and [safe mode](safe-mode.md)
- the [built-in fixes](fixes.md), wherever the version has the bug they
  fix (below)

Each version is tested the same way: Tome's tests on that version's
`game.dll`, the game itself started with mods, and a LAN game between two
copies of the game.

## Fixes that depend on the version

Most fixes are for bugs every version has, and run on all of them. These
are only for the versions with the bug; on the others Tome skips them, and
the game already behaves as the fix would make it:

| Fix | Runs on | Why not on the others |
|---|---|---|
| [memhack-guard](fixes.md#memhack-guard) | 1.24a to 1.27b | Before 1.24a a local variable can't take over a global's type, so there's no hole to close. |
| [ambient-sound](fixes.md#ambient-sound) | 1.27a and 1.27b | Earlier versions still play the day and night ambient sounds. |
| [command-card-guard](fixes.md#command-card-guard), the hiding positions | 1.27b | Earlier versions already hide buttons placed at those positions. |

The multiplayer check counts a fix skipped this way as on, so it never
warns about it: everyone in a game is on the same version, and their games
behave the same.

## Mods and versions

A mod says which versions it supports in its `tome.mod.json`. A mod made
for other versions shows up in the Mods menu with the reason and doesn't
run ([Using mods](using-mods.md)). Most mods only use Tome's own features
and work on every version.

In multiplayer the game itself makes everyone play on the same version, so
the players' Tome and mods always run on the same one.

## Versions Tome doesn't support

- **1.28 and later:** not yet. 1.28 changed the game a lot, and Tome
  doesn't know its code.
- **1.21a and earlier:** their game files are copy-protected, and the
  protection doesn't run on today's Windows or under Wine.
- **A changed `game.dll`:** if your `game.dll` isn't the one that version
  shipped with (another tool changed it), Tome doesn't recognize it.

On a version it doesn't support, Tome stays idle: it says so in
`tome/tome.log` and the game runs as it would without Tome
([Troubleshooting](troubleshooting.md)).
