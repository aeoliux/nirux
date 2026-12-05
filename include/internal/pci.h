#pragma once

#include <device.h>
#include <driver.h>

enum pci_dev_type {
    PCI_SCSI = 0x100, // SCSI
    PCI_IDEC = 0x101, // IDE controller
    PCI_FDDC = 0x102, // PCI floppy disk controller
    PCI_AHCI = 0x106, // AHCI controller
    PCI_NVME = 0x108, // NVMe controller

    PCI_ETHR = 0x200, // Ethernet card
    PCI_NCOM = 0x280, // Other network card
    PCI_VGFB = 0x300, // VGA framebuffer device
    PCI_XGFB = 0x301, // XGA framebuffer device
    PCI_ACFB = 0x302, // 3D-accelerated graphics device
    PCI_ADIO = 0x401, // Legacy PCI audio device
    PCI_AHDA = 0x403, // HDA audio device

    PCI_HOST = 0x600, // Northbridge
    PCI_ISBR = 0x601, // Southbridge
    PCI_PCIS = 0x604, // PCI-to-ISA bridge
    PCI_PCCD = 0x605, // PCMCIA PCCard bridge
    PCI_CBUS = 0x607, // CardBus bridge
    PCI_BAUX = 0x680, // Auxiliary bridge

    PCI_USBC = 0xc03, // USB controller (UHCI, OHCI, EHCI, xHCI)
};

struct pci_device_header {
    uint16_t vendor, device;
    uint16_t command, status;
    uint8_t  revid, pif, subclass, class;
    uint8_t  cachelinesize, latency_timer, hdr, bist;
} __attribute__((__packed__));

struct pci_bar {
    uint8_t is_io:1, is_64:1, pref:1;
    uint64_t base;
    uint64_t size;
} __attribute__((__packed__));

struct pci_device {
    // driver fields
    uint8_t bus, slot, func;
    struct pci_bar bar[6];

    struct pci_device_header hdr;

    uint32_t raw_bar[6];
    uint32_t cardbus_cis;
    uint16_t subsys_ven, subsys_dev;
    uint32_t exprom_bar;
    uint8_t  capabilities_ptr, reserved[3];
    uint32_t reserved2;
    uint8_t  irq, int_pin, min_grant, max_latency;
} __attribute__((__packed__));

struct pci_cardbus_bridge {
    // driver fields
    uint8_t bus, slot, func;
    struct pci_bar bar[6];

    struct pci_device_header hdr;

    uint32_t cardbus_bar;
    uint8_t capabilities_off, reserved1;
    uint16_t sec_status;
    uint8_t pci_bus, cardbus_bus, sub_bus, cardbus_latency_timer;

    struct {
        uint32_t base, limit;
    } __attribute__((__packed__)) memory[2];

    struct {
        uint32_t base, limit;
    } __attribute__((__packed__)) io[2];

    uint8_t irq, int_pin;
    uint16_t bridge_ctrl;
    uint16_t subsys_dev, subsys_ven;
    uint32_t pcmcia_compat_addr;
} __attribute__((__packed__));

struct pci_driver {
    uint8_t vendored; // set if the driver should be assigned based on vendor:device or device class

    int (*probe)(uint32_t addr, struct pci_device *pcidev);

    size_t ids_count;
    uint32_t ids[];
} __attribute__((__packed__));

extern struct nirux_interface_driver pci_bus;

void pci_refresh_field(void *pcidev, uint8_t field);
void pci_set_field(void *pcidev, uint8_t field);

#ifdef YENTA
void yenta_configure(struct pci_cardbus_bridge *crd);
#endif
