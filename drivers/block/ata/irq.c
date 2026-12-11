#include <pci.h>
#include <ata.h>
#include <irq.h>
#include <ioport.h>

void ata_common_irq(uint8_t bus) {
    struct ata_controller *c = &ata_controllers[bus];

    uint8_t st = inb(c->io + ISAATA_REG_STATUS);

    if (st & 0x21) {
        c->irq_status = inb(c->io + ISAATA_REG_ERR);
        c->irq_buf = NULL;
        return;
    }

    c->irq_status = 0;

    if (!(st & 0x8))
        return;

    size_t n = 0;
    size_t expect = 256;
    while (n < 256) {
        uint16_t word = inw(c->io + ISAATA_REG_DATA);

        if (c->irq_buf && c->irq_expect) {
            *c->irq_buf++ = word;
            c->irq_expect--;
        }

        n++;
    }

    if (!c->irq_expect) c->irq_buf = NULL;
}

uword_t ata_isa_irq(struct handler_args *args) {
    ata_common_irq(args->int_no - 0x2e);
    return 0;
}

void ata_pci_irq(struct pci_device *pcidev) {

}
