#include "stdint.h"
#include <errno.h>
#include <fs.h>
#include <fs/fat.h>
#include <device.h>
#include <stdio.h>
#include <string.h>

static inline size_t set_fnam(char *dst, const void *s, size_t n) {
    const uint16_t *src = (const uint16_t *) s;

    size_t i = 0;
    for (; i < n && src[i] != 0xffff; i++) {
        uint16_t wch = src[i];
        char ch;

        if ((wch & 0xff) <= 0x7f)
            ch = (char) wch;
        else
            ch = '*';

        dst[i] = ch;
    }

    return i;
}

int fs_fat_calculate_entry_location(struct fs_fat_superblock *blk, uint32_t dir_start, size_t entry, uint8_t is_root, uint32_t *dst_cluster, uint64_t *dst_sector, uint32_t *dst_offset) {
    if (is_root && (blk->fat_type & FS_FAT16)) {
        if (entry >= blk->root_dir_entries)
            return -EIO;

        *dst_sector = dir_start + ((32 * entry) >> blk->sector_shift);
        *dst_offset = (32 * entry) & blk->sector_mask;
    } else {
        uint64_t absolute_offset = 32 * entry;
        *dst_cluster = fs_fat_seek_clusters(blk, dir_start, absolute_offset);
        if ((int32_t) *dst_cluster < 0)
            return (int32_t) *dst_cluster;

        if ((int32_t) *dst_cluster == 0)
            return -ENOENT;

        *dst_offset = absolute_offset % (blk->sectors_per_cluster << blk->sector_shift);
        *dst_sector = (uint64_t) blk->reserved_sectors + (blk->sectors_per_fat * blk->fats_count) + ((blk->root_dir_entries * 32) >> blk->sector_shift) + ((*dst_cluster - 2) * blk->sectors_per_cluster);
    }

    return 0;
}

int32_t fs_fat_read_sector_for_entry(struct fs_fat_superblock *blk, uint32_t dir_start, size_t entry, uint8_t is_root, uint32_t *cluster_of_entry) {
    uint64_t sector;
    uint32_t cluster, offset;
    int result = fs_fat_calculate_entry_location(blk, dir_start, entry, is_root, &cluster, &sector, &offset);
    if (result < 0)
    	return result;

    if (!blk->current_data_buffered_sector || blk->current_data_buffered_sector != sector) {
        uint64_t entry_absolute_offset = sector << blk->sector_shift;
        result = dread(blk->device, &entry_absolute_offset, blk->dat_buffer, blk->sectors_per_cluster << blk->sector_shift);
        if (result < blk->sector_size)
            return (result < 0) ? result : -EIO;

        blk->current_data_buffered_sector = sector;
    }

    if (cluster_of_entry) *cluster_of_entry = cluster;

    return offset / 32;
}

uint32_t fs_fat_get_dir_start(struct fs_fat_superblock *blk, const struct fs_direntry *parent) {
    size_t dir_start;
    if (!parent && (blk->fat_type & FS_FAT16)) {
        dir_start =
            (blk->sectors_per_fat * blk->fats_count + blk->reserved_sectors);
    } else if (!parent && (blk->fat_type & FS_FAT32)) {
        struct fs_fat32_extended_superblock *spb = (struct fs_fat32_extended_superblock *) blk->extended_superblock;
        dir_start = spb->rootdir_cluster;
    } else {
        dir_start = parent->ref;
    }

    return dir_start;
}

ssize_t fs_fat_find_free_entry(struct fs_fat_superblock *blk, const struct fs_direntry *parent, size_t namelen, uint32_t *cluster_res) {
    uint32_t dir_start = fs_fat_get_dir_start(blk, parent);
    size_t long_fname_needed = (namelen + 12) / 13;

    size_t limit = (!parent && (blk->fat_type & FS_FAT16)) ? blk->root_dir_entries : 65536;
    size_t i = 0, lcounter = 0;
    uint32_t cluster = 0;
    while (i < limit) {
        int32_t offset = fs_fat_read_sector_for_entry(blk, dir_start, i, !parent, &cluster);
        if (offset < 0)
            return offset;

        struct fs_fat_direntry *ent = &((struct fs_fat_direntry *) blk->dat_buffer)[offset];
        if (ent->attr == 0xf) {
            lcounter++;
        } else {
            if (!ent->name[0] || (lcounter >= long_fname_needed && (uint8_t) ent->name[0] == 0xe5)) {
                if (cluster_res) *cluster_res = cluster;
                return offset - lcounter;
            }

            lcounter = 0;
        }

        i++;
    }

    return -EAGAIN;
}

ssize_t fs_fat_fetch_entry(
    uint16_t device,
    const struct fs_direntry *parent,
    struct fs_direntry *restrict entry,
    size_t *seek
) {
    ssize_t ind = fs_get_index_for_device(device);
    if (ind < 0)
        return ind;

    struct fs_fat_superblock *blk = &fs_fat_superblocks[ind];

    if (!parent && (blk->fat_type & FS_FAT16) && *seek >= blk->root_dir_entries)
        return 0;

    uint32_t dir_start = fs_fat_get_dir_start(blk, parent);

    struct fs_fat_direntry *dir;
next:
    dir = (struct fs_fat_direntry *) blk->dat_buffer;
    int32_t offset = fs_fat_read_sector_for_entry(blk, dir_start, *seek, !parent, NULL);
    if (offset < 0)
        return offset;

    dir = &dir[offset];

    if (
        ((dir->attr & 0xf) != 0xf) && (dir->attr & 0x8)
    ) {
        (*seek)++;
        goto next;
        //return fs_fat_fetch_entry(device, parent, entry, seek);
    }

    int long_fname = 0;
    memset(entry->filename, 0, sizeof(entry->filename));
    while ((dir->attr & 0xf) == 0xf) {
        struct fs_fat_longfname *lnam = (struct fs_fat_longfname *) dir;
        dir = &dir[1];
        (*seek)++;

        if (long_fname > 5 || lnam->attr == 0x0)
            return 0;

        //printf("%x\n", lnam->seq);

        if ((!long_fname && !(lnam->seq & 0x40)) || (lnam->seq & 0x80))
            continue;

        char *dst = entry->filename + ((lnam->seq & ~0xC0) - 1) * 13;
        //dwrite(0x400, NULL, lnam->first, 10);
        set_fnam(dst, lnam->first, 5);
        //dwrite(0x400, NULL, lnam->second, 12);
        set_fnam(dst + 5, lnam->second, 6);
        //dwrite(0x400, NULL, lnam->final, 4);
        set_fnam(dst + 11, lnam->final, 2);
        //putchar('\n');

        long_fname++;

        if (((*seek * 32) % blk->sector_size) == 0 && *seek != 0) {
            if ((offset = fs_fat_read_sector_for_entry(blk, dir_start, *seek, !parent && blk->fat_type & FS_FAT16, NULL)) < 0)
                return offset;

            dir = &dir[offset];
        }
    }

    if (!dir->name[0])
        return 0;

    uint32_t cluster = (blk->fat_type & FS_FAT16) ? dir->cluster_low : (((uint64_t) dir->cluster_high << 16) | (uint64_t) dir->cluster_low);

    if ((uint8_t) dir->name[0] == 0xe5) {
        (*seek)++;
        goto next;
        // return fs_fat_fetch_entry(device, parent, entry, seek);
    }

    entry->uid = 0;
    entry->gid = 0;
    entry->mode = 0755;
    entry->parent_ref = dir_start;
    entry->type = (dir->attr & 0x10) ? FS_DIR : FS_FILE;
    entry->last_access = 0;
    entry->size = dir->size;
    entry->ref = cluster;

    if (!long_fname) {
        ssize_t i, j;
        for (i = 7; i >= 0 && dir->name[i] == ' '; i--); // filename offset
        for (j = 0; j < 3 && dir->name[j + 8] != ' '; j++); // extension length

        memcpy(entry->filename, dir->name, i + 1);
        if (j > 0) {
            j++;
            char c = '.';
            memcpy(entry->filename + i + 1, &c, 1);
            memcpy(entry->filename + i + 2, dir->name + 8, j);
            j++;
        } else j = 1;

        entry->filename[i + j] = 0;
    }

    (*seek)++;

    return *seek;
}
