/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bios-install-io.h"

enum { HEADER_LBA = 17, IMAGE_LBA = 18 };

/* Layout of HEADER_LBA (512 bytes):
 *   +0..15:  InstallImage image512 (BAREINS1, payload starts at IMAGE_LBA)
 *   +16..31: optional InstallImage image4k (BAREINS2, 4Kn payload)
 *   +32..39: uint64_t image4k_lba (512B LBA where BAREINS2 payload begins on source media) */
typedef struct __attribute__((packed)) {
    InstallImage image512;
    InstallImage image4k;
    uint64_t image4k_lba;
} BiosInstallHeader;

_Static_assert(sizeof(BiosInstallHeader) == 40, "BIOS installer header layout");

static uint8_t *const mbr = (void *)0x1000;
static uint8_t *const data = (void *)0x2000;
/* Stage 2 occupies 0x8000 through 0x9fff. Keep both 16 KiB buffers outside it. */
static uint8_t *const verify = (void *)0xa000;

static unsigned find_targets(unsigned boot, const InstallImage *image512,
                             const InstallImage *image4k, bool have_4k,
                             Drive targets[MAX_TARGETS])
{
    unsigned count = 0;
    for (unsigned number = HARD_DISK; number < HARD_DISK + 16 && count < MAX_TARGETS; ++number) {
        DriveParameters params;
        if (number == boot || !parameters(number, &params) || (params.flags & EDD_REMOVABLE))
            continue;
        const InstallImage *bundle = 0;
        if (params.bytes_per_sector == INSTALL_SECTOR)
            bundle = image512;
        else if (params.bytes_per_sector == INSTALL_SECTOR_4K && have_4k)
            bundle = image4k;
        else
            continue;
        if (params.sectors < bundle->sectors)
            continue;
        Drive drive = {
            .drive = number,
            .sector_bytes = params.bytes_per_sector,
            .sectors = params.sectors,
        };
        InstallIo target = {.context = &drive, .read = disk_read};
        drive.kind = install_target_kind(&target, bundle, params.sectors - 1, verify);
        if (drive.kind != INSTALL_INELIGIBLE)
            targets[count++] = drive;
    }
    return count;
}

void bios_installer_main(unsigned boot)
{
    serial_init();
    show("Bare86 BIOS installer\n");
    show("Bare86 installer: validating source\n");
    DriveParameters params;
    if (!parameters(boot, &params) || params.bytes_per_sector != INSTALL_SECTOR)
        goto bad_image;
    Drive source512 = {.drive = boot, .sector_bytes = INSTALL_SECTOR, .first = IMAGE_LBA, .sectors = params.sectors};
    if (!disk_io(&source512, HEADER_LBA, 1, data, EDD_READ))
        goto bad_image;
    BiosInstallHeader hdr = *(const BiosInstallHeader *)data;
    InstallImage image512 = hdr.image512;
    InstallImage image4k = hdr.image4k;
    InstallIo io512 = {.context = &source512, .read = disk_read};
    if (install_sector_size(&image512) != INSTALL_SECTOR ||
        params.sectors < (uint64_t)IMAGE_LBA + image512.sectors)
        goto bad_image;

    bool have_4k = false;
    Drive source4k = {
        .drive = boot,
        .sector_bytes = INSTALL_SECTOR,
        .first = hdr.image4k_lba,
        .sectors = params.sectors,
        .read_as_4k = true,
    };
    InstallIo io4k = {.context = &source4k, .read = disk_read};
    if (install_sector_size(&image4k) == INSTALL_SECTOR_4K) {
        if (hdr.image4k_lba < (uint64_t)IMAGE_LBA + image512.sectors ||
            hdr.image4k_lba > params.sectors ||
            (uint64_t)image4k.sectors * 8u > params.sectors - hdr.image4k_lba)
            goto bad_image;
        have_4k = true;
    }

    /* Inspect attached target sector sizes so we only CRC-validate bundles needed for present disks
     * (always validating image512 if no 4Kn target is present so bad-source checks stay strict). */
    bool need_512 = false, need_4k = false;
    for (unsigned number = HARD_DISK; number < HARD_DISK + 16; ++number) {
        DriveParameters tp;
        if (number == boot || !parameters(number, &tp) || (tp.flags & EDD_REMOVABLE))
            continue;
        if (tp.bytes_per_sector == INSTALL_SECTOR)
            need_512 = true;
        else if (tp.bytes_per_sector == INSTALL_SECTOR_4K && have_4k)
            need_4k = true;
    }
    if (!need_512 && !need_4k)
        need_512 = true;
    if (need_512 && !install_validate(&io512, &image512, mbr, data, CHUNK))
        goto bad_image;
    if (need_4k && !install_validate(&io4k, &image4k, mbr, data, CHUNK_4K))
        goto bad_image;

    Drive targets[MAX_TARGETS];
    unsigned count = find_targets(boot, &image512, &image4k, have_4k, targets);
    if (!count) {
        show("Bare86 installer: no eligible target\n");
        return;
    }
    static const char hex[] = "0123456789ABCDEF";
    show("Choose a blank disk or resume an interrupted installation. Escape cancels.\n");
    for (unsigned i = 0; i < count; ++i) {
        show_char((char)('1' + i));
        show(". BIOS disk 0x");
        show_char(hex[(targets[i].drive >> 4) & 15]);
        show_char(hex[targets[i].drive & 15]);
        show("  ");
        uint64_t mib = targets[i].sector_bytes == INSTALL_SECTOR_4K
                           ? (targets[i].sectors >> 8)
                           : (targets[i].sectors >> 11);
        if (mib <= UINT32_MAX)
            decimal((uint32_t)mib);
        else
            show(">4294967295");
        show(targets[i].sector_bytes == INSTALL_SECTOR_4K ? " MiB [4Kn]" : " MiB [512B]");
        show(targets[i].kind == INSTALL_RESUME ? " (resume)\n" : " (blank)\n");
        if (targets[i].kind == INSTALL_RESUME)
            show("Bare86 installer: resumable target\n");
    }
    show("Bare86 installer: select target\n");
    unsigned selected = bios_install_key();
    if (selected < '1' || selected - '1' >= count)
        goto canceled;
    Drive *drive = &targets[selected - '1'];
    const bool is_4k = drive->sector_bytes == INSTALL_SECTOR_4K;
    const InstallImage *chosen_image = is_4k ? &image4k : &image512;
    const InstallIo *chosen_source = is_4k ? &io4k : &io512;
    const unsigned chosen_chunk = is_4k ? CHUNK_4K : CHUNK;
    show(is_4k ? "Bare86 installer: selected 4Kn target\n" : "Bare86 installer: selected 512B target\n");
    show(drive->kind == INSTALL_RESUME ?
         "Resume writing the interrupted installation. Press Y to confirm.\n" :
         "The installer will overwrite the target region. Press Y to confirm.\n");
    show("Bare86 installer: confirm target\n");
    unsigned confirmation = bios_install_key();
    if (confirmation != 'y' && confirmation != 'Y')
        goto canceled;
    show("Checking the target and verifying the installation.\n");
    InstallIo target = {.context = drive, .read = disk_read, .write = disk_write};
    if (!parameters(drive->drive, &params) || params.sectors != drive->sectors ||
        params.bytes_per_sector != drive->sector_bytes || (params.flags & EDD_REMOVABLE) ||
        !chosen_source->read(chosen_source->context, 0, 1, mbr) ||
        !install_copy(chosen_source, &target, chosen_image, drive->sectors - 1, drive->kind,
                      mbr, data, verify, chosen_chunk)) {
        show("Bare86 installer: installation failed\n");
        return;
    }
    show("Bare86 installer: target installed and verified\n");
    show("Restart without the installer image.\n");
    return;

bad_image:
    show("Bare86 installer: source validation failed\n");
    return;
canceled:
    show("Bare86 installer: canceled\n");
}
