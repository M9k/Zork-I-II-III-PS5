/*
 * zork-I-II-III-ps5 - A small Z-machine (version 3) interpreter.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Platform independent: no libc and no Sony calls. The host gives the
 * interpreter a story file and a few callbacks, then alternates between
 * zm_run() (execute until the game waits for a command) and zm_input()
 * (hand over the line the player typed).
 */

#ifndef ZORK_I_II_III_PS5_ZMACHINE_H
#define ZORK_I_II_III_PS5_ZMACHINE_H

#include <stdint.h>

#define ZM_MAX_STORY  (128u * 1024u) /* version 3 limit */
#define ZM_STACK_SIZE 1024u
#define ZM_MAX_FRAMES 128u

typedef enum {
    ZM_RUNNING = 0,
    ZM_WAIT_INPUT, /* sread executed: call zm_input() with the player's line */
    ZM_QUIT,       /* quit opcode */
    ZM_ERROR,      /* fatal error, see zm.error */
} zm_status;

typedef struct {
    void *ctx;
    /* One ZSCII character of game output; 13 is a new line. */
    void (*print)(void *ctx, int zscii);
    /* Status line: location name and score/moves (or hours/minutes). */
    void (*status)(void *ctx, const char *location, int a, int b, int is_time);
    /* Persist / load a saved game blob. Return 1 on success. */
    int (*save)(void *ctx, const uint8_t *data, uint32_t len);
    int (*restore)(void *ctx, uint8_t *data, uint32_t cap, uint32_t *len);
    /* Some entropy for the random number generator. */
    uint32_t (*entropy)(void *ctx);
} zm_host;

typedef struct {
    uint32_t return_pc;
    int16_t store_var; /* -1: discard the result */
    uint8_t num_locals;
    uint8_t num_args;
    uint16_t stack_base;
    uint16_t locals[15];
} zm_frame;

typedef struct {
    zm_host host;
    const uint8_t *story;
    uint32_t story_len;
    zm_status status;
    char error[96];

    uint8_t mem[ZM_MAX_STORY];
    uint32_t pc;
    uint16_t stack[ZM_STACK_SIZE];
    uint32_t sp;
    zm_frame frames[ZM_MAX_FRAMES];
    uint32_t frame_count; /* frames[0] is the main routine */

    /* header values */
    uint32_t dyn_size, globals, objects, dictionary, abbreviations;

    /* pending sread */
    uint16_t text_buffer, parse_buffer;
    /* restore re-enters at the branch of the save instruction */
    uint32_t save_branch_pc;

    /* output stream 3 (redirect to a table), nestable */
    uint16_t stream3_table[16];
    uint16_t stream3_pos[16];
    int stream3_depth;

    uint32_t rng;
    int rng_sequential, rng_seq_max, rng_seq_next;

    uint8_t save_buf[ZM_MAX_STORY + ZM_STACK_SIZE * 2u +
                     ZM_MAX_FRAMES * sizeof(zm_frame) + 64u];
} zm;

/* Load a story (copied into zm.mem). Returns 0 or -1 if it is not V3. */
int zm_init(zm *z, const uint8_t *story, uint32_t len, const zm_host *host);

/* Execute up to max_steps instructions; returns the new status. */
zm_status zm_run(zm *z, uint32_t max_steps);

/* Maximum number of characters the pending sread accepts. */
int zm_input_max(const zm *z);

/* Complete the pending sread with a line of ASCII text (no newline). */
void zm_input(zm *z, const char *line, int len);

#endif
