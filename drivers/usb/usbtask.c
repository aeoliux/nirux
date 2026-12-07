#include <stdio.h>
#include <usb.h>
#include <task.h>
#include <errno.h>

struct usb_device *usb_task_setup = NULL;
void usb_task() {
    struct usb_device *usbdev = usb_task_setup;

    if (!usb_task_setup)
        thread_exit(EINVAL);

    if (usbdev->controller->port_reset(usbdev->addr, usbdev->reserved)) {
        printf("// USBTask for %x - port reset failure\n", usbdev->addr);
        thread_exit(EIO);
    }

    thread_exit(0);
}