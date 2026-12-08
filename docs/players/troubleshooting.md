# Troubleshooting

## tome.log

Most answers start with Tome's log: `tome/tome.log` in your Warcraft III
folder. It's a text file; open it in any text editor.

- **It's written anew each time the game starts.** After a problem, copy
  it somewhere before you start the game again, or the old log is gone.
- Each line has a time, a thread number and a level:
  `[12:34:56.789] [ 1234] [WARN ] ...`. `INFO` lines say what Tome did,
  `WARN` lines something worth knowing, and `ERROR` lines something that
  failed.
- Useful lines near the top: `Tome <version> starting`, `Recognized
  Warcraft III <version>`, the `Patches:` line (what each
  [built-in fix](fixes.md) did), and `Mods: <n> installed, <n> active`
  followed by a line per mod with its state.
- In a game, `/tome logs warn` shows the last warnings and errors without
  leaving the game ([Chat commands](chat-commands.md)).

## There's no Mods button

Check that `tome.mix` is directly in the Warcraft III folder, next to
`war3.exe`, and not in a subfolder. If it's there, open `tome/tome.log`:

- **No `tome/tome.log` at all:** Tome didn't load. Check where `tome.mix`
  is again, and that your antivirus didn't remove it (below).
- `This game build is not supported (no mappings for it). Tome is idle; the
  game will run unmodified.`: your game version isn't one Tome supports.
  Tome runs on 1.21b to 1.27b ([Supported game versions](game-versions.md));
  your version is at the bottom right of the main menu. The game runs as
  it would without Tome.
- `game.dll doesn't match the <version> mappings (... symbol(s) differ;
  modified by another tool?). Tome is idle`: your game's `game.dll` is a
  supported version, but its code differs from what Tome expects, usually
  because another tool changed it. Tome changes nothing in that case.
- `Running inside the World Editor; editor support isn't implemented yet.
  Tome is idle.`: Tome doesn't do anything in the World Editor yet.
- `Mod menu unavailable: ...`: Tome runs, but couldn't add its menu.
  Report it ([below](#reporting-a-bug)).

When Tome is idle, the window title doesn't show `[Tome ...]` either.

## A mod won't turn on

Open **Mods**, find the mod and click **Details**. Its status, and the
**Problems** section, say why. The common reasons:

- **New code / New files: not allowed yet**: click **Enable** to allow it
  ([Using mods](using-mods.md#why-new-mods-start-turned-off)).
- **Signer changed: not allowed yet**: the new version isn't signed by the
  same key as the one you allowed. Check with the mod's author before you
  allow it.
- `needs "<id>" ...`: it needs another mod that's missing, turned off or a
  different version ([Using mods](using-mods.md#dependencies)).
- `supports game ...`, `is for Reign of Chaos ...`, `needs Tome ...`: it
  isn't made for your game, your edition or your Tome version
  ([Using mods](using-mods.md#mods-for-other-game-versions-or-another-tome)).
- `crashed in ...`: it crashed and Tome turned it off. Turn it off and on
  again to retry, or tell its author
  ([Safe mode and crashes](safe-mode.md#when-a-mod-crashes)).
- **Waiting (...)**: you're in a multiplayer game or a replay; it starts
  when the game ends.
- `duplicate id`, `the folder <f> has the same id and is used instead`: two
  copies of the same mod are installed. Remove one.
- An error about `tome.mod.json`: the mod's files are broken or not made
  for this version of Tome. Tell its author.

## The game crashes

- **At startup, before the main menu:** hold **Shift** while the game
  starts to get [safe mode](safe-mode.md), then turn off the mod causing
  it. After three such starts in a row, Tome switches to safe mode by
  itself.
- **In a game or on a menu:** look in `tome/crashes/` for a report. Its
  first line usually names the file the crash happened in; if that's a mod,
  turn the mod off. See [Crash reports](safe-mode.md#crash-reports).
- **Only with a certain map:** Tome's [built-in fixes](fixes.md) refuse
  some things maps do. `tome.log` says when one did. If you suspect a fix,
  turn it off for one start with `-tomenopatch=<name>` to see whether it's
  the cause, and report it.
- **Also with every mod off, in safe mode:** report it; it may be Tome or
  the game.
- **After updating Tome:** see
  [If a new version of Tome won't start](safe-mode.md#if-a-new-version-of-tome-wont-start).

## A sound settings dialog appears over the main menu

That's the game's own dialog, not Tome's: the game shows it when it finds
no sound device. Check that your computer (or Wine) has a working sound
output.

## Antivirus warnings

Tome changes another program's code while it runs, which some antivirus
programs flag for that alone. Get Tome only from its
[releases page](https://github.com/reignoforder/tome/releases), and
compare the SHA-256 of your download with the one listed in the release's
`SHA256SUMS`. If your antivirus removed `tome.mix`, Tome won't load at all.

## Known issues

- **Only versions 1.21b to 1.27b** are supported: not 1.28 and later, nor
  anything before 1.21b. On any other version Tome stays idle
  ([Supported game versions](game-versions.md)).
- **Tested mostly under Wine** so far; testing on Windows 10 and 11 is still
  to come.
- **Online play:** LAN games, hosting and replays work. Saved multiplayer
  games, joining someone else's game over the internet, Battle.net and
  private servers haven't been tested yet.
- **Chat commands** (`/tome ...` and mods' own) work during a game only,
  not in the lobby or Battle.net chat.
- **A disabled mod's interface** is hidden rather than removed; it goes
  away when you leave that screen.
- **Widescreen:** changing the setting applies to the interface from the
  next screen, not at once. The minimap's camera box keeps its 4:3 size.
  It hasn't been tested with mods that scale the in-game interface below
  100%.

## Reporting a bug

Open an issue on
[Tome's issue tracker](https://github.com/reignoforder/tome/issues) and
choose **Bug report**. It asks for:

- **What happened**, and the steps to make it happen again;
- **Tome version**: the window title (`[Tome 0.1.0]`) or the start of
  `tome.log`;
- **Game build**: the version at the bottom right of the main menu;
- **System**: Windows 11, 10, 7 or 8, Wine or Proton on Linux, Wine on
  macOS, or other;
- **Mods**: the mods you use (the `Mods:` list in `tome.log`), and whether
  the problem also happens in safe mode;
- **tome.log**: attach `tome/tome.log`, and after a crash the report from
  `tome/crashes/` too.

A problem with one mod, but not Tome, belongs with that mod's author first.

**Security problems** (a way around mod approval, or a map or player
making Tome or the game run code or write files) don't go in a public
issue: report them privately, as [Security](../security.md) explains.

Ideas and requests: choose **Feature request** instead.
