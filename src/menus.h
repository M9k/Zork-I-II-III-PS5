/*
 * zork-I-II-III-ps5 - The controller's word menus (L1 and R1).
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * '|'-separated entries; an entry starting with '-' is a category heading,
 * shown but never selected. They are char arrays, not tables of pointers
 * (see the note at the top of main.c).
 *
 * The actions and the R1 menu's directions and words are common to the
 * three games; the "Things" at the end of R1 are each game's own.
 * tests/menus_test.c checks every word against the dictionary of each game
 * it is offered in, so picking one never gives "I don't know the word".
 * Kept short enough to fit on screen.
 */

#ifndef ZORK_I_II_III_PS5_MENUS_H
#define ZORK_I_II_III_PS5_MENUS_H

/* L1: what to do */
#define MENU_ACTIONS_TITLE "Actions"
#define MENU_ACTIONS_LIST \
    "-Look|look|examine|read|search|inventory|"                          \
    "-Objects|take|drop|put|open|close|give|throw|"                      \
    "-Use|turn on|turn off|move|push|tie|unlock|fill|pour|eat|drink|"    \
    "-Fight|attack|kill|"                                                \
    "-Game|again|wait|score|diagnose|save|restore|quit|y|verbose|brief"

/* R1: where to go and what to name; the things differ per game */
#define MENU_WORDS_TITLE "Places, words"
#define MENU_WORDS_COMMON \
    "-Directions|north|south|east|west|northeast|northwest|southeast|"     \
    "southwest|up|down|in|out|"                                            \
    "-Moving|go|enter|exit|climb|board|launch|"                            \
    "-Words|with|on|to|from|under|all|it|and|except|"

/* Zork I */
#define MENU_WORDS_LIST_1 MENU_WORDS_COMMON                                \
    "-Things|lamp|sword|knife|leaflet|mailbox|window|rug|door|egg|rope|"   \
    "sack|bottle|water|garlic|torch|boat|troll|thief"

/* Zork II */
#define MENU_WORDS_LIST_2 MENU_WORDS_COMMON                                \
    "-Things|lamp|sword|key|door|unicorn|dragon|princess|wizard|wand|"     \
    "balloon|basket|cake|bucket|robot|lizard|menhir|cerberus|newspaper"

/* Zork III */
#define MENU_WORDS_LIST_3 MENU_WORDS_COMMON                                \
    "-Things|lamp|sword|key|door|staff|bread|torch|rope|cloak|hood|"       \
    "amulet|ring|chest|boat|man|figure|mirror|table"

#endif
