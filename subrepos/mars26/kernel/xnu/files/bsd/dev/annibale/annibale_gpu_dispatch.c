/* AnnibaleGPU C ABI backed by the SM8350 Adreno 660 driver (annibale_a660.c).
 *
 * The K90 backend was the SM8750 Adreno 830 (adreno8) with per-slot contexts.  The
 * A660 path has one address space and one hardware queue, so the slot-taking
 * entry points collapse to slot 0; the msm ioctl ABI in AnnibaleGPU.cpp and the
 * userland AnnibaleMetal driving it are unchanged.
 */
#include <kern/clock.h>
#include <sys/systm.h>
#include <sys/annibale_input.h>

extern bool redwood_gpu_ready(void);
extern bool redwood_gpu_parameter(uint32_t which, uint64_t *value);
extern uint64_t redwood_gpu_address(uint64_t size);
extern void redwood_gpu_address_free(uint64_t address, uint64_t size);
extern void redwood_gpu_space(uint64_t *used, uint32_t *live, uint64_t *largest, unsigned *holes,
    unsigned *most, uint64_t *lost, uint32_t *refused);
extern bool redwood_gpu_map(uint64_t address, uint64_t phys, bool read_only);
extern void redwood_gpu_mapped(void);
extern void redwood_gpu_unmap(uint64_t address, uint64_t size);
extern void redwood_gpu_to_memory(void *start, uint64_t size);
extern uint32_t redwood_gpu_submit(const uint64_t *addresses, const uint32_t *words, uint32_t count);
extern bool redwood_gpu_done(uint32_t fence);
extern uint32_t redwood_gpu_last(void);
extern void redwood_gpu_worked(uint64_t *microseconds, uint32_t *submissions, uint32_t by[7]);
extern void redwood_gpu_report(const char *why);
extern bool redwood_gpu_recover(void);
extern void redwood_gpu_stop(void);

/* The SM8750 Adreno 830 stepper is still linked (adreno8_init checks its own boot-args) but
 * has no service to register on this port: mars uses the A660 backend below. */
bool
adreno8_step_service(void)
{
	return false;
}

#define GPU_REFUSE_NOT_READY    1
#define GPU_REFUSE_NO_RANGE     2

bool
annibale_gpu_ready(void)
{
	return redwood_gpu_ready();
}

/* Without the health check annibale_gpu_ready() runs: safe to ask with no lock held. */
bool
annibale_gpu_accepting(void)
{
	return redwood_gpu_ready();
}

bool
annibale_gpu_parameter(uint32_t which, uint64_t *value)
{
	if (!value || !redwood_gpu_ready()) {
		return false;
	}
	return redwood_gpu_parameter(which, value);
}

uint64_t
annibale_gpu_address(uint64_t size, uint32_t *refusal)
{
	uint64_t address;

	if (!redwood_gpu_ready()) {
		*refusal = GPU_REFUSE_NOT_READY;
		return 0;
	}
	address = redwood_gpu_address(size);
	if (address == 0) {
		*refusal = GPU_REFUSE_NO_RANGE;
	}
	return address;
}

void
annibale_gpu_address_free(uint64_t address, uint64_t size)
{
	if (redwood_gpu_ready()) {
		redwood_gpu_address_free(address, size);
	}
}

void
annibale_gpu_space(uint64_t *used, uint32_t *live, uint64_t *largest, unsigned *holes,
    unsigned *most, uint64_t *lost, uint32_t *refused)
{
	*used = *largest = *lost = 0;
	*live = *holes = *most = *refused = 0;
	if (redwood_gpu_ready()) {
		redwood_gpu_space(used, live, largest, holes, most, lost, refused);
	}
}

bool
annibale_gpu_map(uint64_t address, uint64_t phys, bool read_only)
{
	return redwood_gpu_ready() && redwood_gpu_map(address, phys, read_only);
}

bool
annibale_gpu_mapped(void)
{
	if (!redwood_gpu_ready()) {
		return false;
	}
	redwood_gpu_mapped();
	return true;
}

bool
annibale_gpu_unmap(uint64_t address, uint64_t size)
{
	if (!redwood_gpu_ready()) {
		return false;
	}
	redwood_gpu_unmap(address, size);
	return true;
}

void
annibale_gpu_to_memory(void *start, uint64_t size)
{
	if (start != NULL || size != 0) {
		redwood_gpu_to_memory(start, size);
	} else {
		/* The callers use (NULL, 0) as a fence: no lines to clean, just order memory. */
		__asm__ volatile ("dsb sy" ::: "memory");
	}
}

int32_t
annibale_gpu_context_acquire(uint32_t prio)
{
	(void)prio;
	return redwood_gpu_ready() ? 0 : -1;
}

void
annibale_gpu_context_release(int32_t slot)
{
	(void)slot;
}

bool
annibale_gpu_context_healthy(int32_t slot)
{
	(void)slot;
	return redwood_gpu_ready();
}

uint32_t
annibale_gpu_context_faults(int32_t slot)
{
	(void)slot;
	return 0;
}

uint32_t
annibale_gpu_submit_slot(int32_t slot, const uint64_t *addresses, const uint32_t *words, uint32_t count)
{
	(void)slot;
	if (!redwood_gpu_ready()) {
		return 0;
	}
	return redwood_gpu_submit(addresses, words, count);
}

uint32_t
annibale_gpu_submit(const uint64_t *addresses, const uint32_t *words, uint32_t count)
{
	return annibale_gpu_submit_slot(0, addresses, words, count);
}

bool
annibale_gpu_done(uint32_t fence)
{
	return redwood_gpu_ready() && redwood_gpu_done(fence);
}

uint32_t
annibale_gpu_irqs(void)
{
	return 0;                       /* polling backend: no completion interrupts */
}

void
annibale_gpu_pause(uint32_t seen, uint32_t poll_us, uint32_t longest_us)
{
	(void)seen;
	(void)longest_us;
	if (poll_us != 0) {
		delay_for_interval(poll_us, NSEC_PER_USEC);
	}
}

uint32_t
annibale_gpu_retired(void)
{
	uint32_t last;

	if (!redwood_gpu_ready()) {
		return 0;
	}
	last = redwood_gpu_last();
	return last != 0 && redwood_gpu_done(last) ? last : 0;
}

uint32_t
annibale_gpu_retired_for(uint32_t fence)
{
	if (!redwood_gpu_ready() || fence == 0) {
		return 0;
	}
	return redwood_gpu_done(fence) ? fence : 0;
}

bool
annibale_gpu_progress(uint64_t *sig)
{
	if (sig != NULL) {
		*sig = 0;
	}
	return false;                   /* no hardware command-processor progress word exposed */
}

uint32_t
annibale_gpu_last_for(int32_t slot)
{
	(void)slot;
	return redwood_gpu_ready() ? redwood_gpu_last() : 0;
}

uint32_t
annibale_gpu_last(void)
{
	return annibale_gpu_last_for(0);
}

uint32_t
annibale_gpu_depth_target(int32_t slot, uint32_t depth)
{
	(void)slot;
	(void)depth;
	return 0;                       /* one hardware queue, no per-slot depth */
}

void
annibale_gpu_speed(uint32_t *mhz, uint32_t *changes)
{
	*mhz = 0;
	*changes = 0;
}

void
annibale_gpu_speed_idle(void)
{
}

void
annibale_gpu_worked(uint64_t *microseconds, uint32_t *submissions, uint32_t by[7])
{
	if (!redwood_gpu_ready()) {
		*microseconds = 0;
		*submissions = 0;
		for (unsigned i = 0; i < 7; i++) {
			by[i] = 0;
		}
		return;
	}
	redwood_gpu_worked(microseconds, submissions, by);
}

void
annibale_gpu_report(const char *why)
{
	if (redwood_gpu_ready()) {
		redwood_gpu_report(why);
	}
}

bool
annibale_gpu_recover(void)
{
	return redwood_gpu_ready() && redwood_gpu_recover();
}

void
annibale_gpu_stop(void)
{
	if (redwood_gpu_ready()) {
		redwood_gpu_stop();
	}
}
