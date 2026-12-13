/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "boot.h"
#include "efi.h"
#include "install-copy.h"
#include "install-fs.h"
#include <string.h>

enum { CHUNK = 64 * 1024, PAGE = 4096, MAX_TARGETS = 9 };
static const EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
static const EFI_GUID block_guid = EFI_BLOCK_IO_PROTOCOL_GUID;
static const EFI_GUID path_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
static const EFI_GUID fs_guid =
    {0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const EFI_GUID path_text_guid =
    {0x8b843e20, 0x8132, 0x4852, {0x90, 0xcc, 0x55, 0x1a, 0x4e, 0x4a, 0x7f, 0x1c}};

typedef struct {
    void *node_text;
    CHAR16 *(*path_text)(const EFI_DEVICE_PATH *, bool display_only, bool allow_shortcuts);
} PathToText;

typedef struct {
    EFI_BLOCK_IO_PROTOCOL *block;
    EFI_DEVICE_PATH *path;
    uint32_t media_id, sector_bytes;
    uint64_t last;
    unsigned bundle_index;
    InstallTarget kind;
} Target;

typedef struct {
    EfiInstallFile *file;
    unsigned sector_bytes;
} InstallSource;

typedef struct {
    EfiInstallFile *file;
    InstallImage header;
    unsigned sector_bytes;
    uint8_t *mbr;
} InstallBundle;

void install_show(EFI_SYSTEM_TABLE *system, const CHAR16 *text)
{
    if (system->ConOut)
        system->ConOut->OutputString(system->ConOut, text);
}

static bool exact(EfiInstallFile *file, void *output, size_t length)
{
    uint8_t *bytes = output;
    while (length) {
        size_t count = length;
        if (EFI_ERROR(file->read(file, &count, bytes)) || !count || count > length)
            return false;
        bytes += count;
        length -= count;
    }
    return true;
}

/* A filesystem handle often names a partition. Exclude its containing disk
 * by comparing complete device path nodes through the end of the disk path. */
static bool source_disk(const EFI_DEVICE_PATH *disk, const EFI_DEVICE_PATH *source)
{
    unsigned remaining = 4096;
    while (remaining >= sizeof(*disk) && !dp_end(disk) && !dp_end(source)) {
        if (disk->Length < sizeof(*disk) || disk->Length > remaining ||
            disk->Length != source->Length || memcmp(disk, source, disk->Length))
            return false;
        remaining -= disk->Length;
        disk = (const void *)((const uint8_t *)disk + disk->Length);
        source = (const void *)((const uint8_t *)source + source->Length);
    }
    return dp_end(disk);
}

static bool read_image(void *context, uint64_t lba, unsigned sectors, void *buffer)
{
    InstallSource *source = context;
    EfiInstallFile *file = source->file;
    return !EFI_ERROR(file->set_position(file, sizeof(InstallImage) + lba * source->sector_bytes)) &&
           exact(file, buffer, (size_t)sectors * source->sector_bytes);
}

static bool read_target(void *context, uint64_t lba, unsigned sectors, void *buffer)
{
    Target *disk = context;
    return !EFI_ERROR(disk->block->ReadBlocks(disk->block, disk->media_id, lba,
                                               (size_t)sectors * disk->sector_bytes, buffer));
}

static bool write_target(void *context, uint64_t lba, unsigned sectors, const void *buffer)
{
    Target *disk = context;
    return !EFI_ERROR(disk->block->WriteBlocks(disk->block, disk->media_id, lba,
                                                (size_t)sectors * disk->sector_bytes, buffer));
}

static bool flush_target(void *context)
{
    Target *disk = context;
    return !EFI_ERROR(disk->block->FlushBlocks(disk->block));
}

static unsigned find_targets(EFI_BOOT_SERVICES *bs, const EFI_DEVICE_PATH *source,
                             const InstallBundle *bundles, unsigned bundle_count,
                             uint8_t *scratch, Target targets[MAX_TARGETS])
{
    size_t handles_count;
    EFI_HANDLE *handles;
    if (EFI_ERROR(bs->LocateHandleBuffer(ByProtocol, &block_guid, NULL, &handles_count, &handles)))
        return 0;
    unsigned count = 0;
    for (size_t i = 0; i < handles_count && count < MAX_TARGETS; ++i) {
        Target candidate;
        if (EFI_ERROR(bs->HandleProtocol(handles[i], &block_guid, (void **)&candidate.block)) ||
            EFI_ERROR(bs->HandleProtocol(handles[i], &path_guid, (void **)&candidate.path)))
            continue;
        EFI_BLOCK_IO_MEDIA *m = candidate.block->Media;
        if (!m || !candidate.path || !m->MediaPresent || m->LogicalPartition || m->ReadOnly ||
            m->IoAlign > PAGE || source_disk(candidate.path, source))
            continue;
        unsigned matched = bundle_count;
        for (unsigned b = 0; b < bundle_count; ++b) {
            if (m->BlockSize == bundles[b].sector_bytes) {
                matched = b;
                break;
            }
        }
        if (matched >= bundle_count || m->LastBlock < (uint64_t)bundles[matched].header.sectors - 1)
            continue;
        candidate.media_id = m->MediaId;
        candidate.sector_bytes = bundles[matched].sector_bytes;
        candidate.last = m->LastBlock;
        candidate.bundle_index = matched;
        InstallIo target = {.context = &candidate, .read = read_target};
        candidate.kind = install_target_kind(&target, &bundles[matched].header, candidate.last, scratch);
        if (candidate.kind != INSTALL_INELIGIBLE)
            targets[count++] = candidate;
    }
    bs->FreePool(handles);
    return count;
}

uint16_t install_key(EFI_SYSTEM_TABLE *system)
{
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL *input = system->ConIn;
    if (!input)
        return 0;
    for (;;) {
        size_t index;
        EFI_EVENT event = input->WaitForKey;
        if (EFI_ERROR(system->BootServices->WaitForEvent(1, &event, &index)))
            return 0;
        EFI_INPUT_KEY pressed;
        EFI_STATUS status = input->ReadKeyStroke(input, &pressed);
        if (status == EFI_NOT_READY)
            continue;
        return EFI_ERROR(status) || pressed.ScanCode == 0x17 ? 0 : pressed.UnicodeChar;
    }
}

EFI_STATUS bare_install_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *system)
{
    EFI_BOOT_SERVICES *bs = system->BootServices;
    EFI_LOADED_IMAGE_PROTOCOL *loaded;
    EfiInstallFs *fs;
    EFI_DEVICE_PATH *source;
    bare_serial_init();
    if (EFI_ERROR(bs->HandleProtocol(image, &loaded_guid, (void **)&loaded)) ||
        EFI_ERROR(bs->HandleProtocol(loaded->DeviceHandle, &fs_guid, (void **)&fs)) ||
        EFI_ERROR(bs->HandleProtocol(loaded->DeviceHandle, &path_guid, (void **)&source)))
        return EFI_LOAD_ERROR;
    EfiInstallFile *root, *file;
    if (EFI_ERROR(fs->open_volume(fs, &root)))
        return EFI_LOAD_ERROR;
    EFI_STATUS status = root->open(root, &file, L"\\UPGRADE.TAG", 1, 0);
    if (status != EFI_NOT_FOUND) {
        if (status == EFI_SUCCESS) {
            char marker[8];
            size_t extra = 1;
            const bool valid = exact(file, marker, sizeof(marker)) && !memcmp(marker, "B86UPG01", sizeof(marker)) &&
                               file->read(file, &extra, marker) == EFI_SUCCESS && !extra;
            file->close(file);
            status = valid ? bs->SetWatchdogTimer(0, 0, 0, NULL) : EFI_LOAD_ERROR;
            if (status == EFI_SUCCESS)
                status = bare_upgrade(system, root, source, &fs_guid);
        }
        root->close(root);
        return status;
    }
    InstallBundle bundles[2];
    memset(bundles, 0, sizeof(bundles));
    unsigned bundle_count = 0;
    status = root->open(root, &bundles[0].file, L"\\INSTALL.PAK", 1, 0);
    if (EFI_ERROR(status)) {
        root->close(root);
        return status;
    }
    bundle_count = 1;
    EFI_STATUS st4k = root->open(root, &bundles[1].file, L"\\INST4K.PAK", 1, 0);
    root->close(root);
    if (st4k == EFI_SUCCESS) {
        bundle_count = 2;
    } else if (st4k != EFI_NOT_FOUND) {
        bundles[0].file->close(bundles[0].file);
        return st4k;
    }

    EFI_PHYSICAL_ADDRESS allocation = UINT32_MAX;
    const size_t pages = (2 * CHUNK + 2 * PAGE) / PAGE;
    status = EFI_LOAD_ERROR;
    for (unsigned b = 0; b < bundle_count; ++b) {
        if (!exact(bundles[b].file, &bundles[b].header, sizeof(bundles[b].header)))
            goto close;
        bundles[b].sector_bytes = install_sector_size(&bundles[b].header);
        if (!bundles[b].sector_bytes)
            goto close;
        if (b == 1 && (bundles[1].sector_bytes != INSTALL_SECTOR_4K ||
                       bundles[1].sector_bytes == bundles[0].sector_bytes))
            goto close;
    }
    if (EFI_ERROR(bs->AllocatePages(AllocateMaxAddress, EfiLoaderData, pages, &allocation)))
        goto close;
    bundles[0].mbr = (void *)(uintptr_t)allocation;
    bundles[1].mbr = bundles[0].mbr + PAGE;
    uint8_t *data = bundles[1].mbr + PAGE, *verify = data + CHUNK;
    for (unsigned b = 0; b < bundle_count; ++b) {
        InstallSource image_source = {.file = bundles[b].file, .sector_bytes = bundles[b].sector_bytes};
        InstallIo input = {.context = &image_source, .read = read_image};
        size_t extra = 1;
        if (!install_validate(&input, &bundles[b].header, bundles[b].mbr, data, CHUNK / bundles[b].sector_bytes) ||
            EFI_ERROR(bundles[b].file->read(bundles[b].file, &extra, data)) || extra) {
            install_show(system, L"Installation image validation failed.\r\n");
            goto release;
        }
    }
    status = bs->SetWatchdogTimer(0, 0, 0, NULL);
    if (EFI_ERROR(status))
        goto release;
    Target targets[MAX_TARGETS];
    unsigned count = find_targets(bs, source, bundles, bundle_count, verify, targets);
    status = EFI_NOT_FOUND;
    if (!count) {
        install_show(system, L"No blank disk or matching interrupted installation was found.\r\n");
        bare_serial("Bare86 installer: no eligible target\n");
        goto release;
    }
    install_show(system, L"Bare86 installer\r\nChoose a blank disk or resume an interrupted installation. Escape cancels.\r\n");
    PathToText *text = NULL;
    bs->LocateProtocol(&path_text_guid, NULL, (void **)&text);
    for (unsigned i = 0; i < count; ++i) {
        CHAR16 label[4] = {(CHAR16)(L'1' + i), L'.', L' ', 0};
        install_show(system, label);
        CHAR16 *name = text ? text->path_text(targets[i].path, false, false) : NULL;
        install_show(system, name ? name : L"Firmware disk");
        if (name)
            bs->FreePool(name);
        install_show(system, targets[i].sector_bytes == INSTALL_SECTOR_4K ? L" [4Kn]" : L" [512B]");
        install_show(system, targets[i].kind == INSTALL_RESUME ? L" (resume)\r\n" : L" (blank)\r\n");
        if (targets[i].kind == INSTALL_RESUME)
            bare_serial("Bare86 installer: resumable target\n");
    }
    bare_serial("Bare86 installer: select target\n");
    uint16_t selected = install_key(system);
    status = EFI_SUCCESS;
    if (selected < L'1' || selected >= L'1' + count)
        goto canceled;
    Target *disk = &targets[selected - L'1'];
    InstallBundle *bundle = &bundles[disk->bundle_index];
    bare_serial(bundle->sector_bytes == INSTALL_SECTOR_4K
                    ? "Bare86 installer: selected 4Kn target\n"
                    : "Bare86 installer: selected 512B target\n");
    install_show(system, disk->kind == INSTALL_RESUME ?
         L"Resume writing the interrupted installation. Press Y to confirm.\r\n" :
         L"Installation overwrites disk data. Press Y to confirm.\r\n");
    bare_serial("Bare86 installer: confirm target\n");
    uint16_t confirm = install_key(system);
    if (confirm != L'Y' && confirm != L'y')
        goto canceled;
    InstallSource chosen_source = {.file = bundle->file, .sector_bytes = bundle->sector_bytes};
    InstallIo chosen_input = {.context = &chosen_source, .read = read_image};
    InstallIo target = {.context = disk, .read = read_target, .write = write_target, .flush = flush_target};
    if (install_copy(&chosen_input, &target, &bundle->header, disk->last, disk->kind,
                     bundle->mbr, data, verify, CHUNK / bundle->sector_bytes)) {
        install_show(system, L"Installation verified. Restart using the installed disk.\r\n");
        bare_serial("Bare86 installer: target installed and verified\n");
    } else {
        status = EFI_DEVICE_ERROR;
        install_show(system, L"Installation stopped after a disk or verification error.\r\n");
        bare_serial("Bare86 installer: installation failed\n");
    }
    goto release;
canceled:
    bare_serial("Bare86 installer: canceled\n");
release:
    bs->FreePages(allocation, pages);
close:
    for (unsigned b = 0; b < bundle_count; ++b) {
        if (bundles[b].file)
            bundles[b].file->close(bundles[b].file);
    }
    return status;
}
