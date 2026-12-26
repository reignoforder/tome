# Changelog

What changed in each release of Tome, newest first. Release versions follow
[Semantic Versioning](https://semver.org); while they start with 0, a minor
version (0.2.0) may change what mods or players rely on, and says so here.

## Versions

Tome has three version numbers, which move on their own:

- **The release version** (`0.2.0`: the project version in `CMakeLists.txt`,
  the tag `v0.2.0`, the zips' names, `[Tome 0.2.0]` in the window title).
- **The API version** (`TOME_API_VERSION` in `sdk/include/tome/tome.h`, the
  `api_version` a mod receives). It goes up by one whenever `tome.h` gains
  functions or fields, never for anything else. `tome.h` is append-only:
  nothing released is moved, removed or changed, and `tests/test_abi.cpp`
  pins every released field's offset, so a mod built against an older API
  version keeps working with every later Tome. A mod that needs something
  newer checks `api_version` (or `size`, for a struct's fields) first.
- **The mapping schema** (`"schema"` in `mappings/<build>.json`): the format
  of the game build's address and signature database, embedded in
  `tome.mix`.

A release lists the API version it ships. A release that adds API keeps the
API version of each addition in `tome.h` and `sdk/README.md` ("[14]").

## [0.2.0] - unreleased

API version 22 (0.1.0 shipped 16: this release adds versions 17 to 22).

**Upgrading from 0.1.0.** A mod names the Tome versions it works with
(`"tome"` in `tome.mod.json`), and Tome 0.2.0 refuses one that says
`">=0.1.0 <0.2.0"` until its range is changed (`">=0.2.0 <0.3.0"`). Nothing
else is needed: `tome.h` only grew, so a mod built against 0.1.0 runs as it
did, and the SDK's examples and templates have the new range.

In short, for players: widescreen is finished (the camera shows more at the
sides instead of zooming in, cinematics and the campaign screen fill a wide
window), the loading, credits and campaign screens were checked in 16:9, 21:9
and 5:4 on both renderers, and some bugs found in review are fixed. For mod
makers: messages in the lobby and between players, timers, desync checks, a
profiler, typed hooks for C, C++, Rust and WebAssembly mods, destroying
frames, and the installed mods' list for mod managers.

- **Widescreen: the world view no longer zooms in** (no API change). With
  the 2D UI the game's projection spread the field of view over the wider
  diagonal, so a 16:9 window saw 4% more than 4:3 at the sides and 22% less
  above and below (21:9: 38% less): the picture was zoomed in. The vertical
  angle now stays what it is at 4:3 and the view widens at the sides (33%
  more at 16:9). Picking, and the minimap's camera box (which was drawn at its
  4:3 size), follow.
- **Widescreen: cinematics and the campaign screen.** The letterbox bars of
  cinematic mode (the credits, every campaign cinematic) were 0.8 wide and
  left part of a wide window bare (the speaker's panel hung on black); they
  span the window. The campaign screen faded in from a black 4:3 box; the fade
  covers the window.
- **Debug script `dump:<Frame>`** logs a frame's rectangle in UI units
  (developer builds), used by the e2e test for the cinematic panel; the test
  folder links `Movies.off` as `Movies` so movies play in the tests.
- **`tools/ui-shots.sh`** takes scripted screenshots of the UI at any window
  shape (`TEST_WIDTH`/`TEST_HEIGHT`), with a showcase map
  (`tools/showcase-map.py`) that puts a hero, multiboard, leaderboard, timers,
  quests, dialogs, cinematics with fades and the victory screen on screen by
  chat command (`docs/building.md`, "Looking at the UI"). The e2e tests follow
  the window's shape. The coverage gate is 80% a section (sections under 10
  lines are listed, not judged).
- **Typed hooks and game calls** (no API change): `sdk/include/tome/tome_game.h`,
  generated from the mapping files (`tools/gen-game-header.py`, checked by a
  test), gives every mapped function with a signature a name macro
  (`TOME_FN_CTextFrame_SetText`), a function pointer type with its calling
  convention (`tome_fn_CTextFrame_SetText`) and an arguments struct laid over a
  hook's `call->args` (`TOME_ARGS(CTextFrame_SetText, call)->text`). The hello-cpp
  example uses it.
- **Typed hooks for Wasm mods** (API version 21): `hook` (C `tome_hook`, Rust
  `hook`) runs a module's handler before or after a mapped game function that
  takes only numbers and units, items and players and returns nothing or a
  number (63 on 1.27b: not the JASS natives, the CRT, crash handling, start-up
  or shutdown). The handler gets its arguments and result as a block of words
  it may change (floats, and the ints of a few functions whose ints are plain
  values; other ints may be indexes and stay read-only; the game never gets a
  pointer from a module), or skips the game's function in a BEFORE handler. `tome_wasm_game.h`,
  generated like `tome_game.h`, names each one and types its block.
- **Wasm mods in the lobby** (API version 21): `lobby_send`, `on_lobby_message`,
  `lobby_players` and `on_lobby_start` for WebAssembly mods, in C
  (`tome_lobby_send`, ...) and Rust, so a Wasm mod can do all the lobby does.

- **Mods that install mods: signers and reading a package** (API version 22):
  `tome_mod_info.signer` says who signed each installed mod (the key of its
  valid `tome.sig`, as the mod menu shows it), and `verify_package` reads a
  `.tome` file before it's installed, with Tome's own zip reader and rules:
  its id and version, whether it would run here (`check_metadata`), the code
  hash Tome will approve it by, and its signer. A mod manager no longer has
  to reproduce Tome's hash and signature rules, and compares what it
  expected with what Tome will see. C (`tome_has_verify_package`,
  `tome_mod_info_signer`) and Rust (`ModInfo::signer`, `Tome::verify_package`);
  no WebAssembly import (it takes a file path). `core/package_verify.*`,
  unit, host and Rust tests, and a fuzz target.
- **Destroying frames** (API version 21): `frame_destroy` (C, Rust and
  WebAssembly) and the JASS native `BlzDestroyFrame` destroy a frame made
  through Tome and the frames below it. The game unlinks it from its parent
  and its name table, so its name and context can be created again, and
  every pointer, JASS id and handle for it stops being a frame. Called from
  a click callback, it happens right after the click. Not for the game's own
  frames or Tome's. Every supported build (the slot is the same from 1.21b
  to 1.27b).
- **Mods: the lobby** (API version 21): a `"sync": "required"` mod can talk
  to its copies in a LAN or Battle.net game's lobby, before the game starts
  (`lobby_send`, `on_lobby_message`: up to 1 KiB, hidden lobby chat lines
  like the handshake's, only to players whose Tome answered, so nobody sees
  them), list who's there (`lobby_players`: host, Tome or not), show a line in
  the lobby's chat (`lobby_show`), and have a
  say in the start: `on_lobby_start` runs when the host presses Start, once
  the handshake passes, and a mod's refusal can't be overridden by pressing
  Start again; `lobby_start` presses it for the mod (for a mod that first
  makes sure of something with every player: the Geomancer mod sends each
  player the seed of a map to generate and starts once they all have it).
  WebAssembly mods get `lobby_show` and `lobby_start`; the rest is for
  DLL mods for now.

- **Tome in other languages**: the mod menu, Tome's settings and the
  restart prompt can be translated, German first. Tome > Settings >
  Language picks one; Automatic (the default) follows Windows' display
  language. Translations are JSON catalogs (`lang/`, compiled in); a
  player's own in `tome/lang/` adds a language or replaces a built-in one,
  to try a translation without building Tome (`docs/translating.md`,
  `tools/i18n.py`). German, Russian and Simplified Chinese are included.
  The English game's font has no Cyrillic or Chinese letters, so Tome's
  own frames get one from the game's files that has every letter of the
  language (Nimrod MT for Russian, Song Light for Chinese); the game's
  own text, and Tome's in English and German, keep the game's font.

- **More game versions: 1.22a to 1.27a.** Tome now runs on 1.22a, 1.23a,
  1.24a, 1.24b, 1.24c, 1.24d, 1.24e, 1.25b and 1.27a, besides 1.26a and
  1.27b, with every feature and built-in patch of 1.26a (1.27a: of 1.27b,
  but its command card setters are 1.26a's). Mods name them in
  `"game"` (`"1.24e"`, `">=1.22a"`). Their mappings were made by a new
  maintainer tool, `tools/re/port_mappings.py`, which ports a build's
  mapping to another one by matching their code, and checked by the game
  tests and the e2e test on each version's own files. memhack-guard is
  skipped on 1.22a and 1.23a: a local can't change a global's type there.
- **Supported game versions page** (`docs/players/game-versions.md`): the
  twelve versions with their `game.dll` versions, what works on each, the
  fixes that depend on the version and why, and what isn't supported;
  linked from the README, installing and troubleshooting.
- **And 1.21b**, the last build before 1.22a's new compiler. Much of its
  engine is in War3.exe, so a mapping can now place a function there
  (`"module": "war3.exe"`, also on an import), and Tome hooks it there;
  its frame classes come from the mapping (`"is"`), as the build has no
  RTTI. Every built-in patch that 1.21b's bugs need applies there, the
  widescreen fix with its UI part, and the sound start-up waits for mods
  through War3.exe's import of Miles. The game has no Always Show Health
  Bars option yet (`CGameUI.healthbars` isn't mapped). Builds before 1.21b
  aren't supported: their War3.exe is copy protected (SafeDisc), which
  doesn't run under Wine or on current Windows.
- **Every build maps what 1.27b and 1.26a map**, except what isn't in that
  build's code (a test lists each such name, the builds that lack it and
  why): the gateways loader, the slider setter, the Direct3D window
  procedure and the sprite view on 1.22a to 1.26a, and the graphics device,
  the Options screen, the JASS scanner, the JASS variable constructor
  (`JassVarDesc::ctor`) and more on 1.21b.
- **d3d-reset-lights on Direct3D 8**: 1.26a and older use Direct3D 8, whose
  LightEnable is another vtable slot than Direct3D 9's; the patch called
  Direct3D 9's slot on those builds (`EndStateBlock` there, with the wrong
  arguments). The slot now comes from the mapping.
- **The handshake on 1.21b to 1.23a** no longer lists memhack-guard as
  turned off (`patch:memhack-guard off #0`): it's skipped there because
  those builds don't have the bug, which is the same as being in force.
- **1.21b's lobby and chat box**: the handshake never saw 1.21b's LAN lobby
  (no required-mods check there), and mods' keys fired while a player typed
  a chat line in a game: the build has no RTTI, and its mapping lacked the
  two classes' vtables (`CGameChatroom`, `CChatEditBar`). A test now checks
  that every class Tome looks for is in the mapping. And its lines went out
  wrong: 1.21b's lobby send takes a message the sender builds, not the
  event (its old mapping had one stack argument too few, which corrupted
  the stack and crashed the other player's game). Tome now builds the
  message as 1.21b's own code does. A new maintainer check
  (`tools/re/check_rets.py`, the test `tome_mapping_rets`) compares every
  mapped signature with the `ret N` of its code, on every build.

- **Built-in patches can be turned off**: each has a switch in Tome >
  Settings ("Patch: <name>", on by default, from the next start), and
  `-tomenopatch=<name>[,<name>...]` (or `-tomenopatch=all`) turns patches
  off for one start. `tome.log` says which are off and why, and so does the
  switch's description. Mods still can't turn them off. In multiplayer,
  the patches that change what map scripts do count like required mods:
  the host is told when players differ on one, and can start anyway by
  pressing Start again (within 10 s; also for required mods).

- **Mods: versions and the installed mods** (API version 20): `version_compare`
  and `version_match` compare versions and check ranges by Tome's own rules
  (mods' semver and game versions, as `tome.mod.json` is checked; also for
  WebAssembly mods), `list_mods` lists every installed mod with its version,
  folder, state and why it isn't running, `TOME_EVENT_MODS_CHANGED` says when
  that list changed, `mods_dir` is where mods are installed, and
  `check_metadata` checks a release's `tome.mod.json` as Tome checks an
  installed one (game, edition, Tome, mapped names; also for WebAssembly
  mods). For mods that install and update others. The Rust crate wraps them
  all (`Tome::list_mods`, `Tome::check_metadata`, `Event::MODS_CHANGED`...).

- **Mods: timers** (`timer_start`, `timer_stop`, also for WebAssembly mods):
  a callback after a delay, once or repeating, on real time (every screen)
  or game time (a game only: follows the game speed, stops while paused,
  fires in the same game step on every player's computer, whatever their
  FPU settings: game time is counted in whole microseconds, ends with the
  game). Revoked on disable; the fake game's ticks move them in mods' tests.
- **Mods: desync checks** (`on_checksum`, `tome_hash_*`, also for
  WebAssembly mods): a `"sync": "required"` mod gives a hash of its game
  state; every 3 s of a multiplayer game Tome compares it between the
  players and tells the player which mod differs from whose computer, and
  when (also in replays, against the recorded game).
- **Mod profiler**: Tome times every call into a mod (its own code, not
  other mods' callbacks it causes, nor the game's function a replace hook
  hands on to). Loading, enabling, disabling and unloading count apart
  from the frames. The mod menu's Details page shows each
  running mod's time a frame, its peak and slowest call; `/tome perf` lists
  the busiest mods; a mod averaging over 4 ms a frame is named in `tome.log`.

- **Mods: messages between players** (`net_send`, `on_net_message`, also for
  WebAssembly mods): up to 1 KiB to the same mod on every player's computer,
  in the same game step, recorded in replays. From a game's first step on
  (not at `GAME_START`); in multiplayer, for `"sync": "required"` mods.
- **Mods: the game's host** (`host_player`, also for WebAssembly mods): the
  player slot of the player who created the current game.
- **The lobby handshake knows the host**: a client counts only the host's
  required mods and names any other player who sends a set. The host's
  router stamps every lobby line's sender, so a client can't pass for the
  host (checked in a LAN game).
- **lan-map-guard** (built-in patch): refuses a host's map path that would
  make the client open a file outside `Maps\` or a device.
- **jass-token-guard** (built-in patch): a string, comment or name over 2100
  characters in a map's script no longer writes past the JASS compiler's
  buffers (a crash at ~4000 characters, silent heap corruption below): the
  compile stops and the map goes back to the menu, as a map whose script
  doesn't compile does. 1.27b and 1.26a.
- **command-card-guard** (built-in patch, 1.28's fix): maps can hide command
  buttons again with the positions (0, -11) and (INT_MIN, INT_MIN) on 1.27b,
  and on 1.26a a button at a position outside the card is left off it
  instead of read past the grid (a crash).
- **path-sanitizer**: the natives that write a file also refuse a name a
  program or script would have (`.exe`, `.dll`, `.bat`, `.vbs`, `.lnk`,
  `.mix`, `.ax`, ..., also with the trailing dots and spaces or the `\.`
  component Windows drops, or under the 8.3 short name Windows may give it:
  `x.exe1` is also `X~1.EXE`), and a
  path component of only dots and spaces with two dots or more counts as
  `..`.
- **Stop on Memory Corruption** (Tome > Settings, off by default): Windows'
  heap termination on corruption, from the next start.
- **Widescreen: the menus' panels in proportion.** They were stretched
  across a wide window (a third too wide at 16:9) under buttons that
  weren't; now the menus fill the window as in 1.29, with the border on its
  edges and each panel in proportion on its side. The loading and score
  screens, whose art was stretched off the frames placed on it (the loading
  screen's minimap off its border), are laid out at 4:3 in the middle of the
  window, with the same art stretched, blurred and darkened filling the
  sides. Battle.net's login doors are stretched across the window (in
  proportion they left black sides, with the fields and buttons off the
  doors), and so is the layer that dims a menu behind a dialog (it left a
  bright strip at the left), and so is the Campaign screen's fade to black
  (it covered only the middle 4:3, the old menu showing at the sides while
  the screen went black). Battle.net's button bar keeps its buttons on
  their slots: its left part stays at the window's left, its end goes to
  the right edge, and empty slots fill the space between.
  A menu follows the window when its size changes (leaving fullscreen
  after a click on Battle.net's banner drew the right panel at its 4:3
  place, its edge a bar down the middle, until the next screen).
- **Widescreen: cinematics span the window.** The panel under a
  cinematic's subtitles and the letterbox bar at the top were 0.8 wide, as
  for a 4:3 screen: the panel, held by its right corner, left the bottom
  left of a wide window open beside the speaker's portrait.
- **Widescreen: the cursor is drawn where it points.** It was stretched with
  the menus' full-screen art, so in a wide window it was drawn further right
  than the pointer (a third at 16:9, in menus and games), and clicks landed
  left of it.

## [0.1.0] - 2026-11-05

The first public release. Warcraft III 1.27b (game.dll 1.27.1.7085) only;
API version 16.

### Loader

- `tome.mix` next to `war3.exe`, loaded by the game's sound library: no
  patched executable or injector. The build is identified by SHA-256 and by
  checking the bytes of every function before patching it; on any other
  build Tome logs it and stays idle.
- Mods in `tome/mods/`, as folders or `.tome` packages; `tome.mod.json`
  checked against its schema, dependencies resolved, problems reported per
  mod. Live toggling and hot reloading on the game's main thread.
- Mods with code run only after the user allows them once (a SHA-256 of
  their files); a changed package asks again unless signed by the same
  author (`tome.sig`, Ed25519).
- Crash isolation: a mod that faults is stopped with its dependents and the
  game runs on. Safe mode (Shift at start, `-tomesafe`, or after three
  starts that crash), crash reports in `tome/crashes/`.
- Built-in fixes for the game: the memhack guard (the JASS compiler's
  local/global typecast), the path sanitizer (path traversal in 38 natives),
  and the BLP texture guard; widescreen (Tome > Settings), muting in the
  background, the day and night ambient sounds; under Wine, movies that
  play instead of crashing or hanging, and Alt+Tab in fullscreen (OpenGL
  textures, Direct3D lights).
- Multiplayer: required mods compared in the lobby (the host refuses to
  start while they differ), sent as game actions (replays carry them), and
  locked during a game.
- Update check, if you allow it (asked on the first start; Tome >
  Settings): once a day Tome asks GitHub for its latest release and says
  when there's a newer one (a popup with its release page, and the Tome
  page). Only releases signed with Tome's release key are announced, with
  the zip's SHA-256. **Update Now** in the popup downloads the zip, installs
  it only if its SHA-256 is the signed one, and offers a restart; the
  previous `tome.mix` stays as `tome.mix.old` and is put back if the new one
  doesn't reach the main menu twice. **Install Updates Automatically**
  (Tome > Settings, off by default) installs a signed new version as soon
  as it's found instead of asking; it runs from the next start. Tome's only
  connection of its own.
- Releases: reproducible builds (the same commit gives the same bytes),
  build provenance attestations, and an offline signature of `SHA256SUMS`
  (`docs/releasing.md`).

### Mods menu

- A Mods button on the main menu and in the game's menu (Ctrl+F10): every
  mod with its status and problems, details, settings pages from
  `config.schema.json`, keybinds with conflict checks, mod icons, and a
  Tome page with a safe-mode switch. Popups and restarting for mods.

### Mod API and SDK (MIT)

- A C API (`tome.h`): JASS natives, hooks on mapped game functions and
  imports, events (game, units, players, UI, chat, selection, and more),
  frames, chat commands, settings, keybinds, services and messages between
  mods, the game's files, UTF-8 helpers.
- Game objects (API version 16): units, items, destructables and players,
  checked before every use; properties read and changed by name on every
  supported game version (`get_property`, `set_property`, and keyed ones
  for abilities, weapons and hero attributes; `"requires": ["property:mana"]`):
  life, mana, position, facing, move speed, level, ranges, armor, damage,
  attack cooldown and range, hero attributes and experience, ability
  levels, a player's resources; every unit, item, destructable or player
  in the game (`list_objects`), with or without a handle; JASS handle ids to objects and back (`object_of`,
  `handle_of`); any JASS native by name (`jass_call`, for WebAssembly
  mods too), with handle arguments checked against the handle table and
  the parameter's type (texttags as the indices they are). In multiplayer
  games and replays only `"sync": "required"` mods may change properties
  or run natives.
- C++ helpers (`tome.hpp`), a Rust crate (`tome`), and sandboxed WebAssembly
  mods (experimental; C and Rust).
- `TomeMod.cmake`, templates and examples in each language, `tome-check`
  and `tome_test.dll` to test mods without the game, `tome_package()` and
  `tome_sign.py`. The SDK zip builds on its own.

### Downloads

- `tome-0.1.0.zip` for players, `tome-sdk-0.1.0.zip` for mod makers, and the
  WAMR source archive, with their SHA-256s.
