/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_INSTALL_COPY_H
#define BARE86_INSTALL_COPY_H

#include <stdbool.h>
#include <stdint.h>

enum { INSTALL_SECTOR = 512, INSTALL_SECTOR_4K = 4096 };

typedef struct {
    char magic[8];
    uint32_t sectors, crc;
} InstallImage;

typedef struct {
    void *context;
    bool (*read)(void *, uint64_t lba, unsigned sectors, void *);
    bool (*write)(void *, uint64_t lba, unsigned sectors, const void *);
    bool (*flush)(void *);
} InstallIo;

uint32_t install_crc_update(uint32_t crc, const uint8_t *bytes, unsigned length);

/* Return the logical sector size, or zero for an invalid bundle header. */
unsigned install_sector_size(const InstallImage *image);
bool install_validate(const InstallIo *source, const InstallImage *image,
                      uint8_t *mbr, uint8_t *data, unsigned chunk);
typedef enum { INSTALL_INELIGIBLE, INSTALL_BLANK, INSTALL_RESUME } InstallTarget;

InstallTarget install_target_kind(const InstallIo *target, const InstallImage *image,
                                  uint64_t last, uint8_t *scratch);
bool install_copy(const InstallIo *source, const InstallIo *target, const InstallImage *image,
                  uint64_t last, InstallTarget expected, const uint8_t *mbr,
                  uint8_t *data, uint8_t *verify, unsigned chunk);

#endif
