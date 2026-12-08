# The Mods menu

The Mods menu is where you manage mods and Tome itself. It looks and works
the same on the main menu and in a game.

## Opening it

- **On the main menu:** click **Mods** (above **Quit**), or press its
  shortcut **M**. The panel opens on the left; the game's own buttons on the
  right still work, and clicking one closes the panel.
- **Anywhere:** press **Ctrl+F10**. On the main menu it opens or closes the
  panel. In a game it opens the game menu (as F10 does) with the Mods page
  showing.
- **In a game:** press **F10** (or the menu button) and click **Mods**,
  next to **Options**.

You can change Ctrl+F10 on the [Keybinds](#keybinds) page.

## Moving around

- Each page has up to four buttons along its bottom. **Back** goes to the
  page before; **Done** closes the menu.
- **Esc** goes back one page. On the list, it closes the menu (in a game:
  back to the game menu).
- Lists longer than a page get **Previous** and **Next** buttons. They
  wrap around: **Next** on the last page goes to the first. The main menu
  shows 8 rows a page, the in-game menu 6.

## The list

The first page lists every installed mod: its name, version, icon and
status. The summary at the top says how many are installed and active,
and **Safe mode** while safe mode is on.

Each row has:

- **Details**: opens the mod's [Details](#details) page.
- **Enable** or **Disable**: turns the mod on or off. A mod whose
  `tome.mod.json` can't be read has no such button.

The status in a row is one of these:

| Status | Meaning |
| --- | --- |
| **Active** (green) | The mod is running. |
| **Disabled** | You turned it off. **Disabled (safe mode)** while safe mode is on. |
| **Waiting (...)** (yellow) | It's held until a multiplayer game ends ([Using mods](using-mods.md#waiting-during-multiplayer-games)). |
| **New code: not allowed yet**, **New files: not allowed yet** (yellow) | A new mod you haven't allowed yet. **Enable** allows it ([Using mods](using-mods.md#why-new-mods-start-turned-off)). |
| **Code changed** / **Files changed: not allowed yet** (yellow) | The mod's files changed since you allowed it. |
| **Signer changed: not allowed yet** (red) | The new version isn't signed by the key you allowed. |
| Other red text | The mod can't run: the first line of the reason. **Details** has all of it. |

A note may follow in yellow: "restart to apply asset changes", "asset
changes apply at the next map or menu", or "locked during this multiplayer
game".

With no mods installed, the list says where to put them.

The bottom buttons: **Previous**, **Next**, **Tome** (the
[Tome page](#the-tome-page)) and **Done**.

## Details

Everything Tome knows about one mod:

- its description and authors;
- **Id** and **Folder** (or **Package** for a `.tome` file), under
  `tome\mods\`;
- **Sync**: "required, every player needs it" or "client, only you"
  ([Multiplayer](multiplayer.md));
- **Turning it on or off**: "applies at once", "applies at the next map"
  or "needs a restart";
- **Status**, as in the list;
- **Code SHA-256** (or **Files SHA-256**) and **Signed by**, for a mod with
  code or game files;
- for a mod you haven't allowed yet, what it can do, and a warning when
  the signer changed;
- **Time**, for a running mod with code: how much time it takes each frame
  on average and at most, and its slowest call. Yellow when it's slow;
- **Keybinds**: the mod's keyboard shortcuts and their keys;
- **Problems**: every error and warning in full, including where a mod
  crashed.

The bottom buttons: **Enable** or **Disable**, **Settings** (only if the
mod has settings) and **Back**.

## Settings

A mod's settings, two rows each: the name and its value or button, then a
short description.

- **On/off settings** and settings with a list of choices: click the
  button to switch to the next value.
- **Numbers**: **-** and **+** change the value by a step, within the
  mod's limits. Some numbers have a text box instead.
- **Text and typed numbers**: a text box. **Enter** saves what you typed.
  Leaving the page, clicking anything else on the panel, or pressing Esc
  saves it too. A typed number is rounded and kept within the mod's limits;
  text that isn't a number is dropped and the box shows the value again.

Changes apply right away, and the mod is told about them. They're saved in
`tome/mods/config/<id>.json`.

The bottom buttons: **Previous**, **Next**, **Defaults** (puts every
setting of this mod back to its default) and **Back**.

## The Tome page

**Tome** on the list opens this page. It shows:

- Tome's version and the game version it recognized;
- the mods folder;
- **Updates**: what the update check last found, when it has run
  ([Updates](updates.md));
- **Safe mode**: off, or on with the reason.

The bottom buttons:

- **Safe Mode** / **Normal Mode**: turns [safe mode](safe-mode.md) on or
  off for this session. **Safe Mode** stops every mod at once; you can then
  turn them on again one at a time. Your choices in the list are kept.
  **Normal Mode** starts the mods you had on, and also makes the next start
  a normal one.
- **Settings**: [Tome's settings](settings.md).
- **Mods Folder**: opens `tome/mods/` in your file browser.
- **Back**.

## Tome's settings

Tome's own settings, shown the same way as a mod's: language, widescreen,
update check, and one switch for each built-in fix.
[Tome's settings](settings.md) describes each of them.

The bottom buttons: **Previous**, **Next**, **Keybinds** and **Back**.

## Keybinds

Every keyboard shortcut of Tome and your mods, one row each: what it does,
which mod it belongs to, and its key. The first one is Tome's own, "Open
the mod menu" (Ctrl+F10). The summary says how many there are and how many
have a conflict.

- **Change a key:** click the key's button. It shows `...` and the row
  says "Press a key. Esc cancels, Backspace clears." Press the new key,
  with Ctrl, Shift or Alt if you want. **Esc** keeps the old key;
  **Backspace** removes the key, so the shortcut has none.
- **Reset** (shown when a key differs from the mod's default) puts that
  one back.
- **Defaults** at the bottom puts every shortcut back to its default.

A conflict is shown in yellow next to the shortcut: two shortcuts with the
same key, or a key the game itself uses (control groups, hero keys, F9 to
F12, camera keys, command card letters, and the keys in your
`CustomKeys.txt`). Tome shows conflicts but doesn't refuse them.

How shortcuts behave:

- They don't fire while you type in the chat box or a text box.
- A key that ran a mod's shortcut doesn't reach the game.
- Holding a key down doesn't repeat the shortcut.

Your changes are saved in `tome/keybinds.json`.

The bottom buttons: **Previous**, **Next**, **Defaults** and **Back**.

## Popups

Tome and mods sometimes ask something in a popup (a restart, an update).
**Enter** picks the popup's default answer and **Esc** its cancel answer
(for example **Later** or **Not Now**). While
a popup is shown, other keys go to it, not to the game; Alt+F4 still works.
