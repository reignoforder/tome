# Updates

Tome can tell you when a new version is out and install it for you. It
only does so if you allow it.

## The first start

The first time you reach the main menu with Tome, a popup asks **Check for
Updates?**:

- **Check for Updates**: Tome checks once a day (below).
- **Don't Check**: Tome makes no connection of its own.

Either answer is saved. If the popup goes away without an answer, Tome asks
again at the next start. You can change your answer any time in
**Mods > Tome > Settings > Check for Updates**
([Tome's settings](settings.md)).

## How the check works

- At most **once a day**, when the game starts, Tome asks GitHub for
  the latest Tome release.
- Tome only tells you about a release that is **signed with Tome's release
  key**. A release without a valid signature is treated as a failed check.
- A failed check (no connection, for example) is written to `tome.log` and
  shown on the Tome page, and Tome tries again at the next start.
- The **Updates** line on the Tome page (**Mods > Tome**) shows what the
  last check found.

## When there's a new version

A **Tome Update** popup says which version is out and shows the SHA-256 of
its zip. It offers:

- **Update Now**: downloads the new version, checks it against the signed
  release, and installs it. It takes effect when the game restarts; a
  **Tome Updated** popup then offers **Restart Now** or **Later**.
  Restarting in a game leaves that game.
- **Release Page**: opens the release's page in your browser, which says
  what changed.
- **Not Now**: closes the popup.

Each version is offered once. After **Release Page** or **Not Now**, the
same version isn't shown again; the Tome page still lists it, and you can
update by hand.

## What an update changes

An update replaces only `tome.mix` and Tome's own texts (`tome/README.txt`,
`tome/DISCLAIMER.txt` and `tome/licenses/`). Your mods, their settings and
Tome's settings stay as they are; nothing else in the zip is used.

The previous version is kept as `tome.mix.old` until the new one has
started successfully, then removed.

If the new version fails to start **twice in a row**, the start after that
puts the previous version back (the new one is kept as `tome.mix.failed`),
and the previous version runs from the next start. Tome doesn't offer that
version again.

## If an update fails

An **Update Failed** popup says why; nothing was changed. You can download
the new version from the release page and install it by hand, as when
installing.

If your Warcraft III folder is under `Program Files` and the game doesn't
run with administrator rights, Tome can't write to it, so the update fails
there. Install the update by hand instead.

## Install Updates Automatically

With **Install Updates Automatically** on (**Mods > Tome > Settings**, off
by default, only together with **Check for Updates**), Tome installs a new
signed version as soon as it finds it, without asking. It runs from the
next start; Tome never restarts the game for it. A **Tome Updated** popup
says it was installed automatically. If the install fails, you get the
**Update Failed** popup, and Tome doesn't try that version again by itself.

## Updating by hand

1. Close the game.
2. Download the new `tome-<version>.zip` from the
   [releases page](https://github.com/reignoforder/tome/releases).
3. Unpack it into your Warcraft III folder, as when
   [installing](installing.md), and replace the files.

Your mods and settings stay.

## Privacy

The update check is Tome's only connection of its own, and it runs only if
you allow it.

- The check asks GitHub for the latest release. The request carries Tome's
  version and nothing about you or your mods. GitHub sees your IP address,
  as with any website.
- Nothing is downloaded unless you click **Update Now** (or turned on
  **Install Updates Automatically**).
- An update is only installed if it's signed by Tome's developers.

More in [Uninstalling and privacy](uninstalling.md#privacy).
