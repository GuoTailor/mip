/*
 * An STMicroelectronics FTM5 touch screen on SPI (Xiaomi's fts_touch_spi_k2, compatible "st,spi",
 * chip ID 0x3936, firmware st_fts_k2.ftb). Written from Xiaomi_Kernel_OpenSource
 * drivers/input/touchscreen/fts_spi (fts.c, fts_lib/ftsIO.c, fts_lib/ftsCore.c, fts_lib/ftsHardware.h).
 * GENI/RPMh FIFO transport is adapted from this project's board/goodix.c and board/fts.c.
 * Only with touchscreen=1 on a board that lists "touch-st"; which serial engine, clocks, pins
 * and supplies is the board file's touch { }.
 * touchscreen=-1 only looks: the clocks' and pins' state as the firmware left them, in the log, and
 * nothing powered, configured or sent.
 * No firmware flashing or bootloader commands: the chip runs the application firmware in its flash.
 * Polling replaces Linux IRQ delivery (the chip's IRQ line is only read as "an event is waiting").
 * The panel's size is the board's touch { } coordinates, 1440 x 3200 where it says none.
 *
 * When bring-up fails, when the polling gives up, and at the run's end (and on a panic's way out) the controller is
 * powered off as far as this driver powered it: held in reset, the votes for its analog and then its I/O supply
 * withdrawn, the clock votes this driver added (only those) dropped, and its pins configured as bring-up found them.
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <pexpert/pexpert.h>
#include <sys/board/input.h>
#include <sys/systm.h>

static vm_offset_t tlmm, gcc, se, rsc, cmd_db;

/*
 * The thread and the run's end (hakios_stfts_quiesce()): the thread holds `busy' around each transaction with the
 * controller and starts none once `leaving' is set; `in_transfer' is set while the chip is selected, so that the run's
 * end knows a transfer was cut off in its middle.
 */
static bool leaving, busy, in_transfer;

#define HAKIOS_MMIO_SYNC
#include "kernel.h"
#include "board.h"
#include "mmio.h"
#include "time.h"

/* On the way out every wait spins: interrupts are off and the other cores stopped (as in board/bt_uart.c). */
static void
fts_wait_us(uint32_t us)
{
	if (__atomic_load_n(&leaving, __ATOMIC_SEQ_CST)) {
		spin_us(us);
	} else {
		sleep_us(us);
	}
}
#define sleep_us fts_wait_us             /* (for RPMh's and the serial engine's waits, included below) */

/*
 * What the driver says goes to the loader's log as it is said, and to the kernel's: the kernel's own
 * reaches the loader only when a run is over, and a touch screen that does not answer is looked for
 * while the phone runs.
 */
#include "log.h"
#define printf hakios_say

static char sleep_event;
static void
fts_sleep_ms(uint32_t ms)
{
    /* Yield the CPU while polling/resetting; do not busy-spin for whole milliseconds. */
    assert_wait_timeout((event_t)&sleep_event, THREAD_UNINT, ms, NSEC_PER_MSEC);
    thread_block(THREAD_CONTINUE_NULL);
}

/* ---- pins (TLMM) ------------------------------------------------------------------------------- */

#define TLMM_PHYS               (hakios_board()->pins.tlmm)     /* the SoC file's pins { } */
#define HAKIOS_TLMM             tlmm
#include "tlmm.h"                    /* a pin's two registers, and the four things done with them */

/* Which pins, which serial engine and which of its clocks: the board file's touch { } (board/board.h). */
#define WIRED                   (&hakios_board()->touch)
#define PIN_DATA0               ((unsigned)WIRED->data_in)
#define PIN_DATA1               ((unsigned)WIRED->data_out)
#define PIN_CLK                 ((unsigned)WIRED->clock)
#define PIN_CS                  ((unsigned)WIRED->chip_select)
#define PIN_INT                 ((unsigned)WIRED->interrupt)    /* low = the chip has a report */
#define PIN_RESET               ((unsigned)WIRED->reset)        /* low = in reset */
#define PIN_AVDD                ((unsigned)WIRED->analog_enable) /* high = analog supply on, or -1 */
#define PIN_FUNCTION_SPI        1       /* the serial engine's function on its pins */

/* ---- the I/O supply (RPMh) ----------------------------------------------------------------------- */

#define CMD_DB_PHYS             (hakios_board()->rpmh.cmd_db)           /* the SoC file's rpmh { } */
#define CMD_DB_SIZE             (hakios_board()->rpmh.cmd_db_size)
#define RSC_PHYS                (hakios_board()->rpmh.rsc)      /* the application processor's "DRV 2" */
#define RSC_SIZE                0x10000UL
#define TCS(reg)                (rsc + hakios_board()->rpmh.tcs_offset + (reg))           /* command slot set 0, an "active" one */
#include "rpmh.h"                    /* a slot set's registers, and one request through it */

#define VRM_VOLTAGE             0               /* a regulator's registers, from its address: millivolts */
#define VRM_ENABLE              4
#define VRM_MODE                8
#define VRM_MODE_LDO_HPM        7

#include "cmd_db.h"

/* The RPMh address of a resource by its name in the command database the boot loader left; 0 = none. */
static uint32_t
rpmh_address(const char *name)
{
	const struct cmd_db_header *db = (const struct cmd_db_header *)cmd_db;

	if (db == NULL) {
		printf("stfts: the command database is not mapped\n");
		return 0;
	}
	if (!hakios_cmd_db_valid(db)) {
		printf("stfts: no command database (magic %02x %02x %02x %02x)\n", db->magic[0], db->magic[1], db->magic[2],
		    db->magic[3]);
		return 0;
	}
	return hakios_cmd_db_address(db, CMD_DB_SIZE, name);
}

/* Send up to three register writes to RPMh and wait until they are done (board/rpmh.h); what went wrong is said. */
static bool
rpmh_write_locked(const uint32_t *address, const uint32_t *data, unsigned count)
{
	const char *problem = hakios_rpmh_send_rsc(rsc, hakios_board()->rpmh.tcs_offset, address, data, count);

	if (problem != NULL) {
		printf("stfts: RPMh: %s\n", problem);
	}
	return problem == NULL;
}

/* (not on the way out: the other cores are stopped, one of them perhaps holding the lock -- as in board/bt_uart.c) */
static bool
rpmh_write(const uint32_t *address, const uint32_t *data, unsigned count)
{
	bool locking = !__atomic_load_n(&leaving, __ATOMIC_SEQ_CST), ok;

	if (locking) {
		hakios_rpmh_lock();
	}
	ok = rpmh_write_locked(address, data, count);
	if (locking) {
		hakios_rpmh_unlock();
	}
	return ok;
}

/* each supply's RPMh address once it has been asked for, whether the request went through or not; 0: not asked */
static uint32_t io_supply_at, analog_supply_at;

/* The board's two regulators (hakios: L2C = I/O at 1.8 V, L7C = analog at 3.3 V). */
static bool
supply_on(const char *name, uint32_t millivolts, uint32_t *asked)
{
    uint32_t base = rpmh_address(name);
    uint32_t address[3] = { base + VRM_VOLTAGE, base + VRM_ENABLE, base + VRM_MODE };
    uint32_t data[3] = { millivolts, 1, VRM_MODE_LDO_HPM };

    if (base == 0 || (base >> 16 & 0xf) != 4) {
        printf("stfts: no RPMh regulator %s (address %#x)\n", name, base);
        return false;
    }
    printf("stfts: regulator %s at %#x: %u mV\n", name, base, millivolts);
    *asked = base;
    return rpmh_write(address, data, 3);
}

/* this driver's vote for a supply withdrawn, if it voted (only the enable, as board/bt_uart.c does: another may want it on) */
static void
supply_off(const char *name, uint32_t *asked)
{
    uint32_t address = *asked + VRM_ENABLE, off = 0;

    if (*asked == 0) {
        return;
    }
    *asked = 0;
    printf("stfts: regulator %s: vote withdrawn\n", name);
    (void)rpmh_write(&address, &off, 1);
}

/* ---- clocks (GCC) -------------------------------------------------------------------------------- */

#define GCC_PHYS                (hakios_board()->clocks.gcc)    /* the SoC file's clocks { } */
#define GCC_SIZE                0x100000UL     /* (as far as tools/boards.py lets touch { } reach) */
#define GCC_VOTE                (gcc + WIRED->vote_register)    /* the application processor's votes */
/* the clocks of the touch controller's serial engine (SE) and of its group (QUP): which bits and offsets is the board's */
#define VOTE_QUP_CORE_2X        (1u << WIRED->vote[0])
#define VOTE_QUP_CORE           (1u << WIRED->vote[1])
#define VOTE_QUP_M_AHB          (1u << WIRED->vote[2])
#define VOTE_QUP_S_AHB          (1u << WIRED->vote[3])
#define VOTE_SE                 (1u << WIRED->vote[4])
#define GCC_QUP_M_AHB_CBCR      (gcc + WIRED->m_ahb_clock)      /* bit 31: the clock is off */
#define GCC_QUP_S_AHB_CBCR      (gcc + WIRED->s_ahb_clock)
#define GCC_SE_CBCR             (gcc + WIRED->se_clock)
/* the engine's rate generator follows its clock, at the same distances for every engine */
#define GCC_SE_CMD              (gcc + WIRED->se_clock + 0x04)  /* bit 0: take the new configuration */
#define GCC_SE_CFG              (gcc + WIRED->se_clock + 0x08)  /* [4:0] 2*divider-1, [10:8] source, [13:12] mode */
#define GCC_SE_DFSR             (gcc + WIRED->se_clock + 0x18)  /* bit 0: the engine chooses among preset rates itself */
#define GCC_SE_PERF_CFG(l)      (gcc + WIRED->se_clock + 0x20 + 4 * (l))
#define GCC_SE_PERF_M(l)        (gcc + WIRED->se_clock + 0x60 + 4 * (l))
#define GCC_SE_PERF_N(l)        (gcc + WIRED->se_clock + 0xa0 + 4 * (l))
#define CLOCK_OFF               (1u << 31)
#define XO_HZ                   19200000

#include "qcom_cc.h"

static uint32_t se_source_hz, se_clock_select;
static struct hakios_cc gcc_cc = { .name = "gcc" };
static struct hakios_cc_journal gcc_journal;    /* the votes bring-up found off and set (the only ones powering off drops),
                                                 * and the engine's RCG it set */

/* clk-branch.c skips the halt bit for an AHB branch in hardware gated mode:
 * it may report OFF while idle, even after our GCC vote was accepted.
 */
static bool
fts_ahb_clock_ready(uint32_t status)
{
	return hakios_cc_cbcr_ready(status);
}

#define GENI_SPI_NAME           "stfts"
#include "geni_spi.h"               /* the engine's registers, SPI set up, a transfer, a recovery;
                                         * the engine's clock's rate */

static bool
clocks_on(uint32_t target_hz)
{
	static const struct hakios_cc_rcg xo = { .source = 0, .halves = 2 };     /* the crystal, undivided */
	const uint32_t wrapper_votes = VOTE_QUP_CORE_2X | VOTE_QUP_CORE | VOTE_QUP_M_AHB | VOTE_QUP_S_AHB;

	/* (the wrapper's votes may be another engine's of the same wrapper already: those are left when this driver is done) */
	gcc_cc.base = gcc;
	(void)hakios_cc_votes_on(&gcc_journal, &gcc_cc, WIRED->vote_register, wrapper_votes, "qup wrapper");
	if (rd(GCC_SE_DFSR) & 1) {
		/* Pick a source no lower than the requested SPI frequency. */
		for (uint32_t level = 0; level < 8; level++) {
			uint32_t hz = rcg_rate(rd(GCC_SE_PERF_CFG(level)), rd(GCC_SE_PERF_M(level)),
			    rd(GCC_SE_PERF_N(level)));

			if (hz >= target_hz && (se_source_hz == 0 || hz < se_source_hz)) {
				se_source_hz = hz;
				se_clock_select = level;
			}
		}
		if (se_source_hz == 0) {
			printf("stfts: no usable preset clock rate\n");
			return false;
		}
	} else {
		/* the crystal, undivided: nothing else has to be running */
		if (!hakios_cc_rcg_set(&gcc_journal, &gcc_cc, WIRED->se_clock + 0x04, &xo, 8, "se")) {
			printf("stfts: the serial engine's clock does not take its configuration (%#x)\n", rd(GCC_SE_CMD));
			return false;
		}
		se_source_hz = XO_HZ;
		se_clock_select = 0;
	}
	(void)hakios_cc_votes_on(&gcc_journal, &gcc_cc, WIRED->vote_register, VOTE_SE, "se");
	const uint32_t votes = wrapper_votes | VOTE_SE;
	if ((rd(GCC_VOTE) & votes) != votes) {
		printf("stfts: GCC clock votes not accepted (%#x)\n", rd(GCC_VOTE));
		return false;
	}
	for (int i = 0; i < 1000; i++) {
		if (fts_ahb_clock_ready(rd(GCC_QUP_M_AHB_CBCR)) &&
		    fts_ahb_clock_ready(rd(GCC_QUP_S_AHB_CBCR)) && !(rd(GCC_SE_CBCR) & CLOCK_OFF)) {
			return true;
		}
		sleep_us(10);
	}
	printf("stfts: clocks stay off: %#x %#x %#x\n", rd(GCC_QUP_M_AHB_CBCR), rd(GCC_QUP_S_AHB_CBCR),
	    rd(GCC_SE_CBCR));
	return false;
}

/* ---- SPI through the serial engine (GENI) ---------------------------------------------------------- */

#define SE_PHYS                 ((vm_offset_t)WIRED->serial_engine)
#define SE_SIZE                 0x4000UL

/*
 * GPIO mode-0 fallback when boot firmware leaves GENI restricted to GPI DMA. Which data pin is which is the board's
 * (bus-pins: data in, the chip's MISO, then data out): the chip's output is only read, never driven against.
 */
#define bitbang_in              PIN_DATA0
#define bitbang_out             PIN_DATA1
static void
fts_bitbang_init(void)
{
    gpio_output(PIN_CS, true, PULL_NONE, 2);
    gpio_output(PIN_CLK, false, PULL_NONE, 2);
    gpio_output(bitbang_out, false, PULL_NONE, 2);
    gpio_configure(bitbang_in, 0, PULL_NONE, 2, false);
}

static bool
fts_bitbang_transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
    gpio_set(PIN_CS, false);
    for (uint32_t i = 0; i < length; i++) {
        uint8_t out = tx ? tx[i] : 0, in = 0;
        for (int bit = 7; bit >= 0; bit--) {
            gpio_set(bitbang_out, (out >> bit) & 1);
            sleep_us(1);
            gpio_set(PIN_CLK, true);
            sleep_us(1);
            in = (uint8_t)((in << 1) | gpio_get(bitbang_in));
            gpio_set(PIN_CLK, false);
        }
        if (rx) { rx[i] = in; }
    }
    gpio_set(PIN_CS, true);
    return true;
}

/* ---- STMicroelectronics FTM5 application protocol ------------------------------------------------ */

#define ST_CONTACTS        10
#define ST_EVENT_SIZE      8
#define ST_FIFO_DEPTH      32
#define ST_COORDINATE_MAX  0xfff      /* x and y are 12 bits in the event's bytes */
#define ST_MAX_X           1440
#define ST_MAX_Y           3200

#define ST_CMD_FIFO        0x87       /* FIFO read (I2C 0x86, SPI 0x87) */
#define ST_CMD_SCAN_MODE   0xa0       /* setScanMode */
#define ST_CMD_HW_REG_W    0xfa
#define ST_CMD_HW_REG_R    0xfb
#define ST_ADDR_SIZE       4          /* BITS_32: hardware register addresses are four bytes, big-endian on the wire */
#define ST_ADDR_DCHIP_ID   0x20000000u
#define ST_ADDR_ICR        0x2000002du
#define ST_ADDR_GPIO_DIR   0x20000032u
#define ST_ADDR_GPIO_PU    0x20000034u
#define ST_ADDR_GPIO_CFG0  0x2000003du
#define ST_ADDR_GPIO_CFG2  0x2000003fu
#define ST_DCHIP_ID_0      0x36       /* LSB */
#define ST_DCHIP_ID_1      0x39       /* MSB */
#define ST_SCAN_ACTIVE     0x00
#define ST_ACTIVE_MS       0x01       /* ACTIVE_MULTI_TOUCH */
#define ST_EVT_NOEVENT     0x00
#define ST_EVT_READY       0x03       /* controller ready, after a reset */
#define ST_EVT_ENTER       0x10       /* 0x13 with the major's high bits in the low nibble */
#define ST_EVT_MOTION      0x20
#define ST_EVT_LEAVE       0x30
#define ST_EVT_STATUS      0x40
#define ST_EVT_USER        0x50
#define ST_EVT_DEBUG       0xe0
#define ST_EVT_ERROR       0xf0
#define ST_TOUCH_FINGER    0x01
#define ST_TOUCH_GLOVE     0x02
#define ST_TOUCH_STYLUS    0x03
#define ST_TOUCH_PALM      0x04

#define ST_SPI_BYTES       256        /* a FIFO read: 1 command + 1 dummy + 31 x 8 event bytes */

static bool (*spi_transfer)(const uint8_t *, uint8_t *, uint32_t) = geni_transfer;
static uint8_t st_tx[ST_SPI_BYTES], st_rx[ST_SPI_BYTES];
static uint32_t flip, spi_hz = 12000000, trace;
static uint32_t panel_x = ST_MAX_X, panel_y = ST_MAX_Y;
static struct { bool down; uint32_t x, y; } contact[ST_CONTACTS];
static struct { uint32_t polls, reports, points, bad, events, transfers_failed, lifts; } seen;

/*
 * One SPI frame with the chip selected throughout: CMDLEN bytes out, then LEN bytes in (a read's first byte is
 * the protocol's dummy byte, kept here). The vendor driver's two-transfer message on a CS held low is the same
 * wire sequence as one full-duplex GENI transfer whose outgoing bytes after the command are zero.
 */
static bool
st_frame(const uint8_t *cmd, uint32_t cmdlen, uint8_t *data, uint32_t len)
{
    if (cmdlen + len > ST_SPI_BYTES) {
        return false;
    }
    for (unsigned attempt = 0; attempt < 3; attempt++) {
        if (__atomic_load_n(&leaving, __ATOMIC_SEQ_CST)) {
            return false;
        }
        memset(st_tx, 0, cmdlen + len);
        memcpy(st_tx, cmd, cmdlen);
        memset(st_rx, 0, cmdlen + len);
        __atomic_store_n(&in_transfer, true, __ATOMIC_SEQ_CST);
        bool ok = spi_transfer(st_tx, st_rx, cmdlen + len);
        __atomic_store_n(&in_transfer, false, __ATOMIC_SEQ_CST);
        sleep_us(20);                   /* CS high time between frames (SPI_DELAY_CS is 10 us) */
        if (ok) {
            if (data != NULL && len != 0) {
                memcpy(data, st_rx + cmdlen, len);
            }
            return true;
        }
    }
    seen.transfers_failed++;
    return false;
}

static bool
st_write(const uint8_t *cmd, uint32_t len)
{
    return st_frame(cmd, len, NULL, 0);
}

/* A hardware register: FTS_CMD_HW_REG_R + 4-byte big-endian address, one dummy byte, then the data. */
static bool
st_read_reg(uint32_t address, uint8_t *out, uint32_t length)
{
    uint8_t cmd[1 + ST_ADDR_SIZE] = { ST_CMD_HW_REG_R, (uint8_t)(address >> 24), (uint8_t)(address >> 16),
        (uint8_t)(address >> 8), (uint8_t)address };
    uint8_t data[1 + 16];

    if (length > 16) {
        return false;
    }
    if (!st_frame(cmd, sizeof cmd, data, length + 1)) {
        return false;
    }
    memcpy(out, data + 1, length);
    return true;
}

static bool
st_write_reg(uint32_t address, uint8_t value)
{
    uint8_t cmd[1 + ST_ADDR_SIZE + 1] = { ST_CMD_HW_REG_W, (uint8_t)(address >> 24), (uint8_t)(address >> 16),
        (uint8_t)(address >> 8), (uint8_t)address, value };

    return st_write(cmd, sizeof cmd);
}

/* When no firmware is running the chip talks SPI3 unless told otherwise (fts_spi4_mode_set). */
static bool
st_spi4_mode_set(void)
{
    return st_write_reg(ST_ADDR_GPIO_DIR, 0x10) && st_write_reg(ST_ADDR_GPIO_PU, 0x02) &&
        st_write_reg(ST_ADDR_GPIO_CFG2, 0x07) && st_write_reg(ST_ADDR_GPIO_CFG0, 0x30) && st_write_reg(ST_ADDR_ICR, 0x02);
}

static bool
st_set_scan_mode(uint8_t mode, uint8_t settings)
{
    uint8_t cmd[3] = { ST_CMD_SCAN_MODE, mode, settings };

    return st_write(cmd, mode == 0x01 ? 2 : 3);
}

/*
 * Read one event and the rest of the FIFO in one go: the first read brings the event and, in its last byte,
 * how many follow (five bits); they come with a second FIFO read. COUNT is what was read.
 */
static bool
st_fifo_read(uint8_t *events, uint32_t *count)
{
    uint8_t cmd[1] = { ST_CMD_FIFO };
    uint8_t first[1 + ST_EVENT_SIZE];
    uint8_t more[1 + (ST_FIFO_DEPTH - 1) * ST_EVENT_SIZE];

    if (!st_frame(cmd, 1, first, sizeof first)) {
        return false;
    }
    memcpy(events, first + 1, ST_EVENT_SIZE);
    uint32_t rest = first[ST_EVENT_SIZE] & 0x1f;
    if (rest > ST_FIFO_DEPTH - 1) {
        rest = ST_FIFO_DEPTH - 1;
    }
    if (rest != 0) {
        uint32_t bytes = rest * ST_EVENT_SIZE + 1;
        if (!st_frame(cmd, 1, more, bytes)) {
            *count = 1;
            return false;
        }
        memcpy(events + ST_EVENT_SIZE, more + 1, rest * ST_EVENT_SIZE);
        *count = 1 + rest;
        return true;
    }
    *count = 1;
    return true;
}

static void
st_release_all(void)
{
    for (uint32_t id = 0; id < ST_CONTACTS; id++) {
        if (contact[id].down) {
            hakios_touch_post(HAKIOS_TOUCH_UP, id, contact[id].x, contact[id].y);
            contact[id].down = false;
        }
    }
}

static uint64_t last_event_us;
/* one finger-down session: events and the first and last poll that brought one (rate measured at the end) */
static struct { uint32_t events; uint64_t first_us, last_us; } sess;

static void
st_point(const uint8_t *e)
{
    uint32_t id = e[1] >> 4, type = e[1] & 0x0f;
    if (id >= ST_CONTACTS) {
        return;
    }
    if (type != ST_TOUCH_FINGER && type != ST_TOUCH_GLOVE && type != ST_TOUCH_PALM) {
        return;                         /* stylus, hover, invalid: fingers only */
    }
    uint32_t x = ((uint32_t)(e[3] & 0x0f) << 8) | e[2];
    uint32_t y = ((uint32_t)e[4] << 4) | (e[3] >> 4);
    if (x >= panel_x) { x = panel_x - 1; }
    if (y >= panel_y) { y = panel_y - 1; }
    uint32_t px = x * 65535u / (panel_x > 1 ? panel_x - 1 : 1);
    uint32_t py = y * 65535u / (panel_y > 1 ? panel_y - 1 : 1);
    if (flip & 1) { px = 65535 - px; }
    if (flip & 2) { py = 65535 - py; }
    if (!contact[id].down) {
        if (trace && seen.points < 40) {
            printf("stfts: finger %u DOWN at %u,%u\n", id, x, y);
        }
        hakios_touch_post(HAKIOS_TOUCH_DOWN, id, px, py);
    } else if (contact[id].x != px || contact[id].y != py) {
        hakios_touch_post(HAKIOS_TOUCH_MOVE, id, px, py);
    }
    contact[id].down = true;
    contact[id].x = px;
    contact[id].y = py;
    seen.points++;
}

static void
st_leave(const uint8_t *e)
{
    if (e[1] == 0xb5) {
        return;                         /* FOD release: no finger report */
    }
    uint32_t id = e[1] >> 4, type = e[1] & 0x0f;
    if (id >= ST_CONTACTS) {
        return;
    }
    if (type != ST_TOUCH_FINGER && type != ST_TOUCH_GLOVE && type != ST_TOUCH_PALM && type != 0x00) {
        return;
    }
    if (contact[id].down) {
        hakios_touch_post(HAKIOS_TOUCH_UP, id, contact[id].x, contact[id].y);
        contact[id].down = false;
    }
}

static unsigned error_logged;

/* One look at the controller's FIFO; false: the bus or the controller did not answer. */
static bool
st_poll(void)
{
    uint8_t events[ST_FIFO_DEPTH * ST_EVENT_SIZE];
    uint32_t count = 0;
    uint64_t now = now_us();

    seen.polls++;
    if (!st_fifo_read(events, &count)) {
        seen.bad++;
        if (seen.bad <= 4) {
            printf("stfts: FIFO read failed (transfers failed %u)\n", seen.transfers_failed);
        }
        if (count == 0) {
            if (now - last_event_us >= 250000 && (contact[0].down || contact[1].down || contact[2].down ||
                contact[3].down || contact[4].down || contact[5].down || contact[6].down || contact[7].down ||
                contact[8].down || contact[9].down)) {
                st_release_all();
                seen.lifts++;
                printf("stfts: nothing from the controller for 250 ms with a finger down: lifted\n");
            }
            return false;
        }
    }
    bool reported = false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = events + ST_EVENT_SIZE * i;
        if (e[0] == ST_EVT_NOEVENT) {
            if (i == 0 && count == 1) {
                break;                  /* the usual idle answer */
            }
            continue;
        }
        seen.events++;
        if (sess.events == 0) {
            sess.first_us = now;
        }
        sess.last_us = now;
        sess.events++;
        uint8_t hi = e[0] & 0xf0;
        if (hi == ST_EVT_ENTER || hi == ST_EVT_MOTION) {
            st_point(e);
            reported = true;
        } else if (hi == ST_EVT_LEAVE) {
            st_leave(e);
            reported = true;
        } else if (hi == ST_EVT_ERROR) {
            if (error_logged++ < 4) {
                printf("stfts: error event %02x %02x %02x %02x %02x %02x %02x %02x\n", e[0], e[1], e[2], e[3], e[4], e[5],
                    e[6], e[7]);
            }
        } else if (hi == ST_EVT_READY) {
            if (trace) {
                printf("stfts: controller ready event\n");
            }
        }
        /* status (echo, frame drop...), user reports and debug events: nothing to report as touches */
    }
    if (reported) {
        seen.reports++;
        last_event_us = now;
    } else if (last_event_us == 0) {
        last_event_us = now;            /* (an idle controller's first reply starts the lift clock) */
    }
    if (seen.bad == 0) {
        error_logged = 0;
    }
    uint32_t active = 0;
    for (uint32_t id = 0; id < ST_CONTACTS; id++) {
        active |= contact[id].down;
    }
    if (sess.events != 0 && active == 0) {
        uint64_t span = sess.last_us - sess.first_us;
        uint32_t rate = span != 0 ? (uint32_t)((uint64_t)(sess.events - 1) * 1000000u / span) : 0;

        printf("stfts: touch: %u events over %llu us (%u Hz), %u points so far\n", sess.events,
            (unsigned long long)span, rate, seen.points);
        sess.events = 0;
    }
    if (active && now - last_event_us >= 250000) {
        st_release_all();
        seen.lifts++;
        printf("stfts: no event for 250 ms with a finger down: lifted\n");
    }
    return true;
}

/* ---- supplies, reset and bring-up --------------------------------------------------------------- */

static bool
analog_on(void)
{
    if (WIRED->analog_enable >= 0) {
        gpio_output(PIN_AVDD, true, PULL_NONE, 2);
        printf("stfts: analog supply switched on by gpio%u\n", (unsigned)WIRED->analog_enable);
        return true;
    }
    if (WIRED->analog_supply == NULL) {
        return false;
    }
    return supply_on(WIRED->analog_supply, 3300, &analog_supply_at);
}

static void
analog_off(void)
{
    if (WIRED->analog_enable >= 0) {
        gpio_output(PIN_AVDD, false, PULL_NONE, 2);
    } else if (WIRED->analog_supply != NULL) {
        supply_off(WIRED->analog_supply, &analog_supply_at);
    }
}

/* The six pins as bring-up found them, before it changed any: what powering off configures them back to. */
#define PINS                    6
static unsigned pin_number[PINS];
static uint32_t pin_found_cfg[PINS], pin_found_io[PINS];
static bool pins_found;

static void
pins_record(void)
{
    const unsigned pins[PINS] = { PIN_DATA0, PIN_DATA1, PIN_CLK, PIN_CS, PIN_INT, PIN_RESET };

    for (unsigned i = 0; i < PINS; i++) {
        pin_number[i] = pins[i];
        pin_found_cfg[i] = rd(GPIO_CFG(pins[i]));
        pin_found_io[i] = rd(GPIO_IO(pins[i]));
    }
    __atomic_store_n(&pins_found, true, __ATOMIC_SEQ_CST);
}

static void
fts_power_off(void)
{
    uint32_t dropped = 0;

    for (unsigned i = 0; i < gcc_journal.count; i++) {
        dropped |= gcc_journal.entry[i].kind == CC_KIND_VOTE ? gcc_journal.entry[i].bit : 0;
    }
    if (!__atomic_load_n(&pins_found, __ATOMIC_SEQ_CST)) {
        return;
    }
    gpio_output(PIN_RESET, false, PULL_UP, 8);
    analog_off();
    supply_off(WIRED->io_supply, &io_supply_at);
    (void)hakios_cc_undo(&gcc_journal);
    for (unsigned i = 0; i < PINS; i++) {
        if (pin_number[i] != PIN_RESET) {
            wr(GPIO_IO(pin_number[i]), pin_found_io[i] & 2);    /* (the level first, as gpio_output()) */
        }
        wr(GPIO_CFG(pin_number[i]), pin_found_cfg[i]);
    }
    __atomic_store_n(&pins_found, false, __ATOMIC_SEQ_CST);
    printf("stfts: powered off: in reset, clock votes %#x dropped, pins as found\n", dropped);
}

static bool
st_wait_ready(void)
{
    uint8_t events[ST_FIFO_DEPTH * ST_EVENT_SIZE];
    uint64_t start = now_us();

    do {
        uint32_t count = 0;
        if (st_fifo_read(events, &count)) {
            for (uint32_t i = 0; i < count; i++) {
                const uint8_t *e = events + ST_EVENT_SIZE * i;
                if (e[0] == ST_EVT_READY) {
                    return true;
                }
            }
        }
        fts_sleep_ms(2);
    } while (now_us() - start < 100000);
    return false;
}

/* fts_system_reset: the reset pin low 10 ms, high, then the controller ready event in the FIFO (100 ms). */
static bool
st_system_reset(void)
{
    for (unsigned attempt = 0; attempt < 3 && !__atomic_load_n(&leaving, __ATOMIC_SEQ_CST); attempt++) {
        gpio_set(PIN_RESET, false);
        fts_sleep_ms(10);
        gpio_set(PIN_RESET, true);
        if (st_wait_ready()) {
            return true;
        }
    }
    return false;
}

static bool
st_probe(void)
{
    uint8_t id[2] = { 0, 0 };

    for (unsigned attempt = 0; attempt < 3 && !__atomic_load_n(&leaving, __ATOMIC_SEQ_CST); attempt++) {
        if (st_read_reg(ST_ADDR_DCHIP_ID, id, 2) && id[0] == ST_DCHIP_ID_0 && id[1] == ST_DCHIP_ID_1) {
            printf("stfts: FTM5 chip ID 0x%02x%02x, firmware in flash, SPI mode 0, %u Hz requested\n", id[1], id[0], spi_hz);
            if (!st_set_scan_mode(ST_SCAN_ACTIVE, 0x00)) {
                printf("stfts: scan mode off failed\n");
                return false;
            }
            fts_sleep_ms(50);           /* WAIT_AFTER_SENSEOFF */
            if (!st_set_scan_mode(ST_SCAN_ACTIVE, ST_ACTIVE_MS)) {
                printf("stfts: scan mode active failed\n");
                return false;
            }
            fts_sleep_ms(10);
            uint8_t drain[ST_FIFO_DEPTH * ST_EVENT_SIZE];
            uint32_t n = 0;
            (void)st_fifo_read(drain, &n);
            return true;
        }
        fts_sleep_ms(10);
    }
    printf("stfts: no FTM5 chip ID (read 0x%02x 0x%02x, wanted 0x36 0x39)\n", id[0], id[1]);
    return false;
}

static bool
fts_bring_up(void)
{
    printf("stfts: serial engine at %#x; reset gpio%u, IRQ gpio%u; supplies %s%s%u\n", WIRED->serial_engine, PIN_RESET,
        PIN_INT, WIRED->io_supply, WIRED->analog_enable >= 0 ? " and gpio" : " and ", WIRED->analog_enable >= 0 ?
        (unsigned)WIRED->analog_enable : 0);
    pins_record();
    gpio_output(PIN_RESET, false, PULL_UP, 8);
    gpio_configure(PIN_INT, 0, PULL_UP, 8, false);
    fts_sleep_ms(1);
    if (!supply_on(WIRED->io_supply, 1800, &io_supply_at)) { return false; }
    fts_sleep_ms(1);
    if (!analog_on()) { return false; }
    fts_sleep_ms(15);
    const char *problem = "SPI clocks unavailable";
    if (clocks_on(spi_hz)) {
        printf("stfts: GENI firmware %#x, interface %#x, parameters %#x\n", rd(GENI_FW_REVISION_RO), rd(GENI_IF_DISABLE_RO),
            rd(SE_HW_PARAM_0));
        problem = geni_spi_init(spi_hz);
    }
    if (problem == NULL) {
        gpio_configure(PIN_DATA0, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
        gpio_configure(PIN_DATA1, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
        gpio_configure(PIN_CLK, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
        gpio_configure(PIN_CS, PIN_FUNCTION_SPI, PULL_NONE, 6, false);
        spi_transfer = geni_transfer;
        uint32_t divider = (rd(GENI_SER_M_CLK_CFG) >> 4) & 0xfff;
        printf("stfts: source %u Hz, select %u, divider %u, actual SPI %u Hz\n", se_source_hz, se_clock_select, divider,
            divider ? se_source_hz / divider : 0);
        bool ready = st_system_reset();
        if (!ready) {
            printf("stfts: reset did not bring a controller ready event; trying SPI4 mode set\n");
            if (st_spi4_mode_set() && st_system_reset()) {
                ready = true;
            }
        }
        if (ready && st_probe()) {
            return true;
        }
    } else {
        printf("stfts: %s; trying GPIO SPI mode 0\n", problem);
    }
    spi_transfer = fts_bitbang_transfer;
    fts_bitbang_init();
    if (st_system_reset() && st_probe()) {
        printf("stfts: GPIO SPI ready: MISO gpio%u, MOSI gpio%u, CLK gpio%u, CS gpio%u\n", bitbang_in, bitbang_out, PIN_CLK,
            PIN_CS);
        return true;
    }
    gpio_set(PIN_CS, true);
    return false;
}

static bool looking_only;              /* touchscreen=-1 */

static void
fts_look(void)
{
    printf("stfts: as found (touchscreen=-1: looking only): votes %#x, clocks %#x %#x %#x, rate cfg %#x dfs %#x; pins"
        " cs/clk/data0/data1 cfg %#x %#x %#x %#x, reset %#x/%u, int %#x/%u\n", rd(GCC_VOTE), rd(GCC_QUP_M_AHB_CBCR),
        rd(GCC_QUP_S_AHB_CBCR), rd(GCC_SE_CBCR), rd(GCC_SE_CFG), rd(GCC_SE_DFSR), rd(GPIO_CFG(PIN_CS)), rd(GPIO_CFG(PIN_CLK)),
        rd(GPIO_CFG(PIN_DATA0)), rd(GPIO_CFG(PIN_DATA1)), rd(GPIO_CFG(PIN_RESET)), rd(GPIO_IO(PIN_RESET)),
        rd(GPIO_CFG(PIN_INT)), rd(GPIO_IO(PIN_INT)));
    printf("stfts: touchscreen=-1: nothing powered, configured or sent\n");
}

static bool
fts_begin(void)
{
    __atomic_store_n(&busy, true, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&leaving, __ATOMIC_SEQ_CST)) {
        __atomic_store_n(&busy, false, __ATOMIC_SEQ_CST);
        return false;
    }
    return true;
}

static void
fts_done(void)
{
    __atomic_store_n(&busy, false, __ATOMIC_SEQ_CST);
}

static void
st_thread(__unused void *parameter, __unused wait_result_t result)
{
    tlmm = ml_io_map(TLMM_PHYS, TLMM_SIZE);
    gcc = ml_io_map(GCC_PHYS, GCC_SIZE);
    if (looking_only) {
        if (tlmm && gcc) { fts_look(); }
        thread_terminate(current_thread());
        return;
    }
    se = ml_io_map(SE_PHYS, SE_SIZE);
    rsc = ml_io_map(RSC_PHYS, RSC_SIZE);
    cmd_db = ml_io_map_wcomb(CMD_DB_PHYS, CMD_DB_SIZE);
    if (!fts_begin()) {
        thread_terminate(current_thread());
        return;
    }
    if (!tlmm || !gcc || !se || !rsc || !cmd_db || !fts_bring_up()) {
        printf("stfts: touchscreen unavailable\n");
        fts_power_off();
        fts_done();
        thread_terminate(current_thread());
        return;
    }
    fts_done();
    printf("stfts: touchscreen ready, %ux%u, ten contacts; polling FIFO at 250 Hz while touched\n", panel_x, panel_y);
    last_event_us = now_us();
    unsigned failures = 0, resets = 0;
    for (unsigned tick = 1; fts_begin(); tick++) {
        bool pending = !gpio_get(PIN_INT), active = false;
        for (uint32_t id = 0; id < ST_CONTACTS; id++) {
            active |= contact[id].down;
        }
        bool ok = true;
        if (pending || active || tick % 32 == 0) {
            ok = st_poll();
            if (ok) {
                failures = 0;
            } else if (++failures >= 125) {
                st_release_all();
                printf("stfts: %u consecutive failed FIFO reads; previous recoveries %u/3\n", failures, resets);
                if (resets++ >= 3 || !st_system_reset() || !st_probe()) {
                    fts_done();
                    printf("stfts: stopped after repeated controller errors\n");
                    fts_power_off();
                    break;
                }
                failures = 0;
            }
        }
        fts_done();
        if (tick % 8000 == 0) {
            printf("stfts: polls %u, events %u, points %u, reports %u, failed reads %u, SPI failures %u, lifts %u, IRQ %s\n",
                seen.polls, seen.events, seen.points, seen.reports, seen.bad, seen.transfers_failed, seen.lifts,
                pending ? "low" : "high");
        }
        fts_sleep_ms(pending || active ? 2 : 4);
    }
    thread_terminate(current_thread());
}

void
hakios_stfts_init(void)
{
    int32_t enabled = 0;
    thread_t thread;

    if (!PE_parse_boot_argn("touchscreen", &enabled, sizeof(enabled)) || !enabled) { return; }
    looking_only = enabled == -1;
    if (hakios_board()->pins.tlmm == 0 || hakios_board()->clocks.gcc == 0 || hakios_board()->rpmh.cmd_db == 0) {
        printf("stfts: disabled: the SoC file does not say where the pins, the clock controller and RPMh are\n");
        return;
    }
    if (WIRED->serial_engine == 0 || WIRED->io_supply == NULL ||
        (WIRED->analog_supply == NULL && WIRED->analog_enable < 0)) {
        printf("stfts: disabled: the board file does not say how the controller is wired (touch { }, with analog_supply or analog_enable)\n");
        return;
    }
    panel_x = WIRED->max_x != 0 ? WIRED->max_x : ST_MAX_X;
    panel_y = WIRED->max_y != 0 ? WIRED->max_y : ST_MAX_Y;
    if (panel_x > ST_COORDINATE_MAX || panel_y > ST_COORDINATE_MAX) {
        printf("stfts: disabled: touch { } coordinates %u x %u are more than a report can say (%u)\n", panel_x, panel_y,
            ST_COORDINATE_MAX);
        return;
    }
    PE_parse_boot_argn("touch_flip", &flip, sizeof(flip));
    PE_parse_boot_argn("stfts_trace", &trace, sizeof(trace));
    PE_parse_boot_argn("fts_spi_hz", &spi_hz, sizeof(spi_hz));
    if (spi_hz < 1000000 || spi_hz > 12000000) {
        printf("stfts: invalid fts_spi_hz=%u (allowed 1..12 MHz)\n", spi_hz);
        return;
    }
    if (kernel_thread_start(st_thread, NULL, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    } else {
        printf("stfts: cannot start touchscreen thread\n");
    }
}

void
hakios_stfts_quiesce(void)
{
    __atomic_store_n(&leaving, true, __ATOMIC_SEQ_CST);
    for (unsigned i = 0; i < 100 && __atomic_load_n(&busy, __ATOMIC_SEQ_CST); i++) {
        spin_us(1000);
    }
    if (!__atomic_load_n(&pins_found, __ATOMIC_SEQ_CST)) {
        return;
    }
    if (__atomic_load_n(&in_transfer, __ATOMIC_SEQ_CST)) {
        if (spi_transfer == geni_transfer) {
            printf("stfts: at the run's end: a transfer cut off: the serial engine's command cancelled\n");
            geni_recover();
        } else {
            printf("stfts: at the run's end: a transfer cut off: chip select raised\n");
            gpio_set(PIN_CS, true);
        }
    }
    fts_power_off();
}
