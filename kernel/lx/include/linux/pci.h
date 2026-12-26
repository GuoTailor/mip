/*
 * The one PCI endpoint the Wi-Fi driver runs on (the WCN6855 on the SM8350's PCIe 0), as the
 * kernel's PCIe host side (board/wifi_pcie.c, board/lx.c) shows it: identity and BAR from the
 * root complex's config aperture, MSI vectors on the GIC's doorbell. This replaces FreeBSD's
 * LinuxKPI pci.h, which builds on FreeBSD's newbus.
 */
#ifndef _LX_LINUX_PCI_H
#define _LX_LINUX_PCI_H

#include <linux/types.h>
#include <linux/errno.h>
#include <linux/device.h>
#include <linux/msi.h>
#include <linux/dma-mapping.h>
#include <linux/io.h>

/* config space */
#define PCI_VENDOR_ID		0x00
#define PCI_DEVICE_ID		0x02
#define PCI_COMMAND		0x04
#define PCI_COMMAND_MEMORY	0x0002
#define PCI_COMMAND_MASTER	0x0004
#define PCI_EXP_LNKCTL		0x10
#define PCI_EXP_LNKCTL_ASPMC	0x0003
#define PCI_EXP_LNKCTL_ASPM_L0S	0x0001
#define PCI_EXP_LNKCTL_ASPM_L1	0x0002
#define PCI_MSI_FLAGS		0x02
#define PCI_MSI_FLAGS_ENABLE	0x0001
#define PCI_MSI_FLAGS_QSIZE	0x0070
#define PCI_MSI_FLAGS_64BIT	0x0080
#define PCI_MSI_ADDRESS_LO	0x04
#define PCI_MSI_ADDRESS_HI	0x08
#define PCI_MSI_DATA_32		0x08
#define PCI_MSI_DATA_64		0x0c

/* pci_alloc_irq_vectors() flags */
#define PCI_IRQ_LEGACY		0x1
#define PCI_IRQ_MSI		0x2
#define PCI_IRQ_MSIX		0x4
#define PCI_IRQ_ALL_TYPES	(PCI_IRQ_LEGACY | PCI_IRQ_MSI | PCI_IRQ_MSIX)

#define PCI_ANY_ID		(~0)
#define PCI_VENDOR_ID_QCOM	0x17cb

struct pci_device_id {
	u32 vendor, device;
	u32 subvendor, subdevice;
	u32 class, class_mask;
	kernel_ulong_t driver_data;
};

#define PCI_DEVICE(vend, dev) \
	.vendor = (vend), .device = (dev), .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID
#define PCI_VDEVICE(vend, dev) \
	.vendor = PCI_VENDOR_ID_##vend, .device = (dev), .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID
#define PCI_DEVICE_DATA(vend, dev, data) \
	.vendor = PCI_VENDOR_ID_##vend, .device = (dev), .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID, \
	.driver_data = (kernel_ulong_t)(data)

struct pci_bus {
	int number;
};

struct pci_dev;
struct pci_driver;

struct pci_dev {
	struct device dev;
	struct pci_bus *bus;
	struct pci_driver *pdrv;
	u32 class;
	u16 vendor, device;
	u16 subsystem_vendor, subsystem_device;
	u8 revision;
	u16 msi_cap, pcie_cap;
	bool msi_enabled, enabled, bound;
	u32 irq;			/* the first vector's number */
	unsigned int nvec;
	u64 dma_mask_value;
};

struct pci_driver {
	const char *name;
	const struct pci_device_id *id_table;
	int (*probe)(struct pci_dev *dev, const struct pci_device_id *id);
	void (*remove)(struct pci_dev *dev);
	int (*suspend)(struct pci_dev *dev, pm_message_t state);
	int (*resume)(struct pci_dev *dev);
	void (*shutdown)(struct pci_dev *dev);
	struct device_driver driver;
	const struct attribute_group **groups;
};

#define to_pci_dev(n)	container_of(n, struct pci_dev, dev)

int pci_read_config_byte(const struct pci_dev *dev, int where, u8 *val);
int pci_read_config_word(const struct pci_dev *dev, int where, u16 *val);
int pci_read_config_dword(const struct pci_dev *dev, int where, u32 *val);
int pci_write_config_byte(const struct pci_dev *dev, int where, u8 val);
int pci_write_config_word(const struct pci_dev *dev, int where, u16 val);
int pci_write_config_dword(const struct pci_dev *dev, int where, u32 val);
int pcie_capability_read_word(struct pci_dev *dev, int pos, u16 *val);
int pcie_capability_clear_and_set_word(struct pci_dev *dev, int pos, u16 clear, u16 set);
static inline int pcie_capability_clear_word(struct pci_dev *dev, int pos, u16 clear)
{
	return pcie_capability_clear_and_set_word(dev, pos, clear, 0);
}

int pci_enable_device(struct pci_dev *dev);
void pci_disable_device(struct pci_dev *dev);
bool pci_is_enabled(struct pci_dev *dev);
void pci_set_master(struct pci_dev *dev);
void pci_clear_master(struct pci_dev *dev);
int pci_assign_resource(struct pci_dev *dev, int bar);
int pci_request_region(struct pci_dev *dev, int bar, const char *res_name);
void pci_release_region(struct pci_dev *dev, int bar);
unsigned long pci_resource_len(struct pci_dev *dev, int bar);
unsigned long pci_resource_start(struct pci_dev *dev, int bar);
void *pci_iomap(struct pci_dev *dev, int bar, unsigned long maxlen);
void pci_iounmap(struct pci_dev *dev, void *addr);
int pci_alloc_irq_vectors(struct pci_dev *dev, unsigned int min_vecs, unsigned int max_vecs,
    unsigned int flags);
void pci_free_irq_vectors(struct pci_dev *dev);
int pci_irq_vector(struct pci_dev *dev, unsigned int nr);
int pci_register_driver(struct pci_driver *drv);
void pci_unregister_driver(struct pci_driver *drv);
int pci_save_state(struct pci_dev *dev);
int pci_restore_state(struct pci_dev *dev);

static inline void *pci_get_drvdata(struct pci_dev *pdev) { return dev_get_drvdata(&pdev->dev); }
static inline void pci_set_drvdata(struct pci_dev *pdev, void *data) { dev_set_drvdata(&pdev->dev, data); }
static inline int pci_domain_nr(struct pci_bus *bus) { return 0; }
static inline bool pcie_aspm_enabled(struct pci_dev *dev) { return false; }
static inline int pci_set_power_state(struct pci_dev *dev, int state) { return 0; }

#endif
