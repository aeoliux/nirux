#include <pci.h>
#include <usb.h>

struct pci_driver *pci_drivers[] = {
    &pci_driver_ohci
};

const size_t pci_drivers_count = sizeof(pci_drivers) / sizeof(struct pci_driver *);
