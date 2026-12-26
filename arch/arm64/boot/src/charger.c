/* Part of the loader (included by loader.c, not compiled alone): the battery, read through the firmware's charger protocols. */
static void print(const char *fmt, ...);
static void flush_log(void);
static void put_char(char c);

/* The kernel and the loader judge the firmware's gauge with the same charge rules (battery_core.h). */
#include "../../../../drivers/board/battery_core.h"

/* Read-only status query.  No TakeAction call and no charger-limit writes are made here. */
static void
charger_poll(void)
{
	struct qcom_battery_status status;
	uint32_t action = 0xffffffffu, flags = 0, voltage = 0;
	uint8_t present = 0, plugged = 0;
	efi_status s;
	efi_status presence_status = (efi_status)-1, charger_status = (efi_status)-1;
	efi_status voltage_status = (efi_status)-1, gauge_status = (efi_status)-1;
	int have_voltage = 0, gauge_soc = -1;

	if (!charger_enabled) {
		return;
	}
	memset(&status, 0, sizeof(status));

	charger_shared.sequence++;
	__asm__ volatile ("dmb ish" ::: "memory");
	if (CHARGER_EX != NULL) {
		presence_status = CHARGER_EX->get_battery_presence(&present);
		s = presence_status;
		if (!EFI_ERROR(s) && present) flags |= LOADER_BATTERY_PRESENT;
		charger_status = CHARGER_EX->get_charger_presence(&plugged);
		s = charger_status;
		if (!EFI_ERROR(s) && plugged) flags |= LOADER_BATTERY_CHARGER_PRESENT;
		voltage_status = CHARGER_EX->get_battery_voltage(&voltage);
		s = voltage_status;
		if (!EFI_ERROR(s) && voltage >= 2500 && voltage <= 5000) {
			have_voltage = 1;
			flags |= LOADER_BATTERY_VOLTAGE_VALID;
			charger_shared.voltage_mv = (int32_t)voltage;
		}
	}
	if (QCOM_CHARGER != NULL) {
		gauge_status = QCOM_CHARGER->get_charging_action(&action, &status, 0);
		s = gauge_status;
		if (!EFI_ERROR(s)) {
			charger_shared.charger_action = action;
			if (status.battery_voltage_mv >= 2500 && status.battery_voltage_mv <= 5000) {
				charger_shared.voltage_mv = status.battery_voltage_mv;
				have_voltage = 1;
				flags |= LOADER_BATTERY_VOLTAGE_VALID;
			}
			/*
			 * GetChargingAction returns the firmware's state of charge in word [2] of its
			 * output (confirmed by dumping the raw buffer on this device). It can be stale
			 * or stuck (15% for a much fuller cell on this driver); judge it against the
			 * voltage's charge with the kernel's own rules (battery_core.h), so getvar
			 * battery and the kernel's /private/var cache see the same number.
			 */
			if (status.state_of_charge >= 0 && status.state_of_charge <= 100) {
				gauge_soc = status.state_of_charge;
			}
			charger_shared.current_ma = status.charge_current_ma;
			charger_shared.temperature_c = status.battery_temperature_c;
		}
	}
	if (gauge_soc >= 0 || have_voltage) {
		int discharge_ma = charger_shared.current_ma;
		int tenths;

		if (discharge_ma > BAT_MOST_MA) discharge_ma = BAT_MOST_MA;
		if (discharge_ma < -BAT_MOST_MA) discharge_ma = -BAT_MOST_MA;
		tenths = bat_estimate_tenths(gauge_soc, 0, have_voltage ? charger_shared.voltage_mv : -1, discharge_ma);
		charger_shared.soc_percent = (tenths + 5) / 10;
		flags |= LOADER_BATTERY_VALID;
		if (gauge_soc < 0 || tenths != gauge_soc * 10) {
			flags |= LOADER_BATTERY_SOC_ESTIMATED;
		}
	}
	if (plugged && charger_shared.soc_percent < 100) {
		flags |= LOADER_BATTERY_CHARGING;
	}
	charger_shared.flags = flags;
	charger_shared.polls++;
	if (!(flags & LOADER_BATTERY_VALID)) charger_shared.failures++;
	if (charger_shared.polls == 1 || !(flags & LOADER_BATTERY_VALID)) {
		print("battery: query status presence=%x charger=%x voltage=%x gauge=%x; present=%d plugged=%d action=%x\n",
		    (uint64_t)presence_status, (uint64_t)charger_status, (uint64_t)voltage_status,
		    (uint64_t)gauge_status, (uint64_t)present, (uint64_t)plugged, (uint64_t)action);
	}
	__asm__ volatile ("dmb ish" ::: "memory");
	charger_shared.sequence++;
	clean_dcache((uint64_t)(uintptr_t)&charger_shared,
	    (uint64_t)(uintptr_t)&charger_shared + sizeof(charger_shared));
}
