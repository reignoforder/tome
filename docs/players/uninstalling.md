# Uninstalling and privacy

## Uninstalling

1. Close the game.
2. Delete `tome.mix` from your Warcraft III folder (and `tome.mix.old` or
   `tome.mix.failed`, if an update left one there).

The game is back to how it was: Tome never changes the game's own files.

To also remove your mods, their settings, Tome's settings, its log and its
crash reports, delete the `tome/` folder as well. Keep it if you might
install Tome again: your mods and settings will still be there.

## Privacy

**Tome makes no internet connections of its own** unless you allow the
update check.

- **The update check**, if you allow it (asked on the first start; **Mods >
  Tome > Settings**), asks GitHub once a day for Tome's latest release. The
  request carries Tome's version and nothing about you or your mods.
  GitHub sees your IP address, as with any website. Nothing is downloaded
  unless you click **Update Now** (or turn on **Install Updates
  Automatically**). See [Updates](updates.md).
- **In a multiplayer game**, the other players see your *required* mods
  (those every player of a game needs): each one's id, version and a hash
  of its files. In a lobby, a host running Tome with required mods sends
  its list to each player, and a player with Tome answers whoever sent one;
  nothing is sent otherwise. In a game, every player with required mods
  sends the list to the others, so it's also recorded in the game's
  replay, which anyone you share it with can read. Mods that are only for
  you (client mods) aren't sent. See [Multiplayer](multiplayer.md).
- **Logs and crash reports stay on your computer** unless you share them:
  `tome/tome.log` and `tome/crashes/`. Crash reports (the `.dmp` files)
  can contain parts of the game's memory; look at what you share.
- **Mods** are other people's programs. A mod with a DLL can do anything a
  program on your computer can, including connecting to the internet. What
  Tome promises here is about Tome, not about the mods you allow.

The full text: [Disclaimer](disclaimer.md).
