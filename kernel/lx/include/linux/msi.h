/*
 * Message-signalled interrupts as the radio's PCI driver and MHI host see them: where the
 * endpoint writes (an address and a base data word), and the descriptor of a vector.
 */
#ifndef _LX_LINUX_MSI_H
#define _LX_LINUX_MSI_H

#include <linux/types.h>

struct msi_msg {
	u32 address_lo;
	u32 address_hi;
	u32 data;
};

struct msi_desc {
	struct msi_msg msg;
	struct {
		struct {
			u8 is_64:1;
		} msi_attrib;
	} pci;
};

struct msi_desc *lkpi_pci_msi_desc_alloc(unsigned int irq);

#endif
