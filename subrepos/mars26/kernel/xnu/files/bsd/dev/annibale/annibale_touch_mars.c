/*
 * The touch screen of the Xiaomi 11 Pro (mars, SM8350): an STMicroelectronics FTS
 * ("FingerTipS", FTM5/FTMI, chip id 0x36 0x39) on QUPv3_1 SE3 ("qup11", spi@a8c000),
 * as a source of touches for /dev/annibale-touch (sys/annibale_input.h). Enabled with
 * boot-arg touchscreen=1 (or 2).
 *
 * There is no pin, clock, regulator or SPI framework in this kernel, so the driver does
 * all of it itself, in the order the vendor's Linux driver (drivers/input/touchscreen/
 * fts_spi) does:
 *   power    the chip's 1.8 V rail (vdd) is PM8350C L2 ("ldoc2"), switched through RPMh;
 *            the analog supply is behind TLMM GPIO 132 (active high); reset is GPIO 22
 *            (active low), interrupt is GPIO 23 (low while the FIFO has events)
 *   clocks   QUPv3_1's core/AHB clocks and SE3's branch by vote in GCC, the SE3 RCG set
 *            to the 19.2 MHz crystal, and the SE's master clock divider (7 MHz bus)
 *   pins     GPIO 48..51 to the "qup11" function (or, if the serial engine cannot be
 *            used, driven by hand in every role assignment until the chip answers)
 *   SPI      the serial engine ("GENI") in FIFO mode, polled; CS asserted and deasserted
 *            with the engine's own CS commands around every frame
 *   chip     reset, wait for the firmware's CONTROLLER_READY event (0x03) in the FIFO,
 *            check chip id/firmware version, set the scan mode to active (0xA0 00 01),
 *            then read the 8-byte events of the FIFO (0x87) whenever the IRQ line is low
 *
 * No interrupt is used: a thread looks at the interrupt line 125 times a second when
 * idle and 500 times a second while a finger is down (boot-arg touch_poll_us=N changes
 * the idle/active periods), plus the edge TLMM latches for the line. With touch_lat=1
 * a line is printed for every FIFO read.
 *
 * Register layouts: Linux drivers/spi/spi-geni-qcom.c, drivers/soc/qcom/{qcom-geni-se,
 * rpmh-rsc,cmd-db}.c, drivers/clk/qcom/gcc-lahaina.c, drivers/pinctrl/qcom/
 * pinctrl-lahaina.c, drivers/input/touchscreen/fts_spi/fts.c and its fts_lib, and the
 * phone's own device tree.
 */
#include <kern/clock.h>
#include <kern/sched_prim.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <sys/annibale_input.h>
#include <sys/systm.h>

extern void annibale_tl(const char *format, ...) __printflike(1, 2);
extern void loader_log_putc(char c);
extern vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t phys_addr, vm_size_t size);
extern kern_return_t thread_terminate(thread_t thread);

/*
 * Every line goes to the loader's log directly as well: without -v the kernel's own
 * messages reach that log only at the end of a run, and "xl log" during a run is to
 * show a touch when it happens.
 */
static int say(const char *format, ...) __printflike(1, 2);

static int
say(const char *format, ...)
{
	char line[400];
	va_list list;

	va_start(list, format);
	vsnprintf(line, sizeof(line), format, list);
	va_end(list);
	for (const char *c = line; *c != 0; c++) {
		loader_log_putc(*c);
	}
	return printf("%s", line);
}
#define printf say

static inline uint32_t
rd(vm_offset_t address)
{
	uint32_t value = *(volatile uint32_t *)address;

	__asm__ volatile("dsb sy" ::: "memory");
	return value;
}

static inline void
wr(vm_offset_t address, uint32_t value)
{
	__asm__ volatile("dsb sy" ::: "memory");
	*(volatile uint32_t *)address = value;
	__asm__ volatile("dsb sy" ::: "memory");
}

static inline void
sleep_us(uint32_t us)
{
	delay_for_interval(us, NSEC_PER_USEC);
}

static inline void
sleep_ms(uint32_t ms)
{
	delay_for_interval(ms, NSEC_PER_MSEC);
}

static vm_offset_t tlmm, gcc, se, wrap, cmd_db, rsc;

/* ---- pins (TLMM) ----------------------------------------------------------------------------- */

/*
 * dt: pinctrl@f000000 (qcom,lahaina-pinctrl), reg <0xf000000 0x1000000>, with the GPIO block at
 * +0x100000 (pinctrl-lahaina.c REG_BASE); GPIO_CFG has pull [1:0], function [5:2], drive [8:6]
 * (2 mA steps from 2 mA), output enable [9]; GPIO_IO has input [0] and output [1].
 */
#define TLMM_PHYS               0x0f100000UL
#define TLMM_SIZE               0x00200000UL
#define GPIO_CFG(n)             (tlmm + 0x1000UL * (n))
#define GPIO_IO(n)              (tlmm + 0x1000UL * (n) + 4)
#define GPIO_INTR_CFG(n)        (tlmm + 0x1000UL * (n) + 8)
#define GPIO_INTR_STATUS(n)     (tlmm + 0x1000UL * (n) + 0xc)
#define PULL_NONE               0
#define PULL_UP                 3

/* the phone's pins, from its device tree (spi@a8c000 pinctrl-0, fts@0) */
#define SPI_PINS                48, 49, 50, 51   /* function "qup11" (index 1 on all four) */
#define PIN_IRQ                 23u             /* low = the chip has events in its FIFO */
#define PIN_RESET               22u             /* low = in reset */
#define PIN_AVDD                132u            /* high = analog supply on (touch_avddsource_vreg) */
#define PIN_CS                  51u             /* chip select, driven as GPIO around GENI transfers */
#define PIN_FUNCTION_SPI        1               /* qup11: the first non-GPIO function of GPIO 48..50 */

static void
gpio_configure(unsigned pin, unsigned function, unsigned pull, unsigned ma, bool output)
{
	uint32_t drive = ma < 2 ? 0u : (ma / 2u - 1u);

	if (drive > 7u) {
		drive = 7u;
	}
	wr(GPIO_CFG(pin), pull | function << 2 | drive << 6 | (output ? 1u << 9 : 0u));
}

static void
gpio_set(unsigned pin, bool high)
{
	wr(GPIO_IO(pin), high ? 2 : 0);
}

static bool
gpio_get(unsigned pin)
{
	return (rd(GPIO_IO(pin)) & 1) != 0;
}

static void
gpio_output(unsigned pin, bool high, unsigned pull, unsigned ma)
{
	gpio_set(pin, high);            /* the level first, so that the pin never drives the wrong one */
	gpio_configure(pin, 0, pull, ma, true);
}

/* ---- power: PM8350C L2 ("ldoc2") through RPMh, and the analog switch GPIO --------------------- */

/*
 * dt: reserved-memory cmd_db@80860000 (the boot loader's list of what RPMh can switch) and
 * rsc@18200000 (apps_rsc, DRV2 at +0x20000, qcom,tcs-offset 0xd00). Linux drivers/soc/qcom/
 * rpmh-rsc.c: 0x2a0 per TCS, 20 bytes per command, status at 0x18, control at 0x14 (bit 16
 * AMC mode enable, bit 24 trigger), command enable at 0x1c, wait-for-completion at 0x10,
 * msgid/addr/data at 0x30/0x34/0x38; VRM regulator registers are +0 voltage in millivolts,
 * +4 enable, +8 mode (PMIC5 LDO HPM = 7).
 */
#define CMD_DB_PHYS             0x80860000UL
#define CMD_DB_SIZE             0x00020000UL
#define RSC_PHYS                0x18220000UL
#define RSC_SIZE                0x00010000UL
#define TCS_REG(reg)            (rsc + 0xd00 + (reg))
#define TCS_CMD_STRIDE          20u
#define VRM_VOLTAGE             0x0u
#define VRM_ENABLE              0x4u
#define VRM_MODE                0x8u
#define VRM_MODE_LDO_HPM        7u

struct cmd_db_slave {
	uint16_t id, header_offset, data_offset, count, version, reserved[3];
};

struct cmd_db_header {
	uint32_t version;
	uint8_t magic[4];
	struct cmd_db_slave slave[8];
	uint32_t checksum, reserved;
	uint8_t data[];
};

struct cmd_db_entry {
	char id[8];
	uint32_t priority[2], address;
	uint16_t length, offset;
};

static uint32_t
rpmh_address(const char *name)
{
	const struct cmd_db_header *db = (const struct cmd_db_header *)cmd_db;
	char id[8] = { 0 };

	if (db == NULL || db->magic[0] != 0xdb || db->magic[1] != 0x30 || db->magic[2] != 0x03 ||
	    db->magic[3] != 0x0c) {
		return 0;
	}
	strlcpy(id, name, sizeof(id));
	for (unsigned s = 0; s < 8; s++) {
		const struct cmd_db_slave *slave = &db->slave[s];
		const struct cmd_db_entry *entry = (const struct cmd_db_entry *)(const void *)(db->data + slave->header_offset);

		if (slave->id == 0 || slave->count > 512) {
			continue;
		}
		for (unsigned i = 0; i < slave->count; i++) {
			if (memcmp(entry[i].id, id, sizeof(id)) == 0) {
				return entry[i].address;
			}
		}
	}
	return 0;
}

/* Up to three writes through active command slot 0, and the wait until RPMh has done them. */
static bool
mars_rpmh_write(const uint32_t *address, const uint32_t *data, unsigned count)
{
	uint32_t irq_enable = rd(TCS_REG(0x00));
	bool done = false;

	for (int i = 0; rd(TCS_REG(0x18)) == 0; i++) {
		if (i > 2000) {
			return false;
		}
		sleep_us(100);
	}
	wr(TCS_REG(0x14), rd(TCS_REG(0x14)) & ~(1u << 24));
	wr(TCS_REG(0x14), rd(TCS_REG(0x14)) & ~(1u << 16));
	wr(TCS_REG(0x08), 1);
	for (unsigned i = 0; i < count; i++) {
		wr(TCS_REG(0x30 + TCS_CMD_STRIDE * i), 0x10108);        /* 4-byte write, with a response */
		wr(TCS_REG(0x34 + TCS_CMD_STRIDE * i), address[i]);
		wr(TCS_REG(0x38 + TCS_CMD_STRIDE * i), data[i]);
	}
	wr(TCS_REG(0x10), (1u << count) - 1u);
	wr(TCS_REG(0x1c), (1u << count) - 1u);
	wr(TCS_REG(0x00), irq_enable | 1u);
	wr(TCS_REG(0x14), 1u << 16);
	wr(TCS_REG(0x14), 1u << 16 | 1u << 24);
	for (int i = 0; i < 2000 && !done; i++) {
		done = (rd(TCS_REG(0x04)) & 1u) != 0;
		if (!done) {
			sleep_us(100);
		}
	}
	wr(TCS_REG(0x14), rd(TCS_REG(0x14)) & ~(1u << 24));
	wr(TCS_REG(0x14), rd(TCS_REG(0x14)) & ~(1u << 16));
	wr(TCS_REG(0x1c), 0);
	wr(TCS_REG(0x10), 0);
	wr(TCS_REG(0x08), 1);
	wr(TCS_REG(0x00), irq_enable);
	return done;
}

static bool
mars_regulator(const char *name, uint32_t mv, bool enable, uint32_t mode)
{
	uint32_t base = rpmh_address(name), address[3], data[3];
	unsigned count = 0, n = 0;

	if (base == 0) {
		printf("fts: RPMh has no regulator \"%s\"\n", name);
		return false;
	}
	address[n] = base + VRM_VOLTAGE;
	data[n++] = mv;
	if (mode != 0) {
		address[n] = base + VRM_MODE;
		data[n++] = mode;
	}
	address[n] = base + VRM_ENABLE;
	data[n++] = enable ? 1u : 0u;
	count = n;
	return mars_rpmh_write(address, data, count);
}

/* ---- clocks (GCC) ----------------------------------------------------------------------------- */

/*
 * dt: clock-controller@100000 (qcom,gcc-lahaina). gcc-lahaina.c: the application processor's
 * votes are at 0x52008 -- bit 18 wraps1 core 2x, 19 wraps1 core, 20 wraps1 m_ahb, 21 wraps1
 * s_ahb, 25 qupv3_wrap1_s3 (the touch SE's branch, halt bit 31 at 0x1839c). Its root clock
 * generator is at 0x183a0 (CMD +0, CFG +4, M +8, N +0xc, D +0x10; source 0 = 19.2 MHz TCXO,
 * divider field 1 = /1, bit 20 = hardware clock control mode); DFS enable is at +0x14.
 */
#define GCC_PHYS                0x00100000UL
#define GCC_SIZE                0x00060000UL
#define GCC_VOTE                (gcc + 0x52008)
#define VOTE_WRAP1_CORE_2X      (1u << 18)
#define VOTE_WRAP1_CORE         (1u << 19)
#define VOTE_WRAP1_M_AHB        (1u << 20)
#define VOTE_WRAP1_S_AHB        (1u << 21)
#define VOTE_WRAP1_S3           (1u << 25)
#define GCC_SE3_HALT            (gcc + 0x1839c)         /* bit 31: the branch clock is off */
#define GCC_SE3_CMD             (gcc + 0x183a0)
#define GCC_SE3_CFG             (gcc + 0x183a4)
#define GCC_SE3_DFS             (gcc + 0x183b4)         /* bit 0: DFS enable */
#define CLOCK_OFF               (1u << 31)
#define XO_HZ                   19200000u

static uint32_t se_source_hz = 100000000u;

static bool
clocks_on(void)
{
	uint32_t before = rd(GCC_VOTE), cfg;

	wr(GCC_VOTE, before | VOTE_WRAP1_CORE_2X | VOTE_WRAP1_CORE | VOTE_WRAP1_M_AHB | VOTE_WRAP1_S_AHB |
	    VOTE_WRAP1_S3);
	/* release the QUPv3_1 wrapper from block reset if the firmware left it asserted */
	if (rd(gcc + 0x18000) & 1u) {
		wr(gcc + 0x18000, rd(gcc + 0x18000) & ~1u);
		sleep_us(10);
	}
	/* the wrapper's AHB bus clocks: enable the local branches too, not only the wrapper's votes */
	wr(gcc + 0x18004, rd(gcc + 0x18004) | 1u);
	wr(gcc + 0x18008, rd(gcc + 0x18008) | 1u);
	if (rd(GCC_SE3_DFS) & 1u) {
		wr(GCC_SE3_DFS, rd(GCC_SE3_DFS) & ~1u);
	}
	/* force the root on while it is configured, as clk_rcg2_enable() does for enable_safe_config */
	wr(GCC_SE3_CMD, rd(GCC_SE3_CMD) | 1u << 1);
	for (int i = 0; i < 1000 && (rd(GCC_SE3_CMD) & CLOCK_OFF); i++) {
		sleep_us(1);
	}
	cfg = rd(GCC_SE3_CFG);
	cfg &= ~(0x1fu | 0x7u << 8 | 0x3u << 12 | 1u << 20);
	cfg |= 0xbu | 1u << 8 | 1u << 20;                       /* GPLL0 main (600 MHz) / 6 = 100 MHz, HW clock control */
	wr(GCC_SE3_CFG, cfg);
	wr(GCC_SE3_CMD, rd(GCC_SE3_CMD) | 1u);
	for (int i = 0; i < 1000; i++) {
		if (!(rd(GCC_SE3_CMD) & 1u)) {
			break;
		}
		sleep_us(1);
	}
	/* keep the root forced on: the board firmware never runs Linux's clock framework */
	for (int i = 0; i < 1000; i++) {
		if (!(rd(GCC_SE3_HALT) & CLOCK_OFF)) {
			printf("fts: SE3 clock on (%u Hz, votes %#x -> %#x, bcr %#x, cfg %#x, cmd %#x, dfs %#x, halt %#x; wrap1 core %#x/%#x ahb %#x/%#x, wrap ver %#x)\n",
			    se_source_hz, before, rd(GCC_VOTE), rd(gcc + 0x18000), rd(GCC_SE3_CFG), rd(GCC_SE3_CMD), rd(GCC_SE3_DFS),
			    rd(GCC_SE3_HALT), rd(gcc + 0x23138), rd(gcc + 0x23140), rd(gcc + 0x18004),
			    rd(gcc + 0x18008), wrap ? rd(wrap + 4) : 0);
			return true;
		}
		sleep_us(100);
	}
	printf("fts: SE3 clock stays halted (votes %#x, cfg %#x, cmd %#x, halt %#x, dfs %#x)\n",
	    rd(GCC_VOTE), rd(GCC_SE3_CFG), rd(GCC_SE3_CMD), rd(GCC_SE3_HALT), rd(GCC_SE3_DFS));
	return false;
}

/* ---- SPI through the serial engine (GENI) ----------------------------------------------------- */

/*
 * dt: spi@a8c000 (SE3 of qupv3_1, reg <0xa8c000 0x4000>). Register offsets and the setup
 * sequence: Linux drivers/soc/qcom/qcom-geni-se.c and drivers/spi/spi-geni-qcom.c.
 */
#define WRAP_PHYS               0x00ac0000UL
#define WRAP_SIZE               0x2000UL
#define SE_PHYS                 0x00a8c000UL
#define SE_SIZE                 0x4000UL
#define GENI_FORCE_DEFAULT      (se + 0x020)
#define GENI_OUTPUT_CTRL        (se + 0x024)
#define GENI_CGC_CTRL           (se + 0x028)
#define GENI_STATUS             (se + 0x040)    /* bit 0: a command is running */
#define GENI_SER_M_CLK_CFG      (se + 0x048)    /* bit 0 enable, [15:4] divider */
#define GENI_IF_DISABLE_RO      (se + 0x064)    /* bit 0: no FIFO interface */
#define GENI_FW_REVISION_RO     (se + 0x068)    /* [15:8] protocol: 1 = SPI */
#define GENI_CLK_SEL            (se + 0x07c)
#define SPI_CPHA                (se + 0x224)
#define SPI_LOOPBACK            (se + 0x22c)
#define SPI_CPOL                (se + 0x230)
#define SPI_DEMUX_OUTPUT_INV    (se + 0x24c)
#define SPI_DEMUX_SEL           (se + 0x250)
#define GENI_BYTE_GRAN          (se + 0x254)
#define GENI_DMA_MODE_EN        (se + 0x258)
#define SPI_TRANS_CFG           (se + 0x25c)
#define GENI_TX_PACKING_CFG0    (se + 0x260)
#define GENI_TX_PACKING_CFG1    (se + 0x264)
#define SPI_WORD_LEN            (se + 0x268)
#define SPI_TX_TRANS_LEN        (se + 0x26c)
#define SPI_RX_TRANS_LEN        (se + 0x270)
#define SPI_DELAY_COUNTERS      (se + 0x278)
#define GENI_RX_PACKING_CFG0    (se + 0x284)
#define GENI_RX_PACKING_CFG1    (se + 0x288)
#define GENI_M_CMD0             (se + 0x600)    /* [31:27] operation */
#define GENI_M_CMD_CTRL         (se + 0x604)    /* bit 2 cancel, bit 1 abort */
#define GENI_M_IRQ_STATUS       (se + 0x610)
#define GENI_M_IRQ_EN           (se + 0x614)
#define GENI_M_IRQ_CLEAR        (se + 0x618)
#define GENI_S_IRQ_CLEAR        (se + 0x648)
#define GENI_TX_FIFO            (se + 0x700)
#define GENI_RX_FIFO            (se + 0x780)
#define GENI_TX_FIFO_STATUS     (se + 0x800)    /* [27:0] words */
#define GENI_RX_FIFO_STATUS     (se + 0x804)    /* bit 31 last, [30:28] bytes of the last word, [24:0] words */
#define GENI_TX_WATERMARK       (se + 0x80c)
#define GENI_RX_WATERMARK       (se + 0x810)
#define GENI_RX_RFR_WATERMARK   (se + 0x814)
#define SE_DMA_TX_IRQ_CLR       (se + 0xc44)
#define SE_DMA_RX_IRQ_CLR       (se + 0xd44)
#define SE_GSI_EVENT_EN         (se + 0xe18)
#define SE_IRQ_EN               (se + 0xe1c)
#define SE_HW_PARAM_0           (se + 0xe24)    /* [21:16] FIFO depth in words */
#define SE_DMA_GENERAL_CFG      (se + 0xe30)

#define M_CMD_DONE              (1u << 0)
#define M_CMD_CANCEL            (1u << 4)
#define M_CMD_ABORT             (1u << 5)
#define M_ERRORS                ((1u << 1) | (1u << 2) | (1u << 3) | (1u << 24) | (1u << 25) | (1u << 28) | (1u << 29))
#define SPI_OPCODE_FULL_DUPLEX  3u
#define SPI_OPCODE_CS_ASSERT    8u
#define SPI_OPCODE_CS_DEASSERT  9u
#define M_OPCODE_SHIFT          27u

static uint32_t fifo_depth, geni_clk_sel = 2;

/* 0 = ready; otherwise why the engine cannot be used */
static const char *
geni_spi_init(uint32_t hz)
{
	uint32_t divider;

	if ((rd(GENI_FW_REVISION_RO) >> 8 & 0xff) != 1) {
		return "the serial engine has no SPI firmware";
	}
	if (rd(GENI_IF_DISABLE_RO) & 1) {
		return "the serial engine's FIFO interface is disabled";
	}
	fifo_depth = rd(SE_HW_PARAM_0) >> 16 & 0x3f;
	if (fifo_depth < 4) {
		return "the serial engine reports no FIFO";
	}
	wr(SE_GSI_EVENT_EN, 0);
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
	wr(GENI_S_IRQ_CLEAR, 0xffffffff);
	wr(SE_DMA_TX_IRQ_CLR, 0xffffffff);
	wr(SE_DMA_RX_IRQ_CLR, 0xffffffff);
	wr(GENI_CGC_CTRL, rd(GENI_CGC_CTRL) | 0x7f);
	wr(SE_DMA_GENERAL_CFG, rd(SE_DMA_GENERAL_CFG) | 0xf);
	wr(GENI_OUTPUT_CTRL, 0x7f);
	wr(GENI_FORCE_DEFAULT, 1);
	wr(GENI_DMA_MODE_EN, rd(GENI_DMA_MODE_EN) & ~1u);
	wr(GENI_RX_WATERMARK, 0);
	wr(GENI_RX_RFR_WATERMARK, fifo_depth - 2);
	wr(GENI_TX_WATERMARK, 0);
	/* the status bits we poll follow these enables; the interrupt itself stays masked at the GIC */
	wr(SE_IRQ_EN, rd(SE_IRQ_EN) | 0xf);
	wr(GENI_M_IRQ_EN, rd(GENI_M_IRQ_EN) | 0x7fc0007f);

	/* mode 0, chip select 0, 8 bits, most significant first, four bytes in a FIFO word */
	wr(SPI_LOOPBACK, 0);
	wr(SPI_DEMUX_SEL, 0);
	wr(SPI_CPHA, 0);
	wr(SPI_CPOL, 0);
	wr(SPI_DEMUX_OUTPUT_INV, 0);
	wr(SPI_TRANS_CFG, rd(SPI_TRANS_CFG) & ~1u);
	wr(SPI_DELAY_COUNTERS, 0);
	wr(GENI_TX_PACKING_CFG0, 0x0007f8fe);
	wr(GENI_TX_PACKING_CFG1, 0x000ffefe);
	wr(GENI_RX_PACKING_CFG0, 0x0007f8fe);
	wr(GENI_RX_PACKING_CFG1, 0x000ffefe);
	wr(GENI_BYTE_GRAN, 0);
	wr(SPI_WORD_LEN, 8 - 4);

	divider = (se_source_hz + hz - 1) / hz;
	wr(GENI_CLK_SEL, geni_clk_sel & 7);
	wr(GENI_SER_M_CLK_CFG, (divider ? divider : 1) << 4 | 1);
	printf("fts: SE3 SPI: fw revision %#x, interface %#x, hw_param0 %#x, FIFO %u words, bus %u Hz (divider %u, clk_sel %u)\n",
	    rd(GENI_FW_REVISION_RO), rd(GENI_IF_DISABLE_RO), rd(SE_HW_PARAM_0), fifo_depth,
	    se_source_hz / (divider ? divider : 1), divider ? divider : 1, geni_clk_sel & 7);
	printf("fts: GENI state after init: status %#x m_cmd0 %#x m_ctrl %#x irq_status %#x irq_en %#x irq_sel %#x dma_mode %#x trans_cfg %#x tx_fifo %#x rx_fifo %#x\n",
	    rd(GENI_STATUS), rd(GENI_M_CMD0), rd(GENI_M_CMD_CTRL), rd(GENI_M_IRQ_STATUS), rd(GENI_M_IRQ_EN),
	    rd(SE_IRQ_EN), rd(GENI_DMA_MODE_EN), rd(SPI_TRANS_CFG), rd(GENI_TX_FIFO_STATUS),
	    rd(GENI_RX_FIFO_STATUS));
	return NULL;
}

static void
geni_recover(void)
{
	wr(GENI_M_CMD_CTRL, 1u << 2);
	for (int i = 0; i < 2000 && !(rd(GENI_M_IRQ_STATUS) & M_CMD_CANCEL); i++) {
		sleep_us(100);
	}
	if (!(rd(GENI_M_IRQ_STATUS) & M_CMD_CANCEL)) {
		wr(GENI_M_CMD_CTRL, 1u << 1);
		for (int i = 0; i < 2000 && !(rd(GENI_M_IRQ_STATUS) & M_CMD_ABORT); i++) {
			sleep_us(100);
		}
	}
	for (int i = 0; i < 64 && (rd(GENI_RX_FIFO_STATUS) & 0x01ffffff); i++) {
		(void)rd(GENI_RX_FIFO);
	}
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
}

static void
geni_drain(uint8_t *rx, uint32_t length, uint32_t *received)
{
	uint32_t status = rd(GENI_RX_FIFO_STATUS), words = status & 0x01ffffff, bytes = words * 4;

	if (status & 0x80000000u) {
		uint32_t valid = status >> 28 & 7;

		if (valid && valid < 4) {
			bytes -= 4 - valid;
		}
	}
	for (uint32_t i = 0; i < words; i++) {
		uint32_t word = rd(GENI_RX_FIFO);

		for (int j = 0; j < 4 && bytes; j++, bytes--) {
			if (*received < length) {
				if (rx) {
					rx[*received] = (uint8_t)(word >> (8 * j));
				}
				(*received)++;
			}
		}
	}
}

/* One transfer with the chip selected throughout: `length` bytes out (zeros without tx) and as many in. */
static bool
geni_transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
	static unsigned complaints;
	uint32_t sent = 0, received = 0, status = 0;
	uint64_t deadline;
	bool ok = false;

	gpio_set(PIN_CS, false);
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
	wr(SPI_TX_TRANS_LEN, length);
	wr(SPI_RX_TRANS_LEN, length);
	wr(GENI_M_CMD0, SPI_OPCODE_FULL_DUPLEX << M_OPCODE_SHIFT | 1u << 2);  /* FRAGMENTATION */
	clock_interval_to_deadline(200, NSEC_PER_MSEC, &deadline);
	while (mach_absolute_time() < deadline) {
		while (sent < length && (rd(GENI_TX_FIFO_STATUS) & 0x0fffffff) + 1 < fifo_depth) {
			uint32_t word = 0;

			for (int j = 0; j < 4 && sent < length; j++, sent++) {
				word |= (uint32_t)(tx ? tx[sent] : 0) << (8 * j);
			}
			wr(GENI_TX_FIFO, word);
		}
		status = rd(GENI_M_IRQ_STATUS);
		geni_drain(rx, length, &received);
		if (status & M_ERRORS) {
			break;
		}
		if (status & M_CMD_DONE) {
			geni_drain(rx, length, &received);
			wr(GENI_M_IRQ_CLEAR, status);
			ok = !(status & M_ERRORS) && received == length;
			break;
		}
	}
	if (!ok) {
		if (complaints++ < 8) {
			printf("fts: SPI transfer of %u bytes failed: status %#x geni_status %#x, sent %u, received %u\n", length,
			    status, rd(GENI_STATUS), sent, received);
		}
		geni_recover();
	}
	sleep_us(10);                   /* the vendor driver's CS hold time after the last clock */
	gpio_set(PIN_CS, true);
	return ok;
}

/* ---- SPI by hand, on the same pins ------------------------------------------------------------ */

static unsigned bb_miso, bb_mosi, bb_clk, bb_cs;

static void
bitbang_init(void)
{
	gpio_output(bb_cs, true, PULL_NONE, 6);
	gpio_output(bb_clk, false, PULL_NONE, 6);
	gpio_output(bb_mosi, false, PULL_NONE, 6);
	gpio_configure(bb_miso, 0, PULL_NONE, 2, false);
}

static bool
bitbang_transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
	gpio_set(bb_cs, false);
	for (uint32_t i = 0; i < length; i++) {
		uint8_t out = tx ? tx[i] : 0, in = 0;

		for (int bit = 7; bit >= 0; bit--) {
			gpio_set(bb_mosi, (out >> bit) & 1);
			gpio_set(bb_clk, true);
			in = (uint8_t)(in << 1 | (gpio_get(bb_miso) ? 1 : 0));
			gpio_set(bb_clk, false);
		}
		if (rx) {
			rx[i] = in;
		}
	}
	gpio_set(bb_cs, true);
	return true;
}

static bool (*spi_transfer)(const uint8_t *tx, uint8_t *rx, uint32_t length);
static bool use_bitbang;

static void
use_engine_pins(void)
{
	gpio_output(PIN_CS, true, PULL_NONE, 6);
	gpio_configure(48u, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
	gpio_configure(49u, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
	gpio_configure(50u, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
}

/* ---- the STMicroelectronics FTS chip ---------------------------------------------------------- */

/*
 * fts_spi protocol (fts_lib/ftsHardware.h, fts_lib/ftsIO.c, fts_lib/ftsCore.c, fts.c):
 *   HW register read  0xFB + 4-byte address, then 1 dummy byte and the data (0xFA writes)
 *   FIFO read         0x87, then 1 dummy byte and 8-byte events; byte 7 low 5 bits of the first
 *                     event say how many more events are waiting (read with another 0x87)
 *   scan mode write   0xA0 00 01 = active multi-touch scan (earlier 0xA0 00 00 = sense off)
 * Event ids (bits [7:4] of event[0]): 0 controller events (0x03 CONTROLLER_READY after reset,
 * 0x00 none), 1 touch enter (0x13), 2 touch motion (0x23), 3 touch leave (0x33), 4 status
 * (0x43, type 0x01 = command echo), 5 user report (0x53), 0xE debug, 0xF error.
 * Touch event: [1] high nibble id, low nibble type (1 finger, 2 glove, 4 palm, 5 hover);
 * x = ((event[3] & 0xF) << 8) | event[2]; y = (event[4] << 4) | ((event[3] & 0xF0) >> 4);
 * x_max 1440, y_max 3200 from the device tree (fts,x-max / fts,y-max).
 */
#define FTS_CMD_FIFO_READ       0x87
#define FTS_CMD_HW_REG_W        0xFA
#define FTS_CMD_HW_REG_R        0xFB
#define FTS_CMD_SCAN_MODE       0xA0
#define FTS_ADDR_CHIP_ID        0x20000000UL
#define FTS_ADDR_FW_VER         0x20000004UL
#define FTS_ADDR_CRC            0x20000078UL
#define FTS_CHIP_ID_0           0x36
#define FTS_CHIP_ID_1           0x39
#define FTS_EVENT_SIZE          8u
#define FTS_MAX_EVENTS          32u
#define FTS_MAX_FINGERS         10u
#define FTS_EVT_NONE            0x00
#define FTS_EVT_CONTROLLER_READY 0x03
#define FTS_EVT_ID_ENTER        0x13
#define FTS_EVT_ID_MOTION       0x23
#define FTS_EVT_ID_LEAVE        0x33
#define FTS_EVT_ID_STATUS       0x43
#define FTS_EVT_ID_USER         0x53
#define FTS_EVT_ID_ERROR        0xF3
#define FTS_TYPE_FINGER         1u
#define FTS_TYPE_GLOVE          2u
#define FTS_TYPE_PALM           4u
#define FTS_DELAY_CS_US         10u     /* the vendor driver holds CS low this long after the last clock */

static uint32_t max_x = 1440, max_y = 3200;
static uint32_t flip;

static bool
fts_read_reg(uint32_t address, uint8_t *out, uint32_t length)
{
	uint8_t tx[6 + 16], rx[6 + 16];

	if (length == 0 || length > sizeof(tx) - 6 || spi_transfer == NULL) {
		return false;
	}
	tx[0] = FTS_CMD_HW_REG_R;
	tx[1] = (uint8_t)(address >> 24);
	tx[2] = (uint8_t)(address >> 16);
	tx[3] = (uint8_t)(address >> 8);
	tx[4] = (uint8_t)address;
	memset(tx + 5, 0, length + 1);
	if (!spi_transfer(tx, rx, 6 + length)) {
		return false;
	}
	memcpy(out, rx + 6, length);
	return true;
}

static bool
fts_write_cmd(const uint8_t *cmd, uint32_t length)
{
	return spi_transfer != NULL && spi_transfer(cmd, NULL, length);
}

static bool
fts_read_fifo(uint8_t *out, uint32_t length)
{
	uint8_t tx[2 + FTS_MAX_EVENTS * FTS_EVENT_SIZE];
	uint8_t rx[2 + FTS_MAX_EVENTS * FTS_EVENT_SIZE];

	if (spi_transfer == NULL || length == 0 || length > FTS_MAX_EVENTS * FTS_EVENT_SIZE) {
		return false;
	}
	tx[0] = FTS_CMD_FIFO_READ;
	memset(tx + 1, 0, 1 + length);
	if (!spi_transfer(tx, rx, 2 + length)) {
		return false;
	}
	memcpy(out, rx + 2, length);
	return true;
}

static bool
fts_chip_id(uint8_t id[2])
{
	return fts_read_reg(FTS_ADDR_CHIP_ID, id, 2) && id[0] == FTS_CHIP_ID_0 && id[1] == FTS_CHIP_ID_1;
}

static void
touch_reset_pulse(void)
{
	gpio_set(PIN_RESET, false);
	sleep_ms(10);
	gpio_set(PIN_RESET, true);
}

/*
 * Power the chip up: reset low, 1.8 V (ldoc2) then the analog supply switch (GPIO 132), then
 * release reset. Linux fts_chip_powercycle()/fts_enable_reg() enable vdd before avdd and wait
 * 10 ms before releasing reset.
 */
static bool
touch_power_on(void)
{
	bool voted;

	gpio_output(PIN_RESET, false, PULL_NONE, 8);
	gpio_configure(PIN_IRQ, 0, PULL_NONE, 8, false);
	voted = mars_regulator("ldoc2", 1800, true, VRM_MODE_LDO_HPM);
	printf("fts: vdd ldoc2 %s\n", voted ? "on (1.8 V, HPM)" : "vote failed");
	sleep_ms(2);
	gpio_output(PIN_AVDD, true, PULL_NONE, 2);
	sleep_ms(10);
	gpio_set(PIN_RESET, true);
	sleep_ms(10);
	return voted;
}

/* Which pins of the four are MISO/MOSI/CLK/CS is not written down; GENI uses the SE's own pads,
 * and the hand-driven fallback tries the likely order first, then every assignment. */
static bool
bitbang_find(void)
{
	const unsigned pins[4] = { SPI_PINS };
	const unsigned first[2][4] = { { 0, 1, 2, 3 }, { 1, 0, 2, 3 } };
	uint8_t id[2];

	for (unsigned i = 0; i < 4; i++) {
		gpio_configure(pins[i], 0, PULL_NONE, 2, false);
	}
	touch_reset_pulse();
	sleep_ms(20);
	for (unsigned attempt = 0; attempt < 26; attempt++) {
		unsigned mi, mo, cl, cs;

		if (attempt < 2) {
			mi = first[attempt][0];
			mo = first[attempt][1];
			cl = first[attempt][2];
			cs = first[attempt][3];
		} else {
			unsigned skip = attempt - 2, n = 0;

			mi = mo = cl = cs = 0;
			for (unsigned a = 0; a < 4; a++) {
				for (unsigned b = 0; b < 4; b++) {
					if (b == a) continue;
					for (unsigned c = 0; c < 4; c++) {
						if (c == a || c == b) continue;
						for (unsigned d = 0; d < 4; d++) {
							if (d == a || d == b || d == c) continue;
							if (n == skip) {
								mi = a; mo = b; cl = c; cs = d;
								goto found;
							}
							n++;
						}
					}
				}
			}
found:
			if (mi == mo) {
				continue;
			}
		}
		bb_miso = pins[mi];
		bb_mosi = pins[mo];
		bb_clk = pins[cl];
		bb_cs = pins[cs];
		spi_transfer = bitbang_transfer;
		bitbang_init();
		if (fts_chip_id(id)) {
			use_bitbang = true;
			printf("fts: chip answers on hand-driven pins: miso gpio%u, mosi gpio%u, clk gpio%u, cs gpio%u\n",
			    bb_miso, bb_mosi, bb_clk, bb_cs);
			return true;
		}
		/* leave the pins quiet before the next assignment */
		for (unsigned i = 0; i < 4; i++) {
			gpio_configure(pins[i], 0, PULL_NONE, 2, false);
		}
	}
	spi_transfer = NULL;
	return false;
}

/* Toggle reset and wait for the firmware's CONTROLLER_READY event in the FIFO. */
static bool
fts_reset_and_wait_ready(uint32_t timeout_ms)
{
	for (unsigned attempt = 0; attempt < 3; attempt++) {
		touch_reset_pulse();
		for (uint32_t waited = 0; waited <= timeout_ms; waited += 2) {
			uint8_t event[FTS_EVENT_SIZE];

			if (!fts_read_fifo(event, sizeof(event))) {
				return false;
			}
			if (event[0] == FTS_EVT_CONTROLLER_READY) {
				printf("fts: controller ready %u ms after reset (attempt %u)\n", waited, attempt + 1);
				return true;
			}
			sleep_ms(2);
		}
	}
	return false;
}

static bool
fts_start_scan(void)
{
	static const uint8_t scan_active[3] = { FTS_CMD_SCAN_MODE, 0x00, 0x01 };
	bool ok = fts_write_cmd(scan_active, sizeof(scan_active));

	sleep_ms(50);                   /* WAIT_AFTER_SENSEOFF: let the chip settle, then drop the echo */
	for (unsigned i = 0; i < 64; i++) {
		uint8_t event[FTS_EVENT_SIZE];

		if (!fts_read_fifo(event, sizeof(event)) || event[0] == FTS_EVT_NONE) {
			break;
		}
		if (i < 8) {
			printf("fts: after scan mode: %02x %02x %02x %02x %02x %02x %02x %02x\n", event[0], event[1],
			    event[2], event[3], event[4], event[5], event[6], event[7]);
		}
	}
	return ok;
}

/* ---- touches ---------------------------------------------------------------------------------- */

static struct {
	bool down;
	uint32_t x, y;
} contact[FTS_MAX_FINGERS];

static struct {
	uint32_t polls, events, bad, touches, last_raw_x, last_raw_y;
} seen;

static void
touch_release_all(void)
{
	for (uint32_t id = 0; id < FTS_MAX_FINGERS; id++) {
		if (contact[id].down) {
			contact[id].down = false;
			annibale_touch_post(ANNIBALE_TOUCH_UP, id, contact[id].x, contact[id].y);
		}
	}
}

static void
fts_event(const uint8_t *event)
{
	uint8_t id = event[0] >> 4;

	if (seen.events < 48) {
		seen.events++;
		printf("fts: event %02x %02x %02x %02x %02x %02x %02x %02x\n", event[0], event[1], event[2],
		    event[3], event[4], event[5], event[6], event[7]);
	} else {
		seen.events++;
	}
	if (event[0] == FTS_EVT_CONTROLLER_READY) {
		printf("fts: chip restarted (controller ready); restoring scan mode\n");
		touch_release_all();
		sleep_ms(2);
		fts_start_scan();
		return;
	}
	if (id == 1 || id == 2) {                       /* enter (0x13) / motion (0x23) */
		uint32_t type = event[1] & 0x0f, finger = (event[1] >> 4) & 0x0f;
		uint32_t raw_x = ((uint32_t)(event[3] & 0x0f) << 8) | event[2];
		uint32_t raw_y = ((uint32_t)event[4] << 4) | ((event[3] & 0xf0) >> 4);
		uint32_t x, y;

		if (finger >= FTS_MAX_FINGERS || (type != FTS_TYPE_FINGER && type != FTS_TYPE_GLOVE &&
		    type != FTS_TYPE_PALM)) {
			return;
		}
		x = raw_x >= max_x ? 65535 : raw_x * 65535u / max_x;
		y = raw_y >= max_y ? 65535 : raw_y * 65535u / max_y;
		if (flip & 1u) {
			x = 65535 - x;
		}
		if (flip & 2u) {
			y = 65535 - y;
		}
		if (seen.touches < 20) {
			printf("fts: finger %u %s raw %u, %u type %u -> %u, %u\n", finger,
			    contact[finger].down ? "moves" : "down", raw_x, raw_y, type, x, y);
		}
		seen.touches++;
		seen.last_raw_x = raw_x;
		seen.last_raw_y = raw_y;
		if (!contact[finger].down) {
			contact[finger].down = true;
			contact[finger].x = x;
			contact[finger].y = y;
			annibale_touch_post(ANNIBALE_TOUCH_DOWN, finger, x, y);
		} else if (contact[finger].x != x || contact[finger].y != y) {
			contact[finger].x = x;
			contact[finger].y = y;
			annibale_touch_post(ANNIBALE_TOUCH_MOVE, finger, x, y);
		}
	} else if (event[0] == FTS_EVT_ID_LEAVE) {      /* leave (0x33) */
		uint32_t finger = (event[1] >> 4) & 0x0f;

		if (seen.events < 48) {
			printf("fts: finger %u up\n", finger);
		}
		if (finger < FTS_MAX_FINGERS && contact[finger].down) {
			contact[finger].down = false;
			annibale_touch_post(ANNIBALE_TOUCH_UP, finger, contact[finger].x, contact[finger].y);
		}
	} else if (id == 4) {                           /* status (echo, drop, ...) */
		if (event[0] != FTS_EVT_ID_STATUS || event[1] != 0x01) {
			printf("fts: status event %02x %02x %02x %02x %02x %02x %02x %02x\n", event[0], event[1], event[2],
			    event[3], event[4], event[5], event[6], event[7]);
		}
	} else if (id == 5) {                           /* user report (keys, gestures) */
		if (seen.events < 48) {
			printf("fts: user event %02x %02x %02x %02x %02x %02x %02x %02x\n", event[0], event[1], event[2],
			    event[3], event[4], event[5], event[6], event[7]);
		}
	} else if (id == 0x0e || id == 0x0f) {          /* debug / error */
		printf("fts: %s event %02x %02x %02x %02x %02x %02x %02x %02x\n", id == 0x0f ? "ERROR" : "debug",
		    event[0], event[1], event[2], event[3], event[4], event[5], event[6], event[7]);
	}
}

/* Read one FIFO batch: the first event, then as many more as its byte 7 says are waiting. */
static bool
fts_poll_fifo(void)
{
	uint8_t first[FTS_EVENT_SIZE], rest[FTS_MAX_EVENTS * FTS_EVENT_SIZE];
	uint32_t remaining;

	seen.polls++;
	if (!fts_read_fifo(first, sizeof(first))) {
		if (seen.bad++ < 8) {
			printf("fts: FIFO read failed\n");
		}
		return false;
	}
	if (first[0] == FTS_EVT_NONE) {
		return true;
	}
	remaining = first[7] & 0x1f;
	if (remaining > FTS_MAX_EVENTS - 1) {
		remaining = FTS_MAX_EVENTS - 1;
	}
	fts_event(first);
	if (remaining > 0) {
		if (!fts_read_fifo(rest, remaining * FTS_EVENT_SIZE)) {
			if (seen.bad++ < 8) {
				printf("fts: FIFO drain read failed (%u events)\n", remaining);
			}
			return false;
		}
		for (uint32_t i = 0; i <= remaining; i++) {
			const uint8_t *event = i == 0 ? first : rest + (i - 1) * FTS_EVENT_SIZE;

			if (event[0] == FTS_EVT_NONE) {
				break;
			}
			if (i > 0) {
				fts_event(event);
			}
		}
	}
	return true;
}

static bool
any_contact_down(void)
{
	for (uint32_t id = 0; id < FTS_MAX_FINGERS; id++) {
		if (contact[id].down) {
			return true;
		}
	}
	return false;
}

/*
 * The interrupt line is low while the FIFO has events. TLMM also latches a falling edge in the
 * pin's interrupt status while raw status is enabled, also with the interrupt disabled (the same
 * arrangement as the K90's Goodix driver); reading that bit as well catches a short pulse.
 */
static bool int_latched;

static void
int_latch_on(void)
{
	uint32_t before = rd(GPIO_INTR_CFG(PIN_IRQ));

	wr(GPIO_INTR_CFG(PIN_IRQ), (before & ~0x1fu) | 1u << 4 | 2u << 2 | 1u << 1);
	wr(GPIO_INTR_STATUS(PIN_IRQ), 0);
	int_latched = true;
	printf("fts: interrupt pin %u: intr_cfg %#x -> %#x, falling edges latched in the status bit\n", PIN_IRQ, before,
	    rd(GPIO_INTR_CFG(PIN_IRQ)));
}

static uint64_t
micros_now(void)
{
	uint64_t ns;

	absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
	return ns / 1000;
}

#define FTS_ACTIVE_POLL_US      2000u
#define FTS_IDLE_POLL_US        8000u
#define FTS_IDLE_HOLD_US        200000u
#define FTS_FALLBACK_US         16000u

static void
fts_thread(__unused void *parameter, __unused wait_result_t result)
{
	uint32_t poll_arg = 0, latency = 0, hz = 7000000, mode = 0;
	bool has_poll_arg;
	uint64_t last_active = 0, last_poll_us = 0, last_status_us = 0;
	bool active = false;
	const char *why;

	tlmm = ml_io_map(TLMM_PHYS, TLMM_SIZE);
	gcc = ml_io_map(GCC_PHYS, GCC_SIZE);
	se = ml_io_map(SE_PHYS, SE_SIZE);
	wrap = ml_io_map(WRAP_PHYS, WRAP_SIZE);
	cmd_db = ml_io_map_wcomb(CMD_DB_PHYS, CMD_DB_SIZE);
	rsc = ml_io_map(RSC_PHYS, RSC_SIZE);

	PE_parse_boot_argn("touch_flip", &flip, sizeof(flip));
	PE_parse_boot_argn("touch_max_x", &max_x, sizeof(max_x));
	PE_parse_boot_argn("touch_max_y", &max_y, sizeof(max_y));
	PE_parse_boot_argn("touch_lat", &latency, sizeof(latency));
	PE_parse_boot_argn("touch_spi_hz", &hz, sizeof(hz));
	PE_parse_boot_argn("touch_clk_sel", &geni_clk_sel, sizeof(geni_clk_sel));
	PE_parse_boot_argn("touch_spi_mode", &mode, sizeof(mode));       /* 0 auto, 1 GENI, 2 hand-driven */
	if (hz < 100000 || hz > 10000000) {
		hz = 7000000;
	}
	if (mode == 1 && clocks_on()) {
		why = geni_spi_init(hz);
		if (why == NULL) {
			use_engine_pins();
			spi_transfer = geni_transfer;
			use_bitbang = false;
		} else {
			printf("fts: serial engine unusable: %s\n", why);
		}
	}
	(void)touch_power_on();
	if (spi_transfer != NULL) {
		uint8_t id[2] = { 0, 0 };
		bool xfer_ok = fts_read_reg(FTS_ADDR_CHIP_ID, id, 2);

		if (xfer_ok && id[0] == FTS_CHIP_ID_0 && id[1] == FTS_CHIP_ID_1) {
			printf("fts: GENI SPI answered, chip id %02x %02x\n", id[0], id[1]);
		} else {
			printf("fts: no answer on GENI (transfer %s, id %02x %02x), trying the pins by hand\n",
			    xfer_ok ? "ok" : "failed", id[0], id[1]);
			spi_transfer = NULL;
			use_bitbang = false;
		}
	}
	if (spi_transfer == NULL) {
		if (!bitbang_find()) {
			printf("fts: no ST FTS chip answered on GPIO 48..51 or on the serial engine\n");
			thread_terminate(current_thread());
			return;
		}
	}
	if (!fts_reset_and_wait_ready(150)) {
		uint8_t id[2] = { 0, 0 };
		bool id_ok = fts_chip_id(id);

		printf("fts: no CONTROLLER_READY event (%s; chip id %02x %02x); continuing anyway\n",
		    id_ok ? "chip id ok" : "chip id bad", id[0], id[1]);
		if (!id_ok) {
			thread_terminate(current_thread());
			return;
		}
	}
	{
		uint8_t id[2] = { 0, 0 }, fw[2] = { 0, 0 }, crc = 0;

		(void)fts_read_reg(FTS_ADDR_CHIP_ID, id, 2);
		(void)fts_read_reg(FTS_ADDR_FW_VER, fw, 2);
		(void)fts_read_reg(FTS_ADDR_CRC, &crc, 1);
		printf("fts: chip id %02x %02x, fw version %02x %02x, crc status %#x\n", id[0], id[1], fw[0], fw[1],
		    crc & 3u);
	}
	if (!fts_start_scan()) {
		printf("fts: the scan mode command could not be sent\n");
		thread_terminate(current_thread());
		return;
	}
	int_latch_on();
	has_poll_arg = PE_parse_boot_argn("touch_poll_us", &poll_arg, sizeof(poll_arg));
	{
		uint32_t active_us = FTS_ACTIVE_POLL_US, idle_us = FTS_IDLE_POLL_US;

		if (has_poll_arg && poll_arg >= 250 && poll_arg <= 100000) {
			if (poll_arg < active_us) active_us = poll_arg;
			if (poll_arg > idle_us) idle_us = poll_arg;
		}
		printf("fts: touch screen ready on %s; polling active=%u us idle=%u us; max %u x %u, flip %u\n",
		    use_bitbang ? "hand-driven pins" : "GENI SPI", active_us, idle_us, max_x, max_y, flip);
		last_poll_us = last_status_us = micros_now();
		for (;;) {
			uint64_t looked = micros_now(), read_at = looked;
			bool waiting = !gpio_get(PIN_IRQ);
			bool latched = int_latched && (rd(GPIO_INTR_STATUS(PIN_IRQ)) & 1u) != 0;

			if (latched) {
				wr(GPIO_INTR_STATUS(PIN_IRQ), 0);
				waiting = true;
			}
			if (waiting || looked - last_poll_us >= FTS_FALLBACK_US) {
				uint64_t before = last_poll_us;

				(void)fts_poll_fifo();
				read_at = micros_now();
				last_poll_us = read_at;
				if (latency) {
					annibale_tl("tl: c before %llu seen %llu read %llu\n", before, looked, read_at);
				}
			}
			if (waiting || any_contact_down()) {
				last_active = read_at;
				active = true;
			} else if (active && read_at >= last_active && read_at - last_active >= FTS_IDLE_HOLD_US) {
				active = false;
			}
			if (read_at - last_status_us >= 60000000ULL) {
				last_status_us = read_at;
				printf("fts: so far %u reports, %u events (%u bad reads), %u finger positions, last raw %u,%u; "
				    "interrupt line %s, %s\n", seen.polls, seen.events, seen.bad, seen.touches,
				    seen.last_raw_x, seen.last_raw_y, gpio_get(PIN_IRQ) ? "high" : "low",
				    use_bitbang ? "hand-driven pins" : "GENI SPI");
			}
			sleep_us(active ? active_us : idle_us);
		}
	}
}

void
annibale_touch_mars_init(void)
{
	uint32_t enabled = 0;
	thread_t thread;
	DTEntry entry;
	const void *value;
	unsigned size;
	/* another board must not start mars's touch controller mapping. */
	if (SecureDTLookupEntry(NULL, "/arm-io", &entry) != kSuccess ||
	    SecureDTGetProperty(entry, "device_type", &value, &size) != kSuccess ||
	    size != sizeof("mars") || memcmp(value, "mars", size)) {
		return;
	}
	if (!PE_parse_boot_argn("touchscreen", &enabled, sizeof(enabled)) || !enabled) {
		return;
	}
	if (kernel_thread_start(fts_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	}
}
