/*
 * zork-I-II-III-ps5 - Host-side driver for the interpreter: plays the story on a
 * terminal, reading commands from stdin. Used by `make test`.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usage: zork_cli <story.z3> [save-file]   (commands on stdin)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zmachine.h"

static zm vm;
static const char *save_path = "build/test.sav";

static void print(void *ctx, int c)
{
    (void)ctx;
    putchar(c == 13 ? '\n' : c);
}

static void status(void *ctx, const char *loc, int a, int b, int is_time)
{
    (void)ctx;
    (void)is_time;
    fprintf(stderr, "[status] %s | %d/%d\n", loc, a, b);
}

static int save(void *ctx, const uint8_t *data, uint32_t len)
{
    (void)ctx;
    FILE *f = fopen(save_path, "wb");
    if (!f)
        return 0;
    int ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

static int restore(void *ctx, uint8_t *data, uint32_t cap, uint32_t *len)
{
    (void)ctx;
    FILE *f = fopen(save_path, "rb");
    if (!f)
        return 0;
    *len = (uint32_t)fread(data, 1, cap, f);
    fclose(f);
    return *len > 0;
}

static uint32_t entropy(void *ctx)
{
    (void)ctx;
    return 42; /* deterministic for tests */
}

int main(int argc, char **argv)
{
    static uint8_t story[ZM_MAX_STORY];
    if (argc < 2)
        return 2;
    if (argc > 2)
        save_path = argv[2];
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 2;
    size_t len = fread(story, 1, sizeof(story), f);
    fclose(f);

    zm_host host = {0, print, status, save, restore, entropy};
    if (zm_init(&vm, story, (uint32_t)len, &host) < 0) {
        fprintf(stderr, "not a version 3 story\n");
        return 1;
    }
    char line[256];
    for (;;) {
        zm_status s = zm_run(&vm, 1000000);
        if (s == ZM_WAIT_INPUT) {
            if (!fgets(line, sizeof(line), stdin))
                return 0;
            line[strcspn(line, "\r\n")] = 0;
            printf("%s\n", line);
            zm_input(&vm, line, (int)strlen(line));
        } else if (s == ZM_QUIT) {
            printf("\n[quit]\n");
            return 0;
        } else if (s == ZM_ERROR) {
            printf("\n[error] %s at pc 0x%x\n", vm.error, vm.pc);
            return 1;
        }
    }
}
