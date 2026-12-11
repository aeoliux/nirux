#include <pci.h>
#include <errno.h>
#include <stdio.h>
#include <timer.h>
#include <ioport.h>
#include <usb.h>

static void ohci_pci_reset(struct pci_device *pcidev) {
    ohci_reset((volatile uint32_t *) pcidev->bar[0].base);
}

void ohci_pci_irq(struct pci_device *pcidev) {
    if (!(pci_bar_read32(pcidev->bar, 0x10) & 0x80000000))
        return;

    uint32_t status = pci_bar_read32(pcidev->bar, 0xc) & (pci_bar_read32(pcidev->bar, 0x10) & ~0x80000000);
    if (!status)
        return;

    volatile uint32_t *ohci = (volatile uint32_t *) pcidev->bar[0].base;
    if (status & 0x40) {
        ohci_rhsc(ohci);
    }

    if (status & 0x2) {
        ohci_wdh_irqed++;

        uint32_t h = ohci_hcca->list & ~0xF;
        ohci_hcca->list = 0;
    }

    if (status & ~0x42) {
        printf("// OHCI-PCI IRQ %x\n", status);
    }

    pci_bar_write32(pcidev->bar, 0xc, status);
}

int ohci_pci_probe(struct pci_device *pcidev) {
    if (ohci_initialised) {
        printf("// OHCI - only one controller at the time is supported\n");
        return -EAGAIN;
    }

    if (!pcidev->bar[0].base) {
        printf("// OHCI controller does not expose BAR0\n");
        return -ENXIO;
    }

    if (pcidev->bar[0].is_io) {
        printf("// OHCI controller via I/O space is unsupported\n");
        return -ENOSUP;
    }

    pci_refresh_field(pcidev, 4);
    pcidev->hdr.command &= 0x401;
    pcidev->hdr.command |= 0x6;
    pci_set_field(pcidev, 4);

    uint32_t rev = pci_bar_read32(pcidev->bar, 0x0);
    if (rev == ~0U) {
        printf("// OHCI controller unavailable\n");
        return -EAGAIN;
    }

    printf("// OHCI controller revision: %x\n", rev);

    uint32_t ctrl = pci_bar_read32(pcidev->bar, 0x4);
    if (ctrl & 0x100) {
        printf("// OHCI fixing ownership\n");
        uint32_t cmdstat = pci_bar_read32(pcidev->bar, 0x8);
        cmdstat |= 0x3;
        pci_bar_write32(pcidev->bar, 0x8, cmdstat);

        uint64_t timeout = timer_elapsed + 500;
        while (timeout >= timer_elapsed && ((ctrl = pci_bar_read32(pcidev->bar, 0x4)) & 0x100)) suspend();

        if (ctrl & 0x100) {
            printf("// OHCI OwnershipChangeRequest failed\n");
            return -EIO;
        }
    }

    pcidev->driver = &pci_driver_ohci;
    ohci_pci_reset(pcidev);
    pcidev->driver = NULL;
    
    return ohci_initialised ? 0 : -EIO;
}

int ohci_pci_unprobe(struct pci_device *pcidev) {
    return -ENOSUP;
}

struct pci_driver pci_driver_ohci = {
    .vendored = 0,
    .probe = ohci_pci_probe,
    .unprobe = ohci_pci_unprobe,
    .irq = ohci_pci_irq,
    .ids_count = 1,
    .ids = { 0xc0310 }
};