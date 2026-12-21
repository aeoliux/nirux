#include <timer.h>
#include <ata.h>
#include <ioport.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

int ata_is_errored(struct ata_controller *bus) {
    return inb(bus->ct + ISAATA_REG_CT_ALTER) & 0x1;
}

int ata_is_pio_ready(struct ata_controller *bus) {
    return inb(bus->ct + ISAATA_REG_CT_ALTER) & 0x8;
}

static inline int ata_is_spun_down(struct ata_controller *bus) {
    return inb(bus->ct + ISAATA_REG_CT_ALTER) & 0x40;
}

static inline int ata_is_busy(struct ata_controller *bus) {
    return inb(bus->ct + ISAATA_REG_CT_ALTER) & 0x88;
}

static inline int ata_irq_deadline(struct ata_controller *bus, uint32_t ms) {
	uint32_t timeout = timer_elapsed + ms;
	while (timer_elapsed < timeout) {
		if (bus->irq_status & 0x100) {
			int st = (int) bus->irq_status & ~0x100;
			bus->irq_status = 0;
			return st;
		}

		suspend();
	}

	printf("// ata io=%x, ct=%x, d=%x - ata operation timeout of %u ms\n", bus->io, bus->ct, bus->curdrv, ms);
	return -EIO;
}

static inline int ata_await(struct ata_controller *bus, uint8_t command, size_t timeout) {
    while (bus->irq_expect) {
        int st = ata_irq_deadline(bus, timeout);
        if (st) {
        	if (command != ATA_IDENTIFY && command != ATAPI_IDENTIFY)
         		printf("// ata io=%x, ct=%x, d=%x - error at cmd=%x, st=%x:%dd, remaining_bytes=%u\n", bus->io, bus->ct, bus->curdrv, (uint32_t) command, st, st, bus->irq_expect);

           	return -EIO;
        }
    }

    return 0;
}

static inline void ata_delay_400ns(struct ata_controller *bus) {
    for (size_t i = 0; i < 4; i++)
        inb(bus->ct + ISAATA_REG_CT_ALTER);
}

ssize_t ata_pio_write(struct ata_controller *bus, uint16_t *dst, size_t n) {
    while (!ata_is_pio_ready(bus)) suspend();

    ssize_t done = 0;
    size_t sectors_total = n / 256;
    for (size_t sectors_done = 0; sectors_done < sectors_total; sectors_done++) {
        for (size_t words = 0; words < 256; words++)
            outw(bus->io + ISAATA_REG_DATA, dst[done++]);

        int st = ata_irq_deadline(bus, 5000);

        if (st) {
            printf("// ata io=%x, ct=%x, d=%x - pio write error at word '%d', status=%x:%dd\n", bus->io, bus->ct, bus->curdrv, done, st, st);
            return -EIO;
        }
    }

    return done;
}

void ata_set_hd(struct ata_controller *bus, uint8_t drive, uint32_t addr, uint8_t is_lba) {
    outb(bus->io + ISAATA_REG_HDDRV, ISAATAHDVAL(addr, drive, is_lba));

    bus->curdrv = drive;
}

void ata_lbacontrol(struct ata_controller *bus, uint8_t drive, uint64_t lba, size_t nsec, uint8_t is_lba) {
    outb(bus->io + ISAATA_REG_LBA_LO, lba & 0xff);
    outb(bus->io + ISAATA_REG_LBA_MI, (lba >> 8) & 0xff);
    outb(bus->io + ISAATA_REG_LBA_HI, (lba >> 16) & 0xff);
    outb(bus->io + ISAATA_REG_SECCOUNT, nsec & 0xff);

    return ata_set_hd(bus, drive, (lba >> 24) & 0xff, is_lba);
}

static ssize_t ata_pio_command_perform(struct ata_controller *bus, uint8_t drive, uint16_t *dst, ssize_t expect, uint8_t command) {
    bus->irq_expect = expect > 0 ? expect : 0;
    bus->irq_buf = expect > 0 ? dst : NULL;

    outb(bus->io + ISAATA_REG_CMD, command);

    ssize_t status = (expect > 1) ? ata_await(bus, command, (command == ATA_IDENTIFY || command == ATAPI_IDENTIFY) ? 10 : 5000) : 0;
    if (expect < 0)
        status = ata_pio_write(bus, dst, -expect);
    else if (expect == 1) {
        status = ata_irq_deadline(bus, 5000);
        if (status)
            printf("// ata io=%x, ct=%x, d=%x - error cmd=%x\n", bus->io, bus->ct, bus->curdrv, command);
    }

    return (status || expect == 1) ? status : (ssize_t) (expect - bus->irq_expect);
}

ssize_t ata_pio_lba_command(struct ata_controller *bus, uint8_t drive, uint16_t *dst, ssize_t expect, uint8_t command, uint64_t lba, size_t nsec) {
    while (ata_is_busy(bus)) suspend();

    ata_lbacontrol(bus, drive, lba, nsec, nsec && command != ATA_IDENTIFY && command != ATAPI_IDENTIFY);
    while (ata_is_busy(bus)) suspend();

    ssize_t ret = ata_pio_command_perform(bus, drive, dst, expect, command);
    if (ret < 0 && command != ATA_IDENTIFY && command != ATAPI_IDENTIFY)
        printf("// ata io=%x, ct=%x, d=%x - error at lba=%u, nsec=%u, ptr=%x, ex=%d\n", bus->io, bus->ct, bus->curdrv, (uint32_t) lba, nsec, dst, expect);

    return ret;
}

static inline void atastrrev(char *dst, size_t n) {
    for (size_t i = 0; i < n - 1; i += 2) {
        char tmp = dst[i];
        dst[i] = dst[i + 1];
        dst[i + 1] = tmp;
    }
}

int ata_identify(struct ata_controller *bus, uint8_t drive, struct ata_identified *restrict result) {
    uint16_t buf[256];

    if (ata_pio_lba_command(bus, drive, buf, 255, ATA_IDENTIFY, 0, 0) < 255) {
        result->atapi = 1;
        if (ata_pio_lba_command(bus, drive, buf, 255, ATAPI_IDENTIFY, 0, 0) < 255)
            return -EIO;
    }

    uint16_t *ptr = &buf[27];
    for (; *ptr != ((' ' << 8) | ' ') && ptr < &buf[27 + 20]; ptr++);
    *ptr = 0;

    memcpy(result->name, ((void *) buf) + 54, 40);
    memcpy(result->serial, ((void *) buf) + 20, 20);
    atastrrev(result->serial, 20);
    atastrrev(result->name, 40);

    if (buf[0] & 0x8000) {
        switch ((buf[0] >> 8) & 0x1f) {
            case 0x5:
                result->type = BLOCK_OPTICAL;
                break;
            default:
                result->type = BLOCK_UNKNOWN;
                break;
        }
    } else {
        result->type = BLOCK_DRIVE;
    }

    result->serial[20] = 0;
    result->name[40] = 0;
    result->maxmultiple = buf[47] & 0xff;
    result->sector_size = 512; // TODO!
    result->addressing = (buf[49] & 0x200) ? 7 : 0;
    if (result->addressing) {
        result->total_lba = (buf[61] << 16) | buf[60];
    }

    if (bus->dma && (buf[49] & 0x100)) {
        if (buf[53] & 0x4) {
            result->dma_modes = 0x80 | ((buf[88] & (buf[88] >> 8)) & 0x7f);
            if (!(buf[93] & 0x2000)) {
                result->dma_modes &= ~0x78;
            } else {
                printf("// ata io=%x, ct=%x, d=%x - udma_full=%x, udma_masked=%x\n", bus->io, bus->ct, drive, buf[88] & 0x7f, result->dma_modes & ~0x80);
            }
        }

        if (!(result->dma_modes & 0x7f)) {
            result->dma_modes = (buf[63] & (buf[63] >> 8)) & 0x7;
            printf("// ata io=%x, ct=%x, d=%x - dma_full=%x, dma_masked=%x\n", bus->io, bus->ct, drive, buf[63] & 0x7, result->dma_modes);
        }
    } else {
        result->dma_modes = 0;
    }

    return 0;
}

ssize_t ata_read_sectors(struct ata_controller *bus, uint8_t drive, void *buf, uint64_t lba, size_t nsec, uint8_t is_lba) {
    if ((bus->drives >> (1 + (drive * 2))) & 0x1)
        return ata_dma_read(bus, drive, buf, lba, nsec) >> 9;
    else
        return is_lba ? ata_pio_lba_command(bus, drive, (uint16_t *) buf, nsec * 256, ATA_READ, lba, nsec) >> 8 : -ENOSUP;
}

ssize_t ata_write_sectors(struct ata_controller *bus, uint8_t drive, const void *buf, uint64_t lba, size_t nsec, uint8_t is_lba) {
    ssize_t status;
    if ((bus->drives >> (1 + (drive * 2))) & 0x1)
        status = ata_dma_write(bus, drive, (uint8_t *) buf, lba, nsec) >> 9;
    else
        status = is_lba ? ata_pio_lba_command(bus, drive, (uint16_t *) buf, -(nsec * 256), ATA_WRITE, lba, nsec) >> 8 : -ENOSUP;

    ata_pio_lba_command(bus, drive, NULL, 1, ATA_CACHE_FLUSH, 0, 0);

    return status;
}
