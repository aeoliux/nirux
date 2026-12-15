#include <block.h>
#include <stdio.h>
#include <string.h>
#include <device.h>
#include <errno.h>
#include <ioport.h>

static inline uint64_t seek_partition(struct nirux_block_device **blk) {
    if ((*blk)->type & BLOCK_PARTITION) {
        uint64_t seek = (uword_t) (*blk)->reserved;

        struct nirux_block_device *real = &block_devices[(*blk)->addr % 256];
        *blk = real;

        return seek;
    }

    return 0;
}

uint8_t block_read_buffer[4096];
static volatile uint8_t buffer_occupied = 0;

static ssize_t block_on_bytes(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint8_t write, uint64_t seek, void *buf, size_t n) {
    uint64_t part_seek = seek_partition(&blk);

    uint64_t middle_sectors_start = ((seek + blk->sector_size - 1) >> blk->sector_shift) + part_seek;
    uint64_t middle_sectors_count = (n >> blk->sector_shift) - (((n + seek) & blk->sector_mask) > 0);
    uint64_t middle_sectors_limit = middle_sectors_start + middle_sectors_count;

    uint64_t left_remaining_bytes = (middle_sectors_start << blk->sector_shift) - seek;
    uint64_t rght_remaining_bytes = (seek + n) - (middle_sectors_limit << blk->sector_shift);

    ssize_t left_nread = 0;
    if (left_remaining_bytes) {
        while (buffer_occupied) suspend();
        buffer_occupied = 1;

        if (write) memcpy(block_read_buffer + (seek & blk->sector_mask), buf, left_remaining_bytes);

        left_nread = write
            ? drv->write(blk, middle_sectors_start - 1, block_read_buffer, 1)
            : drv->read(blk, middle_sectors_start - 1, block_read_buffer, 1);
        if (left_nread < 1) {
            buffer_occupied = 0;
            return -EIO;
        }

        if (!write) memcpy(buf, block_read_buffer + (seek & blk->sector_mask), left_remaining_bytes);
        buffer_occupied = 0;
    }

    ssize_t nread = 0;
    if (middle_sectors_count) {
        nread = write
            ? drv->write(blk, middle_sectors_start, buf + left_remaining_bytes, middle_sectors_count)
            : drv->read(blk, middle_sectors_start, buf + left_remaining_bytes, middle_sectors_count);
        if (nread < (ssize_t) middle_sectors_count) {
            if (nread < 0)
                return left_remaining_bytes ? (ssize_t) left_remaining_bytes : nread;
            else
                return (nread << blk->sector_shift) + left_remaining_bytes;
        }
    }

    ssize_t rght_nread = 0;
    if (rght_remaining_bytes) {
        while (buffer_occupied) suspend();
        buffer_occupied = 1;

        if (write) memcpy(block_read_buffer, buf + (middle_sectors_count << blk->sector_shift), rght_remaining_bytes);

        rght_nread = write
            ? drv->write(blk, middle_sectors_limit, block_read_buffer, 1)
            : drv->read(blk, middle_sectors_limit, block_read_buffer, 1);
        if (rght_nread < 1) {
            buffer_occupied = 0;
            if (nread > 0 || left_remaining_bytes)
                return (nread << blk->sector_shift) + left_remaining_bytes;
            else
                return -EIO;
        }

        if (!write) memcpy(buf + (middle_sectors_count << blk->sector_shift), block_read_buffer, rght_remaining_bytes);
        buffer_occupied = 0;
    }

    return (nread << blk->sector_shift) + left_remaining_bytes + rght_remaining_bytes;
}

ssize_t block_on_block(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint8_t write, uint64_t seek, void *restrict buf, size_t n) {
    if ((n & blk->sector_mask) && n > 4096)
        return -EINVAL;

    uint64_t part_seek = seek_partition(&blk);
    void *dst = ((n & blk->sector_mask || !(n >> blk->sector_shift))) ? block_read_buffer : buf;
    if (dst == block_read_buffer) {
        while (buffer_occupied) suspend();
        buffer_occupied = 1;

        if (write) memcpy(dst, buf, (n << blk->sector_mask) & ~blk->sector_mask);
    }

    ssize_t result = write
        ? drv->write(blk, (seek >> blk->sector_shift) + part_seek, dst, n >> blk->sector_shift)
        : drv->read(blk, (seek >> blk->sector_shift) + part_seek, dst, n >> blk->sector_shift);
    if (result < 0) {
        if (dst == block_read_buffer) buffer_occupied = 0;
        return result;
    }

    result <<= blk->sector_shift;

    if (dst == block_read_buffer) {
        if (result > 0 && !write) memcpy(buf, dst, result > (ssize_t) n ? (ssize_t) n : result);
        buffer_occupied = 0;
    }

    return (size_t) result > n ? (ssize_t) n : result;
}

ssize_t block_read_bytes(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint64_t seek, void *restrict buf, size_t n) {
    return block_on_bytes(blk, drv, 0, seek, buf, n);
}

ssize_t block_write_bytes(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint64_t seek, const void *buf, size_t n) {
    return block_on_bytes(blk, drv, 1, seek, (void *) buf, n);
}

ssize_t block_read_block(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint64_t seek, void *restrict buf, size_t n) {
    return block_on_block(blk, drv, 0, seek, buf, n);
}

ssize_t block_write_block(struct nirux_block_device *blk, struct nirux_block_driver *drv, uint64_t seek, const void *buf, size_t n) {
    return block_on_block(blk, drv, 1, seek, (void *) buf, n);
}