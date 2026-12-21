#include <pci.h>
#include <ata.h>
#include <irq.h>
#include <ioport.h>
#include <stdio.h>

void ata_common_irq(uint8_t bus) {
    struct ata_controller *c = &ata_controllers[bus];

    uint8_t st = inb(c->io + ISAATA_REG_STATUS);
    c->irq_status = 0x100;

    if (c->curindma) {
        uint8_t bm_stat = inb(c->dma + 0x2);
        if (bm_stat & 0x4) {
            outb(c->dma + 0, c->curindma == 0x8 ? 0x8 : 0x0);
            outb(c->dma + 2, (bm_stat & 0x60) | 0x6);
            c->irq_status = (bm_stat << 8) | (st & 0x21) | 0x100;
            return;
        }
    }

    if (st & 0x21) {
        c->irq_status |= (uint16_t) inb(c->io + ISAATA_REG_ERR);
        c->irq_buf = NULL;
        return;
    }

    if (!(st & 0x8) || !c->irq_expect)
        return;

    size_t n = 0;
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
