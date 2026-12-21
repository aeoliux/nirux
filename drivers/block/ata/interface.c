#include <irq.h>
#include <errno.h>
#include <ioport.h>
#include <ata.h>
#include <block.h>
#include <pci.h>
#include <stdio.h>

size_t ata_controllers_count = 0, ata_non_native_count = 0;
uint16_t ata_non_native[8] = {
#ifdef __i386__
    ISAATA_PRIM_IO, ISAATA_PRIM_CT,
    ISAATA_SCND_IO, ISAATA_SCND_CT,
    ISAATA_THRD_IO, ISAATA_THRD_CT,
    ISAATA_FRTH_IO, ISAATA_FRTH_CT
#endif
};

struct ata_controller ata_controllers[4];

int ata_pci_probe(struct pci_device *pcidev) {
    if (ata_controllers_count >= 4)
        return -ENOMEM;

    size_t prev = ata_controllers_count;

    uint16_t val = ((uint16_t) pcidev->hdr.class << 8) | pcidev->hdr.subclass;
    if (val == PCI_IDEC) {
        uint8_t dma = pcidev->hdr.pif & 0x80;
        uint8_t native_prim = pcidev->hdr.pif & 0x2;
        uint8_t native_scnd = pcidev->hdr.pif & 0x8;

        if (native_prim && !(pcidev->hdr.pif & 0x1)) {
            pcidev->hdr.pif |= 0x1;
            pci_set_field(pcidev, 0x8);
        }

        if (native_scnd && !(pcidev->hdr.pif & 0x4)) {
            pcidev->hdr.pif |= 0x4;
            pci_set_field(pcidev, 0x8);
        }

        pcidev->hdr.command |= 0x5;
        pci_set_field(pcidev, 0x4);
        pci_refresh_field(pcidev, 0x4);
        if (!(pcidev->hdr.command & 0x5))
            dma = 0;

        uint16_t prim_io = native_prim ? pcidev->bar[0].base : ata_non_native[ata_non_native_count++];
        uint16_t prim_ct = native_prim ? pcidev->bar[1].base : ata_non_native[ata_non_native_count++];
        uint16_t scnd_io = native_scnd ? pcidev->bar[2].base : ata_non_native[ata_non_native_count++];
        uint16_t scnd_ct = native_scnd ? pcidev->bar[3].base : ata_non_native[ata_non_native_count++];
        uint16_t dma_io = dma ? pcidev->bar[4].base : 0x0;

        if (prim_io && prim_ct && (inb(prim_io + ISAATA_REG_STATUS) != 0xff)) {
            printf("// ata controller io=%x, ct=%x, with dma: %s", prim_io, prim_ct, dma ? "yes" : "no");
            if (dma) printf(" - %x", dma_io);
            putchar('\n');
            ata_controllers[ata_controllers_count].dma = dma_io;
            ata_controllers[ata_controllers_count].io = prim_io;
            ata_controllers[ata_controllers_count].ct = prim_ct;
            ata_controllers[ata_controllers_count].drives = 0;
            ata_controllers[ata_controllers_count].curdrv = 0;
            ata_controllers[ata_controllers_count].curindma = 0;
            ata_controllers_count++;
        }

        if (scnd_io && scnd_ct && (inb(scnd_io + ISAATA_REG_STATUS) != 0xff)) {
            printf("// ata controller io=%x, ct=%x, with dma: %s", scnd_io, scnd_ct, dma ? "yes" : "no");
            if (dma) printf(" - %x", dma_io);
            putchar('\n');
            ata_controllers[ata_controllers_count].dma = dma_io + 0x8;
            ata_controllers[ata_controllers_count].io = scnd_io;
            ata_controllers[ata_controllers_count].ct = scnd_ct;
            ata_controllers[ata_controllers_count].drives = 0;
            ata_controllers[ata_controllers_count].curdrv = 0;
            ata_controllers[ata_controllers_count].curindma = 0;
            ata_controllers_count++;
        }
    }

    return (ata_controllers_count > prev) ? 1 : -1;
}

int ata_probe() {
    register_irq(0x20 + 14, ata_isa_irq, 0);
    register_irq(0x20 + 15, ata_isa_irq, 0);
    set_irq_state(0x20 + 14, 1);
    set_irq_state(0x20 + 15, 1);

#ifdef __i386__
    if (!ata_controllers_count) {
        printf("// ata - no PCI controllers, probing legacy ISA controllers\n");
        for (size_t i = ata_non_native_count; i < 8; i += 2) {
            if (inb(ata_non_native[i] + ISAATA_REG_STATUS) != 0xff) {
                printf("// ata ISA controller io=%x, ct=%x\n", ata_non_native[i], ata_non_native[i + 1]);
                ata_controllers[ata_controllers_count].dma = 0;
                ata_controllers[ata_controllers_count].io = ata_non_native[i];
                ata_controllers[ata_controllers_count].ct = ata_non_native[i + 1];
                ata_controllers[ata_controllers_count].drives = 0;
                ata_controllers[ata_controllers_count].curdrv = 0;
                ata_controllers[ata_controllers_count].curindma = 0;
                ata_controllers_count++;
            }
        }
    }
#endif

    struct ata_identified dev;
    for (size_t b = 0; b < ata_controllers_count; b++) {
        struct ata_controller *c = &ata_controllers[b];
        for (size_t d = 0; d < 2; d++) {
            int err = ata_identify(c, d, &dev);
            if (err < 0)
                continue;

            printf("// ata io=%x, ct=%x, d=%x - %s", c->io, c->ct, d, dev.dma_modes ? ((dev.dma_modes & 0x80) ? "UDMA" : "MWDMA") : "PIO-only");
            switch (dev.type) {
                case BLOCK_DRIVE:
                    printf(", %uB * %uLBA%u, name = %s\n", (uint32_t) dev.sector_size, (uint32_t) dev.total_lba, (uint32_t) dev.addressing * 4, dev.name);
                    break;
                case BLOCK_OPTICAL:
                    printf(", ATAPI optical drive, name = %s\n", dev.name);
                    break;
                case BLOCK_UNKNOWN:
                    printf(", unknown drive, name = %s, atapi = %s\n", dev.name, dev.atapi ? "yes" : "no");
                    break;
                default:
                    printf(", invalid probe result\n");
                    continue;
            }

            if (dev.atapi) {
                // TODO initialise as SCSI command device

                c->drives |= (1 << (4 + (d * 2))) | ((c->dma && dev.dma_modes) ? 1 << (5 + (d * 2)) : 0);
            } else {
                struct nirux_block_device blk = {
                    .addr = 8 * 256 + block_devices_counter,
                    .type = ((dev.maxmultiple << 16) | (dev.addressing << 12) | (d << 11) | (b << 8) | dev.type) & ~BLOCK_PARTITION,
                    .removable = dev.type != BLOCK_DRIVE,
                    .sector_size = dev.sector_size,
                    .total_lba = dev.total_lba,

                    .driver = &block_ata,
                    .reserved = NULL
                };

                if ((err = block_interface.modctl(BLOCK_MODCTL_REGISTER, &blk)) < 0)
                    continue;

                c->drives |= (1 << (d * 2)) | ((c->dma && dev.dma_modes) ? 1 << (1 + (d * 2)) : 0);
            }
        }
    }

    return 0;
}

ssize_t ata_write(struct nirux_block_device *drive, uint64_t seek, const void *buf, size_t n) {
    uint8_t d = (drive->type >> 11) & 0x1;
    uint8_t b = (drive->type >> 8) & 0x7;
    uint8_t a = (drive->type >> 12) & 0xf;

    if (b >= ata_controllers_count)
        return -ENXIO;

    return ata_write_sectors(&ata_controllers[b], d, buf, seek, n, a);
}

ssize_t ata_read(struct nirux_block_device *drive, uint64_t seek, void *restrict buf, size_t n) {
    uint8_t d = (drive->type >> 11) & 0x1;
    uint8_t b = (drive->type >> 8) & 0x7;
    uint8_t a = (drive->type >> 12) & 0xf;

    if (b >= ata_controllers_count)
        return -ENXIO;

    return ata_read_sectors(&ata_controllers[b], d, buf, seek, n, a);
}

struct pci_driver block_ata_pci = {
    .vendored = 0,
    .probe = ata_pci_probe,
    .unprobe = NULL,
    .irq = ata_pci_irq,
    .ids_count = 1,
    .ids = { 0x10100 }
};

struct nirux_block_driver block_ata = {
    .name = "ata",
    .probe = ata_probe,
    .write = ata_write,
    .read = ata_read
};
