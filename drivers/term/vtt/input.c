#include <input.h>
#include <vtt.h>
#include <ioport.h>
#include <device.h>
#include <task.h>
#include <fbdev.h>

void vtt_feed_byte(uint8_t byte) {
    static uint8_t e0 = 0, caps = 0, ctrl = 0, shift = 0, alt = 0;

    struct nirux_vtt *vtt = vtt_ptrs[vtt_current];

    if (byte == 0xe0) { e0 = 1; return; }

    uint8_t code = byte & 0x7f, status = !(byte & 0x80), ch = 0;
    ch = e0 ? input_set1_e0[code] : (shift ? input_set1_shift[code] : input_set1_normal[code]);
    e0 = 0;

    switch (ch) {
        case KEY_LCTRL:
        case KEY_RCTRL:
            ctrl = status;
            return;
        case KEY_CAPS:
            caps = !caps;
            return;
        case KEY_RSHIFT:
        case KEY_LSHIFT:
            shift = status;
            return;
    }

    if (!status || vtt->input_index > 1023) return;

    if (caps && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
        ch ^= 0x20;

    if (ctrl && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
        ch &= 0x1F;

    if (!(vtt->flags & VTT_UNECHOED))
        vtt_buffer_append_str(vtt, VGA_ENTRY_COLOR(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK), &ch, 1, 1);

    vtt->input[vtt->input_index++] = ch;
}

int vtt_input_collector() {
    while (!is_device_node_set(1, 0)) suspend();

    thread_exit(input_interface.ioctl(1, 0, IOINPSETAC, vtt_feed_byte));
}