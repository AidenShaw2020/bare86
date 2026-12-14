/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../efi/fatfs/rename.h"
#include "../efi/fatfs/ff.h"
#include "../efi/fatfs/diskio.h"
#include "usb_storage.h"
#include "ftp/volumes.h"
#include "usb_images.h"
#include "floppy_geometry.h"
#include <string.h>

/* This volume is private to the OSD. Never pass it to the guest as a disk.
 * Pin an open ISO to the selected transport. Floppies are copied to RAM. */
static FATFS volume;
static FIL files[IMAGE_SLOTS];
static bool active[IMAGE_SLOTS], mounted;
static struct { char name[256]; bool folder; } entries[256];
static char directory[512];
static unsigned count;
static bool listing_floppy;

DSTATUS disk_status(BYTE drive)
{
    if (drive) return !bare_ftp_sector_size(drive) ? STA_NOINIT :
                      bare_ftp_writable(drive) ? 0 : STA_PROTECT;
    return !drive && bare_usb_images_ready() ? STA_PROTECT : STA_NOINIT;
}
DSTATUS disk_initialize(BYTE drive) { return disk_status(drive); }
DRESULT disk_read(BYTE drive, BYTE *dst, LBA_t lba, UINT n)
{
    if (drive) return bare_ftp_io(drive, lba, n, dst, false) ? RES_OK : RES_ERROR;
    return bare_usb_images_read(lba, n, dst) ? RES_OK : RES_ERROR;
}
DRESULT disk_write(BYTE drive, const BYTE *src, LBA_t lba, UINT n)
{
    if (bare_ftp_writable(drive))
        return bare_ftp_io(drive, lba, n, (uint8_t *)src, true) ? RES_OK : RES_ERROR;
    return RES_WRPRT;
}
DRESULT disk_ioctl(BYTE drive, BYTE cmd, void *arg)
{
    if (cmd == GET_SECTOR_SIZE && arg) {
        *(WORD *)arg = drive ? bare_ftp_sector_size(drive) : 512;
        return *(WORD *)arg ? RES_OK : RES_ERROR;
    }
    if (cmd == CTRL_SYNC && bare_ftp_writable(drive)) return RES_OK;
    return RES_PARERR;
}
DWORD get_fattime(void) { return 0; }

static bool matches(const char *name, bool floppy)
{
    const char *ext = strrchr(name, '.');
    if (!ext || strlen(ext) != 4)
        return false;
    char suffix[] = {(char)(ext[1] | 32), (char)(ext[2] | 32), (char)(ext[3] | 32), 0};
    return floppy ? (!strcmp(suffix, "img") || !strcmp(suffix, "ima") || !strcmp(suffix, "flp"))
                  : (!strcmp(suffix, "iso") || !strcmp(suffix, "img") ||
                     !strcmp(suffix, "hdd") || !strcmp(suffix, "raw") || !strcmp(suffix, "vhd"));
}

bool bare_images_scan(bool high, bool floppy, const char *path)
{
    DIR dir;
    FILINFO info;
    count = 0;
    listing_floppy = floppy;
    if (!path || path[0] != '/' || strlen(path) >= sizeof(directory))
        return false;
    bool pinned = false;
    for (unsigned i = 0; i < IMAGE_SLOTS; ++i) pinned |= active[i];
    if (!pinned && (!mounted || !strcmp(path, "/"))) {
        f_mount(NULL, "0:", 0);
        mounted = false;
        if (!bare_usb_images_start(high) || f_mount(&volume, "0:", 1) != FR_OK)
            return false;
        mounted = true;
    }
    if (!mounted || !bare_usb_images_ready() || f_opendir(&dir, path) != FR_OK)
        return false;
    strcpy(directory, path);
    FRESULT result = FR_OK;
    for (unsigned i = 0; i < 8192 && count < 256; ++i) {
        result = f_readdir(&dir, &info);
        if (result != FR_OK || !info.fname[0])
            break;
        bool folder = (info.fattrib & AM_DIR) != 0;
        if ((info.fattrib & (AM_HID | AM_SYS)) || info.fname[0] == '.' ||
            (!folder && !matches(info.fname, floppy)))
            continue;
        strcpy(entries[count].name, info.fname);
        entries[count++].folder = folder;
    }
    f_closedir(&dir);
    return result == FR_OK;
}
unsigned bare_images_count(void) { return count; }
const char *bare_image_name(unsigned i) { return i < count ? entries[i].name : ""; }
bool bare_image_folder(unsigned i) { return i < count && entries[i].folder; }

bool bare_image_iso(unsigned i)
{
    if (i >= count || entries[i].folder) return false;
    const char *suffix = strrchr(entries[i].name, '.');
    return suffix && !strcasecmp(suffix, ".iso");
}

uint32_t bare_image_open(unsigned slot, unsigned i)
{
    char path[768];
    bool floppy = slot < IMAGE_IDE1;
    if (slot >= IMAGE_SLOTS || active[slot] || floppy != listing_floppy || i >= count || entries[i].folder ||
        !bare_usb_images_ready())
        return 0;
    strcpy(path, directory);
    strcpy(path + strlen(path), entries[i].name);
    FIL *file = &files[slot];
    if (f_open(file, path, FA_READ) != FR_OK)
        return 0;
    uint32_t size = f_size(file);
    if (floppy ? !floppy_image_geometry(size).drive_type : (bare_image_iso(i) ? (!size || size % 2048) : (size < 368640 || size % 512))) {
        f_close(file);
        return 0;
    }
    active[slot] = true;
    return size;
}

bool bare_image_read(unsigned slot, uint32_t at, void *data, unsigned size)
{
    if (slot >= IMAGE_SLOTS) return false;
    FIL *file = &files[slot];
    UINT done;
    return active[slot] && bare_usb_images_ready() && at <= f_size(file) &&
           size <= f_size(file) - at && f_lseek(file, at) == FR_OK &&
           f_read(file, data, size, &done) == FR_OK && done == size;
}

void bare_image_close(unsigned slot)
{
    if (slot >= IMAGE_SLOTS) return;
    if (active[slot])
        f_close(&files[slot]);
    active[slot] = false;
}
