#include <signal.h>
#include <sys/wait.h>
#include <task.h>
#include <usb.h>
#include <device.h>
#include <driver.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

struct usb_device usb_devices[32];
size_t usb_n_dev = 0;

ssize_t usb_read(uint8_t major, uint8_t minor, size_t seek, void *restrict buf, size_t n) {
    // implement read

    return -ENOSUP;
}

ssize_t usb_write(uint8_t major, uint8_t minor, size_t seek, const void *buf, size_t n) {
    // implement write

    return -ENOSUP;
}

int usb_ioctl(uint8_t major, uint8_t minor, int op, void *arg) {
    // implement ioctl commands

    return -ENOSUP;
}

static inline ssize_t find_by_addr(uint32_t addr) {
    for (size_t i = 0; i < usb_n_dev; i++)
        if (usb_devices[i].addr == addr)
            return i;

    return -1;
}

int usb_modctl(uword_t op, void *arg) {
    struct usb_device *dev = (struct usb_device *) arg;
    ssize_t p;

    switch (op) {
        case MODCTL_USB_ANNOUNCE:
            if (!dev || !dev->controller)
                return -EINVAL;

            p = find_by_addr(dev->addr);
            size_t dst = (p >= 0) ? p : usb_n_dev++;
            if (dst >= 32) {
                if (usb_n_dev > 32) usb_n_dev--;

                for (dst = 0; dst < 32; dst++)
                    if (!usb_devices[dst].status)
                        break;

                if (dst >= 32) {
                    printf("// USB devices limit reached, cannot initialise more\n");
                    return -EAGAIN;
                }
            }

            memcpy(&usb_devices[dst], dev, sizeof(struct usb_device));
            populate_device_node(20, dst);

            usb_task_setup = &usb_devices[dst];
            usb_task_setup->usbtask = task_create(~0U, (uword_t) usb_task, 0);
            usb_task_setup->usbtask->state = TASK_RUNNING;

            printf("// USB populated %s-speed device on /dev/usb%u\n", (
                (dev->speed == USB_SPEED_LOW) ?
                    "low" :
                ((dev->speed == USB_SPEED_FULL) ?
                    "full" :
                ((dev->speed == USB_SPEED_HIGH) ?
                    "high" :
                ((dev->speed == USB_SPEED_SUPER) ?
                    "super" :
                    "unknown"
                )))
            ), dst);
            
            return dst;
        
        case MODCTL_USB_DENOUNCE:
            if (!dev || !dev->controller)
                return -EINVAL;

            p = find_by_addr(dev->addr);
            if (p < 0)
                return -ENXIO;

            usb_devices[p].status = 0;

            kill(usb_devices[p].usbtask->pid, SIGKILL);
            int dummy;
            waitpid(usb_devices[p].usbtask->pid, &dummy, 0);

            printf("// USB device /dev/usb%u disconnected\n", p);

            return p;

        default:
            if (op & 0xf0000000) {
                uint8_t major = op & 0xff;
                uint8_t minor = (op >> 8) & 0xff;

                memcpy(arg, "usb", 4);
                size_t length = strlen(arg);
                if (length < DRVNAMLEN - 2) {
                    i32toa(arg + strlen(arg), (uint32_t) minor, 10, 1);
                }
                
                return 0;
            }
    }

    return -EINVAL;
}

int usb_init(void *arg) {
    memset(usb_devices, 0, sizeof(usb_devices));
    return claim_device_node(20, &usb_interface);
}

struct nirux_interface_driver usb_interface = {
    .name = "usb",
    .init = usb_init,
    .read = usb_read,
    .write = usb_write,
    .ioctl = usb_ioctl,
    .modctl = usb_modctl,
};
