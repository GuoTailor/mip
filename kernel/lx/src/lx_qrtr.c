/*
 * QRTR over the radio's MHI channels ("IPCR", 20 host-to-device and 21 device-to-host): the
 * router and name service the QMI helpers on the kernel's side (drivers/board/qmi.c through
 * sys/board/qrtr.h) talk to, and the MHI driver whose channels carry the datagrams.
 *
 * Our node is 1, the control port 0xfffffffe (Linux's defaults). When the IPCR channels come
 * up a HELLO is sent; the firmware's name service answers with its HELLO and one NEW_SERVER per
 * service (the WLFW QMI service among them), which is matched against what the helpers looked
 * up. Datagrams to the firmware's service go out as DATA in QRTR's version-1 header (version 2
 * headers are read too). The buffers the radio reads and writes come from dma_alloc_coherent()
 * (the pool the radio reaches through the SMMU).
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/systm.h>

#include <linux/dma-mapping.h>
#include <linux/mhi.h>
#include <linux/slab.h>

#include <lx_os.h>
#include "lx.h"

#define LX_QRTR_MAX		8000u
#define LX_QRTR_LOCAL_NODE	1u
#define LX_QRTR_CTRL_PORT	0xfffffffeu
#define LX_QRTR_BCAST_NODE	0xffffffffu
#define LX_QRTR_FIRST_PORT	0x4000u
#define LX_QRTR_PORTS		16
#define LX_QRTR_LOOKUPS		4
#define LX_QRTR_SERVERS		64
#define LX_QRTR_SLICE_NS	(5 * 1000000ull)

enum {
	LX_QRTR_DATA = 1,
	LX_QRTR_HELLO = 2,
	LX_QRTR_BYE = 3,
	LX_QRTR_NEW_SERVER = 4,
	LX_QRTR_DEL_SERVER = 5,
	LX_QRTR_DEL_CLIENT = 6,
	LX_QRTR_RESUME_TX = 7,
	LX_QRTR_NEW_LOOKUP = 10,
	LX_QRTR_DEL_LOOKUP = 11,
};

struct lx_qrtr_ctrl {
	u32 command;
	u32 words[4];			/* a server: service, version|instance<<8, node, port */
};

struct lx_qrtr_hdr {
	u32 version, type, from_node, from_port, confirm, size, to_node, to_port;
};

struct lx_qrtr_port {
	u32 number;
	void (*receive)(void *, u32, u32, const void *, unsigned long);
	void (*server)(void *, int, u32, u32, u32, u32, u32);
	void *context;
	struct {
		u32 service, instance;
		bool asked;
	} lookups[LX_QRTR_LOOKUPS];
	volatile int in_callback;
	volatile bool closing;
};

struct lx_qrtr_server {
	u32 service, instance, node, port;
	bool there;
};

static struct lx_qrtr_port lx_qrtr_ports[LX_QRTR_PORTS];
static struct lx_qrtr_server lx_qrtr_servers[LX_QRTR_SERVERS];
static u32 lx_qrtr_next_port = LX_QRTR_FIRST_PORT;
static u32 lx_qrtr_remote;		/* the node the other end announced */
static bool lx_qrtr_hello;
static struct mhi_device *lx_qrtr_dev;
static bool lx_qrtr_up;
static bool lx_qrtr_driver_registered;

static u32
get32(const u8 *p)
{
	u32 v;

	memcpy(&v, p, 4);
	return v;
}

static u16
get16(const u8 *p)
{
	u16 v;

	memcpy(&v, p, 2);
	return v;
}

static void
put32(u8 *p, u32 v)
{
	memcpy(p, &v, 4);
}

/* ---- an MHI transfer carrying a QRTR packet ----------------------------------------------------- */

static void
lx_qrtr_say_packet(const char *direction, u32 type, u32 node, u32 port, const void *data, u32 length)
{
	static const char digits[] = "0123456789abcdef";
	char line[240];
	int n;

	if (!lx_os_option("wifi_loud")) {
		return;
	}
	n = snprintf(line, sizeof(line), "lx: %llu ms qrtr %s type %u %u:%u len %u ", (unsigned long long)(lx_os_nanoseconds() / 1000000ull),
	    direction, type, node, port, length);
	if (n < 0) {
		return;
	}
	if (n > (int)sizeof(line) - 3) {
		n = (int)sizeof(line) - 3;
	}
	for (u32 i = 0; i < length && i < 64 && n < (int)sizeof(line) - 3; i++) {
		u8 b = ((const u8 *)data)[i];

		line[n++] = digits[b >> 4];
		line[n++] = digits[b & 15];
	}
	line[n++] = '\n';
	line[n] = 0;
	lx_tell("%s", line);
}

static int
lx_qrtr_xmit(u32 type, u32 from_port, u32 to_node, u32 to_port, const void *data, u32 length, bool confirm)
{
	struct mhi_device *dev;
	dma_addr_t dma = 0;
	u8 *packet;
	size_t total;

	if (length > LX_QRTR_MAX || sizeof(struct lx_qrtr_hdr) + ((length + 3) & ~3u) > 8192) {
		return EMSGSIZE;
	}
	lx_os_lock();
	dev = lx_qrtr_up ? lx_qrtr_dev : NULL;
	lx_os_unlock();
	if (dev == NULL) {
		return ENOTCONN;
	}
	total = sizeof(struct lx_qrtr_hdr) + ((length + 3) & ~3u);
	packet = dma_alloc_coherent(dev->mhi_cntrl->cntrl_dev, total, &dma, GFP_KERNEL);
	if (packet == NULL) {
		return ENOMEM;
	}
	bzero(packet, total);
	put32(packet + 0, 1);				/* version 1 */
	put32(packet + 4, type);
	put32(packet + 8, LX_QRTR_LOCAL_NODE);
	put32(packet + 12, from_port);
	put32(packet + 16, confirm ? 1 : 0);
	put32(packet + 20, length);
	put32(packet + 24, to_node);
	put32(packet + 28, to_port);
	if (length != 0) {
		memcpy(packet + sizeof(struct lx_qrtr_hdr), data, length);
	}
	lx_qrtr_say_packet("tx", type, to_node, to_port, data, length);
	for (unsigned ms = 0; ms < 1000; ms++) {
		int ret = mhi_queue_buf(dev, DMA_TO_DEVICE, packet, total, MHI_EOT);

		if (ret == 0) {
			return 0;
		}
		if (ret != -EAGAIN && ret != -EBUSY) {
			return ret < 0 ? -ret : ret;
		}
		lx_pause_ms(1);
	}
	return EAGAIN;
}

static void
lx_qrtr_control_send(u32 command, u32 from_port, u32 to_node, u32 to_port, u32 w0, u32 w1, u32 w2, u32 w3)
{
	struct lx_qrtr_ctrl pkt;

	bzero(&pkt, sizeof(pkt));
	pkt.command = command;
	pkt.words[0] = w0;
	pkt.words[1] = w1;
	pkt.words[2] = w2;
	pkt.words[3] = w3;
	(void)lx_qrtr_xmit(command, from_port, to_node, to_port, &pkt, sizeof(pkt), false);
}

/* ---- what the name service says, to the ports that asked ---------------------------------------- */

static void
lx_qrtr_tell_port(struct lx_qrtr_port *port, u32 service, u32 instance, u32 node, u32 port_number, bool arrived)
{
	void (*server)(void *, int, u32, u32, u32, u32, u32) = NULL;
	void *context = NULL;

	lx_os_lock();
	if (port->number != 0 && !port->closing && port->server != NULL) {
		server = port->server;
		context = port->context;
		port->in_callback++;
	}
	lx_os_unlock();
	if (server == NULL) {
		return;
	}
	server(context, arrived ? 1 : 0, service, instance & 0xff, instance >> 8, node, port_number);
	lx_os_lock();
	port->in_callback--;
	lx_os_unlock();
}

static void
lx_qrtr_tell(u32 service, u32 instance, u32 node, u32 port_number, bool arrived)
{
	u32 p;

	for (p = 0; p < LX_QRTR_PORTS; p++) {
		bool match = false;

		lx_os_lock();
		for (unsigned l = 0; l < LX_QRTR_LOOKUPS; l++) {
			if (lx_qrtr_ports[p].number != 0 && !lx_qrtr_ports[p].closing &&
			    lx_qrtr_ports[p].lookups[l].asked &&
			    lx_qrtr_ports[p].lookups[l].service == service &&
			    (lx_qrtr_ports[p].lookups[l].instance == 0 ||
			     lx_qrtr_ports[p].lookups[l].instance == instance)) {
				match = true;
				break;
			}
		}
		lx_os_unlock();
		if (match) {
			lx_qrtr_tell_port(&lx_qrtr_ports[p], service, instance, node, port_number, arrived);
		}
	}
}

static void
lx_qrtr_new_server(u32 service, u32 instance, u32 node, u32 port_number)
{
	unsigned slot = LX_QRTR_SERVERS;
	bool exists = false;

	lx_os_lock();
	for (unsigned i = 0; i < LX_QRTR_SERVERS; i++) {
		if (lx_qrtr_servers[i].there && lx_qrtr_servers[i].node == node && lx_qrtr_servers[i].port == port_number) {
			exists = true;
			break;
		}
		if (!lx_qrtr_servers[i].there && slot == LX_QRTR_SERVERS) {
			slot = i;
		}
	}
	if (!exists && slot < LX_QRTR_SERVERS) {
		lx_qrtr_servers[slot].there = true;
		lx_qrtr_servers[slot].service = service;
		lx_qrtr_servers[slot].instance = instance;
		lx_qrtr_servers[slot].node = node;
		lx_qrtr_servers[slot].port = port_number;
	}
	lx_os_unlock();
	if (exists) {
		return;
	}
	if (slot == LX_QRTR_SERVERS) {
		printf("lx: qrtr: no room for another server\n");
		return;
	}
	lx_tell("lx: qrtr: service %#x version %u instance %u at node %#x port %#x\n", service, instance & 0xff,
	    instance >> 8, node, port_number);
	lx_qrtr_tell(service, instance, node, port_number, true);
}

static void
lx_qrtr_del_server(u32 service, u32 instance, u32 node, u32 port_number, bool by_node)
{
	u32 svc = 0, inst = 0, nd = 0, po = 0;
	bool gone = false;

	(void)service;
	(void)instance;
	lx_os_lock();
	for (unsigned i = 0; i < LX_QRTR_SERVERS; i++) {
		if (lx_qrtr_servers[i].there &&
		    (by_node ? lx_qrtr_servers[i].node == node
			     : (lx_qrtr_servers[i].node == node && lx_qrtr_servers[i].port == port_number))) {
			svc = lx_qrtr_servers[i].service;
			inst = lx_qrtr_servers[i].instance;
			nd = lx_qrtr_servers[i].node;
			po = lx_qrtr_servers[i].port;
			lx_qrtr_servers[i].there = false;
			gone = true;
			break;
		}
	}
	lx_os_unlock();
	if (gone) {
		lx_qrtr_tell(svc, inst, nd, po, false);
	}
}

static void
lx_qrtr_control(const struct lx_qrtr_hdr *header, const u8 *payload, u32 length)
{
	struct lx_qrtr_ctrl pkt;

	if (length < 4) {
		return;
	}
	bzero(&pkt, sizeof(pkt));
	memcpy(&pkt, payload, length < sizeof(pkt) ? length : sizeof(pkt));
	switch (pkt.command) {
	case LX_QRTR_HELLO:
		if (header->from_node != LX_QRTR_LOCAL_NODE) {
			lx_os_lock();
			lx_qrtr_remote = header->from_node;
			if (!lx_qrtr_hello) {
				lx_qrtr_hello = true;
			} else {
				lx_os_unlock();
				break;
			}
			lx_os_unlock();
			lx_qrtr_control_send(LX_QRTR_HELLO, LX_QRTR_CTRL_PORT, header->from_node, LX_QRTR_CTRL_PORT, 0, 0, 0, 0);
			lx_tell("lx: qrtr: HELLO from node %#x, answered\n", header->from_node);
		}
		break;
	case LX_QRTR_NEW_SERVER:
		lx_qrtr_new_server(pkt.words[0], pkt.words[1], pkt.words[2], pkt.words[3]);
		break;
	case LX_QRTR_DEL_SERVER:
		lx_qrtr_del_server(pkt.words[0], pkt.words[1], pkt.words[2], pkt.words[3], false);
		break;
	case LX_QRTR_BYE:
		lx_qrtr_del_server(0, 0, header->from_node, 0, true);
		break;
	default:
		break;
	}
}

/* ---- a datagram that arrived -------------------------------------------------------------------- */

static int
lx_qrtr_parse(const u8 *data, u32 length, struct lx_qrtr_hdr *h, u32 *at)
{
	if (length >= sizeof(*h) && data[0] == 1) {
		memcpy(h, data, sizeof(*h));
		*at = sizeof(*h);
	} else if (length >= 16 && data[0] == 3) {
		u32 hl = 16u + data[3];
		u32 from_port, to_port, from_node, to_node;

		bzero(h, sizeof(*h));
		h->version = 2;
		h->type = data[1];
		h->confirm = data[2] & 1;
		h->size = get32(data + 4);
		from_node = get16(data + 8);
		from_port = get16(data + 10);
		to_node = get16(data + 12);
		to_port = get16(data + 14);
		h->from_node = from_node == 0xffff ? LX_QRTR_BCAST_NODE : from_node;
		h->from_port = from_port == 0xfffe ? LX_QRTR_CTRL_PORT : from_port;
		h->to_node = to_node == 0xffff ? LX_QRTR_BCAST_NODE : to_node;
		h->to_port = to_port == 0xfffe ? LX_QRTR_CTRL_PORT : to_port;
		*at = hl;
	} else {
		return -1;
	}
	if (h->size == 0 || *at > length || h->size > length - *at) {
		return -1;
	}
	return 0;
}

static void
lx_qrtr_rx(const u8 *data, u32 length)
{
	struct lx_qrtr_hdr h;
	u32 at = 0;

	if (lx_qrtr_parse(data, length, &h, &at) != 0) {
		lx_tell("lx: qrtr: %u bytes that are not a datagram\n", length);
		return;
	}
	if (lx_qrtr_remote == 0 && h.from_node != LX_QRTR_LOCAL_NODE && h.from_node != LX_QRTR_BCAST_NODE) {
		lx_qrtr_remote = h.from_node;
	}
	if (h.type == LX_QRTR_RESUME_TX) {
		return;
	}
	if (h.confirm) {
		/* (Linux's qrtr_ctrl_pkt: cmd, then the node and port whose flow the sender may resume) */
		lx_qrtr_control_send(LX_QRTR_RESUME_TX, h.to_port, h.from_node, h.from_port, h.to_node, h.to_port, 0, 0);
	}
	if (h.to_port == LX_QRTR_CTRL_PORT) {
		lx_qrtr_control(&h, data + at, h.size);
		return;
	}
	if (h.type == LX_QRTR_DATA && h.to_port != LX_QRTR_BCAST_NODE) {
		lx_qrtr_say_packet("rx", h.type, h.from_node, h.from_port, data + at, h.size);
		for (unsigned p = 0; p < LX_QRTR_PORTS; p++) {
			void (*receive)(void *, u32, u32, const void *, unsigned long) = NULL;
			void *context = NULL;
			struct lx_qrtr_port *port = &lx_qrtr_ports[p];

			if (port->number != h.to_port) {
				continue;
			}
			lx_os_lock();
			if (port->number == h.to_port && !port->closing && port->receive != NULL) {
				receive = port->receive;
				context = port->context;
				port->in_callback++;
			}
			lx_os_unlock();
			if (receive != NULL) {
				receive(context, h.from_node, h.from_port, data + at, h.size);
				lx_os_lock();
				port->in_callback--;
				lx_os_unlock();
				return;
			}
		}
	}
}

/* ---- the MHI driver whose channels carry it ----------------------------------------------------- */

#define LX_QRTR_RX_BUFS		64

static void
lx_qrtr_mhi_dl_cb(struct mhi_device *dev, struct mhi_result *result)
{
	if (result->transaction_status == -ENOTCONN) {
		return;
	}
	if (result->transaction_status == 0 && result->bytes_xferd > 0) {
		lx_qrtr_rx(result->buf_addr, (u32)result->bytes_xferd);
	}
	lx_os_lock();
	{
		bool up = lx_qrtr_up && lx_qrtr_dev == dev;

		lx_os_unlock();
		if (up) {
			int ret = mhi_queue_buf(dev, DMA_FROM_DEVICE, result->buf_addr, dev->mhi_cntrl->buffer_len, MHI_EOT);

			if (ret != 0) {
				printf("lx: qrtr: a receive buffer cannot be queued again: %d\n", ret);
			}
		}
	}
}

static void
lx_qrtr_mhi_ul_cb(struct mhi_device *dev, struct mhi_result *result)
{
	(void)dev;
}

static int
lx_qrtr_mhi_probe(struct mhi_device *dev, const struct mhi_device_id *id)
{
	unsigned long long ms;
	size_t len = dev->mhi_cntrl->buffer_len;
	int free_desc, ret;

	(void)id;
	if (len == 0 || len > 8192) {
		len = 8192;
	}
	ret = mhi_prepare_for_transfer(dev);
	if (ret != 0) {
		lx_tell("lx: qrtr: the IPCR channels cannot be prepared: %d\n", ret);
		return ret;
	}
	ms = lx_os_nanoseconds();
	free_desc = mhi_get_free_desc_count(dev, DMA_FROM_DEVICE);
	if (free_desc <= 0 || free_desc > LX_QRTR_RX_BUFS) {
		free_desc = 32;
	}
	{
		int queued = 0;

		for (int i = 0; i < free_desc; i++) {
			dma_addr_t dma = 0;
			void *buf = dma_alloc_coherent(dev->mhi_cntrl->cntrl_dev, len, &dma, GFP_KERNEL);

			if (buf == NULL) {
				break;
			}
			ret = mhi_queue_buf(dev, DMA_FROM_DEVICE, buf, len, MHI_EOT);
			if (ret != 0) {
				dma_free_coherent(dev->mhi_cntrl->cntrl_dev, len, buf, dma);
				break;
			}
			queued++;
		}
		lx_os_lock();
		lx_qrtr_dev = dev;
		lx_qrtr_up = true;
		lx_qrtr_hello = false;
		lx_qrtr_remote = 0;
		lx_os_unlock();
		lx_tell("lx: qrtr: IPCR channels ready, %d receive buffers of %zu bytes (%llu ms)\n", queued, len,
		    (lx_os_nanoseconds() - ms) / 1000000ull);
		/* introduce ourselves to the other end's name service */
		lx_qrtr_control_send(LX_QRTR_HELLO, LX_QRTR_CTRL_PORT, LX_QRTR_BCAST_NODE, LX_QRTR_CTRL_PORT, 0, 0, 0, 0);
	}
	return 0;
}

static void
lx_qrtr_mhi_remove(struct mhi_device *dev)
{
	lx_os_lock();
	lx_qrtr_up = false;
	lx_qrtr_dev = NULL;
	lx_qrtr_hello = false;
	lx_os_unlock();
	for (unsigned i = 0; i < LX_QRTR_SERVERS; i++) {
		if (lx_qrtr_servers[i].there) {
			lx_qrtr_del_server(0, 0, lx_qrtr_servers[i].node, lx_qrtr_servers[i].port, false);
		}
	}
	mhi_unprepare_from_transfer(dev);
	lx_tell("lx: qrtr: the IPCR channels are gone\n");
}

static const struct mhi_device_id lx_qrtr_mhi_ids[] = {
	{ .chan = "IPCR" },
	{ },
};

static struct mhi_driver lx_qrtr_mhi_driver = {
	.id_table = lx_qrtr_mhi_ids,
	.probe = lx_qrtr_mhi_probe,
	.remove = lx_qrtr_mhi_remove,
	.ul_xfer_cb = lx_qrtr_mhi_ul_cb,
	.dl_xfer_cb = lx_qrtr_mhi_dl_cb,
	.driver = {
		.name = "lx_qrtr_mhi",
	},
};

int
lx_qrtr_init(void)
{
	int ret;

	if (lx_qrtr_driver_registered) {
		return 0;
	}
	ret = __mhi_driver_register(&lx_qrtr_mhi_driver, NULL);
	if (ret != 0) {
		lx_tell("lx: qrtr: the IPCR MHI driver cannot be registered: %d\n", ret);
		return ret;
	}
	lx_qrtr_driver_registered = true;
	return 0;
}

/* ---- what the kernel's QMI helpers call (sys/board/qrtr.h) --------------------------------------- */

void *
lx_qrtr_open(void (*receive)(void *, u32, u32, const void *, unsigned long),
    void (*server)(void *, int, u32, u32, u32, u32, u32), void *context)
{
	struct lx_qrtr_port *port = NULL;

	lx_os_lock();
	for (unsigned p = 0; p < LX_QRTR_PORTS; p++) {
		if (lx_qrtr_ports[p].number == 0) {
			port = &lx_qrtr_ports[p];
			bzero(port, sizeof(*port));
			if (lx_qrtr_next_port < LX_QRTR_FIRST_PORT) {
				lx_qrtr_next_port = LX_QRTR_FIRST_PORT;
			}
			port->number = lx_qrtr_next_port++;
			port->receive = receive;
			port->server = server;
			port->context = context;
			break;
		}
	}
	lx_os_unlock();
	if (port != NULL) {
		lx_tell("lx: qrtr: port %#x opened\n", port->number);
	}
	return port;
}

int
lx_qrtr_send(void *handle, u32 node, u32 to, const void *data, unsigned long length)
{
	struct lx_qrtr_port *port = handle;

	if (port == NULL || port->number == 0 || port->closing || data == NULL || length == 0 || length > LX_QRTR_MAX) {
		return EINVAL;
	}
	return lx_qrtr_xmit(LX_QRTR_DATA, port->number, node, to, data, (u32)length, false);
}

int
lx_qrtr_lookup(void *handle, u32 service, u32 version, u32 instance)
{
	struct lx_qrtr_port *port = handle;
	u32 wanted = instance != 0 ? (version & 0xff) | (instance << 8) : 0;
	bool added = false;

	if (port == NULL || port->number == 0 || port->closing) {
		return EINVAL;
	}
	lx_os_lock();
	for (unsigned l = 0; l < LX_QRTR_LOOKUPS; l++) {
		if (!port->lookups[l].asked) {
			port->lookups[l].service = service;
			port->lookups[l].instance = wanted;
			port->lookups[l].asked = true;
			added = true;
			break;
		}
	}
	lx_os_unlock();
	if (!added) {
		return ENOSPC;
	}
	lx_tell("lx: qrtr: port %#x looks for service %#x (version %u, instance %u)\n", port->number, service, version, instance);
	/* (the services the other end announced before this question) */
	for (unsigned i = 0; i < LX_QRTR_SERVERS; i++) {
		bool there;
		u32 svc, inst, node, po;

		lx_os_lock();
		there = lx_qrtr_servers[i].there && lx_qrtr_servers[i].service == service &&
		    (wanted == 0 || lx_qrtr_servers[i].instance == wanted);
		svc = lx_qrtr_servers[i].service;
		inst = lx_qrtr_servers[i].instance;
		node = lx_qrtr_servers[i].node;
		po = lx_qrtr_servers[i].port;
		lx_os_unlock();
		if (there) {
			lx_qrtr_tell_port(port, svc, inst, node, po, true);
		}
	}
	return 0;
}

void
lx_qrtr_close(void *handle)
{
	struct lx_qrtr_port *port = handle;

	if (port == NULL) {
		return;
	}
	lx_os_lock();
	port->closing = true;
	lx_os_unlock();
	for (unsigned ms = 0; port->in_callback != 0 && ms < 5000; ms++) {
		lx_pause_ms(1);
	}
	lx_os_lock();
	port->number = 0;
	port->receive = NULL;
	port->server = NULL;
	port->context = NULL;
	bzero(port->lookups, sizeof(port->lookups));
	port->closing = false;
	lx_os_unlock();
}
