/*
 * zork-I-II-III-ps5 - The game picker shown at start-up.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdint.h>

#include "launcher.h"
#include "term.h"

/* The cards (app/art, our own drawings, raw RGB) and the public-domain 8x8
 * font, generated into build/gen by scripts/gen-sources.py. */
#include "card_art.h"
#include "font8x8_basic.h"

/* Keep the compiler from turning loops into libc calls (memset/memcpy),
 * which the native app runtime may not export. */
#pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)

#define RGB(r, g, b) \
    (0xff000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

#define COLOR_BACKGROUND RGB(0, 0, 0)
#define COLOR_AMBER      RGB(255, 196, 92)
#define COLOR_TEXT       RGB(214, 218, 210)
#define COLOR_DIM_TEXT   RGB(96, 100, 104)
#define COLOR_HINT       RGB(110, 140, 170)

#define CARD_GAP   60
#define CARD_X0    ((int)(TERM_FRAME_WIDTH - LAUNCHER_GAMES * CARD_ART_W - \
                          (LAUNCHER_GAMES - 1) * CARD_GAP) / 2)
#define CARD_Y     200
#define FRAME_GAP  10  /* between a card and its highlight frame */
#define FRAME_SIZE 6   /* thickness of the highlight frame */
#define DIM        100 /* brightness of the cards not chosen, out of 256 */

/* Strings come from switches, not from tables of pointers: those would go
 * to .data.rel.ro (see the note at the top of main.c). */
const char *launcher_title(int game)
{
    switch (game) {
    case 0: return "Zork I";
    case 1: return "Zork II";
    default: return "Zork III";
    }
}

const char *launcher_subtitle(int game)
{
    switch (game) {
    case 0: return "The Great Underground Empire";
    case 1: return "The Wizard of Frobozz";
    default: return "The Dungeon Master";
    }
}

void launcher_init(launcher *l, int selected)
{
    l->selected = selected >= 0 && selected < LAUNCHER_GAMES ? selected : 0;
    launcher_invalidate(l);
}

void launcher_move(launcher *l, int delta)
{
    l->selected = (l->selected + delta % LAUNCHER_GAMES + LAUNCHER_GAMES) % LAUNCHER_GAMES;
}

void launcher_invalidate(launcher *l)
{
    l->drawn[0] = -1;
    l->drawn[1] = -1;
}

/* ---- drawing ------------------------------------------------------------ */

static void put(uint8_t *fb, int x, int y, uint32_t c)
{
    *(volatile uint32_t *)(fb + term_tiled_offset((uint32_t)x, (uint32_t)y)) = c;
}

static void fill_rect(uint8_t *fb, int x0, int y0, int w, int h, uint32_t c)
{
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++)
            put(fb, x, y, c);
}

static int text_len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

/* Text in the 8x8 font, `scale` pixels per font pixel, centred on cx. */
static void draw_text(uint8_t *fb, int cx, int y, int scale, const char *s, uint32_t c)
{
    int x = cx - text_len(s) * 8 * scale / 2;
    for (; *s; s++, x += 8 * scale) {
        const unsigned char *glyph =
            (const unsigned char *)font8x8_basic[(unsigned char)*s < 128 ? (unsigned char)*s : '?'];
        for (int gy = 0; gy < 8; gy++)
            for (int gx = 0; gx < 8; gx++)
                if ((glyph[gy] >> gx) & 1u) /* bit 0 is the leftmost pixel */
                    fill_rect(fb, x + gx * scale, y + gy * scale, scale, scale, c);
    }
}

static void draw_card(uint8_t *fb, int game, int x0, int chosen)
{
    const uint8_t *src = card_art[game];
    unsigned k = chosen ? 256u : DIM;
    for (int y = 0; y < CARD_ART_H; y++)
        for (int x = 0; x < CARD_ART_W; x++, src += 3)
            put(fb, x0 + x, CARD_Y + y,
                RGB(src[0] * k >> 8, src[1] * k >> 8, src[2] * k >> 8));

    /* the highlight frame around the chosen card (black around the others,
     * which erases the previous highlight) */
    uint32_t c = chosen ? COLOR_AMBER : COLOR_BACKGROUND;
    int fx = x0 - FRAME_GAP - FRAME_SIZE, fy = CARD_Y - FRAME_GAP - FRAME_SIZE;
    int fw = CARD_ART_W + 2 * (FRAME_GAP + FRAME_SIZE);
    int fh = CARD_ART_H + 2 * (FRAME_GAP + FRAME_SIZE);
    fill_rect(fb, fx, fy, fw, FRAME_SIZE, c);
    fill_rect(fb, fx, fy + fh - FRAME_SIZE, fw, FRAME_SIZE, c);
    fill_rect(fb, fx, fy, FRAME_SIZE, fh, c);
    fill_rect(fb, fx + fw - FRAME_SIZE, fy, FRAME_SIZE, fh, c);

    /* the title below, brighter on the chosen one */
    int cx = x0 + CARD_ART_W / 2;
    int ty = CARD_Y + CARD_ART_H + 40;
    fill_rect(fb, x0 - CARD_GAP / 2 + 1, ty, CARD_ART_W + CARD_GAP - 2, 32 + 18 + 16,
              COLOR_BACKGROUND);
    draw_text(fb, cx, ty, 4, launcher_title(game), chosen ? COLOR_AMBER : COLOR_DIM_TEXT);
    draw_text(fb, cx, ty + 32 + 18, 2, launcher_subtitle(game),
              chosen ? COLOR_TEXT : COLOR_DIM_TEXT);
}

void launcher_render(launcher *l, void *frame, int which)
{
    uint8_t *fb = (uint8_t *)frame;
    if (l->drawn[which] == l->selected)
        return;
    if (l->drawn[which] < 0) {
        /* whole frame: a solid color needs no tile addressing */
        volatile uint32_t *p = (volatile uint32_t *)frame;
        /* the tiled frame is padded to whole 128x128 blocks */
        uint32_t words = ((TERM_FRAME_WIDTH + 127u) / 128u) *
                         ((TERM_FRAME_HEIGHT + 127u) / 128u) * 128u * 128u;
        for (uint32_t i = 0; i < words; i++)
            p[i] = COLOR_BACKGROUND;
        draw_text(fb, (int)TERM_FRAME_WIDTH / 2, 84, 6, "ZORK I-II-III", COLOR_AMBER);
        draw_text(fb, (int)TERM_FRAME_WIDTH / 2, 980, 2,
                  "D-pad / arrows: choose     Cross / Enter: play     "
                  "hold OPTIONS / Ctrl+Q: exit",
                  COLOR_HINT);
        for (int g = 0; g < LAUNCHER_GAMES; g++)
            draw_card(fb, g, CARD_X0 + g * (CARD_ART_W + CARD_GAP), g == l->selected);
    } else {
        /* only the two cards whose highlight changed */
        int old = l->drawn[which];
        draw_card(fb, old, CARD_X0 + old * (CARD_ART_W + CARD_GAP), 0);
        draw_card(fb, l->selected, CARD_X0 + l->selected * (CARD_ART_W + CARD_GAP), 1);
    }
    l->drawn[which] = l->selected;
}

#pragma clang attribute pop
