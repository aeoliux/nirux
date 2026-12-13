#include <task.h>
#include <device.h>
#include <driver.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <input.h>
#include <modctl.h>
#include <kmem.h>
#include <ioport.h>

extern struct nirux_interface_driver input_interface;

struct nirux_input_device input_kybrd_fifo[16];
struct nirux_input_device input_mouse_fifo[16];
struct nirux_input_device input_inaux_fifo[16];
static size_t kybrd_n = 0, mouse_n = 0, inaux_n = 0;

static inline int identify(uint8_t major, uint8_t minor, struct nirux_input_device **dev) {
    size_t *index;
    struct nirux_input_device *arr;
    switch (major) {
        case 1:
            index = &kybrd_n;
            arr = input_kybrd_fifo;
            break;
        case 2:
            index = &mouse_n;
            arr = input_mouse_fifo;
            break;
        case 3:
            index = &inaux_n;
            arr = input_inaux_fifo;
            break;
        default: return -EINVAL;
    }

    if (minor >= *index) return -ENOMEM;

    if (arr[minor].type) {
        *dev = &arr[minor];
        return 0;
    } else {
        return -ENXIO;
    }
}

static inline char flush_char(struct nirux_input_device *dev) {
    size_t current = *(dev->fifo_i);
    while (current == *(dev->fifo_i)) suspend();

    return dev->fifo[current];
}

ssize_t input_read(uint8_t major, uint8_t minor, uint64_t seek, void *restrict buf, size_t n) {
    struct nirux_input_device *dev = NULL;
    int ret;
    if ((ret = identify(major, minor, &dev))) return ret;

    if (!n) {
        size_t r = *dev->fifo_i;
        memcpy(buf, dev->fifo, r);
        *dev->fifo_i = 0;
        memset(dev->fifo, 0, r);
        return r;
    } else if (n == 1) {
        ((uint8_t *) buf)[0] = flush_char(dev);
        (*dev->fifo_i)--;
        return 1;
    } else {
        size_t r = 0;
        size_t ready = n > *(dev->fifo_i) ? *(dev->fifo_i) : n;
        memcpy(buf, dev->fifo, ready);

        size_t down = *dev->fifo_i - ready;
        *dev->fifo_i = down;
        memcpy(dev->fifo, dev->fifo + ready, down);
        r += ready;

        while (r < n) {
            ((uint8_t *) buf)[r++] = flush_char(dev);
        }

        *dev->fifo_i = n - r;

        return r;
    }
}

ssize_t input_write(uint8_t major, uint8_t minor, uint64_t seek, const void *buf, size_t n) {
    struct nirux_input_device *dev = NULL;
    int ret;
    if ((ret = identify(major, minor, &dev))) return ret;
    if (!dev->drv) return -ENXIO;

    return dev->drv->ask(dev, buf, n);
}

int input_ioctl(uint8_t major, uint8_t minor, int op, void *arg) {
    struct nirux_input_device *dev = NULL;
    int ret;
    if ((ret = identify(major, minor, &dev))) return ret;

    switch (op) {
        case IOINPSETAC:
            if (!current_task->is_kthread)
                return -EPERM;

            dev->action = arg;
            return 0;
    }

    return -ENOSUP;
}

int input_modctl(uword_t op, void *arg) {
    struct nirux_input_device *dev;
    switch (op) {
        case MODCTLREGIST:
            dev = (struct nirux_input_device *) arg;
            if (!dev->type) return -EINVAL;

            uint8_t major;
            size_t *index;
            struct nirux_input_device *arr;
            switch (dev->type & 0xf) {
                case INPUT_KYBRD:
                    major = 1;
                    index = &kybrd_n;
                    arr = input_kybrd_fifo;
                    break;
                case INPUT_MOUSE:
                    major = 2;
                    index = &mouse_n;
                    arr = input_mouse_fifo;
                    break;
                case INPUT_INAUX:
                    major = 3;
                    index = &inaux_n;
                    arr = input_inaux_fifo;
                    break;
                default: return -EINVAL;
            }

            if (*index >= 16) return -ENOMEM;

            memcpy(&arr[*index], dev, sizeof(struct nirux_input_device));
            populate_device_node(major, *index);

            return (*index)++;
        default:
            if (op & 0xf0000000) {
                uint8_t major = op & 0xff;
                uint8_t minor = (op >> 8) & 0xff;

                switch (major) {
                    case 1: if (minor >= kybrd_n) return -ENXIO; memcpy(arg, "kbd", 4); break;
                    case 2: if (minor >= mouse_n) return -ENXIO; memcpy(arg, "mous", 5); break;
                    case 3: if (minor >= inaux_n) return -ENXIO; memcpy(arg, "inaux", 6); break;
                    default: return -EINVAL;
                }

                size_t length = strlen(arg);
                if (length < DRVNAMLEN - 2) {
                    i32toa(arg + strlen(arg), (uint32_t) minor, 10, 1);
                }

                return 0;
            }
    }

    return -EINVAL;
}

int input_init(void *arg) {
    claim_device_node(1, &input_interface);
    claim_device_node(2, &input_interface);
    claim_device_node(3, &input_interface);
    return 0;
}

struct nirux_interface_driver input_interface = {
    .name = "input",
    .init = input_init,
    .read = input_read,
    .write = input_write,
    .ioctl = input_ioctl,
    .modctl = input_modctl,
};
