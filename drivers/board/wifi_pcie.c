/*
 * The host side of the phone's Wi-Fi radio: PCIe 0 on the SM8350 (qcom,pcie@1c00000), for the
 * WCN6855 / QCA6490 endpoint that board/wifi.c hands to Linux's ath11k (kernel/lx) afterwards.
 *
 * What is here: the pins, the supplies, the clocks and resets, the PHY's sequence from the
 * phone's device tree, link training, the endpoint's identity, the outbound address translation,
 * its BAR, the BDF-to-SID table, and the endpoint's config space. Everything is the same part
 * the phone's Android drives with msm_pci / cnss2 (SM8350 gcc-lahaina.c, pinctrl-lahaina.c,
 * pci-msm.c and pci-msm-msi.c; the DT values are in E:/hackios/mars-data/hakios-port/phone.dts):
 *
 *   pins        94 PERST (output, low = in reset), 95 CLKREQ (pcie0_clkreqn, function 1),
 *               96 WAKE (input, pulled up), 64 WLAN_EN (output, the radio's own enable)
 *   supplies    by RPMh: vdd-wlan-aon smpe2 1012 mV, vdd-wlan-dig smpb11 1012 mV,
 *               vdd-wlan-io smpb10 1800 mV, vdd-wlan-rfa1 smpc1 1900 mV,
 *               vdd-wlan-rfa2 smpb12 1350 mV, wlan-ant-switch ldoe7 2800 mV;
 *               the PCIe PHY's vreg-1p8 ldob6 1200 mV and vreg-0p9 ldob5 880 mV
 *   clocks      GCC: one GDSC (gcc_pcie_0_gdsc at +0x6b004, collapse vote in syscon 0x152128
 *               bit 0), core reset +0x6b000, PHY reset +0x6c01c, pipe mux +0x6b054,
 *               aux RCG +0x6b058 and PHY rate-change RCG +0x6b03c; branch votes at +0x52000
 *               and +0x52008; clkref at +0x8c004
 *   registers   PARF 0x1c00000, QMP PHY 0x1c06000, DWC DBI/ELBI 0x60000000, iATU 0x60001000,
 *               config aperture 0x60100000, BAR0 at 0x60400000 (2 MiB)
 *   SMMU        the endpoint is stream 0x1c01 (PARF BDF_TO_SID entry BDF 0x0100 -> sid 1, base
 *               0x1c00); board/wifi.c's radio_space maps that stream to our page tables, the
 *               same ones that give the radio its DMA addresses at 0xa0000000...
 *   MSI         the GIC's doorbell register at 0x17a10040 (qcom,pci-msi, 32 SPI 768..799),
 *               shown to the radio by board/wifi.c: vector v is data 800 + v, GIC INTID 800 + v
 *
 * The endpoint is the same single-function device: vendor 0x17cb, device 0x1103, 64-bit BAR0
 * of 2 MiB, PCIe capability and MSI capability (not the DesignWare MSI receiver: this board's
 * DT routes the endpoint's MSI writes straight to the GIC). The config aperture is left with
 * memory space enabled and bus mastering off; the driver enables bus mastering only once its
 * SMMU context and MSI page are in place.
 */
#include <stdbool.h>
#include <stdint.h>

#include <kern/clock.h>
#include <kern/locks.h>
#include <kern/sched_prim.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <vm/memory_types.h>
#include <vm/vm_kern.h>

#define HAKIOS_MMIO_SYNC
#include "board.h"
#include "log.h"
#include "mmio.h"
#include "time.h"
#include "cmd_db.h"
#include "qcom_vreg.h"
#include "wifi_pcie.h"

extern vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t phys_addr, vm_size_t size);
extern vm_offset_t ml_io_map_unmappable(vm_offset_t phys_addr, vm_size_t size, unsigned int prot);
extern void hakios_rpmh_lock(void);
extern void hakios_rpmh_unlock(void);

extern int hakios_wifi_say(const char *format, ...) __printflike(1, 2);
extern int hakios_wifi_tell(const char *format, ...) __printflike(1, 2);
#define say hakios_wifi_say
#define tell hakios_wifi_tell

/* ---- hardware addresses of this PCIe controller (SM8350, mars' live DT) --------------------------- */

#define PCIE_PARF_PHYS          0x01c00000ull
#define PCIE_PARF_SIZE          0x3000
#define PCIE_PHY_PHYS           0x01c06000ull
#define PCIE_PHY_SIZE           0x2000
#define PCIE_DBI_PHYS           0x60000000ull
#define PCIE_DBI_SIZE           0x1000
#define PCIE_IATU_PHYS          0x60001000ull
#define PCIE_IATU_SIZE          0x1000
#define PCIE_CONF_PHYS          0x60100000ull
#define PCIE_CONF_SIZE          0x1000
#define PCIE_MEM_WINDOW         0x60300000ull    /* DT ranges: memory window 0x60300000..0x63ffffff */
#define PCIE_MEM_WINDOW_SIZE    0x03d00000ull
#define PCIE_BAR_HOST_BASE      0x60400000ull    /* BAR0 inside the window, as Android assigns it */
#define PCIE_BAR_SIZE           0x200000ull
#define PCIE_EP_BDF             0x0100u          /* bus 1, device 0, function 0 */
#define PCIE_SLV_ADDR_SPACE     0x04000000u      /* dt qcom,slv-addr-space-size */

/* GCC registers, relative to the GCC base (0x100000): gcc-lahaina.c */
#define GCC_GDSC                0x6b004
#define GCC_CORE_RESET          0x6b000
#define GCC_PHY_RESET           0x6c01c
#define GCC_PIPE_MUX            0x6b054
#define GCC_AUX_RCG             0x6b058
#define GCC_PHY_RCHNG_RCG       0x6b03c
#define GCC_VOTE_AHB            0x52000         /* bits 11,12,18,19,22: NoC, TBU, DDR TBU, phy_rchng */
#define GCC_VOTE_AXD            0x52008         /* bits 0..5: slv_axi, mstr_axi, cfg_ahb, aux, pipe, slv_q2a */
#define GCC_CLKREF              0x8c004
#define GCC_CLKREF_EN           (1u << 0)
#define GCC_GPLL0_VOTE          0x52018         /* gcc_gpll0 .enable_reg, BIT(0) */
#define GCC_GPLL0_MODE          0x0             /* gcc_gpll0 .offset; PLL_MODE: bit 31 lock, bit 30 active */
#define GCC_GPLL0_LOCK          (1u << 31)
#define GCC_COLLAPSE_VOTE       0x52128         /* syscon@152128 minus GCC base 0x100000 */

/* GCC branch CBCRs to wait for (bit 31: the branch is off) */
#define GCC_CBCR_SLV_Q2A        0x6b010
#define GCC_CBCR_SLV_AXI        0x6b014
#define GCC_CBCR_MSTR_AXI       0x6b01c
#define GCC_CBCR_CFG_AHB        0x6b024
#define GCC_CBCR_AUX            0x6b028
#define GCC_CBCR_PIPE           0x6b030
#define GCC_CBCR_PHY_RCHNG      0x6b038

/* PARF (0x1c00000) */
#define PARF_SYS_CTRL           0x000
#define PARF_PM_CTRL            0x020
#define PARF_PHY_CTRL           0x040
#define PARF_MHI_CLOCK_RESET    0x174
#define PARF_AXI_MSTR_WR_HALT   0x1a8
#define PARF_LTSSM              0x1b0
#define PARF_INT_ALL_STATUS     0x224
#define PARF_INT_ALL_CLEAR      0x228
#define PARF_INT_ALL_MASK       0x22c
#define PARF_LANE_SKEW          0x2c4
#define PARF_DBI_BASE           0x350
#define PARF_SLV_ADDR_SPACE     0x358
#define PARF_DEVICE_TYPE        0x1000
#define PARF_BDF_TO_SID_N       0x2000
#define PARF_BDF_TO_SID_CFG     0x2c00
#define PARF_BDF_TO_SID_ENTRIES 256
#define PARF_CLKREQ_OVERRIDE    0x2b0

/* QMP PHY (0x1c06000) */
#define PHY_SW_RESET            0x200
#define PHY_POWER_DOWN          0x240
#define PHY_START               0x244
#define PHY_STATUS              0x214
#define PHY_STATUS_READY_BIT    (1u << 6)
#define PHY_STATUS_READY_MASK   PHY_STATUS_READY_BIT

/* DWC DBI (dm_core, 0x60000000) */
#define DBI_PORT_LINK_CONTROL   0x710
#define DBI_LINK_CONTROL        0x080
#define DBI_LINK_CAP            0x07c
#define DBI_LINK_CONTROL2       0x0a0
#define DBI_DEVICE_CONTROL      0x018
#define DBI_MSI_FLAGS           0x002
#define DBI_GEN3_MISC           0x8bc
#define DBI_GEN3_RELATED        0x890
#define DBI_GEN3_EQ_CONTROL     0x8a8
#define DBI_GEN3_EQ_FB_MODE     0x8ac
#define DBI_GEN3_PRESET         0x154
#define DBI_GEN4_PRESET         0x178
#define DBI_AUX_CLK_FREQ        0xb40
#define DBI_ACK_F_ASPM          0x80c
#define DBI_MAX_READ_REQ        0x078
#define DBI_PORT_LOGIC_EQU      0x80c
#define DBI_TYPE1_APERTURE      0x020
#define ELBI_XMLH_LINK_UP       (1u << 10)
#define DBI_LINK_UP             (1u << 29)
#define DBI_LINK_SPEED_MASK     0x000f0000u
#define DBI_LINK_SPEED_SHIFT    16

/* iATU (0x60001000) */
#define IATU_REGION(n)          (0x200 * (n))
#define IATU_CTRL1              0x00
#define IATU_CTRL2              0x04
#define IATU_LBAR               0x08
#define IATU_UBAR               0x0c
#define IATU_LAR                0x10
#define IATU_LTAR               0x14
#define IATU_UTAR               0x18
#define IATU_ENABLE             (1u << 31)
#define IATU_TYPE_CFG0          4
#define IATU_TYPE_MEM           0

#define PCIE_EP_VENDOR          0x17cbu
#define PCIE_EP_DEVICE          0x1103u
#define PCIE_EP_SUBSYS          0x010817cbu
#define PCIE_AUX_MHZ            20u
#define PCIE_TARGET_SPEED       2u              /* Gen2, as cnss2 selects ("no default_gen_speed") */

#define PIN_WLAN_EN             64
#define PIN_BT_EN               65              /* not ours: only its level matters to the PMU sequencing */
#define PIN_SW_CTRL             153
#define PIN_PERST               94
#define PIN_CLKREQ              95
#define PIN_WAKE                96

#define CFG_OUTPUT              (1u << 9)

/* The QMP v5 sequence from mars' DT (qcom,phy-sequence, 75 triples), in order. */
struct pcie_phy_reg {
	uint16_t offset;
	uint8_t value;
	uint8_t delay;
};

static const struct pcie_phy_reg phy_sequence[] = {
	{ 0x240, 0x03, 0 }, { 0x94, 0x08, 0 }, { 0x154, 0x34, 0 }, { 0x16c, 0x08, 0 },
	{ 0x58, 0x0f, 0 }, { 0xa4, 0x42, 0 }, { 0x110, 0x24, 0 }, { 0x11c, 0x03, 0 },
	{ 0x118, 0xb4, 0 }, { 0x10c, 0x02, 0 }, { 0x1bc, 0x11, 0 }, { 0xbc, 0x82, 0 },
	{ 0xd4, 0x03, 0 }, { 0xd0, 0x55, 0 }, { 0xcc, 0x55, 0 }, { 0xb0, 0x1a, 0 },
	{ 0xac, 0x0a, 0 }, { 0xc4, 0x68, 0 }, { 0xe0, 0x02, 0 }, { 0xdc, 0xaa, 0 },
	{ 0xd8, 0xab, 0 }, { 0xb8, 0x34, 0 }, { 0xb4, 0x14, 0 }, { 0x158, 0x01, 0 },
	{ 0x74, 0x06, 0 }, { 0x7c, 0x16, 0 }, { 0x84, 0x36, 0 }, { 0x78, 0x06, 0 },
	{ 0x80, 0x16, 0 }, { 0x88, 0x36, 0 }, { 0x1b0, 0x1e, 0 }, { 0x1ac, 0xca, 0 },
	{ 0x1b8, 0x18, 0 }, { 0x1b4, 0xa2, 0 }, { 0x50, 0x07, 0 }, { 0x10, 0x01, 0 },
	{ 0x1c, 0x31, 0 }, { 0x20, 0x01, 0 }, { 0x24, 0xde, 0 }, { 0x28, 0x07, 0 },
	{ 0x30, 0x4c, 0 }, { 0x34, 0x06, 0 }, { 0xee4, 0x20, 0 }, { 0xe84, 0x75, 0 },
	{ 0xe90, 0x3f, 0 }, { 0x115c, 0x7f, 0 }, { 0x1160, 0xff, 0 }, { 0x1164, 0xbf, 0 },
	{ 0x1168, 0x3f, 0 }, { 0x116c, 0xd8, 0 }, { 0x1170, 0xdc, 0 }, { 0x1174, 0xdc, 0 },
	{ 0x1178, 0x5c, 0 }, { 0x117c, 0x34, 0 }, { 0x1180, 0xa6, 0 }, { 0x1190, 0x34, 0 },
	{ 0x10d8, 0x07, 0 }, { 0xe3c, 0x1d, 0 }, { 0xe40, 0x0c, 0 }, { 0x10dc, 0x00, 0 },
	{ 0x104c, 0x08, 0 }, { 0x1050, 0x08, 0 }, { 0x1044, 0xf0, 0 }, { 0x11a4, 0x38, 0 },
	{ 0x10cc, 0xf0, 0 }, { 0x694, 0x00, 0 }, { 0x654, 0x00, 0 }, { 0x6a8, 0x0f, 0 },
	{ 0x48, 0x90, 0 }, { 0x620, 0xc1, 0 }, { 0x388, 0x77, 0 }, { 0x398, 0x0b, 0 },
	{ 0x2dc, 0x05, 0 }, { 0x200, 0x00, 0 }, { 0x244, 0x03, 0 },
};

/* The radios' own supplies, as mars' DT cnss node and pci node list them. */
struct pcie_rail {
	const char *name;
	uint16_t mv;
	bool arc;
	uint16_t level;                 /* ARC rails: the level to ask for */
	bool raw_level;                 /* true: the raw value goes to RPMh (clk-rpmh's xo.lvl = 3) */
};

static const struct pcie_rail rails[] = {
	{ "smpe2", 1012, false, 0, false },     /* vdd-wlan-aon */
	{ "smpb11", 1012, false, 0, false },    /* vdd-wlan-dig */
	{ "smpb10", 1800, false, 0, false },    /* vdd-wlan-io */
	{ "smpc1", 1900, false, 0, false },     /* vdd-wlan-rfa1 */
	{ "smpb12", 1350, false, 0, false },    /* vdd-wlan-rfa2 */
	{ "ldoe7", 2800, false, 0, false },     /* wlan-ant-switch */
	{ "ldob6", 1200, false, 0, false },     /* vreg-1p8 (1.2 V) */
	{ "ldob5", 880, false, 0, false },      /* vreg-0p9 (0.88 V) */
	{ "cx.lvl", 0, true, 256, false },      /* vreg-cx: NOM */
	{ "xo.lvl", 0, true, 3, true },         /* pcie_0_ref_clk_src: CXO */
};

#define RAILS           (sizeof(rails) / sizeof(rails[0]))
#define VREG_BATCH      5               /* at most 5 VRM rails (15 writes) per RPMh request */

struct pcie_block {
	vm_offset_t base;
	uint32_t size;
	const char *name;
};

static struct {
	bool up;
	struct pcie_block gcc, tlmm, parf, phy, dbi, iatu, cfg, bar;
	vm_offset_t rsc;
	uint32_t tcs_offset;
	vm_offset_t cmd_db;
	uint32_t cmd_db_size;
	bool rails_voted;
	uint16_t bar_mapped;
	uint16_t pcie_cap, msi_cap;
	uint32_t link_status;
	uint32_t stop_at;               /* boot-arg wifi_pcie_stop=N: stop before checkpoint N+1 (diagnosis) */
} pcie;

/* A named point in the cold start; with wifi_pcie_stop=N the bring-up ends here so what lies beyond is left alone. */
static bool
pcie_checkpoint(uint32_t n, const char *what)
{
	tell("wifi: pcie: checkpoint %u: %s\n", n, what);
	if (pcie.stop_at == n) {
		tell("wifi: pcie: stopped at checkpoint %u as asked (wifi_pcie_stop)\n", n);
		return false;
	}
	return true;
}

static uint32_t
parf_rd(uint32_t offset)
{
	return rd(pcie.parf.base + offset);
}

static void
parf_wr(uint32_t offset, uint32_t value)
{
	wr(pcie.parf.base + offset, value);
}

static uint32_t
phy_rd(uint32_t offset)
{
	return rd(pcie.phy.base + offset);
}

static void
phy_wr(uint32_t offset, uint32_t value)
{
	wr(pcie.phy.base + offset, value);
}

static uint32_t
dbi_rd(uint32_t offset)
{
	return rd(pcie.dbi.base + offset);
}

static void
dbi_wr(uint32_t offset, uint32_t value)
{
	wr(pcie.dbi.base + offset, value);
}

static uint32_t
gcc_rd(uint32_t offset)
{
	return rd(pcie.gcc.base + offset);
}

static void
gcc_wr(uint32_t offset, uint32_t value)
{
	wr(pcie.gcc.base + offset, value);
}

static uint16_t
cfg_rd16(uint32_t offset)
{
	vm_offset_t at = pcie.cfg.base + offset;
	uint16_t value;

	__asm__ volatile ("ldrh %w0, [%1]" : "=r" (value) : "r" (at) : "memory");
	return value;
}

static uint32_t
cfg_rd32(uint32_t offset)
{
	return rd(pcie.cfg.base + offset);
}

static void
cfg_wr16(uint32_t offset, uint16_t value)
{
	vm_offset_t at = pcie.cfg.base + offset;

	__asm__ volatile ("strh %w0, [%1]" : : "r" (value), "r" (at) : "memory");
	__asm__ volatile ("dsb sy" ::: "memory");
}

static void
cfg_wr32(uint32_t offset, uint32_t value)
{
	wr(pcie.cfg.base + offset, value);
	__asm__ volatile ("dsb sy" ::: "memory");
}

static bool
map_block(struct pcie_block *block, uint64_t physical, uint32_t size, const char *name)
{
	block->base = ml_io_map_unmappable(physical, size, VM_WIMG_IO);
	block->size = size;
	block->name = name;
	if (block->base == 0) {
		tell("wifi: pcie: %s cannot be mapped at %#llx (%u bytes)\n", name, physical, size);
		return false;
	}
	return true;
}

/* A pin's configuration and level, keeping the bits pinctrl-msm keeps (including the EGPIO
 * ownership bit for pins that report themselves EGPIO-capable: bit 12, present at bit 11). */
static void
pcie_pin(unsigned pin, uint32_t config, int level)
{
	vm_offset_t at = pcie.tlmm.base + 0x1000u * pin;
	uint32_t old = rd(at), value;

	value = (old & ~0x3ffu) | (config & 0x3ffu);
	if (old & (1u << 11)) {
		value |= 1u << 12;
	}
	if (level >= 0) {
		wr(at + 4, level ? 2 : 0);
	}
	wr(at, value);
	if (level >= 0) {
		wr(at + 4, level ? 2 : 0);
	}
}

static bool
wait_reg(vm_offset_t base, uint32_t offset, uint32_t mask, uint32_t want, uint32_t ms)
{
	for (uint32_t i = 0; i <= ms; i++) {
		if ((rd(base + offset) & mask) == want) {
			return true;
		}
		if (i != ms) {
			sleep_ms(1);
		}
	}
	return false;
}

/* One reset pulse through a BCR: bit 0 asserted, a millisecond, released, a millisecond. */
static void
gcc_reset(uint32_t offset)
{
	gcc_wr(offset, gcc_rd(offset) | 1u);
	sleep_ms(1);
	gcc_wr(offset, gcc_rd(offset) & ~1u);
	sleep_ms(1);
}

static uint8_t
crc8_7(const uint8_t *data, unsigned length)
{
	uint8_t crc = 0;

	for (unsigned i = 0; i < length; i++) {
		crc ^= data[i];
		for (unsigned bit = 0; bit < 8; bit++) {
			crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
		}
	}
	return crc;
}

/* ---- supplies ------------------------------------------------------------------------------------- */

static bool
pcie_supplies_on(void)
{
	const struct cmd_db_header *db = (const struct cmd_db_header *)pcie.cmd_db;
	struct hakios_vreg vreg[RAILS];
	struct hakios_vreg_request request;
	bool ok = true;
	unsigned batch = 0, in_batch = 0;

	if (!hakios_cmd_db_valid(db)) {
		tell("wifi: pcie: no command database at %#x\n", pcie.cmd_db);
		return false;
	}
	bzero(vreg, sizeof(vreg));
	for (unsigned i = 0; i < RAILS; i++) {
		unsigned kind = rails[i].arc ? CMD_DB_ARC : CMD_DB_VRM;

		if (!hakios_vreg_find(&vreg[i], db, pcie.cmd_db_size, rails[i].name, kind)) {
			tell("wifi: pcie: supply %s is not in the command database\n", rails[i].name);
			return false;
		}
	}
	bzero(&request, sizeof(request));
	hakios_rpmh_lock();
	for (unsigned i = 0; i < RAILS; i++) {
		bool added;

		if (rails[i].arc) {
			if (rails[i].raw_level) {
				added = hakios_vreg_add(&request, &vreg[i], ARC_LEVEL, rails[i].level, true);
			} else {
				added = hakios_vreg_level(&request, &vreg[i], rails[i].level);
			}
		} else {
			added = hakios_vreg_on(&request, &vreg[i], rails[i].mv, 7, NULL);
		}
		if (!added) {
			ok = false;
			break;
		}
		if (!rails[i].arc && ++in_batch == VREG_BATCH && i + 1 < RAILS) {
			const char *problem = hakios_vreg_send(pcie.rsc, pcie.tcs_offset, &request);

			if (problem != NULL) {
				tell("wifi: pcie: RPMh rails batch %u: %s\n", batch + 1, problem);
				ok = false;
				break;
			}
			batch++;
			in_batch = 0;
		}
	}
	if (ok && request.count != 0) {
		const char *problem = hakios_vreg_send(pcie.rsc, pcie.tcs_offset, &request);

		if (problem != NULL) {
			tell("wifi: pcie: RPMh rails batch %u: %s\n", batch + 1, problem);
			ok = false;
		}
	}
	hakios_rpmh_unlock();
	if (!ok) {
		return false;
	}
	pcie.rails_voted = true;
	tell("wifi: pcie: the radio's %u supplies are asked of RPMh (WLAN 1.8/1.2/0.88 V and RF rails, CX NOM, XO 3)\n", RAILS);
	return true;
}

/* ---- the cold start ------------------------------------------------------------------------------ */

static bool
pcie_phy_load(void)
{
	for (unsigned i = 0; i < sizeof(phy_sequence) / sizeof(phy_sequence[0]); i++) {
		const struct pcie_phy_reg *entry = &phy_sequence[i];

		if (entry->offset == PHY_SW_RESET && !(entry->value & 1)) {
			/* PIPE is handed to the PHY's own output before PCS reset is released */
			gcc_wr(GCC_PIPE_MUX, gcc_rd(GCC_PIPE_MUX) & ~3u);
		}
		phy_wr(entry->offset, entry->value);
		if (entry->delay != 0) {
			sleep_us(entry->delay);
		}
	}
	sleep_ms(1);
	return wait_reg(pcie.phy.base, PHY_STATUS, PHY_STATUS_READY_MASK, 0, 200);
}

static bool
pcie_link_train(void)
{
	uint64_t states = 0;
	bool linked = false;

	/* DWC root port: x1, DLL link enabled, no inherited ASPM or link disable */
	parf_wr(PARF_PM_CTRL, parf_rd(PARF_PM_CTRL) & ~(1u << 5));      /* enable L1 */
	parf_wr(PARF_DEVICE_TYPE, 4);                                    /* RC mode */
	parf_wr(PARF_DBI_BASE, 0);
	parf_wr(PARF_SLV_ADDR_SPACE, PCIE_SLV_ADDR_SPACE);
	parf_wr(PARF_SYS_CTRL, 0x365e);
	parf_wr(PARF_MHI_CLOCK_RESET, parf_rd(PARF_MHI_CLOCK_RESET) | (1u << 4));
	parf_wr(PARF_INT_ALL_MASK, 0);
	parf_wr(PARF_AXI_MSTR_WR_HALT, parf_rd(PARF_AXI_MSTR_WR_HALT) | (1u << 31));
	parf_wr(PARF_CLKREQ_OVERRIDE, 0);
	if (!pcie_checkpoint(10, "PARF setup")) {
		return false;
	}

	/* PHY power: assert SW reset, stop PCS/SERDES, remove the power-down vote */
	phy_wr(PHY_SW_RESET, 1);
	phy_wr(PHY_START, 0);
	phy_wr(PHY_POWER_DOWN, 0);
	sleep_ms(1);
	parf_wr(PARF_PHY_CTRL, parf_rd(PARF_PHY_CTRL) & ~(1u << 0));
	parf_wr(PARF_DBI_BASE, 0);
	parf_wr(PARF_SLV_ADDR_SPACE, PCIE_SLV_ADDR_SPACE);
	if (!pcie_checkpoint(11, "PHY reset and power-down")) {
		return false;
	}

	/* The PHY sequence from the DT (starts with power-down 0x3, releases reset and start) */
	if (!pcie_phy_load()) {
		tell("wifi: pcie: the PHY did not become ready (status %#x)\n", phy_rd(PHY_STATUS));
		return false;
	}
	if (!pcie_checkpoint(12, "PHY table loaded and ready")) {
		return false;
	}

	/* SID table: BDF 0x0100 -> SID 1 (hardware adds smmu-sid-base 0x1c00) */
	for (unsigned i = 0; i < PARF_BDF_TO_SID_ENTRIES; i++) {
		parf_wr(PARF_BDF_TO_SID_N + 4 * i, 0);
	}
	{
		const uint8_t bdf_be[2] = { (uint8_t)(PCIE_EP_BDF >> 8), (uint8_t)PCIE_EP_BDF };
		uint8_t hash = crc8_7(bdf_be, 2);
		uint32_t value = (PCIE_EP_BDF << 16) | (1u << 8);

		parf_wr(PARF_BDF_TO_SID_N + 4 * hash, value);
	}
	parf_wr(PARF_BDF_TO_SID_CFG, parf_rd(PARF_BDF_TO_SID_CFG) & ~1u);
	if (!pcie_checkpoint(13, "BDF to SID table")) {
		return false;
	}

	/* DWC root port configuration (pci-msm's config_controller + Shen's QMP notes) */
	dbi_wr(DBI_GEN3_MISC, dbi_rd(DBI_GEN3_MISC) | 1u);              /* RO write enable */
	dbi_wr(DBI_PORT_LINK_CONTROL, (dbi_rd(DBI_PORT_LINK_CONTROL) & ~((0x3fu << 16) | (1u << 7))) | (1u << 16) | (1u << 5));
	dbi_wr(DBI_ACK_F_ASPM, (dbi_rd(DBI_ACK_F_ASPM) & ~0x1f00u) | 0x100);
	dbi_wr(DBI_AUX_CLK_FREQ, PCIE_AUX_MHZ);

	{
		uint32_t max_speed = dbi_rd(DBI_LINK_CAP) & 0x0fu;

		for (uint32_t speed = 3; speed <= max_speed && speed <= 4; speed++) {
			dbi_wr(DBI_GEN3_RELATED, (dbi_rd(DBI_GEN3_RELATED) & ~(((3u << 24) | 1u))) | ((speed - 3) << 24));
			dbi_wr(DBI_GEN3_EQ_CONTROL, dbi_rd(DBI_GEN3_EQ_CONTROL) & ~0x00ffff00u);
			dbi_wr(DBI_GEN3_EQ_FB_MODE, dbi_rd(DBI_GEN3_EQ_FB_MODE) & ~31u);
		}
		if (max_speed >= 3) {
			dbi_wr(DBI_GEN3_PRESET, 0x55555555);
		}
		if (max_speed >= 4) {
			dbi_wr(DBI_GEN4_PRESET, 0x55555555);
		}
	}
	dbi_wr(DBI_GEN3_MISC, dbi_rd(DBI_GEN3_MISC) & ~1u);

	parf_wr(PARF_LANE_SKEW, parf_rd(PARF_LANE_SKEW) | (1u << 8));
	dbi_wr(0x714, dbi_rd(0x714) | (1u << 5));
	dbi_wr(DBI_MAX_READ_REQ, (dbi_rd(DBI_MAX_READ_REQ) & ~0x7000u) | 0x2000);       /* 512-byte */
	dbi_wr(DBI_LINK_CONTROL, dbi_rd(DBI_LINK_CONTROL) & ~0x13u);                    /* no ASPM, no link disable */
	dbi_wr(DBI_DEVICE_CONTROL, 0x10100);
	{
		uint16_t command = 6;                                   /* RC's own command: memory + master */
		vm_offset_t at = pcie.dbi.base + 4;

		__asm__ volatile ("strh %w0, [%1]" : : "r" (command), "r" (at) : "memory");
		__asm__ volatile ("dsb sy" ::: "memory");
	}
	dbi_wr(DBI_LINK_CONTROL2, (dbi_rd(DBI_LINK_CONTROL2) & ~0x0fu) | PCIE_TARGET_SPEED);
	if (!pcie_checkpoint(14, "DBI configuration")) {
		return false;
	}

	/* PERST# released; wait 100 ms of stable power/refclk before it, as the CEM requires */
	parf_wr(PARF_LTSSM, parf_rd(PARF_LTSSM) & ~(1u << 8));
	pcie_pin(PIN_PERST, 1u | CFG_OUTPUT, 0);
	sleep_ms(100);
	pcie_pin(PIN_PERST, 1u | CFG_OUTPUT, 1);
	sleep_us(1200);
	parf_wr(PARF_LTSSM, parf_rd(PARF_LTSSM) | (1u << 8));
	if (!(parf_rd(PARF_LTSSM) & (1u << 8))) {
		tell("wifi: pcie: LTSSM enable was not retained (%#x)\n", parf_rd(PARF_LTSSM));
		return false;
	}
	if (!pcie_checkpoint(15, "PERST released and LTSSM enabled")) {
		return false;
	}

	for (uint32_t ms = 0; ms < 1000; ms++) {
		uint32_t elbi = dbi_rd(0xf28), link = dbi_rd(DBI_LINK_CONTROL);

		states |= 1ull << ((elbi >> 12) & 63);
		if ((elbi & ELBI_XMLH_LINK_UP) && (link & DBI_LINK_UP)) {
			linked = true;
			pcie.link_status = link;
			break;
		}
		sleep_ms(2);
	}
	if (!linked) {
		tell("wifi: pcie: link training failed: ELBI %#x link %#x PHY %#x LTSSM %#x/%#x clock %#x/%#x collapse %#x mux %#x states %#llx\n",
		    dbi_rd(0xf28), dbi_rd(DBI_LINK_CONTROL), phy_rd(PHY_STATUS), parf_rd(PARF_LTSSM), parf_rd(0x1b4),
		    gcc_rd(GCC_PHY_RCHNG_RCG), gcc_rd(GCC_PHY_RCHNG_RCG + 8), gcc_rd(GCC_COLLAPSE_VOTE & ~3u),
		    gcc_rd(GCC_PIPE_MUX), states);
		return false;
	}
	if (!pcie_checkpoint(16, "link up")) {
		return false;
	}
	say("wifi: pcie: link up: ELBI %#x link %#x, Gen%u x%u, PHY %#x, after %u ms\n", dbi_rd(0xf28),
	    dbi_rd(DBI_LINK_CONTROL), (dbi_rd(DBI_LINK_CONTROL) >> DBI_LINK_SPEED_SHIFT) & 0xf,
	    ((dbi_rd(0x72c) >> 4) & 0x3f) + 1, phy_rd(PHY_STATUS), 100);
	return true;
}

static bool
pcie_atu_config(void)
{
	uint32_t value;

	/* Type 1 memory aperture on the RC */
	dbi_wr(DBI_TYPE1_APERTURE, 0x63f06020);

	/* Region 0: host config aperture 0x60100000 -> BDF 1:0.0, CFG0 */
	wr(pcie.iatu.base + IATU_CTRL1, IATU_TYPE_CFG0);
	wr(pcie.iatu.base + IATU_CTRL2, 0);
	wr(pcie.iatu.base + IATU_LBAR, (uint32_t)PCIE_CONF_PHYS);
	wr(pcie.iatu.base + IATU_UBAR, 0);
	wr(pcie.iatu.base + IATU_LAR, (uint32_t)(PCIE_CONF_PHYS + PCIE_CONF_SIZE - 1));
	wr(pcie.iatu.base + IATU_LTAR, PCIE_EP_BDF << 16);
	wr(pcie.iatu.base + IATU_UTAR, 0);
	wr(pcie.iatu.base + IATU_CTRL2, IATU_ENABLE);
	if (!wait_reg(pcie.iatu.base, IATU_CTRL2, IATU_ENABLE, IATU_ENABLE, 20)) {
		tell("wifi: pcie: iATU config region did not enable\n");
		return false;
	}

	if (!pcie_checkpoint(17, "iATU region0 CFG0 enabled")) {
		return false;
	}

	value = cfg_rd32(0x00);
	if (value != 0x110317cb) {
		tell("wifi: pcie: endpoint identity is %#x, expected 0x110317cb (17cb:1103)\n", value);
		return false;
	}
	if (cfg_rd32(0x2c) != PCIE_EP_SUBSYS) {
		tell("wifi: pcie: endpoint subsystem is %#x, expected %#x\n", cfg_rd32(0x2c), PCIE_EP_SUBSYS);
		return false;
	}

	/* Memory space on, bus mastering off until the SMMU and MSI page are ready */
	cfg_wr16(0x04, 0x0002);
	/* BAR0: 64-bit memory, 2 MiB, non-prefetchable, at 0x60400000; BAR1 is its upper half */
	cfg_wr32(0x10, (uint32_t)PCIE_BAR_HOST_BASE | 0x4);
	cfg_wr32(0x14, (uint32_t)(PCIE_BAR_HOST_BASE >> 32));
	if (!pcie_checkpoint(18, "endpoint identity checked and BAR0 assigned")) {
		return false;
	}

	/* Region 1: the memory window 0x60300000..0x63ffffff (identity), covering BAR0 at 0x60400000 */
	{
		uint32_t region = IATU_REGION(1);

		wr(pcie.iatu.base + region + IATU_CTRL1, IATU_TYPE_MEM);
		wr(pcie.iatu.base + region + IATU_CTRL2, 0);
		wr(pcie.iatu.base + region + IATU_LBAR, (uint32_t)PCIE_MEM_WINDOW);
		wr(pcie.iatu.base + region + IATU_UBAR, (uint32_t)(PCIE_MEM_WINDOW >> 32));
		wr(pcie.iatu.base + region + IATU_LAR, (uint32_t)(PCIE_MEM_WINDOW + PCIE_MEM_WINDOW_SIZE - 1));
		wr(pcie.iatu.base + region + IATU_LTAR, (uint32_t)PCIE_MEM_WINDOW);
		wr(pcie.iatu.base + region + IATU_UTAR, (uint32_t)(PCIE_MEM_WINDOW >> 32));
		wr(pcie.iatu.base + region + IATU_CTRL2, IATU_ENABLE);
		if (!wait_reg(pcie.iatu.base, region + IATU_CTRL2, IATU_ENABLE, IATU_ENABLE, 20)) {
			tell("wifi: pcie: iATU memory region did not enable\n");
			return false;
		}
	}
	if (!pcie_checkpoint(19, "iATU region1 memory enabled")) {
		return false;
	}

	/* Walk the capability list: PCIe capability and MSI capability */
	pcie.pcie_cap = pcie.msi_cap = 0;
	{
		uint32_t cap = cfg_rd32(0x34) & 0xff;
		uint64_t seen = 0;

		for (unsigned n = 0; cap != 0 && n < 48; n++) {
			uint32_t header;

			if (cap < 0x40 || cap > 0xfc || (cap & 3) || (seen & (1ull << (cap / 4)))) {
				tell("wifi: pcie: bad capability pointer %#x\n", cap);
				return false;
			}
			seen |= 1ull << (cap / 4);
			header = cfg_rd32(cap);
			if ((header & 0xff) == 0x10) {
				pcie.pcie_cap = (uint16_t)cap;
			}
			if ((header & 0xff) == 0x05) {
				pcie.msi_cap = (uint16_t)cap;
			}
			cap = (header >> 8) & 0xff;
		}
		if (cap != 0 || pcie.pcie_cap == 0 || pcie.msi_cap == 0) {
			tell("wifi: pcie: capability walk ended at %#x (PCIe %#x, MSI %#x)\n", cap, pcie.pcie_cap, pcie.msi_cap);
			return false;
		}
	}
	if (!pcie_checkpoint(20, "capability walk")) {
		return false;
	}
	if (!map_block(&pcie.bar, PCIE_BAR_HOST_BASE, (uint32_t)PCIE_BAR_SIZE, "BAR0")) {
		return false;
	}
	if (!pcie_checkpoint(21, "BAR0 mapped")) {
		return false;
	}
	say("wifi: pcie: endpoint 17cb:1103 at BDF 01:00.0, BAR0 at %#llx (%u MiB), MSI cap %#x at %#x, PCIe cap %#x\n",
	    PCIE_BAR_HOST_BASE, (unsigned)(PCIE_BAR_SIZE >> 20), pcie.msi_cap, pcie.msi_cap, pcie.pcie_cap);
	say("wifi: pcie: TCSR_SOC_HW_VERSION %#x (major %u, minor %#x), link status %#x\n", dbi_rd(0x224),
	    (dbi_rd(0x224) >> 8) & 0xf, dbi_rd(0x224) & 0xff, dbi_rd(DBI_LINK_CONTROL));
	return true;
}

bool
hakios_wifi_pcie_up(void)
{
	const struct hakios_board *board = hakios_board();
	uint32_t pin_cfg;

	if (pcie.up) {
		return true;
	}
	bzero(&pcie, sizeof(pcie));
	PE_parse_boot_argn("wifi_pcie_stop", &pcie.stop_at, sizeof(pcie.stop_at));
	if (board == NULL || board->clocks.gcc == 0 || board->pins.tlmm == 0 || board->rpmh.cmd_db == 0 ||
	    board->rpmh.rsc == 0) {
		tell("wifi: pcie: the SoC file does not give GCC, TLMM and RPMh\n");
		return false;
	}
	if (!map_block(&pcie.gcc, board->clocks.gcc, 0x0a0000, "GCC") ||
	    !map_block(&pcie.tlmm, board->pins.tlmm, 0x100000, "TLMM")) {
		return false;
	}
	pcie.rsc = ml_io_map(board->rpmh.rsc, 0x10000);
	pcie.tcs_offset = board->rpmh.tcs_offset;
	pcie.cmd_db_size = board->rpmh.cmd_db_size;
	pcie.cmd_db = ml_io_map_wcomb(board->rpmh.cmd_db, pcie.cmd_db_size);
	if (pcie.rsc == 0 || pcie.cmd_db == 0) {
		tell("wifi: pcie: RPMh sequencer or command database cannot be mapped\n");
		return false;
	}

	tell("wifi: pcie: cold start of PCIe 0 for the WCN6855 (PERST 94, CLKREQ 95, WAKE 96, WLAN_EN 64)\n");

	/* Initial pins and the endpoint held in reset (dt: pcie0_perst_default, _clkreq_default, _wake_default) */
	pcie_pin(PIN_PERST, 1u | CFG_OUTPUT, 0);                /* pull-down, output low */
	pcie_pin(PIN_CLKREQ, 3u | (1u << 2), -1);               /* pull-up, function 1 (pcie0_clkreqn), input */
	pcie_pin(PIN_WAKE, 3u, -1);                             /* pull-up, GPIO input */
	pcie_pin(PIN_WLAN_EN, 1u | CFG_OUTPUT, 0);              /* pull-down, output low (dt: wlan_en_sleep) */
	sleep_ms(150);
	if (!pcie_checkpoint(1, "initial pins")) {
		return false;
	}

	/* Supplies first; the PMU wants the rails settled before WLAN_EN */
	if (!pcie_supplies_on()) {
		tell("wifi: pcie: the supplies did not come up\n");
		return false;
	}
	sleep_ms(20);
	/* QCA6490 PMU: BT_EN is low (BT is not running), wait 100 ms before raising WLAN_EN */
	if (!(rd(pcie.tlmm.base + 0x1000u * PIN_BT_EN + 4) & 1)) {
		sleep_ms(100);
	}
	pcie_pin(PIN_WLAN_EN, 3u | (7u << 6) | CFG_OUTPUT, 1);  /* pull-up, 16 mA, output high */
	sleep_us(1000);
	if (!pcie_checkpoint(2, "supplies and WLAN_EN")) {
		return false;
	}

	/* Park PIPE on the real TCXO parent and drop the inherited collapse vote and GDSC */
	gcc_wr(GCC_VOTE_AXD, gcc_rd(GCC_VOTE_AXD) & ~(1u << 4));
	gcc_wr(GCC_PIPE_MUX, (gcc_rd(GCC_PIPE_MUX) & ~3u) | 2u);
	gcc_wr(GCC_COLLAPSE_VOTE, gcc_rd(GCC_COLLAPSE_VOTE) & ~1u);
	gcc_wr(GCC_GDSC, gcc_rd(GCC_GDSC) & ~1u);
	if (!wait_reg(pcie.gcc.base, GCC_GDSC, 1u << 31, 1u << 31, 100)) {
		tell("wifi: pcie: GDSC did not turn on (%#x)\n", gcc_rd(GCC_GDSC));
		return false;
	}
	if (!pcie_checkpoint(3, "GDSC on")) {
		return false;
	}

	/* Aux clock (19.2 MHz from the crystal) and PHY rate-change/refgen (100 MHz from GPLL0) */
	gcc_wr(GCC_AUX_RCG + 4, 1u);
	gcc_wr(GCC_AUX_RCG, gcc_rd(GCC_AUX_RCG) | 1u);
	if (!wait_reg(pcie.gcc.base, GCC_AUX_RCG, 1u, 0, 20)) {
		tell("wifi: pcie: aux RCG update timed out\n");
		return false;
	}
	if (!pcie_checkpoint(4, "aux RCG")) {
		return false;
	}
	gcc_wr(GCC_GPLL0_VOTE, gcc_rd(GCC_GPLL0_VOTE) | 1u);    /* GPLL0_OUT_MAIN vote */
	if (!wait_reg(pcie.gcc.base, GCC_GPLL0_MODE, GCC_GPLL0_LOCK, GCC_GPLL0_LOCK, 100)) {
		tell("wifi: pcie: GPLL0 did not lock (mode %#x, vote %#x, user_ctl %#x)\n", gcc_rd(GCC_GPLL0_MODE),
		    gcc_rd(GCC_GPLL0_VOTE), gcc_rd(0x0c));
		return false;
	}
	if (!pcie_checkpoint(5, "GPLL0 locked")) {
		return false;
	}
	gcc_wr(GCC_PHY_RCHNG_RCG + 4, (1u << 8) | 11u);         /* GPLL0 / 6 = 100 MHz */
	gcc_wr(GCC_PHY_RCHNG_RCG, gcc_rd(GCC_PHY_RCHNG_RCG) | 1u);
	if (!wait_reg(pcie.gcc.base, GCC_PHY_RCHNG_RCG, 1u, 0, 20)) {
		tell("wifi: pcie: PHY rate-change RCG update timed out\n");
		return false;
	}
	if (!pcie_checkpoint(6, "PHY rate-change RCG")) {
		return false;
	}

	/* PIPE branch runs from the TCXO while the PHY is still off */
	gcc_wr(GCC_VOTE_AXD, gcc_rd(GCC_VOTE_AXD) | 0x3fu);
	/* NoC aggregates, TBU, DDR SS TBU and PHY rate-change branches */
	gcc_wr(GCC_VOTE_AHB, gcc_rd(GCC_VOTE_AHB) | (1u << 11) | (1u << 12) | (1u << 18) | (1u << 19) | (1u << 22));
	gcc_wr(GCC_CLKREF, gcc_rd(GCC_CLKREF) | GCC_CLKREF_EN);
	{
		static const uint32_t branches[] = {
			GCC_CBCR_SLV_Q2A, GCC_CBCR_SLV_AXI, GCC_CBCR_MSTR_AXI,
			GCC_CBCR_CFG_AHB, GCC_CBCR_AUX, GCC_CBCR_PIPE, GCC_CBCR_PHY_RCHNG,
		};

		for (unsigned i = 0; i < sizeof(branches) / sizeof(branches[0]); i++) {
			if (!wait_reg(pcie.gcc.base, branches[i], 1u << 31, 0, 100)) {
				tell("wifi: pcie: clock branch %#x stays halted (%#x)\n", branches[i], gcc_rd(branches[i]));
				return false;
			}
		}
	}
	if (!pcie_checkpoint(7, "branch votes and clkref")) {
		return false;
	}
	gcc_reset(GCC_CORE_RESET);
	gcc_reset(GCC_PHY_RESET);
	if (!pcie_checkpoint(8, "core and PHY resets")) {
		return false;
	}

	if (!map_block(&pcie.parf, PCIE_PARF_PHYS, PCIE_PARF_SIZE, "PARF") ||
	    !map_block(&pcie.phy, PCIE_PHY_PHYS, PCIE_PHY_SIZE, "QMP PHY") ||
	    !map_block(&pcie.dbi, PCIE_DBI_PHYS, PCIE_DBI_SIZE, "DBI/ELBI") ||
	    !map_block(&pcie.iatu, PCIE_IATU_PHYS, PCIE_IATU_SIZE, "iATU") ||
	    !map_block(&pcie.cfg, PCIE_CONF_PHYS, PCIE_CONF_SIZE, "config")) {
		return false;
	}
	parf_wr(PARF_LTSSM, parf_rd(PARF_LTSSM) & ~(1u << 8));
	if (!pcie_checkpoint(9, "PARF, PHY, DBI, iATU and config mapped")) {
		return false;
	}

	if (!pcie_link_train()) {
		return false;
	}

	/* After the link is negotiated at Gen1/Gen2 the rate-change clock goes back to 19.2 MHz (qcom,bw-scale) */
	{
		uint32_t speed = (dbi_rd(DBI_LINK_CONTROL) >> DBI_LINK_SPEED_SHIFT) & 0xf;

		if (speed == 1 || speed == 2) {
			gcc_wr(GCC_PHY_RCHNG_RCG + 4, 1u);
			gcc_wr(GCC_PHY_RCHNG_RCG, gcc_rd(GCC_PHY_RCHNG_RCG) | 1u);
			if (!wait_reg(pcie.gcc.base, GCC_PHY_RCHNG_RCG, 1u, 0, 20)) {
				tell("wifi: pcie: rate-change clock update timed out\n");
				return false;
			}
		}
	}

	if (!pcie_atu_config()) {
		return false;
	}

	/* Clear any stale interrupt status on the RC; the endpoint's MSI is enabled by the driver */
	parf_wr(PARF_INT_ALL_CLEAR, 0xffffffffu);
	if (!pcie_checkpoint(22, "PCIe up")) {
		return false;
	}
	pcie.up = true;
	if (!pcie_checkpoint(23, "PCIe up, endpoint linked and BAR mapped")) {
		return false;
	}
	tell("wifi: pcie: PCIe 0 is up: endpoint QCA6490 (17cb:1103), BAR0 at %#llx, bus mastering off until the driver asks\n",
	    PCIE_BAR_HOST_BASE);
	return true;
}

void
hakios_wifi_pcie_down(void)
{
	if (!pcie.up) {
		return;
	}
	if (!pcie_checkpoint(24, "down: start")) {
		return;
	}
	say("wifi: pcie: taking PCIe 0 down\n");
	/* The endpoint into reset first, as msm_pcie_disable() does: once the link is down the config
	 * aperture no longer answers and a config access would fault the bus. */
	if (pcie.tlmm.base != 0) {
		pcie_pin(PIN_PERST, 1u | CFG_OUTPUT, 0);
	}
	if (!pcie_checkpoint(25, "down: endpoint held in reset (PERST low)")) {
		return;
	}
	/* PHY powered down (dt: qcom,phy-power-down-offset 0x240), its PARF power-down bit set */
	if (pcie.phy.base != 0) {
		phy_wr(PHY_POWER_DOWN, 0);
	}
	if (pcie.parf.base != 0) {
		parf_wr(PARF_PHY_CTRL, parf_rd(PARF_PHY_CTRL) | 1u);
		parf_wr(PARF_INT_ALL_MASK, 0);
		parf_wr(PARF_LTSSM, parf_rd(PARF_LTSSM) & ~(1u << 8));
	}
	if (!pcie_checkpoint(26, "down: PHY powered down, LTSSM disabled")) {
		return;
	}
	if (pcie.tlmm.base != 0) {
		pcie_pin(PIN_WLAN_EN, 1u | CFG_OUTPUT, 0);
	}
	if (!pcie_checkpoint(27, "down: WLAN_EN low")) {
		return;
	}
	pcie.up = false;
	if (!pcie_checkpoint(28, "down: done")) {
		return;
	}
}

/* On the way back to the loader after a panic: no sleeping, no locks, no register that may be
 * behind a clock that is gone. Only the endpoint's reset pin and the mapped PARF interrupt mask. */
void
hakios_wifi_pcie_quiesce(void)
{
	if (!pcie.up) {
		return;
	}
	if (pcie.parf.base != 0) {
		wr(pcie.parf.base + PARF_INT_ALL_MASK, 0);
	}
	if (pcie.tlmm.base != 0) {
		wr(pcie.tlmm.base + 0x1000u * PIN_PERST + 4, 0);
	}
}

bool
hakios_wifi_pcie_window(uint64_t *physical, uint64_t *size)
{
	if (hakios_board() == NULL || hakios_board()->wifi.radio_model != 1) {
		return false;
	}
	*physical = PCIE_BAR_HOST_BASE;
	*size = PCIE_BAR_SIZE;
	return true;
}

bool
hakios_wifi_pcie_window_mapped(void)
{
	return pcie.up && pcie.bar.base != 0;
}

vm_offset_t
hakios_wifi_pcie_bar(void)
{
	return pcie.bar.base;
}

bool
hakios_wifi_pcie_cfg_read(uint32_t offset, unsigned width, uint32_t *value)
{
	if (!pcie.up || pcie.cfg.base == 0 || value == NULL || (width != 1 && width != 2 && width != 4) ||
	    offset > PCIE_CONF_SIZE - width || (offset & (width - 1))) {
		return false;
	}
	vm_offset_t at = pcie.cfg.base + offset;

	if (width == 1) {
		*value = *(volatile uint8_t *)at;
	} else if (width == 2) {
		*value = *(volatile uint16_t *)at;
	} else {
		*value = rd(at);
	}
	__asm__ volatile ("dmb oshld" ::: "memory");
	return true;
}

bool
hakios_wifi_pcie_cfg_write(uint32_t offset, unsigned width, uint32_t value)
{
	if (!pcie.up || pcie.cfg.base == 0 || (width != 1 && width != 2 && width != 4) ||
	    offset > PCIE_CONF_SIZE - width || (offset & (width - 1))) {
		return false;
	}
	/* below 0x40 only the command register's memory/master bits may be written (pci_enable_device / pci_set_master) */
	if (offset < 0x40 && !(offset == 0x04 && width == 2 && (value & ~7u) == 0)) {
		return false;
	}
	vm_offset_t at = pcie.cfg.base + offset;

	if (width == 1) {
		*(volatile uint8_t *)at = (uint8_t)value;
	} else if (width == 2) {
		*(volatile uint16_t *)at = (uint16_t)value;
	} else {
		wr(at, value);
	}
	__asm__ volatile ("dsb sy" ::: "memory");
	return true;
}

uint16_t
hakios_wifi_pcie_msi_cap(void)
{
	return pcie.msi_cap;
}

uint16_t
hakios_wifi_pcie_cap(void)
{
	return pcie.pcie_cap;
}
