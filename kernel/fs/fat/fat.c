#include <fs.h>
#include <fs/fat.h>
#include <device.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int fs_fat_read_fat(
    struct fs_fat_superblock *block,
    uint64_t fat_sector
) {
    if (block->current_fat_buffered_sector && block->current_fat_buffered_sector == fat_sector)
        return 0;

    uint64_t seek = fat_sector << block->sector_shift;
    ssize_t result = dread(
        block->device,
        &seek,
        block->fat_buffer,
        (block->fat_type & FS_12BIT) ? 2 * block->sector_size : block->sector_size
    );
    if (result < 0) return result;

    block->current_fat_buffered_sector = fat_sector;

    return 0;
}

int32_t fs_fat_cluster(
    struct fs_fat_superblock *block,
    uint32_t current_cluster,
    uint32_t *update
) {
    uint64_t fat_offset;
    uint64_t fat_sector;
    uint64_t ent_offset;

    fat_offset = (block->fat_type & FS_FAT32)
        ? ((uint64_t) current_cluster * 4)
        : ((block->fat_type & FS_12BIT)
            ? ((uint64_t) current_cluster / 2 + current_cluster)
            : ((uint64_t) current_cluster * 2));

    fat_sector = (fat_offset >> block->sector_shift) + block->reserved_sectors;
    ent_offset = fat_offset & block->sector_mask;

    int result = fs_fat_read_fat(block, fat_sector);
    if (result < 0) return result;

    uint32_t *ptr = (
        (block->fat_type & FS_FAT16)
            ? (uint32_t *) &((uint16_t *) &block->fat_buffer[ent_offset])[0]
            : (uint32_t *) &block->fat_buffer[ent_offset]
    );

    if (!update) {
        uint32_t entry = *ptr;

        // uint32_t entry;
        // printf("%x %x", (uint32_t) block->buffer[512], (uint32_t) block->buffer[513]);
        // uint16_t *f16addr = (uint16_t *) ((uint8_t *) block->buffer + 512 + ent_offset);
        // if (block->fat_type & FS_FAT16)
        //     entry = (uint32_t) (*f16addr);

        if (block->fat_type & FS_FAT32)
            entry &= 0xfffffff;
        else {
            entry &= 0xffff;

            if (block->fat_type & FS_12BIT)
                entry = (current_cluster & 1) ? entry >> 4 : entry & 0xfff;
        }

        return entry;
    } else {
        if (block->fat_type & FS_12BIT)
            return -ENOSUP;

        if (block->fat_type & FS_FAT32)
            *ptr = *update & 0xfffffff;
        else
            *ptr = (*ptr & ~0xffff) | (*update & 0xffff);

        uint64_t fat_lba = fat_sector << block->sector_shift;
        ssize_t ret = dwrite(block->device, &fat_lba, block->fat_buffer, block->sector_size);
        return ret < 0 ? ret : 0;
    }
}

int32_t fs_fat_read_cluster(
    struct fs_fat_superblock *blk,
    uint32_t cluster
) {
    int32_t next_i64 = fs_fat_cluster(blk, cluster, NULL);
    if (next_i64 <= 0) return next_i64;
    uint32_t next = next_i64;

    uint32_t bad_cluster_sign = 0xfffffff7;
    if          (blk->fat_type & FS_12BIT)      bad_cluster_sign &= 0xfff;
    else if     (blk->fat_type & FS_FAT16)      bad_cluster_sign &= 0xffff;
    else if     (blk->fat_type & FS_FAT32)      bad_cluster_sign &= 0xfffffff;
    if (next == bad_cluster_sign) {
        printf("// fat attempted to read bad cluster - %u on device %x\n", cluster, blk->device);
        return -EIO;
    }

    uint64_t cluster_sector =
        (uint64_t) blk->reserved_sectors + (blk->sectors_per_fat * blk->fats_count) + ((blk->root_dir_entries * 32) >> blk->sector_shift) + ((cluster - 2) * blk->sectors_per_cluster);
    uint64_t cluster_offset = cluster_sector << blk->sector_shift;

    if (!blk->current_data_buffered_sector || blk->current_data_buffered_sector != cluster_sector) {
        ssize_t result = dread(blk->device, &cluster_offset, blk->dat_buffer, blk->sectors_per_cluster << blk->sector_shift);
        if (result < 0)
            return result;

        blk->current_data_buffered_sector = cluster_sector;
    }

    return next;
}

int32_t fs_fat_find_free_cluster(
    struct fs_fat_superblock *blk
) {
    uint32_t start_at = (blk->fat_type & FS_FAT32) ? blk->fsinfo->next_clusters : 2;
    uint32_t cluster = (start_at == 0xffffffff) ? 2 : start_at;

    while (cluster < blk->cluster_count + 2) {
        int32_t val = fs_fat_cluster(blk, cluster, NULL);
        if (val < 0)
            return val;

        if (!val) {
            if (start_at == 0xffffffff) {
                blk->fsinfo->next_clusters = cluster;
                fs_fat_write_fsinfo(blk);
            }

            return cluster;
        }

        cluster++;
    }

    if (start_at == 0xffffffff || !(blk->fat_type & FS_FAT32))
        return -ENOSPC;

    blk->fsinfo->next_clusters = 0xffffffff;
    fs_fat_write_fsinfo(blk);
    return fs_fat_find_free_cluster(blk);
}

int32_t fs_fat_expand_cluster(
    struct fs_fat_superblock *blk,
    uint32_t cluster
) {
    int err;
    uint32_t eof = 0xffffffff;

    if (blk->fat_type & FS_12BIT)
        return -ENOSUP;

    int32_t newc = fs_fat_find_free_cluster(blk);
    if (newc < 0)
        return newc;

    newc &= newc & 0xfffffff;

    if ((err = fs_fat_cluster(blk, newc, &eof)) < 0)
        return err;
    if ((err = fs_fat_cluster(blk, cluster, (uint32_t *) &newc)) < 0)
        return err;

    if (blk->fat_type & FS_FAT32) {
        if (blk->fsinfo->free_clusters != 0xffffffff) blk->fsinfo->free_clusters--;
        if (blk->fsinfo->next_clusters < newc && newc - 3 < blk->cluster_count) blk->fsinfo->next_clusters = newc + 1;
        fs_fat_write_fsinfo(blk);
    }

    return newc;
}

ssize_t fs_fat_write_cluster(
    struct fs_fat_superblock *blk,
    uint32_t cluster,
    const void *buf
) {
    uint64_t cluster_sector =
        (uint64_t) blk->reserved_sectors + (blk->sectors_per_fat * blk->fats_count) + ((blk->root_dir_entries * 32) >> blk->sector_shift) + (((uint64_t)cluster - 2) * blk->sectors_per_cluster);
    uint64_t cluster_offset = cluster_sector << blk->sector_shift;

    return dwrite(blk->device, &cluster_offset, buf, blk->sectors_per_cluster << blk->sector_shift);
}

static inline uint32_t last_cluster_sign_adjust(struct fs_fat_superblock *blk) {
    uint32_t last_cluster_sign = 0xfffffff8;
    if          (blk->fat_type & FS_12BIT)      last_cluster_sign &= 0xfff;
    else if     (blk->fat_type & FS_FAT16)      last_cluster_sign &= 0xffff;
    else if     (blk->fat_type & FS_FAT32)      last_cluster_sign &= 0xfffffff;

    return last_cluster_sign;
}

int32_t fs_fat_seek_clusters(
    struct fs_fat_superblock *blk,
    uint32_t cluster,
    uint64_t seek_to_byte
) {
    int32_t clus = cluster;
    uint32_t seeked = 0;
    uint32_t last_cluster_sign = last_cluster_sign_adjust(blk);
    while (seek_to_byte / (blk->sectors_per_cluster << blk->sector_shift) > seeked) {
        clus = fs_fat_cluster(blk, clus, NULL);

        if (clus < 0)
            return clus;

        if (clus >= last_cluster_sign)
            return 0;

        if (clus == 0) {
            printf("// fat detected corrupted filesystem on %x: file refers to empty cluster\n", blk->device);
            return -EIO;
        }

        seeked++;
    }

    return clus;
}

ssize_t fs_fat_read(
    uint16_t device,
    const struct fs_direntry *dir,
    void *restrict buf,
    uint64_t seek,
    size_t n
) {
    ssize_t ind = fs_get_index_for_device(device);
    if (ind < 0)
        return ind;

    struct fs_fat_superblock *blk = &fs_fat_superblocks[ind];

    if (!dir->ref)
        return 0;

    size_t read_limit = seek + n;
    if (read_limit > dir->size) {
        if (seek > dir->size)
            return 0;

        n = dir->size - seek;
    }

    uint32_t cluster = dir->ref;

    uint32_t last_cluster_sign = last_cluster_sign_adjust(blk);

    int32_t seeked_clus = fs_fat_seek_clusters(blk, cluster, seek);
    if (seeked_clus <= 0) return seeked_clus;
    cluster = seeked_clus;

    seek %= (blk->sectors_per_cluster << blk->sector_shift);

    size_t done = 0;
    int32_t next = 0;
    while ((cluster < last_cluster_sign || seek) && n > 0) {
        if (cluster < last_cluster_sign) next = fs_fat_read_cluster(blk, cluster);

        if (next < 0)
            return cluster;

        if (next == 0) {
            printf("// fat detected corrupted filesystem on %x: file refers to empty cluster\n", device);
            return -EIO;
        }

        if (n / (blk->sectors_per_cluster << blk->sector_shift)) {
            memcpy(buf + done, &blk->dat_buffer[seek], (blk->sectors_per_cluster << blk->sector_shift) - seek);
            done += blk->sector_size - seek;
            n -= blk->sector_size - seek;
        } else {
            size_t off = n % (blk->sectors_per_cluster << blk->sector_shift);
            memcpy(buf + done, &blk->dat_buffer[seek], off);
            done += off;
            n = 0;
        }

        seek = 0;
        cluster = next;
    }

    return done;
}
