/*
 * zork-I-II-III-ps5 - Text terminal drawn on the PS5 tiled framebuffer.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "term.h"

/* Public-domain 8x8 font by Daniel Hepper (github.com/dhepper/font8x8),
 * fetched into the dependencies folder at build time, not vendored. */
#include "font8x8_basic.h"

/* Keep the compiler from turning loops into libc calls (memset/memcpy),
 * which the native app runtime may not export. */
#pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)

#define GLYPH_SCALE 3
#define CELL_W      (8 * GLYPH_SCALE)          /* 24 */
#define CELL_H      (8 * GLYPH_SCALE + 6)      /* 30: 3px of leading above and below */
#define ORIGIN_X    ((int)(TERM_FRAME_WIDTH - TERM_COLS * CELL_W) / 2)
#define ORIGIN_Y    ((int)(TERM_FRAME_HEIGHT - TERM_ROWS * CELL_H) / 2)

#define RGB(r, g, b) \
    (0xff000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

#define COLOR_BACKGROUND RGB(8, 10, 18)

static const uint32_t attr_fg[TERM_ATTR_COUNT] = {
    RGB(214, 218, 210), /* text */
    RGB(255, 196, 92),  /* input: amber */
    RGB(8, 10, 18),     /* status: dark on light */
    RGB(8, 10, 18),     /* cursor block */
    RGB(110, 140, 170), /* hint */
    RGB(214, 218, 210), /* menu */
    RGB(8, 10, 18),     /* menu, highlighted entry */
    RGB(255, 196, 92),  /* menu, category heading */
};

static const uint32_t attr_bg[TERM_ATTR_COUNT] = {
    COLOR_BACKGROUND,
    COLOR_BACKGROUND,
    RGB(170, 182, 196),
    RGB(255, 196, 92),
    COLOR_BACKGROUND,
    RGB(34, 44, 70),
    RGB(255, 196, 92),
    RGB(34, 44, 70),
};


/* ---- tiled framebuffer addressing (same layout as ps5-dvd-hello-world) -- */

#define TILE_BLOCKS_PER_ROW ((TERM_FRAME_WIDTH + 127u) >> 7)

uint32_t term_tiled_offset(uint32_t x, uint32_t y)
{
    uint32_t in_block =
        ((y << 4) & 0x0070u) ^ ((y << 5) & 0x0f00u) ^ ((y << 9) & 0x1000u) ^
        ((y << 8) & 0x4000u) ^ ((x << 2) & 0x000cu) ^ ((x << 5) & 0x0380u) ^
        ((x << 4) & 0x0400u) ^ ((x << 6) & 0x0800u) ^ ((x << 9) & 0xa000u);
    uint32_t block = (y >> 7) * TILE_BLOCKS_PER_ROW + (x >> 7);
    return (block << 16) + in_block;
}

void term_clear_frame(void *frame, uint32_t frame_bytes)
{
    volatile uint32_t *p = (volatile uint32_t *)frame;
    for (uint32_t i = 0; i < frame_bytes / 4u; i++)
        p[i] = COLOR_BACKGROUND;
}

static void draw_cell(void *frame, int row, int col, char ch, int attr)
{
    uint8_t *fb = (uint8_t *)frame;
    uint32_t fg = attr_fg[attr], bg = attr_bg[attr];
    const unsigned char *glyph =
        (const unsigned char *)font8x8_basic[(unsigned char)ch < 128 ? (unsigned char)ch : '?'];
    uint32_t x0 = (uint32_t)(ORIGIN_X + col * CELL_W);
    uint32_t y0 = (uint32_t)(ORIGIN_Y + row * CELL_H);

    for (uint32_t py = 0; py < CELL_H; py++) {
        int gy = ((int)py - 3) / GLYPH_SCALE;
        unsigned bits = ((int)py >= 3 && gy < 8) ? glyph[gy] : 0;
        for (uint32_t px = 0; px < CELL_W; px++) {
            /* bit 0 is the leftmost pixel of a font8x8 row */
            uint32_t c = (bits >> (px / GLYPH_SCALE)) & 1u ? fg : bg;
            *(volatile uint32_t *)(fb + term_tiled_offset(x0 + px, y0 + py)) = c;
        }
    }
}

/* ---- text buffer -------------------------------------------------------- */

static term_line *line_at(term *t, int back) /* 0 = current line */
{
    int i = t->current - back;
    while (i < 0)
        i += TERM_HISTORY;
    return &t->lines[i];
}

static void clear_line(term_line *l)
{
    l->len = 0;
    for (int i = 0; i < TERM_COLS; i++) {
        l->ch[i] = ' ';
        l->attr[i] = TERM_ATTR_TEXT;
    }
}

static void new_line(term *t)
{
    t->current = (t->current + 1) % TERM_HISTORY;
    if (t->count < TERM_HISTORY)
        t->count++;
    clear_line(&t->lines[t->current]);
    if (t->scroll > 0 && t->scroll < t->count - 1)
        t->scroll++; /* keep the scrolled-back view still */
}

void term_init(term *t)
{
    /* volatile: even with no_builtin, clang turns plain fill loops of
     * this size into memset calls */
    volatile uint8_t *p = (volatile uint8_t *)t;
    for (uint32_t i = 0; i < sizeof(*t); i++)
        p[i] = 0;
    t->count = 1;
    clear_line(&t->lines[0]);
    t->recall_pos = -1;
    term_invalidate(t, 0);
    term_invalidate(t, 1);
}

void term_putc(term *t, int c, int attr)
{
    term_line *l = &t->lines[t->current];
    if (c == '\n' || c == 13) {
        new_line(t);
        return;
    }
    if (c < 32 || c > 126)
        c = '?';
    if (l->len >= TERM_COLS) {
        if (c == ' ') { /* a space at the margin just ends the line */
            new_line(t);
            return;
        }
        /* move the last partial word to the next line */
        int cut = l->len - 1;
        while (cut > 0 && l->ch[cut] != ' ')
            cut--;
        char tail_ch[TERM_COLS];
        uint8_t tail_attr[TERM_COLS];
        int tail = 0;
        if (cut > 0) {
            for (int i = cut + 1; i < l->len; i++, tail++) {
                tail_ch[tail] = l->ch[i];
                tail_attr[tail] = l->attr[i];
                l->ch[i] = ' ';
            }
            l->ch[cut] = ' ';
            l->len = (uint8_t)cut;
        }
        new_line(t);
        l = &t->lines[t->current];
        for (int i = 0; i < tail; i++) {
            l->ch[i] = tail_ch[i];
            l->attr[i] = tail_attr[i];
        }
        l->len = (uint8_t)tail;
    }
    l->ch[l->len] = (char)c;
    l->attr[l->len] = (uint8_t)attr;
    l->len++;
}

void term_puts(term *t, const char *s, int attr)
{
    while (*s)
        term_putc(t, *s++, attr);
}

static void copy_str(char *dst, const char *src, int cap)
{
    int i = 0;
    for (; src[i] && i < cap - 1; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

void term_set_status(term *t, const char *left, const char *right)
{
    copy_str(t->status_left, left, (int)sizeof(t->status_left));
    copy_str(t->status_right, right, (int)sizeof(t->status_right));
}

void term_set_hint(term *t, const char *hint)
{
    copy_str(t->hint, hint, (int)sizeof(t->hint));
}

/* ---- line editing ------------------------------------------------------- */

void term_begin_input(term *t, int max_len)
{
    int room = TERM_COLS - 1 - t->lines[t->current].len;
    if (room < 1) {
        new_line(t);
        room = TERM_COLS - 1;
    }
    if (max_len > room)
        max_len = room;
    if (max_len > TERM_INPUT_MAX)
        max_len = TERM_INPUT_MAX;
    t->input_limit = max_len;
    t->input_len = 0;
    t->input[0] = '\0';
    t->input_active = 1;
    t->recall_pos = -1;
    t->scroll = 0;
}

void term_set_input(term *t, const char *s)
{
    int n = 0;
    for (; s[n] && n < t->input_limit; n++)
        t->input[n] = s[n];
    t->input[n] = '\0';
    t->input_len = n;
}

static void remember(term *t)
{
    if (t->input_len == 0)
        return;
    if (t->recall_count > 0) {
        const char *last = t->recall[0];
        int same = 1;
        for (int i = 0; i <= t->input_len; i++)
            if (last[i] != t->input[i])
                same = 0;
        if (same)
            return;
    }
    for (int i = TERM_RECALL - 1; i > 0; i--)
        copy_str(t->recall[i], t->recall[i - 1], TERM_INPUT_MAX + 1);
    copy_str(t->recall[0], t->input, TERM_INPUT_MAX + 1);
    if (t->recall_count < TERM_RECALL)
        t->recall_count++;
}

static int visible_rows(void)
{
    return TERM_ROWS - 1;
}

int term_key(term *t, int key)
{
    int page = visible_rows() - 2;
    int max_scroll = t->count - visible_rows();
    if (max_scroll < 0)
        max_scroll = 0;

    switch (key) {
    case TERM_KEY_LINE_UP:
        t->scroll += 3;
        if (t->scroll > max_scroll)
            t->scroll = max_scroll;
        return 0;
    case TERM_KEY_LINE_DOWN:
        t->scroll -= 3;
        if (t->scroll < 0)
            t->scroll = 0;
        return 0;
    case TERM_KEY_PAGE_UP:
        t->scroll += page;
        if (t->scroll > max_scroll)
            t->scroll = max_scroll;
        return 0;
    case TERM_KEY_PAGE_DOWN:
        t->scroll -= page;
        if (t->scroll < 0)
            t->scroll = 0;
        return 0;
    case TERM_KEY_HOME:
        t->scroll = max_scroll;
        return 0;
    case TERM_KEY_END:
        t->scroll = 0;
        return 0;
    default:
        break;
    }

    if (!t->input_active)
        return 0;
    t->scroll = 0;
    t->blink = 0; /* keep the cursor visible while typing */

    switch (key) {
    case TERM_KEY_ENTER:
        for (int i = 0; i < t->input_len; i++)
            term_putc(t, t->input[i], TERM_ATTR_INPUT);
        term_putc(t, '\n', TERM_ATTR_TEXT);
        remember(t);
        t->input_active = 0;
        return 1;
    case TERM_KEY_BACKSPACE:
        if (t->input_len > 0)
            t->input[--t->input_len] = '\0';
        return 0;
    case TERM_KEY_ESCAPE:
        t->input_len = 0;
        t->input[0] = '\0';
        t->recall_pos = -1;
        return 0;
    case TERM_KEY_UP:
        if (t->recall_pos + 1 < t->recall_count) {
            t->recall_pos++;
            term_set_input(t, t->recall[t->recall_pos]);
        }
        return 0;
    case TERM_KEY_DOWN:
        if (t->recall_pos > 0) {
            t->recall_pos--;
            term_set_input(t, t->recall[t->recall_pos]);
        } else {
            t->recall_pos = -1;
            term_set_input(t, "");
        }
        return 0;
    default:
        if (key >= 32 && key <= 126 && t->input_len < t->input_limit) {
            t->input[t->input_len++] = (char)key;
            t->input[t->input_len] = '\0';
        }
        return 0;
    }
}

/* ---- word menu ---------------------------------------------------------- */

void term_menu_open(term *t, const char *title)
{
    copy_str(t->menu_title, title, TERM_MENU_WORD);
    t->menu_count = 0;
    t->menu_selected = 0;
    t->menu_first = 0;
    t->menu_active = 1;
}

static int is_heading(const term *t, int i)
{
    return t->menu_items[i][0] == '-';
}

void term_menu_add(term *t, const char *item)
{
    if (t->menu_count < TERM_MENU_MAX)
        copy_str(t->menu_items[t->menu_count++], item, TERM_MENU_WORD);
    if (is_heading(t, t->menu_selected)) /* start on the first word */
        t->menu_selected = t->menu_count - 1;
}

void term_menu_move(term *t, int delta)
{
    int step = delta < 0 ? -1 : 1;
    int moves = delta < 0 ? -delta : delta;
    for (int m = 0; m < moves; m++)
        for (int tries = 0; tries < t->menu_count; tries++) {
            t->menu_selected = (t->menu_selected + step + t->menu_count) % t->menu_count;
            if (!is_heading(t, t->menu_selected))
                break;
        }
}

const char *term_menu_selected(const term *t)
{
    if (!t->menu_active || t->menu_count == 0 || is_heading(t, t->menu_selected))
        return "";
    return t->menu_items[t->menu_selected];
}

void term_menu_close(term *t)
{
    t->menu_active = 0;
}

/* ---- rendering ---------------------------------------------------------- */

#define CELL(ch, attr) ((uint16_t)((uint8_t)(ch) | ((attr) << 8)))

void term_invalidate(term *t, int which)
{
    volatile uint16_t *cells = &t->shown[which][0][0];
    for (int i = 0; i < TERM_ROWS * TERM_COLS; i++)
        cells[i] = 0xffff;
}

static int str_len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static void compose_status(term *t, uint16_t *row)
{
    char text[TERM_COLS];
    for (int c = 0; c < TERM_COLS; c++)
        text[c] = ' ';

    int ll = str_len(t->status_left), rl = str_len(t->status_right);
    int hl = str_len(t->hint);
    for (int i = 0; i < ll && 1 + i < TERM_COLS; i++)
        text[1 + i] = t->status_left[i];
    int rstart = TERM_COLS - 1 - rl;
    for (int i = 0; i < rl && rstart + i >= 0; i++)
        text[rstart + i] = t->status_right[i];

    /* the hint goes in the middle if it fits between the two */
    int hstart = (TERM_COLS - hl) / 2;
    if (hl && hstart > ll + 3 && hstart + hl < rstart - 2)
        for (int i = 0; i < hl; i++)
            text[hstart + i] = t->hint[i];

    for (int c = 0; c < TERM_COLS; c++)
        row[c] = CELL(text[c], TERM_ATTR_STATUS);
}

#define MENU_WIDTH 20
#define MENU_FOOTER "X pick   O close"

static void put_text(uint16_t *row, int col, const char *s, int width, int attr)
{
    for (int i = 0; i < width; i++) {
        char c = *s ? *s++ : ' ';
        row[col + i] = CELL(c, attr);
    }
}

/* A box on the right: title, entries (scrolled to keep the highlight in
 * view), and a footer with the buttons. */
static void compose_menu(term *t, uint16_t grid[TERM_ROWS][TERM_COLS])
{
    int col = TERM_COLS - MENU_WIDTH - 1;
    int max_rows = TERM_ROWS - 5; /* status bar, title, footer, margins */
    int rows = t->menu_count < max_rows ? t->menu_count : max_rows;
    /* scroll only when the highlight leaves the window */
    int first = t->menu_first;
    if (t->menu_selected < first) {
        first = t->menu_selected;
        if (first > 0 && is_heading(t, first - 1)) /* show its heading too */
            first--;
    } else if (t->menu_selected >= first + rows) {
        first = t->menu_selected - rows + 1;
    }
    if (first > t->menu_count - rows)
        first = t->menu_count - rows;
    if (first < 0)
        first = 0;
    t->menu_first = first;

    char title[MENU_WIDTH + 1];
    int n = 0;
    title[n++] = ' ';
    for (int i = 0; t->menu_title[i] && n < MENU_WIDTH; i++)
        title[n++] = t->menu_title[i];
    title[n] = '\0';
    put_text(grid[2], col, title, MENU_WIDTH, TERM_ATTR_STATUS);

    for (int r = 0; r < rows; r++) {
        int item = first + r;
        int heading = is_heading(t, item);
        int attr = heading                     ? TERM_ATTR_MENU_HEADING
                   : item == t->menu_selected ? TERM_ATTR_MENU_SELECTED
                                               : TERM_ATTR_MENU;
        char line[MENU_WIDTH + 1];
        int k = 0;
        line[k++] = ' ';
        if (!heading)
            line[k++] = ' '; /* words indented under their heading */
        for (int i = heading ? 1 : 0; t->menu_items[item][i] && k < MENU_WIDTH; i++)
            line[k++] = t->menu_items[item][i];
        line[k] = '\0';
        put_text(grid[3 + r], col, line, MENU_WIDTH, attr);
    }
    put_text(grid[3 + rows], col, " " MENU_FOOTER, MENU_WIDTH, TERM_ATTR_STATUS);
}

void term_render(term *t, void *frame, int which)
{
    uint16_t grid[TERM_ROWS][TERM_COLS];
    int rows = visible_rows();

    compose_status(t, grid[0]);

    for (int r = 0; r < rows; r++) {
        int back = t->scroll + (rows - 1 - r); /* lines above the current one */
        uint16_t *out = grid[1 + r];
        for (int c = 0; c < TERM_COLS; c++)
            out[c] = CELL(' ', TERM_ATTR_TEXT);
        if (back >= t->count)
            continue;
        term_line *l = line_at(t, back);
        for (int c = 0; c < l->len; c++)
            out[c] = CELL(l->ch[c], l->attr[c]);
        if (back == 0 && t->input_active) {
            int col = l->len;
            for (int i = 0; i < t->input_len && col < TERM_COLS; i++, col++)
                out[col] = CELL(t->input[i], TERM_ATTR_INPUT);
            if (col < TERM_COLS && (t->blink / 32) % 2 == 0)
                out[col] = CELL(' ', TERM_ATTR_CURSOR);
        }
    }

    if (t->menu_active)
        compose_menu(t, grid);

    if (t->scroll > 0) {
        static const char note[] = " SCROLLBACK - D-pad down / R2 / PgDn to return ";
        int n = (int)sizeof(note) - 1;
        int start = (TERM_COLS - n) / 2;
        for (int i = 0; i < n; i++)
            grid[TERM_ROWS - 1][start + i] = CELL(note[i], TERM_ATTR_STATUS);
    }

    for (int r = 0; r < TERM_ROWS; r++)
        for (int c = 0; c < TERM_COLS; c++)
            if (t->shown[which][r][c] != grid[r][c]) {
                draw_cell(frame, r, c, (char)(grid[r][c] & 0xff), grid[r][c] >> 8);
                t->shown[which][r][c] = grid[r][c];
            }
    t->blink++;
}

#pragma clang attribute pop
