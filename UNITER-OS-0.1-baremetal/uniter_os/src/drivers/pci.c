#include "uniter/drivers.h"
#include "uniter/io.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31)
                  | ((uint32_t)bus << 16)
                  | ((uint32_t)slot << 11)
                  | ((uint32_t)func << 8)
                  | (offset & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

const char *pci_class_name(uint8_t class_code) {
    switch (class_code) {
        case 0x00: return "Legacy";
        case 0x01: return "Mass Storage";
        case 0x02: return "Network";
        case 0x03: return "Display";
        case 0x04: return "Multimedia";
        case 0x05: return "Memory";
        case 0x06: return "Bridge";
        case 0x07: return "Communication";
        case 0x08: return "System Peripheral";
        case 0x09: return "Input Device";
        case 0x0C: return "Serial Bus";
        default:   return "Other";
    }
}

size_t pci_scan(pci_device_t *out, size_t max_devices) {
    if (!out || max_devices == 0) {
        return 0;
    }
    size_t count = 0;
    for (uint16_t bus = 0; bus < 256 && count < max_devices; ++bus) {
        for (uint8_t slot = 0; slot < 32 && count < max_devices; ++slot) {
            uint32_t id = pci_read32((uint8_t)bus, slot, 0, 0x00);
            uint16_t vendor = (uint16_t)(id & 0xFFFF);
            if (vendor == 0xFFFF) continue;

            uint32_t hdr = pci_read32((uint8_t)bus, slot, 0, 0x0C);
            uint8_t header_type = (uint8_t)((hdr >> 16) & 0xFF);
            uint8_t max_func = (header_type & 0x80) ? 8 : 1;

            for (uint8_t func = 0; func < max_func && count < max_devices; ++func) {
                uint32_t fid = pci_read32((uint8_t)bus, slot, func, 0x00);
                uint16_t fv = (uint16_t)(fid & 0xFFFF);
                if (fv == 0xFFFF) continue;
                uint32_t cls = pci_read32((uint8_t)bus, slot, func, 0x08);
                pci_device_t *d = &out[count++];
                d->bus        = (uint8_t)bus;
                d->slot       = slot;
                d->func       = func;
                d->vendor_id  = fv;
                d->device_id  = (uint16_t)((fid >> 16) & 0xFFFF);
                d->class_code = (uint8_t)((cls >> 24) & 0xFF);
                d->subclass   = (uint8_t)((cls >> 16) & 0xFF);
                d->prog_if    = (uint8_t)((cls >> 8) & 0xFF);
            }
        }
    }
    return count;
}
