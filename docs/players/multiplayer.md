# Multiplayer

## What works

- **LAN games**, hosting and joining, are tested.
- **Replays** are tested.
- **Not tested yet:** Battle.net, private servers, joining someone else's
  game over the internet, and saved multiplayer games. They may work, but
  nobody has checked.

Some online services don't allow a modified game; read the
[Disclaimer](disclaimer.md) before you play online with Tome.

## Required mods and client mods

Warcraft III runs a multiplayer game on every player's computer at once,
step by step. If one computer computes something the others don't, the
game goes out of sync ("desyncs") and players get dropped.

So each mod says whether it changes the game for everyone
([Using mods](using-mods.md#required-mods-and-client-mods)):

- **Client mods** change things only for you, such as the interface.
  Other players don't need them, and Tome doesn't tell anyone about them.
- **Required mods** change the game itself. Every player needs the same
  version, with the same files.

Tome compares required mods by id, version and a hash of their files. A
`.tome` package and the same mod as a folder count as the same.

## In the lobby

When you host a game and have required mods running, Tome sends your list
to each player who joins. A player with Tome answers with theirs. These
messages go through the lobby chat, but Tome hides them; what it has to
tell you shows in the chat area, starting with "Tome:".

As a player who joined, you see one of these:

- "The host has no required mods, like you."
- "Your required mods match the host's (...)."
- "Your required mods differ from the host's: ... The host can't start the
  game until they match, unless it starts anyway."
- "The host didn't send its required mods ...": shown after about 5
  seconds when you have required mods and the host sent nothing. The host
  may not run Tome. If it doesn't, nobody checks your mods against the
  host's, and the game may desync.

### Starting the game

When the host presses **Start**, Tome checks every player's list. If one
differs, or a player hasn't answered (because they don't run Tome, or not
yet), the game doesn't start. The lobby says:

"The game can't start: every player needs the same required mods."

followed by each player and what differs: a mod they're missing, one they
have extra, or a different version or files. To fix it, the players
install the same version of each required mod, or turn off the ones the
others don't have.

**Starting anyway:** the host can press **Start** a second time within
10 seconds. The game then starts with "Starting anyway: the game may
desync." Use this only when you know the difference doesn't matter.

A host without required mods sends nothing, so players without Tome see
nothing at all.

## In the game

About 2 seconds into a game, every player's required mods are compared
again. If they differ, everyone with Tome sees "The players' required mods
differ; the game may desync." with a line per difference. A player without
Tome counts as having no required mods.

While a game with more than one person, or a replay, is running, required
mods can't change: turning them on or off, reloading them, or replacing
their files waits until the game ends
([Using mods](using-mods.md#waiting-during-multiplayer-games)). Only a crash
stops one, and then the game may desync. Single player games aren't
affected.

### Desync checks

Required mods can also let Tome check, during the game, that they're doing
the same thing on every computer. Every 3 seconds of game time, Tome
compares them between the players. When a mod differs, you see:

"\<mod\> differs between you and \<player\> at \<time\>: the game may go out of
sync. Details in tome.log."

That tells you which mod and whose computer, which is the information a
mod's author needs to fix it. Only the first difference per mod and player
is shown. Mods that don't support the check aren't checked.

## Replays

A game's replay records the players' required mods. When you watch it,
Tome compares them with yours. If they differ: "This replay was recorded
with other required mods than yours; it may not play back correctly."
Install the same versions to watch it as it was played.

Desync checks also run in replays, against the recorded game: "\<mod\>
plays this replay differently from the recorded game (\<player\>'s
computer) at \<time\>."

## Built-in fixes in multiplayer

Five of Tome's [built-in fixes](fixes.md) change what map scripts do:
memhack-guard, path-sanitizer, execute-func-guard, global-string-guard and
jass-token-guard. If players differ on one (one of them turned it off), a
map that uses what the fix closes can desync.

Tome counts each of these that's off like a required mod. When only fixes
differ, the host sees "The game can't start yet: players differ in Tome's
built-in patches (only maps that use the exploits they close can desync)."
The host can still start anyway by pressing **Start** again within 10
seconds. Most maps don't use those exploits, so most games run fine.

A player without Tome in a game hosted by a player with every fix on isn't
noticed: nothing in the lobby tells them apart from a Tome player with
nothing to report.

## What other players see

- Your **required** mods: each one's id, version and a hash of its files.
  The replay records them too, so anyone you share it with can read them.
- Not your client mods, your settings or anything else.

Tome never downloads or installs a mod from another player or a map. A
missing required mod is something each player installs themselves.

## Other differences

- With [widescreen](fixes.md#widescreen) on, a wider window sees more of
  the map, as in patch 1.29.
- Chat commands (`/tome ...` and mods' own) work in games, not in the lobby
  ([Chat commands](chat-commands.md)).
