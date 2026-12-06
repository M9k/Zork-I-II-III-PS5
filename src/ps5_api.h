/*
 * zork-I-II-III-ps5 - Sony system library prototypes used by the app.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The public PS5 payload SDK ships link stubs for these libraries but no
 * headers, so the few functions we need are declared here.
 */

#ifndef ZORK_I_II_III_PS5_PS5_API_H
#define ZORK_I_II_III_PS5_PS5_API_H

#include <stddef.h>
#include <stdint.h>

/* ---- libkernel ---------------------------------------------------------- */

size_t sceKernelGetDirectMemorySize(void);
int sceKernelAllocateDirectMemory(int64_t search_start, int64_t search_end,
                                  size_t length, size_t alignment,
                                  int memory_type, int64_t *physical_address);
int sceKernelMapDirectMemory(void **address, size_t length, int protection,
                             int flags, int64_t physical_address,
                             size_t alignment);
int sceKernelReleaseDirectMemory(int64_t physical_address, size_t length);

/* An event queue is an opaque handle. */
typedef void *SceKernelEqueue;
int sceKernelCreateEqueue(SceKernelEqueue *queue, const char *name);
int sceKernelDeleteEqueue(SceKernelEqueue queue);
int sceKernelWaitEqueue(SceKernelEqueue queue, void *events, int max_events,
                        int *received, unsigned int *timeout_us);

int sceKernelUsleep(unsigned int microseconds);
int sceKernelSendNotificationRequest(int device, void *request, size_t size,
                                     int blocking);
uint64_t sceKernelGetProcessTime(void); /* microseconds */

/* File access (FreeBSD open flags), used for saved games. */
#define SCE_KERNEL_O_RDONLY 0x0000
#define SCE_KERNEL_O_WRONLY 0x0001
#define SCE_KERNEL_O_APPEND 0x0008
#define SCE_KERNEL_O_CREAT  0x0200
#define SCE_KERNEL_O_TRUNC  0x0400
int sceKernelOpen(const char *path, int flags, int mode);
int64_t sceKernelRead(int fd, void *buf, size_t size);
int64_t sceKernelWrite(int fd, const void *buf, size_t size);
int sceKernelClose(int fd);
int sceKernelMkdir(const char *path, int mode);

/* ---- libSceVideoOut ----------------------------------------------------- */

typedef struct {
    void *data;
    void *metadata;
    void *reserved0;
    void *reserved1;
} SceVideoOutBuffers;

typedef struct {
    uint8_t reserved[80];
} SceVideoOutBufferAttribute2;

int sceVideoOutOpen(int user_id, int bus_type, int index, const void *param);
int sceVideoOutClose(int handle);
int sceVideoOutSetFlipRate(int handle, int rate);
int sceVideoOutAddFlipEvent(SceKernelEqueue queue, int handle, void *udata);
int sceVideoOutSubmitFlip(int handle, int buffer_index, unsigned int flip_mode,
                          int64_t flip_argument);
int sceVideoOutWaitVblank(int handle);
void sceVideoOutSetBufferAttribute2(SceVideoOutBufferAttribute2 *attribute,
                                    uint64_t pixel_format, uint32_t tiling_mode,
                                    uint32_t width, uint32_t height,
                                    uint64_t option, uint32_t dcc_control,
                                    uint64_t dcc_clear_color);
int sceVideoOutRegisterBuffers2(int handle, int set_index,
                                int buffer_index_start,
                                SceVideoOutBuffers *buffers, int buffer_count,
                                SceVideoOutBufferAttribute2 *attribute,
                                int category, void *option);

/* ---- libSceSystemService ------------------------------------------------ */

int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceGetAppIdOfRunningBigApp(void);
int sceSystemServiceKillApp(int app_id, int how, int reason, int unknown);

/* ---- libSceUserService -------------------------------------------------- */

int sceUserServiceInitialize(const void *params);
int sceUserServiceGetInitialUser(int *user_id);
int sceUserServiceGetForegroundUser(int *user_id);

/* ---- libScePad ---------------------------------------------------------- */

#define SCE_PAD_BUTTON_OPTIONS  0x00000008u
#define SCE_PAD_BUTTON_UP       0x00000010u
#define SCE_PAD_BUTTON_RIGHT    0x00000020u
#define SCE_PAD_BUTTON_DOWN     0x00000040u
#define SCE_PAD_BUTTON_LEFT     0x00000080u
#define SCE_PAD_BUTTON_L2       0x00000100u
#define SCE_PAD_BUTTON_R2       0x00000200u
#define SCE_PAD_BUTTON_L1       0x00000400u
#define SCE_PAD_BUTTON_R1       0x00000800u
#define SCE_PAD_BUTTON_TRIANGLE 0x00001000u
#define SCE_PAD_BUTTON_CIRCLE   0x00002000u
#define SCE_PAD_BUTTON_CROSS    0x00004000u
#define SCE_PAD_BUTTON_SQUARE   0x00008000u
#define SCE_PAD_BUTTON_TOUCH_PAD 0x00100000u
#define SCE_PAD_INTERCEPTED     0x80000000u /* the system has the controller */

int scePadInit(void);
int scePadOpen(int user_id, int type, int index, const void *param);
int scePadGetHandle(int user_id, int type, int index);
int scePadReadState(int handle, void *data);
int scePadClose(int handle);

/* ---- libSceSysmodule ---------------------------------------------------- */

int sceSysmoduleLoadModule(uint16_t module_id);

/* ---- libSceKeyboard (USB keyboards) ------------------------------------- *
 *
 * One state record per sample, as ProsperoStore (github.com/darkxex/
 * ProsperoStore, GPL-3.0) verified it on a console. keys[] holds the USB HID
 * usages of the held keys and modifiers the HID modifier bits. */

typedef struct {
    uint64_t timestamp_us;
    uint8_t intercepted; /* the system is using the keyboard */
    uint8_t reserved0[7];
    uint8_t connected;
    uint8_t reserved1[3];
    int32_t length;
    uint32_t leds;
    uint32_t modifiers;
    uint16_t keys[16];
    uint8_t reserved2[32];
} SceKeyboardData;

_Static_assert(sizeof(SceKeyboardData) == 96, "SceKeyboardData layout");
_Static_assert(offsetof(SceKeyboardData, connected) == 0x10, "SceKeyboardData layout");
_Static_assert(offsetof(SceKeyboardData, modifiers) == 0x1c, "SceKeyboardData layout");
_Static_assert(offsetof(SceKeyboardData, keys) == 0x20, "SceKeyboardData layout");

int sceKeyboardInit(void);
int sceKeyboardOpen(int32_t user_id, int32_t type, int32_t index, const void *param);
int sceKeyboardRead(int32_t handle, SceKeyboardData *data, int32_t count);
int sceKeyboardClose(int32_t handle);

/* ---- libSceImeDialog (system text input) -------------------------------- *
 *
 * The system's text-input window: typed with a USB keyboard (in the layout
 * set in the system settings) or with the controller. Layout as in the
 * open-source OpenOrbis PS4 toolchain. */

typedef struct {
    int32_t user_id;
    int32_t type;                /* 0 default, 1 basic latin */
    uint64_t supported_languages; /* 0: all */
    int32_t enter_label;         /* 0 default */
    int32_t input_method;        /* 0 default */
    void *filter;
    uint32_t option;
    uint32_t max_text_length;
    uint16_t *input_text_buffer; /* UTF-16, max_text_length + 1 */
    float posx, posy;            /* in 1920x1080 coordinates */
    int32_t horizontal_alignment; /* 0 left, 1 center, 2 right */
    int32_t vertical_alignment;   /* 0 top, 1 center, 2 bottom */
    const uint16_t *placeholder;
    const uint16_t *title;
    int8_t reserved[16];
} SceImeDialogParam;

_Static_assert(sizeof(SceImeDialogParam) == 0x60, "SceImeDialogParam layout");

typedef struct {
    int32_t end_status; /* 0 ok, 1 canceled, 2 aborted */
    int8_t reserved[12];
} SceImeDialogResult;

#define SCE_IME_DIALOG_STATUS_NONE     0
#define SCE_IME_DIALOG_STATUS_RUNNING  1
#define SCE_IME_DIALOG_STATUS_FINISHED 2
#define SCE_IME_DIALOG_END_STATUS_OK   0

/* libSceCommonDialog: must be initialised before any system dialog. The SDK
 * has no stub for it; scripts/build-ffpfsc.sh links app/stubs/. */
#define SCE_COMMON_DIALOG_ALREADY_INITIALIZED ((int)0x80b80002)
int sceCommonDialogInitialize(void);

int sceImeDialogInit(const SceImeDialogParam *param, const void *extended);
int sceImeDialogGetStatus(void);
int sceImeDialogGetResult(SceImeDialogResult *result);
int sceImeDialogTerm(void);
int sceImeDialogAbort(void);

#endif
