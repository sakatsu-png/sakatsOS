#include "pci.h"
#include "io.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

uint32_t pci_read_dword(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = (uint32_t)(
        ((uint32_t)1 << 31) |
        ((uint32_t)bus << 16) |
        ((uint32_t)(slot & 0x1F) << 11) |
        ((uint32_t)(func & 0x07) << 8) |
        (offset & 0xFC)
    );
    outl(PCI_CONFIG_ADDR, address);
    return inl(PCI_CONFIG_DATA);
}

void pci_write_dword(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value) {
    uint32_t address = (uint32_t)(
        ((uint32_t)1 << 31) |
        ((uint32_t)bus << 16) |
        ((uint32_t)(slot & 0x1F) << 11) |
        ((uint32_t)(func & 0x07) << 8) |
        (offset & 0xFC)
    );
    outl(PCI_CONFIG_ADDR, address);
    outl(PCI_CONFIG_DATA, value);
}

static void fill_device_info(uint8_t bus, uint8_t slot, uint8_t func, struct pci_device *dev) {
    uint32_t id_reg    = pci_read_dword(bus, slot, func, 0x00);
    uint32_t class_reg = pci_read_dword(bus, slot, func, 0x08);
    uint32_t bar0_reg  = pci_read_dword(bus, slot, func, 0x10);
    uint32_t irq_reg   = pci_read_dword(bus, slot, func, 0x3C);

    dev->bus        = bus;
    dev->slot       = slot;
    dev->func       = func;
    dev->vendor_id  = (uint16_t)(id_reg & 0xFFFF);
    dev->device_id  = (uint16_t)((id_reg >> 16) & 0xFFFF);
    dev->class_code = (uint8_t)((class_reg >> 24) & 0xFF);
    dev->subclass   = (uint8_t)((class_reg >> 16) & 0xFF);
    dev->bar0       = bar0_reg;
    dev->irq_line   = (uint8_t)(irq_reg & 0xFF);
}

int pci_find_device(uint16_t vendor_id, uint16_t device_id, struct pci_device *out_dev) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t reg0 = pci_read_dword((uint8_t)bus, slot, func, 0x00);
                uint16_t vid = (uint16_t)(reg0 & 0xFFFF);
                if (vid == 0xFFFF) {
                    if (func == 0) break;
                    continue;
                }
                uint16_t did = (uint16_t)((reg0 >> 16) & 0xFFFF);
                if (vid == vendor_id && did == device_id) {
                    if (out_dev) fill_device_info((uint8_t)bus, slot, func, out_dev);
                    return 1;
                }
            }
        }
    }
    return 0;
}

void pci_scan_all(void (*callback)(const struct pci_device *dev)) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t reg0 = pci_read_dword((uint8_t)bus, slot, func, 0x00);
                uint16_t vid = (uint16_t)(reg0 & 0xFFFF);
                if (vid == 0xFFFF) {
                    if (func == 0) break;
                    continue;
                }
                struct pci_device dev;
                fill_device_info((uint8_t)bus, slot, func, &dev);
                if (callback) callback(&dev);
            }
        }
    }
}
