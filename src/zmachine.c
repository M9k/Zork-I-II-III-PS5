/*
 * zork-I-II-III-ps5 - A small Z-machine (version 3) interpreter.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Written from the Z-Machine Standards Document 1.1. Only what a version 3
 * story needs is implemented: no sound, no split screen, no transcript.
 */

#include "zmachine.h"

/* Keep the compiler from turning loops into libc calls (memset/memcpy),
 * which the native app runtime may not export. */
#pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)

#define H_FLAGS1        0x01
#define H_HIGH_MEM      0x04
#define H_INITIAL_PC    0x06
#define H_DICTIONARY    0x08
#define H_OBJECTS       0x0A
#define H_GLOBALS       0x0C
#define H_STATIC_MEM    0x0E
#define H_FLAGS2        0x10
#define H_ABBREVIATIONS 0x18
#define H_FILE_LENGTH   0x1A
#define H_CHECKSUM      0x1C
#define H_INTERP_NUMBER 0x1E
#define H_INTERP_VER    0x1F
#define H_STANDARD      0x32

#define OBJ_SIZE        9
#define OBJ_DEFAULTS    31

static const char alphabet[3][27] = {
    "abcdefghijklmnopqrstuvwxyz",
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    " \n0123456789.,!?_#'\"/\\-:()", /* index 0 is the 10-bit escape */
};

/* ---- small helpers (no libc) -------------------------------------------- */

static void copy_bytes(uint8_t *dst, const uint8_t *src, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        dst[i] = src[i];
}

static void fail(zm *z, const char *msg)
{
    int i = 0;
    for (; msg[i] && i < (int)sizeof(z->error) - 1; i++)
        z->error[i] = msg[i];
    z->error[i] = '\0';
    z->status = ZM_ERROR;
}

/* ---- memory ------------------------------------------------------------- */

static inline uint8_t rb(const zm *z, uint32_t a)
{
    return a < ZM_MAX_STORY ? z->mem[a] : 0;
}

static inline uint16_t rw(const zm *z, uint32_t a)
{
    return (uint16_t)((rb(z, a) << 8) | rb(z, a + 1));
}

static void wb(zm *z, uint32_t a, uint8_t v)
{
    if (a >= z->dyn_size) {
        fail(z, "write outside dynamic memory");
        return;
    }
    z->mem[a] = v;
}

static void ww(zm *z, uint32_t a, uint16_t v)
{
    wb(z, a, (uint8_t)(v >> 8));
    wb(z, a + 1, (uint8_t)v);
}

static inline uint8_t fetch_b(zm *z)
{
    return rb(z, z->pc++);
}

static inline uint16_t fetch_w(zm *z)
{
    uint16_t v = rw(z, z->pc);
    z->pc += 2;
    return v;
}

/* ---- stack and variables ------------------------------------------------ */

static void push(zm *z, uint16_t v)
{
    if (z->sp >= ZM_STACK_SIZE) {
        fail(z, "stack overflow");
        return;
    }
    z->stack[z->sp++] = v;
}

static uint16_t pop(zm *z)
{
    zm_frame *f = &z->frames[z->frame_count - 1];
    if (z->sp <= f->stack_base) {
        fail(z, "stack underflow");
        return 0;
    }
    return z->stack[--z->sp];
}

static uint16_t read_var(zm *z, uint8_t v)
{
    zm_frame *f = &z->frames[z->frame_count - 1];
    if (v == 0)
        return pop(z);
    if (v < 16) {
        if (v > f->num_locals) {
            fail(z, "read of a missing local");
            return 0;
        }
        return f->locals[v - 1];
    }
    return rw(z, z->globals + 2u * (v - 16u));
}

static void write_var(zm *z, uint8_t v, uint16_t value)
{
    zm_frame *f = &z->frames[z->frame_count - 1];
    if (v == 0) {
        push(z, value);
    } else if (v < 16) {
        if (v > f->num_locals) {
            fail(z, "write of a missing local");
            return;
        }
        f->locals[v - 1] = value;
    } else {
        ww(z, z->globals + 2u * (v - 16u), value);
    }
}

/* "Indirect" references (inc, dec, load, store, pull...): variable 0 is
 * the top of the stack, read or replaced in place. */
static uint16_t read_var_indirect(zm *z, uint8_t v)
{
    if (v == 0) {
        zm_frame *f = &z->frames[z->frame_count - 1];
        if (z->sp <= f->stack_base) {
            fail(z, "stack underflow");
            return 0;
        }
        return z->stack[z->sp - 1];
    }
    return read_var(z, v);
}

static void write_var_indirect(zm *z, uint8_t v, uint16_t value)
{
    if (v == 0) {
        zm_frame *f = &z->frames[z->frame_count - 1];
        if (z->sp <= f->stack_base) {
            fail(z, "stack underflow");
            return;
        }
        z->stack[z->sp - 1] = value;
        return;
    }
    write_var(z, v, value);
}

static void store(zm *z, uint16_t value)
{
    write_var(z, fetch_b(z), value);
}

/* ---- control flow ------------------------------------------------------- */

static void do_return(zm *z, uint16_t value)
{
    if (z->frame_count <= 1) {
        fail(z, "return from the main routine");
        return;
    }
    zm_frame *f = &z->frames[--z->frame_count];
    z->sp = f->stack_base;
    z->pc = f->return_pc;
    if (f->store_var >= 0)
        write_var(z, (uint8_t)f->store_var, value);
}

static void branch(zm *z, int condition)
{
    uint8_t b = fetch_b(z);
    int32_t offset = b & 0x3f;
    if (!(b & 0x40)) {
        offset = (offset << 8) | fetch_b(z);
        if (offset & 0x2000)
            offset -= 0x4000;
    }
    if (((b & 0x80) != 0) != (condition != 0))
        return;
    if (offset == 0 || offset == 1)
        do_return(z, (uint16_t)offset);
    else
        z->pc = (uint32_t)((int32_t)z->pc + offset - 2);
}

static void call(zm *z, const uint16_t *ops, int n, int store_var)
{
    uint32_t addr = 2u * ops[0];
    if (addr == 0) {
        if (store_var >= 0)
            write_var(z, (uint8_t)store_var, 0);
        return;
    }
    if (z->frame_count >= ZM_MAX_FRAMES) {
        fail(z, "call stack overflow");
        return;
    }
    zm_frame *f = &z->frames[z->frame_count++];
    f->return_pc = z->pc;
    f->store_var = (int16_t)store_var;
    f->stack_base = (uint16_t)z->sp;
    f->num_locals = rb(z, addr);
    f->num_args = (uint8_t)(n - 1);
    if (f->num_locals > 15) {
        fail(z, "bad routine header");
        return;
    }
    addr++;
    for (int i = 0; i < f->num_locals; i++, addr += 2)
        f->locals[i] = (i + 1 < n) ? ops[i + 1] : rw(z, addr);
    z->pc = addr;
}

/* ---- text --------------------------------------------------------------- */

typedef void (*sink_fn)(zm *z, void *user, int zscii);

static uint32_t decode_text(zm *z, uint32_t addr, sink_fn sink, void *user,
                            int allow_abbrev)
{
    int shift = 0;          /* alphabet for the next character */
    int abbrev = 0;         /* pending abbreviation bank (1..3) */
    int escape = 0, esc_hi = 0;

    for (int guard = 0; guard < 65536; guard++) {
        uint16_t w = rw(z, addr);
        addr += 2;
        for (int k = 2; k >= 0; k--) {
            int c = (w >> (5 * k)) & 31;
            if (abbrev) {
                uint32_t a = 2u * rw(z, z->abbreviations +
                                        2u * (uint32_t)(32 * (abbrev - 1) + c));
                if (allow_abbrev)
                    decode_text(z, a, sink, user, 0);
                abbrev = 0;
            } else if (escape == 1) {
                esc_hi = c;
                escape = 2;
            } else if (escape == 2) {
                sink(z, user, (esc_hi << 5) | c);
                escape = 0;
            } else if (c == 0) {
                sink(z, user, ' ');
                shift = 0;
            } else if (c <= 3) {
                abbrev = c;
                shift = 0;
            } else if (c == 4 || c == 5) {
                shift = c - 3;
            } else if (shift == 2 && c == 6) {
                escape = 1;
                shift = 0;
            } else {
                char ch = alphabet[shift][c - 6];
                sink(z, user, ch == '\n' ? 13 : ch);
                shift = 0;
            }
        }
        if (w & 0x8000)
            break;
    }
    return addr;
}

static void output_char(zm *z, int zscii)
{
    if (z->stream3_depth > 0) {
        int d = z->stream3_depth - 1;
        uint16_t t = z->stream3_table[d];
        wb(z, t + 2u + z->stream3_pos[d], (uint8_t)(zscii == 13 ? 13 : zscii));
        z->stream3_pos[d]++;
        return;
    }
    if (zscii == 0)
        return;
    z->host.print(z->host.ctx, zscii);
}

static void sink_output(zm *z, void *user, int zscii)
{
    (void)user;
    output_char(z, zscii);
}

static uint32_t print_text(zm *z, uint32_t addr)
{
    return decode_text(z, addr, sink_output, 0, 1);
}

static void print_num(zm *z, int16_t value)
{
    char digits[8];
    int n = 0;
    int32_t v = value;
    if (v < 0) {
        output_char(z, '-');
        v = -v;
    }
    do {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        output_char(z, digits[--n]);
}

/* ---- objects ------------------------------------------------------------ */

static uint32_t obj_addr(const zm *z, uint16_t o)
{
    return z->objects + 2u * OBJ_DEFAULTS + OBJ_SIZE * (uint32_t)(o - 1);
}

static uint8_t obj_parent(zm *z, uint16_t o) { return o ? rb(z, obj_addr(z, o) + 4) : 0; }
static uint8_t obj_sibling(zm *z, uint16_t o) { return o ? rb(z, obj_addr(z, o) + 5) : 0; }
static uint8_t obj_child(zm *z, uint16_t o) { return o ? rb(z, obj_addr(z, o) + 6) : 0; }
static void set_parent(zm *z, uint16_t o, uint8_t v) { wb(z, obj_addr(z, o) + 4, v); }
static void set_sibling(zm *z, uint16_t o, uint8_t v) { wb(z, obj_addr(z, o) + 5, v); }
static void set_child(zm *z, uint16_t o, uint8_t v) { wb(z, obj_addr(z, o) + 6, v); }

static uint32_t prop_table(zm *z, uint16_t o)
{
    return rw(z, obj_addr(z, o) + 7);
}

static void remove_obj(zm *z, uint16_t o)
{
    if (!o)
        return;
    uint8_t p = obj_parent(z, o);
    if (!p)
        return;
    uint8_t next = obj_sibling(z, o);
    if (obj_child(z, p) == o) {
        set_child(z, p, next);
    } else {
        uint8_t c = obj_child(z, p);
        for (int guard = 0; c && guard < 256; guard++) {
            if (obj_sibling(z, c) == o) {
                set_sibling(z, c, next);
                break;
            }
            c = obj_sibling(z, c);
        }
    }
    set_parent(z, o, 0);
    set_sibling(z, o, 0);
}

static void insert_obj(zm *z, uint16_t o, uint16_t dest)
{
    if (!o || !dest)
        return;
    remove_obj(z, o);
    set_sibling(z, o, obj_child(z, dest));
    set_child(z, dest, (uint8_t)o);
    set_parent(z, o, (uint8_t)dest);
}

static int test_attr(zm *z, uint16_t o, uint16_t a)
{
    if (!o || a > 31)
        return 0;
    return (rb(z, obj_addr(z, o) + a / 8) & (0x80 >> (a % 8))) != 0;
}

static void set_attr(zm *z, uint16_t o, uint16_t a, int on)
{
    if (!o || a > 31)
        return;
    uint32_t addr = obj_addr(z, o) + a / 8;
    uint8_t mask = (uint8_t)(0x80 >> (a % 8));
    wb(z, addr, on ? (uint8_t)(rb(z, addr) | mask) : (uint8_t)(rb(z, addr) & ~mask));
}

/* Address of the size byte of the first property. */
static uint32_t first_prop(zm *z, uint16_t o)
{
    uint32_t t = prop_table(z, o);
    return t + 1u + 2u * rb(z, t);
}

/* Address of the size byte of property p of o, or 0. */
static uint32_t find_prop(zm *z, uint16_t o, uint16_t p)
{
    if (!o)
        return 0;
    uint32_t a = first_prop(z, o);
    for (int guard = 0; guard < 64; guard++) {
        uint8_t sb = rb(z, a);
        if (!sb)
            return 0;
        if ((sb & 31) == p)
            return a;
        a += 2u + (sb >> 5);
    }
    return 0;
}

static uint16_t get_prop(zm *z, uint16_t o, uint16_t p)
{
    uint32_t a = find_prop(z, o, p);
    if (!a)
        return rw(z, z->objects + 2u * (p - 1u));
    return (rb(z, a) >> 5) == 0 ? rb(z, a + 1) : rw(z, a + 1);
}

static void put_prop(zm *z, uint16_t o, uint16_t p, uint16_t v)
{
    uint32_t a = find_prop(z, o, p);
    if (!a) {
        fail(z, "put_prop on a missing property");
        return;
    }
    if ((rb(z, a) >> 5) == 0)
        wb(z, a + 1, (uint8_t)v);
    else
        ww(z, a + 1, v);
}

static uint16_t get_next_prop(zm *z, uint16_t o, uint16_t p)
{
    if (!o)
        return 0;
    uint32_t a;
    if (p == 0) {
        a = first_prop(z, o);
    } else {
        a = find_prop(z, o, p);
        if (!a) {
            fail(z, "get_next_prop on a missing property");
            return 0;
        }
        a += 2u + (rb(z, a) >> 5);
    }
    return rb(z, a) & 31;
}

/* ---- status line -------------------------------------------------------- */

typedef struct {
    char *buf;
    int len, cap;
} text_buf;

static void sink_buffer(zm *z, void *user, int zscii)
{
    (void)z;
    text_buf *t = (text_buf *)user;
    if (t->len < t->cap - 1 && zscii >= 32 && zscii < 127)
        t->buf[t->len++] = (char)zscii;
}

static void show_status(zm *z)
{
    char name[80];
    text_buf t = {name, 0, (int)sizeof(name)};
    uint16_t loc = rw(z, z->globals);
    if (loc)
        decode_text(z, prop_table(z, loc) + 1, sink_buffer, &t, 1);
    name[t.len] = '\0';
    if (z->host.status)
        z->host.status(z->host.ctx, name, (int16_t)rw(z, z->globals + 2),
                       (int16_t)rw(z, z->globals + 4),
                       (rb(z, H_FLAGS1) & 0x02) != 0);
}

/* ---- input: dictionary lookup and tokenising ---------------------------- */

static void encode_word(const uint8_t *s, int len, uint16_t out[2])
{
    uint8_t zc[12];
    int n = 0;
    for (int i = 0; i < len && n < 6; i++) {
        uint8_t c = s[i];
        if (c >= 'a' && c <= 'z') {
            zc[n++] = (uint8_t)(c - 'a' + 6);
            continue;
        }
        int found = -1;
        for (int k = 1; k < 26; k++)
            if ((uint8_t)alphabet[2][k] == c)
                found = k;
        if (found >= 0) {
            zc[n++] = 5;
            zc[n++] = (uint8_t)(found + 6);
        } else {
            zc[n++] = 5;
            zc[n++] = 6;
            zc[n++] = (uint8_t)(c >> 5);
            zc[n++] = (uint8_t)(c & 31);
        }
    }
    while (n < 6)
        zc[n++] = 5;
    out[0] = (uint16_t)((zc[0] << 10) | (zc[1] << 5) | zc[2]);
    out[1] = (uint16_t)(0x8000 | (zc[3] << 10) | (zc[4] << 5) | zc[5]);
}

static uint16_t lookup_word(zm *z, const uint8_t *s, int len)
{
    uint16_t key[2];
    encode_word(s, len, key);
    uint32_t d = z->dictionary;
    uint32_t entries = d + 1u + rb(z, d);
    uint8_t entry_len = rb(z, entries);
    int16_t count = (int16_t)rw(z, entries + 1);
    uint32_t first = entries + 3u;
    if (count < 0)
        count = (int16_t)-count;
    if (entry_len < 4)
        return 0;
    for (int i = 0; i < count; i++) {
        uint32_t e = first + (uint32_t)i * entry_len;
        if (rw(z, e) == key[0] && rw(z, e + 2) == key[1])
            return (uint16_t)e;
    }
    return 0;
}

static int is_separator(zm *z, uint8_t c)
{
    uint8_t n = rb(z, z->dictionary);
    for (uint8_t i = 0; i < n; i++)
        if (rb(z, z->dictionary + 1u + i) == c)
            return 1;
    return 0;
}

static void tokenise(zm *z)
{
    uint32_t text = z->text_buffer + 1u;
    uint32_t parse = z->parse_buffer;
    int max_words = rb(z, parse);
    int words = 0;
    uint32_t i = 0;
    uint8_t word[80];

    while (words < max_words) {
        while (rb(z, text + i) == ' ')
            i++;
        uint8_t c = rb(z, text + i);
        if (c == 0)
            break;
        uint32_t start = i;
        int len;
        if (is_separator(z, c)) {
            len = 1;
            i++;
        } else {
            while ((c = rb(z, text + i)) != 0 && c != ' ' && !is_separator(z, c))
                i++;
            len = (int)(i - start);
        }
        int n = len < (int)sizeof(word) ? len : (int)sizeof(word);
        for (int k = 0; k < n; k++)
            word[k] = rb(z, text + start + (uint32_t)k);
        uint32_t entry = parse + 2u + 4u * (uint32_t)words;
        ww(z, entry, lookup_word(z, word, n));
        wb(z, entry + 2, (uint8_t)len);
        wb(z, entry + 3, (uint8_t)(start + 1));
        words++;
    }
    wb(z, parse + 1, (uint8_t)words);
}

int zm_input_max(const zm *z)
{
    int max = rb(z, z->text_buffer) - 1;
    return max < 0 ? 0 : max;
}

void zm_input(zm *z, const char *line, int len)
{
    if (z->status != ZM_WAIT_INPUT)
        return;
    int max = zm_input_max(z);
    int n = 0;
    for (int i = 0; i < len && n < max; i++) {
        uint8_t c = (uint8_t)line[i];
        if (c >= 'A' && c <= 'Z')
            c = (uint8_t)(c - 'A' + 'a');
        if (c < 32 || c > 126)
            continue;
        wb(z, z->text_buffer + 1u + (uint32_t)n, c);
        n++;
    }
    wb(z, z->text_buffer + 1u + (uint32_t)n, 0);
    tokenise(z);
    if (z->status == ZM_WAIT_INPUT)
        z->status = ZM_RUNNING;
}

/* ---- random numbers ----------------------------------------------------- */

static uint32_t next_random(zm *z)
{
    uint32_t x = z->rng ? z->rng : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    z->rng = x;
    return x;
}

static uint16_t do_random(zm *z, int16_t range)
{
    if (range < 0) {
        z->rng_sequential = -range < 1000;
        z->rng_seq_max = -range;
        z->rng_seq_next = 0;
        z->rng = (uint32_t)(-range) * 2654435761u;
        return 0;
    }
    if (range == 0) {
        z->rng_sequential = 0;
        z->rng = z->host.entropy ? z->host.entropy(z->host.ctx) : 12345u;
        return 0;
    }
    if (z->rng_sequential) {
        z->rng_seq_next = z->rng_seq_next % z->rng_seq_max + 1;
        return (uint16_t)((z->rng_seq_next - 1) % range + 1);
    }
    return (uint16_t)(next_random(z) % (uint32_t)range + 1u);
}

/* ---- save / restore ----------------------------------------------------- */

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

#define SAVE_HEADER 32u

/* Layout: "ZPS5" | release, serial[6], checksum | pc | sp | frames |
 * dynamic memory | stack | frames. */
static uint32_t serialise(zm *z)
{
    uint8_t *b = z->save_buf;
    uint32_t n = SAVE_HEADER;
    b[0] = 'Z'; b[1] = 'P'; b[2] = 'S'; b[3] = '5';
    copy_bytes(b + 4, z->story + 2, 2);          /* release */
    copy_bytes(b + 6, z->story + 0x12, 6);       /* serial */
    copy_bytes(b + 12, z->story + H_CHECKSUM, 2);
    b[14] = b[15] = 0;
    put32(b + 16, z->save_branch_pc);
    put32(b + 20, z->sp);
    put32(b + 24, z->frame_count);
    put32(b + 28, z->dyn_size);
    copy_bytes(b + n, z->mem, z->dyn_size);
    n += z->dyn_size;
    for (uint32_t i = 0; i < z->sp; i++, n += 2) {
        b[n] = (uint8_t)(z->stack[i] >> 8);
        b[n + 1] = (uint8_t)z->stack[i];
    }
    copy_bytes(b + n, (const uint8_t *)z->frames, z->frame_count * sizeof(zm_frame));
    n += z->frame_count * (uint32_t)sizeof(zm_frame);
    return n;
}

static int deserialise(zm *z, uint32_t len)
{
    const uint8_t *b = z->save_buf;
    if (len < SAVE_HEADER || b[0] != 'Z' || b[1] != 'P' || b[2] != 'S' || b[3] != '5')
        return 0;
    for (int i = 0; i < 2; i++)
        if (b[4 + i] != z->story[2 + i] || b[12 + i] != z->story[H_CHECKSUM + i])
            return 0;
    for (int i = 0; i < 6; i++)
        if (b[6 + i] != z->story[0x12 + i])
            return 0;
    uint32_t pc = get32(b + 16), sp = get32(b + 20), frames = get32(b + 24);
    if (get32(b + 28) != z->dyn_size || sp > ZM_STACK_SIZE || frames < 1 ||
        frames > ZM_MAX_FRAMES ||
        len != SAVE_HEADER + z->dyn_size + 2u * sp + frames * (uint32_t)sizeof(zm_frame))
        return 0;

    /* keep the interpreter-owned header bytes of the running session */
    uint8_t flags2 = z->mem[H_FLAGS2 + 1];
    uint32_t n = SAVE_HEADER;
    copy_bytes(z->mem, b + n, z->dyn_size);
    z->mem[H_FLAGS2 + 1] = (uint8_t)((z->mem[H_FLAGS2 + 1] & ~0x03) | (flags2 & 0x03));
    n += z->dyn_size;
    for (uint32_t i = 0; i < sp; i++, n += 2)
        z->stack[i] = (uint16_t)((b[n] << 8) | b[n + 1]);
    copy_bytes((uint8_t *)z->frames, b + n, frames * (uint32_t)sizeof(zm_frame));
    z->sp = sp;
    z->frame_count = frames;
    z->pc = pc;
    return 1;
}

/* ---- setup -------------------------------------------------------------- */

static void reset(zm *z)
{
    copy_bytes(z->mem, z->story, z->story_len);
    for (uint32_t i = z->story_len; i < ZM_MAX_STORY; i++)
        z->mem[i] = 0;
    /* status line available, no split screen, fixed-pitch font */
    z->mem[H_FLAGS1] = (uint8_t)(z->mem[H_FLAGS1] & ~0x70);
    z->mem[H_INTERP_NUMBER] = 6; /* IBM PC, as good as any */
    z->mem[H_INTERP_VER] = 'A';
    z->mem[H_STANDARD] = 1;
    z->mem[H_STANDARD + 1] = 1;

    z->pc = rw(z, H_INITIAL_PC);
    z->sp = 0;
    z->frame_count = 1;
    z->frames[0] = (zm_frame){0, -1, 0, 0, 0, {0}};
    z->stream3_depth = 0;
    z->status = ZM_RUNNING;
}

int zm_init(zm *z, const uint8_t *story, uint32_t len, const zm_host *host)
{
    if (len < 64 || len > ZM_MAX_STORY || story[0] != 3)
        return -1;
    z->host = *host;
    z->story = story;
    z->story_len = len;
    z->error[0] = '\0';
    z->dyn_size = (uint32_t)((story[H_STATIC_MEM] << 8) | story[H_STATIC_MEM + 1]);
    z->globals = (uint32_t)((story[H_GLOBALS] << 8) | story[H_GLOBALS + 1]);
    z->objects = (uint32_t)((story[H_OBJECTS] << 8) | story[H_OBJECTS + 1]);
    z->dictionary = (uint32_t)((story[H_DICTIONARY] << 8) | story[H_DICTIONARY + 1]);
    z->abbreviations = (uint32_t)((story[H_ABBREVIATIONS] << 8) | story[H_ABBREVIATIONS + 1]);
    if (z->dyn_size < 64 || z->dyn_size > len)
        return -1;
    z->rng = host->entropy ? host->entropy(host->ctx) : 12345u;
    z->rng_sequential = 0;
    reset(z);
    return 0;
}

static int verify_checksum(zm *z)
{
    uint32_t file_len = 2u * rw(z, H_FILE_LENGTH);
    uint16_t sum = 0;
    if (file_len > z->story_len)
        return 0;
    for (uint32_t i = 0x40; i < file_len; i++)
        sum = (uint16_t)(sum + z->story[i]);
    return sum == (uint16_t)((z->story[H_CHECKSUM] << 8) | z->story[H_CHECKSUM + 1]);
}

/* ---- instruction execution ---------------------------------------------- */

static void exec_2op(zm *z, int op, uint16_t *ops, int n)
{
    uint16_t a = ops[0], b = n > 1 ? ops[1] : 0;
    int16_t sa = (int16_t)a, sb = (int16_t)b;

    switch (op) {
    case 1: { /* je */
        int eq = 0;
        for (int i = 1; i < n; i++)
            eq |= (a == ops[i]);
        branch(z, eq);
        break;
    }
    case 2: branch(z, sa < sb); break;                       /* jl */
    case 3: branch(z, sa > sb); break;                       /* jg */
    case 4: {                                                /* dec_chk */
        int16_t v = (int16_t)(read_var_indirect(z, (uint8_t)a) - 1);
        write_var_indirect(z, (uint8_t)a, (uint16_t)v);
        branch(z, v < sb);
        break;
    }
    case 5: {                                                /* inc_chk */
        int16_t v = (int16_t)(read_var_indirect(z, (uint8_t)a) + 1);
        write_var_indirect(z, (uint8_t)a, (uint16_t)v);
        branch(z, v > sb);
        break;
    }
    case 6: branch(z, obj_parent(z, a) == b); break;        /* jin */
    case 7: branch(z, (a & b) == b); break;                  /* test */
    case 8: store(z, a | b); break;                          /* or */
    case 9: store(z, a & b); break;                          /* and */
    case 10: branch(z, test_attr(z, a, b)); break;           /* test_attr */
    case 11: set_attr(z, a, b, 1); break;                    /* set_attr */
    case 12: set_attr(z, a, b, 0); break;                    /* clear_attr */
    case 13: write_var_indirect(z, (uint8_t)a, b); break;    /* store */
    case 14: insert_obj(z, a, b); break;                     /* insert_obj */
    case 15: store(z, rw(z, (uint16_t)(a + 2u * b))); break; /* loadw */
    case 16: store(z, rb(z, (uint16_t)(a + b))); break;      /* loadb */
    case 17: store(z, get_prop(z, a, b)); break;             /* get_prop */
    case 18: {                                               /* get_prop_addr */
        uint32_t p = find_prop(z, a, b);
        store(z, p ? (uint16_t)(p + 1) : 0);
        break;
    }
    case 19: store(z, get_next_prop(z, a, b)); break;        /* get_next_prop */
    case 20: store(z, (uint16_t)(sa + sb)); break;           /* add */
    case 21: store(z, (uint16_t)(sa - sb)); break;           /* sub */
    case 22: store(z, (uint16_t)(sa * sb)); break;           /* mul */
    case 23:                                                 /* div */
        if (sb == 0) { fail(z, "division by zero"); break; }
        store(z, (uint16_t)(sa / sb));
        break;
    case 24:                                                 /* mod */
        if (sb == 0) { fail(z, "division by zero"); break; }
        store(z, (uint16_t)(sa % sb));
        break;
    default:
        fail(z, "unknown 2OP opcode");
    }
}

static void exec_1op(zm *z, int op, uint16_t a)
{
    switch (op) {
    case 0: branch(z, a == 0); break;                        /* jz */
    case 1: {                                                /* get_sibling */
        uint8_t o = obj_sibling(z, a);
        store(z, o);
        branch(z, o != 0);
        break;
    }
    case 2: {                                                /* get_child */
        uint8_t o = obj_child(z, a);
        store(z, o);
        branch(z, o != 0);
        break;
    }
    case 3: store(z, obj_parent(z, a)); break;               /* get_parent */
    case 4:                                                  /* get_prop_len */
        store(z, a ? (uint16_t)((rb(z, a - 1u) >> 5) + 1) : 0);
        break;
    case 5:                                                  /* inc */
        write_var_indirect(z, (uint8_t)a, (uint16_t)(read_var_indirect(z, (uint8_t)a) + 1));
        break;
    case 6:                                                  /* dec */
        write_var_indirect(z, (uint8_t)a, (uint16_t)(read_var_indirect(z, (uint8_t)a) - 1));
        break;
    case 7: print_text(z, a); break;                         /* print_addr */
    case 9: remove_obj(z, a); break;                         /* remove_obj */
    case 10:                                                 /* print_obj */
        if (a)
            print_text(z, prop_table(z, a) + 1);
        break;
    case 11: do_return(z, a); break;                         /* ret */
    case 12: z->pc = (uint32_t)((int32_t)z->pc + (int16_t)a - 2); break; /* jump */
    case 13: print_text(z, 2u * a); break;                   /* print_paddr */
    case 14: store(z, read_var_indirect(z, (uint8_t)a)); break; /* load */
    case 15: store(z, (uint16_t)~a); break;                  /* not */
    default:
        fail(z, "unknown 1OP opcode");
    }
}

static void exec_0op(zm *z, int op)
{
    switch (op) {
    case 0: do_return(z, 1); break;                          /* rtrue */
    case 1: do_return(z, 0); break;                          /* rfalse */
    case 2: z->pc = print_text(z, z->pc); break;             /* print */
    case 3:                                                  /* print_ret */
        z->pc = print_text(z, z->pc);
        output_char(z, 13);
        do_return(z, 1);
        break;
    case 4: break;                                           /* nop */
    case 5: {                                                /* save */
        z->save_branch_pc = z->pc;
        uint32_t len = serialise(z);
        int ok = z->host.save && z->host.save(z->host.ctx, z->save_buf, len);
        branch(z, ok);
        break;
    }
    case 6: {                                                /* restore */
        uint32_t len = 0;
        if (z->host.restore &&
            z->host.restore(z->host.ctx, z->save_buf, sizeof(z->save_buf), &len) &&
            deserialise(z, len)) {
            branch(z, 1); /* continue as if the save had just succeeded */
        } else {
            branch(z, 0);
        }
        break;
    }
    case 7: reset(z); break;                                 /* restart */
    case 8: do_return(z, pop(z)); break;                     /* ret_popped */
    case 9: pop(z); break;                                   /* pop */
    case 10: z->status = ZM_QUIT; break;                     /* quit */
    case 11: output_char(z, 13); break;                      /* new_line */
    case 12: show_status(z); break;                          /* show_status */
    case 13: branch(z, verify_checksum(z)); break;           /* verify */
    default:
        fail(z, "unknown 0OP opcode");
    }
}

static void exec_var(zm *z, int op, uint16_t *ops, int n)
{
    switch (op) {
    case 0: call(z, ops, n, fetch_b(z)); break;              /* call */
    case 1: ww(z, (uint16_t)(ops[0] + 2u * ops[1]), ops[2]); break; /* storew */
    case 2: wb(z, (uint16_t)(ops[0] + ops[1]), (uint8_t)ops[2]); break; /* storeb */
    case 3: put_prop(z, ops[0], ops[1], ops[2]); break;      /* put_prop */
    case 4:                                                  /* sread */
        show_status(z);
        z->text_buffer = ops[0];
        z->parse_buffer = ops[1];
        z->status = ZM_WAIT_INPUT;
        break;
    case 5: output_char(z, ops[0]); break;                   /* print_char */
    case 6: print_num(z, (int16_t)ops[0]); break;            /* print_num */
    case 7: store(z, do_random(z, (int16_t)ops[0])); break;  /* random */
    case 8: push(z, ops[0]); break;                          /* push */
    case 9: {                                                /* pull */
        uint16_t v = pop(z);
        write_var_indirect(z, (uint8_t)ops[0], v);
        break;
    }
    case 10: case 11: break;                                 /* split/set_window */
    case 19: {                                               /* output_stream */
        int16_t s = (int16_t)ops[0];
        if (s == 3 && z->stream3_depth < 16) {
            z->stream3_table[z->stream3_depth] = ops[1];
            z->stream3_pos[z->stream3_depth] = 0;
            z->stream3_depth++;
        } else if (s == -3 && z->stream3_depth > 0) {
            int d = --z->stream3_depth;
            ww(z, z->stream3_table[d], z->stream3_pos[d]);
        }
        break;
    }
    case 20: case 21: break;                                 /* input_stream, sound */
    default:
        fail(z, "unknown VAR opcode");
    }
}

static uint16_t read_operand(zm *z, int type)
{
    switch (type) {
    case 0: return fetch_w(z);
    case 1: return fetch_b(z);
    default: return read_var(z, fetch_b(z));
    }
}

static void step(zm *z)
{
    uint8_t op = fetch_b(z);
    uint16_t ops[4];
    int n = 0;

    if (op < 0x80) {
        ops[0] = (op & 0x40) ? read_var(z, fetch_b(z)) : fetch_b(z);
        ops[1] = (op & 0x20) ? read_var(z, fetch_b(z)) : fetch_b(z);
        exec_2op(z, op & 0x1f, ops, 2);
    } else if (op < 0xc0) {
        int type = (op >> 4) & 3;
        if (type == 3) {
            exec_0op(z, op & 0x0f);
        } else {
            ops[0] = read_operand(z, type);
            exec_1op(z, op & 0x0f, ops[0]);
        }
    } else {
        uint8_t types = fetch_b(z);
        for (int i = 0; i < 4; i++) {
            int t = (types >> (6 - 2 * i)) & 3;
            if (t == 3)
                break;
            ops[n++] = read_operand(z, t);
        }
        if (op < 0xe0)
            exec_2op(z, op & 0x1f, ops, n);
        else
            exec_var(z, op & 0x1f, ops, n);
    }
}

zm_status zm_run(zm *z, uint32_t max_steps)
{
    for (uint32_t i = 0; i < max_steps && z->status == ZM_RUNNING; i++)
        step(z);
    return z->status;
}

#pragma clang attribute pop
