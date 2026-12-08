# Packaging, signing and publishing

A mod folder is the way to develop a mod. To hand it to players, pack it
into a `.tome` file, sign it, and say clearly what it does.

## Packages

A `.tome` file is a zip of the mod folder, with `tome.mod.json` at the top.
Players drop it into `tome/mods/` as it is; Tome unpacks it into
`tome/packages/` and loads it from there like a folder.

### With CMake

`tome_package` packs the folder that `tome_add_mod`, `tome_add_rust_mod` or
`tome_add_wasm_mod` assembled:

```cmake
tome_package(<target> [SIGN_KEY <key file>] [FILES ...])
```

It writes `build/packages/<folder>.tome`, with `tome.mod.json`, the DLL or
module, the mod's `FILES`, and the `FILES` given here: paths in the mod
folder, for files a build step makes there, such as a generated icon. The
`hello` example packs its generated icon that way:

```cmake
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    add_custom_command(TARGET hello POST_BUILD
        COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/../../support/make_blp.py"
            "${CMAKE_BINARY_DIR}/mods/hello/icon.blp" 32 3070d0
    )
    set(hello_icon icon.blp)
endif()

# The same mod as one file: <build>/packages/hello.tome.
tome_package(hello FILES ${hello_icon})
```

Only listed files go into the package. A file you copied into the mod
folder by other means isn't packed unless it's in `FILES` of
`tome_add_mod` or `tome_package`.

### By hand

Any zip tool works, as long as the entries start at the mod folder's
contents. From inside the mod folder:

```sh
cmake -E tar cf ../my-mod.tome --format=zip tome.mod.json my-mod.dll config.schema.json
```

### The rules

Tome refuses a package that breaks these:

- **`tome.mod.json` at the top.** A zip of the folder itself
  (`my-mod/tome.mod.json`) is refused, with a hint.
- **Stored or deflated entries only.** No zip64, encryption or other
  compression methods.
- **Size.** At most 256 MiB on disk, and 512 MiB and 20000 entries
  unpacked.
- **Names.** No name that could leave the folder: `..`, absolute paths,
  drive letters, `\`, device names such as `nul` or `con .txt`, characters
  Windows refuses or drops, a trailing space or dot, or invalid UTF-8. Each
  name at most 259 bytes. No two names that are the same file on Windows
  (such as `Icon.blp` and `icon.blp`), and no name that's both a file and
  a folder.

`tome-check` checks a `.tome` as well as a folder ([Testing
mods](testing.md#tome-check)).

### Installed as a package

- A package's settings and `config_dir` are kept by mod id in
  `tome/mods/config/`, so an update keeps them.
- A changed `.tome` unpacks into a new folder, and the mod reloads as on a
  rebuild.
- A folder and a package with the same id: the folder is used, and the
  package shows an error saying so. That lets you work on a mod while the
  released package is installed too.
- The Mods menu's Details page shows `Package: tome\mods\<file>.tome`.

## Signing

Players allow each new mod once. A `.tome` asks again whenever its files
change, so every update you release would ask again. Signed releases skip
that second prompt: when a player allowed a version signed with your key, a
later one signed with the same key is allowed without asking.

What players see:

| The update is | The Mods menu |
|---------------|---------------|
| Signed with the key the player allowed before | Runs without asking. |
| Signed with another key, or not signed | Asks again, with a warning in red ("Signer changed") that it may not be from the same author. |
| Any change, when the version the player allowed wasn't signed | Asks again ("Code changed" or "Files changed"), however the new one is signed. |

The mod's Details page shows the key ("Signed by").

### Make a key

```sh
python3 <sdk>/support/tome_sign.py keygen ~/my-mods.key   # once; prints the public key
```

`tome_sign.py` is plain Python 3 with no packages. Its other commands:
`public <key file>` prints a key's public key, `sign <mod folder> <key
file>` writes `tome.sig` into a folder, `verify <mod folder>` checks one,
and `selftest` checks its Ed25519 code.

Keep the key file out of your repository, and back it up. If you lose it,
players are asked again, with the warning, for your next release. Publish
the public key where players get the mod (its page, its repository), so
they can compare it with the one Tome shows. Sign on your own computer,
not a shared machine.

### Sign the package

In CMake:

```cmake
tome_package(my_mod SIGN_KEY $ENV{HOME}/my-mods.key)
```

That signs exactly the packed files (it needs Python 3). Or sign a folder
by hand, after the last change to any file in it:

```sh
python3 <sdk>/support/tome_sign.py sign build/mods/my-mod ~/my-mods.key
python3 <sdk>/support/tome_sign.py verify build/mods/my-mod
```

The signature is `tome.sig` at the top of the mod. It covers every file
and `tome.mod.json`, so editing anything afterwards breaks it, and Tome
treats the mod as unsigned. Mod folders you build into `tome/mods/` don't
need signing: a folder never asks again in the folder it was allowed in,
so rebuilding into it keeps hot reloading.

A signature says who made a mod, not that it's safe.

## Versions

### The mod's version

`"version"` is a [semantic version](https://semver.org): `1.0.0`,
`2.1.0-beta.1`, at most 64 characters. Raise it with every release. Other
mods name it in their `"depends"` ranges, and the multiplayer lobby
compares it for `"sync": "required"` mods.

### What the mod runs on

| Field | Range of | Example |
|-------|----------|---------|
| `"game"` (required) | Game builds, by their common name or four-part file version | `"1.27b"`, `">=1.22a"`, `"1.26a \|\| 1.27b"` |
| `"tome"` (required) | Tome versions (semver) | `">=0.1.0 <0.2.0"` |
| `"edition"` | `"roc"` or `"tft"` | Leave it out for a mod that works in both |
| `"depends"` | Other mods' versions (semver) | `{ "ui-lib": "^1.0" }` |

Semver ranges take `*`, an exact version, comparators (`>=1.2 <2`), caret
(`^1.2`: up to, not including, 2.0.0), tilde (`~1.2`: 1.2.x), partial
versions (`1.2` is 1.2.x) and alternatives joined with `||`. Game ranges
take `*`, comparators, partial versions (`1.27` is 1.27.x.x) and `||`.

Tome runs on 1.21b to 1.27b. Say only the builds you tried: Tome doesn't
load a mod on a build outside its `"game"` range. If the mod needs mapped
names, list them in `"requires"` too, so Tome refuses it on a build where
one isn't mapped, even inside the range.

While Tome's version starts with 0, a minor version (0.2.0) may change what
mods rely on, and the changelog says so. That's why the templates say
`">=0.1.0 <0.2.0"`. The API itself only grows ([API
versions](api-versions.md)): a mod built against an older `tome.h` keeps
working with later Tomes.

A mod that updates other mods can check a release's `tome.mod.json` before
installing it, by Tome's own rules: `check_metadata`, `version_compare` and
`version_match` (API version 20, [Other mods](api/other-mods.md)).

## Licenses

**Your mod may use any license, open or closed, and owes the SDK no
notice.** What a mod is built from is under MIT No Attribution
(`<sdk>/LICENSE-MIT-0`), which asks nothing of copies:

- the templates (they carry no license line, so a mod started from one
  takes yours);
- the headers in `include/`;
- `support/fpreset.c` and `support/tome_wasm.c`, which the build helpers
  compile into mods;
- the Rust crates `tome`, `tome-sys` and `tome-wasm`.

The rest of the SDK (its CMake helpers, tools, docs and examples) is under
the MIT license (`<sdk>/LICENSE`). Tome itself is under the GNU GPL v3 or
later, and so are the tools in the SDK zip's `bin/` and `lib/`
(`tome-check`, `tome_test.dll`); the mod you ship links neither. The zip's
`licenses/` folder has the GPL and the licenses of the third-party code in
those tools.

You can name your mod's license in `tome.mod.json`'s `"license"` field.

## Legal

Tome is unofficial and has nothing to do with Blizzard Entertainment, and
neither do your mods. When you publish one:

- **Don't ship the game's files.** A mod's `assets/` may replace the
  game's files, but put only your own work (or work you may share) in it,
  not files copied out of the game's MPQs, edited or not.
- **Don't suggest Blizzard is involved.** Warcraft and Blizzard are
  Blizzard Entertainment's trademarks. Say your mod is *for* Warcraft III;
  don't name or brand it as an official product, and don't use their
  logos.
- **Say what your mod does.** Players allow your code before it runs,
  trusting your description: no hidden features, nothing that collects
  data or reaches the network without saying so.
- **No cheats for online play.** A mod that gives one player an advantage
  others can't see or agree to (map hacks, automation) hurts the
  communities Tome is for. Tome's handshake only compares mods marked
  `"sync": "required"`; it can't stop a cheat, so don't make one.

Tome and the SDK come with no warranty; neither do mods, unless their
authors say otherwise.

## Where to publish

Tome has no mod list or store of its own yet. Publish the `.tome` where
your players are (a repository's releases, a forum thread, a site of
your own), with:

- what the mod does, and what it changes in the game;
- the game builds and Tome versions it works on;
- your public signing key, if you sign releases;
- its source, if you share it.

`"links"` in `tome.mod.json` is reserved for links to such pages; Tome
doesn't show it yet.
