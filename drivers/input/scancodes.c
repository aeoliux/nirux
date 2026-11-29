#include <input.h>

const uint8_t input_set1_normal[128] = {
    [0x01] = KEY_ESC,
    [0x02] = '1',  [0x03] = '2',  [0x04] = '3',  [0x05] = '4',  [0x06] = '5',
    [0x07] = '6',  [0x08] = '7',  [0x09] = '8',  [0x0A] = '9',  [0x0B] = '0',
    [0x0C] = '-',  [0x0D] = '=',  [0x0E] = '\b', [0x0F] = '\t',

    [0x10] = 'q',  [0x11] = 'w',  [0x12] = 'e',  [0x13] = 'r',  [0x14] = 't',
    [0x15] = 'y',  [0x16] = 'u',  [0x17] = 'i',  [0x18] = 'o',  [0x19] = 'p',
    [0x1A] = '[',  [0x1B] = ']',  [0x1C] = '\n', [0x1D] = KEY_LCTRL,

    [0x1E] = 'a',  [0x1F] = 's',  [0x20] = 'd',  [0x21] = 'f',  [0x22] = 'g',
    [0x23] = 'h',  [0x24] = 'j',  [0x25] = 'k',  [0x26] = 'l',  [0x27] = ';',
    [0x28] = '\'', [0x29] = '`',  [0x2A] = KEY_LSHIFT, [0x2B] = '\\',

    [0x2C] = 'z',  [0x2D] = 'x',  [0x2E] = 'c',  [0x2F] = 'v',  [0x30] = 'b',
    [0x31] = 'n',  [0x32] = 'm',  [0x33] = ',',  [0x34] = '.',  [0x35] = '/',
    [0x36] = KEY_RSHIFT, [0x37] = '*', [0x38] = KEY_LALT, [0x39] = ' ',
    [0x3A] = KEY_CAPS,

    [0x3B] = KEY_F1,  [0x3C] = KEY_F2,  [0x3D] = KEY_F3,  [0x3E] = KEY_F4,
    [0x3F] = KEY_F5,  [0x40] = KEY_F6,  [0x41] = KEY_F7,  [0x42] = KEY_F8,
    [0x43] = KEY_F9,  [0x44] = KEY_F10, [0x45] = KEY_NUMLOCK, [0x46] = KEY_SCRLOCK,

    // Keypad (navigation when NumLock is off; swap to '7'..'0','.' if NumLock is on)
    [0x47] = KEY_HOME, [0x48] = KEY_UP,   [0x49] = KEY_PGUP, [0x4A] = '-',
    [0x4B] = KEY_LEFT, [0x4C] = '5',      [0x4D] = KEY_RIGHT,[0x4E] = '+',
    [0x4F] = KEY_END,  [0x50] = KEY_DOWN, [0x51] = KEY_PGDN, [0x52] = KEY_INS,
    [0x53] = KEY_DEL,

    [0x56] = '\\', // Extra ISO 102-key next to Left Shift (often '<' on EU layouts)
    [0x57] = KEY_F11, [0x58] = KEY_F12,
};

// Shifted Scancode Set 1 -> ASCII / special byte
const uint8_t input_set1_shift[128] = {
    [0x01] = KEY_ESC,
    [0x02] = '!',  [0x03] = '@',  [0x04] = '#',  [0x05] = '$',  [0x06] = '%',
    [0x07] = '^',  [0x08] = '&',  [0x09] = '*',  [0x0A] = '(',  [0x0B] = ')',
    [0x0C] = '_',  [0x0D] = '+',  [0x0E] = '\b', [0x0F] = '\t',

    [0x10] = 'Q',  [0x11] = 'W',  [0x12] = 'E',  [0x13] = 'R',  [0x14] = 'T',
    [0x15] = 'Y',  [0x16] = 'U',  [0x17] = 'I',  [0x18] = 'O',  [0x19] = 'P',
    [0x1A] = '{',  [0x1B] = '}',  [0x1C] = '\n', [0x1D] = KEY_LCTRL,

    [0x1E] = 'A',  [0x1F] = 'S',  [0x20] = 'D',  [0x21] = 'F',  [0x22] = 'G',
    [0x23] = 'H',  [0x24] = 'J',  [0x25] = 'K',  [0x26] = 'L',  [0x27] = ':',
    [0x28] = '"',  [0x29] = '~',  [0x2A] = KEY_LSHIFT, [0x2B] = '|',

    [0x2C] = 'Z',  [0x2D] = 'X',  [0x2E] = 'C',  [0x2F] = 'V',  [0x30] = 'B',
    [0x31] = 'N',  [0x32] = 'M',  [0x33] = '<',  [0x34] = '>',  [0x35] = '?',
    [0x36] = KEY_RSHIFT, [0x37] = '*', [0x38] = KEY_LALT, [0x39] = ' ',
    [0x3A] = KEY_CAPS,

    [0x3B] = KEY_F1,  [0x3C] = KEY_F2,  [0x3D] = KEY_F3,  [0x3E] = KEY_F4,
    [0x3F] = KEY_F5,  [0x40] = KEY_F6,  [0x41] = KEY_F7,  [0x42] = KEY_F8,
    [0x43] = KEY_F9,  [0x44] = KEY_F10, [0x45] = KEY_NUMLOCK, [0x46] = KEY_SCRLOCK,

    // Keypad digits (also usable when NumLock is active)
    [0x47] = '7',  [0x48] = '8',  [0x49] = '9',  [0x4A] = '-',
    [0x4B] = '4',  [0x4C] = '5',  [0x4D] = '6',  [0x4E] = '+',
    [0x4F] = '1',  [0x50] = '2',  [0x51] = '3',  [0x52] = '0',
    [0x53] = '.',

    [0x56] = '|',
    [0x57] = KEY_F11, [0x58] = KEY_F12,
};

// 0xE0-prefixed extended Scancode Set 1 -> ASCII / special byte
const uint8_t input_set1_e0[128] = {
    [0x1C] = '\n',      // Keypad Enter
    [0x1D] = KEY_RCTRL,
    [0x35] = '/',       // Keypad /
    [0x37] = KEY_PRTSC,
    [0x38] = KEY_RALT,
    [0x47] = KEY_HOME,  [0x48] = KEY_UP,   [0x49] = KEY_PGUP,
    [0x4B] = KEY_LEFT,                     [0x4D] = KEY_RIGHT,
    [0x4F] = KEY_END,   [0x50] = KEY_DOWN, [0x51] = KEY_PGDN,
    [0x52] = KEY_INS,   [0x53] = KEY_DEL,
    [0x5B] = KEY_LSUPER,[0x5C] = KEY_RSUPER,
};