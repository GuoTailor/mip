/*
 * mars (Xiaomi 11 Pro, SM8350): the battery state as the loader's Qualcomm UEFI charger stack
 * measures it.
 *
 * Qualcomm's charger firmware (QcomChargerDxeLA, ChargerExDxe, PmicGlinkDxe) stays a UEFI client
 * while XNU runs on another core, and the loader on core 0 is the one that may call it. With
 * battery=1 in the payload's command line the loader opens the charger path, queries battery
 * presence, voltage, state of charge, current and temperature every five seconds, and shares the
 * result in a fixed page at battery_shared_pa= (struct loader_battery in
 * xnuloader/loader_02_platform_cpu_ufs_survey.inc). This driver only reads that page and hands
 * the readings to annibale_battery_report(), which fills the kern.annibale.battery_* sysctls and
 * the AnnibaleBattery IOPMPowerSource that powerd and batteryintelligenced read. The loader
 * keeps ownership of all charger and gauge hardware; no register is written here.
 *
 * Two things about the firmware's answer:
 *  - Its state_of_charge word is a value from when its charger library started (15% seen while
 *    the cell stood near 4.0 V), not a live gauge reading. The charge is therefore also judged
 *    from the open-circuit voltage, compensated for the current's drop in the cell's resistance,
 *    and the firmware's figure is used only when it agrees with that (the same reasoning as the
 *    Xiaomi ports' battery_core OCV table). Constants below are fitted to mars's cell: the
 *    measured samples 4005 mV at -177 mA (charging) and 3889 mV at +558 mA (discharging) give
 *    the same 3977 mV open-circuit voltage at the ~54% Android reported.
 *  - Its current is the firmware's way round: positive while the cell gives charge out and
 *    negative while it takes charge in (the reverse of iOS's IOPMPowerSource current). It is
 *    negated for the published state, and charging is decided from it rather than the loader's
 *    plugged-and-not-full hint: on a computer's port the phone can draw more than the port gives.
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <mach/vm_param.h>
#include <pexpert/pexpert.h>
#include <sys/annibale_input.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <vm/memory_types.h>

extern vm_offset_t ml_io_map_unmappable(vm_offset_t phys_addr, vm_size_t size, unsigned int flags);
extern bool AnnibaleSMCStart(void);                            /* iokit/Kernel/AnnibaleSMC.cpp */
extern bool AnnibaleBatteryStart(void);                        /* iokit/Kernel/AnnibaleBattery.cpp */
extern void annibale_battery_report(const struct annibale_battery_state *state);

#define MARS_BATTERY_MAGIC      0x21545441424e4e41ULL  /* "ANNBATT!" */
#define MARS_BATTERY_VERSION    1u
#define MARS_BATTERY_VALID            (1u << 0)
#define MARS_BATTERY_PRESENT          (1u << 1)
#define MARS_BATTERY_CHARGER_PRESENT  (1u << 2)
#define MARS_BATTERY_VOLTAGE_VALID    (1u << 3)
#define MARS_BATTERY_CHARGING         (1u << 4)   /* loaded: charger present and SOC under 100 */
#define MARS_BATTERY_SOC_ESTIMATED    (1u << 5)
#define MARS_BATTERY_PAGE       4096u
#define MARS_BATTERY_POLL_MS    500u

/* The loader's shared battery page; layout repeated from xnuloader/loader_02_...inc. */
struct mars_loader_battery {
	uint64_t magic;
	uint32_t version, size;
	volatile uint32_t sequence;
	uint32_t flags;
	int32_t  soc_percent;
	int32_t  voltage_mv;
	int32_t  current_ma;
	int32_t  temperature_c;
	uint32_t charger_action;
	uint32_t polls, failures;
	uint32_t reserved;
};

struct mars_battery_snapshot {
	uint32_t sequence, flags;
	int32_t  soc_percent, voltage_mv, current_ma, temperature_c;
	uint32_t charger_action, polls, failures;
};

/*
 * The cell: open-circuit voltage at a charge in tenths of a percent, and its resistance. The
 * table is anchored at 3977 mV (54% from the two samples above) and spread like the 4.4-4.45 V
 * Xiaomi cell of the reference battery_core table.
 */
#define MARS_BATTERY_R_MOHM      158
#define MARS_BATTERY_AGREE_TENTHS 150   /* believe the firmware's SOC within 15 points of the OCV's */
#define MARS_BATTERY_GAINING_MA  (-20)  /* firmware current below this is charge flowing into the cell */
#define MARS_BATTERY_MOST_MA     20000  /* beyond this the firmware's current is not a current */
#define MARS_BATTERY_STEP_TENTHS 10     /* shown moves at most 1.0% per five-second sample ... */
#define MARS_BATTERY_FAR_TENTHS  100    /* ... 3.0% when it is this far off */
#define MARS_BATTERY_FAR_STEP    30
#define MARS_BATTERY_OCV_FILTER_DIV 4   /* the open-circuit voltage is a quarter of the way to each sample */

static const struct {
	int32_t mv, tenths;
} mars_battery_ocv[] = {
	{ 3400, 0 }, { 3500, 20 }, { 3600, 50 }, { 3690, 100 }, { 3740, 150 },
	{ 3770, 200 }, { 3800, 300 }, { 3840, 400 }, { 3885, 450 }, { 3940, 500 },
	{ 3977, 540 }, { 4010, 580 }, { 4050, 630 }, { 4100, 720 }, { 4180, 820 },
	{ 4260, 900 }, { 4340, 960 }, { 4400, 1000 },
};

static struct {
	volatile const struct mars_loader_battery *page;
	int shown_tenths;               /* what is published, tenths of a degree: -1 before first */
	int filtered_ocv_mv;            /* the cell's open-circuit voltage, smoothed over samples */
} mars_battery = { .shown_tenths = -1, .filtered_ocv_mv = -1 };

/* Last loader answers, kept for diagnostics beside the battery_* sysctls. */
static int mars_loader_flags = -1, mars_loader_action = -1;
static int mars_loader_polls, mars_loader_failures;
static int mars_loader_soc = -1, mars_loader_current_ma;

SYSCTL_DECL(_kern_annibale);
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_flags, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_flags, 0, "mars loader battery flags (bit 0 valid, 1 present, 2 charger, 3 voltage, 4 charging, 5 SOC estimated)");
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_action, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_action, 0, "mars loader last Qualcomm charger action");
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_polls, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_polls, 0, "mars loader charger polls since boot");
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_failures, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_failures, 0, "mars loader charger polls without a valid sample");
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_soc, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_soc, 0, "mars loader firmware state of charge, before the voltage check");
SYSCTL_INT(_kern_annibale, OID_AUTO, battery_loader_current_ma, CTLFLAG_RD | CTLFLAG_LOCKED,
    &mars_loader_current_ma, 0, "mars loader firmware current, positive out of the cell");

/* One consistent copy of the loader's page: the loader bumps sequence around every update. */
static bool
mars_battery_snapshot(struct mars_battery_snapshot *out)
{
	volatile const struct mars_loader_battery *page = mars_battery.page;

	for (unsigned tries = 0; tries < 16; tries++) {
		uint32_t seq = page->sequence;

		if ((seq & 1u) != 0) {
			continue;
		}
		struct mars_battery_snapshot snap;
		snap.sequence = seq;
		snap.flags = page->flags;
		snap.soc_percent = page->soc_percent;
		snap.voltage_mv = page->voltage_mv;
		snap.current_ma = page->current_ma;
		snap.temperature_c = page->temperature_c;
		snap.charger_action = page->charger_action;
		snap.polls = page->polls;
		snap.failures = page->failures;
		__asm__ volatile("dsb sy" ::: "memory");
		if (page->sequence == seq) {
			*out = snap;
			return true;
		}
	}
	return false;
}

static int
mars_battery_tenths_at(int ocv_mv)
{
	const unsigned count = sizeof(mars_battery_ocv) / sizeof(mars_battery_ocv[0]);

	if (ocv_mv <= mars_battery_ocv[0].mv) {
		return 0;
	}
	for (unsigned i = 1; i < count; i++) {
		if (ocv_mv < mars_battery_ocv[i].mv) {
			int dm = mars_battery_ocv[i].mv - mars_battery_ocv[i - 1].mv;
			int dt = mars_battery_ocv[i].tenths - mars_battery_ocv[i - 1].tenths;

			return mars_battery_ocv[i - 1].tenths +
			    (ocv_mv - mars_battery_ocv[i - 1].mv) * dt / dm;
		}
	}
	return 1000;
}

/*
 * The estimated charge in tenths: the firmware's when it agrees with the voltage's, else the voltage's.
 * The open-circuit voltage is smoothed over samples: the firmware's voltage and current words are not
 * read at one instant, and a load step makes a single sample's resistance drop jitter by tens of
 * millivolts. The resistance constant is large enough to cancel the cell's sag under load.
 */
static int
mars_battery_estimate_tenths(int gauge_percent, bool gauge_estimated, int mv, int discharge_ma,
    int *filtered_ocv_mv)
{
	int ocv, from_voltage;

	if (mv < 2500 || mv > 5000) {
		return gauge_percent * 10;
	}
	ocv = mv + discharge_ma * MARS_BATTERY_R_MOHM / 1000;
	if (ocv < 2500) {
		ocv = 2500;
	} else if (ocv > 5000) {
		ocv = 5000;
	}
	if (*filtered_ocv_mv < 0) {
		*filtered_ocv_mv = ocv;
	} else {
		*filtered_ocv_mv += (ocv - *filtered_ocv_mv) / MARS_BATTERY_OCV_FILTER_DIV;
	}
	from_voltage = mars_battery_tenths_at(*filtered_ocv_mv);
	if (gauge_estimated || gauge_percent < 0) {
		return from_voltage;
	}
	return gauge_percent * 10 - from_voltage <= MARS_BATTERY_AGREE_TENTHS &&
	    from_voltage - gauge_percent * 10 <= MARS_BATTERY_AGREE_TENTHS ? gauge_percent * 10 : from_voltage;
}

/* Move shown toward estimate by at most 1% a sample (3% when far off), either way. */
static int
mars_battery_shown(int shown, int estimate)
{
	int gap;

	if (shown < 0) {
		return estimate;
	}
	gap = estimate - shown;
	if (gap > MARS_BATTERY_FAR_TENTHS || -gap > MARS_BATTERY_FAR_TENTHS) {
		return shown + (gap > 0 ? MARS_BATTERY_FAR_STEP : -MARS_BATTERY_FAR_STEP);
	}
	if (gap > MARS_BATTERY_STEP_TENTHS) {
		return shown + MARS_BATTERY_STEP_TENTHS;
	}
	if (gap < -MARS_BATTERY_STEP_TENTHS) {
		return shown - MARS_BATTERY_STEP_TENTHS;
	}
	return estimate;
}

/* Convert the loader's readings to the state AnnibaleBattery and the battery_* sysctls take. */
static void
mars_battery_publish(const struct mars_battery_snapshot *snap, struct annibale_battery_state *state)
{
	int mv = (snap->flags & MARS_BATTERY_VOLTAGE_VALID) != 0 ? snap->voltage_mv : -1;
	int discharge_ma = snap->current_ma;
	int temp_c = snap->temperature_c;
	int shown;
	bool external, gaining;

	if (discharge_ma < -MARS_BATTERY_MOST_MA || discharge_ma > MARS_BATTERY_MOST_MA) {
		discharge_ma = 0;
	}
	if (temp_c < -40 || temp_c > 100) {
		temp_c = -273;
	}
	external = (snap->flags & MARS_BATTERY_CHARGER_PRESENT) != 0;
	gaining = external && discharge_ma < MARS_BATTERY_GAINING_MA;
	shown = mars_battery_shown(mars_battery.shown_tenths,
	    mars_battery_estimate_tenths(snap->soc_percent,
	        (snap->flags & MARS_BATTERY_SOC_ESTIMATED) != 0, mv, discharge_ma,
	        &mars_battery.filtered_ocv_mv));
	mars_battery.shown_tenths = shown;

	bzero(state, sizeof(*state));
	state->size = sizeof(*state);
	state->percent_hundredths = shown * 10;
	state->voltage_uv = mv > 0 ? mv * 1000 : 0;
	state->current_ua = -discharge_ma * 1000;   /* iOS: more than 0 while the cell takes charge */
	state->temperature_hundredths = temp_c == -273 ? -27300 : temp_c * 100;
	state->present = (snap->flags & (MARS_BATTERY_PRESENT | MARS_BATTERY_VALID)) != 0 ? 1 : 0;
	state->external = external ? 1 : 0;
	state->status = !external ? 2 : gaining ? 1 : shown >= 1000 ? 4 : 3;
	if (external) {
		state->usb_type = (discharge_ma >= -500 && discharge_ma <= 500) ? 1 : 2;
		state->usb_voltage_uv = 5000000;
		state->usb_current_ua = state->usb_type == 1 ? 500000 : 2000000;
	}
}

static void
mars_battery_thread(__unused void *parameter, __unused wait_result_t result)
{
	struct mars_battery_snapshot snap;
	uint32_t last_sequence = 0;
	int last_flags = -1, last_status = -1, last_soc = -1;
	bool have_sequence = false, said_wait = false;

	for (;;) {
		memset(&snap, 0, sizeof(snap));
		if (!mars_battery_snapshot(&snap)) {
			mars_loader_failures++;
		} else {
			mars_loader_flags = (int)snap.flags;
			mars_loader_action = (int)snap.charger_action;
			mars_loader_polls = (int)snap.polls;
			mars_loader_failures = (int)snap.failures;
			mars_loader_soc = snap.soc_percent;
			mars_loader_current_ma = snap.current_ma;
			if (!have_sequence || snap.sequence != last_sequence) {
				have_sequence = true;
				last_sequence = snap.sequence;
				if ((snap.flags & MARS_BATTERY_VALID) != 0) {
					struct annibale_battery_state state;

					mars_battery_publish(&snap, &state);
					annibale_battery_report(&state);
					if ((int)snap.flags != last_flags || state.status != last_status ||
					    state.percent_hundredths / 100 != last_soc) {
						last_flags = (int)snap.flags;
						last_status = state.status;
						last_soc = state.percent_hundredths / 100;
						printf("battery: mars loader flags=%#x SOC=%d%% (fw %d%%) V=%d mV I=%d mA "
						    "T=%d C action=%#x status=%d (polls %u failures %u)\n",
						    snap.flags, state.percent_hundredths / 100, snap.soc_percent,
						    state.voltage_uv / 1000, state.current_ua / 1000,
						    state.temperature_hundredths == -27300 ? -273 : state.temperature_hundredths / 100,
						    snap.charger_action, state.status, snap.polls, snap.failures);
					}
				} else if (!said_wait) {
					said_wait = true;
					printf("battery: mars loader has no valid sample yet (flags %#x polls %u failures %u)\n",
					    snap.flags, snap.polls, snap.failures);
				}
			}
		}
		delay_for_interval(MARS_BATTERY_POLL_MS, NSEC_PER_MSEC);
	}
}

void annibale_battery_mars_init(void);

void
annibale_battery_mars_init(void)
{
	uint64_t pa = 0;
	uint32_t enabled = 0;
	vm_offset_t base;
	vm_size_t size;
	unsigned offset;
	thread_t thread;

	/* batteryintelligenced aborts without an AppleSMC service to enumerate keys from, and again
	 * when its first XPC activity finds no IOPMPowerSource (readings start seconds later). */
	if (!AnnibaleSMCStart()) {
		printf("battery: the AppleSMC stub failed to register\n");
	}
	if (!AnnibaleBatteryStart()) {
		printf("battery: the power source service failed to register\n");
	}
	if (!PE_parse_boot_argn("battery", &enabled, sizeof(enabled)) || !enabled) {
		return;
	}
	if (!PE_parse_boot_argn("battery_shared_pa", &pa, sizeof(pa)) || pa == 0) {
		printf("battery: mars: no battery_shared_pa= from the loader (battery=1 not seen by the loader?)\n");
		return;
	}
	offset = (unsigned)(pa & (MARS_BATTERY_PAGE - 1));
	size = (vm_size_t)((offset + sizeof(struct mars_loader_battery) + MARS_BATTERY_PAGE - 1) &
	    ~(uint64_t)(MARS_BATTERY_PAGE - 1));
	base = ml_io_map_unmappable((vm_offset_t)(pa - offset), size, VM_WIMG_WCOMB);
	if (base == 0) {
		printf("battery: mars: cannot map the loader's battery page at %#llx\n", (unsigned long long)pa);
		return;
	}
	mars_battery.page = (volatile const struct mars_loader_battery *)(base + offset);
	uint64_t magic = mars_battery.page->magic;
	uint32_t page_version = mars_battery.page->version;
	uint32_t reported_size = mars_battery.page->size;
	if (magic != MARS_BATTERY_MAGIC || page_version != MARS_BATTERY_VERSION ||
	    reported_size != sizeof(struct mars_loader_battery)) {
		printf("battery: mars: page at %#llx is not a loader battery page (magic %#llx version %u size %u)\n",
		    (unsigned long long)pa, (unsigned long long)magic, page_version, reported_size);
		mars_battery.page = NULL;
		return;
	}
	printf("battery: mars loader battery page at %#llx\n", (unsigned long long)pa);
	if (kernel_thread_start(mars_battery_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	} else {
		printf("battery: mars: cannot start the battery reader thread\n");
	}
}
