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
struct pci_cardbus_bridge *yenta_bridges[4];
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

    uint32_t prev;
    pci_refresh_field(yenta_bridges[slot], 0x3c);
    prev = yenta_bridges[slot]->bridge_ctrl;
    yenta_bridges[slot]->bridge_ctrl |= 0x40;
    pci_set_field(yenta_bridges[slot], 0x3c);
    pci_refresh_field(yenta_bridges[slot], 0x3c);
    msleep(20);
    yenta_bridges[slot]->bridge_ctrl = prev & ~0x40;
    pci_set_field(yenta_bridges[slot], 0x3c);
    pci_refresh_field(yenta_bridges[slot], 0x3c);
    msleep(100);

    size_t index = pci_devices;
    pci_probe_slot("CardBus", yenta_bridges[slot]->cardbus_bus, 0);
    if (index < pci_devices) {
        struct pci_device *pcidev = (struct pci_device *) ((uint8_t *) &pci_data[index]);

        pcidev->hdr.command &= ~0x7;
        pci_set_field(pcidev, 0x4);
        pci_refresh_field(pcidev, 0x3c);
        if (!pcidev->irq && pcidev->int_pin) {
            pcidev->irq = yenta_bridges[slot]->irq;
            pci_set_field(pcidev, 0x3c);
            pci_refresh_field(pcidev, 0x3c);

            pci_refresh_field(pcidev, 0x4);
            pcidev->hdr.command &= ~0x400;
            pci_set_field(pcidev, 0x4);
            pci_refresh_field(pcidev, 0x4);

            printf("// |-- Assigned IRQ #%u/%u\n", (uint32_t) pcidev->int_pin, (uint32_t) pcidev->irq);
        }

        uint32_t npmem = 0, pmem = 0, io = 0;
        size_t npmemsiz = 0, pmemsiz = 0, iosiz = 0;

        for (size_t i = 0; i < 6; i++) {
            struct pci_bar *bar = &pcidev->bar[i];
            pci_refresh_field(pcidev, (i * sizeof(uint32_t)) + 0x10);

            if (bar->is_io) {
                if (!io && bar->base) io = pcidev->raw_bar[i];
            } else if (bar->pref) {
                if (!pmem && bar->base) pmem = pcidev->raw_bar[i];
                pmemsiz += bar->size;
            } else {
                if (!npmem && bar->base) npmem = pcidev->raw_bar[i];
                npmemsiz += bar->size;
            }
        }

        yenta_bridges[slot]->memory[0].base = npmem;
        yenta_bridges[slot]->memory[0].limit = npmemsiz;
        yenta_bridges[slot]->memory[1].base = pmem;
        yenta_bridges[slot]->memory[1].limit = pmemsiz;
        yenta_bridges[slot]->io[0].base = io;
        yenta_bridges[slot]->io[0].limit = iosiz;
        yenta_bridges[slot]->io[1].base = 0;
        yenta_bridges[slot]->io[1].limit = 0xffff;
        for (size_t i = 0x1c; i <= 0x38; i += 4)
            pci_set_field(yenta_bridges[slot], i);

        yenta_bridges[slot]->bridge_ctrl &= ~0x100;
        yenta_bridges[slot]->bridge_ctrl |= 0x200;
        pci_set_field(yenta_bridges[slot], 0x3c);

        pcidev->hdr.command |= 0x7;
        pci_set_field(pcidev, 0x4);
    }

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
    pci_refresh_field(crd, 0x18);
    crd->hdr.command = cmd | 0x7;
    pci_set_field(crd, 0x4);

    yenta_bridges[yentas] = crd;
    yenta_reg[yentas] = (volatile uint32_t *) crd->bar[0].base;

    printf("// Yenta, slot %u - enabled bridge (pri: %x, crd: %x)\n", yentas, (uint32_t) crd->pci_bus, (uint32_t) crd->cardbus_bus);

    pci_refresh_field(crd, 4);

    yenta_probe_card(yentas++);
}

#endif
