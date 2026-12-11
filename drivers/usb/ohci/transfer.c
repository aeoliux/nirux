#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <usb.h>
#include <kmem.h>
#include <errno.h>
#include <ioport.h>

static volatile struct ohci_ed *ed = NULL;
static volatile struct ohci_td *td = NULL;

volatile uint8_t ohci_controlled = 0;

static int ohci_control_await(volatile uint32_t *ohci, uint8_t port) {
    uint32_t current = ohci_wdh_irqed;

    ohci[0x20 / 4] = (uint32_t) ed;
    ohci[0x4 / 4] |= 0x10;
    ohci[0x8 / 4] = 0x2;

    while (current == ohci_wdh_irqed) suspend();

    ohci[0x4 / 4] &= ~0x10;
    ohci[0x24 / 4] = 0x0;

    return 0;
}

int ohci_control(uint32_t addr, uword_t reserved[5], uint8_t usbaddr, uint8_t speed, size_t mps, uint64_t setup, uint8_t in, void *buf, size_t n) {
    volatile uint32_t *ohci = (volatile uint32_t *) reserved[0];
    uint8_t port = addr & 0xff;

    while (ohci_controlled) suspend();
    ohci_controlled = 1;

    if (!ed) {
        ed = kalloc(1);
        if (!ed) return -ENOMEM;

        td = (struct ohci_td *) &ed[1];
    }

    ohci[0x4 / 4] &= ~0x10;
    ohci[0x24 / 4] = 0x0;

    td[0].ctrl = 0x2000000 | 0xE00000 | 0xF0000000;
    td[0].cbp = (uint32_t) &setup;
    td[0].bufend = td[0].cbp + 7;
    td[0].nexttd = (uint32_t) &td[1];

    size_t queued = n, current_td = 1;
    uint32_t direction = in ? 0x140000 : 0x80000;
    for (size_t i = 0; i < n; i += 4096) {
        size_t length = (queued >= 4096) ? 4096 : queued;

        td[current_td].ctrl = (!i ? 0x3000000 : 0) | direction | 0xE00000 | 0xF0000000;
        td[current_td].cbp = (uint32_t) (buf + i);
        td[current_td].bufend = td[current_td].cbp + length - 1;
        td[current_td].nexttd = (uint32_t) &td[current_td + 1];

        current_td++;
        queued -= length;
    }

    direction = in ? 0x80000 : 0x100000;
    memset((void *) &td[current_td], 0, 2 * sizeof(struct ohci_td));
    td[current_td].ctrl = 0xF0000000 | direction | 0x3000000;
    td[current_td].nexttd = (uint32_t) &td[current_td + 1];

    ed->ctrl = usbaddr | ((speed == USB_SPEED_LOW) ? 0x2000 : 0) | (mps << 16);
    ed->tailp = (uint32_t) &td[current_td + 1];
    ed->headp = ((uint32_t) td) & ~0x3;
    ed->nexted = 0;

    ohci_control_await(ohci, port);

    ohci_controlled = 0;
    return 0;
}
