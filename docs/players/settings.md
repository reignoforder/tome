# Tome's settings

Tome's own settings are in the Mods menu: **Mods > Tome > Settings**. They
work like a mod's settings: click a button to change it
([The Mods menu](mods-menu.md#settings)). Mods have their own settings on
their own pages.

Tome saves them in `tome/settings.json`, in your Warcraft III folder. You
can also edit that file by hand while the game is closed. Each setting
below lists its key in the file.

## Language

Key: `language`. Default: **Automatic** (`"auto"`).

The language of Tome's own menus: the Mods menu, Tome's settings and the
restart prompt. **Automatic** follows Windows' display language, and uses
English if Tome has no translation for it. You can also pick a language
yourself: English, or one of the translations Tome includes (German,
Russian and Simplified Chinese so far).

The change applies at once, from the next page the menu shows. Mods'
own text, the game's text and Tome's log aren't affected. For a language
whose letters the game's font doesn't have (Russian, Chinese on the
English game), Tome's menus use another font from the game's files that
has them.

You can add a translation of your own in `tome/lang/`; see
[Translating Tome](../translating.md).

## Widescreen

Key: `widescreen`. Default: **On**.

Shows more of the map at the sides on a screen wider than 4:3, instead of
stretching the picture, and keeps the interface in proportion. See
[widescreen](fixes.md#widescreen) in Built-in fixes for what it changes.

When you change it, the interface follows from the next screen: the next
menu screen or the next game. A window at 4:3 is the same either way.

It also applies in multiplayer: as in later official patches, a wider
window sees more of the map.

## Check for Updates

Key: `update_check`. Default: **Off**, but Tome asks on the first start.

Once a day at startup, Tome asks GitHub whether there's a newer Tome and
tells you. It installs nothing unless you click **Update Now**. See
[Updates](updates.md). Turning it on checks at once if a check is due.

## Install Updates Automatically

Key: `update_install`. Default: **Off**.

Only with **Check for Updates** on. Installs a new Tome as soon as it's
found, without asking, if it's signed with Tome's release key. It runs
from the next start; the game isn't restarted for it.

## Stop on Memory Corruption

Key: `harden_heap`. Default: **Off**.

Ends the game at once if Windows finds the game's memory corrupted, as an
exploit might do, instead of letting it run on. Applies from the next
start, since Windows can't turn it off in a running game.

When it ends the game this way, Windows does it directly, so there may be
no Tome crash report, only Windows' own. It has no effect under Wine.

## Patch: \<name\>

Keys: `patch.<name>`, for example `patch.blp-guard`. Default: **On**.

One switch for each of Tome's [built-in fixes](fixes.md) (except widescreen,
which has its own setting above). Each switch's description starts with
what the fix does this session:

- "In force." The fix is applied.
- "Not in force now: ..." It isn't, followed by why: you turned it off,
  it isn't needed here (the Wine-only fixes on Windows), it isn't
  available on your game version, or it failed.

Turning a fix off or on applies **from the next start**: fixes are put in
place when the game starts and aren't taken out while it runs.

Some of these fixes close security holes that maps can use. If you turn
one off to test something, turn it back on afterwards. In multiplayer, a
few of them must be the same for every player
([Multiplayer](multiplayer.md#built-in-fixes-in-multiplayer)).

### Turning fixes off for one start

The command-line option `-tomenopatch=<name>` turns a fix off for one start,
without changing your settings:

- one fix: `-tomenopatch=widescreen`
- several: `-tomenopatch=widescreen,blp-guard`
- all of them: `-tomenopatch=all`

Add it to the command that starts the game, for example in a shortcut
after `war3.exe`. Names are the ones in [Built-in fixes](fixes.md), in any
case. A name Tome doesn't know is noted in `tome/tome.log`.

`tome/tome.log` says which fixes are off and why, on its `Patches:` line.

## Other options on the command line

- `-tomesafe` starts in safe mode: every mod off for that start. See
  [Safe mode and crashes](safe-mode.md).
