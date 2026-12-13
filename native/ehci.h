/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_EHCI_H
#define BARE86_EHCI_H

#include "pci_host.h"
#include "usb_storage.h"

#define BARE_EHCI_BYTES 4096u

uintptr_t bare_ehci_base(BarePci device, bool high_mmio);
enum { BARE_EHCI_STORAGE_TARGETS = 3 };

bool bare_ehci_storage_start(unsigned target, bool high_mmio, bool floppy);
void bare_ehci_poll(void);
bool bare_ehci_storage_ready(unsigned target);
uint32_t bare_ehci_storage_generation(unsigned target);
void bare_ehci_storage_pin(unsigned target);
bool bare_ehci_storage_ufi(unsigned target);
bool bare_ehci_storage_cbi(unsigned target);
BareUsbBulkResult bare_ehci_cbi_command(unsigned target, const uint8_t *command);
bool bare_ehci_cbi_status(unsigned target, uint8_t *status);
unsigned bare_ehci_storage_max_lun(unsigned target);
bool bare_ehci_storage_recover(unsigned target);
bool bare_ehci_storage_clear_halt(unsigned target, bool in);
BareUsbBulkResult bare_ehci_bulk(unsigned target, bool in, void *data, unsigned length, unsigned *actual);

#endif
