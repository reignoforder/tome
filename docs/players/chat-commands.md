# Chat commands

Tome and mods add commands you type in the game's chat box, starting with
`/`. Press **Enter** to open the chat box, type the command and press
**Enter** again. The command isn't sent to the other players, and Tome's
answer shows in the game's message area, starting with "Tome:".

**Commands work during a game only**: not in the lobby, not on the menus
and not in Battle.net chat. For the same things outside a game, use the
[Mods menu](mods-menu.md).

## Tome's commands

| Command | What it does |
| --- | --- |
| `/tome` or `/tome help` | Lists the commands. |
| `/tome list` | Lists every installed mod: its id, version and state, and why it isn't running. |
| `/tome enable <id>` | Turns the mod on, as **Enable** in the Mods menu does. For a mod you haven't allowed yet, this allows it. |
| `/tome disable <id>` | Turns the mod off. Mods that depend on it are turned off too; Tome says which. |
| `/tome reload` | Reloads every running mod that has a DLL, as if it had been rebuilt. |
| `/tome reload <id>` | Reloads that mod (and the mods that depend on it). |
| `/tome logs` | Shows the last 10 lines of `tome/tome.log`. |
| `/tome logs warn` | Shows the last warnings and errors only. |
| `/tome logs error` | Shows the last errors only. |
| `/tome logs <count>` | Shows that many lines, 1 to 30. Combines with `warn` or `error`, in either order: `/tome logs warn 20`. |
| `/tome perf` | Lists the running mods that take the most time, the busiest first (up to 8): time a frame on average and at most, and their slowest call. |

`<id>` is the mod's id, which `/tome list` and the mod's **Details** page
show. It isn't always the same as the mod's name. `/tome log` works the
same as `/tome logs`, and command names can be typed in any case.

Some answers you may see:

- `no mod "<id>"; see /tome list`: no installed mod has that id.
- `also disabled <ids> (they depend on <id>)`: turning one mod off turned
  these off too. Turning it back on doesn't turn them back on.
- `<id>: locked during this multiplayer game ...`: the mod is a required
  mod in a multiplayer game. The change is saved and applies when the game
  ends ([Multiplayer](multiplayer.md#in-the-game)).
- `nothing to reload (no running mod with a DLL)`.
- `unknown command "<word>"; try /tome help`.

## Mods' commands

Mods can add commands of their own, such as `/hello`. A mod's description
or its author tells you which ones it has. Like Tome's, they work during a
game only. A mod's command only exists while the mod is running.

Mods can't take over Tome's `/tome`, nor the game's own local commands
(`/fps`, `/mapname`, `/squelch`, `/unsquelch`, `/ignore`, `/unignore`,
`/showminimapsignals`, `/hideminimapsignals`).
