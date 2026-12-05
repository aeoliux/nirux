#ifdef YENTA

// Tested on real hardware - Toshiba Satellite Pro 470CDT with 3Com 3CCFE575CT via CardBus

#include <string.h>
#include <driver.h>
#include <device.h>
#include <pci.h>
#include <stdio.h>
#include <errno.h>
#include <timer.h>
#include <ioport.h>
#include <unistd.h>
#include <task.h>

volatile uint32_t *yenta_reg[4];
struct pci_cardbus_bridge yenta_bridges[4];
uint8_t yenta_card_types[4];
size_t yentas = 0;

int yenta_probe_card(uint8_t slot) {
    if (slot >= yentas)
        return -ENXIO;

    uint32_t presence = yenta_reg[slot][0x2];
    if (presence & 0x6) {
        printf("// Yenta, slot %u - empty slot or card inserted wrongly = %x\n", (uint32_t) slot, (presence >> 1) & 2);
        yenta_card_types[slot] = 0;
        return 0;
    }

    yenta_card_types[slot] = (presence & (1 << 5)) ? 32 : 16;
    printf("// Yenta, slot %u - detected %u-bit %s card\n", (uint32_t) slot, (uint32_t) yenta_card_types[slot], yenta_card_types[slot] == 16 ? "PCMCIA" : "CardBus");
    if (yenta_card_types[slot] == 16 || !(presence & 0x800)) {
        printf("// Yenta, slot %u - 5V-only and PCMCIA card are unsupported. Aborting...\n", (uint32_t) slot);
        return -ENOSUP;
    }

    uint32_t vol = yenta_reg[slot][0x4];
    vol &= ~0x77;
    vol |= 0x30;
    yenta_reg[slot][0x4] = vol;

    uword_t timeout = timer_elapsed + 400;
    while (timeout >= timer_elapsed && !(yenta_reg[slot][0x2] & 0x8)) suspend();

    if (!(yenta_reg[slot][0x2] & 0x8)) {
        printf("// Yenta, slot %u - power-up timeout\n", (uint32_t) slot);
        yenta_reg[slot][0x4] &= ~0x77;
        yenta_card_types[slot] = 0;
        return -EIO;
    }

    pci_refresh_field(&yenta_bridges[slot], 0x3e);
    yenta_bridges[slot].bridge_ctrl |= 0x40;
    pci_set_field(&yenta_bridges[slot], 0x3e);
    msleep(20);
    yenta_bridges[slot].bridge_ctrl &= ~0x40;
    pci_set_field(&yenta_bridges[slot], 0x3e);
    msleep(20);

    return yenta_card_types[slot];
}

void yenta_configure(struct pci_cardbus_bridge *crd) {
    pci_refresh_field(crd, 0x4);
    uint32_t cmd = crd->hdr.command;
    crd->hdr.command &= ~0x7;
    pci_set_field(crd, 0x4);

    pci_refresh_field(crd, 0x18);

    crd->pci_bus = crd->bus;
    if (!crd->cardbus_bus)
        crd->cardbus_bus = 0x80 + yentas;

    if (!crd->sub_bus)
        crd->sub_bus = crd->cardbus_bus;

    pci_set_field(crd, 0x18);
    crd->hdr.command = cmd | 0x7;
    pci_set_field(crd, 0x4);

    memcpy(&yenta_bridges[yentas], crd, sizeof(struct pci_cardbus_bridge));
    yenta_reg[yentas] = (volatile uint32_t *) crd->bar[0].base;

    printf("// Yenta, slot %u - enabled bridge (pri: %x, crd: %x)\n", yentas, (uint32_t) crd->pci_bus, (uint32_t) crd->cardbus_bus);

    pci_refresh_field(crd, 4);
    printf("// Yenta, slot %u - cmd = %x, status = %x\n", yentas++, (uint32_t) crd->hdr.command, (uint32_t) crd->hdr.status);

    yenta_probe_card(yentas - 1);
}

#endif
