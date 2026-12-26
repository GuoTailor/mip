/*
 * The whole of what the Wi-Fi driver's object asks of the kernel it is linked into. That object
 * (kernel/lx/build.sh in the repository: Linux's ath11k on FreeBSD's LinuxKPI headers and our
 * kernel/lx) is compiled as FreeBSD kernel code, bsd/dev/board/lx.c on this side as XNU's;
 * neither sees the other's headers, so nothing but C's own types crosses (and the station
 * boundary's, board/sta.h, which is written for both). Everything the
 * driver's side knows of locks, timers, work queues and buffers is built in kernel/lx/src on the
 * few calls here.
 *
 * Threads: the driver's code runs on threads made by lx_os_thread() and on the kernel's own
 * threads that call into it; never in an interrupt.
 */
#ifndef _SYS_HAKIOS_LX_H_
#define _SYS_HAKIOS_LX_H_

#include "sta.h"

/* ---- memory ---- */
void	*lx_os_alloc(unsigned long size);			/* zeroed; NULL when there is none */
void	 lx_os_free(void *memory, unsigned long size);
/*
 * Memory the radio itself reads and writes: whole pages, zeroed, which the radio knows from
 * *address on (the machine says where: the radio sees memory through an SMMU). What either
 * side writes the other sees at once: the processor's cache is not in between, which makes
 * reading it slow. NULL when there is none; never given back.
 */
void	*lx_os_radio_memory(unsigned long size, unsigned long long *address);
void	*lx_os_map_registers(unsigned long long physical, unsigned long size);	/* never unmapped */
/* PCIe endpoint (radio model 1): its BAR0 window, config space and capability offsets */
int	 lx_os_pci_bar(unsigned long long *physical, unsigned long *size);	/* 1, or 0 (no PCIe radio) */
int	 lx_os_pci_cfg_read(unsigned offset, unsigned width, unsigned *value);	/* 0, or an errno */
int	 lx_os_pci_cfg_write(unsigned offset, unsigned width, unsigned value);	/* 0, or an errno */
unsigned lx_os_pci_msi_cap(void);
unsigned lx_os_pci_pcie_cap(void);

/* ---- saying things ---- */
void	 lx_os_print(const char *text);				/* for whoever looks for a fault: may be kept back */
void	 lx_os_tell(const char *text);				/* for whoever runs the machine: always said */
void	 lx_os_panic(const char *text) __attribute__((noreturn));

/* ---- time, threads, sleeping ---- */
unsigned long long lx_os_nanoseconds(void);			/* since some moment; never goes back */
void	*lx_os_thread_self(void);				/* a value that tells the kernel's threads apart */
/* a thread that runs function(argument) and ends when that returns: 0, or an errno */
int	 lx_os_thread(const char *name, void (*function)(void *), void *argument);
/*
 * One lock, and sleeping under it as with a condition variable: lx_os_sleep() is called with the
 * lock held, gives it up while asleep and has it again when it returns -- 0 when woken by
 * lx_os_wakeup() on the same address, 1 when the time (nanoseconds; 0: no limit) ran out.
 * The lock is held for a few instructions at a time and never across a call out of the layer.
 */
void	 lx_os_lock(void);
void	 lx_os_unlock(void);
int	 lx_os_sleep(const void *address, unsigned long long nanoseconds);
void	 lx_os_wakeup(const void *address);			/* everyone asleep on it */

/* ---- the rest of the machine ---- */
void	 lx_os_random(void *buffer, unsigned long size);	/* bytes nobody can guess */
/* a number given to the kernel when it was started ("wifi_lx=2"); 0 if it was not */
unsigned lx_os_option(const char *name);
/* Physical radio model: 0 WCN6750/AHB, 1 WCN6855 HW2.0/PCIe. */
unsigned lx_os_radio_model(void);
/* a file the driver asks for by the name Linux has for it, in place: 0, or an errno (ENOENT) */
int	 lx_os_firmware(const char *name, const void **data, unsigned long *size);
/* the processor that runs the radio's firmware: started, and up when this returns; 0 or an errno */
int	 lx_os_rproc_boot(void);
/* the radio's own address (six bytes), if the machine has one for it: 1, or 0 and nothing written */
int	 lx_os_radio_address(unsigned char *address);
/*
 * The network the radio is to join, if the machine was given one: its name and its passphrase,
 * into buffers whose sizes come in and whose contents' lengths go out. 1, or 0.
 */
int	 lx_os_network(unsigned char *name, unsigned *name_length, unsigned char *passphrase, unsigned *passphrase_length);

/* ---- frames: the radio as what carries the machine's network interface ---- */
void	 lx_os_net_attach(const unsigned char *address);	/* there is a radio, and this is its address */
void	 lx_os_net_link(int up);				/* frames can pass now (a network is joined) / no longer */
void	 lx_os_net_input(const unsigned char *frame, unsigned long length);	/* an Ethernet frame has arrived */

/* ---- AWDL: the awdl0 interface and the station thread's dwell windows (board/net.c, board/sta.c, iokit/BoardWLAN.cpp) ---- */
const unsigned char *lx_os_awdl_address(void);			/* awdl0's address, or NULL while there is no awdl0 */
unsigned lx_os_awdl_services(unsigned char *buffer, unsigned capacity);	/* the service TLVs wifip2pd gave, as AWDL encodes them */
void	 lx_os_awdl_hostname(char *label, unsigned capacity);	/* the local DNS label, for MIF's ARPA TLV */
void	 lx_os_awdl_sync(unsigned role);			/* 0 stopped, 1 following, 2 master */
bool	 lx_os_awdl_yield(void);				/* a station request waits: end the dwell soon */
void	 lx_os_awdl_seen(const unsigned char *mac, int rssi, unsigned long long until_ns);	/* a peer last heard, for IPv6 neighbor notices */
void	 lx_os_awdl_action(const unsigned char *frame, unsigned length, unsigned frequency, int signal,
    unsigned long long timestamp);				/* an AWDL action frame for wifip2pd */
unsigned lx_os_awdl_dequeue(unsigned char *frame, unsigned capacity);	/* an IPv6 frame from awdl0 to send in a dwell */
void	 lx_os_awdl_input(const unsigned char *frame, unsigned long length);	/* a decapsulated Ethernet frame for awdl0 */

/*
 * ---- the radio's interrupts (wifi_irq=1). The radio raises one by writing a number to an address
 * (an "MSI": the GIC's register that raises the SPI of that number); vector v of its 32 is data + v.
 * The driver's work for one is done in thread context, on the kernel's thread for them: the
 * function given for a vector is called there after it has fired, with the vector masked until
 * lx_os_irq_enable(). Nothing of the driver runs in an interrupt.
 */
int	 lx_os_irq_msi(unsigned long long *address, unsigned *data);	/* where and what: 1, or 0 (no interrupts) */
int	 lx_os_irq_attach(unsigned vector, void (*function)(void *), void *argument);	/* masked to begin with; 0 or an errno */
void	 lx_os_irq_enable(unsigned vector);
void	 lx_os_irq_disable(unsigned vector);			/* returns when its function is not running */
void	 lx_os_irq_detach(unsigned vector);			/* one vector: returns when its function is not running */
void	 lx_os_irq_detach_all(void);				/* returns when no function is running */
unsigned long long lx_os_irq_count(unsigned vector);		/* how many have arrived */

/* ---- the station: scanning and joining, for whoever asks the kernel (board/sta.h) ---- */
void	 lx_os_station(const struct hakios_sta_ops *ops);	/* here it is, to be asked; NULL: no longer (returns when no call is under way) */
void	 lx_os_station_lost(int error);				/* the network joined is gone by itself */

/*
 * ---- the names the object shows the kernel. lx_start(): bring the driver up on the radio and
 * do what the kernel's options ask (scan; join a network). 0, or an errno. Returns when that is
 * over or has failed; with a network joined the driver stays up, lx_transmit() sends an
 * Ethernet frame through it (0, or an errno; called by one thread, the kernel's own for that),
 * and lx_stop() leaves the network and takes the driver down in order (and does nothing if it
 * is not up).
 */
int	 lx_start(void);
void	 lx_stop(void);
int	 lx_transmit(const unsigned char *frame, unsigned long length);
/* before lx_start(), if the kernel wants it early: take the memory the radio will be shown. 0, or an errno. */
int	 lx_prepare(void);

/*
 * QRTR over the radio's MHI channels (a WCN6855 on PCIe): the transport the QMI helpers
 * (sys/board/qrtr.h) are given with hakios_qmi_set_transport(). The port is opaque; the
 * callbacks have the shapes of that header. The object exports these if it carries the
 * MHI/QRTR layer (radio_model 1).
 */
void	*lx_qrtr_open(void (*receive)(void *, uint32_t, uint32_t, const void *, unsigned long),
	    void (*server)(void *, int, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t), void *context);
int	 lx_qrtr_send(void *port, uint32_t node, uint32_t to, const void *data, unsigned long length);
int	 lx_qrtr_lookup(void *port, uint32_t service, uint32_t version, uint32_t instance);
void	 lx_qrtr_close(void *port);

#endif
