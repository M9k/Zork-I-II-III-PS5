/*
 * zork-I-II-III-ps5 - Host-side check of the game picker (launcher.c): moving
 * the highlight wraps, a partial redraw gives the same picture as a full one,
 * and the screen is dumped (untiled RGBA) for tests/make_png.py. Used by
 * `make test`.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usage: launcher_preview <out.rgba>
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "launcher.h"
#include "term.h"

#define FRAME_BYTES 0x1000000u

static uint8_t full[FRAME_BYTES], partial[FRAME_BYTES];

int main(int argc, char **argv)
{
    launcher l;

    launcher_init(&l, 7); /* out of range: first game */
    assert(l.selected == 0);
    launcher_move(&l, -1);
    assert(l.selected == 2);
    launcher_move(&l, 1);
    assert(l.selected == 0);
    assert(strcmp(launcher_title(2), "Zork III") == 0);

    /* full redraw with Zork II chosen */
    launcher_init(&l, 1);
    launcher_render(&l, full, 0);
    assert(l.drawn[0] == 1);

    /* Zork I drawn, then moved to Zork II: only two cards are redrawn */
    launcher_init(&l, 0);
    launcher_render(&l, partial, 1);
    launcher_move(&l, 1);
    launcher_render(&l, partial, 1);
    assert(memcmp(full, partial, FRAME_BYTES) == 0);

    /* nothing changed: nothing is drawn */
    partial[0] ^= 1;
    launcher_render(&l, partial, 1);
    assert(partial[0] != full[0]);

    FILE *f = fopen(argc > 1 ? argv[1] : "build/picker.rgba", "wb");
    assert(f);
    for (uint32_t y = 0; y < TERM_FRAME_HEIGHT; y++)
        for (uint32_t x = 0; x < TERM_FRAME_WIDTH; x++)
            fwrite(full + term_tiled_offset(x, y), 4, 1, f);
    fclose(f);
    puts("game picker ok");
    return 0;
}
