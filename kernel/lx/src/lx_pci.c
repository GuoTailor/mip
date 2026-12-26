/*
 * The Linux device model MHI's host needs (a bus, its devices, drivers and their probe), the
 * kernel's side of the one PCI endpoint the radio hangs on, its MSI vectors, and tasklets.
 *
 * Everything sits on what lx_os.h gives: the board's board/wifi_pcie.c through lx_os_pci_* for
 * config space, the BAR and the endpoint's MSI capability; lx_os_irq_msi() for where the radio
 * writes to raise an interrupt; lx_os_irq_attach()/enable()/disable()/detach() for the 32
 * vectors, whose handlers run on the kernel's thread for them (none in interrupt context);
 * lx_os_lock()/sleep() for waiting, and lx_os_thread() for the tasklet thread.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/stdarg.h>
#include <sys/systm.h>
#include <sys/bus.h>

#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/msi.h>
#include <linux/of.h>
#include <linux/pci.h>
#include <linux/slab.h>

#include <lx_os.h>
#include "lx.h"

#define LX_SLICE_NS	(5 * 1000000ull)

/* ---- saying things for a device (dev_err/dev_warn through device_printf) ----------------------- */

int
device_printf(device_t bsddev, const char *fmt, ...)
{
	char line[320];
	va_list ap;

	(void)bsddev;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	lx_tell("%s", line);
	return 0;
}

/* ---- tasklets: run one at a time on a thread of their own --------------------------------------- */

#define LX_TASKLETS		64
#define LX_TASKLET_SCHED	1u		/* (an entry is in the ring) */
#define LX_TASKLET_RUN		2u		/* (the callback is executing) */
static struct tasklet_struct *lx_tasklet_ring[LX_TASKLETS];
static unsigned lx_tasklet_first, lx_tasklet_count;
static volatile bool lx_tasklet_started;

static void
lx_tasklet_thread(void *argument)
{
	(void)argument;
	for (;;) {
		struct tasklet_struct *t;

		lx_os_lock();
		while (lx_tasklet_count == 0) {
			lx_os_sleep(&lx_tasklet_ring, LX_SLICE_NS);
		}
		t = lx_tasklet_ring[lx_tasklet_first];
		lx_tasklet_first = (lx_tasklet_first + 1) % LX_TASKLETS;
		lx_tasklet_count--;
		if (!(t->tasklet_state & LX_TASKLET_SCHED)) {	/* (killed while it waited) */
			lx_os_unlock();
			continue;
		}
		t->tasklet_state &= ~LX_TASKLET_SCHED;
		t->tasklet_state |= LX_TASKLET_RUN;
		lx_os_unlock();
		if (t->use_callback && t->callback != NULL) {
			t->callback(t);
		} else if (t->func != NULL) {
			t->func(t->data);
		}
		lx_os_lock();
		t->tasklet_state &= ~LX_TASKLET_RUN;
		lx_os_wakeup(&t->tasklet_state);
		lx_os_unlock();
	}
}

int
lx_tasklets_init(void)
{
	if (lx_tasklet_started) {
		return 0;
	}
	if (lx_os_thread("wifi-tasklet", lx_tasklet_thread, NULL) != 0) {
		return ENOMEM;
	}
	lx_tasklet_started = true;
	return 0;
}

void
tasklet_init(struct tasklet_struct *t, tasklet_func_t *func, unsigned long data)
{
	bzero(t, sizeof(*t));
	t->func = func;
	t->data = data;
	t->use_callback = false;
	t->tasklet_state = 0;
	atomic_set(&t->count, 0);
}

void
tasklet_setup(struct tasklet_struct *t, tasklet_callback_t *callback)
{
	tasklet_init(t, NULL, 0);
	t->callback = callback;
	t->use_callback = true;
}

void
tasklet_schedule(struct tasklet_struct *t)
{
	if (t == NULL) {
		return;
	}
	lx_os_lock();
	/*
	 * (as Linux: recording that it is to run again while it runs is how a
	 * second event that arrives during the callback is not lost; the bit is
	 * cleared when the thread takes its ring entry)
	 */
	if (!(t->tasklet_state & LX_TASKLET_SCHED)) {
		if (lx_tasklet_count < LX_TASKLETS) {
			t->tasklet_state |= LX_TASKLET_SCHED;
			lx_tasklet_ring[(lx_tasklet_first + lx_tasklet_count++) % LX_TASKLETS] = t;
			lx_os_wakeup(&lx_tasklet_ring);
		} else {
			printf("lx: the tasklet ring is full: %u\n", lx_tasklet_count);
		}
	}
	lx_os_unlock();
}

void
tasklet_kill(struct tasklet_struct *t)
{
	if (t == NULL) {
		return;
	}
	lx_os_lock();
	for (;;) {
		t->tasklet_state &= ~LX_TASKLET_SCHED;	/* (a queued ring entry is skipped by the thread) */
		if (!(t->tasklet_state & LX_TASKLET_RUN)) {
			break;
		}
		lx_os_unlock();
		lx_pause_ms(1);
		lx_os_lock();
	}
	lx_os_unlock();
}

void
tasklet_enable(struct tasklet_struct *t)
{
	(void)t;
}

void
tasklet_disable(struct tasklet_struct *t)
{
	tasklet_kill(t);
}

void
tasklet_disable_nosync(struct tasklet_struct *t)
{
	(void)t;
}

int
tasklet_trylock(struct tasklet_struct *t)
{
	(void)t;
	return 1;
}

void
tasklet_unlock(struct tasklet_struct *t)
{
	(void)t;
}

void
tasklet_unlock_wait(struct tasklet_struct *t)
{
	tasklet_kill(t);
}

/* ---- the device model: buses, drivers, devices -------------------------------------------------- */

struct lx_bus_node {
	const struct bus_type *bus;
	struct lx_bus_node *next;
};
struct lx_drv_node {
	struct device_driver *drv;
	struct lx_drv_node *next;
};
static struct lx_bus_node *lx_buses;
static struct lx_drv_node *lx_drivers;
static struct device *lx_devices;

int
bus_register(const struct bus_type *bus)
{
	struct lx_bus_node *node;

	if (bus == NULL) {
		return -EINVAL;
	}
	node = lx_os_alloc(sizeof(*node));
	if (node == NULL) {
		return -ENOMEM;
	}
	node->bus = bus;
	lx_os_lock();
	node->next = lx_buses;
	lx_buses = node;
	lx_os_unlock();
	/* (drivers may already wait for this bus: none here does) */
	return 0;
}

void
bus_unregister(const struct bus_type *bus)
{
	struct lx_bus_node **p;

	lx_os_lock();
	for (p = &lx_buses; *p != NULL; p = &(*p)->next) {
		if ((*p)->bus == bus) {
			*p = (*p)->next;
			break;
		}
	}
	lx_os_unlock();
}

void
lx_device_initialize(struct device *dev)
{
	if (dev == NULL) {
		return;
	}
	lx_os_lock();
	dev->lx_ref = 1;
	dev->lx_registered = false;
	dev->lx_next = NULL;
	dev->lx_name[0] = 0;
	lx_os_unlock();
}

int
lx_dev_set_name(struct device *dev, const char *fmt, ...)
{
	va_list ap;

	if (dev == NULL || fmt == NULL) {
		return -EINVAL;
	}
	va_start(ap, fmt);
	vsnprintf(dev->lx_name, sizeof(dev->lx_name), fmt, ap);
	va_end(ap);
	return 0;
}

struct device *
lx_device_get(struct device *dev)
{
	if (dev == NULL) {
		return NULL;
	}
	lx_os_lock();
	dev->lx_ref++;
	lx_os_unlock();
	return dev;
}

void
lx_device_put(struct device *dev)
{
	void (*release)(struct device *) = NULL;

	if (dev == NULL) {
		return;
	}
	lx_os_lock();
	if (dev->lx_ref > 0) {
		dev->lx_ref--;
	}
	if (dev->lx_ref == 0 && !dev->lx_registered) {
		release = dev->release;
	}
	lx_os_unlock();
	if (release != NULL) {
		release(dev);
	}
}

static int
lx_device_probe(struct device *dev, struct device_driver *drv)
{
	int ret;

	dev->driver = drv;
	if (dev->bus == NULL || dev->bus->probe == NULL) {
		return 0;
	}
	ret = dev->bus->probe(dev);
	if (ret != 0) {
		dev->driver = NULL;
		lx_tell("lx: %s: probe with %s failed: %d\n", dev->lx_name, drv->name != NULL ? drv->name : "?", ret);
	}
	return ret;
}

int
lx_device_add(struct device *dev)
{
	struct device_driver *drv = NULL;
	struct lx_drv_node *d;
	bool probe = false;

	if (dev == NULL) {
		return -EINVAL;
	}
	lx_os_lock();
	if (dev->lx_registered) {
		lx_os_unlock();
		return 0;
	}
	if (dev->lx_ref <= 0) {
		dev->lx_ref = 1;
	}
	dev->lx_registered = true;
	dev->lx_next = lx_devices;
	lx_devices = dev;
	if (dev->bus != NULL && dev->bus->match != NULL) {
		for (d = lx_drivers; d != NULL; d = d->next) {
			if (d->drv->bus == dev->bus && d->drv->bus->match(dev, d->drv)) {
				drv = d->drv;
				break;
			}
		}
	}
	if (drv != NULL) {
		dev->driver = drv;
		probe = true;
	}
	lx_os_unlock();
	if (probe) {
		(void)lx_device_probe(dev, drv);
	}
	return 0;
}

void
lx_device_del(struct device *dev)
{
	struct device_driver *drv;
	const struct bus_type *bus;

	if (dev == NULL) {
		return;
	}
	lx_os_lock();
	if (!dev->lx_registered) {
		lx_os_unlock();
		return;
	}
	dev->lx_registered = false;
	for (struct device **p = &lx_devices; *p != NULL; p = &(*p)->lx_next) {
		if (*p == dev) {
			*p = dev->lx_next;
			break;
		}
	}
	dev->lx_next = NULL;
	drv = dev->driver;
	bus = dev->bus;
	lx_os_unlock();
	if (drv != NULL && bus != NULL && bus->remove != NULL) {
		bus->remove(dev);
	}
	lx_os_lock();
	if (dev->driver == drv) {
		dev->driver = NULL;
	}
	lx_os_unlock();
}

int
device_for_each_child(struct device *dev, void *data, int (*fn)(struct device *, void *))
{
	struct device *snap[64];
	int count = 0, ret = 0;

	if (dev == NULL || fn == NULL) {
		return 0;
	}
	lx_os_lock();
	for (struct device *c = lx_devices; c != NULL && count < (int)nitems(snap); c = c->lx_next) {
		if (c->parent == dev && c->lx_registered) {
			c->lx_ref++;
			snap[count++] = c;
		}
	}
	lx_os_unlock();
	for (int i = 0; i < count; i++) {
		int r = fn(snap[i], data);

		if (r != 0 && ret == 0) {
			ret = r;
		}
		lx_device_put(snap[i]);
	}
	return ret;
}

int
driver_register(struct device_driver *drv)
{
	struct lx_drv_node *node;
	struct device *snap[64];
	int count = 0;

	if (drv == NULL || drv->bus == NULL) {
		return -EINVAL;
	}
	node = lx_os_alloc(sizeof(*node));
	if (node == NULL) {
		return -ENOMEM;
	}
	node->drv = drv;
	lx_os_lock();
	node->next = lx_drivers;
	lx_drivers = node;
	for (struct device *dev = lx_devices; dev != NULL && count < (int)nitems(snap); dev = dev->lx_next) {
		if (dev->lx_registered && dev->driver == NULL && dev->bus == drv->bus) {
			snap[count++] = dev;
		}
	}
	lx_os_unlock();
	for (int i = 0; i < count; i++) {
		struct device *dev = snap[i];
		bool match = false;

		lx_os_lock();
		if (dev->lx_registered && dev->driver == NULL && dev->bus != NULL && dev->bus->match != NULL) {
			match = dev->bus->match(dev, drv);
		}
		if (match) {
			dev->driver = drv;
		}
		lx_os_unlock();
		if (match) {
			(void)lx_device_probe(dev, drv);
		}
	}
	return 0;
}

void
driver_unregister(struct device_driver *drv)
{
	struct device *snap[64];
	int count = 0;

	if (drv == NULL) {
		return;
	}
	lx_os_lock();
	for (struct lx_drv_node **p = &lx_drivers; *p != NULL; p = &(*p)->next) {
		if ((*p)->drv == drv) {
			*p = (*p)->next;
			break;
		}
	}
	for (struct device *dev = lx_devices; dev != NULL && count < (int)nitems(snap); dev = dev->lx_next) {
		if (dev->lx_registered && dev->driver == drv) {
			dev->lx_ref++;
			snap[count++] = dev;
		}
	}
	lx_os_unlock();
	for (int i = 0; i < count; i++) {
		struct device *dev = snap[i];

		if (dev->bus != NULL && dev->bus->remove != NULL) {
			dev->bus->remove(dev);
		}
		dev->driver = NULL;
		lx_device_put(dev);
	}
}

/* ---- the one PCI endpoint ----------------------------------------------------------------------- */

#define LX_PCI_IRQ_BASE		9000
#define LX_PCI_VECTORS		32
static struct pci_dev lx_pci_dev;
static struct pci_bus lx_pci_bus = { 1 };
static struct pci_driver *lx_pci_driver;
static struct msi_desc lx_pci_msi_desc[LX_PCI_VECTORS];
static struct device_node lx_pci_of_node;
static unsigned long long lx_pci_msi_addr;
static unsigned lx_pci_msi_base_data;

struct ath11k_base;

static int
lx_cfg_rd(const struct pci_dev *dev, int where, int width, u32 *val)
{
	unsigned v = 0;
	int ret;

	(void)dev;
	ret = lx_os_pci_cfg_read((unsigned)where, (unsigned)width, &v);
	if (ret != 0) {
		return -EIO;
	}
	*val = v;
	return 0;
}

static int
lx_cfg_wr(const struct pci_dev *dev, int where, int width, u32 val)
{
	int ret;

	(void)dev;
	ret = lx_os_pci_cfg_write((unsigned)where, (unsigned)width, val);
	return ret != 0 ? -EIO : 0;
}

int
pci_read_config_byte(const struct pci_dev *dev, int where, u8 *val)
{
	u32 v = 0;
	int ret = lx_cfg_rd(dev, where, 1, &v);

	if (val != NULL) {
		*val = (u8)v;
	}
	return ret;
}

int
pci_read_config_word(const struct pci_dev *dev, int where, u16 *val)
{
	u32 v = 0;
	int ret = lx_cfg_rd(dev, where, 2, &v);

	if (val != NULL) {
		*val = (u16)v;
	}
	return ret;
}

int
pci_read_config_dword(const struct pci_dev *dev, int where, u32 *val)
{
	u32 v = 0;
	int ret = lx_cfg_rd(dev, where, 4, &v);

	if (val != NULL) {
		*val = v;
	}
	return ret;
}

int
pci_write_config_byte(const struct pci_dev *dev, int where, u8 val)
{
	return lx_cfg_wr(dev, where, 1, val);
}

int
pci_write_config_word(const struct pci_dev *dev, int where, u16 val)
{
	return lx_cfg_wr(dev, where, 2, val);
}

int
pci_write_config_dword(const struct pci_dev *dev, int where, u32 val)
{
	return lx_cfg_wr(dev, where, 4, val);
}

int
pcie_capability_read_word(struct pci_dev *dev, int pos, u16 *val)
{
	u32 v = 0;
	int ret;

	if (dev == NULL || dev->pcie_cap == 0) {
		if (val != NULL) {
			*val = 0;
		}
		return -EINVAL;
	}
	ret = lx_cfg_rd(dev, dev->pcie_cap + pos, 2, &v);
	if (val != NULL) {
		*val = (u16)v;
	}
	return ret;
}

int
pcie_capability_clear_and_set_word(struct pci_dev *dev, int pos, u16 clear, u16 set)
{
	u16 v = 0;
	int ret;

	if ((ret = pcie_capability_read_word(dev, pos, &v)) != 0) {
		return ret;
	}
	v = (u16)((v & ~clear) | set);
	return lx_cfg_wr(dev, dev->pcie_cap + pos, 2, v);
}

int
pci_enable_device(struct pci_dev *dev)
{
	u16 cmd = 0;

	if (pci_read_config_word(dev, PCI_COMMAND, &cmd) != 0) {
		return -EIO;
	}
	if (!(cmd & PCI_COMMAND_MEMORY)) {
		if (pci_write_config_word(dev, PCI_COMMAND, (u16)(cmd | PCI_COMMAND_MEMORY)) != 0) {
			return -EIO;
		}
	}
	dev->enabled = true;
	return 0;
}

void
pci_disable_device(struct pci_dev *dev)
{
	u16 cmd = 0;

	if (dev == NULL) {
		return;
	}
	if (pci_read_config_word(dev, PCI_COMMAND, &cmd) == 0 && (cmd & PCI_COMMAND_MASTER)) {
		(void)pci_write_config_word(dev, PCI_COMMAND, (u16)(cmd & ~PCI_COMMAND_MASTER));
	}
	dev->enabled = false;
}

bool
pci_is_enabled(struct pci_dev *dev)
{
	return dev != NULL && dev->enabled;
}

void
pci_set_master(struct pci_dev *dev)
{
	u16 cmd = 0;

	if (pci_read_config_word(dev, PCI_COMMAND, &cmd) != 0) {
		return;
	}
	if (!(cmd & PCI_COMMAND_MASTER)) {
		(void)pci_write_config_word(dev, PCI_COMMAND, (u16)(cmd | PCI_COMMAND_MASTER));
	}
}

void
pci_clear_master(struct pci_dev *dev)
{
	u16 cmd = 0;

	if (pci_read_config_word(dev, PCI_COMMAND, &cmd) != 0) {
		return;
	}
	if (cmd & PCI_COMMAND_MASTER) {
		(void)pci_write_config_word(dev, PCI_COMMAND, (u16)(cmd & ~PCI_COMMAND_MASTER));
	}
}

int
pci_assign_resource(struct pci_dev *dev, int bar)
{
	(void)dev;
	(void)bar;
	return 0;
}

int
pci_request_region(struct pci_dev *dev, int bar, const char *res_name)
{
	(void)dev;
	(void)bar;
	(void)res_name;
	return 0;
}

void
pci_release_region(struct pci_dev *dev, int bar)
{
	(void)dev;
	(void)bar;
}

unsigned long
pci_resource_len(struct pci_dev *dev, int bar)
{
	unsigned long long physical;
	unsigned long size = 0;

	if (bar != 0 || dev == NULL || lx_os_pci_bar(&physical, &size) != 0) {
		return 0;
	}
	return size;
}

unsigned long
pci_resource_start(struct pci_dev *dev, int bar)
{
	unsigned long long physical = 0;
	unsigned long size = 0;

	if (bar != 0 || dev == NULL || lx_os_pci_bar(&physical, &size) != 0) {
		return 0;
	}
	return (unsigned long)physical;
}

void *
pci_iomap(struct pci_dev *dev, int bar, unsigned long maxlen)
{
	unsigned long long physical;
	unsigned long size = 0;

	(void)maxlen;
	if (bar != 0 || dev == NULL || lx_os_pci_bar(&physical, &size) != 0) {
		return NULL;
	}
	return lx_os_map_registers(physical, size);
}

void
pci_iounmap(struct pci_dev *dev, void *addr)
{
	(void)dev;
	(void)addr;			/* (never unmapped: the mapping lives as long as the kernel) */
}

int
pci_save_state(struct pci_dev *dev)
{
	(void)dev;
	return 0;
}

int
pci_restore_state(struct pci_dev *dev)
{
	(void)dev;
	return 0;
}

int
pci_alloc_irq_vectors(struct pci_dev *dev, unsigned int min_vecs, unsigned int max_vecs, unsigned int flags)
{
	unsigned long long address = 0;
	unsigned base_data = 0, n, mme = 0;
	u32 control = 0;
	bool is64;
	int cap;

	if (dev == NULL || !(flags & PCI_IRQ_MSI) || max_vecs == 0) {
		return -ENOSPC;
	}
	n = max_vecs > LX_PCI_VECTORS ? LX_PCI_VECTORS : max_vecs;
	if (n < min_vecs) {
		return -ENOSPC;
	}
	cap = dev->msi_cap;
	if (cap == 0 || !lx_os_irq_msi(&address, &base_data)) {
		return -ENOSPC;
	}
	if (lx_os_pci_cfg_read((unsigned)cap + PCI_MSI_FLAGS, 2, &control) != 0) {
		return -EIO;
	}
	is64 = (control & PCI_MSI_FLAGS_64BIT) != 0;
	if (lx_os_pci_cfg_write((unsigned)cap + PCI_MSI_ADDRESS_LO, 4, (u32)address) != 0) {
		return -EIO;
	}
	if (is64) {
		if (lx_os_pci_cfg_write((unsigned)cap + PCI_MSI_ADDRESS_HI, 4, (u32)(address >> 32)) != 0 ||
		    lx_os_pci_cfg_write((unsigned)cap + PCI_MSI_DATA_64, 4, base_data) != 0) {
			return -EIO;
		}
	} else if (lx_os_pci_cfg_write((unsigned)cap + PCI_MSI_DATA_32, 4, base_data) != 0) {
		return -EIO;
	}
	while ((1u << mme) < n && mme < 5) {
		mme++;
	}
	control = (control & ~(u32)PCI_MSI_FLAGS_QSIZE) | (mme << 4) | PCI_MSI_FLAGS_ENABLE;
	if (lx_os_pci_cfg_write((unsigned)cap + PCI_MSI_FLAGS, 2, (u16)control) != 0) {
		return -EIO;
	}
	dev->nvec = n;
	dev->irq = LX_PCI_IRQ_BASE;
	dev->msi_enabled = true;
	lx_pci_msi_addr = address;
	lx_pci_msi_base_data = base_data;
	for (unsigned i = 0; i < n; i++) {
		bzero(&lx_pci_msi_desc[i], sizeof(lx_pci_msi_desc[i]));
		lx_pci_msi_desc[i].msg.address_lo = (u32)address;
		lx_pci_msi_desc[i].msg.address_hi = (u32)(address >> 32);
		lx_pci_msi_desc[i].msg.data = base_data + i;
		lx_pci_msi_desc[i].pci.msi_attrib.is_64 = is64;
	}
	lx_tell("lx: pci: %u MSI vectors, address %#llx, base data %u (%u-bit)\n", n, address, base_data, is64 ? 64 : 32);
	return (int)n;
}

void
pci_free_irq_vectors(struct pci_dev *dev)
{
	if (dev != NULL) {
		dev->nvec = 0;
		dev->msi_enabled = false;
	}
}

int
pci_irq_vector(struct pci_dev *dev, unsigned int nr)
{
	if (dev == NULL || nr >= dev->nvec) {
		return -EINVAL;
	}
	return (int)(LX_PCI_IRQ_BASE + nr);
}

struct msi_desc *
lkpi_pci_msi_desc_alloc(unsigned int irq)
{
	unsigned index;

	if (irq < LX_PCI_IRQ_BASE) {
		return NULL;
	}
	index = irq - LX_PCI_IRQ_BASE;
	return index < LX_PCI_VECTORS ? &lx_pci_msi_desc[index] : NULL;
}

/* (the device's DMA masks are kept by LinuxKPI's dma_set_mask(); every buffer here comes from the pool) */
int
linux_dma_tag_init(struct device *dev, u64 dma_mask)
{
	if (dev != NULL) {
		static u64 lx_pci_dma_mask;

		lx_pci_dma_mask = dma_mask;
		dev->dma_mask = &lx_pci_dma_mask;
	}
	return 0;
}

int
linux_dma_tag_init_coherent(struct device *dev, u64 dma_mask)
{
	if (dev != NULL) {
		dev->coherent_dma_mask = dma_mask;
	}
	return 0;
}

static cpumask_t lx_pci_one_cpu;
cpumask_t *
lkpi_get_static_single_cpu_mask(int cpu)
{
	(void)cpu;
	return &lx_pci_one_cpu;
}

int
irq_set_affinity_and_hint(unsigned int irq, const void *mask)
{
	(void)irq;
	(void)mask;
	return 0;
}

/* ---- the radio's interrupt vectors (wifi-irq thread; a Linux handler runs there) ----------------- */

struct lx_irq_slot {
	bool attached;
	volatile bool enabled;
	volatile bool running;
	unsigned int irq;
	irq_handler_t handler;
	irq_handler_t thread_handler;
	void *arg;
};
static struct lx_irq_slot lx_irq_slots[LX_PCI_VECTORS];

static void
lx_irq_dispatch(void *argument)
{
	unsigned vector = (unsigned)(uintptr_t)argument;
	struct lx_irq_slot *slot = &lx_irq_slots[vector];
	irqreturn_t ret = IRQ_NONE;

	if (!slot->attached) {
		return;
	}
	slot->running = true;
	if (slot->handler != NULL) {
		ret = slot->handler(slot->irq, slot->arg);
	}
	if (ret == IRQ_WAKE_THREAD && slot->thread_handler != NULL) {
		(void)slot->thread_handler(slot->irq, slot->arg);
	}
	if (slot->attached && slot->enabled) {
		lx_os_irq_enable(vector);
	}
	slot->running = false;
}

/* synchronize_irq() of LinuxKPI's hardirq.h: wait for a handler that is running on the vector */
void
_intr_drain(int irq)
{
	unsigned vector;

	if (irq < LX_PCI_IRQ_BASE || irq >= LX_PCI_IRQ_BASE + LX_PCI_VECTORS) {
		return;
	}
	vector = (unsigned)irq - LX_PCI_IRQ_BASE;
	for (unsigned ms = 0; lx_irq_slots[vector].running && ms < 5000; ms++) {
		lx_pause_ms(1);
	}
}

int
lkpi_request_irq(struct device *dev, unsigned int irq, irq_handler_t handler, irq_handler_t thread_handler,
    unsigned long flags, const char *name, void *arg)
{
	struct lx_irq_slot *slot;
	unsigned vector;
	int ret;

	(void)dev;
	(void)name;
	if (irq < LX_PCI_IRQ_BASE || irq >= LX_PCI_IRQ_BASE + LX_PCI_VECTORS || handler == NULL) {
		return -EINVAL;
	}
	vector = irq - LX_PCI_IRQ_BASE;
	slot = &lx_irq_slots[vector];
	if (slot->attached) {
		return -EBUSY;
	}
	bzero(slot, sizeof(*slot));
	slot->irq = irq;
	slot->handler = handler;
	slot->thread_handler = thread_handler;
	slot->arg = arg;
	slot->attached = true;
	ret = lx_os_irq_attach(vector, lx_irq_dispatch, (void *)(uintptr_t)vector);
	if (ret != 0) {
		slot->attached = false;
		lx_tell("lx: pci: irq %u (vector %u) cannot be attached: %d\n", irq, vector, ret);
		return -EINVAL;
	}
	if (!(flags & IRQ_NOAUTOEN)) {
		slot->enabled = true;
		lx_os_irq_enable(vector);
	}
	return 0;
}

int
lkpi_enable_irq(unsigned int irq)
{
	unsigned vector;

	if (irq < LX_PCI_IRQ_BASE || irq >= LX_PCI_IRQ_BASE + LX_PCI_VECTORS) {
		return -EINVAL;
	}
	vector = irq - LX_PCI_IRQ_BASE;
	if (!lx_irq_slots[vector].attached) {
		return -EINVAL;
	}
	lx_irq_slots[vector].enabled = true;
	lx_os_irq_enable(vector);
	return 0;
}

void
lkpi_disable_irq(unsigned int irq)
{
	unsigned vector;

	if (irq < LX_PCI_IRQ_BASE || irq >= LX_PCI_IRQ_BASE + LX_PCI_VECTORS) {
		return;
	}
	vector = irq - LX_PCI_IRQ_BASE;
	lx_irq_slots[vector].enabled = false;
	lx_os_irq_disable(vector);
}

int
lkpi_bind_irq_to_cpu(unsigned int irq, int cpu_id)
{
	(void)irq;
	(void)cpu_id;
	return 0;
}

void
lkpi_free_irq(unsigned int irq, void *argument)
{
	unsigned vector;

	(void)argument;
	if (irq < LX_PCI_IRQ_BASE || irq >= LX_PCI_IRQ_BASE + LX_PCI_VECTORS) {
		return;
	}
	vector = irq - LX_PCI_IRQ_BASE;
	if (!lx_irq_slots[vector].attached) {
		return;
	}
	lx_irq_slots[vector].enabled = false;
	lx_irq_slots[vector].attached = false;
	lx_os_irq_detach(vector);
	bzero(&lx_irq_slots[vector], sizeof(lx_irq_slots[vector]));
}

void
lkpi_devm_free_irq(struct device *dev, unsigned int irq, void *argument)
{
	(void)dev;
	lkpi_free_irq(irq, argument);
}

/* ---- registering the driver: the endpoint is there, probe it ------------------------------------ */

int
pci_register_driver(struct pci_driver *drv)
{
	const struct pci_device_id *match = NULL, *id;
	u32 value = 0;
	int ret;

	if (drv == NULL || lx_pci_driver != NULL) {
		return -EBUSY;
	}
	lx_pci_driver = drv;
	bzero(&lx_pci_dev, sizeof(lx_pci_dev));
	lx_device_initialize(&lx_pci_dev.dev);
	lx_pci_dev.bus = &lx_pci_bus;
	lx_pci_dev.dev.bus = NULL;
	lx_pci_dev.dev.parent = NULL;
	lx_pci_dev.dev.of_node = &lx_pci_of_node;
	lx_pci_dev.dev.dma_priv = (void *)1;
	lx_dev_set_name(&lx_pci_dev.dev, "0000:01:00.0");
	lx_pci_dev.msi_cap = (u16)lx_os_pci_msi_cap();
	lx_pci_dev.pcie_cap = (u16)lx_os_pci_pcie_cap();
	if (lx_os_pci_cfg_read(0, 4, &value) == 0) {
		lx_pci_dev.vendor = (u16)(value & 0xffff);
		lx_pci_dev.device = (u16)(value >> 16);
	}
	if (lx_os_pci_cfg_read(0x08, 4, &value) == 0) {
		lx_pci_dev.class = value >> 8;
		lx_pci_dev.revision = (u8)(value & 0xff);
	}
	if (lx_os_pci_cfg_read(0x2c, 4, &value) == 0) {
		lx_pci_dev.subsystem_vendor = (u16)(value & 0xffff);
		lx_pci_dev.subsystem_device = (u16)(value >> 16);
	}
	for (id = drv->id_table; id != NULL && id->vendor != 0; id++) {
		if (id->vendor != PCI_ANY_ID && id->vendor != lx_pci_dev.vendor) {
			continue;
		}
		if (id->device != PCI_ANY_ID && id->device != lx_pci_dev.device) {
			continue;
		}
		match = id;
		break;
	}
	if (match == NULL) {
		lx_tell("lx: pci: no id of %s matches %04x:%04x\n", drv->name != NULL ? drv->name : "?",
		    lx_pci_dev.vendor, lx_pci_dev.device);
		lx_pci_driver = NULL;
		return 0;
	}
	lx_tell("lx: pci: probing %s on %04x:%04x (%04x:%04x), MSI cap %#x, PCIe cap %#x\n",
	    drv->name != NULL ? drv->name : "?", lx_pci_dev.vendor, lx_pci_dev.device,
	    lx_pci_dev.subsystem_vendor, lx_pci_dev.subsystem_device, lx_pci_dev.msi_cap, lx_pci_dev.pcie_cap);
	ret = drv->probe != NULL ? drv->probe(&lx_pci_dev, match) : 0;
	if (ret != 0) {
		lx_tell("lx: pci: %s probe failed: %d\n", drv->name != NULL ? drv->name : "?", ret);
		lx_pci_dev.pdrv = NULL;
		lx_pci_dev.bound = false;
		lx_pci_driver = NULL;
		return 0;		/* (as Linux's driver_register: the error is the device's, not the driver's) */
	}
	lx_pci_dev.pdrv = drv;
	lx_pci_dev.bound = true;
	return 0;
}

void
pci_unregister_driver(struct pci_driver *drv)
{
	if (drv == NULL || lx_pci_driver != drv) {
		return;
	}
	if (lx_pci_dev.bound && drv->remove != NULL) {
		lx_pci_dev.bound = false;
		drv->remove(&lx_pci_dev);
	}
	lx_pci_dev.pdrv = NULL;
	lx_pci_dev.dev.driver_data = NULL;
	lx_pci_driver = NULL;
}

void *
lx_pci_get_ab(void)
{
	if (!lx_pci_dev.bound || lx_pci_dev.pdrv == NULL) {
		return NULL;
	}
	return pci_get_drvdata(&lx_pci_dev);
}

/* for the first trace of what happened */
void
lx_pci_say_state(void)
{
	lx_tell("lx: pci: endpoint bound %d, nvec %u, irq base %d, MSI address %#llx data %u\n", lx_pci_dev.bound,
	    lx_pci_dev.nvec, LX_PCI_IRQ_BASE, lx_pci_msi_addr, lx_pci_msi_base_data);
}
