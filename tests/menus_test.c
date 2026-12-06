/*
 * zork-I-II-III-ps5 - Checks that every word of the controller menus (src/menus.h)
 * is in the dictionary of each game it is offered in (the actions and the
 * common words in all three), so picking it never gives "I don't know the
 * word". Used by `make test`.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "menus.h"
#include "term.h"
#include "zork_stories.h"

static const uint8_t *story; /* the game being checked */
static const char *story_name;

static unsigned word_at(unsigned addr)
{
    return (unsigned)story[addr] << 8 | story[addr + 1];
}

/* Version 3 dictionary entry text: 6 Z-characters in 4 bytes. */
static void encode(const char *word, int len, uint8_t out[4])
{
    int z[6];
    for (int i = 0; i < 6; i++)
        z[i] = i < len ? 6 + (word[i] - 'a') : 5;
    unsigned w0 = (unsigned)(z[0] << 10 | z[1] << 5 | z[2]);
    unsigned w1 = (unsigned)(z[3] << 10 | z[4] << 5 | z[5]) | 0x8000u;
    out[0] = (uint8_t)(w0 >> 8);
    out[1] = (uint8_t)w0;
    out[2] = (uint8_t)(w1 >> 8);
    out[3] = (uint8_t)w1;
}

static int in_dictionary(const char *word, int len)
{
    unsigned dict = word_at(0x08);
    unsigned p = dict + 1 + story[dict]; /* skip the separators */
    unsigned entry_len = story[p];
    unsigned count = word_at(p + 1);
    uint8_t key[4];

    for (int i = 0; i < len; i++)
        if (word[i] < 'a' || word[i] > 'z')
            return 0;
    encode(word, len, key);
    for (unsigned i = 0; i < count; i++)
        if (memcmp(story + p + 3 + i * entry_len, key, 4) == 0)
            return 1;
    return 0;
}

/* Checks every word of every non-heading entry; returns the failures. */
static int check(const char *list)
{
    int failures = 0, entries = 0;
    const char *s = list;
    while (*s) {
        const char *end = s;
        while (*end && *end != '|')
            end++;
        entries++; /* headings take a line of the menu too */
        if (*s != '-') {
            for (const char *w = s; w < end;) {
                const char *we = w;
                while (we < end && *we != ' ')
                    we++;
                if (!in_dictionary(w, (int)(we - w))) {
                    printf("not in the %s dictionary: %.*s\n", story_name,
                           (int)(we - w), w);
                    failures++;
                }
                w = we < end ? we + 1 : we;
            }
        }
        s = *end ? end + 1 : end;
    }
    if (entries > TERM_MENU_MAX) {
        printf("too many entries for the terminal menu: %d\n", entries);
        failures++;
    }
    return failures;
}

static int check_game(const uint8_t *data, const char *name, const char *words)
{
    story = data;
    story_name = name;
    if (!in_dictionary("lamp", 4) || in_dictionary("qqqq", 4)) {
        printf("dictionary lookup is broken (%s)\n", name);
        return 1;
    }
    return check(MENU_ACTIONS_LIST) + check(words);
}

int main(void)
{
    int failures = check_game(zork1_story, "Zork I", MENU_WORDS_LIST_1) +
                   check_game(zork2_story, "Zork II", MENU_WORDS_LIST_2) +
                   check_game(zork3_story, "Zork III", MENU_WORDS_LIST_3);
    if (failures)
        return 1;
    puts("menu words ok (Zork I, II, III)");
    return 0;
}
