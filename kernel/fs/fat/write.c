#include "stdint.h"
#include <errno.h>
#include <device.h>
#include <fs.h>
#include <fs/fat.h>
#include <stdio.h>
#include <string.h>

int fs_fat_load_fsinfo(struct fs_fat_superblock *blk) {
    if (blk->fat_type & FS_FAT32) {
        struct fs_fat32_extended_superblock *ext = (struct fs_fat32_extended_superblock *) blk->extended_superblock;
        uint64_t seek = ext->fs_info << blk->sector_shift;

        printf("// fs_fat32 fsinfo: sector=%x\n", ext->fs_info);
        ssize_t res = dread(blk->device, &seek, blk->fsinfo, blk->sector_size);
        if (res < 0)
            return res;

        if (blk->fsinfo->asign != 0x41615252 || blk->fsinfo->bsign != 0x61417272 || blk->fsinfo->trail_sign != 0xAA550000) {
            printf("// fs_fat32 device %x contains corrupted or invalid FSInfo\n", blk->device);
            return -EIO;
        }

        printf("// fs_fat32 fsinfo: free=%x, next=%x\n", blk->fsinfo->free_clusters, blk->fsinfo->next_clusters);
    }

    return 0;
}

int fs_fat_write_fsinfo(struct fs_fat_superblock *blk) {
    if (blk->fat_type & FS_FAT32) {
        struct fs_fat32_extended_superblock *ext = (struct fs_fat32_extended_superblock *) blk->extended_superblock;
        uint64_t seek = ext->fs_info << blk->sector_shift;

        return dwrite(blk->device, &seek, blk->fsinfo, blk->sector_size);
    }

    return 0;
}

uint8_t fs_fat_lfn_checksum(const uint8_t *short_name) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) {
        sum = ((sum & 1) ? 0x80 : 0) + (sum >> 1) + short_name[i];
    }
    return sum;
}

int fs_fat_construct_short_name(const char *name, uint8_t *short_name) {
    char buf[MAXFNAMSIZ + 1];
    size_t last_dot = 0, len = strlen(name);
    len = len > MAXFNAMSIZ ? MAXFNAMSIZ : len;

    for (size_t i = 0; i < len; i++) {
        switch (name[i]) {
            case '/': return -EINVAL;
            case '.': last_dot = i;
        }
    }

    memset(short_name, 0, 11);

    if (last_dot && (last_dot + 1 < len)) {
        size_t extlen = strlen(name + last_dot + 1);
        memcpy(short_name + 8, name + last_dot + 1, extlen);
        memcpy(buf, name, len);
        buf[last_dot] = 0;
        name = buf;
    }

    strncpy((char *) short_name, name, 8);
    for (size_t i = 0; i < 11; i++) {
        if (!short_name[i])
            short_name[i] = ' ';
        else if (short_name[i] >= 0x61 && short_name[i] <= 0x7a)
            short_name[i] -= 0x20;
    }

    return 0;
}

ssize_t fs_fat_prep_entry(struct fs_fat_superblock *blk, const struct fs_direntry *parent, const char *name, uint32_t *cluster) {
    size_t namelen = strlen(name);
    if (namelen > MAXFNAMSIZ)
        return -EINVAL;

    ssize_t offset = fs_fat_find_free_entry(blk, parent, namelen, cluster);
    if (offset < 0)
        return offset;

    uint8_t shrt[11];
    int err;
    if ((err = fs_fat_construct_short_name(name, shrt)) < 0)
        return err;
    uint8_t checksum = fs_fat_lfn_checksum(shrt);

    size_t flong_needed = (namelen + 12) / 13, flong = 0;
    uint16_t chars[13];
    while (flong < flong_needed) {
        struct fs_fat_longfname *lfn = &((struct fs_fat_longfname *) blk->dat_buffer)[offset++];
        lfn->attr = 0xf;
        lfn->long_type = 0x0;
        lfn->checksum = checksum;
        lfn->zero = 0;
        lfn->seq = (uint8_t) ((flong_needed - flong) | (!flong ? 0x40 : 0));

        size_t nameoff = (size_t)((lfn->seq & ~0x40) - 1) * 13;
        for (size_t i = 0; i < 13; i++) {
            size_t si = nameoff + i;
            if (si < namelen)       chars[i] = (uint8_t) name[si];
            else if (si == namelen) chars[i] = 0x0;
            else                    chars[i] = 0xffff;
        }

        memcpy(lfn->first, &chars[0],  5 * 2);
        memcpy(lfn->second, &chars[5],  6 * 2);
        memcpy(lfn->final, &chars[11], 2 * 2);

        flong++;
    }

    struct fs_fat_direntry *ent = &((struct fs_fat_direntry *) blk->dat_buffer)[offset];
    memcpy(ent->name, shrt, 11);

    return offset;
}

int fs_fat_creat(
    uint16_t device,
    const struct fs_direntry *dir,
    const char *name,
    uint16_t type,
    const void *arg
) {
    if (type & FS_HRDLINK)
        return -ENOSUP;

    ssize_t ind = fs_get_index_for_device(device);
    if (ind < 0)
        return ind;

    struct fs_fat_superblock *blk = &fs_fat_superblocks[ind];

    struct fs_direntry file;
    ssize_t err;
    size_t ent_seek = 0;
    while ((err = fs_fat_fetch_entry(blk->device, dir, &file, &ent_seek)) > 0) {
        if (!strcmp(file.filename, name))
            return -EEXIST;
    }

    if (err < 0) return err;

    uint32_t cluster = 0;
    ssize_t ent_off = fs_fat_prep_entry(blk, dir, name, &cluster);
    if (ent_off < 0)
        return ent_off;

    struct fs_fat_direntry *ent = &((struct fs_fat_direntry *) blk->dat_buffer)[ent_off];

    ent->nt_reserved = 0;

    // TODO!
    ent->created_secs_f = 0;
    ent->created_time = 0;
    ent->created_date = 0;
    ent->last_accessed = 0;
    ent->modified_date = 0;
    ent->modified_time = (type & FS_NODE) ? *(uint16_t *) arg : 0;

    ent->cluster_low = 0;
    ent->cluster_high = 0;
    ent->size = 0;

    switch (type & 0xff) {
        case FS_FILE:   ent->attr = 0x20; break;
        case FS_DIR:    ent->attr = 0x30; break;

        case FS_SYMLINK:ent->attr = 0x80; break;

        case FS_NODE:
        case FS_FIFO:
        case FS_CTL:    ent->attr = 0x40; break;
    }

    if (type & FS_HIDDEN) ent->attr |= 0x2;

    int32_t newc = 0;
    if (type & FS_DIR || type & FS_SYMLINK) {
        newc = fs_fat_expand_cluster(blk, 0);
        if (newc < 0)
            return newc;

        ent->cluster_low = newc & 0xffff;
        ent->cluster_high = (newc >> 16) & 0xffff;
    }

    err = fs_fat_write_cluster(blk, cluster, blk->dat_buffer);

    if (newc && err >= 0) {
        if (type & FS_DIR) {
            struct fs_fat_direntry dot[2];
            memcpy(&dot[0], ent, sizeof(struct fs_fat_direntry));
            memcpy(dot[0].name, ".          ", 11);
            dot[0].attr = 0x10;

            if (dir) {
                uint32_t pdir_start = fs_fat_get_dir_start(blk, dir), parent_clus = 0;
                int32_t pdir_off = 0;
                if ((pdir_off = fs_fat_read_sector_for_entry(blk, pdir_start, 0, 0, &parent_clus)) < 0)
                    return pdir_off;

                ent = &((struct fs_fat_direntry *) blk->dat_buffer)[pdir_off];
                memcpy(&dot[1], ent, sizeof(struct fs_fat_direntry));
            } else {
                struct fs_fat32_extended_superblock *spb = (struct fs_fat32_extended_superblock *) blk->extended_superblock;
                memset(&dot[1], 0, sizeof(struct fs_fat_direntry));

                dot[1].cluster_high = (blk->fat_type & FS_FAT32) ? (spb->rootdir_cluster >> 16) & 0xffff : 0;
                dot[1].cluster_low = (blk->fat_type & FS_FAT32) ? spb->rootdir_cluster & 0xffff : 0;
            }

            memcpy(dot[1].name, "..         ", 11);
            dot[1].attr = 0x10;

            blk->current_data_buffered_sector = 0;
            memset(blk->dat_buffer, 0, blk->sectors_per_cluster << blk->sector_shift);
            memcpy(blk->dat_buffer, dot, sizeof(struct fs_fat_direntry) * 2);
        } else return -ENOSUP;

        err = fs_fat_write_cluster(blk, newc, blk->dat_buffer);
    }

    return err < 0 ? err : 0;
}
