/*
 * The GPU's speed by its load and its heat (bsd/dev/board/adreno.c, boot-arg gpu_gov=1).
 *
 * The board's gpu { } gives the speed steps (SM8350 / Adreno 660: ten, 315 to 840 MHz, each with
 * the supply level the GMU's table names). The driver asks the GMU for one step at a time with
 * its HFI vote; the GMU's own power counter (XOCLK0, counting 19.2 MHz ticks the 3D core is busy)
 * says how much of each look the core worked. This thread turns that into a step:
 *
 *  - the needed speed is the current one scaled by the load, with room to spare:
 *      need = current_khz * busy / target_pct            (busy in permille, target_pct in %)
 *    and the lowest step at or above `need` is wanted; at `up_pct` or more the top allowed step
 *    is wanted at once, and a lower want is taken one step a tick after it has held for
 *    `down_ms`. Idle falls to the floor (315 MHz), so a static lock screen leaves the GPU at
 *    its lowest clock instead of a fixed 778 or 840 MHz.
 *  - the top allowed step is cut by the GPU's own two TSENS sensors: one step a second at or
 *    above `gpu_trip` (default 85.0 C), one back every two seconds below `gpu_clear` (80.0 C),
 *    and the floor at once at `gpu_critical` (95.0 C) or with no reading. The battery's
 *    temperature caps it too: at 42 C to 608 MHz (step 5), at 45 C to the floor, with 2 C of
 *    hysteresis (40 / 43 C).
 *  - a vote the GMU refuses leaves the step as it was and is said once; the next look asks again.
 *
 * Boot-args: gpu_gov=0 fixed at adreno_speed= (the old behaviour); gpu_floor=N (1);
 * gpu_target_pct=65 gpu_up_pct=85 gpu_down_ms=200; gpu_trip=850 gpu_clear=800 gpu_critical=950
 * (tenths of a degree).
 *
 * Sysctl kern.hakios: gpu_speed_mhz, gpu_speed_index, gpu_speed_max_mhz, gpu_speed_min_mhz,
 * gpu_speed_changes, gpu_busy_permille, gpu_temp_c, gpu_temp2_c, gpu_thermal_limit_mhz.
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/board/input.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include "kernel.h"
#include "board.h"
#include "adreno_gov.h"
#include "log.h"
#include "thermal_core.h"
#include "time.h"

HAKIOS_DEFINE_SAY(true)
#define printf say

extern void hakios_tl(const char *format, ...) __printflike(1, 2);

#define GOV_TICK_MS             20
#define GOV_DOWN_MS             200
#define GOV_TARGET_PCT          65
#define GOV_UP_PCT              85
#define GOV_TRIP_TENTHS         850
#define GOV_CLEAR_TENTHS        800
#define GOV_CRITICAL_TENTHS     950
#define GOV_WARM_C              42
#define GOV_HOT_C               45
#define GOV_WARM_REL_C          40
#define GOV_HOT_REL_C           43
#define GOV_WARM_STEP           5               /* 608 MHz on SM8350 */

static volatile int gov_stop, gov_running;
static bool gov_started;
static uint32_t gov_floor = 1, gov_max = 1, gov_limit = 1, gov_current = 1;
static uint32_t gov_target_pct = GOV_TARGET_PCT, gov_up_permille = GOV_UP_PCT * 10;
static uint32_t gov_down_ticks = GOV_DOWN_MS / GOV_TICK_MS;
static int32_t gov_trip = GOV_TRIP_TENTHS, gov_clear = GOV_CLEAR_TENTHS, gov_critical = GOV_CRITICAL_TENTHS;

/* what the sysctls read (updated by the thread; a word's race is harmless) */
static uint32_t gov_mhz, gov_max_mhz, gov_min_mhz, gov_changes, gov_busy_permille, gov_limit_mhz;
static int gov_temp_c = -273, gov_temp2_c = -273;

SYSCTL_DECL(_kern_hakios);
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_speed_mhz, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_mhz, 0,
    "the GPU's 3D core clock asked for now, in MHz");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_speed_index, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_current, 0,
    "the GPU speed step asked for now (1 is the slowest)");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_speed_max_mhz, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_max_mhz, 0,
    "the highest GPU speed this boot may ask for, in MHz");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_speed_min_mhz, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_min_mhz, 0,
    "the lowest GPU speed step, in MHz");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_speed_changes, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_changes, 0,
    "how many times the GPU speed was changed");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_busy_permille, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_busy_permille, 0,
    "the GPU's load over the last look, in thousandths");
SYSCTL_INT(_kern_hakios, OID_AUTO, gpu_temp_c, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_temp_c, 0,
    "the GPU's hottest sensor, in Celsius (-273: no reading)");
SYSCTL_INT(_kern_hakios, OID_AUTO, gpu_temp2_c, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_temp2_c, 0,
    "the GPU's second sensor, in Celsius (-273: no reading)");
SYSCTL_UINT(_kern_hakios, OID_AUTO, gpu_thermal_limit_mhz, CTLFLAG_RD | CTLFLAG_LOCKED, &gov_limit_mhz, 0,
    "the highest GPU speed the thermal cap allows now, in MHz");

static uint32_t
speed_khz(uint32_t index)
{
	return hakios_adreno_speed_khz(index);
}

static int
temp_celsius(int32_t tenths)
{
	return tenths == TH_NONE ? -273 : (tenths + (tenths >= 0 ? 5 : -5)) / 10;
}

static void
gov_set_limit(uint32_t limit)
{
	uint32_t top = gov_max < hakios_adreno_speed_count() ? gov_max : hakios_adreno_speed_count() - 1;

	if (limit < 1) {
		limit = 1;
	}
	if (limit > top) {
		limit = top;
	}
	if (limit != gov_limit) {
		gov_limit = limit;
		gov_limit_mhz = speed_khz(limit) / 1000;
	}
}

static void
gov_thread(__unused void *arg, __unused wait_result_t result)
{
	uint64_t prev_ns, prev_ticks;
	uint32_t ticks = 0, thermal_ticks = 0, cool_ticks = 0, low_ticks = 0, batt_state = 0, busy = 0;

	absolutetime_to_nanoseconds(mach_absolute_time(), &prev_ns);
	prev_ticks = hakios_adreno_busy_ticks();
	while (!os_atomic_load(&gov_stop, relaxed)) {
		int32_t temp, temp2 = TH_NONE;
		uint32_t want, max_allowed, floor_allowed, batt_limit, old;
		uint64_t now_ns, busy_ns, need_khz, now_ticks;
		int batt;

		delay_for_interval(GOV_TICK_MS, NSEC_PER_MSEC);
		if (os_atomic_load(&gov_stop, relaxed)) {
			break;
		}
		absolutetime_to_nanoseconds(mach_absolute_time(), &now_ns);
		now_ticks = hakios_adreno_busy_ticks();
		if (now_ns > prev_ns && now_ticks >= prev_ticks) {
			uint64_t dticks = now_ticks - prev_ticks, dns = now_ns - prev_ns;

			/* 19.2 MHz ticks to nanoseconds: ticks * 1000 / 19.2 = ticks * 10000 / 192 */
			busy_ns = dticks * 10000 / 192;
			busy = busy_ns >= dns ? 1000 : (uint32_t)(busy_ns * 1000 / dns);
			if (ticks == 0) {
				gov_busy_permille = busy;
			} else {
				busy = (gov_busy_permille * 3 + busy) / 4;
				gov_busy_permille = busy;
			}
		}
		prev_ns = now_ns;
		prev_ticks = now_ticks;

		temp = hakios_adreno_gpu_tenths(&temp2);
		gov_temp_c = temp_celsius(temp);
		gov_temp2_c = temp_celsius(temp2);

		/* the GPU's thermal cap: the floor at once at the critical reading or none, otherwise a step a second */
		if (temp == TH_NONE || temp >= gov_critical) {
			gov_set_limit(1);
			cool_ticks = 0;
			thermal_ticks = 0;
		} else if (++thermal_ticks >= 1000 / GOV_TICK_MS) {
			thermal_ticks = 0;
			if (temp >= gov_trip && gov_limit > 1) {
				gov_set_limit(gov_limit - 1);
				cool_ticks = 0;
			} else if (temp < gov_clear && gov_limit < gov_max) {
				if (++cool_ticks >= 2) {
					gov_set_limit(gov_limit + 1);
					cool_ticks = 0;
				}
			} else {
				cool_ticks = 0;
			}
		}

		/* the battery's guard, with 2 C of hysteresis */
		batt = hakios_battery_temperature();
		if (batt > -100) {
			if (batt >= GOV_HOT_C) {
				batt_state = 2;
			} else if (batt >= GOV_WARM_C) {
				if (batt_state != 2 || batt >= GOV_HOT_REL_C) {
					batt_state = 1;
				}
			} else if (batt < GOV_WARM_REL_C) {
				batt_state = 0;
			} else if (batt_state == 2 && batt < GOV_HOT_REL_C) {
				batt_state = 1;
			}
		}
		batt_limit = batt_state == 2 ? 1u : batt_state == 1 ? MIN(gov_max, (uint32_t)GOV_WARM_STEP) : gov_max;

		max_allowed = MIN(gov_max, MIN(gov_limit, batt_limit));
		if (max_allowed < 1) {
			max_allowed = 1;
		}
		floor_allowed = MIN(gov_floor, max_allowed);
		if (floor_allowed < 1) {
			floor_allowed = 1;
		}

		want = gov_current;
		if (gov_current > max_allowed) {
			want = max_allowed;
		} else {
			uint32_t i;

			need_khz = (uint64_t)speed_khz(gov_current) * busy / (10 * gov_target_pct);
			want = max_allowed;
			for (i = floor_allowed; i <= max_allowed; i++) {
				if (speed_khz(i) >= need_khz) {
					want = i;
					break;
				}
			}
			if (busy >= gov_up_permille) {
				want = max_allowed;
			}
			if (want > gov_current) {
				low_ticks = 0;
			} else if (want < gov_current) {
				if (++low_ticks < gov_down_ticks) {
					want = gov_current;
				} else if (want < gov_current - 1) {
					want = gov_current - 1;         /* one step a tick, so every step is seen */
				}
			} else {
				low_ticks = 0;
			}
		}
		if (want < floor_allowed) {
			want = floor_allowed;
		}
		if (want != gov_current) {
			old = gov_current;
			if (hakios_adreno_speed_set(want)) {
				gov_current = want;
				gov_changes++;
				low_ticks = 0;
				gov_mhz = speed_khz(want) / 1000;
				say("adreno: gpu speed %u -> %u MHz at %llu ms (busy %u/1000, gpu %d.%d C, batt %d C, limit %u MHz)\n",
				    speed_khz(old) / 1000, gov_mhz, now_ns / 1000000, busy, temp_celsius(temp),
				    temp % 10 < 0 ? -(temp % 10) : temp % 10, batt, gov_limit_mhz);
			} else {
				say("adreno: gpu speed %u MHz was refused by the GMU; staying at %u MHz\n", speed_khz(want) / 1000,
				    speed_khz(gov_current) / 1000);
				low_ticks = 0;
			}
		}
		if (++ticks % (5000 / GOV_TICK_MS) == 0) {
			hakios_tl("tl: g %u MHz busy %u/1000 gpu %d C limit %u MHz changes %u\n", gov_mhz, gov_busy_permille,
			    gov_temp_c, gov_limit_mhz, gov_changes);
		}
	}
	os_atomic_store(&gov_running, 0, relaxed);
}

void
hakios_adreno_gov_start(void)
{
	uint32_t gov = 1, value;
	thread_t thread;

	PE_parse_boot_argn("gpu_gov", &gov, sizeof(gov));
	gov_max = hakios_adreno_speed_max_index();
	if (gov_max == 0 || gov_max >= hakios_adreno_speed_count()) {
		gov_max = hakios_adreno_speed_count() > 1 ? hakios_adreno_speed_count() - 1 : 1;
	}
	gov_current = hakios_adreno_speed_current_index();
	if (gov_current < 1 || gov_current >= hakios_adreno_speed_count()) {
		gov_current = gov_max;
	}
	gov_max_mhz = speed_khz(gov_max) / 1000;
	gov_min_mhz = speed_khz(1) / 1000;
	gov_mhz = speed_khz(gov_current) / 1000;
	gov_limit = gov_max;
	gov_limit_mhz = gov_max_mhz;
	if (!gov) {
		return;
	}
	PE_parse_boot_argn("gpu_floor", &gov_floor, sizeof(gov_floor));
	PE_parse_boot_argn("gpu_target_pct", &gov_target_pct, sizeof(gov_target_pct));
	if (gov_target_pct < 10 || gov_target_pct > 95) {
		gov_target_pct = GOV_TARGET_PCT;
	}
	if (gov_floor < 1 || gov_floor > gov_max) {
		gov_floor = 1;
	}
	if (PE_parse_boot_argn("gpu_up_pct", &value, sizeof(value)) && value >= 10 && value <= 100) {
		gov_up_permille = value * 10;
	}
	if (PE_parse_boot_argn("gpu_down_ms", &value, sizeof(value)) && value >= GOV_TICK_MS && value <= 5000) {
		gov_down_ticks = value / GOV_TICK_MS;
		if (gov_down_ticks == 0) {
			gov_down_ticks = 1;
		}
	}
	PE_parse_boot_argn("gpu_trip", &gov_trip, sizeof(gov_trip));
	PE_parse_boot_argn("gpu_clear", &gov_clear, sizeof(gov_clear));
	PE_parse_boot_argn("gpu_critical", &gov_critical, sizeof(gov_critical));
	if (gov_clear >= gov_trip || gov_trip >= gov_critical) {
		gov_trip = GOV_TRIP_TENTHS;
		gov_clear = GOV_CLEAR_TENTHS;
		gov_critical = GOV_CRITICAL_TENTHS;
	}
	os_atomic_store(&gov_stop, 0, relaxed);
	os_atomic_store(&gov_running, 1, relaxed);
	if (kernel_thread_start(gov_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_set_thread_name(thread, "gpu-gov");
		thread_deallocate(thread);
		gov_started = true;
	} else {
		os_atomic_store(&gov_running, 0, relaxed);
	}
}

void
hakios_adreno_gov_stop(void)
{
	if (!gov_started) {
		return;
	}
	os_atomic_store(&gov_stop, 1, relaxed);
	for (int i = 0; i < 500 && os_atomic_load(&gov_running, relaxed); i++) {
		sleep_us(1000);
	}
	gov_started = false;
}
