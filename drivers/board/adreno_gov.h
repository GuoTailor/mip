/*
 * What the GPU's speed governor (bsd/dev/board/adreno_gov.c) and the GPU driver
 * (bsd/dev/board/adreno.c) tell each other. The governor picks one of the board's
 * speed steps by the GPU's load and the temperature of its sensors; the driver
 * owns the GMU vote that asks for it and the busy counter the GMU keeps.
 */
#ifndef _HAKIOS_ADRENO_GOV_H
#define _HAKIOS_ADRENO_GOV_H

#include <stdbool.h>
#include <stdint.h>

/* ---- what adreno.c gives the governor --------------------------------------------------------- */

uint32_t hakios_adreno_speed_count(void);       /* steps in the profile: 0 is "off", 1..N are the board's speeds */
uint32_t hakios_adreno_speed_khz(uint32_t index);
uint32_t hakios_adreno_speed_current_index(void);
uint32_t hakios_adreno_speed_max_index(void);   /* the top step this boot may ask for (adreno_speed=) */

/* Ask the GMU for one of the profile's steps; false when the vote was not acknowledged. */
bool hakios_adreno_speed_set(uint32_t index);

/* The GMU's GPU-busy counter (19.2 MHz ticks), and the two GPU temperature sensors in tenths of a degree
 * (TH_NONE, -2730, when there is no reading; `second` may be NULL). */
uint64_t hakios_adreno_busy_ticks(void);
int32_t hakios_adreno_gpu_tenths(int32_t *second);

/* ---- what the governor offers adreno.c -------------------------------------------------------- */

void hakios_adreno_gov_start(void);
void hakios_adreno_gov_stop(void);

#endif /* _HAKIOS_ADRENO_GOV_H */
