/*
 * zork-I-II-III-ps5 - USB HID keyboard usages to characters (US layout) and editing
 * keys.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usage IDs from the USB HID Usage Tables, keyboard page (0x07).
 */

#include "keymap.h"
#include "term.h"

/* Keep the compiler from turning loops into libc calls (memset/memcpy),
 * which the native app runtime may not export. */
#pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)

#define REPEAT_DELAY 24 /* frames before a held key repeats (~0.4 s) */
#define REPEAT_RATE  3  /* frames between repeats (~20 per second) */

#define LED_CAPS_LOCK 0x02u

/* Usages 0x1E..0x38: digits row and punctuation, unshifted / shifted. */
static const char us_plain[] = "1234567890\n\x1b\b\t -=[]\\#;'`,./";
static const char us_shift[] = "!@#$%^&*()\n\x1b\b\t _+{}|~:\"~<>?";

int keymap_translate(uint16_t usage, uint32_t modifiers, uint32_t leds)
{
    int shift = (modifiers & KEYMAP_MOD_SHIFT) != 0;

    if (usage >= 0x04 && usage <= 0x1d) { /* letters */
        int upper = shift ^ ((leds & LED_CAPS_LOCK) != 0);
        return (upper ? 'A' : 'a') + (usage - 0x04);
    }

    switch (usage) {
    case 0x28: case 0x58: return TERM_KEY_ENTER;      /* Enter, keypad Enter */
    case 0x29: return TERM_KEY_ESCAPE;
    case 0x2a: return TERM_KEY_BACKSPACE;
    case 0x2b: return 0;                              /* Tab */
    case 0x2c: return ' ';
    case 0x3a: return KEYMAP_KEY_HELP;                /* F1 */
    case 0x4a: return TERM_KEY_HOME;
    case 0x4b: return TERM_KEY_PAGE_UP;
    case 0x4c: return TERM_KEY_BACKSPACE;             /* Delete */
    case 0x4d: return TERM_KEY_END;
    case 0x4e: return TERM_KEY_PAGE_DOWN;
    case 0x52: return TERM_KEY_UP;
    case 0x51: return TERM_KEY_DOWN;
    case 0x50: return TERM_KEY_LEFT;
    case 0x4f: return TERM_KEY_RIGHT;
    case 0x54: return '/';
    case 0x55: return '*';
    case 0x56: return '-';
    case 0x57: return '+';
    default: break;
    }

    if (usage >= 0x59 && usage <= 0x62) /* keypad digits */
        return usage == 0x62 ? '0' : '1' + (usage - 0x59);
    if (usage == 0x63)
        return '.';

    if (usage == 0x64) /* ISO key next to left shift */
        return shift ? '|' : '\\';

    if (usage >= 0x1e && usage <= 0x38) {
        const char *table = shift ? us_shift : us_plain;
        char c = table[usage - 0x1e];
        if (c == '\n' || c == '\x1b' || c == '\b' || c == '\t')
            return 0; /* handled above */
        return (unsigned char)c;
    }
    return 0;
}

static int contains(const uint16_t *list, int n, uint16_t v)
{
    for (int i = 0; i < n; i++)
        if (list[i] == v)
            return 1;
    return 0;
}

static int is_modifier(uint16_t usage)
{
    return usage >= 0xe0 && usage <= 0xe7;
}

int keymap_update(keymap_repeat *r, const uint16_t *held, int count,
                  uint16_t *pressed, int max_pressed)
{
    int n = 0;
    if (count > KEYMAP_MAX_HELD)
        count = KEYMAP_MAX_HELD;

    for (int i = 0; i < count; i++) {
        uint16_t u = held[i];
        if (u < 0x04 || is_modifier(u)) /* 0 = none, 1..3 = errors */
            continue;
        if (!contains(r->held, r->held_count, u)) {
            if (n < max_pressed)
                pressed[n++] = u;
            r->repeat_key = u;
            r->repeat_frames = 0;
        }
    }

    if (r->repeat_key && contains(held, count, r->repeat_key)) {
        r->repeat_frames++;
        if (r->repeat_frames >= REPEAT_DELAY &&
            (r->repeat_frames - REPEAT_DELAY) % REPEAT_RATE == 0 &&
            !contains(pressed, n, r->repeat_key) && n < max_pressed)
            pressed[n++] = r->repeat_key;
    } else {
        r->repeat_key = 0;
    }

    for (int i = 0; i < count; i++)
        r->held[i] = held[i];
    r->held_count = count;
    return n;
}

#pragma clang attribute pop
