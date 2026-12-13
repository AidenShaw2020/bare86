/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_STORAGE_PCI_H
#define BARE86_STORAGE_PCI_H
#include "pci_host.h"

#define BARE_AHCI_BYTES 4096u
#define BARE_NVME_BYTES 8192u
#define BARE_GUEST_DISK_MAX (UINT64_C(2) << 40) /* 2^32 guest sectors */

uintptr_t bare_ahci_base(BarePci device);
void bare_ahci_scan(unsigned guest_drives, bool want_settings);
uint32_t bare_ahci_optical_open(void);
bool bare_ahci_optical_read(uint32_t lba, uint8_t *output);
uint64_t bare_ahci_size(void);
unsigned bare_ahci_block_bytes(void);
bool bare_ahci_write(uint32_t lba, const uint8_t *input);
uint64_t bare_ahci_games_size(void);
unsigned bare_ahci_settings_count(void);
bool bare_ahci_settings_read(uint32_t lba, uint8_t *output);
bool bare_ahci_settings_write(uint32_t lba, const uint8_t *input);
enum { BARE_STORAGE_READ_MAX = 32 };
bool bare_ahci_read(uint32_t lba, unsigned sectors, uint8_t *output);
bool bare_ahci_games_read(uint32_t lba, unsigned sectors, uint8_t *output);
uintptr_t bare_nvme_base(BarePci device, bool high_mmio);
void bare_nvme_scan(bool high_mmio, unsigned guest_drives, bool want_settings);
uint64_t bare_nvme_size(void);
unsigned bare_nvme_block_bytes(void);
bool bare_nvme_write(uint32_t lba, const uint8_t *input);
uint64_t bare_nvme_games_size(void);
unsigned bare_nvme_settings_count(void);
bool bare_nvme_settings_read(uint32_t lba, uint8_t *output);
bool bare_nvme_settings_write(uint32_t lba, const uint8_t *input);
bool bare_nvme_read(uint32_t lba, unsigned sectors, uint8_t *output);
bool bare_nvme_games_read(uint32_t lba, unsigned sectors, uint8_t *output);
uint64_t bare_usb_storage_open(bool high_mmio, bool separate_floppy);
unsigned bare_usb_floppy_open(bool high_mmio, uint8_t **image);
void bare_usb_floppy_close(void);
bool bare_usb_floppy_ready(void);
unsigned bare_usb_storage_block_bytes(void);
uint64_t bare_usb_optical_open(bool high_mmio);
bool bare_usb_optical_ready(void);
typedef enum {
    BARE_USB_OPTICAL_CACHE_LOST,
    BARE_USB_OPTICAL_CACHE_CHECKED,
    BARE_USB_OPTICAL_CACHE_REFILL,
    BARE_USB_OPTICAL_CACHE_RETRY,
} BareUsbOpticalCache;
BareUsbOpticalCache bare_usb_optical_cache_revalidate(void);
bool bare_usb_optical_read(uint32_t lba, uint8_t *output);
bool bare_usb_storage_write(uint32_t lba, const uint8_t *input);
bool bare_usb_storage_read(uint32_t lba, unsigned sectors, uint8_t *output);

enum { BARE_STORAGE_PAGE_BYTES = 4096 };
typedef struct {
    uint64_t size;
    uint8_t *data;
    bool (*fetch)(uint32_t block, unsigned blocks, void *data);
    uint32_t first;
    unsigned block_bytes, blocks, buffer_bytes;
} BareStoragePage;

bool bare_storage_persistent_identity(const uint8_t *footer, unsigned block_bytes, uint64_t data_bytes);
bool bare_storage_read_page(BareStoragePage *page, uint32_t lba,
                            unsigned sectors, uint8_t *output);

/* P48: Read-only BIOS ESP disk probing across AHCI and NVMe without touching guest drive slots. */
typedef bool (*BareEspBlockRead)(void *ctx, uint32_t lba, unsigned sectors, uint8_t *buf);
typedef bool (*BareEspDiskVisitor)(BareEspBlockRead read_fn, void *read_ctx, void *user_ctx);
bool bare_ahci_probe_esp(BareEspDiskVisitor visitor, void *user_ctx);
bool bare_nvme_probe_esp(bool high_mmio, BareEspDiskVisitor visitor, void *user_ctx);
bool bare_usb_storage_probe_esp(bool high_mmio, BareEspDiskVisitor visitor, void *user_ctx);
#endif
