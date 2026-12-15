#include <kmem.h>
#include <errno.h>
#include <device.h>
#include <fs.h>
#include <fs/fat.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

struct fs_fat_superblock *fs_fat_superblocks = NULL;
struct fs_fat1x_extended_superblock *fs_fat1x_extended_superblocks = NULL;
struct fs_fat32_extended_superblock *fs_fat32_extended_superblocks = NULL;
size_t fs_fat_initialised = 0;

static inline ssize_t fs_fat_kfree_if_empty(ssize_t ret) {
    if (!fs_fat_initialised) {
        kfree(fs_fat_superblocks);
        fs_fat_superblocks = NULL;
        fs_fat1x_extended_superblocks = NULL;
    }

    return ret;
}

ssize_t fs_get_index_for_device(uint16_t device) {
    for (size_t i = 0; i < fs_fat_initialised; i++)
        if (fs_fat_superblocks[i].device == device)
            return i;

    return -ENXIO;
}

int fs_fat_initialise(uint16_t device) {
    if (!fs_fat_superblocks) {
        if ((fs_fat_superblocks = kalloc(4)) == NULL) {
            printf("// fs_fat not enough memory for superblocks buffer\n");
            return fs_fat_kfree_if_empty(-ENOMEM);
        }

        fs_fat1x_extended_superblocks = (struct fs_fat1x_extended_superblock *) fs_fat_superblocks->extended_superblock;
        fs_fat32_extended_superblocks = (struct fs_fat32_extended_superblock *) fs_fat_superblocks->extended_superblock;
    }
    
    if (fs_fat_initialised >= 8) {
        printf("// fs_fat supports only up to 8 filesystems\n");
        return fs_fat_kfree_if_empty(-ENOMEM);
    }

    struct fs_fat_superblock *block = &fs_fat_superblocks[fs_fat_initialised];
    ssize_t n = dread(device, NULL, block, 512);
    if (n < 512) {
        printf("// fs_fat superblock read attempt on %x ended with %d\n", device, n);
        return fs_fat_kfree_if_empty(n < 0 ? n : -1);
    }

    struct fs_fat1x_extended_superblock *ext16 = &fs_fat1x_extended_superblocks[fs_fat_initialised];
    block->sectors_per_fat = block->sectors_per_fat16;
        
    if (!strncmp((char *) ext16->system_id, "FAT12", 5))
        block->fat_type = FS_FAT12;
    else if (!strncmp((char *) ext16->system_id, "FAT16", 5))
        block->fat_type = FS_FAT16;
    else {
        struct fs_fat32_extended_superblock *ext32 = &fs_fat32_extended_superblocks[fs_fat_initialised];
        if (strncmp((char *) ext32->system_id, "FAT32", 5)) {
            printf("// fs_fat invalid superblock on device: %x\n", (uint32_t) device);
            return fs_fat_kfree_if_empty(-ENOSUP);
        }

        block->sectors_per_fat = ext32->sectors_per_fat32;
        block->root_dir_entries = 0;
        block->fat_type = FS_FAT32;
        printf("// fs_fat32 rdc=%u, spt32=%u, spc=%u\n", ext32->rootdir_cluster, ext32->sectors_per_fat32, block->sectors_per_cluster);
    }

    block->sector_shift = __builtin_ctz(block->sector_size);
    block->sector_mask = ~(0xffff << block->sector_shift);

    size_t buffer_length = ((2 + block->sectors_per_cluster) << block->sector_shift);
    size_t pages = (buffer_length + meminfo.pagesize - 1) / meminfo.pagesize;
    printf("// fs_fat kalloc(%u / %u = %u)\n", buffer_length, meminfo.pagesize, pages);
    block->buffer = kalloc(pages);
    if (!block->buffer) {
        printf("// fs_fat not enough memory for fat buffer (length: %u, pages: %u)\n", buffer_length, pages);
        return fs_fat_kfree_if_empty(-ENOMEM);
    }

    block->device = device;

    block->current_fat_buffered_sector = 0;
    block->current_data_buffered_sector = 0;
    block->sectors_count = block->sectors_count_16 ? block->sectors_count_16 : block->sectors_count;

    printf("// fs_fat initialised device %x with FAT%u filesystem\n", device, (block->fat_type & FS_FAT12) ? 12 : ((block->fat_type & FS_FAT16) ? 16 : 32));

    return fs_fat_initialised++;
}

struct fs_driver fs_fat = {
    .name = "fat",

    .initialise = fs_fat_initialise,
    .fetch_entry = fs_fat_fetch_entry,
    .read = fs_fat_read
};