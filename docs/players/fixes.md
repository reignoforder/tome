# Built-in fixes

Tome fixes some of the game's own bugs and security holes. These fixes
(called patches in `tome.log` and in the settings) are part of Tome: they
work with or without mods, and no mod can turn them off. They change the
game only in memory while it runs, like the rest of Tome.

Every fix is **on by default**. You can turn each one off in
**Mods > Tome > Settings** ("Patch: \<name\>", from the next start), or for
one start with `-tomenopatch=<name>` ([Tome's settings](settings.md#patch-name)).

A fix is only used where it fits: on game versions where Tome knows the
code it changes, and for the Wine fixes, only under Wine. `tome/tome.log`
lists what each fix did on its `Patches:` line, and each switch in the
settings says whether its fix is in force.

**Most fixes have no reason to be turned off.** The switches are there in
case a fix causes a problem of its own: if you suspect one, turn it off,
see whether the problem goes away, and report it
([Troubleshooting](troubleshooting.md#reporting-a-bug)). Fixes marked
*security* below close holes that maps can use against you: turn those
back on afterwards.

## Security fixes for maps

Maps you download, and maps a game's host sends you, contain scripts and
files the game runs and reads. These fixes close holes in how the game
handles them.

### memhack-guard

*Security. Counts in multiplayer.*

Closes the JASS "memhack" trick. A map script that gives a local variable
the name of a global variable of another type changes that global's type,
which lets the script read and write the game's memory and run code of its
own. Maps that do this are known as virus or ACE (arbitrary code
execution) maps. With the fix, the trick no longer works, and scripts that
don't use it behave as before.

Tome also checks each map's script as it loads. When it finds the trick,
it says so at the start of the game ("This map's script gives ... local
variable(s) a global's name and another type ... Tome blocks it") and lists
the places in `tome.log`.

The hole is in 1.24a to 1.27b; on older versions a local can't take over
a global's type, and the fix isn't needed there (the map check still
reports the names it finds).

When you might turn it off: some maps use this trick on purpose, through
memory hack libraries (mostly made for 1.26a), and can't work with the fix
on. Turn it off only for a map you trust completely: it's the same trick
harmful maps use.

### path-sanitizer

*Security. Counts in multiplayer.*

Refuses dangerous file names in the 38 map script functions that take a
file path. On these game versions, functions such as `PreloadGenEnd`,
`InitGameCache` and the saved game functions write files inside the game
folder, and a name such as `..\..\Start Menu\...\x.bat` would let a map
write a file anywhere the game can. Others read a file by name and could
run or load a planted one.

Refused: absolute paths, drive letters, `..`, device names, names that are
too long, and, for functions that write, names a program or script would
have (`.exe`, `.dll`, `.bat`, `.vbs`, `.lnk` and others). The refused call
does nothing. Refusals are logged in `tome.log`.

When you might turn it off: a map you trust that saves data under such a
name and no longer works.

### blp-guard

*Security.*

Refuses malformed BLP textures. The game's texture loader trusts the sizes
written in the file, so a crafted texture in a map or a mod reads past the
end of the file: a crash, at the least. With the fix, such a texture fails
to load instead, and the rest of the game goes on.

When you might turn it off: a texture that showed before no longer does.

### lan-map-guard

*Security.*

Refuses a map path from a game's host that would make your game open a file
outside the `Maps` folder, or a device. The game checks the path a host
sends but lets `..` and some device names through, so a host could make
your game look for and open files elsewhere on your disk. With the fix you
can't join a game with such a path; normal hosts' paths aren't affected.

### jass-token-guard

*Security. Counts in multiplayer.*

A text, comment or name over 2100 characters in a map's script overruns
the game's script compiler: a crash at around 4000 characters, silent
memory corruption below that. With the fix, the compile stops instead: the
map doesn't load and the game goes back to the menu, as for any map whose
script doesn't compile. `tome.log` says why.

When you might turn it off: maps with such a long text between 2101
characters and the length that crashes may have loaded before (with
corrupted memory). They don't load now.

## Crash fixes for maps

### execute-func-guard

*Counts in multiplayer.*

A map that calls `ExecuteFunc` on a function that takes parameters crashes
the game. The fix refuses that call: nothing runs, as when the function
doesn't exist. Refused calls are logged.

### global-string-guard

*Counts in multiplayer.*

A map that sets a global variable's starting value with a function that
returns text (such as `I2S` or `GetLocalizedString`) crashes the game while
the map loads. With the fix the value is empty text instead.

### command-card-guard

Fixes buttons placed outside the command card, as patch 1.28 did:

- **On 1.27b**, maps can hide command buttons again with the two special
  positions they used for it, which 1.27b showed instead of hiding.
- **On 1.27a and earlier**, a button at a position outside the card is
  left off it, instead of crashing the game.

Only your own command card changes; nothing goes over the network.

## Picture and sound

### widescreen

Has its own setting: **Widescreen** in Tome's settings, not a "Patch:"
switch. On by default.

On a screen or window that isn't 4:3 (16:9, 16:10, 21:9), the game
stretches its 4:3 picture: units are a third too wide at 16:9, round
minimap icons become ovals, and you see no more of the map. With the fix:

- The game view keeps its proportions and shows more of the map at the
  sides, as in patch 1.29. A window narrower than 4:3 shows more at the top
  and bottom instead.
- The interface keeps its shape: what the game places at the screen's edges
  goes to the window's edges (the minimap and menu buttons at the left, the
  resource bar and command card at the right), and the portrait, info panel
  and inventory stay in the middle.
- The menus fill the window. The loading screen and the score screen are
  shown at 4:3 in the middle, with the same picture blurred and darkened at
  the sides.
- Clicks land where things are drawn.

A map with its own interface layout keeps its console as the map made it.
On game versions where Tome doesn't know the interface code, only the game
view is widened.

When you might turn it off: you prefer the original look, or a map's or
mod's interface doesn't fit with it. Changing the setting applies from the
next screen. See also the
[known issues](troubleshooting.md#known-issues).

### ambient-sound

Plays maps' day and night ambient sounds (birds, crickets, wind), which
patch 1.27a turned off and no later patch turned back on. The game's
**Ambient sounds** option still turns them off. Only 1.27a and 1.27b need
it; earlier versions play them already. Only what you hear changes.

### background-mute

Mutes the game while it's in the background, after Alt+Tab or whenever
another window is in front. The game kept playing its music and sounds.
Only the game's own sound is muted; other programs and the system volume
stay as they are, and a mute you set yourself in Windows' volume mixer is
left alone. If the game crashes while it's in the background, the next
start turns the sound back on.

When you might turn it off: you want to hear the game while you use
another window.

## Under Wine only

These fixes are used only when the game runs under Wine (or Proton). On
Windows they're skipped.

### d3d-reset-lights

In fullscreen with the Direct3D renderer, the scene got darker after each
Alt+Tab, because of a Wine bug that lost the game's lights. The fix keeps
them.

### gl-context-restore

In fullscreen with the OpenGL renderer, most textures came back white after
Alt+Tab. The fix rebuilds the game's OpenGL state when the game comes back,
so everything loads again.

### movie-display-reset

Movies (the intro and the campaign cinematics):

- in a window, could hang on a black screen when Wine refused to reset the
  display mode;
- in fullscreen under Proton, played small with black all around, or looked
  washed out and grainy because of a gamma change.

The fix plays them full screen in the desktop's own display mode, at their
own colors, and gives up on a display mode reset that doesn't work after
about a second.

### movie-frame-length

Under some Proton versions (GE-Proton 11), campaign cinematics crashed the
game on their first frame, also without Tome. The fix makes the movie
decoder hand Wine frames of the right size.

The intro movie at the very first start plays before Tome loads, so this
fix can't help that one.

## Fixes that count in multiplayer

The fixes marked *counts in multiplayer* change what map scripts do. If
players in one game differ on one of them (one has it off), a map that uses
what the fix closes may go out of sync. Tome checks this in the lobby along
with required mods: see [Multiplayer](multiplayer.md#built-in-fixes-in-multiplayer).

More technical details on each bug: [Known bugs in 1.27b](../known-bugs.md).
