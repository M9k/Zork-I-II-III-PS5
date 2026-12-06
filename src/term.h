/*
 * zork-I-II-III-ps5 - Text terminal drawn on the PS5 tiled framebuffer.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A status bar, a word-wrapped scrolling text area with scrollback, and a
 * one-line editor for the command being typed. No libc, no Sony calls.
 */

#ifndef ZORK_I_II_III_PS5_TERM_H
#define ZORK_I_II_III_PS5_TERM_H

#include <stdint.h>

#define TERM_FRAME_WIDTH  1920u
#define TERM_FRAME_HEIGHT 1080u

#define TERM_COLS     76
#define TERM_ROWS     34   /* row 0 is the status bar */
#define TERM_HISTORY  600  /* lines of scrollback */
#define TERM_INPUT_MAX 120
#define TERM_RECALL   16   /* remembered commands */
#define TERM_MENU_MAX  64  /* entries of the word menu */
#define TERM_MENU_WORD 16  /* characters per entry, NUL included */

enum {
    TERM_ATTR_TEXT = 0,
    TERM_ATTR_INPUT,
    TERM_ATTR_STATUS,
    TERM_ATTR_CURSOR,
    TERM_ATTR_HINT,
    TERM_ATTR_MENU,
    TERM_ATTR_MENU_SELECTED,
    TERM_ATTR_MENU_HEADING,
    TERM_ATTR_COUNT
};

typedef struct {
    char ch[TERM_COLS];
    uint8_t attr[TERM_COLS];
    uint8_t len;
} term_line;

typedef struct {
    term_line lines[TERM_HISTORY];
    int current;     /* ring index of the line being written */
    int count;       /* lines in use (<= TERM_HISTORY) */
    int scroll;      /* lines scrolled back from the bottom */

    char status_left[TERM_COLS + 1];
    char status_right[TERM_COLS + 1];
    char hint[TERM_COLS + 1]; /* shown in the status bar when there's room */

    int input_active;
    int input_limit;
    char input[TERM_INPUT_MAX + 1];
    int input_len;

    char recall[TERM_RECALL][TERM_INPUT_MAX + 1];
    int recall_count;
    int recall_pos; /* -1: editing a new line */

    unsigned blink;

    /* word menu drawn over the right side of the text (controller) */
    int menu_active;
    char menu_title[TERM_MENU_WORD];
    char menu_items[TERM_MENU_MAX][TERM_MENU_WORD];
    int menu_count;
    int menu_selected;
    int menu_first;    /* first entry shown: moves only at the edges */

    /* what was last drawn in each framebuffer, to redraw only changes */
    uint16_t shown[2][TERM_ROWS][TERM_COLS];
} term;

void term_init(term *t);

/* Output from the game (or the host): ASCII, '\n' or 13 for a new line. */
void term_putc(term *t, int c, int attr);
void term_puts(term *t, const char *s, int attr);

void term_set_status(term *t, const char *left, const char *right);
void term_set_hint(term *t, const char *hint);

/* Line editing. Keys are ASCII, plus the TERM_KEY_* codes below. */
#define TERM_KEY_ENTER     '\n'
#define TERM_KEY_BACKSPACE 8
#define TERM_KEY_ESCAPE    27
#define TERM_KEY_UP        0x101
#define TERM_KEY_DOWN      0x102
#define TERM_KEY_PAGE_UP   0x103
#define TERM_KEY_PAGE_DOWN 0x104
#define TERM_KEY_HOME      0x105
#define TERM_KEY_END       0x106
#define TERM_KEY_LINE_UP   0x107 /* scroll back three lines */
#define TERM_KEY_LINE_DOWN 0x108
#define TERM_KEY_LEFT      0x109 /* only used by the game picker */
#define TERM_KEY_RIGHT     0x10a

void term_begin_input(term *t, int max_len);

/* Returns 1 when ENTER finished the line: it is then in t->input
 * (t->input_len characters) and echoed into the scrollback. */
int term_key(term *t, int key);

/* Replace the line being edited (e.g. a command from the controller). */
void term_set_input(term *t, const char *s);

/* Word menu: open with a title, add entries, move the highlight (wraps),
 * close. An entry starting with '-' is a category heading: shown, never
 * highlighted. term_menu_selected() returns the highlighted entry or "". */
void term_menu_open(term *t, const char *title);
void term_menu_add(term *t, const char *item);
void term_menu_move(term *t, int delta);
const char *term_menu_selected(const term *t);
void term_menu_close(term *t);

/* Draw into a 1920x1080 tiled RGBA8 frame; `which` (0/1) selects the
 * shadow copy so only changed cells are redrawn. */
void term_render(term *t, void *frame, int which);

/* Forget what was drawn in a frame (forces a full redraw). */
void term_invalidate(term *t, int which);

/* Fill a whole frame with the background color. */
void term_clear_frame(void *frame, uint32_t frame_bytes);

/* Byte offset of pixel (x, y) in a tiled frame (exported for tests). */
uint32_t term_tiled_offset(uint32_t x, uint32_t y);

#endif
