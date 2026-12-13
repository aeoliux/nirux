#include "kmem.h"
#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include <usb.h>
#include <task.h>
#include <errno.h>
#include <ioport.h>

static inline void descript(struct usb_device *usbdev, uint64_t setup, void *buf, size_t n) {
    usbdev->controller->control(
        usbdev->addr,
        usbdev->reserved,
        usbdev->usbaddr,
        usbdev->speed,
        usbdev->mps,
        setup,
        1,
        buf,
        n
    );
}

static inline void set_usbaddr(struct usb_device *usbdev) {
    uint32_t usbaddr = (usbdev->addr >> 16) & 0x7f;
    uint64_t setaddr = 0x500 | (usbaddr << 16);
    descript(usbdev, setaddr, NULL, 0);
    usbdev->usbaddr = usbaddr;

    msleep(20);
}

static inline void get_mps(struct usb_device *usbdev) {
    uint8_t buf[8];
    descript(usbdev, USB_SETDEV8, buf, 8);
    usbdev->mps = buf[7];
}

static inline void get_device_desc(struct usb_device *usbdev, struct usb_desc_device *desc) {
    descript(usbdev, USB_GETDSCD, desc, sizeof(*desc));
}

static inline size_t get_dconf_size(struct usb_device *usbdev) {
    struct usb_desc_config cfg;
    descript(usbdev, USB_CFGHDR9, &cfg, sizeof(cfg));
    return cfg.total_length;
}

static inline void get_dconf(struct usb_device *usbdev, uint8_t *buffer, size_t n) {
    descript(usbdev, USB_CFGFULL | ((uint64_t) n << 48), buffer, n);
}

static inline void set_dconf(struct usb_device *usbdev, uint8_t conf) {
    descript(usbdev, USB_SETCONF | ((uint64_t) conf << 16), NULL, 0);
}

static inline uint16_t get_lang_id(struct usb_device *usbdev) {
    struct { struct usb_desc_hdr hdr; uint16_t lang; } buf;
    descript(usbdev, USB_GETLANG, &buf, sizeof(buf));
    return (buf.hdr.length >= 4) ? buf.lang : 0x409;
}

static inline uint8_t *get_str(struct usb_device *usbdev, uint8_t str, uint8_t *buf, uint8_t n) {
    struct usb_desc_hdr hdr;

    uint64_t setup = USB_STRDESC | ((uint64_t) str << 16) | ((uint64_t) usbdev->langid << 32);
    descript(usbdev, setup | (2ULL << 48), &hdr, 2);

    uint8_t length = ((n + 2) > hdr.length) ? hdr.length : n + 2;
    descript(usbdev, setup | ((uint64_t) length << 48), buf, length);

    return buf + 2;
}

struct usb_device *usb_task_setup = NULL;
void usb_task() {
    struct usb_desc_device desc;
    size_t dconfsiz = 0;
    struct usb_device *usbdev = usb_task_setup;
    uint8_t *dma = NULL;
    usb_task_setup = NULL;

    dma = kalloc(1);
    if (!dma) {
        printf("// USBTask /dev/usb%u - no memory to allocate DMA buffer\n", (uint32_t) usbdev->node);
        thread_exit(ENOMEM);
    }

    if (!usbdev) {
        printf("// USBTask /dev/usb%u - invalid setup\n", (uint32_t) usbdev->node);
        kfree(dma);
        thread_exit(EINVAL);
    }

    if (usbdev->controller->port_reset(usbdev->addr, usbdev->reserved)) {
        printf("// USBTask /dev/usb%u - port reset failure\n", (uint32_t) usbdev->node);
        kfree(dma);
        thread_exit(EIO);
    }

    usbdev->usbaddr = 0;
    usbdev->mps = 8;

    get_mps(usbdev);
    set_usbaddr(usbdev);
    memset(&desc, 0, sizeof(desc));
    get_device_desc(usbdev, &desc);
    dconfsiz = get_dconf_size(usbdev);
    if (dconfsiz > meminfo.pagesize) {
        printf("// USBTask /dev/usb%u - device required too big config buffer\n", (uint32_t) usbdev->node);
        kfree(dma);
        thread_exit(ENOMEM);
    }

    usbdev->device = desc.device;
    usbdev->vendor = desc.vendor;
    get_dconf(usbdev, dma, dconfsiz);
    struct usb_desc_hdr *entry = (struct usb_desc_hdr *) &dma[0];
    int confval = -1;
    usbdev->ifacescount = 0;
    usbdev->endpointscound = 0;
    for (size_t i = 0; i < dconfsiz - 1; i += entry->length, entry = (struct usb_desc_hdr *) &dma[i]) {
        if (entry->type == 0x2) {
            struct usb_desc_config *cfg = (struct usb_desc_config *) entry;
            if (confval != -1) break;
            confval = cfg->confval;
        } else if (entry->type == 0x4) {
            struct usb_desc_iface *iface = (struct usb_desc_iface *) entry;
            if (usbdev->ifacescount < 8) {
                if (!usbdev->ifacescount) {
                    usbdev->class = iface->class;
                    usbdev->protocol = iface->protocol;
                }

                usbdev->ifaces[usbdev->ifacescount++] = iface->iface;
            }
        } else if (entry->type == 0x5) {
            struct usb_desc_endpoint *e = (struct usb_desc_endpoint *) entry;
            if (usbdev->endpointscound < 8)
                usbdev->endpoints[usbdev->endpointscound++] = e->eaddr;
        }
    }

    set_dconf(usbdev, confval);
    usbdev->langid = get_lang_id(usbdev);

    printf("// USBTask /dev/usb%u - vendor:device = %x:%x, class:prot=%x:%x\n", usbdev->node, usbdev->vendor, usbdev->device, usbdev->class, usbdev->protocol);
    puts("// |------ ");
    uint8_t strs[] = { desc.imanufacturer, desc.iproduct, desc.iserial };
    for (size_t i = 0; i < 3; i++) {
        if (strs[i]) {
            uint8_t buf[255];

            uint8_t *str = get_str(usbdev, strs[i], buf, 253);
            for (uint8_t j = 0; j < buf[0] - 2; j += 2) {
                putchar(str[j]);
            }

            if (i < 2) putchar(',');

            putchar(' ');
        }
    }

    puts("(endpoints: ");
    for (uint8_t i = 0; i < usbdev->endpointscound; i++) {
        printf("%x%s", usbdev->endpoints[i], (i < usbdev->endpointscound - 1) ? " " : "");
    }

    puts(")\n");

    while (usbdev->status) suspend();

    printf("// USBTask /dev/usb%u - device disconnected.\n");
    kfree(dma);

    thread_exit(0);
}
