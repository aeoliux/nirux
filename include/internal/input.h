#pragma once

#include <stdint.h>
#include <driver.h>
#include <device.h>

enum nirux_input_ioctl {
    IOINPSETAC = 0xffff
};

enum nirux_input_device_type {
    INPUT_KYBRD = 0x1,
    INPUT_MOUSE = 0x2,
    INPUT_INAUX = 0x4,
};

struct nirux_input_driver {
    char name[DRVNAMLEN + 1];

    int (*initialise)();
    ssize_t (*ask)(void *dev, const void *buf, size_t n);
} __attribute__((__packed__));

struct nirux_input_device {
    uint16_t type;
    uint8_t *fifo;
    size_t *fifo_i;
    size_t fifosiz;
    void (*action)(uint8_t byte);
    struct nirux_input_driver *drv;
} __attribute__((__packed__));

extern struct nirux_interface_driver input_interface;

extern struct nirux_input_device input_kybrd_fifo[16];
extern struct nirux_input_device input_mouse_fifo[16];
extern struct nirux_input_device input_inaux_fifo[16];

extern struct nirux_input_driver input_ps2pc;


enum SPECIAL_KEYS {
    // ESC
    KEY_ESC = 0x1b,

    // Function keys
    KEY_F1 = 0x80, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
    KEY_F7,        KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,

    // Navigation & editing
    KEY_UP = 0x90, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
    KEY_HOME,      KEY_END,  KEY_PGUP, KEY_PGDN,
    KEY_INS,       KEY_DEL,

    // Modifiers & locks
    KEY_LSHIFT = 0xa0, KEY_RSHIFT,
    KEY_LCTRL,         KEY_RCTRL,
    KEY_LALT,          KEY_RALT,
    KEY_CAPS,          KEY_NUMLOCK, KEY_SCRLOCK,
    KEY_LSUPER,        KEY_RSUPER,  KEY_PRTSC,
};
extern const uint8_t input_set1_normal[128];
extern const uint8_t input_set1_shift[128];
extern const uint8_t input_set1_e0[128];