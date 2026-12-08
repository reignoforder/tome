# Safe mode and crashes

## Safe mode

In safe mode, Tome starts with every mod turned off: no mod's code runs and
none of their files are given to the game. Tome itself and its
[built-in fixes](fixes.md) still run. Use it when a mod causes trouble, to
get to the Mods menu and turn that mod off.

### Starting in safe mode

Any of these starts the game in safe mode:

- **Hold Shift** while the game starts.
- **Start the game with `-tomesafe`** on its command line (in a shortcut,
  after `war3.exe`).
- **Turn it on in the menu:** **Mods > Tome > Safe Mode** turns it on at
  once for the rest of the session.
- **After a crash loop**, Tome turns it on by itself (below).

`tome/tome.log` says that safe mode is on and why. The Mods menu shows
**Safe mode** in its summary, and the mods you had on as
**Disabled (safe mode)**.

### Finding the mod that causes trouble

Safe mode doesn't change your saved choices: the mods you had on are still
marked on for the next normal start. During a safe mode session you can
turn mods on one at a time with **Enable**, and they run as usual, so you
can find the one that causes the problem. **Disable** the bad one: that
choice is saved.

### Leaving safe mode

- **Mods > Tome > Normal Mode** ends safe mode at once: the mods you had on
  start, and the next start is a normal one too.
- Or close the game and start it again normally (unless you chose **Keep
  Safe Mode** after a crash loop: then use **Normal Mode**).

## Crash loops

If the game doesn't reach the main menu **three starts in a row** (because
it crashed, or was closed, before getting there), Tome starts the next one
in safe mode by itself. A start counts as good once the main menu (or a
game) has been showing for about 5 seconds. Starts of the World Editor
don't count.

That start shows a **Safe Mode** popup: it says the game closed before the
main menu the last three times, names the last crash if Tome wrote a report
for it, and asks whether to keep safe mode:

- **Keep Safe Mode**: the next starts are in safe mode too, until you click
  **Normal Mode** on the Tome page.
- **This Start Only** (also Enter or Esc): only this start is in safe mode.

If the game crashes again in safe mode, the next start stays in safe mode.

## When a mod crashes

Tome runs each call into a mod under a guard. When a mod's code crashes
there, Tome stops that call, turns the mod off, and the game goes on. You
see it in the Mods menu: the mod's status says `crashed in ...`, and its
**Details** page shows where, under **Problems**. `tome/tome.log` has the
same line, starting with the mod's id.

The mod stays off until:

- its DLL changes (a new version), or
- you turn it off and on again in the Mods menu (or with `/tome disable`
  and `/tome enable`).

The guard can't catch everything: a crash in a thread a mod started itself,
a crash in the game's own code, and some kinds of errors end the game. For
those, Tome writes a crash report.

In a multiplayer game, a required mod that crashes is stopped too, and the
game may then go out of sync.

## Crash reports

When the game crashes, Tome writes a report into `tome/crashes/` before
the game's own error window appears:

- `crash-<date>-<time>.txt`: what crashed and where, which mods were
  running, and the last 80 lines of `tome.log`. You can read it in any text
  editor. Its first line sums up the crash, for example
  `access violation writing 0x00000000 at crash.1.dll+0x1420 (mod crash)`:
  the file named there is usually the culprit, and a mod's DLL shows up
  under the mod's id.
- `crash-<date>-<time>.dmp`: a memory dump for whoever investigates the
  crash.

Tome keeps the five newest reports. The `.dmp` file can contain parts of
the game's memory: share it only with people you'd trust with that.

There may be no report when Windows ends the game directly, for example
with [Stop on Memory Corruption](settings.md#stop-on-memory-corruption) on.

## If a new version of Tome won't start

If a Tome installed by [Update Now](updates.md) fails to start twice in a
row, the start after that puts the previous version back, and it runs from
the next start.

To go back by hand: close the game, delete `tome.mix`, and rename
`tome.mix.old` to `tome.mix`. To remove Tome completely, see
[Uninstalling](uninstalling.md).

## What to send in a bug report

See [Reporting a bug](troubleshooting.md#reporting-a-bug). In short:
`tome/tome.log`, the crash report from `tome/crashes/` if there is one,
your game version, your Tome version, the mods you use, and whether it also
happens in safe mode.
