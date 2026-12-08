# Tome: notes for working in this repo

Tome is a Fabric-style mod loader for Warcraft III **1.27b** (game.dll
1.27.1.7085, 32-bit), 1.26a and the builds from 1.21b to 1.27a (a mapping
file each in `mappings/`; the list for players: `docs/players/game-versions.md`), Reign of Chaos and The Frozen Throne (one
game.dll runs both; `war3.exe -classic` is Reign of Chaos). Start with `docs/ROADMAP.md` (what's next), then
`docs/architecture.md` (how it works) and `docs/reverse-engineering.md`
(game internals, addresses, methods). `docs/research.md` is the original
design document.

## Commands

```sh
make                                     # configure (once: Ninja, mingw toolchain, dev tools) and build
make test                                # unit tests + loader tests without the game (tests/host) and on game.dll (tests/game)
make test 1.26a / make e2e 1.26a         # the same on another game version: the folder input/1.26a/ (GAME_VERSION; default 1.27b)
make e2e roc / make e2e 1.26a roc        # as Reign of Chaos (EDITION=roc: war3.exe -classic; default tft); also tools/game.sh
make e2e                                 # real game, 6 launches (~2.5 min), off screen in Xvfb, then:
make e2e-multiplayer                     # two instances in a LAN game (tools/e2e-multiplayer.sh, network namespaces)
make coverage                            # line coverage of make test + make e2e by section (tools/coverage.sh, build-cov/; fails below 80%)
tools/game.sh start [VAR=val] / wait <regex> / shot <png> / stop / log / dir
tools/ui-shots.sh map|seq|timed|sheet  # scripted screenshots of the UI at any window shape (TEST_WIDTH/TEST_HEIGHT); the showcase map puts every in-game UI on screen by chat command (tools/showcase-map.py)
tools/fuzz.sh [seconds] [target...]      # libFuzzer + ASan/UBSan on the core parsers (host clang, build-fuzz/)
make container-fuzz FUZZ_SECONDS=30       # the same in the container (build-container-fuzz/; CI runs it)
tools/gen-rust-bindings.sh               # after changing tome.h: regenerate sdk/rust/tome-sys (bindgen)
tools/gen-wasm-consts.py                 # after changing tome.h's enums: regenerate the Wasm SDKs' constants (C and Rust)
make sdk                                 # build/tome-sdk-<version>.zip, the SDK for mod makers
make book / make book serve             # the docs as an mdBook (docs/SUMMARY.md, book.toml) into build/book/; needs `cargo install mdbook`
make book pdf                            # the same as a PDF (Typst, tools/book-pdf.py, book/pdf/style.typ): build/book-pdf/
tools/release_sign.py sign|verify ...    # release signatures (SHA256SUMS.sig); releases, keys, reproducible builds: docs/releasing.md
make container-test / container-e2e      # the same in a podman/docker image (tools/container/); CI runs container-test (.github/workflows/ci.yml: on demand and v* tags, in the image's `ci` stage)
make deploy INSTALL_DIR=<game folder>    # copy tome.mix into a game folder (never input/): only when asked to
```

The game for testing (`tools/test-env.sh`) runs from a folder of links to
`input/<version>/` (the game's files, a folder per version, default
`input/1.27b/`; only read: `input/README.md`) in a Wine prefix of its own
(`build/test-env/wine`: 800x600, profile Tome). `HEADLESS=1` (the e2e
default) puts it in its own Xvfb; `tools/game.sh` shows it on screen unless
`HEADLESS=1`. Its folder is `build/test-env/game/` (`tools/game.sh dir`).

## Rules

- **Never commit game files.** `input/<version>/` holds the game's files and is
  gitignored (all but its README), along with game data and binary types. Don't describe where
  the game files came from in committed text.
- Store **RVAs**, not absolute addresses (ASLR). Add every new address to
  `mappings/<build>.json` with its calling convention and signature, and
  document it in `docs/reverse-engineering.md`. Tome's own uses also go
  through `BuildMappings`/`bind_build` in `loader/src/core/mappings.*`.
- Patch only after checking the target bytes (`patch_call`, `patch_pointer`).
- Mod lifecycle and anything touching game state runs on the **main thread**
  (`main_thread::post`).
- Portable logic goes in `loader/src/core/` with unit tests; Windows code goes in `loader/src/`.
- The docs are a book (`docs/`, mdBook): a new page goes into `docs/SUMMARY.md`,
  and links stay inside `docs/` (a file elsewhere gets its GitHub URL, or an
  `{{#include}}` page like `docs/contributing.md`); `tools/check-book.py`
  (a test) checks both. Changing what players or mod makers see means its
  page in `docs/players/` or `docs/modding/` too, not only `docs/architecture.md`.
- Prefer a deterministic test over an e2e check: loader behavior goes in
  `tests/host/` (fake game image, `harness.h`), patching real game code in
  `tests/game/`; the e2e test is for what needs the game running. The fake
  game (`loader/src/testing/fake_game.*`) also runs mod makers' checks and
  tests (`tome-check`, `tome_test.dll`, `sdk/include/tome/tome_test.h`,
  shipped in the SDK zip): keep what it fakes working for them too.
- A `core/` parser of untrusted bytes (other players, maps, packages,
  `tome.mod.json`) gets a target in `fuzz/`; a crashing input goes into
  `fuzz/regressions/<target>/` with a unit test.
- Every source file starts with an `SPDX-License-Identifier` line
  (`GPL-3.0-or-later`; `MIT` in `sdk/`, `MIT-0` in what mods compile in
  (`MIT0` in `tools/spdx.py`), none in `sdk/templates/`; after a shebang
  it's the second line): `tools/spdx.py` adds them, a test checks. Third-party code linked into
  the binaries gets its license text in `loader/third_party/` and a row in
  its `NOTICES.md` (packed into the zips' `licenses/`).
- Text Tome shows players goes through `i18n::tr`/`tr_n` with the literal
  English text (`docs/translating.md`); logs stay English. After adding or
  changing such text, run `tools/i18n.py update` on each catalog in `lang/`
  and `lang/drafts/` (a test fails on texts no longer in the code).
- Code style: C++20, no exceptions/RTTI, `TOME_INFO`/`WARN`/`ERROR` logging.
  The mod API in `sdk/include/tome/tome.h` is plain C and append-only.
  After changing it, run `tools/gen-rust-bindings.sh` (a test checks). The
  C++ helpers (`tome.hpp`, generic `Mod::call`) need no change; the Rust
  crate `sdk/rust/tome` gets a wrapper only when a mod needs one (until
  then `Tome::raw`). Released fields go into `tests/test_abi.cpp`. A new API
  function gets a WebAssembly import in `core/wasm_imports.h` (implemented
  in `wasm_mods.cpp`), `tome_wasm.h` and the `tome-wasm` crate
  (`sdk/rust/wasm`) if it can be one without handing the module a pointer
  (`docs/wasm-mods.md`).
- `sdk/` is for mod makers and must build on its own (the `sdk-dist` zip):
  nothing it builds may use files outside `sdk/`. Maintainer checks may
  (the Rust bindings test runs `tools/gen-rust-bindings.sh`), if they're
  skipped when the file isn't there. A new `tome.mod.json` or
  settings keyword also goes into `sdk/schemas/` and `sdk/docs/tome-mod-json.md`.

## Pitfalls (each one cost time already)

- **Never kill the game with `pkill -f`/`pgrep -f` and a pattern.** It also
  matches your own shell. Use `tools/game.sh stop`, which ends only the
  test prefix's programs (`wineserver -k`), never the user's own game.
- **No sound device, no clicks:** without a sound device the game opens a
  modal sound dialog over the main menu. `SOUND=0` (the default with
  `HEADLESS=1`) gives it a silent one: Wine's ALSA driver (`winepulse.drv`
  off) on ALSA's null device (`tools/test-env.sh`). The container needs `LANG=C.UTF-8`
  (the scripts' UTF-8 text breaks bash and the checks in the C locale).
- **One test game at a time** (the e2e test and `tools/game.sh` share the
  test prefix; the e2e test saves your registry there, runs every launch
  from the prefix's fresh one, and puts yours back). The user's own game
  may run alongside: the e2e LAN game uses port 6119 (`E2E_PORT`).
- **Tests must use `TOME_HOME`** (a temp folder), never the real `tome/mods/` folder.
- **`TOME_DEBUG_*` only work in developer builds** (`-DTOME_DEV=ON`, the
  Makefile's default). A build folder configured by hand without it ignores
  them; `tools/e2e-test.sh` refuses it.
- **The update check is off in developer builds** unless
  `TOME_DEBUG_UPDATE_URL` is set (a local server's URL: `http://` allowed
  there); release builds ask on the first start. It only announces releases
  signed with a key in `loader/release-keys.txt` (`TOME_DEBUG_RELEASE_KEY`
  adds a test key). `docs/architecture.md`, "Update check";
  `docs/releasing.md` for signing and reproducible builds.
- **New mods with a DLL don't run until allowed** (approval, `core/mod_state.*`).
  A test that installs one sets `TOME_DEBUG_APPROVE=<ids>` (or `*`); for
  `tools/game.sh start` pass it like any other variable.
- **Show/Hide:** vtable `+0xD4` is Show and `+0xD0` is Hide. Show also shows all children.
- **Don't reload all of FrameDef.toc after startup:** it crashes later map
  loads. Use LoadTocFiles for Tome's own TOC.
- **GCC warns about `__thiscall` on free functions but applies it.** The warning is silenced in `mod_menu.cpp`.
- **GCC ignores `__declspec(thread)` on MinGW** (a warning only): the variable
  is one global. WAMR's thread-locals were (patched, `third_party/wamr/TOME.md`);
  use `thread_local`/`__thread`. Don't build third-party code with `-w`.
- **WAMR isn't in the repository:** configuring downloads it into
  `<build>/_deps/wamr-src` and patches it (`loader/third_party/wamr/wamr.cmake`,
  `patch.cmake`). Change WAMR through `patch.cmake`, not those files.
- **MinGW printf needs `__USE_MINGW_ANSI_STDIO=1`** (set globally) for `%zu`,
  and logging uses the `gnu_printf` format attribute.
- **Wine doesn't report file changes inside subfolders**; the watcher also polls there (only under Wine).
- **Stop the game before rewriting a map with `tome-mpq put`.** A running
  game keeps the map open, `put` fails, and the old map loads as if
  nothing changed.
- **UI opened from code** only shows once the menu has finished appearing (about 3 s after Setup).
- **Screenshots:** `tools/game.sh shot file.png` (ImageMagick `import` of the
  game's display). Simulate input with `TOME_DEBUG_CLICKS="x,y;..."`
  (fractions of the window; `move:x,y` moves the cursor without a click, 1
  being the last pixel, for edge scrolling; `dump:<FrameName>` logs a frame's
  rectangle in UI units, to check a layout without reading pixels;
  `core/debug_script.h`). Prefer
  `click:<FrameName>[,<context>]` (the game's own click on a named control:
  FDF names, e.g. `SinglePlayerButton`, `TomeModsRow0Button`). **Never
  pace it with times** (`@ms` still parses): a game screen or panel drops
  clicks while it slides in, so click after `wait:Screen ready: <name>` or
  `settle` (no UI animation for 10 frames); wait for what an action did with
  `wait:<log text>`, or `until:<log text>` (repeats the action every 30
  frames) only when that text is logged in the same frame (Tome's menu and
  buttons, mods' commands; not `Screen: <name>`, logged ~1 s after the
  click); `frames:<n>` for the rest (a text box taking the focus). Tome's
  mod menu logs each page (`Mod menu page: settings hello`); the test map
  logs `e2e: ...` lines.
- **Check `ret N` before mapping a function's `sig`.** A hook pops what
  the signature says; one stack argument too few crashed the game (twice:
  1.21b's lobby send takes a recipient list). `tools/re/check_rets.py`
  checks every mapped signature against its code's `ret N` (the test
  `tome_mapping_rets`, skipped without capstone).
- **A game on screen reads your real mouse:** once its window has the focus
  (`restore@ms`), a cursor at or past the window's edge scrolls the camera,
  off the map into black. For screenshots of a game, set
  `mousescrolldisable` to 1 in the test prefix
  (`WINEPREFIX=$PWD/build/test-env/wine wine reg add 'HKCU\Software\Blizzard Entertainment\Warcraft III\Gameplay' /v mousescrolldisable /t REG_DWORD /d 1 /f`)
  and back to 0 after.
- **Keys in tests:** `TOME_DEBUG_CLICKS` items `key:Ctrl+J` press a key
  through `keybd_event` (real modifier state); the window needs the focus,
  which it always has in Xvfb (`HEADLESS=1`), not always on screen.
- **A mod's first load and enable run on the bootstrap thread**, which
  ends once the game runs: nothing a callback needs may live in its
  thread-local storage. The Rust SDK kept its closures there (freed at the
  thread's end; Tome called them later: an intermittent crash in `/hellors`,
  caught by the e2e test); now process-wide (`sdk/rust/tome/src/rt.rs`).
- **libFuzzer's `-fork` mode (`FUZZ_JOBS`) can crash in its own parent**
  (a SEGV in `fuzzer::GlobalEnv`, "crash" input empty): not a finding. Run
  that target without `FUZZ_JOBS`.
- **Mod callbacks run under the mod manager's lock** (enable, first load).
  API functions mods call there must not take it again (SRW locks aren't
  reentrant): settings have their own lock, keybinds get pushed their list.
- **Chat in tests:** `TOME_DEBUG_CLICKS` items `type:/text` type a chat
  line. Tome takes the focus back from mods' in-game buttons after a click;
  other buttons that keep it take the next Enter instead of the chat box.
- **Two instances (`tools/e2e-multiplayer.sh`):** start Xvfb *outside* a
  network namespace. Inside one it can't see the desktop's abstract X
  socket, takes `:0` and deletes `/tmp/.X11-unix/X0` when it ends (the
  desktop's X apps that use the file break until the next login). And run
  every Wine command of the client (`winepath` too) inside the client's
  namespace: Wine's sockets live in the wineserver, wherever it started.
- **LAN games need an opponent:** set the second slot to a computer
  (clicks in `tools/e2e-test.sh` run 5).
- **The e2e test map has no opponents:** melee would declare victory at
  once (its dialog pauses the game), so the patched script starts the check
  from a 20 s timer. The dialog takes the keyboard: chat lines typed after
  it go nowhere. A trigger's `PauseGame` clears the selection, and a
  single player game pauses when its window loses the focus (timers stop).
- **Saved games from scripts:** `SaveGame`/`LoadGame` names need `.w3z`
  (nothing adds it, and a load without it silently goes back to the menu).
  The e2e test removes its save from `save/<profile>/CustomSaves/e2e`.
- **Leaving a game:** Quit Mission → score screen → OK returns to the Custom
  Game screen (two Cancels to the main menu), and InitNatives runs once more
  on the way out. The click path is in `tools/e2e-test.sh` run 4.
