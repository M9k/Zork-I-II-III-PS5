/*
 * zork-I-II-III-ps5 - Host-side checks of the USB keyboard path: HID usages to
 * characters and key repeat (keymap.c). Used by `make test`.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <assert.h>
#include <stdio.h>

#include "keymap.h"
#include "term.h"

#define SHIFT 0x02u
#define CAPS  0x02u

static void test_keymap(void)
{
    assert(keymap_translate(0x04, 0, 0) == 'a');
    assert(keymap_translate(0x04, 0x20, 0) == 'A'); /* right shift */
    assert(keymap_translate(0x04, 0, CAPS) == 'A');
    assert(keymap_translate(0x04, SHIFT, CAPS) == 'a');
    assert(keymap_translate(0x1f, SHIFT, 0) == '@');
    assert(keymap_translate(0x34, 0, 0) == '\'');
    assert(keymap_translate(0x34, SHIFT, 0) == '"');
    assert(keymap_translate(0x38, 0, 0) == '/');
    assert(keymap_translate(0x38, SHIFT, 0) == '?');
    assert(keymap_translate(0x2d, 0, 0) == '-');
    assert(keymap_translate(0x2d, SHIFT, 0) == '_');
    assert(keymap_translate(0x36, 0, 0) == ',');
    assert(keymap_translate(0x33, SHIFT, 0) == ':');
    assert(keymap_translate(0x28, 0, 0) == TERM_KEY_ENTER);
    assert(keymap_translate(0x2a, 0, 0) == TERM_KEY_BACKSPACE);
    assert(keymap_translate(0x2c, 0, 0) == ' ');
    assert(keymap_translate(0x52, 0, 0) == TERM_KEY_UP);
    assert(keymap_translate(0x4b, 0, 0) == TERM_KEY_PAGE_UP);
    assert(keymap_translate(0x50, 0, 0) == TERM_KEY_LEFT);
    assert(keymap_translate(0x4f, 0, 0) == TERM_KEY_RIGHT);
    assert(keymap_translate(0x3a, 0, 0) == KEYMAP_KEY_HELP);
    assert(keymap_translate(0x39, 0, 0) == 0); /* caps lock: main.c */
}

static void test_repeat(void)
{
    keymap_repeat r = {0};
    uint16_t held[2] = {0x04, 0x05}, out[4];
    assert(keymap_update(&r, held, 1, out, 4) == 1 && out[0] == 0x04);
    int repeats = 0;
    for (int i = 0; i < 60; i++)
        repeats += keymap_update(&r, held, 1, out, 4);
    assert(repeats > 5 && repeats < 20);
    /* rollover: a second key held down while the first still is */
    assert(keymap_update(&r, held, 2, out, 4) == 1 && out[0] == 0x05);
    assert(keymap_update(&r, held, 0, out, 4) == 0);
    /* modifiers and the rollover error code never type */
    uint16_t junk[2] = {0x01, 0xe1};
    assert(keymap_update(&r, junk, 2, out, 4) == 0);
}

int main(void)
{
    test_keymap();
    test_repeat();
    puts("keyboard tests passed");
    return 0;
}
