# zork-I-II-III-ps5 (PS5 homebrew)

**English** · [Italiano](README.it.md)

**The Zork trilogy** on the PlayStation 5: *Zork I: The Great Underground
Empire*, *Zork II: The Wizard of Frobozz* and *Zork III: The Dungeon Master*,
played the way they were meant to be: by typing commands. Start the app,
pick a game from the three cards, and type with a USB keyboard
or the controller.

![game picker](docs/picker.png)

![preview](docs/preview.png)

This is not a rewrite of the games. In 2025 Microsoft released Infocom's
original source code of the trilogy under the MIT license
([historicalsource/zork1](https://github.com/historicalsource/zork1),
[zork2](https://github.com/historicalsource/zork2),
[zork3](https://github.com/historicalsource/zork3)). Each repository contains
the ZIL sources and the story file compiled from them (`COMPILED/zork1.z3`
release 119 / serial 880429, `zork2.z3` release 63 / serial 860811,
`zork3.z3` release 25 / serial 860811). Infocom never shipped native code:
each platform got a small *Z-machine* interpreter that ran the same story
files. zork-I-II-III-ps5 does the same thing for the PS5:

- `src/zmachine.c`: a Z-machine version 3 interpreter written from scratch
  from the [Z-Machine Standards Document 1.1](https://inform-fiction.org/zmachine/standards/z1point1/),
  with save/restore, the status line and the `verify` checksum
- `src/term.c`: a text terminal drawn directly on the PS5 framebuffer (76x33
  characters, word wrap, 600 lines of scrollback, command line editor)
- `src/keymap.c`: USB keyboard keys (read through the system keyboard
  library, `libSceKeyboard`) turned into characters, US layout
- `src/launcher.c`: the game picker, with its three cards
- `src/main.c`: video, controller, keyboard, the system text box as a
  fallback, saved games, main loop

The three story files and the cards are embedded in the executable at build
time, so there is nothing else to copy to the console.

## Choosing a game

The app opens on the game picker. The cursor starts on the game played last
(remembered in `/data/zork-I-II-III-ps5/last_game.txt`).

| Game picker | Controller | Keyboard |
|---|---|---|
| choose | D-pad left / right | arrows |
| play | Cross | Enter, or 1 / 2 / 3 |
| exit | hold OPTIONS for 2 s | Ctrl+Q |

## Controls in the game

**USB keyboard**: plug it in and type; the command appears on the game's
own command line. A keyboard plugged in while the game runs is found within
a few seconds.

| Keyboard | |
|---|---|
| Enter / Backspace / Esc | send / delete / clear the line |
| Up / Down | previous / next command |
| Page Up / Page Down, Home / End | scroll the text |
| F1 | help |
| Ctrl+Q | exit |

**With the controller**, commands are built from two word menus, grouped by
category: open one, choose a word with the D-pad and Cross adds it to the
command line; then Cross again sends the command. Square or the touchpad
opens the PS5's own text box with the on-screen keyboard (English), for
anything that isn't in the menus. Every menu word is checked against the
dictionary of the game it is offered in by `make test`.

| Controller | |
|---|---|
| L1 | actions: *Look* (`look`, `examine`, `read`, `search`, `inventory`), *Objects* (`take`, `drop`, `put`, `open`…), *Use* (`turn on`, `move`, `tie`, `unlock`…), *Fight* (`attack`, `kill`), *Game* (`again`, `wait`, `score`, `diagnose`, `save`, `restore`, `quit`, `y`…) |
| R1 | places and words: *Directions* (including `northeast`…`southwest`, `up`, `down`, `in`, `out`), *Moving* (`go`, `enter`, `climb`, `board`…), *Words* (`with`, `on`, `to`, `all`, `it`, `except`…), *Things*, different for each game (Zork I: `leaflet`, `mailbox`, `troll`…; Zork II: `unicorn`, `dragon`, `wizard`…; Zork III: `staff`, `cloak`, `amulet`…) |
| in a menu: D-pad up / down, Cross, Circle | choose / add the word / close the menu (L1 and R1 switch menu) |
| Cross | send the command |
| Triangle | save the game (`save`) |
| Circle | delete the last word |
| D-pad up / down, L2 / R2 | scroll the text by three lines / a page |
| Square, Touchpad | open the system text box |
| OPTIONS | show the help again; hold for 2 s to exit |

Typing `quit` (and confirming) in a game closes the app; `license` shows the
credits and the license.

**Each game has its own save file**, so the three never overwrite each other:
`save` and `restore` use `/data/zork-I-II-III-ps5/zork1.sav`, `zork2.sav` or
`zork3.sav`. If that file can't be written, the game is kept in memory until
the app is closed (and only that same game can restore it).

The usual Zork vocabulary applies: `look`, `inventory`, `take`, `drop`,
`open`, `examine`, `read`, `attack ... with ...`, `score`, `diagnose`,
`verbose`, `brief`… Zork predates abbreviations like `x` for `examine`.

## Downloads and outputs

| Output | What it is | How to use it |
|---|---|---|
| `output/FAKE99603.ffpfsc` | native app (fake-signed eboot.bin) in a compressed PFS image | mounted by ShadowMountPlus, shows up as *Zork I-II-III* on the home screen |
| `output/FAKE99603/` | the same app, as a folder | copied via FTP to `/data/homebrew/` |

> ⚠️ For jailbroken PS5 consoles, for educational purposes. The code uses no
> Sony files: system libraries are reached through the payload SDK's public
> stubs.

## Layout

```
src/zmachine.c/.h   Z-machine v3 interpreter (no libc, platform independent)
src/term.c/.h       text terminal on the tiled framebuffer
src/keymap.c/.h     HID usages to characters (US layout), key repeat
src/menus.h         the controller's word menus (common words + each game's things)
src/launcher.c/.h   the game picker (cards, highlight, titles)
src/main.c          video, controller, keyboard, system text box, saves, main loop
src/ps5_api.h       prototypes of the system functions used
app/sce_sys/        the app's param.json and icon0.png (our own: ZORK / I-II-III in the 8x8 font)
app/art/            the game picker's three cards (our own, drawn by scripts/make-art.py)
scripts/            dependency download, header generation, icon, ffpfsc build + eboot check
tests/              host-side tests: a scripted game of each Zork, terminal, keymap,
                    menu words, game picker, previews
```

Third-party code is **not** in the repository: `make deps` downloads it into
`../deps` (or `DEPS_DIR`), at pinned commits/versions, and the build turns the
story files, the cards and the font into headers under `build/gen/`:

- [historicalsource/zork1](https://github.com/historicalsource/zork1),
  [zork2](https://github.com/historicalsource/zork2),
  [zork3](https://github.com/historicalsource/zork3) (MIT, © 2025 Microsoft):
  the three story files, checked by SHA-256
- [dhepper/font8x8](https://github.com/dhepper/font8x8) (public domain): the 8x8 font
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) v0.42 (John Törnblom, GPL-3.0)
- [ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate)
  (GPL-3.0): native app linker, FSELF signing, clean-room `libc.prx` and
  packaging via [MkPFS](https://github.com/PSBrew/MkPFS)

## Requirements (Ubuntu/Debian)

```sh
sudo apt install build-essential clang-18 lld-18 python3-venv unzip wget git
```

## Build

```sh
git clone https://github.com/M9k/Zork-I-II-III-PS5.git
cd Zork-I-II-III-PS5
make deps     # once: SDK, boilerplate, Zork I/II/III and the font into ../deps
make          # -> output/FAKE99603.ffpfsc and output/FAKE99603/
make test     # host-side tests, previews in build/preview.png and build/picker.png
make play     # play Zork I in your terminal (GAME=2 or GAME=3 for II and III)
make art      # redraw the icon and the cards (scripts/make-art.py)
```

`make test` plays a scripted game of each Zork (for Zork I a fight with the
troll; for all three a save/restore, each to its own file) and compares
them with `tests/walkthrough*.expected`, checks every menu word against each
game's dictionary, types commands into the terminal's line editor and
renders the screen to `build/preview.png`, and draws the game picker to
`build/picker.png` (checking that its partial redraw matches a full one).

## Releases

Releases are tagged with the app's `contentVersion` (`sce_sys/param.json`),
for example `01.000.001`, and raised in every release, so the console can
tell an installed copy is outdated. Each release ships the app folder as
`zork-I-II-III-ps5-<version>-FAKE99603.zip` and the same app as
`FAKE99603.ffpfsc`.

## Running on the console

Copy `FAKE99603.ffpfsc` to where ShadowMountPlus looks for
images (e.g. `/data/homebrew/` or the `homebrew/` folder on a USB drive) and
start ShadowMountPlus. The *Zork I-II-III* icon will appear. Alternatively, copy the
`output/FAKE99603/` folder to `/data/homebrew/FAKE99603/`.

## Notes and limitations

- Tested on the console: the game picker and Zork I, II and III. The
  single-game version (Zork I) had been tested on firmware 10.01 with the
  USB keyboard, controller menus, system text box, save/restore and the
  `license` command.
- USB keyboards are read through `libSceKeyboard` the way
  [ProsperoStore](https://github.com/darkxex/ProsperoStore) does it: the
  module (`0x0106`) is loaded and initialised at start-up, `sceKeyboardOpen`
  gets a pointer to a zeroed parameter (not `NULL`) and `sceKeyboardRead`
  fills 96-byte state records. The system text box (`libSceImeDialog`,
  parameter layout from the OpenOrbis PS4 toolchain) is readied the same
  way (`sceCommonDialogInitialize`, then module `0x0096`); the SDK has no
  stub for `libSceCommonDialog`, so the build links a link-only one from
  `app/stubs/` that is never shipped.
- Problems are logged to `/data/zork-I-II-III-ps5/log.txt`. If a keyboard or
  text-box call ever crashes the app, the next launch skips it and says
  why, and the one after that tries again.
- The pinned boilerplate's converter mis-lays-out `.data.rel.ro` (const data
  holding pointers), producing an eboot the console won't start. The code
  avoids such tables and `scripts/check-eboot.py` fails the build if one
  appears.
- Accented letters are dropped: the game only understands ASCII.
- The ZIL sources are not recompiled: the build uses the story files that
  ship in the same repositories, compiled by Infocom from those sources.

## License

PS5 port and Z-machine interpreter by **M9k**. The code in this repository
is GPL-3.0-or-later (see [LICENSE](LICENSE)).

Zork I was written by Marc Blank, Dave Lebling, Bruce Daniels and Tim
Anderson (Infocom, 1980), Zork II by Dave Lebling and Marc Blank (1981),
Zork III by Marc Blank and Dave Lebling (1982). Their source code is © 2025
Microsoft and distributed under the MIT license. The built app embeds the
story files, so it carries that notice: typing `license` in a game prints
the credits and the full MIT license, and the app ships the license files
in `assets/licenses/`. The app icon and the game picker's cards are our own
drawings, so the whole app is redistributable under these licenses. See
[NOTICE.md](NOTICE.md) for all third-party components.
