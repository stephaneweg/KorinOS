#define PCI_BAR_IO 1
#define PCI_BAR_64 2
#define PCI_BAR_PREFETCH 4
struct pci_info { uint32_t addr; uint16_t vendor, device; uint8_t cls, sub, prog, rev; uint8_t hdr, irq_pin, cap_msi, cap_msix, cap_pcie, cap_pm, msi_max, msi_64; uint16_t msix_count; uint16_t svid, ssid; uint64_t bar[6], bar_size[6]; uint8_t bar_flags[6]; };
long pci_open(long t); long pci_find_class(u32 c, u32 m, long *from, struct pci_info *f); void pci_format_addr(u32 a, char *s);
long pci_claim(u32 a, struct pci_info *c); long pci_release(u32 a); u64 pci_cfg_read(u32 a, unsigned o, unsigned s); long pci_cfg_write(u32 a, unsigned o, unsigned s, u32 v);
