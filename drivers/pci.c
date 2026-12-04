#include <device.h>
#include <driver.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <pci.h>
#include <ioport.h>

static inline uint32_t pci_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    return (1 << 31) | ((uint32_t) bus << 16) | ((uint32_t) (slot & 0x1f) << 11) | ((uint32_t) (func & 0x7) << 8) | (offset & 0xfc);
}

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    outl(0xcf8, pci_addr(bus, slot, func, offset));
    return inl(0xcfc);
}

static void pci_write32(uint32_t data, uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    outl(0xcf8, pci_addr(bus, slot, func, offset));
    outl(0xcfc, data);
}

static uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t val32 = pci_read32(bus, slot, func, offset);
    return (uint16_t)((val32 >> ((offset & 2) * 8)) & 0xffff);
}

static uint8_t pci_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t val32 = pci_read32(bus, slot, func, offset);
    return (uint8_t)((val32 >> ((offset & 3) * 8)) & 0xff);
}

static void pci_refresh_field(struct pci_device *pcidev, uint8_t field) {
    uint32_t *raw = (uint32_t *) ((uint8_t *) pcidev + field + 3);
    *raw = pci_read32(pcidev->bus, pcidev->slot, pcidev->func, field);
}

void pci_refresh_status(struct pci_device *pcidev) {
    pci_refresh_field(pcidev, 4);
}

void pci_setup_struct(struct pci_device *pcidev, size_t structsiz, uint8_t bus, uint8_t slot, uint8_t func) {
    pcidev->bus = bus;
    pcidev->slot = slot;
    pcidev->func = func;

    uint16_t command = pci_read32(bus, slot, func, 4);
    pci_write32(command & ~3, bus, slot, func, 4);

    for (size_t i = 0; i < structsiz / sizeof(uint32_t); i++)
        pci_refresh_field(pcidev, i * 4);

    pci_write32(command, bus, slot, func, 4);
}

int pci_probe_slot(const char *source, uint8_t bus, uint8_t slot) {
    uint16_t vendor = pci_read16(bus, slot, 0, 0);
    if (vendor == 0xffff)
        return 0;

    uint8_t hdr = pci_read8(bus, slot, 0, 0xe);
    uint8_t nfunc = (hdr & 0x80) ? 8 : 1;

    for (uint8_t func = 0; func < nfunc; func++) {
        uint16_t fvendor = pci_read16(bus, slot, func, 0);
        if (fvendor == 0xffff)
            continue;

        uint16_t fdevice = pci_read16(bus, slot, func, 2);
        uint32_t ftype = pci_read32(bus, slot, func, 8) >> 8;
        uint16_t fclass = ftype >> 8;
        uint8_t pif = ftype & 0xff;
        uint16_t fhdr = pci_read8(bus, slot, func, 0xe) & ~0x80;

        printf("// %s %x:%x.%x - %x:%x (hdr: %x, class: %x)\n", source, (uint32_t) bus, (uint32_t) slot, (uint32_t) func, (uint32_t) fvendor, (uint32_t) fdevice, (uint32_t) fhdr, (uint32_t) fclass);

        uint8_t pcidev[76];
        pci_setup_struct((struct pci_device *) pcidev, (fhdr == 0x2) ? sizeof(struct pci_cardbus_bridge) - 3 : sizeof(struct pci_device) - 3, bus, slot, func);

        if (fhdr == 0x2) {
#ifdef YENTA
            struct pci_cardbus_bridge *cardbus = (struct pci_cardbus_bridge *) cardbus;

#endif
        } else if (!fhdr) {
            struct pci_device *pcidev = (struct pci_device *) pcidev;
        }

        for (int i = 0; i < 6; i++)
            printf("%x ", *(uint32_t *)(&pcidev[0x13 + i * sizeof(uint32_t)]));

        putchar('\n');

        char *c = NULL;
        switch (fclass) {
            case PCI_SCSI: c = "SCSI controller"; break;
            case PCI_IDEC: c = (pif & 0x80) ? "IDE controller with DMA support" : "IDE controller (no DMA)"; break;
            case PCI_FDDC: c = "PCI floppy disk drive controller"; break;
            case PCI_AHCI: c = "SATA AHCI controller"; break;
            case PCI_NVME: c = "NVMe controller"; break;
                    
            case PCI_ETHR: c = "Ethernet controller"; break;
            case PCI_NCOM: c = "Auxiliary network device"; break;
            case PCI_VGFB: c = "VGA framebuffer device"; break;
            case PCI_XGFB: c = "XGA framebuffer device"; break;
            case PCI_ACFB: c = "3D-accelerated graphics device"; break;
            case PCI_ADIO: c = "Legacy audio controller"; break;
            case PCI_AHDA: c = "HD Audio controller"; break;
                    
            case PCI_HOST: c = "Northbridge"; break;
            case PCI_ISBR: c = "Southbridge"; break;
            case PCI_PCIS: c = "PCI-to-ISA bridge"; break;
            case PCI_PCCD: c = "PCMCIA PCCard ISA bridge"; break;
            case PCI_CBUS: c = "CardBus PCCard PCI bridge"; break;
            case PCI_BAUX: c = "Auxiliary bridge"; break;

            case PCI_USBC:
                switch (pif) {
                    case 0x00: c = "Intel/VIA UHCI USB1/2 host controller"; break;
                    case 0x10: c = "OHCI USB1 host controller"; break;
                    case 0x20: c = "EHCI USB2 host controller"; break;
                    case 0x30: c = "xHCI USB3 host controller"; break;
                    default: c = "Auxiliary USB device (no host)"; break;
                }
                break;
        }

        if (c) printf("// |-- %s\n", c);

//         uint8_t pcidev[76];
//         pci_setup_struct((struct pci_device *) pcidev, (fhdr == 0x2) ? sizeof(struct pci_cardbus_bridge) - 3 : sizeof(struct pci_device) - 3, bus, slot, func);

//         if (fhdr == 0x2) {
// #ifdef YENTA
//             struct pci_cardbus_bridge *cardbus = (struct pci_cardbus_bridge *) cardbus;

// #endif
//         } else if (!fhdr) {
//             struct pci_device *pcidev = (struct pci_device *) pcidev;
//         }
    }

    return 0;
}

static int pci_probe() {
    puts("// enumerating PCI bus devices\n");

    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            pci_probe_slot("PCI", bus, slot);
        }
    }

    puts("// PCI bus initialisation completed\n");

    return 0;
}

ssize_t pci_read(uint8_t major, uint8_t minor, size_t seek, void *restrict buf, size_t n) {
    // implement read

    return -ENOSUP;
}

ssize_t pci_write(uint8_t major, uint8_t minor, size_t seek, const void *buf, size_t n) {
    // implement write

    return -ENOSUP;
}

int pci_ioctl(uint8_t major, uint8_t minor, int op, void *arg) {
    // implement ioctl commands

    return -ENOSUP;
}

int pci_modctl(uword_t op, void *arg) {
    switch (op) {
        // implement mod control commands

        default:
            if (op & 0xf0000000) {
                uint8_t minor = (op >> 8) & 0xff;

                memcpy(arg, "pci", 4);
                size_t length = strlen(arg);
                if (length < DRVNAMLEN - 2) {
                    i32toa(arg + strlen(arg), (uint32_t) minor, 10, 1);
                }
                
                return 0;
            }
    }

    return -EINVAL;
}

int pci_init(void *arg) {
    int err;
    if ((err = claim_device_node(16, &pci_bus)) < 0)
        return err;

    return pci_probe();
}

struct nirux_interface_driver pci_bus = {
    .name = "pcibus",
    .init = pci_init,
    .read = pci_read,
    .write = pci_write,
    .ioctl = pci_ioctl,
    .modctl = pci_modctl,
};
