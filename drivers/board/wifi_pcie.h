/*
 * The host side of the phone's Wi-Fi radio on PCIe (board/wifi_pcie.c): what board/wifi.c and
 * board/lx.c ask of it. The register window and config-space accessors are for the driver's
 * PCIe layer, which runs in kernel/lx.
 */
#ifndef _HAKIOS_WIFI_PCIE_H
#define _HAKIOS_WIFI_PCIE_H

#include <stdbool.h>
#include <stdint.h>
#include <mach/mach_types.h>

bool hakios_wifi_pcie_up(void);
void hakios_wifi_pcie_down(void);
void hakios_wifi_pcie_quiesce(void);
bool hakios_wifi_pcie_window(uint64_t *physical, uint64_t *size);
bool hakios_wifi_pcie_window_mapped(void);
vm_offset_t hakios_wifi_pcie_bar(void);
bool hakios_wifi_pcie_cfg_read(uint32_t offset, unsigned width, uint32_t *value);
bool hakios_wifi_pcie_cfg_write(uint32_t offset, unsigned width, uint32_t value);
uint16_t hakios_wifi_pcie_msi_cap(void);
uint16_t hakios_wifi_pcie_cap(void);

#endif /* _HAKIOS_WIFI_PCIE_H */
