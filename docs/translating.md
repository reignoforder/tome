# Translating Tome

Tome's own interface can be shown in other languages: the mod menu, Tome's
settings and the restart prompt. Mods' own text (names, descriptions,
settings) and the game's text aren't affected, and Tome's log stays in
English.

## Choosing the language

Tome > Settings > Language. **Automatic** (the default) follows Windows'
display language (`GetUserPreferredUILanguages`, in the player's order):
`de-AT` picks `de`, `pt-PT` picks `pt-BR` if Tome has no `pt-PT`, and
Chinese goes by script (`zh-Hans`, `zh-SG` → `zh-CN`; `zh-Hant`, `zh-HK`,
`zh-MO` → `zh-TW`). Without a catalog for any of them it's English. A
change applies at once, from the next page shown. The setting is
`"language"` in `tome/settings.json` (`"auto"`, `"en"` or a catalog's
code).

## Catalogs

A catalog is a JSON file per language. Those in `lang/` are compiled into
`tome.mix`; a player's own in `tome/lang/*.json` (any file name) replaces
the built-in one of the same language, or adds a language, from the next
start. That's the way to try a translation without building Tome.

```json
{
  "language": "de",
  "name": "Deutsch",
  "english_name": "German",
  "translators": ["Your Name"],
  "strings": {
    "Enable": "Aktivieren",
    "{0} installed, {1} active": "{0} installiert, {1} aktiv",
    "{0} keybinds": ["{0} Taste", "{0} Tasten"]
  }
}
```

- **The key is the English text**, exactly as the code has it. A text the
  catalog lacks (or has as `null`) stays English, so a partial translation
  works.
- **`{0}`, `{1}`...** are values the code fills in (a count, a mod's name).
  Keep each one; their order may change. A translation that adds or drops
  one is left out, with a warning in `tome.log`.
- **Texts that depend on a count** have an array of plural forms, keyed by
  the English plural. The forms, in order, follow the language's
  [CLDR plural rules](https://www.unicode.org/cldr/charts/latest/supplemental/language_plural_rules.html)
  (`core/i18n.cpp`, `plural_forms`): one form for Chinese, Japanese and
  Korean; `one`, `few`, `many` for Russian, Ukrainian, Belarusian and Polish;
  `one`, `few`, `other` for Czech and Slovak; `one`, `other` for the rest
  (French and Brazilian Portuguese count 0 as one). A form may leave out
  `{0}` ("eine Taste").
- **Short labels are buttons**: Enable, Disable, Details, Previous, Next,
  Back, Done, Defaults, Reset, Restart Now, Later, Safe Mode, Normal Mode,
  Settings, Mods Folder, Keybinds. The buttons are narrow (about 12 Latin
  letters); prefer a shorter word to one that runs over.
- `name` is the language's name in itself, as the Language setting lists
  it (with `english_name` after it). The file in `lang/` is named after its
  code (`de.json`, `pt-BR.json`).

## Which languages work

The game draws text in the fonts in its files, and leaves out each letter
the font doesn't have. **The English game's font (Friz Quadrata) has the
letters of Western European languages**: German, French, Spanish,
Portuguese, Italian, Dutch, the Nordic languages. For any other language
Tome gives its own frames (the mod menu, the popups) the first of the
game's other fonts that has every letter of the catalog (its name and
every translation; `tome.log` says which: "Fonts: ... Tome's frames use
..."):

| Font (in war3.mpq) | Has | Used for |
|---|---|---|
| Nimrod MT (`Fonts\NIM_____.ttf`) | Latin with Central European letters, Cyrillic | Russian; Polish, Czech, Ukrainian... |
| Song Light (`Fonts\dfst-m3u.ttf`) | Simplified Chinese, Cyrillic, kana; few accented Latin letters | Simplified Chinese |
| DFKGothic (`Fonts\DFHeiMd.ttf`) | Korean, some Chinese | |
| SquareGothic, `dffn_b31.ttf` | other sets of Chinese | |

A font that lacks a few letters of a catalog is still used if no other
lacks fewer. The game's own text, and Tome's in English and German, keep
the game's font; so does Tome on a localized game whose font has the
letters. Nimrod is wider than Friz Quadrata: check that the buttons'
labels fit (`Подробнее` didn't, in the Esc menu). Mods' names and descriptions in Tome's menu are drawn
in the same font, so a German mod name in a Chinese menu loses its umlauts.

The Language setting shows a language's own name only if the current font
has its letters: "Russian" in the English menu, "Русский (Russian)" in the
Russian one.

The built-in catalogs are in `lang/`. A catalog that isn't ready to be
compiled in can wait in `lang/drafts/` (`tools/i18n.py` checks it too).

## Tools

```sh
tools/i18n.py list               # every English text in the code
tools/i18n.py template fr > lang/fr.json   # a new catalog, every text null
tools/i18n.py update lang/fr.json          # add new texts (null), drop old ones
tools/i18n.py check [--verbose]  # per catalog: how much is translated, what's wrong
```

`tools/i18n.py check --strict` runs with `make test` (`tome_i18n_catalogs`):
it fails on a text no longer in the code and on wrong placeholders or plural
forms, not on missing ones. A built-in catalog must also read without a
warning (`i18n_built_in_catalogs`).

## For Tome's code

Text shown to players goes through `i18n::tr` (`core/i18n.h`):
`tr("Enable")`, `tr("Version {0}", {version})`, and
`tr_n("{0} keybind", "{0} keybinds", count)` for counts. Write the
literals out in the call, so `tools/i18n.py` finds them (it reads the
string literals given to `tr` and `tr_n` in `loader/src/`, and the titles,
descriptions and `enumTitles` of Tome's own settings in
`core/tome_settings.cpp`). Then `tools/i18n.py update` each catalog.
Logs, and text other code compares, stay English.

Not translated yet: popups other than the restart prompt (crash loop,
updates, the first start's question), chat command replies (`/tome ...`),
the multiplayer handshake's messages, mod states' reasons
("Waiting (needs ...)"), and the patches' descriptions.
