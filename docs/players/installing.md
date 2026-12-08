# Installing Tome

## What you need

- **Warcraft III at version 1.21b to 1.27b**: 1.21b, 1.22a, 1.23a, 1.24a,
  1.24b, 1.24c, 1.24d, 1.24e, 1.25b, 1.26a, 1.27a or 1.27b
  ([Supported game versions](game-versions.md)). Your version is shown at
  the bottom right of the main menu.
- **Reign of Chaos, The Frozen Throne, or both.** One game installation
  runs both, and Tome works in either. (`Warcraft III.exe`, or
  `war3.exe -classic`, starts Reign of Chaos.)
- **Windows 7 or later, or Linux with Wine.** Mods written in Rust need
  Windows 10.

On any other game version, Tome does nothing: it writes a line to its log
and the game runs exactly as it would without it. Trying it is harmless.

## Download

Download the latest `tome-<version>.zip` from the
[releases page](https://github.com/reignoforder/tome/releases). Get Tome
only from there. Each release also lists the SHA-256 of its files
(`SHA256SUMS`), so you can check that your download is the one that was
published.

## Install

1. Close the game.
2. Unpack everything in the zip into your Warcraft III folder: the one
   with `war3.exe` in it.
3. Start the game as usual.

There is no installer and nothing else to set up.

## How to tell it works

- The window title ends in `[Tome <version>]`, for example `[Tome 0.1.0]`.
- The main menu has a **Mods** button, above **Quit**.
- `tome/tome.log` exists, and near its top it says `Tome <version> starting`
  and `Recognized Warcraft III <version>`.

If the game starts but there's no **Mods** button, Tome is probably idle
because it doesn't know your game version. See
[Troubleshooting](troubleshooting.md).

## The folder after installing

```
Warcraft III/
  war3.exe
  tome.mix          Tome itself
  tome/
    README.txt      a short version of this guide
    DISCLAIMER.txt
    licenses/       the licenses of Tome and the code it includes
    mods/           put mods here
    tome.log        Tome's log, written each time the game starts
```

Tome creates more files in `tome/` as you use it. They're all Tome's own:

| Path | What it is |
| --- | --- |
| `tome/mods/` | Your mods: folders and `.tome` files. |
| `tome/mods/config/` | Each mod's settings, by mod id. Kept when you update or replace a mod. |
| `tome/settings.json` | Tome's own settings ([Tome's settings](settings.md)). |
| `tome/state.json` | Which mods you turned on, and which mods' files you allowed. |
| `tome/keybinds.json` | Keyboard shortcuts you changed. |
| `tome/lang/` | Translations of your own, if you add any ([Translating Tome](../translating.md)). |
| `tome/crashes/` | Crash reports ([Safe mode and crashes](safe-mode.md)). |
| `tome/update.json` | What the update check last found ([Updates](updates.md)). |
| `tome/cache/`, `tome/packages/` | Working copies Tome makes. Don't change them; Tome cleans them up. |

Tome never changes the game's own files. Everything it adds is
`tome.mix` and the `tome/` folder.

## Linux and Wine

Install Tome the same way: unpack the zip into the game folder inside your
Wine prefix, next to `war3.exe`, and start the game as you usually do.
Tome is tested mostly under Wine so far.

Under Wine, Tome turns on a few extra fixes for problems that only happen
there: textures going white or the picture getting darker after Alt+Tab
in fullscreen, and movies that hang or crash under some Wine and Proton
versions. They're listed in [Built-in fixes](fixes.md). They aren't used
on Windows.

## Updating

Tome can check for new versions itself if you let it ([Updates](updates.md)).
To update by hand, close the game and unpack the new zip into the
Warcraft III folder again. Your mods and settings are kept.

## Next

- [Using mods](using-mods.md): how to add mods and turn them on.
- [The Mods menu](mods-menu.md): every page of the menu.
