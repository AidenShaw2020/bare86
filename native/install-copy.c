/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "install-copy.h"

static uint32_t little32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

uint32_t install_crc_update(uint32_t crc, const uint8_t *bytes, unsigned length)
{
    static const uint32_t nibble[16] = {
        0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
    };
    while (length--) {
        crc ^= *bytes++;
        crc = (crc >> 4) ^ nibble[crc & 15];
        crc = (crc >> 4) ^ nibble[crc & 15];
    }
    return crc;
}

static bool same(const uint8_t *a, const uint8_t *b, unsigned bytes)
{
    while (bytes--)
        if (*a++ != *b++)
            return false;
    return true;
}

unsigned install_sector_size(const InstallImage *image)
{
    if (!image)
        return 0;
    const uint8_t *magic = (const uint8_t *)image->magic;
    unsigned sector_bytes;
    if (same(magic, (const uint8_t *)"BAREINS1", sizeof(image->magic)))
        sector_bytes = INSTALL_SECTOR;
    else if (same(magic, (const uint8_t *)"BAREINS2", sizeof(image->magic)))
        sector_bytes = INSTALL_SECTOR_4K;
    else
        return 0;
    return image->sectors >= (2u << 20) / sector_bytes &&
           image->sectors <= (512u << 20) / sector_bytes ? sector_bytes : 0;
}

bool install_validate(const InstallIo *source, const InstallImage *image,
                      uint8_t *mbr, uint8_t *data, unsigned chunk)
{
    if (!source || !source->read || !image || !mbr || !data || !chunk)
        return false;
    const unsigned sector_bytes = install_sector_size(image);
    if (!chunk || !sector_bytes || !source->read(source->context, 0, 1, mbr) ||
        mbr[510] != 0x55 || mbr[511] != 0xaa || mbr[450] != 0xef)
        return false;
    uint32_t first = little32(mbr + 454), count = little32(mbr + 458);
    if (first < (1u << 20) / sector_bytes || first >= image->sectors ||
        !count || count != image->sectors - first)
        return false;
    if (sector_bytes == INSTALL_SECTOR_4K &&
        (!source->read(source->context, first, 1, data) ||
         (data[11] | (unsigned)data[12] << 8) != sector_bytes ||
         little32(data + 28) != first || little32(data + 32) != count ||
         data[510] != 0x55 || data[511] != 0xaa))
        return false;
    uint32_t crc = install_crc_update(UINT32_MAX, mbr, sector_bytes);
    for (uint32_t lba = 1; lba < image->sectors;) {
        unsigned sectors = image->sectors - lba;
        if (sectors > chunk)
            sectors = chunk;
        if (!source->read(source->context, lba, sectors, data))
            return false;
        crc = install_crc_update(crc, data, sectors * sector_bytes);
        lba += sectors;
    }
    return ~crc == image->crc;
}

static bool zeroed(const uint8_t *bytes, unsigned length)
{
    for (unsigned offset = 0; offset < length; offset += 4)
        if (little32(bytes + offset))
            return false;
    return true;
}

static bool blank(const InstallIo *target, uint64_t lba, unsigned sectors,
                  unsigned sector_bytes, uint8_t *scratch)
{
    if (!target->read(target->context, lba, sectors, scratch))
        return false;
    return zeroed(scratch, sectors * sector_bytes);
}

typedef struct {
    char magic[8];
    InstallImage image;
    uint64_t last;
} InstallProgress;

_Static_assert(sizeof(InstallProgress) == 32, "installation marker layout");

static InstallProgress progress(const InstallImage *image, uint64_t last)
{
    return (InstallProgress){.magic = {'B', 'A', 'R', 'E', 'W', 'R', 'K', '1'}, .image = *image, .last = last};
}

InstallTarget install_target_kind(const InstallIo *target, const InstallImage *image,
                                  uint64_t last, uint8_t *scratch)
{
    if (!target || !target->read || !image || !scratch)
        return INSTALL_INELIGIBLE;
    const unsigned sector_bytes = install_sector_size(image);
    if (!sector_bytes || last < image->sectors - 1 ||
        !target->read(target->context, 0, 1, scratch))
        return INSTALL_INELIGIBLE;

    const InstallProgress marker = progress(image, last);
    if (same(scratch, (const uint8_t *)&marker, sizeof(marker)) &&
        zeroed(scratch + sizeof(marker), sector_bytes - sizeof(marker))) {
        if (last == image->sectors - 1 || blank(target, last, 1, sector_bytes, scratch))
            return INSTALL_RESUME;
        return INSTALL_INELIGIBLE;
    }

    return zeroed(scratch, sector_bytes) &&
           blank(target, 1, 1, sector_bytes, scratch) &&
           blank(target, last, 1, sector_bytes, scratch) ? INSTALL_BLANK : INSTALL_INELIGIBLE;
}

static bool compatible_partial(const uint8_t *expected, const uint8_t *actual,
                               unsigned sectors, unsigned sector_bytes)
{
    for (unsigned i = 0; i < sectors; ++i) {
        if (!same(expected, actual, sector_bytes) && !zeroed(actual, sector_bytes))
            return false;
        expected += sector_bytes;
        actual += sector_bytes;
    }
    return true;
}

static bool flush(const InstallIo *target)
{
    return !target->flush || target->flush(target->context);
}

static bool write_checked(const InstallIo *target, uint32_t lba, unsigned sectors,
                          unsigned sector_bytes, const uint8_t *data, uint8_t *verify)
{
    return target->write(target->context, lba, sectors, data) &&
           target->read(target->context, lba, sectors, verify) &&
           same(data, verify, sectors * sector_bytes);
}

bool install_copy(const InstallIo *source, const InstallIo *target, const InstallImage *image,
                  uint64_t last, InstallTarget expected, const uint8_t *mbr,
                  uint8_t *data, uint8_t *verify, unsigned chunk)
{
    if (!source || !source->read || !target || !target->read || !target->write ||
        !image || !mbr || !data || !verify || !chunk)
        return false;
    const unsigned sector_bytes = install_sector_size(image);
    if (!chunk)
        return false;
    const InstallTarget kind = install_target_kind(target, image, last, verify);
    if (kind == INSTALL_INELIGIBLE || kind != expected)
        return false;
    const bool resume = kind == INSTALL_RESUME;

    /* Check every block before touching the target. A resumed block must
     * be untouched or already contain that exact block from the bundle. */
    for (uint32_t lba = 1; lba < image->sectors;) {
        unsigned sectors = image->sectors - lba;
        if (sectors > chunk)
            sectors = chunk;
        if (resume) {
            if (!source->read(source->context, lba, sectors, data) ||
                !target->read(target->context, lba, sectors, verify) ||
                !compatible_partial(data, verify, sectors, sector_bytes))
                return false;
        } else if (!blank(target, lba, sectors, sector_bytes, verify)) {
            return false;
        }
        lba += sectors;
    }

    if (!resume) {
        const InstallProgress marker = progress(image, last);
        const uint8_t *bytes = (const uint8_t *)&marker;
        for (unsigned i = 0; i < sector_bytes; ++i)
            data[i] = i < sizeof(marker) ? bytes[i] : 0;
        if (!write_checked(target, 0, 1, sector_bytes, data, verify) || !flush(target))
            return false;
    }
    uint32_t crc = install_crc_update(UINT32_MAX, mbr, sector_bytes);
    for (uint32_t lba = 1; lba < image->sectors;) {
        unsigned sectors = image->sectors - lba;
        if (sectors > chunk)
            sectors = chunk;
        if (!source->read(source->context, lba, sectors, data))
            return false;
        if (resume && (!target->read(target->context, lba, sectors, verify) ||
                       !compatible_partial(data, verify, sectors, sector_bytes)))
            return false;
        const bool unchanged = resume ? same(data, verify, sectors * sector_bytes) :
                                        zeroed(data, sectors * sector_bytes);
        if (!unchanged && !write_checked(target, lba, sectors, sector_bytes, data, verify))
            return false;
        crc = install_crc_update(crc, data, sectors * sector_bytes);
        lba += sectors;
    }
    /* Replace the unbootable marker only after validating the whole body. */
    return ~crc == image->crc && flush(target) &&
           write_checked(target, 0, 1, sector_bytes, mbr, verify) && flush(target);
}
