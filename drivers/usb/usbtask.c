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

struct usb_device *usb_task_setup = NULL;
void usb_task() {
    struct usb_device *usbdev = usb_task_setup;
    usb_task_setup = NULL;

    printf("// USBTask /dev/usb%u - initialising\n");

    if (!usbdev) {
        printf("// USBTask /dev/usb%u - invalid setup\n", usbdev->addr);
        thread_exit(EINVAL);
    }
    
    if (usbdev->controller->port_reset(usbdev->addr, usbdev->reserved)) {
        printf("// USBTask /dev/usb%u - port reset failure\n", usbdev->addr);
        thread_exit(EIO);
    }

    usbdev->usbaddr = 0;
    usbdev->mps = 8;

    get_mps(usbdev);
    set_usbaddr(usbdev);

    struct usb_desc_device desc;
    memset(&desc, 0, sizeof(desc));
    get_device_desc(usbdev, &desc);

    printf("// USBTask /dev/usb%u - device=%x:%x, class=%x:%x\n", (uint32_t) usbdev->node, (uint32_t) desc.vendor, (uint32_t) desc.device, (uint32_t) desc.class, (uint32_t) desc.subclass);

    while (usbdev->status) suspend();

    printf("// USBTask /dev/usb%u - device disconnected.\n");

    thread_exit(0);
}