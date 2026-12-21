#include "driver.h"
#include <cmdline.h>
#include <panic.h>
#include <stdint.h>
#include <fs.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <x86floppy.h>
#include <irq.h>
#include <fbdev.h>
#include <stdio.h>
#include <termdrv.h>
#include <vtt.h>
#include <kmem.h>
#include <uname.h>
#include <timer.h>
#include <device.h>
#include <block.h>
#include <ioport.h>
#include <fs/fat.h>
#include <task.h>
#include <ssb.h>
#include <ata.h>
#include <input.h>
#include <pci.h>
#include <usb.h>

// static inline void msleep(size_t ms) {
//     size_t target = timer_elapsed + ms;
//     while (timer_elapsed < target) suspend();
// }

static int list_dir_recursively(const char *path, size_t margin) {
    struct fs_direntry entry;
    size_t seek = 0;
    ssize_t result;
    char buf[MAXPATHSIZ + 1];

    while ((result = fs_read_dir(path, &seek, &entry)) > 0) {
        for (size_t i = 0; i < margin; i++)
           putchar('-');
        printf("/%s - %u KB, ref=%x, pref=%x\n", entry.filename, (uint32_t) entry.size / 1024, (uint32_t) entry.ref, (uint32_t) entry.parent_ref);

        if (
            entry.type & FS_DIR
            && !(entry.filename[0] == '.' && (entry.filename[1] == '.' || entry.filename[1] == 0))
            && (strlen(entry.filename) + strlen(buf)) < MAXFNAMSIZ - 1
        ) {
            memset(buf, 0, sizeof buf);
            strcpy(buf, path);
            //if (path[1]) strcat(buf, "/");
            strcat(buf, "/");

            strcat(buf, entry.filename);

            if ((result = list_dir_recursively(buf, strlen(buf) - 1)) < 0)
                return result;
        }
    }

    if (result < 0 || !margin) printf("Done with result = %d\n", result);
    return result;
}

// static uint8_t task_finished = 0;
// static void simple_task() {
//     // printf("Listing / recursively:\n");
//     // list_dir_recursively("/", 0);


//     task_finished = 1;
//     exit(0);
// }

struct ssb_header *ssb_payload = NULL;
size_t ssb_payload_size = 0;

void kmain() {
    //
    // ONLY BASIC TESTS HERE
    //

    void *ret = __builtin_return_address(0);

    // register syscall
    register_syscall();

    tasking_init();

    // initialise interfaces
    pseudo_interface.init(NULL);
    video_interface.init(NULL);
    terminal_interface.init(NULL);
    block_interface.init(NULL);
    input_interface.init(NULL);
    usb_interface.init(NULL);

    // initialise vga console driver
    vga_console_init();

    // initialise virtual terminal
    if(vtt_initialise(4)) return;
    puts("// Initialised virtual terminal driver\n");

    block_floppy_driver.probe();

    pci_bus.init(NULL);
    block_ata.probe();

    // while (1) suspend();

    input_ps2pc.initialise();

    // uint16_t seek = 0;
    // struct nirux_device_info dev = {{0}, {0}, 0, 0};
    // printf("// Boot-time populated devices:\n");
    // while (dinfo(&seek, &dev) != -1) {
    //     if (!dev.major || dev.major == 9) continue;
    //     printf("//     %s: /dev/%s (%u:%u)\n", dev.driver, dev.name, (uint32_t) dev.major, (uint32_t) dev.minor);
    // }

    printf("// Nirux %s %s\n", UNAME_M, UNAME_R);
    printf("// Kcmdline: \"%s\"\n", kcmdline);
    printf("// %u KB total memory\n", (meminfo.total - meminfo.reserved) / 1024);
    printf("// %u KB used\n", (meminfo.used - meminfo.reserved) / 1024);
    printf("// Kernel initialised, %u.%u ms elapsed\n", (uint32_t) timer_elapsed, (uint32_t) timer_elapsed_f);

    int result = 0;
    if ((result = fs_mount(0, "/dev", &fs_devfs)) < 0)
        panic("couldn't mount /dev: %d", ret, result);

    printf("// Mounted devfs on /dev\n");

    const char *argv[] = {"init", NULL};
    if (ssb_payload_size && ssb_payload) {
        printf("// Executing ssb payload as init script\n");
        if ((result = exec_ssb(SSB_SRC_MEM, (uword_t) ssb_payload, argv, NULL, NULL)) < 0)
            panic("payload execution failed, exec_ssb = %d", ret, result);
    } else if (1) {
        char rootvol[32];
        if (!kcmdline_get("root", rootvol, 32)) {
            printf("// Root volume not specified - switching to default mount\n");
            strcpy(rootvol, "/dev/fdblk0");
        }

        struct fs_direntry ent;
        struct fs *mnt;
        result = fs_resolve_file(rootvol, &mnt, &ent);
        if (result)
            panic("node %s not accessible in devfs, fs_resolve_file = %d", ret, rootvol, result);

        printf("// Attempting to mount %s (FAT) as /\n", rootvol);
        if ((result = fs_mount_root(ent.ref, &fs_fat)))
            panic("couldn't mount %s, fs_mount = %d", ret, rootvol, result);

        // struct fs_direntry abc;
        // result = fs_resolve_file("/abcdefghijklmnopqrstuvwxyz", &mnt, &abc);
        // if (result >= 0) {
           result = fs_fat_creat(ent.ref, NULL, "some random directory", FS_DIR, NULL);
           printf("result: %d\n", result);
        // }

        list_dir_recursively("/", 0);

        int fd;
        printf("// /init\n");
        if ((fd = open("/init", O_EXEC)) < 0)
            panic("couldn't execute /init, open = %d", ret, fd);

        if ((result = exec_ssb(SSB_SRC_FILE, (uword_t) fd, argv, NULL, NULL)) < 0)
            panic("/init execution failed, exec_ssb = %d", ret, result);
    } else panic("no /", ret);

    // idisable();
    while (1) suspend();
}
