# Third-party notices

zork-I-II-III-ps5 (PS5 port and Z-machine interpreter) is by M9k, GPL-3.0-or-later.
No third-party source is stored in this repository; `make deps` downloads it
and the build generates headers from it. The built binaries (`eboot.bin`,
`.ffpfsc`) contain the components below. The app carries their notices: in
each game the `license` command prints the credits and the full MIT license
(the game's start-up text says so), and the app ships this file, the three
games' `LICENSE` files and the GPL in `assets/licenses/`.

## Zork I, II and III story files

Zork I was written by Marc Blank, Dave Lebling, Bruce Daniels and Tim
Anderson and published by Infocom in 1980; Zork II by Dave Lebling and Marc
Blank (1981); Zork III by Marc Blank and Dave Lebling (1982). The story
files come from <https://github.com/historicalsource/zork1>
(`COMPILED/zork1.z3`, commit 97b7b3d),
<https://github.com/historicalsource/zork2> (`COMPILED/zork2.z3`, commit
3da9661) and <https://github.com/historicalsource/zork3>
(`COMPILED/zork3.z3`, commit 3ec9ed4), and are embedded in the binaries
together with the license text below (the same for all three).
`tests/walkthrough*.expected` also quote game text. ZORK is a registered
trademark of Infocom, Inc.

```
MIT License

Copyright (c) 2025 Microsoft

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## App icon and game picker cards

`app/sce_sys/icon0.png` ("ZORK" over "I-II-III") and the game picker's
cards `app/art/zork1.png`, `zork2.png`, `zork3.png` ("ZORK", the game's
numeral and its year) are our own drawings, not official logos or box art.
They are drawn in the font8x8 font (below) by `scripts/make-art.py`
(`make art`) and covered by this repository's license.

## font8x8

From <https://github.com/dhepper/font8x8> by Daniel Hepper, based on work
by Marcel Sondaar / IBM. Public domain. Used for all the text on screen, the
app icon and the game picker's cards.

## ProsperoStore (method, no code copied)

`src/main.c` reads USB keyboards through `libSceKeyboard` the way
<https://github.com/darkxex/ProsperoStore> (GPL-3.0) does: system module
`0x0106` loaded at start-up, `sceKeyboardOpen` with a zeroed parameter, and
the 96-byte keyboard state record layout it verified on a console. The code
is our own.

## ps5-native-app-boilerplate runtime

From <https://github.com/drakmor/ps5-native-app-boilerplate> (commit
470695e), Copyright (C) 2026 BlackBearReloaded, GPL-3.0-or-later. Its
native app startup code is linked into `eboot.bin`, and the app ships its
independently authored runtime shim `sce_module/libc.prx` (no Sony code).
Their source is that repository at that commit; `make deps` fetches it.

## Build tools (not shipped in the app)

- ps5-payload-sdk v0.42, GPL-3.0 (its compiler and system library stubs)
- ps5-native-app-boilerplate, GPL-3.0 (ELF converter, FSELF signing), with
  MkPFS for the `.ffpfsc` image
