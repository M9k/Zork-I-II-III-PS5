/*
 * zork-I-II-III-ps5 - Zork I, II and III on the PS5 as a native app, typed
 * with a USB keyboard or the controller.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The app opens on a game picker (launcher.c): three cards, chosen
 * with the controller or the keyboard. The games themselves are the original
 * Zork I, II and III story files, compiled from the Infocom ZIL sources
 * (github.com/historicalsource/zork1, zork2 and zork3, MIT license) and
 * embedded at build time. They run on our own Z-machine interpreter
 * (zmachine.c) and are shown on a text terminal (term.c). Each game saves
 * to its own file.
 *
 * A USB keyboard is read through the system keyboard library
 * (libSceKeyboard), as ProsperoStore does it (github.com/darkxex/
 * ProsperoStore, GPL-3.0): the module is loaded at start-up, then up to four
 * keyboards are opened, and their keys go through keymap.c (US layout)
 * into the game's own line editor. With the controller, commands are built
 * from word menus (menus.h); Square or the touchpad opens the system's text
 * box (libSceImeDialog) and its on-screen keyboard.
 *
 * Only libkernel and the Sce* system libraries are used, no libc: the app
 * runs on the boilerplate's minimal runtime.
 *
 * Native app constraint: no initialised `const` data holding pointers
 * (tables of strings or function pointers). Those go to .data.rel.ro, which
 * the pinned boilerplate's converter lays out wrongly, producing an eboot the
 * console refuses to start. scripts/build-ffpfsc.sh checks for it.
 */

#include <stddef.h>
#include <stdint.h>

#include "keymap.h"
#include "launcher.h"
#include "menus.h"
#include "ps5_api.h"
#include "term.h"
#include "zmachine.h"
#include "zork_stories.h"

int getpid(void);
int kill(int pid, int signal);
static void append(char *out, int *pos, const char *s);
static void remember_game(int game);

/* Keep the compiler from turning loops into libc calls (memset/memcpy),
 * which the native app runtime may not export. */
#pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)

#define FRAME_BYTES        0x1000000u /* one tiled 1920x1080 RGBA8 frame fits */
#define VIDEO_MEMORY_BYTES (FRAME_BYTES * 2u)
#define VIDEO_MEMORY_ALIGN 0x200000u
#define MEMORY_TYPE_WC     3          /* write-combined, GPU visible */
#define MAP_PROT_CPU_GPU   0x33       /* CPU read/write + GPU read/write */
#define PIXEL_FORMAT_RGBA8_SRGB 0x8000000022000000ull
#define FLIP_MODE_VSYNC    1

#define STEPS_PER_FRAME    200000u    /* Z-machine instructions per frame */
#define EXIT_HOLD_FRAMES   120        /* hold OPTIONS for 2 s to exit */
#define KBD_SCAN_FRAMES    180        /* look for new keyboards every 3 s */
#define PAD_REPEAT_DELAY   20         /* frames before a held D-pad repeats */
#define PAD_REPEAT_RATE    4          /* frames between repeats */

/* The controller's word menus (menus.h): char arrays, not tables of
 * pointers (see the top note). */
#define MENU_NONE    0
#define MENU_ACTIONS 1 /* L1 */
#define MENU_WORDS   2 /* R1 */
static const char g_menu_actions[] = MENU_ACTIONS_LIST;
static const char g_menu_words_1[] = MENU_WORDS_LIST_1;
static const char g_menu_words_2[] = MENU_WORDS_LIST_2;
static const char g_menu_words_3[] = MENU_WORDS_LIST_3;

#define IME_LANGUAGE_ENGLISH_US 0x00000004ull

#define SAVE_DIR    "/data/zork-I-II-III-ps5"
/* one save file per game, never shared: SAVE_DIR "/zork1.sav", zork2, zork3 */
#define LOG_PATH    SAVE_DIR "/log.txt"
#define STEP_PATH   SAVE_DIR "/step.txt"
#define LAST_GAME_PATH SAVE_DIR "/last_game.txt" /* "1", "2" or "3" */

#define KEYBOARD_MODULE   0x0106 /* libSceKeyboard, for sceSysmoduleLoadModule */
#define IME_DIALOG_MODULE 0x0096 /* libSceImeDialog */
#define IME_OPEN_FRAMES   60     /* the text box may take up to 1 s to show */
#define KBD_SLOTS       4
#define HID_CAPS_LOCK   0x39
#define HID_Q           0x14

typedef struct {
    int video;
    int pad;
    int user;
    int64_t phys_addr;
    void *memory;
    SceKernelEqueue flip_queue;
    void *frames[2];

    int ime_open;      /* the system text box is on screen */
    int ime_disabled;  /* crashed last time, or unavailable */
    int ime_step_pending;
    int ime_frames;    /* frames since it was opened */
    int ime_request;   /* Square / touchpad: open it when the game waits */

    int kbd_ready;     /* libSceKeyboard loaded and initialised */
    int kbd_handles[KBD_SLOTS];
    SceKeyboardData kbd_state[KBD_SLOTS]; /* last sample of each keyboard */
    int kbd_scans;
    int kbd_reads;
    int kbd_active;    /* a keyboard is plugged in */
    keymap_repeat repeat;
    int caps_lock;

    uint32_t pad_previous;
    int options_frames;
    int dpad_frames;   /* how long the D-pad has been held, for repeat */
    int menu;          /* MENU_* shown by the terminal */

    /* last save kept in memory too, in case the file can't be written;
     * only ever restored into the game that made it */
    uint32_t ram_save_len;
    int ram_save_game;

    int game;          /* 0..2 while playing Zork I/II/III, -1: game picker */
    int game_request;  /* 1..3: the picker chose a game, start it */
    char save_path[48];
} app_t;

static app_t g_app = {.video = -1, .pad = -1, .user = -1, .game = -1,
                      .ram_save_game = -1, .kbd_handles = {-1, -1, -1, -1}};
static launcher g_launcher;

static zm g_vm;
static term g_term;
static uint8_t g_ram_save[sizeof(g_vm.save_buf)];

/* ---- Small helpers ------------------------------------------------------ */

static void append(char *out, int *pos, const char *s)
{
    while (*s)
        out[(*pos)++] = *s++;
}

static void append_hex(char *out, int *pos, uint32_t v)
{
    append(out, pos, "0x");
    for (int i = 7; i >= 0; i--)
        out[(*pos)++] = "0123456789abcdef"[(v >> (4 * i)) & 15u];
}

static void format_int(char *out, int *pos, int value)
{
    char digits[8];
    int n = 0;
    if (value < 0) {
        out[(*pos)++] = '-';
        value = -value;
    }
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && n < 7);
    while (n)
        out[(*pos)++] = digits[--n];
}

static int starts_with(const char *s, const char *prefix)
{
    while (*prefix)
        if (*s++ != *prefix++)
            return 0;
    return 1;
}

static void write_file(const char *path, const char *text, int append_mode)
{
    int len = 0;
    while (text[len])
        len++;
    sceKernelMkdir(SAVE_DIR, 0777); /* fails harmlessly if it exists */
    int fd = sceKernelOpen(path,
                           SCE_KERNEL_O_WRONLY | SCE_KERNEL_O_CREAT |
                               (append_mode ? SCE_KERNEL_O_APPEND : SCE_KERNEL_O_TRUNC),
                           0666);
    if (fd < 0)
        return;
    sceKernelWrite(fd, text, (size_t)len);
    sceKernelClose(fd);
}

/* ---- Notifications and log ---------------------------------------------- */

typedef struct {
    uint8_t reserved[45];
    char message[3075];
} notify_request_t;

static notify_request_t g_notify;

/* The little pop-up at the top right. */
static void notify(const char *msg)
{
    size_t i = 0;
    for (; msg[i] && i < sizeof(g_notify.message) - 1; i++)
        g_notify.message[i] = msg[i];
    g_notify.message[i] = '\0';
    sceKernelSendNotificationRequest(0, &g_notify, sizeof(g_notify), 0);
}

/* A line in LOG_PATH, which survives a crash. */
static void log_line(const char *text)
{
    write_file(LOG_PATH, text, 1);
    write_file(LOG_PATH, "\n", 1);
}

/* "<what>: 0x<code>" */
static void log_code(const char *what, int code)
{
    char line[160];
    int n = 0;
    while (*what && n < 140)
        line[n++] = *what++;
    append(line, &n, ": ");
    append_hex(line, &n, (uint32_t)code);
    line[n] = '\0';
    log_line(line);
}

/* ---- Crash guard -------------------------------------------------------- *
 *
 * The keyboard and text-box libraries aren't documented, and on firmware
 * 10.01 earlier attempts crashed the app. Before a risky call its name goes
 * to STEP_PATH ("ime: ..." or "keyboard: ..."), and "ok" after it. If the
 * app dies in between, the next launch finds the name there and skips that
 * library (logging why); the launch after that tries again. */

static void guard_step(const char *step)
{
    write_file(STEP_PATH, step, 0);
}

/* Returns the step the previous run died in ("" if none) in buf. */
static void guard_check(char *buf, int cap)
{
    buf[0] = '\0';
    int fd = sceKernelOpen(STEP_PATH, SCE_KERNEL_O_RDONLY, 0);
    if (fd < 0)
        return;
    int64_t n = sceKernelRead(fd, buf, (size_t)(cap - 1));
    sceKernelClose(fd);
    buf[n > 0 ? n : 0] = '\0';
    if (starts_with(buf, "ok") || starts_with(buf, "skipped")) {
        buf[0] = '\0';
        guard_step("ok");
        return;
    }
    char line[160];
    int k = 0;
    append(line, &k, "skipped after a crash in ");
    for (int i = 0; buf[i] && k < 150; i++)
        line[k++] = buf[i];
    line[k] = '\0';
    log_line("[guard] the last run stopped during a system library call;");
    log_line("[guard] it is skipped this time (the next launch retries)");
    log_line(line);
    guard_step(line);
}

/* ---- Video -------------------------------------------------------------- */

/* Shows "Zork: <what> failed (0x<code>)" and logs it. */
static int video_fail(const char *what, int code)
{
    char msg[160];
    int n = 0;
    append(msg, &n, "Zork: ");
    append(msg, &n, what);
    append(msg, &n, " failed (");
    append_hex(msg, &n, (uint32_t)code);
    msg[n++] = ')';
    msg[n] = '\0';
    notify(msg);
    write_file(LOG_PATH, msg, 1);
    write_file(LOG_PATH, "\n", 1);
    return -1;
}

static int video_init(app_t *app)
{
    SceVideoOutBuffers buffers[2];
    SceVideoOutBufferAttribute2 attribute;
    uint8_t *bytes = (uint8_t *)&attribute;
    int r;

    for (size_t i = 0; i < sizeof(attribute); i++)
        bytes[i] = 0;

    app->video = sceVideoOutOpen(0xff, 0, 0, NULL);
    if (app->video < 0)
        return video_fail("sceVideoOutOpen", app->video);

    size_t pool = sceKernelGetDirectMemorySize();
    r = sceKernelAllocateDirectMemory(0, (int64_t)pool, VIDEO_MEMORY_BYTES,
                                      VIDEO_MEMORY_ALIGN, MEMORY_TYPE_WC,
                                      &app->phys_addr);
    if (r < 0)
        return video_fail("direct memory allocation", r);
    r = sceKernelMapDirectMemory(&app->memory, VIDEO_MEMORY_BYTES,
                                 MAP_PROT_CPU_GPU, 0, app->phys_addr,
                                 VIDEO_MEMORY_ALIGN);
    if (r < 0) {
        app->memory = NULL;
        return video_fail("direct memory mapping", r);
    }

    app->frames[0] = app->memory;
    app->frames[1] = (uint8_t *)app->memory + FRAME_BYTES;
    for (int i = 0; i < 2; i++) {
        term_clear_frame(app->frames[i], FRAME_BYTES);
        buffers[i] = (SceVideoOutBuffers){app->frames[i], NULL, NULL, NULL};
    }

    r = sceKernelCreateEqueue(&app->flip_queue, "zork-I-II-III-ps5 flip");
    if (r < 0)
        return video_fail("flip queue creation", r);
    r = sceVideoOutAddFlipEvent(app->flip_queue, app->video, NULL);
    if (r < 0)
        return video_fail("flip event setup", r);

    sceVideoOutSetFlipRate(app->video, 0); /* 60 Hz */
    sceVideoOutSetBufferAttribute2(&attribute, PIXEL_FORMAT_RGBA8_SRGB, 0,
                                   TERM_FRAME_WIDTH, TERM_FRAME_HEIGHT, 0, 0, 0);
    r = sceVideoOutRegisterBuffers2(app->video, 0, 0, buffers, 2, &attribute,
                                    0, NULL);
    if (r < 0)
        return video_fail("buffer registration", r);
    return 0;
}

static void video_wait_flip(app_t *app)
{
    uint64_t event[8]; /* room for one kevent, whatever its exact size */
    int received = 0;
    sceKernelWaitEqueue(app->flip_queue, event, 1, &received, NULL);
}

static void video_shutdown(app_t *app)
{
    if (app->video >= 0) {
        sceVideoOutClose(app->video);
        app->video = -1;
    }
    if (app->flip_queue) {
        sceKernelDeleteEqueue(app->flip_queue);
        app->flip_queue = NULL;
    }
    if (app->memory) {
        sceKernelReleaseDirectMemory(app->phys_addr, VIDEO_MEMORY_BYTES);
        app->memory = NULL;
    }
}

/* ---- Game input helpers ------------------------------------------------- */

static void print_help(void)
{
    term_puts(&g_term,
              "\n"
              "USB keyboard: type and press Enter. PgUp/PgDn scroll, F1 shows\n"
              "this help, Ctrl+Q exits.\n"
              "Controller:\n"
              "  L1        actions menu      R1        places and words menu\n"
              "            (D-pad up/down chooses, Cross adds it, Circle closes)\n"
              "  Cross     send the command  Triangle  save the game\n"
              "  Circle    delete the last word\n"
              "  Square, Touchpad  type with the system keyboard\n"
              "  D-pad up/down, L2/R2  scroll the text\n"
              "  OPTIONS   this help (hold for 2 seconds: exit)\n"
              "SAVE/RESTORE use ",
              TERM_ATTR_HINT);
    term_puts(&g_term, g_app.save_path, TERM_ATTR_HINT);
    term_puts(&g_term,
              " (each game has its own file).\n"
              "Useful words: LOOK, INVENTORY, TAKE, DROP, OPEN, EXAMINE, READ,\n"
              "SCORE, DIAGNOSE, VERBOSE, BRIEF, QUIT.\n"
              "LICENSE: credits, license.\n",
              TERM_ATTR_HINT);
}

/* "Zork I: The Great Underground Empire, by ...; Infocom, 1980." */
static void print_title(void)
{
    term_puts(&g_term, launcher_title(g_app.game), TERM_ATTR_HINT);
    term_puts(&g_term, ": ", TERM_ATTR_HINT);
    term_puts(&g_term, launcher_subtitle(g_app.game), TERM_ATTR_HINT);
    switch (g_app.game) {
    case 0:
        term_puts(&g_term, ", by Marc Blank, Dave Lebling, Bruce Daniels and "
                           "Tim Anderson; Infocom, 1980.", TERM_ATTR_HINT);
        break;
    case 1:
        term_puts(&g_term, ", by Dave Lebling and Marc Blank; Infocom, 1981.",
                  TERM_ATTR_HINT);
        break;
    default:
        term_puts(&g_term, ", by Marc Blank and Dave Lebling; Infocom, 1982.",
                  TERM_ATTR_HINT);
        break;
    }
}

/* Shown at start-up, before the controls. */
static void print_credits(void)
{
    print_title();
    term_puts(&g_term,
              "\nCopyright (c) 2025 Microsoft. For the complete license, type "
              "\"license\".\n",
              TERM_ATTR_HINT);
}

/* The "license" command: the credits and the MIT license the story file
 * comes with, which must accompany every copy (also in assets/licenses/
 * of the app). */
static void print_license(void)
{
    term_putc(&g_term, '\n', TERM_ATTR_HINT);
    print_title();
    term_puts(&g_term,
              " ZORK is a registered trademark of Infocom, Inc.\n"
              "PS5 port and Z-machine interpreter by M9k "
              "(GPL-3.0-or-later).\n\n"
              "The original story file comes from "
              "github.com/historicalsource/zork",
              TERM_ATTR_HINT);
    term_putc(&g_term, '1' + g_app.game, TERM_ATTR_HINT);
    term_puts(&g_term, " under this license:\n\n", TERM_ATTR_HINT);
    term_puts(&g_term, zork_license, TERM_ATTR_HINT);
}

/* Is the finished line "license" (any case, spaces around it)? */
static int is_license_command(void)
{
    const char *want = "license";
    int i = 0, k = 0;
    while (i < g_term.input_len && g_term.input[i] == ' ')
        i++;
    for (; want[k]; k++, i++) {
        char c = i < g_term.input_len ? g_term.input[i] : '\0';
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != want[k])
            return 0;
    }
    while (i < g_term.input_len && g_term.input[i] == ' ')
        i++;
    return i == g_term.input_len;
}

/* Hands the line just finished with Enter to the game, or answers it
 * here when it is one of ours ("license"), then asks for the next one. */
static void send_line(void)
{
    if (g_vm.status != ZM_WAIT_INPUT)
        return;
    if (!is_license_command()) {
        zm_input(&g_vm, g_term.input, g_term.input_len);
        return;
    }
    print_license();
    term_puts(&g_term, "\n>", TERM_ATTR_TEXT);
    term_begin_input(&g_term, zm_input_max(&g_vm));
}

static void show_help(void)
{
    print_help();
    term_key(&g_term, TERM_KEY_END); /* back to the bottom to read it */
}

static void submit_command(const char *command)
{
    term_set_input(&g_term, command);
    if (term_key(&g_term, TERM_KEY_ENTER))
        send_line();
}

static void set_hint(app_t *app)
{
    term_set_hint(&g_term, app->kbd_active ? "F1 help"
                                           : "L1/R1 words  X send  O delete  [] type");
}

/* ---- Controller --------------------------------------------------------- */

static void pad_init(app_t *app)
{
    scePadInit();
    sceUserServiceInitialize(NULL); /* "already initialized" is fine */
    if (sceUserServiceGetInitialUser(&app->user) < 0 || app->user < 0)
        sceUserServiceGetForegroundUser(&app->user);
    app->pad = scePadOpen(app->user, 0, 0, NULL);
    if (app->pad < 0) /* e.g. already opened by someone else in this process */
        app->pad = scePadGetHandle(app->user, 0, 0);
}

/* Returns the button bitmask, or 0 if there is no controller or the system
 * is using it. */
static uint32_t pad_buttons(app_t *app, int64_t frame)
{
    /* ScePadData starts with the 32-bit button mask; the rest is ignored.
     * The buffer is larger than the structure on every firmware. */
    uint64_t data[64];

    if (app->pad < 0) { /* the pad service can lag behind the app's start */
        if (frame % 60 == 0)
            app->pad = scePadOpen(app->user, 0, 0, NULL);
        return 0;
    }
    data[0] = 0;
    if (scePadReadState(app->pad, data) < 0)
        return 0;
    uint32_t buttons = (uint32_t)data[0];
    return buttons & SCE_PAD_INTERCEPTED ? 0 : buttons;
}

static void menu_open(app_t *app, int which)
{
    const char *words = app->game == 0   ? g_menu_words_1
                        : app->game == 1 ? g_menu_words_2
                                         : g_menu_words_3;
    const char *list = which == MENU_ACTIONS ? g_menu_actions : words;
    char word[TERM_MENU_WORD];
    int n = 0;

    term_menu_open(&g_term, which == MENU_ACTIONS ? MENU_ACTIONS_TITLE : MENU_WORDS_TITLE);
    for (int i = 0;; i++) {
        if (list[i] == '|' || list[i] == '\0') {
            word[n] = '\0';
            term_menu_add(&g_term, word);
            n = 0;
            if (list[i] == '\0')
                break;
        } else if (n < TERM_MENU_WORD - 1) {
            word[n++] = list[i];
        }
    }
    app->menu = which;
}

static void menu_close(app_t *app)
{
    term_menu_close(&g_term);
    app->menu = MENU_NONE;
}

/* The button of the open menu closes it; the other one switches menu. */
static void menu_toggle(app_t *app, int which)
{
    if (app->menu == which)
        menu_close(app);
    else
        menu_open(app, which);
}

/* Adds the highlighted word to the command line, with spaces around it. */
static void menu_pick(app_t *app)
{
    char line[TERM_INPUT_MAX + 1];
    int n = 0;
    const char *word = term_menu_selected(&g_term);

    for (int i = 0; i < g_term.input_len; i++)
        line[n++] = g_term.input[i];
    if (n > 0 && line[n - 1] != ' ' && n < TERM_INPUT_MAX)
        line[n++] = ' ';
    while (*word && n < TERM_INPUT_MAX)
        line[n++] = *word++;
    if (n < TERM_INPUT_MAX)
        line[n++] = ' ';
    line[n] = '\0';
    term_set_input(&g_term, line);
    menu_close(app);
}

/* Deletes the last word of the command line. */
static void delete_word(void)
{
    char line[TERM_INPUT_MAX + 1];
    int n = g_term.input_len;
    while (n > 0 && g_term.input[n - 1] == ' ')
        n--;
    while (n > 0 && g_term.input[n - 1] != ' ')
        n--;
    for (int i = 0; i < n; i++)
        line[i] = g_term.input[i];
    line[n] = '\0';
    term_set_input(&g_term, line);
}

/* Returns 1 when the player asked to exit. */
static int poll_pad(app_t *app, int64_t frame)
{
    uint32_t buttons = pad_buttons(app, frame);
    uint32_t pressed = buttons & ~app->pad_previous;
    uint32_t released = app->pad_previous & ~buttons;
    app->pad_previous = buttons;

    /* OPTIONS: a tap shows the help, holding it for 2 s exits */
    if (buttons & SCE_PAD_BUTTON_OPTIONS) {
        if (++app->options_frames >= EXIT_HOLD_FRAMES)
            return 1;
    } else {
        if ((released & SCE_PAD_BUTTON_OPTIONS) && app->options_frames > 0 &&
            app->game >= 0)
            show_help();
        app->options_frames = 0;
    }
    if (app->game < 0) { /* game picker */
        if (pressed & SCE_PAD_BUTTON_LEFT)
            launcher_move(&g_launcher, -1);
        if (pressed & SCE_PAD_BUTTON_RIGHT)
            launcher_move(&g_launcher, 1);
        if (pressed & SCE_PAD_BUTTON_CROSS)
            app->game_request = g_launcher.selected + 1;
        return 0;
    }
    if (app->ime_open) /* the system text box owns the controller */
        return 0;

    /* D-pad up/down repeat while held */
    uint32_t vertical = buttons & (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_DOWN);
    uint32_t step = pressed & vertical;
    if (vertical) {
        app->dpad_frames++;
        if (app->dpad_frames >= PAD_REPEAT_DELAY &&
            (app->dpad_frames - PAD_REPEAT_DELAY) % PAD_REPEAT_RATE == 0)
            step = vertical;
    } else {
        app->dpad_frames = 0;
    }

    if (app->menu != MENU_NONE) {
        if (step & SCE_PAD_BUTTON_UP)
            term_menu_move(&g_term, -1);
        if (step & SCE_PAD_BUTTON_DOWN)
            term_menu_move(&g_term, 1);
        if (pressed & SCE_PAD_BUTTON_CROSS)
            menu_pick(app);
        else if (pressed & SCE_PAD_BUTTON_CIRCLE)
            menu_close(app);
        else if (pressed & SCE_PAD_BUTTON_L1)
            menu_toggle(app, MENU_ACTIONS);
        else if (pressed & SCE_PAD_BUTTON_R1)
            menu_toggle(app, MENU_WORDS);
        return 0;
    }

    if (step & SCE_PAD_BUTTON_UP)
        term_key(&g_term, TERM_KEY_LINE_UP);
    if (step & SCE_PAD_BUTTON_DOWN)
        term_key(&g_term, TERM_KEY_LINE_DOWN);
    if (pressed & SCE_PAD_BUTTON_L2)
        term_key(&g_term, TERM_KEY_PAGE_UP);
    if (pressed & SCE_PAD_BUTTON_R2)
        term_key(&g_term, TERM_KEY_PAGE_DOWN);

    if (!g_term.input_active || g_vm.status != ZM_WAIT_INPUT)
        return 0;
    if (pressed & SCE_PAD_BUTTON_CROSS) {
        if (term_key(&g_term, TERM_KEY_ENTER))
            send_line();
    } else if (pressed & SCE_PAD_BUTTON_TRIANGLE) {
        submit_command("save");
    } else if (pressed & SCE_PAD_BUTTON_L1) {
        menu_open(app, MENU_ACTIONS);
    } else if (pressed & SCE_PAD_BUTTON_R1) {
        menu_open(app, MENU_WORDS);
    } else if (pressed & SCE_PAD_BUTTON_CIRCLE) {
        delete_word();
    } else if (pressed & (SCE_PAD_BUTTON_SQUARE | SCE_PAD_BUTTON_TOUCH_PAD)) {
        app->ime_request = 1;
    }
    return 0;
}

/* ---- System text input (libSceImeDialog) -------------------------------- */

static uint16_t g_ime_text[TERM_INPUT_MAX + 1];
static uint16_t g_ime_title[24];

/* Readies the system dialogs and loads the text box module, at start-up
 * like ProsperoStore does. Without this sceImeDialogInit crashed the app. */
static void ime_prepare(app_t *app)
{
    guard_step("ime: sceCommonDialogInitialize");
    int r = sceCommonDialogInitialize();
    guard_step("ok");
    if (r < 0 && r != SCE_COMMON_DIALOG_ALREADY_INITIALIZED) {
        log_code("[ime] sceCommonDialogInitialize", r);
        app->ime_disabled = 1;
        return;
    }
    guard_step("ime: sceSysmoduleLoadModule");
    r = sceSysmoduleLoadModule(IME_DIALOG_MODULE);
    guard_step("ok");
    if (r < 0) {
        log_code("[ime] sceSysmoduleLoadModule", r);
        app->ime_disabled = 1;
    }
}

static void ime_open(app_t *app)
{
    SceImeDialogParam param;
    uint8_t *bytes = (uint8_t *)&param;
    char title[24];
    int tl = 0;
    append(title, &tl, launcher_title(app->game));
    append(title, &tl, " - command");
    title[tl] = '\0';
    int max = zm_input_max(&g_vm);

    if (max > TERM_COLS - 2)
        max = TERM_COLS - 2;
    if (max < 1)
        return;
    for (size_t i = 0; i < sizeof(param); i++)
        bytes[i] = 0;
    for (int i = 0; i <= TERM_INPUT_MAX; i++)
        g_ime_text[i] = 0;
    int t = 0;
    for (; title[t] && t < 23; t++)
        g_ime_title[t] = (uint16_t)title[t];
    g_ime_title[t] = 0;

    param.user_id = app->user;
    param.type = 0;                 /* default keyboard */
    param.supported_languages = IME_LANGUAGE_ENGLISH_US;
    param.max_text_length = (uint32_t)max;
    param.input_text_buffer = g_ime_text;
    param.posx = 960.0f;            /* top centre: keeps the game text visible */
    param.posy = 40.0f;
    param.horizontal_alignment = 1;
    param.vertical_alignment = 0;
    param.title = g_ime_title;

    guard_step("ime: sceImeDialogInit");
    int r = sceImeDialogInit(&param, NULL);
    if (r < 0) {
        /* maybe the position is refused: retry with the defaults */
        param.posx = 0.0f;
        param.posy = 0.0f;
        param.horizontal_alignment = 0;
        param.title = NULL;
        param.supported_languages = 0;
        int r2 = sceImeDialogInit(&param, NULL);
        if (r2 < 0) {
            log_code("sceImeDialogInit", r);
            log_code("sceImeDialogInit (default position)", r2);
            guard_step("ok");
            notify("Zork: the system keyboard can't open");
            return;
        }
    }
    guard_step("ime: sceImeDialogGetStatus");
    app->ime_open = 1;
    app->ime_step_pending = 1;
    app->ime_frames = 0;
}

static void ime_poll(app_t *app)
{
    if (!app->ime_open)
        return;
    int status = sceImeDialogGetStatus();
    app->ime_frames++;
    if (status == SCE_IME_DIALOG_STATUS_RUNNING ||
        (status == SCE_IME_DIALOG_STATUS_NONE && app->ime_frames < IME_OPEN_FRAMES)) {
        if (app->ime_step_pending) { /* it opened without crashing */
            app->ime_step_pending = 0;
            guard_step("ok");
        }
        return;
    }
    if (status != SCE_IME_DIALOG_STATUS_FINISHED) {
        log_code("sceImeDialogGetStatus", status);
        if (sceImeDialogTerm() < 0)
            return; /* the system still owns it: try again next frame */
        app->ime_open = 0;
        guard_step("ok");
        return;
    }

    SceImeDialogResult result;
    uint8_t *bytes = (uint8_t *)&result;
    for (size_t i = 0; i < sizeof(result); i++)
        bytes[i] = 0;
    guard_step("ime: sceImeDialogGetResult");
    int r = sceImeDialogGetResult(&result);
    if (sceImeDialogTerm() < 0) { /* the system still owns it */
        guard_step("ok");
        return;
    }
    app->ime_open = 0;
    guard_step("ok");
    if (r < 0) {
        log_code("sceImeDialogGetResult", r);
        return;
    }
    if (result.end_status != SCE_IME_DIALOG_END_STATUS_OK)
        return; /* cancelled */

    /* UTF-16 to ASCII: the game only knows ASCII; drop anything else */
    char command[TERM_INPUT_MAX + 1];
    int n = 0;
    for (int i = 0; g_ime_text[i] && i < TERM_INPUT_MAX; i++)
        if (g_ime_text[i] >= 32 && g_ime_text[i] < 127)
            command[n++] = (char)g_ime_text[i];
    command[n] = '\0';
    if (g_vm.status == ZM_WAIT_INPUT && g_term.input_active)
        submit_command(command);
}

/* ---- USB keyboard (libSceKeyboard + keymap.c) --------------------------- */

/* Loads and initialises the library. Done first thing at start-up, as
 * ProsperoStore does: a module can only be loaded while the app is still
 * in its starting state. */
static void keyboard_prepare(app_t *app)
{
    guard_step("keyboard: sceSysmoduleLoadModule");
    int r = sceSysmoduleLoadModule(KEYBOARD_MODULE);
    if (r < 0) {
        guard_step("ok");
        log_code("[keyboard] sceSysmoduleLoadModule", r);
        return;
    }
    guard_step("keyboard: sceKeyboardInit");
    r = sceKeyboardInit();
    guard_step("ok");
    if (r < 0) {
        log_code("[keyboard] sceKeyboardInit", r);
        return;
    }
    app->kbd_ready = 1;
}

/* Opens the keyboards in the free slots; every few seconds, so that one
 * plugged in later is found too. Only the first round is guarded. */
static void keyboard_open(app_t *app, int64_t frame)
{
    if (!app->kbd_ready || app->user < 0 || frame % KBD_SCAN_FRAMES != 0)
        return;
    int first = app->kbd_scans++ == 0;
    const uint64_t param = 0; /* a pointer to zero, not NULL */
    for (int slot = 0; slot < KBD_SLOTS; slot++) {
        if (app->kbd_handles[slot] >= 0)
            continue;
        if (first)
            guard_step("keyboard: sceKeyboardOpen");
        int h = sceKeyboardOpen(app->user, 0, slot, &param);
        if (first)
            guard_step("ok");
        if (h >= 0)
            app->kbd_handles[slot] = h;
        else if (first && slot == 0)
            log_code("[keyboard] sceKeyboardOpen", h);
    }
}

/* Collects the keys held on every open keyboard. Returns 1 if any keyboard
 * is plugged in. sceKeyboardRead only returns samples when something
 * changed, so each keyboard's last sample stands until a new one comes. */
static int keyboard_read(app_t *app, uint16_t *held, int *count,
                         uint32_t *modifiers)
{
    SceKeyboardData samples[16];
    int connected = 0;

    *count = 0;
    *modifiers = 0;
    for (int slot = 0; slot < KBD_SLOTS; slot++) {
        if (app->kbd_handles[slot] < 0)
            continue;
        int first = app->kbd_reads++ == 0;
        if (first)
            guard_step("keyboard: sceKeyboardRead");
        int n = sceKeyboardRead(app->kbd_handles[slot], samples, 16);
        if (first) {
            guard_step("ok");
            if (n < 0)
                log_code("[keyboard] sceKeyboardRead", n);
        }
        if (n > 0) { /* the newest sample says what is held now */
            const uint8_t *from = (const uint8_t *)&samples[n > 16 ? 15 : n - 1];
            uint8_t *to = (uint8_t *)&app->kbd_state[slot];
            for (size_t i = 0; i < sizeof(SceKeyboardData); i++)
                to[i] = from[i];
        } else if (n < 0) { /* unplugged or closed: forget it */
            app->kbd_state[slot].connected = 0;
        }

        const SceKeyboardData *s = &app->kbd_state[slot];
        if (!s->connected)
            continue;
        connected = 1;
        if (s->intercepted) /* the system has the keyboard (e.g. text box) */
            continue;
        *modifiers |= s->modifiers;
        for (int k = 0; k < 16 && *count < KEYMAP_MAX_HELD; k++)
            if (s->keys[k])
                held[(*count)++] = s->keys[k];
    }
    return connected;
}

/* Returns 1 when the player pressed Ctrl+Q to exit. */
static int poll_keyboard(app_t *app, int64_t frame)
{
    uint16_t held[KEYMAP_MAX_HELD], pressed[8];
    uint32_t modifiers;
    int count;

    keyboard_open(app, frame);
    int active = keyboard_read(app, held, &count, &modifiers);
    if (active != app->kbd_active) {
        app->kbd_active = active;
        app->repeat = (keymap_repeat){0};
        if (active && app->ime_open) /* typing goes to the game now */
            sceImeDialogAbort();
        set_hint(app);
    }
    if (!active)
        return 0;

    int n = keymap_update(&app->repeat, held, count, pressed, 8);
    for (int i = 0; i < n; i++) {
        if (pressed[i] == HID_Q && (modifiers & KEYMAP_MOD_CTRL))
            return 1;
        if (pressed[i] == HID_CAPS_LOCK) {
            app->caps_lock = !app->caps_lock;
            continue;
        }
        int key = keymap_translate(pressed[i], modifiers,
                                   app->caps_lock ? 0x02u : 0u);
        if (app->game < 0) { /* game picker: arrows, Enter, or 1-3 */
            if (key == TERM_KEY_LEFT || key == TERM_KEY_UP)
                launcher_move(&g_launcher, -1);
            else if (key == TERM_KEY_RIGHT || key == TERM_KEY_DOWN)
                launcher_move(&g_launcher, 1);
            else if (key == TERM_KEY_ENTER)
                app->game_request = g_launcher.selected + 1;
            else if (key >= '1' && key <= '3')
                app->game_request = key - '0';
            continue;
        }
        if (key == KEYMAP_KEY_HELP)
            show_help();
        else if (key && !app->ime_open && term_key(&g_term, key))
            send_line();
    }
    return 0;
}

static void keyboard_close(app_t *app)
{
    for (int slot = 0; slot < KBD_SLOTS; slot++)
        if (app->kbd_handles[slot] >= 0) {
            sceKeyboardClose(app->kbd_handles[slot]);
            app->kbd_handles[slot] = -1;
        }
}

/* ---- Interpreter host callbacks ----------------------------------------- */

static void host_print(void *ctx, int zscii)
{
    (void)ctx;
    term_putc(&g_term, zscii == 13 ? '\n' : zscii, TERM_ATTR_TEXT);
}

static void host_status(void *ctx, const char *location, int a, int b, int is_time)
{
    char right[40];
    int n = 0;
    (void)ctx;
    if (is_time) {
        append(right, &n, "Time: ");
        format_int(right, &n, a);
        right[n++] = ':';
        if (b < 10)
            right[n++] = '0';
        format_int(right, &n, b);
    } else {
        append(right, &n, "Score: ");
        format_int(right, &n, a);
        append(right, &n, "   Moves: ");
        format_int(right, &n, b);
    }
    right[n] = '\0';
    term_set_status(&g_term, location, right);
}

static int host_save(void *ctx, const uint8_t *data, uint32_t len)
{
    (void)ctx;
    for (uint32_t i = 0; i < len; i++)
        g_ram_save[i] = data[i];
    g_app.ram_save_len = len;
    g_app.ram_save_game = g_app.game;

    sceKernelMkdir(SAVE_DIR, 0777); /* fails harmlessly if it exists */
    int fd = sceKernelOpen(g_app.save_path,
                           SCE_KERNEL_O_WRONLY | SCE_KERNEL_O_CREAT | SCE_KERNEL_O_TRUNC,
                           0666);
    if (fd < 0) {
        char msg[96];
        int n = 0;
        append(msg, &n, "Zork: saved in memory only (can't write ");
        append(msg, &n, g_app.save_path);
        append(msg, &n, ")");
        msg[n] = '\0';
        notify(msg);
        return 1;
    }
    int64_t written = sceKernelWrite(fd, data, len);
    sceKernelClose(fd);
    if (written != (int64_t)len)
        notify("Zork: saved in memory only (write failed)");
    return 1;
}

static int host_restore(void *ctx, uint8_t *data, uint32_t cap, uint32_t *len)
{
    (void)ctx;
    int fd = sceKernelOpen(g_app.save_path, SCE_KERNEL_O_RDONLY, 0);
    if (fd >= 0) {
        int64_t n = sceKernelRead(fd, data, cap);
        sceKernelClose(fd);
        if (n > 0) {
            *len = (uint32_t)n;
            return 1;
        }
    }
    if (g_app.ram_save_len == 0 || g_app.ram_save_game != g_app.game)
        return 0; /* never another game's save */
    for (uint32_t i = 0; i < g_app.ram_save_len && i < cap; i++)
        data[i] = g_ram_save[i];
    *len = g_app.ram_save_len;
    return 1;
}

static uint32_t host_entropy(void *ctx)
{
    (void)ctx;
    uint64_t t = sceKernelGetProcessTime();
    return (uint32_t)(t ^ (t >> 32)) | 1u;
}

/* ---- Exit --------------------------------------------------------------- */

static void app_exit(app_t *app)
{
    if (app->ime_open)
        sceImeDialogAbort();
    keyboard_close(app);
    if (app->pad >= 0)
        scePadClose(app->pad);
    video_shutdown(app);

    /* Returning from main would crash the launch context, so ask the
     * system to close us the same way the Home menu does. */
    int app_id = sceSystemServiceGetAppIdOfRunningBigApp();
    if (app_id > 0)
        sceSystemServiceKillApp(app_id, -1, 0, 0);
    sceKernelUsleep(2 * 1000 * 1000);

    /* Fallback: terminate our own process. */
    kill(getpid(), 9 /* SIGKILL */);
    sceKernelUsleep(2 * 1000 * 1000);

    notify("Zork: close the app from the Home menu");
    for (;;)
        sceKernelUsleep(1000 * 1000);
}

/* ---- Game picker and games -------------------------------------------- */

static zm_host g_host;

/* Starts Zork I, II or III (game 0..2) on a fresh terminal. Returns 0, or
 * -1 if the story file is refused (it never should be). */
static int start_game(app_t *app, int game)
{
    const uint8_t *story;
    uint32_t story_len;
    switch (game) {
    case 0:
        story = zork1_story;
        story_len = sizeof(zork1_story);
        break;
    case 1:
        story = zork2_story;
        story_len = sizeof(zork2_story);
        break;
    default:
        story = zork3_story;
        story_len = sizeof(zork3_story);
        game = 2;
        break;
    }
    app->game = game;
    remember_game(game);

    /* SAVE_DIR "/zorkN.sav": each game has its own file */
    int n = 0;
    append(app->save_path, &n, SAVE_DIR "/zork");
    app->save_path[n++] = (char)('1' + game);
    append(app->save_path, &n, ".sav");
    app->save_path[n] = '\0';

    term_init(&g_term);
    term_set_status(&g_term, launcher_title(game), "");
    set_hint(app);
    print_credits();
    print_help();
    term_putc(&g_term, '\n', TERM_ATTR_TEXT);
    app->menu = MENU_NONE;
    for (int i = 0; i < 2; i++) { /* the picker was drawn there */
        term_clear_frame(app->frames[i], FRAME_BYTES);
        term_invalidate(&g_term, i);
    }

    /* filled in field by field: a const initialiser would be .data.rel.ro */
    g_host.ctx = NULL;
    g_host.print = host_print;
    g_host.status = host_status;
    g_host.save = host_save;
    g_host.restore = host_restore;
    g_host.entropy = host_entropy;
    if (zm_init(&g_vm, story, story_len, &g_host) < 0) {
        notify("Zork: the embedded story file is not valid");
        return -1;
    }
    return 0;
}

/* The game played last (0..2), to highlight it at the next launch; 0 if
 * none was recorded. */
static int last_game(void)
{
    char c = 0;
    int fd = sceKernelOpen(LAST_GAME_PATH, SCE_KERNEL_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int64_t n = sceKernelRead(fd, &c, 1);
    sceKernelClose(fd);
    return n == 1 && c >= '1' && c <= '3' ? c - '1' : 0;
}

static void remember_game(int game)
{
    char text[2] = {(char)('1' + game), '\0'};
    write_file(LAST_GAME_PATH, text, 0);
}

/* Back to the game picker (only if a game could not start). */
static void show_picker(app_t *app)
{
    app->menu = MENU_NONE;
    launcher_init(&g_launcher, app->game);
    app->game = -1;
}

/* ---- Main loop ---------------------------------------------------------- */

int main(void)
{
    app_t *app = &g_app;
    int quit_frames = -1;
    char crashed_in[128];

    term_init(&g_term);
    write_file(LOG_PATH, "--- new run ---\n", 1);
    guard_check(crashed_in, (int)sizeof(crashed_in));
    if (starts_with(crashed_in, "ime:"))
        app->ime_disabled = 1;
    else
        ime_prepare(app);
    if (!starts_with(crashed_in, "keyboard:"))
        keyboard_prepare(app);

    sceSystemServiceHideSplashScreen();
    launcher_init(&g_launcher, last_game());

    if (video_init(app) < 0) {
        app_exit(app);
        return 1;
    }
    pad_init(app);

    for (int64_t frame = 0;; frame++) {
        int idx = (int)(frame & 1);

        if (poll_pad(app, frame) || poll_keyboard(app, frame))
            break;

        if (app->game < 0) { /* game picker */
            if (app->game_request) {
                int game = app->game_request - 1;
                app->game_request = 0;
                if (start_game(app, game) < 0)
                    show_picker(app);
            }
        } else {
            ime_poll(app);
            if (app->ime_request && !app->ime_open) {
                app->ime_request = 0;
                if (app->ime_disabled)
                    notify("Zork: the system keyboard is off for this launch");
                else if (g_vm.status == ZM_WAIT_INPUT && g_term.input_active)
                    ime_open(app);
            }

            if (g_vm.status == ZM_RUNNING) {
                zm_status s = zm_run(&g_vm, STEPS_PER_FRAME);
                if (s == ZM_WAIT_INPUT)
                    term_begin_input(&g_term, zm_input_max(&g_vm));
                else if (s == ZM_QUIT) {
                    term_puts(&g_term, "\n[The game has ended. Closing...]\n",
                              TERM_ATTR_HINT);
                    quit_frames = 120;
                } else if (s == ZM_ERROR) {
                    term_puts(&g_term, "\n[Interpreter error: ", TERM_ATTR_HINT);
                    term_puts(&g_term, g_vm.error, TERM_ATTR_HINT);
                    term_puts(&g_term, ". Hold OPTIONS to exit.]\n", TERM_ATTR_HINT);
                    notify("Zork: interpreter error");
                }
            }
            if (quit_frames > 0 && --quit_frames == 0)
                break; /* quitting a game closes the app */
        }

        if (app->game < 0)
            launcher_render(&g_launcher, app->frames[idx], idx);
        else
            term_render(&g_term, app->frames[idx], idx);
        __asm__ volatile("sfence" ::: "memory"); /* drain write-combining */

        if (sceVideoOutSubmitFlip(app->video, idx, FLIP_MODE_VSYNC, frame) < 0) {
            notify("Zork: flip failed");
            break;
        }
        video_wait_flip(app);
    }

    app_exit(app);
    return 0;
}

#pragma clang attribute pop
