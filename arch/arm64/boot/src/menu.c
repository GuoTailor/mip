/* Part of the loader (included by loader.c, not compiled alone): the boot menu, the slot it
 * runs from, the PMIC keys that move the cursor, and the slot switch back to Android. */
/*
 * Modelled on hackios-redmi-k90-annibale's xnuloader: a boot image flashed into one boot
 * partition (boot_a) starts the loader, which draws a small iBoot-like panel, counts down and
 * boots the payload's kernel (iOS), or switches the active slot back to Android and resets, or
 * stays in the USB fastboot command loop ("Fastboot Diagnostics"). Volume up/down move the
 * selection and the power key confirms; on a phone without a keyboard the countdown picks iOS.
 *
 * The two slots are told apart by what the partitions hold, as on k90: the loader image is an
 * Android boot image whose kernel is a gzip stream (the plain-Android image's kernel is not).
 * Only when exactly one boot partition holds the loader are the slots known; started from RAM
 * by `fastboot boot` (both hold Android) nothing touches the partition table.
 *
 * The GPT slot switch follows k90's: the inactive slot's A/B partitions share Qualcomm's
 * inactive PartitionTypeGUID (77036cd4-...); the active slot's have their own. Switching swaps
 * the GUIDs back and updates the active-slot attribute byte, with the backup table and header
 * rewritten and CRC32s recomputed. The UFS boot LUN is left to the firmware, as on a phone
 * whose boot partitions share one LUN.
 */

#include "menu_ui.h"

typedef struct {
	uint16_t scan_code;
	char16 unicode_char;
} efi_input_key;

typedef struct efi_simple_text_input {
	efi_status (EFIAPI *reset)(struct efi_simple_text_input *self, uint8_t extended_verification);
	efi_status (EFIAPI *read_key_stroke)(struct efi_simple_text_input *self, efi_input_key *key);
	void *wait_for_key;
} efi_simple_text_input;

static struct {
	int ready, usb_chrome_drawn, pct, spin;
	const char *stage;
	uint64_t spin_at, amount_at, log_seen, done, total;
} UI;

#define MENU_CHOICE_IOS       0
#define MENU_CHOICE_ANDROID   1
#define MENU_CHOICE_FASTBOOT  2
#define MENU_SLOT_HEAD_BYTES  8192u

static int boot_menu_active;
static int boot_menu_takeover;
static char loader_slot, android_slot;
static int slots_detected;
static char menu_ios_title[40] = "iOS 26";
static char menu_item_ios[64] = "iOS 26";
static char menu_item_android[40] = "Android";
static char menu_badge_ios[16] = "RAM";
static char menu_badge_android[16] = "ACTIVE";
static char menu_kernel_text[80] = "Kernel unknown";
static int menu_usb_started;

static void usb_poll_command(void);
static void usb_command_loop(void);

static int
menu_boot_active(void)
{
	return boot_menu_active;
}

/* ------------------------------------------------------------------------ */
/* Read-only PMIC keys through the SPMI arbiter's observer channels          */
/* ------------------------------------------------------------------------ */

static inline uint32_t
menu_rd32(uint64_t addr)
{
	return *(volatile uint32_t *)(uintptr_t)addr;
}

struct menu_spmi {
	uint64_t core, cnfg, observer, channel_map;
	uint32_t version, channels, ee;
	int v7;
	uint64_t observer_channel_stride, channel_map_stride;
};

static int
menu_spmi_open(struct menu_spmi *a)
{
	uint64_t core = PLAT ? PLAT->spmi.core : 0;
	uint64_t observer = PLAT ? PLAT->spmi.observer : 0;
	uint64_t cnfg = PLAT ? PLAT->spmi.cnfg : 0;

	memset(a, 0, sizeof(*a));
	if (core == 0 || observer == 0 || cnfg == 0) {
		return 0;
	}
	a->core = core;
	a->cnfg = cnfg;
	a->ee = PLAT->spmi.ee;
	a->version = menu_rd32(core + 0x000);
	if (a->version >= 0x80000000u) {
		/* v8 keeps its channel map apart; this port's SoC file names the same tables */
		a->channels = menu_rd32(core + 0x004) & 0x1fff;
		if (a->ee != 0 || a->channels == 0 || a->channels > 512 || PLAT->spmi.channels == 0) {
			return 0;
		}
		a->channel_map = PLAT->spmi.channels;
		a->channel_map_stride = 4;
		a->observer = observer;
		a->observer_channel_stride = 0x20;
		return 1;
	}
	if (a->version >= 0x70000000u) {
		/* version 7: two buses, table of channels at core + 0x2000, observer 0x8000 a system */
		a->v7 = 1;
		a->channels = menu_rd32(core + 0x004) & 0x7ff;   /* bus 0's count */
		a->channel_map = core + 0x2000;
		a->channel_map_stride = 4;
		a->observer = observer + 0x8000ULL * a->ee;
		a->observer_channel_stride = 0x20;
		return a->channels != 0 && a->channels <= 512;
	}
	if (a->version >= 0x50000000u) {
		/* version 5: channels at core + 0x900, observer 0x10000 a system, 0x80 a channel */
		a->channels = menu_rd32(core + 0x004) & 0x7ff;
		a->channel_map = core + 0x900;
		a->channel_map_stride = 4;
		a->observer = observer + 0x10000ULL * a->ee;
		a->observer_channel_stride = 0x80;
		return a->channels != 0 && a->channels <= 512;
	}
	return 0;
}

static int
menu_spmi_read(const struct menu_spmi *a, uint32_t channel, uint8_t reg, uint8_t *buf, uint32_t count)
{
	uint64_t base = a->observer + a->observer_channel_stride * channel;
	uint32_t status = 0, d[2] = { 0, 0 };

	if (count == 0 || count > 8) {
		return 0;
	}
	menu_rd32(a->core + 0x000);        /* keep the compiler from eliding the window check */
	*(volatile uint32_t *)(uintptr_t)(base + 0x00) =
	    (1u << 27) | (((uint32_t)reg & 0xffu) << 4) | (count - 1);
	for (int i = 0; i < 4000; i++) {
		status = menu_rd32(base + 0x08);
		if (status & 0x1u) {
			break;
		}
	}
	d[0] = menu_rd32(base + 0x18);
	d[1] = count > 4 ? menu_rd32(base + 0x1c) : 0;
	if (!(status & 0x1u) || (status & 0x0eu)) {
		return 0;
	}
	for (uint32_t i = 0; i < count; i++) {
		buf[i] = (uint8_t)(d[i / 4] >> (8 * (i % 4)));
	}
	return 1;
}

/* ------------------------------------------------------------------------ */
/* Buttons                                                                   */
/* ------------------------------------------------------------------------ */

struct menu_btn {
	int usable, live, last, down;
};

struct menu_buttons {
	struct menu_spmi spmi;
	int spmi_ok;
	int pon_ch, pin_ch;
	int gen3;
	uint8_t power_bit, vol_down_bit;
	struct menu_btn pwr, vol_up, vol_down;
};

static int
menu_btn_edge(struct menu_btn *b, int pressed)
{
	int steady = (pressed == b->last);

	b->last = pressed;
	if (!b->usable || !steady) {
		return 0;
	}
	if (!b->live) {
		if (!pressed) {
			b->live = 1;
		}
		return 0;
	}
	if (pressed == b->down) {
		return 0;
	}
	b->down = pressed;
	return pressed ? 1 : 0;
}

static void
menu_buttons_init(struct menu_buttons *b)
{
	uint8_t is[2], cfg[8], st = 0;

	memset(b, 0, sizeof(*b));
	b->pon_ch = -1;
	b->pin_ch = -1;
	if (PLAT == NULL || PLAT->buttons.pon == 0 || PLAT->buttons.volume_up == 0) {
		return;
	}
	b->spmi_ok = menu_spmi_open(&b->spmi);
	if (!b->spmi_ok) {
		print("menu: no SPMI arbiter (core %x)\n", PLAT->spmi.core);
		return;
	}
	/* per-channel map: which channel is the PON block and which the volume-up GPIO */
	for (uint32_t n = 0; n < b->spmi.channels; n++) {
		uint32_t map = menu_rd32(b->spmi.channel_map + b->spmi.channel_map_stride * n);
		uint16_t ppid = (uint16_t)(b->spmi.version >= 0x80000000u ? (map & 0x1fff)
		    : ((map >> 8) & 0xfff));
		if (ppid == PLAT->buttons.pon && b->pon_ch < 0) {
			b->pon_ch = (int)n;
		}
		if (ppid == PLAT->buttons.volume_up && b->pin_ch < 0) {
			b->pin_ch = (int)n;
		}
	}
	if (b->pon_ch >= 0 && menu_spmi_read(&b->spmi, (uint32_t)b->pon_ch, 0x04, is, 2) &&
	    is[0] == 0x01 && (is[1] == 0x09 || is[1] == 0x01 || is[1] == 0x04) &&
	    menu_spmi_read(&b->spmi, (uint32_t)b->pon_ch, 0x10, &st, 1)) {
		if (is[1] == 0x09) {
			b->gen3 = 1;
			b->power_bit = 0x80;
			b->vol_down_bit = 0x40;
		} else {
			b->gen3 = 0;
			b->power_bit = 0x01;
			b->vol_down_bit = 0x02;
		}
		b->pwr.usable = 1;
		b->vol_down.usable = 1;
		b->pwr.last = (st & b->power_bit) != 0;
		b->vol_down.last = (st & b->vol_down_bit) != 0;
		b->pwr.live = !b->pwr.last;
		b->vol_down.live = !b->vol_down.last;
	}
	if (b->pin_ch >= 0 && menu_spmi_read(&b->spmi, (uint32_t)b->pin_ch, 0x04, is, 2) &&
	    is[0] == 0x10 && is[1] >= 0x10 && is[1] <= 0x13 &&
	    menu_spmi_read(&b->spmi, (uint32_t)b->pin_ch, 0x40, cfg, 8) &&
	    (cfg[0] & 3u) == 0 && (cfg[2] & 7u) < 4 && (cfg[6] & 0x80u) != 0 &&
	    menu_spmi_read(&b->spmi, (uint32_t)b->pin_ch, 0x10, &st, 1)) {
		b->vol_up.usable = 1;
		b->vol_up.last = (st & 0x01u) == 0;
		b->vol_up.live = !b->vol_up.last;
	}
	print("menu: spmi version %x channels %d pon_ch=%d usable=%d pin_ch=%d usable=%d\n",
	    b->spmi.version, b->spmi.channels, b->pon_ch, b->pwr.usable, b->pin_ch, b->vol_up.usable);
}

/* up: 1, down: -1, confirm: 2, 0 for none */
static int
menu_buttons_poll(struct menu_buttons *b)
{
	uint8_t st = 0;
	int pwr = 0, up = 0, down = 0;

	if (!b->spmi_ok) {
		return 0;
	}
	if (b->pon_ch >= 0 && (b->pwr.usable || b->vol_down.usable) &&
	    menu_spmi_read(&b->spmi, (uint32_t)b->pon_ch, 0x10, &st, 1)) {
		if (b->pwr.usable) {
			pwr = menu_btn_edge(&b->pwr, (st & b->power_bit) != 0);
		}
		if (b->vol_down.usable) {
			down = menu_btn_edge(&b->vol_down, (st & b->vol_down_bit) != 0);
		}
	}
	if (b->pin_ch >= 0 && b->vol_up.usable &&
	    menu_spmi_read(&b->spmi, (uint32_t)b->pin_ch, 0x10, &st, 1)) {
		up = menu_btn_edge(&b->vol_up, (st & 0x01u) == 0);
	}
	if (pwr) {
		return 2;
	}
	if (up) {
		return 1;
	}
	if (down) {
		return -1;
	}
	return 0;
}

/* ------------------------------------------------------------------------ */
/* Slots: which boot partition holds this loader                             */
/* ------------------------------------------------------------------------ */

static int
menu_boot_image_is_loader(const uint8_t *head, uint64_t len)
{
	uint32_t version, page;

	if (len < 4096 + 2 || memcmp(head, "ANDROID!", 8) != 0) {
		return 0;
	}
	version = *(const uint32_t *)(head + 40);
	page = version >= 3 ? 4096 : *(const uint32_t *)(head + 36);
	if (version < 1 || version > 4 || page < 2048 || page + 2 > len) {
		return 0;
	}
	return head[page] == 0x1f && head[page + 1] == 0x8b;
}

static efi_block_io *
menu_partition_bio(const char *name)
{
	efi_block_io *bio = partition_named(name);

	if (bio != NULL) {
		return bio;
	}
	if (block_shared.parts == 0) {
		block_start();
	}
	for (uint32_t i = 0; i < block_shared.parts; i++) {
		if (!(block_shared.part[i].flags & BLOCK_PART_UNIT) && str_eq(block_shared.part[i].name, name)) {
			return block_bios[i];
		}
	}
	return NULL;
}

static int
menu_slot_holds_loader(char slot)
{
	static uint8_t head[MENU_SLOT_HEAD_BYTES] __attribute__((aligned(4096)));
	char name[8] = "boot_a";
	efi_block_io *bio;
	uint32_t bs;
	uint64_t blocks;

	name[5] = slot;
	bio = menu_partition_bio(name);
	if (bio == NULL || bio->media == NULL) {
		return 0;
	}
	bs = bio->media->block_size;
	blocks = sizeof(head) / bs;
	if (bs < 512 || bs > sizeof(head) || sizeof(head) % bs != 0 ||
	    EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, 0, blocks * bs, head))) {
		return 0;
	}
	return menu_boot_image_is_loader(head, sizeof(head));
}

static void
menu_slot_detect(void)
{
	int in_a, in_b;
	char ln[2] = { '-', 0 }, an[2] = { '-', 0 };

	if (slots_detected) {
		return;
	}
	slots_detected = 1;
	in_a = menu_slot_holds_loader('a');
	in_b = menu_slot_holds_loader('b');
	loader_slot = android_slot = 0;
	if (in_a && !in_b) {
		loader_slot = 'a';
		android_slot = 'b';
	} else if (in_b && !in_a) {
		loader_slot = 'b';
		android_slot = 'a';
	}
	ln[0] = loader_slot ? loader_slot : '-';
	an[0] = android_slot ? android_slot : '-';
	print("menu: slot loader image in boot_a=%d boot_b=%d: loader_slot=%s android_slot=%s\n",
	    in_a, in_b, ln, an);
}

/* ------------------------------------------------------------------------ */
/* GPT slot switch (k90's slot logic, on the boot partitions' logical units) */
/* ------------------------------------------------------------------------ */

#define MENU_GPT_MAX 65536u
static uint8_t menu_gpt_entries[MENU_GPT_MAX] __attribute__((aligned(4096)));

static int
menu_gpt_match_name(const uint8_t *entry, const char *ascii_name)
{
	const uint8_t *pname = entry + 56;
	int len = 0;

	while (ascii_name[len]) {
		if (pname[len * 2] != (uint8_t)ascii_name[len] || pname[len * 2 + 1] != 0) {
			return 0;
		}
		len++;
	}
	return pname[len * 2] == 0 && pname[len * 2 + 1] == 0;
}

static uint8_t *
menu_gpt_find_entry(uint8_t *entries, uint32_t num_entries, uint32_t entry_size, const char *name)
{
	for (uint32_t i = 0; i < num_entries; i++) {
		uint8_t *entry = entries + i * entry_size;
		if (menu_gpt_match_name(entry, name)) {
			return entry;
		}
	}
	return NULL;
}

static efi_status
menu_safe_read_blocks(efi_block_io *bio, uint64_t lba, uint64_t num_blocks, uint32_t bs, void *buf)
{
	efi_status s = bio->read_blocks(bio, bio->media->media_id, lba, num_blocks * bs, buf);

	if (EFI_ERROR(s)) {
		uint8_t *p = (uint8_t *)buf;
		for (uint64_t b = 0; b < num_blocks; b++) {
			s = bio->read_blocks(bio, bio->media->media_id, lba + b, bs, p + b * bs);
			if (EFI_ERROR(s)) {
				break;
			}
		}
	}
	return s;
}

static efi_status
menu_safe_write_blocks(efi_block_io *bio, uint64_t lba, uint64_t num_blocks, uint32_t bs, const void *buf)
{
	efi_status s = bio->write_blocks(bio, bio->media->media_id, lba, num_blocks * bs, (void *)buf);

	if (EFI_ERROR(s)) {
		const uint8_t *p = (const uint8_t *)buf;
		for (uint64_t b = 0; b < num_blocks; b++) {
			s = bio->write_blocks(bio, bio->media->media_id, lba + b, bs, (void *)(p + b * bs));
			if (EFI_ERROR(s)) {
				break;
			}
		}
	}
	return s;
}

static uint32_t
menu_gpt_swap_ab_type_guids(uint8_t *entries, uint32_t num_entries, uint32_t entry_size, char target_slot)
{
	/* Qualcomm inactive slot PartitionTypeGUID: 77036cd4-03d5-42bb-8ed1-37e5a88baa34 */
	static const uint8_t inactive_guid[16] = {
		0xd4, 0x6c, 0x03, 0x77, 0xd5, 0x03, 0xbb, 0x42,
		0x8e, 0xd1, 0x37, 0xe5, 0xa8, 0x8b, 0xaa, 0x34
	};
	uint32_t swapped = 0;

	for (uint32_t i = 0; i < num_entries; i++) {
		uint8_t *ei = entries + i * entry_size;
		const uint8_t *pi = ei + 56;
		uint32_t len = 0;

		while (len < 35 && (pi[len * 2] != 0 || pi[len * 2 + 1] != 0)) {
			len++;
		}
		if (len < 3 || pi[(len - 2) * 2] != '_' || pi[(len - 2) * 2 + 1] != 0 ||
		    pi[(len - 1) * 2] != 'a' || pi[(len - 1) * 2 + 1] != 0) {
			continue;
		}
		for (uint32_t j = 0; j < num_entries; j++) {
			uint8_t *ej = entries + j * entry_size;
			const uint8_t *pj = ej + 56;

			if (pj[len * 2] != 0 || pj[len * 2 + 1] != 0 ||
			    pj[(len - 2) * 2] != '_' || pj[(len - 2) * 2 + 1] != 0 ||
			    pj[(len - 1) * 2] != 'b' || pj[(len - 1) * 2 + 1] != 0) {
				continue;
			}
			if (memcmp(pi, pj, (len - 2) * 2) == 0) {
				uint8_t *et = (target_slot == 'b') ? ej : ei;
				uint8_t *eo = (target_slot == 'b') ? ei : ej;

				/* Only swap A/B pairs where the target slot currently holds the inactive GUID. */
				if (memcmp(et, inactive_guid, 16) == 0 && memcmp(eo, inactive_guid, 16) != 0) {
					uint8_t tmp[16];

					memcpy(tmp, ei, 16);
					memcpy(ei, ej, 16);
					memcpy(ej, tmp, 16);
					swapped++;
					int is_boot = (len == 6 && pi[0] == 'b' && pi[2] == 'o' && pi[4] == 'o' && pi[6] == 't');
					uint64_t keep_t = *(uint64_t *)(et + 48) & 0x1000000000000001ULL;
					uint64_t keep_o = *(uint64_t *)(eo + 48) & 0x1000000000000001ULL;

					/*
					 * Qualcomm's slot attribute byte (bits 48..55): [1:0] priority,
					 * bit 2 active, [5:3] tries remaining, bit 6 successful, bit 7
					 * unbootable. mars' stock boot_b was 0x67 (tries 4), boot_a 0xfa
					 * (unbootable), matching fastboot's slot-retry-count/successful/
					 * unbootable; active boot/non-boot 0x7f, inactive 0x7a/0x7b.
					 */
					*(uint64_t *)(et + 48) = is_boot ? 0x007f000000000000ULL : (keep_t | 0x007f000000000000ULL);
					*(uint64_t *)(eo + 48) = is_boot ? 0x007a000000000000ULL : (keep_o | 0x007b000000000000ULL);
				}
				break;
			}
		}
	}
	return swapped;
}

static int
menu_gpt_write_slot_entries(efi_block_io *bio, uint8_t *header, uint64_t num_blocks, uint32_t entries_crc)
{
	uint32_t bs = bio->media->block_size;
	uint32_t media_id = bio->media->media_id;
	uint32_t hdr_size = *(uint32_t *)(header + 12);
	uint64_t entries_lba = *(uint64_t *)(header + 72);
	uint64_t backup_lba = *(uint64_t *)(header + 32);
	uint64_t backup_entries_lba = backup_lba - num_blocks;
	static uint8_t backup[4096] __attribute__((aligned(4096)));

	*(uint32_t *)(header + 88) = entries_crc;
	*(uint32_t *)(header + 16) = 0;
	*(uint32_t *)(header + 16) = block_gpt_crc32(header, hdr_size);
	memcpy(backup, header, bs);
	*(uint64_t *)(backup + 24) = backup_lba;
	*(uint64_t *)(backup + 32) = 1;
	*(uint64_t *)(backup + 72) = backup_entries_lba;
	*(uint32_t *)(backup + 16) = 0;
	*(uint32_t *)(backup + 16) = block_gpt_crc32(backup, hdr_size);

	/* A retry uses the primary entries and their CRC to detect an interrupted update. */
	return !EFI_ERROR(menu_safe_write_blocks(bio, backup_entries_lba, num_blocks, bs, menu_gpt_entries)) &&
	    !EFI_ERROR(bio->write_blocks(bio, media_id, backup_lba, bs, backup)) &&
	    !EFI_ERROR(bio->flush_blocks(bio)) &&
	    !EFI_ERROR(menu_safe_write_blocks(bio, entries_lba, num_blocks, bs, menu_gpt_entries)) &&
	    !EFI_ERROR(bio->write_blocks(bio, media_id, 1, bs, header));
}

static int
menu_gpt_apply_slot(efi_block_io *bio, char target_slot, int has_boot)
{
	static uint8_t header[4096] __attribute__((aligned(4096)));
	uint32_t bs, header_size, num_entries, entry_size, entries_crc;
	uint64_t backup_lba, first_usable, last_usable, entries_lba, total_bytes, num_blocks;
	uint32_t swapped;

	if (!bio || !bio->media) {
		return 0;
	}
	bs = bio->media->block_size;
	if (bs < 512 || bs > sizeof(header) ||
	    EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, 1, bs, header)) ||
	    memcmp(header, "EFI PART", 8) != 0) {
		return 0;
	}
	header_size = *(uint32_t *)(header + 12);
	backup_lba = *(uint64_t *)(header + 32);
	first_usable = *(uint64_t *)(header + 40);
	last_usable = *(uint64_t *)(header + 48);
	entries_lba = *(uint64_t *)(header + 72);
	num_entries = *(uint32_t *)(header + 80);
	entry_size = *(uint32_t *)(header + 84);
	total_bytes = (uint64_t)num_entries * entry_size;
	if (header_size < 92 || header_size > bs || entry_size < 128 || entry_size % 8 ||
	    total_bytes == 0 || total_bytes > MENU_GPT_MAX) {
		return 0;
	}
	num_blocks = (total_bytes + bs - 1) / bs;
	if (num_blocks * bs > MENU_GPT_MAX || entries_lba < 2 ||
	    entries_lba > first_usable || first_usable - entries_lba < num_blocks ||
	    last_usable < first_usable || backup_lba > bio->media->last_block ||
	    backup_lba <= last_usable || backup_lba - last_usable <= num_blocks ||
	    EFI_ERROR(menu_safe_read_blocks(bio, entries_lba, num_blocks, bs, menu_gpt_entries))) {
		return 0;
	}
	swapped = menu_gpt_swap_ab_type_guids(menu_gpt_entries, num_entries, entry_size, target_slot);
	if (has_boot) {
		uint8_t *boot_a = menu_gpt_find_entry(menu_gpt_entries, num_entries, entry_size, "boot_a");
		uint8_t *boot_b = menu_gpt_find_entry(menu_gpt_entries, num_entries, entry_size, "boot_b");

		if (!boot_a || !boot_b) {
			return 0;
		}
		*(uint64_t *)(boot_a + 48) = target_slot == 'a' ? 0x007f000000000000ULL : 0x007a000000000000ULL;
		*(uint64_t *)(boot_b + 48) = target_slot == 'b' ? 0x007f000000000000ULL : 0x007a000000000000ULL;
	}
	entries_crc = block_gpt_crc32(menu_gpt_entries, total_bytes);
	if (entries_crc != *(uint32_t *)(header + 88) &&
	    !menu_gpt_write_slot_entries(bio, header, num_blocks, entries_crc)) {
		return 0;
	}
	if (EFI_ERROR(bio->flush_blocks(bio))) {
		return 0;
	}
	print("slot: LUN %d Slot %s GPT synchronized (swapped=%d)\n",
	    has_boot ? 4 : 0, target_slot == 'a' ? "a" : "b", swapped);
	return 1;
}

static efi_block_io *
menu_unit_bio_for_partition(const char *name)
{
	uint16_t unit = 0xffff;

	if (block_shared.parts == 0) {
		block_start();
	}
	for (uint32_t i = 0; i < block_shared.parts; i++) {
		if (!(block_shared.part[i].flags & BLOCK_PART_UNIT) && str_eq(block_shared.part[i].name, name) &&
		    block_shared.part[i].unit != 0xffff) {
			unit = block_shared.part[i].unit;
			break;
		}
	}
	if (unit != 0xffff) {
		for (uint32_t i = 0; i < block_shared.parts; i++) {
			if ((block_shared.part[i].flags & BLOCK_PART_UNIT) && block_shared.part[i].unit == unit) {
				return block_bios[i];
			}
		}
	}
	return NULL;
}

static int
menu_slot_apply_active(char target_slot)
{
	efi_block_io *boot_bio, *lun0_bio;

	if (target_slot != 'a' && target_slot != 'b') {
		return 0;
	}
	boot_bio = menu_unit_bio_for_partition("boot_a");
	if (boot_bio == NULL) {
		boot_bio = menu_unit_bio_for_partition("boot_b");
	}
	lun0_bio = menu_unit_bio_for_partition("super");
	if (lun0_bio == NULL) {
		lun0_bio = menu_unit_bio_for_partition("darwin");
	}
	if (boot_bio == NULL) {
		print("slot: boot partition unit not found\n");
		return 0;
	}
	return menu_gpt_apply_slot(boot_bio, target_slot, 1) &&
	    (lun0_bio == NULL || menu_gpt_apply_slot(lun0_bio, target_slot, 0));
}

static const char *menu_ufs_boot_lun_set(char slot);

static void
menu_slot_maintain_current(void)
{
	if (!loader_slot) {
		return;
	}
	if (!menu_slot_apply_active(loader_slot)) {
		print("slot: could not maintain loader GPT\n");
	} else {
		const char *err = menu_ufs_boot_lun_set(loader_slot);

		if (err != NULL) {
			print("slot: could not maintain loader Boot LUN: %s\n", err);
		}
	}
}

/* Qualcomm UFSDxe's Boot LUN protocol: its presence and meaning differ by firmware; when
 * it is there, select the target slot's LUN as k90's loader does (1 = slot a, 2 = slot b). */
typedef struct qcom_ufs_boot_lun {
	uint64_t revision;
	void *get_device_info;
	efi_status (EFIAPI *get)(struct qcom_ufs_boot_lun *, uint32_t *lun);
	efi_status (EFIAPI *set)(struct qcom_ufs_boot_lun *, uint32_t lun);
} qcom_ufs_boot_lun;

static qcom_ufs_boot_lun *
menu_ufs_boot_lun_open(void)
{
	static const efi_guid guid = { 0x85c1f7d2, 0xbce6, 0x4f31,
		{ 0x8f, 0x4d, 0xd3, 0x7e, 0x03, 0xd0, 0x5e, 0xaa } };
	qcom_ufs_boot_lun *ufs = NULL;

	if (EFI_ERROR(BS->locate_protocol(&guid, NULL, (void **)&ufs)) || !ufs || !ufs->get || !ufs->set ||
	    ufs->revision <= 0x10002) {
		return NULL;
	}
	return ufs;
}

static const char *
menu_ufs_boot_lun_set(char slot)
{
	qcom_ufs_boot_lun *ufs = menu_ufs_boot_lun_open();
	uint32_t target = slot == 'a' ? 1 : 2;
	uint32_t lun = 0;

	if (ufs == NULL) {
		print("slot: UFS Boot LUN protocol not present; GPT slot only\n");
		return NULL;
	}
	if (EFI_ERROR(ufs->get(ufs, &lun))) {
		return "UFS Boot LUN read failed";
	}
	if (lun != target) {
		if (EFI_ERROR(ufs->set(ufs, target))) {
			return "UFS Boot LUN update failed";
		}
		lun = 0;
		if (EFI_ERROR(ufs->get(ufs, &lun)) || lun != target) {
			return "UFS Boot LUN verification failed";
		}
	}
	print("slot: UFS Boot LUN %d verified\n", lun);
	return NULL;
}

static const char *
menu_slot_set_active_other(void)
{
	const char *err;

	if (!android_slot) {
		return NULL;    /* no single loader slot: a plain reset returns to the active system */
	}
	if (!menu_slot_apply_active(android_slot)) {
		return "Android slot GPT update failed";
	}
	err = menu_ufs_boot_lun_set(android_slot);
	if (err != NULL) {
		return err;
	}
	return NULL;
}

static const char *
menu_enter_fastboot(void)
{
	boot_menu_takeover = 1;
	boot_menu_active = 0;
	return NULL;
}

/* ------------------------------------------------------------------------ */
/* Boot menu                                                                 */
/* ------------------------------------------------------------------------ */

static int
menu_sy(int y)
{
	return (int)((int64_t)y * (int64_t)SCREEN.height / 2510);
}

static int
menu_sx(int x)
{
	return (int)((int64_t)x * (int64_t)SCREEN.width / 1156);
}

static void
menu_kernel_version(const uint8_t *k, uint64_t size)
{
	static const char key[] = "Darwin Kernel Version ";
	const uint64_t klen = sizeof(key) - 1, cap = sizeof(menu_kernel_text) - 1;
	uint64_t n = 0;

	for (uint64_t at = 0; k != NULL && at + klen < size; at++) {
		if (k[at] != 'D' || memcmp(k + at, key, klen) != 0 || k[at + klen] < '0' || k[at + klen] > '9') {
			continue;
		}
		uint64_t p = at + klen, end = size - p > 256 ? p + 256 : size, f;
		for (const char *c = "Kernel Darwin "; *c; c++) {
			menu_kernel_text[n++] = *c;
		}
		while (p < end && n < cap && ((k[p] >= '0' && k[p] <= '9') || k[p] == '.')) {
			menu_kernel_text[n++] = (char)k[p++];
		}
		while (p < end && k[p] != ';' && k[p] != 0) {
			p++;
		}
		for (f = p + 2; f < end && k[f] != ':' && k[f] != '/' && k[f] != 0; f++) {
		}
		if (p + 2 < end && k[p] == ';' && f < end && k[f] == ':' && n + 2 < cap) {
			menu_kernel_text[n++] = ' ';
			menu_kernel_text[n++] = ' ';
			for (f++; f < end && n < cap && k[f] > ' ' && k[f] < 0x7f && k[f] != '/'; f++) {
				menu_kernel_text[n++] = (char)k[f];
			}
		}
		menu_kernel_text[n] = 0;
		break;
	}
	print("menu: %s\n", menu_kernel_text);
}

static void
menu_compose(char *dst, const char *label, char slot)
{
	static const char tail[] = " (SLOT ";
	int n = 0;

	while (label[n] != 0 && n < 30) {
		dst[n] = label[n];
		n++;
	}
	if (slot == 'a' || slot == 'b') {
		for (int i = 0; tail[i] != 0; i++) {
			dst[n++] = tail[i];
		}
		dst[n++] = (char)(slot - 'a' + 'A');
		dst[n++] = ')';
	}
	dst[n] = 0;
}

static void
menu_compose_badge(char *dst, char slot, const char *fallback)
{
	if (slot == 'a' || slot == 'b') {
		dst[0] = 'S'; dst[1] = 'L'; dst[2] = 'O'; dst[3] = 'T'; dst[4] = ' ';
		dst[5] = (char)(slot - 'a' + 'A');
		dst[6] = 0;
	} else {
		int i = 0;
		while (fallback[i] && i < 15) {
			dst[i] = fallback[i];
			i++;
		}
		dst[i] = 0;
	}
}

static void
menu_update_text(void)
{
	menu_compose(menu_item_ios, menu_ios_title, loader_slot);
	menu_compose(menu_item_android, "Android", android_slot);
	menu_compose_badge(menu_badge_ios, loader_slot, "RAM");
	menu_compose_badge(menu_badge_android, android_slot, "ACTIVE");
}

static const char *
menu_item_str(int i)
{
	if (i == 0) return menu_item_ios;
	if (i == 1) return menu_item_android;
	return "Fastboot Diagnostics";
}

static const char *
menu_item_sub(int i)
{
	if (i == 0) return "Darwin XNU Kernel  -  APFS System";
	if (i == 1) return "Qualcomm ABL  -  UFS LUN 4";
	return "USB Command & Log Channel";
}

static const char *
menu_item_badge(int i)
{
	if (i == 0) return menu_badge_ios;
	if (i == 1) return menu_badge_android;
	return "USB";
}

static const uint64_t *
menu_item_icon(int i)
{
	if (i == 0) return ui_icon_apple;
	if (i == 1) return ui_icon_android;
	return ui_icon_usb;
}

static void
menu_flush(void)
{
	if (SCREEN.base != 0) {
		for (uint64_t at = SCREEN.base & ~63ULL; at < SCREEN.base + (uint64_t)SCREEN.stride * SCREEN.height; at += 64) {
			__asm__ volatile ("dc cvac, %0" : : "r" (at) : "memory");
		}
		__asm__ volatile ("dsb sy" ::: "memory");
	}
}

static void
menu_draw_card(int i, int selected)
{
	int card_x = menu_sx(70);
	int card_w = (int)SCREEN.width - 2 * card_x;
	int card_h = menu_sy(204);
	int card_y = menu_sy(620) + i * menu_sy(236);
	uint32_t bg = selected ? UI_CARD_SEL_BG : UI_CARD_BG;
	uint32_t brd = selected ? UI_CARD_SEL_BORDER : UI_CARD_BORDER;
	uint32_t icon_box_bg = selected ? UI_ICON_SEL_BG : UI_ICON_BG;
	uint32_t icon_fg = selected ? UI_TEXT_SEL_PRI : UI_WHITE;
	uint32_t title_col = selected ? UI_TEXT_SEL_PRI : UI_TEXT_PRI;
	uint32_t sub_col = selected ? UI_TEXT_SEL_SEC : UI_TEXT_SEC;
	uint32_t badge_bg = selected ? UI_BADGE_SEL_BG : UI_BADGE_BG;
	uint32_t badge_fg = selected ? UI_TEXT_SEL_PRI : UI_TEXT_SEC;
	int ib_x = card_x + menu_sx(36);
	int ib_y = card_y + (card_h - 96) / 2;
	const char *title = (i == 0) ? (loader_slot ? menu_ios_title : menu_item_ios) : (i == 1) ? "Android" : menu_item_str(i);
	const char *sub = menu_item_sub(i);
	const char *badge = menu_item_badge(i);
	int bw = ui_measure_text_ex(badge, 12, 2, 0) + 48;
	int bh = 56;
	int bx = card_x + card_w - bw - menu_sx(36);
	int by = card_y + (card_h - bh) / 2;

	ui_round_rect(card_x, card_y, card_w, card_h, 36, selected ? 0 : 2, bg, brd, UI_BG);
	ui_round_rect(ib_x, ib_y, 96, 96, 24, 0, icon_box_bg, icon_box_bg, bg);
	ui_draw_icon24(ib_x + 24, ib_y + 24, menu_item_icon(i), 2, icon_fg, icon_box_bg);
	ui_draw_text_ex(ib_x + 128, card_y + menu_sy(52), title, 3, 28, title_col, bg, 0, 1);
	ui_draw_text_ex(ib_x + 128, card_y + menu_sy(116), sub, 2, 40, sub_col, bg, 0, 0);
	ui_round_rect(bx, by, bw, bh, 18, 0, badge_bg, badge_bg, bg);
	ui_draw_text_ex(bx + 24, by + 12, badge, 2, 12, badge_fg, badge_bg, 0, 1);
}

static void
menu_draw_footer(int countdown, int pct_remaining, int user_interacted, int redraw_text)
{
	int card_x = menu_sx(70);
	int card_w = (int)SCREEN.width - 2 * card_x;
	int bar_y = menu_sy(1420);
	int text_y = menu_sy(1464);

	if (!user_interacted && countdown > 0) {
		char cmsg[80] = "Auto-boot in ";
		int cn;

		if (pct_remaining < 0) pct_remaining = 0;
		if (pct_remaining > 100) pct_remaining = 100;
		ui_round_rect(card_x, bar_y, card_w, 14, 7, 0, UI_TRACK_BG, UI_TRACK_BG, UI_BG);
		int fill = card_w * pct_remaining / 100;
		if (fill > 0) {
			if (fill < 14) fill = 14;
			ui_round_rect(card_x, bar_y, fill, 14, 7, 0, UI_WHITE, UI_WHITE, UI_TRACK_BG);
		}
		if (redraw_text) {
			cn = 13 + ui_dec(cmsg + 13, (uint64_t)countdown);
			for (const char *c = "s   -   Vol: Select   Pwr: Confirm"; *c; c++) {
				cmsg[cn++] = *c;
			}
			cmsg[cn] = 0;
			int cw = ui_measure_text_ex(cmsg, 70, 2, 0);
			ui_fill(0, text_y - 4, (int)SCREEN.width, 44, UI_BG);
			ui_draw_text_ex(((int)SCREEN.width - cw) / 2, text_y, cmsg, 2, 70, UI_TEXT_SEC, UI_BG, 0, 0);
		}
	} else if (redraw_text) {
		const char *hint = "Volume Keys: Select Target   -   Power Key: Confirm";
		int hw = ui_measure_text_ex(hint, 56, 2, 0);

		ui_fill(card_x, bar_y - 2, card_w, 20, UI_BG);
		ui_fill(0, text_y - 4, (int)SCREEN.width, 44, UI_BG);
		ui_draw_text_ex(((int)SCREEN.width - hw) / 2, text_y, hint, 2, 56, UI_TEXT_SEC, UI_BG, 0, 0);
	}
}

static void
menu_draw_note(const char *text, int y)
{
	int x = ((int)SCREEN.width - ui_measure_text_ex(text, 80, 2, 0)) / 2;

	ui_draw_text_ex(x > 24 ? x : 24, y, text, 2, 80, UI_TEXT_DIM, UI_BG, 0, 0);
}

static void
menu_draw(int choice, int countdown, int user_interacted)
{
	char title[96] = "HackiOS Startup";
	char sub[120];
	int tw, sw, n = 0;
	const char *desc = (PLAT && PLAT->description) ? PLAT->description : "HackiOS";

	ui_fill(0, 0, (int)SCREEN.width, (int)SCREEN.height, UI_BG);
	int emb_x = ((int)SCREEN.width - 104) / 2;
	int emb_y = menu_sy(240);
	ui_round_rect(emb_x, emb_y, 104, 104, 52, 2, UI_CARD_BG, UI_CARD_BORDER, UI_BG);
	ui_draw_icon24(emb_x + 28, emb_y + 26, ui_icon_apple, 2, UI_WHITE, UI_CARD_BG);
	tw = ui_measure_text_ex(title, 32, 3, 0);
	ui_draw_text_ex(((int)SCREEN.width - tw) / 2, menu_sy(376), title, 3, 32, UI_WHITE, UI_BG, 0, 1);
	for (const char *c = desc; *c && n < (int)sizeof(sub) - 30; c++) {
		sub[n++] = *c;
	}
	for (const char *c = "  -  Select Boot System"; *c && n < (int)sizeof(sub) - 1; c++) {
		sub[n++] = *c;
	}
	sub[n] = 0;
	sw = ui_measure_text_ex(sub, 80, 2, 0);
	ui_draw_text_ex(((int)SCREEN.width - sw) / 2, menu_sy(442), sub, 2, 80, UI_TEXT_SEC, UI_BG, 0, 0);
	for (int i = 0; i < 3; i++) {
		menu_draw_card(i, i == choice);
	}
	menu_draw_footer(countdown, countdown * 20, user_interacted, 1);
	char line[48] = "Loader HakiOS";
	menu_draw_note(line, menu_sy(1560));
	menu_draw_note(menu_kernel_text, menu_sy(1608));
	menu_flush();
}

static void
menu_draw_splash(void)
{
	int sz = 96;

	if (SCREEN.base == 0) {
		return;
	}
	ui_fill(0, 0, (int)SCREEN.width, (int)SCREEN.height, UI_BG);
	ui_draw_icon24(((int)SCREEN.width - sz) / 2, (int)SCREEN.height / 2 - sz, ui_icon_apple, 4, UI_WHITE, UI_BG);
	menu_flush();
}

static void
menu_select(int *choice, int next, int countdown, int *user_interacted)
{
	int prev = *choice;
	int first = (*user_interacted == 0);

	*user_interacted = 1;
	*choice = next;
	if (prev != next) {
		menu_draw_card(prev, 0);
		menu_draw_card(next, 1);
		menu_flush();
	}
	if (first) {
		menu_draw_footer(countdown, 0, 1, 1);
		menu_flush();
	}
}

static int
menu_show(const struct payload_info *pi)
{
	struct menu_buttons btns;
	int choice = MENU_CHOICE_IOS, countdown = 5, last_pct = 100, user_interacted = 0;
	uint64_t start_time, last_btn_poll, freq, poll_ticks;
	uint64_t splash_t0;
	int menu_secs;
	efi_simple_text_input *cin = (efi_simple_text_input *)ST->con_in;

	if (SCREEN.base == 0) {
		return MENU_CHOICE_IOS;
	}
	menu_slot_detect();
	menu_update_text();
	menu_kernel_version(pi->kernel, pi->kernel_size);
	menu_buttons_init(&btns);

	screen_quiet = 1;
	UI.ready = 1;
	UI.pct = -1;
	UI.spin_at = READ_SYSREG(CNTVCT_EL0);
	UI.usb_chrome_drawn = 0;
	boot_menu_active = 1;
	boot_menu_takeover = 0;
	if (!menu_usb_started) {
		menu_usb_started = usb_start();
	}
	menu_secs = usb_connected ? 15 : 5;
	countdown = menu_secs;
	menu_draw(choice, countdown, user_interacted);

	freq = READ_SYSREG(CNTFRQ_EL0);
	if (freq == 0) freq = 19200000;
	poll_ticks = freq / 100;
	if (poll_ticks == 0) poll_ticks = 1;
	start_time = READ_SYSREG(CNTVCT_EL0);
	last_btn_poll = start_time;

	while (boot_menu_active) {
		uint64_t now, elapsed;

		usb_poll_command();
		if (!boot_menu_active) {
			boot_menu_takeover = 1;
			choice = MENU_CHOICE_FASTBOOT;
			break;
		}
		if ((!btns.spmi_ok || (!btns.pwr.usable && !btns.vol_up.usable && !btns.vol_down.usable)) &&
		    cin != NULL && cin->read_key_stroke != NULL) {
			/* UEFI keyboard (headless/QEMU tests): 1-3 select, Enter confirms */
			efi_input_key key;
			if (!EFI_ERROR(cin->read_key_stroke(cin, &key))) {
				if (key.unicode_char == '1') {
					menu_select(&choice, MENU_CHOICE_IOS, countdown, &user_interacted);
				} else if (key.unicode_char == '2') {
					menu_select(&choice, MENU_CHOICE_ANDROID, countdown, &user_interacted);
				} else if (key.unicode_char == '3') {
					menu_select(&choice, MENU_CHOICE_FASTBOOT, countdown, &user_interacted);
				} else if (key.unicode_char == '\r' || key.unicode_char == '\n' || key.unicode_char == ' ') {
					break;
				} else if (key.scan_code == 0x0001) {
					menu_select(&choice, (choice + 2) % 3, countdown, &user_interacted);
				} else if (key.scan_code == 0x0002) {
					menu_select(&choice, (choice + 1) % 3, countdown, &user_interacted);
				}
			}
		}
		now = READ_SYSREG(CNTVCT_EL0);
		if (now - last_btn_poll >= poll_ticks) {
			int edge;
			last_btn_poll = now;
			edge = menu_buttons_poll(&btns);
			if (edge == 1) {
				menu_select(&choice, (choice + 2) % 3, countdown, &user_interacted);
			} else if (edge == -1) {
				menu_select(&choice, (choice + 1) % 3, countdown, &user_interacted);
			} else if (edge == 2) {
				break;
			}
		}
		if (!user_interacted) {
			elapsed = now - start_time;
			/* a host that shows up during the countdown gets the longer USB window */
			if (usb_connected && menu_secs < 15) {
				menu_secs = 15;
			}
			uint64_t total_ticks = (uint64_t)menu_secs * freq;
			if (elapsed >= total_ticks) {
				choice = MENU_CHOICE_IOS;
				break;
			}
			int sec_left = menu_secs - (int)(elapsed / freq);
			int pct_left = (int)((total_ticks - elapsed) * 100 / (total_ticks ? total_ticks : 1));
			if (sec_left != countdown || pct_left / 5 != last_pct / 5) {
				int redraw_text = (sec_left != countdown);
				countdown = sec_left;
				last_pct = pct_left;
				menu_draw_footer(countdown, pct_left, 0, redraw_text);
				menu_flush();
			}
		}
		for (volatile int d = 0; d < 200; d++) {
		}
	}
	if (choice == MENU_CHOICE_IOS) {
		menu_draw_splash();
		splash_t0 = READ_SYSREG(CNTVCT_EL0);
		while (usb_connected && boot_menu_active && READ_SYSREG(CNTVCT_EL0) - splash_t0 < freq / 2) {
			usb_poll_command();
		}
		if (!boot_menu_active) {
			menu_enter_fastboot();
			choice = MENU_CHOICE_FASTBOOT;
		}
	} else {
		ui_fill(0, 0, (int)SCREEN.width, (int)SCREEN.height, UI_BG);
		menu_flush();
	}
	boot_menu_active = 0;
	return choice;
}

/* Read-only look at the slot metadata on the boot unit, for "oem slots" and bring-up. */
static void
menu_slot_debug(void)
{
	static uint8_t header[4096] __attribute__((aligned(4096)));
	efi_block_io *bio = menu_unit_bio_for_partition("boot_a");
	uint32_t bs, header_size, num_entries, entry_size;
	uint64_t total, entries_lba;
	uint8_t *ba, *bb;

	menu_slot_detect();
	{
		char ln[2] = { loader_slot ? loader_slot : '-', 0 };
		char an[2] = { android_slot ? android_slot : '-', 0 };

		print("slots: loader=%s android=%s\n", ln, an);
	}
	{
		qcom_ufs_boot_lun *ufs = menu_ufs_boot_lun_open();
		uint32_t lun = 0xffffffffu;

		if (ufs != NULL && !EFI_ERROR(ufs->get(ufs, &lun))) {
			print("slots: UFS Boot LUN %d\n", lun);
		} else {
			print("slots: UFS Boot LUN protocol absent\n");
		}
	}
	if (bio == NULL || bio->media == NULL) {
		print("slots: no boot unit bio\n");
		return;
	}
	bs = bio->media->block_size;
	if (bs < 512 || bs > sizeof(header) ||
	    EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, 1, bs, header)) ||
	    memcmp(header, "EFI PART", 8) != 0) {
		print("slots: no GPT on boot unit\n");
		return;
	}
	header_size = *(uint32_t *)(header + 12);
	entries_lba = *(uint64_t *)(header + 72);
	num_entries = *(uint32_t *)(header + 80);
	entry_size = *(uint32_t *)(header + 84);
	total = (uint64_t)num_entries * entry_size;
	if (header_size < 92 || header_size > bs || total == 0 || total > MENU_GPT_MAX ||
	    EFI_ERROR(menu_safe_read_blocks(bio, entries_lba, (total + bs - 1) / bs, bs, menu_gpt_entries))) {
		print("slots: GPT unreadable\n");
		return;
	}
	ba = menu_gpt_find_entry(menu_gpt_entries, num_entries, entry_size, "boot_a");
	bb = menu_gpt_find_entry(menu_gpt_entries, num_entries, entry_size, "boot_b");
	if (ba) {
		print("slots: boot_a type %x %x %x %x attr %x\n", ba[0], ba[1], ba[2], ba[3], *(uint64_t *)(ba + 48));
	}
	if (bb) {
		print("slots: boot_b type %x %x %x %x attr %x\n", bb[0], bb[1], bb[2], bb[3], *(uint64_t *)(bb + 48));
	}
}

/* Bring-up diagnostic: stage raw blocks of a logical unit through "oem rawdisk". */
static uint8_t menu_raw_dump[262144] __attribute__((aligned(4096)));

static const char *
menu_rawdisk_stage(const char *probe, uint64_t lba, uint64_t count)
{
	efi_block_io *bio = menu_unit_bio_for_partition(probe);
	uint32_t bs;
	uint64_t bytes;

	if (bio == NULL || bio->media == NULL) {
		return "no unit for that partition";
	}
	bs = bio->media->block_size;
	if (bs < 512 || count == 0 || count > sizeof(menu_raw_dump) / bs ||
	    lba >= bio->media->last_block + 1 || count > bio->media->last_block + 1 - lba) {
		return "bad range";
	}
	bytes = count * bs;
	if (EFI_ERROR(menu_safe_read_blocks(bio, lba, count, bs, menu_raw_dump))) {
		return "read failed";
	}
	staged_data = (const char *)menu_raw_dump;
	staged_len = bytes;
	return NULL;
}

/* Called from fb_command for every command a host sends. */
static void
menu_host_command(const char *cmd)
{
	if (!boot_menu_active) {
		return;
	}
	if (starts_with(cmd, "download:") || starts_with(cmd, "oem ramdisk") || starts_with(cmd, "oem run") ||
	    starts_with(cmd, "oem selftest") || starts_with(cmd, "oem recovery") || starts_with(cmd, "oem android") ||
	    starts_with(cmd, "reboot") || starts_with(cmd, "oem reboot")) {
		menu_enter_fastboot();
	}
}

/* The menu's entry point for efi_main: returns the choice made. */
static int
boot_menu_show(const struct payload_info *pi)
{
	return menu_show(pi);
}
