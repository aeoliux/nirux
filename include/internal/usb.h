#pragma once

#include <pci.h>
#include <driver.h>
#include <task.h>

#define MODCTL_USB_ANNOUNCE 0x1
#define MODCTL_USB_DENOUNCE 0x2

extern struct nirux_interface_driver usb_interface;

enum USB_SPEED {
    USB_SPEED_LOW,
    USB_SPEED_FULL,
    USB_SPEED_HIGH,
    USB_SPEED_SUPER
};

enum USB_CONTROLLERS {
    USB_UHCI = 0x00,
    USB_OHCI = 0x10,
    USB_EHCI = 0x20,
    USB_XHCI = 0x30,

    USB_OTHR = 0xff, // unknown usb controller
};

enum USB_PACKET_TYPE {
    USB_PACKET_SETUP,
    USB_PACKET_DATA,
    USB_PACKET_STATUS,
    USB_PACKET_DUMMY
};

struct usb_controller_driver {
    char name[DRVNAMLEN + 1];
    uint8_t type;

    int (*port_reset)(uint32_t addr, uword_t reserved[5]);
    int (*control)(uint32_t addr, uword_t reserved[5], uint8_t usbaddr, uint8_t speed, size_t mps, uint64_t setup, uint8_t in, void *buf, size_t n);
} __attribute__((__packed__));

struct usb_device {
    uint8_t node, usbaddr;
    size_t mps;
    uint8_t status;
    uint32_t addr;
    uint8_t speed;

    uword_t reserved[5];
    struct task *usbtask;
    struct usb_controller_driver *controller;
} __attribute__((__packed__));

extern size_t usb_n_dev;
extern struct usb_device *usb_task_setup;
extern void usb_task();

// ------------------------------------------------------
//
//  OHCI
//

extern struct usb_controller_driver usb_ohci;
extern struct pci_driver pci_driver_ohci;
extern size_t ohci_initialised;

struct ohci_hcca_t {
    uint32_t itable[32];
    uint16_t curframe;
    uint16_t pad;
    uint32_t list;
    uint8_t reserved[120];
} __attribute__((__aligned__(256)));

extern volatile struct ohci_hcca_t *ohci_hcca;
extern uint32_t ohci_wdh_irqed;
void ohci_calculate_hcca_addr();
void ohci_reset(volatile uint32_t *ohci);
void ohci_rhsc(volatile uint32_t *ohci);
int ohci_control(uint32_t addr, uword_t reserved[5], uint8_t usbaddr, uint8_t speed, size_t mps, uint64_t setup, uint8_t in, void *buf, size_t n);

struct ohci_ed {
    uint32_t ctrl;
    uint32_t tailp;
    uint32_t headp;
    uint32_t nexted;
} __attribute__((__packed__));

struct ohci_td {
    uint32_t ctrl;
    uint32_t cbp;
    uint32_t nexttd;
    uint32_t bufend;
} __attribute__((__packed__));

// -----------------------------------------------------
//
// USB Packets
//

#define USB_SETDEV8 0x8000001000680
#define USB_GETDSCD 0x12000001000680
#define USB_CFGHDR9 0x9000002000680
#define USB_CFGFULL 0x2000680
#define USB_SETCONF 0x900

struct usb_desc_hdr {
    uint8_t length;
    uint8_t type;
} __attribute__((__packed__));

struct usb_desc_device {
    struct usb_desc_hdr hdr;

    uint16_t bcdusb;
    uint8_t class;
    uint8_t subclass;
    uint8_t protocol;
    uint8_t maxpacketsize;
    uint16_t vendor;
    uint16_t device;
    uint16_t bcddev;
    uint8_t imanufacturer;
    uint8_t iproduct;
    uint8_t iserial;
    uint8_t nconfigs;
} __attribute__((__packed__));