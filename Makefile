# zork-I-II-III-ps5 - build entry points
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   make deps      download SDK, packaging tools, Zork I/II/III and the font into $(DEPS_DIR)
#   make           output/<TITLE_ID>.ffpfsc   (native app image, ShadowMountPlus)
#                  and output/<TITLE_ID>/     (the same app as a folder)
#   make test      host-side checks: interpreter (3 games), terminal, keymap, menu
#                  words, game picker (+ previews)
#   make art       redraw the icon and the game picker's cards (app/)
#   make play      play Zork I in this terminal (make play GAME=2 for Zork II, 3 for III)

DEPS_DIR        ?= $(abspath $(CURDIR)/../deps)
PS5_PAYLOAD_SDK ?= $(DEPS_DIR)/ps5-payload-sdk

OUTPUT   := output
GEN      := build/gen
SOURCES  := src/main.c src/zmachine.c src/term.c src/keymap.c src/launcher.c
HEADERS  := src/zmachine.h src/term.h src/keymap.h src/menus.h src/launcher.h src/ps5_api.h
GENERATED := $(GEN)/zork_stories.h $(GEN)/card_art.h $(GEN)/font8x8_basic.h
ART      := app/art/zork1.png app/art/zork2.png app/art/zork3.png
GAME     ?= 1
TITLE_ID := $(shell python3 -c 'import json;print(json.load(open("app/sce_sys/param.json"))["titleId"])')
FFPFSC   := $(OUTPUT)/$(TITLE_ID).ffpfsc
APP_INPUTS := $(SOURCES) $(HEADERS) $(GENERATED) app/sce_sys/param.json \
              app/sce_sys/icon0.png app/stubs/libSceCommonDialog.c \
              LICENSE NOTICE.md scripts/build-ffpfsc.sh scripts/check-eboot.py

export DEPS_DIR PS5_PAYLOAD_SDK

HOST_CC ?= $(shell command -v clang || command -v clang-18 || command -v cc)
HOST_CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -Isrc -I$(GEN)

.PHONY: all deps ffpfsc test play art clean distclean

all: ffpfsc

deps:
	@bash scripts/setup-deps.sh

$(GENERATED): scripts/gen-sources.py $(ART)
	@for d in zork1 zork2 zork3 font8x8; do test -d "$(DEPS_DIR)/$$d" || { echo "dependencies missing ($$d): run 'make deps'"; exit 1; }; done
	python3 scripts/gen-sources.py "$(DEPS_DIR)" app/art $(GEN)

ffpfsc: $(FFPFSC)

$(FFPFSC): $(APP_INPUTS) | $(OUTPUT)
	@bash scripts/build-ffpfsc.sh

$(OUTPUT):
	@mkdir -p $@

build/zork_cli: tests/zork_cli.c src/zmachine.c src/zmachine.h
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) tests/zork_cli.c src/zmachine.c -o $@

build/term_preview: tests/term_preview.c src/term.c src/zmachine.c $(HEADERS) $(GENERATED)
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) tests/term_preview.c src/term.c src/zmachine.c -o $@

build/menus_test: tests/menus_test.c src/menus.h src/term.h $(GENERATED)
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) tests/menus_test.c -o $@

build/launcher_preview: tests/launcher_preview.c src/launcher.c src/term.c src/launcher.h src/term.h $(GENERATED)
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) tests/launcher_preview.c src/launcher.c src/term.c -o $@

build/keyboard_test: tests/keyboard_test.c src/keymap.c src/keymap.h src/term.h
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) tests/keyboard_test.c src/keymap.c -o $@

# Host-side checks: a scripted game of each Zork (incl. save/restore, each to
# its own file) compared with the expected transcripts, the keyboard path,
# then the terminal and the game picker with PNG previews.
test: build/zork_cli build/term_preview build/keyboard_test build/menus_test build/launcher_preview
	@rm -f build/test.sav build/test2.sav build/test3.sav
	./build/zork_cli "$(DEPS_DIR)/zork1/COMPILED/zork1.z3" build/test.sav \
		< tests/walkthrough.txt > build/walkthrough.out 2>/dev/null
	diff -u tests/walkthrough.expected build/walkthrough.out
	./build/zork_cli "$(DEPS_DIR)/zork2/COMPILED/zork2.z3" build/test2.sav \
		< tests/walkthrough2.txt > build/walkthrough2.out 2>/dev/null
	diff -u tests/walkthrough2.expected build/walkthrough2.out
	./build/zork_cli "$(DEPS_DIR)/zork3/COMPILED/zork3.z3" build/test3.sav \
		< tests/walkthrough3.txt > build/walkthrough3.out 2>/dev/null
	diff -u tests/walkthrough3.expected build/walkthrough3.out
	./build/keyboard_test
	./build/menus_test
	./build/term_preview build/preview.rgba build/preview-menu.rgba
	python3 tests/make_png.py build/preview.rgba build/preview.png
	python3 tests/make_png.py build/preview-menu.rgba build/preview-menu.png
	./build/launcher_preview build/picker.rgba
	python3 tests/make_png.py build/picker.rgba build/picker.png
	@echo "all tests passed"

# The icon and the picker's cards are our own drawings (the 8x8 font), kept
# in the repository; regenerate them after changing scripts/make-art.py.
art:
	python3 scripts/make-art.py "$(DEPS_DIR)/font8x8" .

play: build/zork_cli
	./build/zork_cli "$(DEPS_DIR)/zork$(GAME)/COMPILED/zork$(GAME).z3" build/play$(GAME).sav 2>/dev/null

clean:
	rm -rf build $(OUTPUT)/*.ffpfsc $(OUTPUT)/*/

distclean: clean
	@echo "Dependencies in $(DEPS_DIR) are left untouched; delete them by hand."
