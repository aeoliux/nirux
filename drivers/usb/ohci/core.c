#include <stdio.h>
#include <string.h>
#include <usb.h>
#include <unistd.h>
#include <ioport.h>

size_t ohci_initialised = 0;
uint32_t ohci_wdh_irqed = 0;

static volatile uint8_t hcca_raw[sizeof(struct ohci_hcca_t) + 255];
volatile struct ohci_hcca_t *ohci_hcca = NULL;

void ohci_calculate_hcca_addr() {
    if (!ohci_hcca) {
        ohci_hcca = (volatile struct ohci_hcca_t *) (((uword_t) hcca_raw + 255) & ~(uword_t)255);
        memset((void*) ohci_hcca, 0, sizeof(struct ohci_hcca_t));
    }
}

int ohci_port_reset(uint32_t addr, uword_t reserved[5]) {
    volatile uint32_t *ohci = (volatile uint32_t *) reserved[0];
    uint8_t port = addr & 0xff;
    size_t reg = 0x54 / 4 + port;

    ohci[reg] = 0x10;
    while (ohci[reg] & 0x10) suspend();

    ohci[reg] = 0x100000;
    msleep(10);

    uint32_t status = ohci[reg];
    return !(status & 0x3);
}

static uint8_t first_rhsc = 0;
void ohci_rhsc(volatile uint32_t *ohci) {
    uint32_t ports = ohci[0x48 / 4] & 0xff;
    for (size_t p = 0; p < ports; p++) {
        size_t reg = 0x54 / 4 + p;
        
        uint32_t stat = ohci[reg];
        uint32_t chg = stat & 0x1f0000;

        if (chg) {
            ohci[reg] = chg;
            
            if (chg & 0x10000) {
                //printf("// OHCI %u:%u - device %s (%s Mbps)\n", ohci_initialised - 1, p, (stat & 0x1) ? "attached" : "detached", (stat & 0x200) ? "1.5" : "12");
                
                struct usb_device dev = {
                    .status = stat & 0x1,
                    .addr = (USB_OHCI << 24) | (p << 16) | p,
                    .speed = (stat & 0x200) ? USB_SPEED_LOW : USB_SPEED_FULL,
                    .reserved = { (uword_t) ohci, 0 },
                    .controller = &usb_ohci
                };

                usb_interface.modctl((stat & 0x1) ? MODCTL_USB_ANNOUNCE : MODCTL_USB_DENOUNCE, &dev);
            }
        }
    }

    if (first_rhsc && ohci[0x50 / 4] & 0x20000) ohci[0x50 / 4] = 0x20000;
    first_rhsc = 1;
}

void ohci_trigger_scan(volatile uint32_t *ohci) {
    uint32_t rh = ohci[0x48 / 4];
    uint32_t ports = rh & 0xff;
    uint32_t wait = ((rh >> 8) & 0xff) * 2;
    wait = wait > 20 ? wait : 20;


    ohci[0x50 / 4] = 0x10000;
    for (size_t p = 0; p < ports; p++)
        ohci[(0x54 + p * 4) / 4] = 0x100;

    msleep(wait + 50);

    if (!first_rhsc) {
        ohci[0x14 / 4] = 0x80000040;

        ohci_rhsc(ohci);

        ohci[0xc / 4] = ~0U;
        uint32_t _ = ohci[0xc / 4];
        ohci[0x10 / 4] = 0x80000052;
    }
}

void ohci_reset(volatile uint32_t *ohci) {
    ohci_calculate_hcca_addr();

    ohci[0x14 / 4] = ~0U;
    ohci[0xc / 4] = ~0U;

    uint32_t interval = ohci[0x34 / 4];
    ohci[0x8 / 4] = 0x1;
    while (ohci[0x8 / 4] & 0x1) suspend();
    ohci[0x34 / 4] = interval;

    ohci[0x18 / 4] = (uint32_t) ohci_hcca;
    ohci[0x10 / 4] = 0x80000052;
    ohci[0x14 / 4] = 0x4;
    ohci[0x4 / 4] = 0x80;

    size_t status = (ohci[0x4 / 4] & 0xc0) == 0x80 && (ohci[0x10 / 4] & 0x80000000);
    if (status) {
        ohci_initialised = status;

        ohci_trigger_scan(ohci);
    } else
        printf("// OHCI controller - reset failure\n");
}

struct usb_controller_driver usb_ohci = {
    .name = "ohci",
    .type = USB_OHCI,
    .port_reset = ohci_port_reset,
    .control = ohci_control
};