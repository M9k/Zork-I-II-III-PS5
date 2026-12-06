/*
 * zork-I-II-III-ps5 - Host-side check of the terminal and interpreter together:
 * plays a few commands typed key by key into the line editor and dumps the
 * screen (untiled RGBA) for tests/make_png.py. Used by `make test`.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usage: term_preview <out.rgba>
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "menus.h"
#include "term.h"
#include "zmachine.h"
#include "zork_stories.h"

#define FRAME_BYTES 0x1000000u

static zm vm;
static term t;

static void print(void *ctx, int c) { (void)ctx; term_putc(&t, c == 13 ? '\n' : c, TERM_ATTR_TEXT); }

static void status(void *ctx, const char *loc, int a, int b, int is_time)
{
    char right[64];
    (void)ctx; (void)is_time;
    snprintf(right, sizeof(right), "Score: %d   Moves: %d", a, b);
    term_set_status(&t, loc, right);
}

static uint32_t entropy(void *ctx) { (void)ctx; return 7; }

static void run(void)
{
    zm_status s = zm_run(&vm, 1000000);
    assert(s == ZM_WAIT_INPUT);
    term_begin_input(&t, zm_input_max(&vm));
}

/* Type a string into the line editor, one key at a time. */
static void type(const char *s)
{
    for (; *s; s++) {
        int key = *s == '\n' ? TERM_KEY_ENTER : *s;
        if (term_key(&t, key))
            zm_input(&vm, t.input, t.input_len);
        if (key == TERM_KEY_ENTER)
            run();
    }
}

static void add_list(const char *list)
{
    char word[TERM_MENU_WORD];
    int n = 0;
    for (int i = 0;; i++) {
        if (list[i] == '|' || list[i] == '\0') {
            word[n] = '\0';
            term_menu_add(&t, word);
            n = 0;
            if (!list[i])
                break;
        } else if (n < TERM_MENU_WORD - 1) {
            word[n++] = list[i];
        }
    }
}

static void save(const uint8_t *frame, const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f);
    for (uint32_t y = 0; y < TERM_FRAME_HEIGHT; y++)
        for (uint32_t x = 0; x < TERM_FRAME_WIDTH; x++)
            fwrite(frame + term_tiled_offset(x, y), 4, 1, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    /* line editor: backspace, escape, recall */
    term_init(&t);
    term_begin_input(&t, 20);
    term_key(&t, 'x');
    term_key(&t, TERM_KEY_BACKSPACE);
    assert(t.input_len == 0);
    term_key(&t, 'a');
    term_key(&t, TERM_KEY_ESCAPE);
    assert(t.input_len == 0);

    term_init(&t);
    zm_host host = {0, print, status, NULL, NULL, entropy};
    assert(zm_init(&vm, zork1_story, sizeof(zork1_story), &host) == 0);
    run();
    type("open mailbox\nread leaflet\nnorth\neast\nopen window\nenter\n");
    type("take all\nwest\nmove rug\nopen trap door\nTake lamp, turn it on\n");
    type("down\nnorth\n");
    type("attack troll with swor");

    static uint8_t frame[FRAME_BYTES];
    term_render(&t, frame, 0);
    save(frame, argc > 1 ? argv[1] : "build/preview.rgba");

    /* word menu: starts on the first word, skips headings, wraps */
    term_menu_open(&t, MENU_WORDS_TITLE);
    add_list(MENU_WORDS_LIST_1);
    assert(strcmp(term_menu_selected(&t), "north") == 0);
    term_menu_move(&t, -1); /* over the first heading, to the last word */
    assert(strcmp(term_menu_selected(&t), "thief") == 0);
    term_menu_move(&t, 1);
    assert(strcmp(term_menu_selected(&t), "north") == 0);
    term_menu_move(&t, 13); /* past "out" and the "-Moving" heading */
    assert(strcmp(term_menu_selected(&t), "enter") == 0);
    if (argc > 2) {
        term_render(&t, frame, 0);
        save(frame, argv[2]);
    }
    term_menu_close(&t);
    assert(strcmp(term_menu_selected(&t), "") == 0);

    /* the actions menu is taller than the screen: the last word must show,
     * and going back up must not scroll until the top edge is reached */
    term_menu_open(&t, MENU_ACTIONS_TITLE);
    add_list(MENU_ACTIONS_LIST);
    term_menu_move(&t, -1); /* wraps to the last word */
    assert(strcmp(term_menu_selected(&t), "brief") == 0);
    term_render(&t, frame, 0);
    int rows = TERM_ROWS - 5;
    assert(t.menu_count > rows);
    assert(t.menu_first + rows - 1 == t.menu_selected); /* last row, in view */
    int first = t.menu_first;
    term_menu_move(&t, -1);
    term_render(&t, frame, 0);
    assert(t.menu_first == first); /* no scrolling yet */
    while (t.menu_selected > first)
        term_menu_move(&t, -1);
    term_menu_move(&t, -1); /* past the top edge: now it scrolls */
    term_render(&t, frame, 0);
    assert(t.menu_first < first);
    term_menu_close(&t);
    printf("terminal ok: %d lines, status \"%s | %s\"\n", t.count,
           t.status_left, t.status_right);
    return 0;
}
