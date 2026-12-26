/*
 * LinuxKPI's NAPI and the dummy net devices ath11k's PCIe bus (pcic.c) gives each data path
 * interrupt group. There is no softirq here: poll runs on the thread that scheduled it (the
 * kernel's thread for the radio's interrupts, or the tasklet thread), and keeps running while it
 * has used up its budget (the driver calls napi_complete_done() when it has not).
 */
#include <linux/netdevice.h>

#include <lx_os.h>
#include "lx.h"

#define NAPI_DISABLED	(1UL << 0)
#define NAPI_SCHEDULED	(1UL << 1)
#define NAPI_SHUTDOWN	(1UL << 3)
#define NAPI_RUNNING	(1UL << 4)

struct net_device *
linuxkpi_alloc_netdev(size_t sizeof_priv, const char *name, uint32_t name_assign_type,
    void (*setup)(struct net_device *))
{
	struct net_device *ndev = lkpi_kmalloc(sizeof(*ndev) + sizeof_priv, GFP_KERNEL);

	if (ndev == NULL) {
		return (NULL);
	}
	if (name != NULL) {
		strlcpy(ndev->name, name, sizeof(ndev->name));
	}
	ndev->name_assign_type = name_assign_type;
	if (setup != NULL) {
		setup(ndev);
	}
	return (ndev);
}

void
linuxkpi_free_netdev(struct net_device *ndev)
{
	lkpi_kfree(ndev);
}

void
linuxkpi_init_dummy_netdev(struct net_device *ndev)
{
	(void)ndev;
}

void
linuxkpi_netif_napi_add(struct net_device *dev, struct napi_struct *napi, int (*poll)(struct napi_struct *, int))
{
	bzero(napi, sizeof(*napi));
	napi->dev = dev;
	napi->poll = poll;
	napi->budget = 64;
	napi->state = 0;
	INIT_LIST_HEAD(&napi->rx_list);
}

void
linuxkpi_netif_napi_del(struct napi_struct *napi)
{
	if (napi == NULL) {
		return;
	}
	linuxkpi_napi_synchronize(napi);
	lx_os_lock();
	napi->state |= NAPI_SHUTDOWN;
	napi->poll = NULL;
	lx_os_unlock();
}

bool
linuxkpi_napi_schedule_prep(struct napi_struct *napi)
{
	bool ready = false;

	lx_os_lock();
	if ((napi->state & (NAPI_DISABLED | NAPI_SCHEDULED | NAPI_SHUTDOWN)) == 0) {
		napi->state |= NAPI_SCHEDULED;
		ready = true;
	}
	lx_os_unlock();
	return (ready);
}

void
linuxkpi___napi_schedule(struct napi_struct *napi)
{
	int budget;

	if (napi == NULL || napi->poll == NULL) {
		return;
	}
	budget = napi->budget > 0 ? napi->budget : 64;
	lx_os_lock();
	napi->state |= NAPI_RUNNING;
	lx_os_unlock();
	for (;;) {
		int work;

		if (napi->poll == NULL) {
			break;
		}
		work = napi->poll(napi, budget);
		lx_os_lock();
		if (work < budget) {
			napi->state &= ~NAPI_SCHEDULED;
			lx_os_unlock();
			break;
		}
		if ((napi->state & NAPI_SCHEDULED) == 0) {
			lx_os_unlock();
			break;
		}
		if (napi->state & NAPI_SHUTDOWN) {
			napi->state &= ~NAPI_SCHEDULED;
			lx_os_unlock();
			break;
		}
		lx_os_unlock();
	}
	lx_os_lock();
	napi->state &= ~NAPI_RUNNING;
	lx_os_wakeup(&napi->state);
	lx_os_unlock();
}

bool
linuxkpi_napi_schedule(struct napi_struct *napi)
{
	if (napi == NULL || !linuxkpi_napi_schedule_prep(napi)) {
		return (false);
	}
	linuxkpi___napi_schedule(napi);
	return (true);
}

void
linuxkpi_napi_reschedule(struct napi_struct *napi)
{
	if (napi == NULL || !linuxkpi_napi_schedule_prep(napi)) {
		return;
	}
	linuxkpi___napi_schedule(napi);
}

bool
linuxkpi_napi_complete_done(struct napi_struct *napi, int work_done)
{
	(void)work_done;
	if (napi == NULL) {
		return (false);
	}
	lx_os_lock();
	napi->state &= ~(NAPI_SCHEDULED | NAPI_RUNNING);
	lx_os_unlock();
	return (true);
}

bool
linuxkpi_napi_complete(struct napi_struct *napi)
{
	return (linuxkpi_napi_complete_done(napi, 0));
}

void
linuxkpi_napi_disable(struct napi_struct *napi)
{
	if (napi == NULL) {
		return;
	}
	lx_os_lock();
	napi->state |= NAPI_DISABLED;
	lx_os_unlock();
	for (unsigned ms = 0; (napi->state & (NAPI_RUNNING | NAPI_SCHEDULED)) != 0 && ms < 5000; ms++) {
		lx_pause_ms(1);
	}
}

void
linuxkpi_napi_enable(struct napi_struct *napi)
{
	if (napi == NULL) {
		return;
	}
	lx_os_lock();
	napi->state &= ~NAPI_DISABLED;
	lx_os_unlock();
}

void
linuxkpi_napi_synchronize(struct napi_struct *napi)
{
	if (napi == NULL) {
		return;
	}
	for (unsigned ms = 0; (napi->state & NAPI_RUNNING) != 0 && ms < 5000; ms++) {
		lx_pause_ms(1);
	}
}
