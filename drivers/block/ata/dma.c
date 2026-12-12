#include <ata.h>
#include <pci.h>
#include <errno.h>
#include <kmem.h>
#include <ioport.h>
#include <stdio.h>
#include <string.h>

struct ata_prdt prdt[8] __attribute__((aligned(64)));
static volatile uint8_t in_dma = 0;

static inline void set_prdt(struct ata_controller *bus, size_t index, uint8_t *dma_buf, uint16_t expect, uint8_t last) {
    prdt[index].addr = (uint32_t) dma_buf;
    prdt[index].count = expect;
    prdt[index].flags = last ? 0x8000 : 0x0;
}

static ssize_t ata_dma_perform(struct ata_controller *bus, uint8_t drive, uint8_t dma_command, uint8_t *dst, size_t expect, uint8_t command, uint32_t lba, size_t nsec) {
    while (bus->curindma || in_dma) suspend();
    
    uint8_t semi_dma = 0;
    uint8_t *dma_buf = dst;
    if ((uword_t) dst & 0x1) {
        semi_dma = 1;
        
        if (!bus->dma_buf) {
            bus->dma_buf = kalloc(64 * 1024 / meminfo.pagesize);
            if (!bus->dma_buf)
                return -ENOMEM;
        }

        dma_buf = bus->dma_buf;
    }

    in_dma = 1;
    bus->curindma = dma_command == 0x8 ? 0x8 : 0x1;

    size_t done = 0;
    while (expect > 0) {
        size_t n = expect % (64 * 1024);
        if (semi_dma && !dma_command)
            memcpy(dma_buf, ((uint8_t *) dst) + done, n);

        set_prdt(bus, 0, dma_buf, n & 0xffff, 1);

        outb(bus->dma + 0, 0x0);
        outl(bus->dma + 4, (uint32_t) prdt);
        outb(bus->dma + 0, dma_command);
        outb(bus->dma + 2, (inb(bus->dma + 2) & 0x60) | 0x6);

        ata_pio_lba_command(bus, drive, NULL, 0, command, lba, (n + 511) / 512);

        outb(bus->dma + 0, dma_command | 0x1);

        while (!bus->irq_status) suspend();
        bus->irq_status &= ~0x500;

        if (bus->irq_status) {
            printf("// ata io=%x ct=%x dma=%x - DMA error, status=%x\n", bus->io, bus->ct, bus->dma, bus->irq_status);
            return -EIO;
        }

        bus->irq_status = 0;
        
        if (semi_dma && dma_command == 0x8)
            memcpy(((uint8_t *) dst) + done, dma_buf, n);

        expect -= n;
        done += n;
    }

    bus->curindma = 0;
    in_dma = 0;

    return done;
}

ssize_t ata_dma_read(struct ata_controller *bus, uint8_t drive, uint8_t *dst, uint32_t lba, size_t nsec) {
    return ata_dma_perform(bus, drive, 0x8, dst, nsec * 512, ATA_READ_DMA, lba, nsec);
}

ssize_t ata_dma_write(struct ata_controller *bus, uint8_t drive, uint8_t *dst, uint32_t lba, size_t nsec) {
    return ata_dma_perform(bus, drive, 0x0, dst, nsec * 512, ATA_WRITE_DMA, lba, nsec);
}