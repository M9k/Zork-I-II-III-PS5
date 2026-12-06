/*
 * zork-I-II-III-ps5 - The game picker shown at start-up: three cards (ZORK
 * I, II, III, drawn by scripts/make-art.py) side by side, one highlighted,
 * chosen with the controller or the keyboard.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Drawing only, no libc and no Sony calls (tested on the host by
 * tests/launcher_preview.c).
 */

#ifndef ZORK_I_II_III_PS5_LAUNCHER_H
#define ZORK_I_II_III_PS5_LAUNCHER_H

#define LAUNCHER_GAMES 3

typedef struct {
    int selected;   /* 0..LAUNCHER_GAMES-1: Zork I, II, III */
    int drawn[2];   /* what each framebuffer shows (-1: needs a full redraw) */
} launcher;

void launcher_init(launcher *l, int selected);

/* Move the highlight left (-1) or right (+1); it wraps around. */
void launcher_move(launcher *l, int delta);

/* Draw into a 1920x1080 tiled RGBA8 frame; only when it changed. */
void launcher_render(launcher *l, void *frame, int which);

/* Forget what was drawn (e.g. after the terminal used the frames). */
void launcher_invalidate(launcher *l);

/* Titles for the game picker and the game's own screens: "Zork I" and
 * "The Great Underground Empire" for game 0, and so on. */
const char *launcher_title(int game);
const char *launcher_subtitle(int game);

#endif
