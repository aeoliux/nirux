#pragma once

#include <block.h>
#include <irq.h>
#include <driver.h>
#include <pci.h>

struct ata_identified {
    char name[41];
    char serial[21];
    uint8_t type;

    uint8_t dma_modes;
    uint8_t atapi;
    uint8_t addressing;
    uint8_t maxmultiple;
    uint16_t sector_size;
    uint64_t total_lba;
} __attribute__((__packed__));

struct ata_controller {
    uint16_t dma;
    uint16_t io;
    uint16_t ct;
    uint8_t drives;
    uint8_t curdrv;
    uint8_t curindma;
    uint8_t *dma_buf;
    uint16_t *irq_buf;
    size_t irq_expect;
    volatile uint16_t irq_status;
} __attribute__((__packed__));

extern struct pci_driver block_ata_pci;
extern struct nirux_block_driver block_ata;
extern struct ata_controller ata_controllers[4];
void ata_pci_irq(struct pci_device *pcidev);
uword_t ata_isa_irq(struct handler_args *args);
ssize_t ata_pio_lba_command(struct ata_controller *bus, uint8_t drive, uint16_t *dst, ssize_t expect, uint8_t command, uint64_t lba, size_t nsec);
int ata_identify(struct ata_controller *bus, uint8_t drive, struct ata_identified *restrict result);
ssize_t ata_read_sectors(struct ata_controller *bus, uint8_t drive, void *buf, uint64_t lba, size_t nsec, uint8_t is_lba);
ssize_t ata_write_sectors(struct ata_controller *bus, uint8_t drive, const void *buf, uint64_t lba, size_t nsec, uint8_t is_lba);

ssize_t ata_dma_read(struct ata_controller *bus, uint8_t drive, uint8_t *dst, uint64_t lba, size_t nsec);
ssize_t ata_dma_write(struct ata_controller *bus, uint8_t drive, uint8_t *dst, uint64_t lba, size_t nsec);

// -------------------------------------
//
// hardware registers
//

enum ISAATA_BASE_REG {
    ISAATA_PRIM_IO = 0x1f0,
    ISAATA_SCND_IO = 0x170,
    ISAATA_PRIM_CT = 0x3f6,
    ISAATA_SCND_CT = 0x376,

    ISAATA_THRD_IO = 0x1e8,
    ISAATA_THRD_CT = 0x3e6,
    ISAATA_FRTH_IO = 0x168,
    ISAATA_FRTH_CT = 0x386
};

enum ISAATA_OFF_REG {
    ISAATA_REG_DATA = 0x0,
    ISAATA_REG_ERR = 0x1,
    ISAATA_REG_FEATURES = ISAATA_REG_ERR,
    ISAATA_REG_SECCOUNT = 0x2,

    // CHS
    ISAATA_REG_CHS_SECTR = 0x3,
    ISAATA_REG_CHS_CYLLO = 0x4,
    ISAATA_REG_CHS_CYLHI = 0x5,
    ISAATA_REG_HDDRV = 0x6,

    // LBA
    ISAATA_REG_LBA_LO = 0x3,
    ISAATA_REG_LBA_MI = 0x4,
    ISAATA_REG_LBA_HI = 0x5,

    ISAATA_REG_STATUS = 0x7,
    ISAATA_REG_CMD = 0x7,

    // CONTROL BASE
    ISAATA_REG_CT_ALTER = 0x0,
    ISAATA_REG_CT_DEVCT = 0x0,
    ISAATA_REG_CT_DEVAD = 0x1
};

enum ATA_ERROR {
    ATA_AMNF    = 0x1,
    ATA_TKZNF   = 0x2,
    ATA_ABRT    = 0x4,
    ATA_MCR     = 0x8,
    ATA_IDNF    = 0x10,
    ATA_MC      = 0x20,
    ATA_UNC     = 0x40,
    ATA_BBK     = 0x80
};

enum ATA_COMMANDS {
    ATA_READ = 0x20,
    ATA_WRITE = 0x30,
    ATA_READ_DMA = 0xc8,
    ATA_WRITE_DMA = 0xca,
    ATA_CACHE_FLUSH = 0xe7,

    ATAPI_IDENTIFY = 0xa1,
    ATA_IDENTIFY = 0xec,
};

#define ISAATAHDVAL(val, drive, is_lba) ((is_lba << 6) | (drive << 4) | (val) | 0xa0)

struct ata_prdt {
    uint32_t addr;
    uint16_t count;
    uint16_t flags;
} __attribute__((__packed__));