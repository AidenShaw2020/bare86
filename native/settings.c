/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "settings.h"
#include "ata.h"
#include "host_audio.h"
#include "config_save.h"
#include "payload.h"
#include "storage_pci.h"
#include <stddef.h>
#include <string.h>

static const uint8_t identity[512] = "BARE86-SETTINGS1";
static const char record_magic[] = "B86CFG01";

typedef struct {
    int (*get)(void);
    void (*set)(int);
    unsigned lower, upper;
} Setting;

#define SETTING(name, low, high) {config_get_##name, config_set_##name, low, high}
/* The order is part of the first on-disk record format. */
static const Setting fields[] = {
    SETTING(volume, 0, 16),
    SETTING(pcspeaker, 0, 1), SETTING(adlib, 0, 1),
    SETTING(soundblaster, 0, 1), SETTING(mpu401, 0, 1), SETTING(tandy, 0, 1),
    SETTING(covox, 0, 1), SETTING(dss, 0, 1),
    SETTING(mix_pcspeaker, 0, 16), SETTING(mix_adlib, 0, 16), SETTING(mix_soundblaster, 0, 16),
    SETTING(mix_midi, 0, 16), SETTING(mix_tandy, 0, 16), SETTING(mix_covox, 0, 16),
    SETTING(mouse_speed, 25, 400), SETTING(mouse_invert_y, 0, 1),
};
enum { FIELD_COUNT = sizeof(fields) / sizeof(fields[0]) };

typedef struct {
    char magic[8];
    uint32_t generation;
    uint16_t values[FIELD_COUNT];
    /* Zero preserves the payload default for records from older builds. */
    uint8_t wgpu_choice;
    uint8_t audio_route;
    uint8_t hda_analog_preference;
    uint8_t reserved[512 - 19 - 2 * FIELD_COUNT];
    uint32_t crc;
} Record;

_Static_assert(sizeof(Record) == 512 && offsetof(Record, crc) == 508, "settings record layout");
static BareAta disk;
static unsigned reserved_slots;
static bool available;
static Record restored;
static bool restored_valid, pata_settings_saved;
static uint8_t pata_settings_digest[32];
static const int wgpu_options[] = {0, 1, 32, 64, 128};
static int wgpu_ceiling, wgpu_pending, wgpu_saved;
static uint32_t audio_allowed;
static int audio_options[4] = { BARE_AUDIO_AUTO };
static int audio_count = 1, audio_pending, audio_saved;
static const int hda_analog_options[] = {
    BARE_HDA_ANALOG_AUTO, BARE_HDA_ANALOG_SPEAKER, BARE_HDA_ANALOG_HEADPHONES, BARE_HDA_ANALOG_LINE_OUT,
};
static int hda_analog_pending, hda_analog_saved;
enum { WGPU_SAVED_OFF = 255 };
static enum { SETTINGS_ATA, SETTINGS_AHCI, SETTINGS_NVME } transport;

static uint32_t checksum(const Record *record)
{
    const uint8_t *bytes = (const uint8_t *)record;
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < offsetof(Record, crc); ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

static bool valid(const Record *record)
{
    if (memcmp(record->magic, record_magic, sizeof(record->magic)) || record->crc != checksum(record))
        return false;
    for (unsigned i = 0; i < FIELD_COUNT; ++i)
        if (record->values[i] < fields[i].lower || record->values[i] > fields[i].upper)
            return false;
    return true;
}

bool bare_settings_identity(const uint8_t *header)
{
    return header && !memcmp(header, identity, sizeof(identity));
}

bool bare_settings_block_identity(const uint8_t *header, unsigned block_bytes)
{
    static const uint8_t identity_4k[512] = "BARE86-SETTINGS4K1";
    if (!header)
        return false;
    if (block_bytes == 4096)
        return !memcmp(header, identity_4k, sizeof(identity_4k));
    return block_bytes == 512 && bare_settings_identity(header);
}

static bool is_settings_disk(const BareAta *ata)
{
    uint8_t header[512];
    return ata->sectors == BARE_SETTINGS_SECTORS && bare_ata_read(ata, 0, header) &&
           bare_settings_identity(header);
}

static bool read_sector(unsigned lba, uint8_t *data)
{
    if (transport == SETTINGS_NVME)
        return bare_nvme_settings_read(lba, data);
    if (transport == SETTINGS_AHCI)
        return bare_ahci_settings_read(lba, data);
    return bare_ata_read(&disk, lba, data);
}

static bool write_sector(unsigned lba, const uint8_t *data)
{
    if (transport == SETTINGS_NVME)
        return bare_nvme_settings_write(lba, data);
    if (transport == SETTINGS_AHCI)
        return bare_ahci_settings_write(lba, data);
    return bare_ata_write(&disk, lba, data);
}

void bare_settings_open(uint32_t flags)
{
    wgpu_ceiling = (int)bare_wgpu_workspace_mib(flags);
    wgpu_pending = wgpu_saved = wgpu_ceiling;
    audio_allowed = flags & BARE_AUDIO_FLAGS;
    audio_count = 1;
    audio_pending = audio_saved = BARE_AUDIO_AUTO;
    hda_analog_pending = hda_analog_saved = BARE_HDA_ANALOG_AUTO;
    if (audio_allowed & BARE_HDA_AUDIO)
        audio_options[audio_count++] = BARE_AUDIO_ANALOG;
    if (audio_allowed & BARE_DISPLAY_AUDIO)
        audio_options[audio_count++] = BARE_AUDIO_DIGITAL;
    if (audio_allowed)
        audio_options[audio_count++] = BARE_AUDIO_OFF;
    if (!(flags & BARE_SETTINGS_DISK))
        return;
    unsigned count = 0;
    for (unsigned slot = 1; slot <= 2; ++slot) {
        BareAta candidate;
        if (slot == 2 && (flags & BARE_EXTERNAL_ATAPI))
            continue;
        if (bare_ata_open(&candidate, slot) && is_settings_disk(&candidate)) {
            reserved_slots |= 1u << slot;
            disk = candidate;
            ++count;
        }
    }
    unsigned sata = bare_ahci_settings_count();
    unsigned nvme = bare_nvme_settings_count();
    available = count + sata + nvme == 1;
    if (available && nvme) {
        transport = SETTINGS_NVME;
        bare_serial("Bare86: NVMe settings disk selected\n");
    } else if (available && sata) {
        transport = SETTINGS_AHCI;
        bare_serial("Bare86: SATA settings disk selected\n");
    }
    bare_serial(available ? "Bare86: settings disk ready\n" :
                            "Bare86: settings disk missing or ambiguous\n");
}

bool bare_settings_reserved(unsigned slot) { return (reserved_slots & (1u << slot)) != 0; }
bool bare_settings_available(void) { return available; }

void bare_s3_pata_settings_suspend(void)
{
    pata_settings_saved = false;
    if (!available || transport != SETTINGS_ATA)
        return;
    pata_settings_saved = bare_ata_s3_save(&disk, true, pata_settings_digest) && is_settings_disk(&disk);
    if (!pata_settings_saved) {
        available = false;
        bare_serial("Bare86: S3 PATA settings unavailable\n");
    }
}

void bare_s3_pata_settings_resume(void)
{
    if (!pata_settings_saved)
        return;
    pata_settings_saved = false;
    available = bare_ata_s3_restore(&disk, pata_settings_digest) && is_settings_disk(&disk);
    bare_serial(available ? "Bare86: S3 PATA settings restored\n" :
                            "Bare86: S3 PATA settings unavailable\n");
}

static int newest(const Record records[2], bool read_a, bool read_b)
{
    bool a = read_a && valid(&records[0]), b = read_b && valid(&records[1]);
    if (a && b)
        return (int32_t)(records[1].generation - records[0].generation) > 0 ? 1 : 0;
    return a ? 0 : (b ? 1 : -1);
}

const int *bare_settings_wgpu_options(int *count)
{
    int n = 0;
    while (n < (int)(sizeof(wgpu_options) / sizeof(wgpu_options[0])) &&
           wgpu_options[n] <= wgpu_ceiling)
        ++n;
    if (count)
        *count = n;
    return wgpu_options;
}

int bare_settings_wgpu_get(void) { return wgpu_pending; }

void bare_settings_wgpu_set(int mib)
{
    int count;
    const int *options = bare_settings_wgpu_options(&count);
    for (int i = 0; i < count; ++i)
        if (mib == options[i]) {
            wgpu_pending = mib;
            return;
        }
}

const int *bare_settings_audio_options(int *count)
{
    if (count)
        *count = audio_count;
    return audio_options;
}

int bare_settings_audio_get(void) { return audio_pending; }

void bare_settings_audio_set(int route)
{
    for (int i = 0; i < audio_count; ++i)
        if (route == audio_options[i]) {
            audio_pending = route;
            return;
        }
}

uint32_t bare_settings_audio_flags(void)
{
    switch (audio_pending) {
    case BARE_AUDIO_ANALOG: return audio_allowed & BARE_HDA_AUDIO;
    case BARE_AUDIO_DIGITAL: return audio_allowed & BARE_DISPLAY_AUDIO;
    case BARE_AUDIO_OFF: return 0;
    default: return audio_allowed;
    }
}

const int *bare_settings_hda_analog_options(int *count)
{
    if (count)
        *count = audio_allowed & BARE_HDA_AUDIO ? sizeof(hda_analog_options) / sizeof(hda_analog_options[0]) : 1;
    return hda_analog_options;
}

int bare_settings_hda_analog_get(void) { return hda_analog_pending; }

void bare_settings_hda_analog_set(int preference)
{
    int count;
    const int *options = bare_settings_hda_analog_options(&count);
    for (int i = 0; i < count; ++i)
        if (preference == options[i]) {
            hda_analog_pending = preference;
            bare_audio_set_analog_preference((BareHdaAnalogPreference)preference);
            return;
        }
}

void bare_settings_revert_boot_changes(void)
{
    wgpu_pending = wgpu_saved;
    audio_pending = audio_saved;
}

void bare_settings_load(void)
{
    if (!available)
        return;
    Record records[2];
    bool a = read_sector(1, (uint8_t *)&records[0]);
    bool b = read_sector(2, (uint8_t *)&records[1]);
    int current = newest(records, a, b);
    if (current < 0)
        return;
    restored = records[current];
    restored_valid = true;
    if (restored.wgpu_choice)
        bare_settings_wgpu_set(restored.wgpu_choice == WGPU_SAVED_OFF ? 0 : restored.wgpu_choice);
    wgpu_saved = wgpu_pending;
    bare_settings_audio_set(restored.audio_route);
    audio_saved = audio_pending;
    bare_settings_hda_analog_set(restored.hda_analog_preference);
    hda_analog_saved = hda_analog_pending;
}

void bare_settings_restore(void)
{
    if (!restored_valid)
        return;
    for (unsigned i = 0; i < FIELD_COUNT; ++i)
        fields[i].set(restored.values[i]);
    config_apply_all();
    config_clear_changes();
    bare_serial("Bare86: saved settings restored\n");
}

bool bare_settings_save(void)
{
    uint8_t header[512];
    if (!available)
        return false;
    /* PCI storage backends check their native block identity before writing. */
    if (transport == SETTINGS_ATA && (!read_sector(0, header) || !bare_settings_identity(header)))
        return false;
    Record records[2];
    if (!read_sector(1, (uint8_t *)&records[0]) ||
        !read_sector(2, (uint8_t *)&records[1]))
        return false;
    int current = newest(records, true, true);
    unsigned lba = current == 0 ? 2 : 1;
    Record next = {.generation = current < 0 ? 1 : records[current].generation + 1};
    memcpy(next.magic, record_magic, sizeof(next.magic));
    for (unsigned i = 0; i < FIELD_COUNT; ++i)
        next.values[i] = (uint16_t)fields[i].get();
    /* A payload that has no workspace must leave any saved GPU choice intact. */
    next.wgpu_choice = current < 0 ? 0 : records[current].wgpu_choice;
    if (wgpu_ceiling && wgpu_pending != wgpu_saved)
        next.wgpu_choice = (uint8_t)(wgpu_pending ? wgpu_pending : WGPU_SAVED_OFF);
    next.audio_route = current < 0 ? 0 : records[current].audio_route;
    if (audio_allowed && audio_pending != audio_saved)
        next.audio_route = (uint8_t)audio_pending;
    next.hda_analog_preference = current < 0 ? 0 : records[current].hda_analog_preference;
    if ((audio_allowed & BARE_HDA_AUDIO) && hda_analog_pending != hda_analog_saved)
        next.hda_analog_preference = (uint8_t)hda_analog_pending;
    next.crc = checksum(&next);
    if (!write_sector(lba, (const uint8_t *)&next) ||
        !read_sector(lba, (uint8_t *)&records[0]) ||
        memcmp(&next, &records[0], sizeof(next)))
        return false;
    wgpu_saved = wgpu_pending;
    audio_saved = audio_pending;
    hda_analog_saved = hda_analog_pending;
    config_clear_changes();
    bare_serial("Bare86: settings saved and verified\n");
    return true;
}
