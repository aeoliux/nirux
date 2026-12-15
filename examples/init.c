extern char **environ;

long syscall(long call, ...);
int puts(const char *str);
char *i32toa(char *dst, unsigned int n, unsigned char base, unsigned char unsig);

int main(int argc, char **argv) {
    char buf[16];
    puts("init: mounting /dev/fdblk0 (0x900) as /mnt\n");
    if ((int) syscall(0xfffc, 0x900, "/mnt", "fat") < 0) {
        puts("init: failed to mount /\n");
    } else {
        puts("init: mounted /dev/fdblk0 on /mnt\n");
        puts("init: reading /mnt/syslinux.cfg\n");

        int fd = syscall(5, "/mnt/syslinux.cfg", 0x1);
        if (fd >= 0) {
            unsigned int n;
            while ((n = syscall(3, fd, buf, 16)))
                syscall(4, 1, buf, n);
        }
    }

    int pid = syscall(2);
    if (!pid) {
        puts("init: cloned!\n");

        for (int i = 0; i < 500000; i++);

        puts("init: cloned exiting with code 100!\n");

        syscall(1, 100);
    }

    puts("init: child spawned, pid = ");
    i32toa(buf, pid, 10, 1);
    puts(buf);
    puts("\n");

    for (int i = 0; i < 2000000; i++);

    int wstatus;
    if (syscall(7, pid, &wstatus, 0) >= 0) {
        i32toa(buf, wstatus & 0xff, 10, 0);
        puts("init: child exited with code = ");
        puts(buf);
        puts("\n");
    }

    char inp[128];
    int r;
    while (1) {
        if ((r = syscall(3, 0, inp, 128)) < 0)
            puts("init: read error\n");
        else {
            puts("Typed: ");
            syscall(4, 1, inp, r);
        }
    }

    return 0;
}
