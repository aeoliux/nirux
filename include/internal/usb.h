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
} __attribute__((__packed__));

struct usb_device {
    uint8_t status;
    uint32_t addr;
    uint8_t speed;

    uword_t reserved[5];
    struct task *usbtask;
    struct usb_controller_driver *controller;
} __attribute__((__packed__));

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
void ohci_calculate_hcca_addr();
void ohci_reset(volatile uint32_t *ohci);
void ohci_rhsc(volatile uint32_t *ohci);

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