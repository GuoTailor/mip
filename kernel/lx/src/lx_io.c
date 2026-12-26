/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * I/O-memory block helpers for LinuxKPI.  FreeBSD's io.h maps memset_io() and
 * the memcpy_*io() family straight to RAM memset()/memcpy(), which on arm64
 * lowers to 8- or 16-byte stores at any address.  The radio's BAR is mapped
 * device memory: such unaligned accesses raise an alignment fault (MHI's
 * mhi_prepare_for_power_up() clears BHIE registers at BAR0 + 0x284).  Linux
 * implements these with byte accesses up to an 8-byte boundary, then aligned
 * word accesses, as lib/iomem_copy.c does.
 */
#include <linux/io.h>

void
lx_memset_io(volatile void *addr, int value, size_t count)
{
	volatile uint8_t *p = addr;
	uint64_t qc = (uint8_t)value;

	qc *= ~(uint64_t)0 / 0xff;
	while (count != 0 && ((uintptr_t)p & 7) != 0) {
		__raw_writeb((uint8_t)value, p);
		p++;
		count--;
	}
	while (count >= 8) {
		__raw_writeq(qc, p);
		p += 8;
		count -= 8;
	}
	while (count != 0) {
		__raw_writeb((uint8_t)value, p);
		p++;
		count--;
	}
}

void
lx_memcpy_fromio(void *dst, const volatile void *src, size_t count)
{
	const volatile uint8_t *p = src;
	uint8_t *d = dst;

	while (count != 0 && ((uintptr_t)p & 7) != 0) {
		*d++ = __raw_readb(p);
		p++;
		count--;
	}
	while (count >= 8) {
		uint64_t v = __raw_readq(p);

		__builtin_memcpy(d, &v, sizeof(v));
		p += 8;
		d += 8;
		count -= 8;
	}
	while (count != 0) {
		*d++ = __raw_readb(p);
		p++;
		count--;
	}
}

void
lx_memcpy_toio(volatile void *dst, const void *src, size_t count)
{
	volatile uint8_t *p = dst;
	const uint8_t *s = src;

	while (count != 0 && ((uintptr_t)p & 7) != 0) {
		__raw_writeb(*s++, p);
		p++;
		count--;
	}
	while (count >= 8) {
		uint64_t v;

		__builtin_memcpy(&v, s, sizeof(v));
		__raw_writeq(v, p);
		p += 8;
		s += 8;
		count -= 8;
	}
	while (count != 0) {
		__raw_writeb(*s++, p);
		p++;
		count--;
	}
}
