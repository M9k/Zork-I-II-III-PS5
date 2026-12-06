/*
 * zork-I-II-III-ps5 - USB HID keyboard usages to characters (US layout) and editing
 * keys.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ZORK_I_II_III_PS5_KEYMAP_H
#define ZORK_I_II_III_PS5_KEYMAP_H

#include <stdint.h>

/* Modifier bits of a HID boot keyboard report (byte 0; usage 0xE0 + n). */
#define KEYMAP_MOD_SHIFT (0x02u | 0x20u)
#define KEYMAP_MOD_CTRL  (0x01u | 0x10u)

/* Special results besides ASCII and the TERM_KEY_* codes. */
#define KEYMAP_KEY_HELP   0x202 /* F1 */

/* Translate one pressed key (HID usage) into a terminal key code, or 0.
 * leds: 0x02 while Caps Lock is on. */
int keymap_translate(uint16_t usage, uint32_t modifiers, uint32_t leds);

/* Key repeat bookkeeping: feed the set of held usages once per frame and
 * get back the usages that should produce a key press this frame. */
#define KEYMAP_MAX_HELD 16

typedef struct {
    uint16_t held[KEYMAP_MAX_HELD];
    int held_count;
    uint16_t repeat_key;
    int repeat_frames;
} keymap_repeat;

int keymap_update(keymap_repeat *r, const uint16_t *held, int count,
                  uint16_t *pressed, int max_pressed);

#endif
