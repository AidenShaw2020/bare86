/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_SETTINGS_H
#define BARE86_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#define BARE_SETTINGS_SECTORS 2048u

bool bare_settings_identity(const uint8_t *header);
bool bare_settings_block_identity(const uint8_t *header, unsigned block_bytes);
void bare_settings_open(uint32_t flags);
void bare_settings_load(void);
void bare_settings_restore(void);
const int *bare_settings_wgpu_options(int *count);
int bare_settings_wgpu_get(void);
void bare_settings_wgpu_set(int mib);
enum { BARE_AUDIO_AUTO, BARE_AUDIO_ANALOG, BARE_AUDIO_DIGITAL, BARE_AUDIO_OFF };
const int *bare_settings_audio_options(int *count);
int bare_settings_audio_get(void);
void bare_settings_audio_set(int route);
uint32_t bare_settings_audio_flags(void);
typedef enum {
    BARE_HDA_ANALOG_AUTO, BARE_HDA_ANALOG_LINE_OUT, BARE_HDA_ANALOG_SPEAKER, BARE_HDA_ANALOG_HEADPHONES,
} BareHdaAnalogPreference;
const int *bare_settings_hda_analog_options(int *count);
int bare_settings_hda_analog_get(void);
void bare_settings_hda_analog_set(int preference);
void bare_settings_revert_boot_changes(void);
bool bare_settings_reserved(unsigned ata_slot);
bool bare_settings_available(void);
void bare_s3_pata_settings_suspend(void);
void bare_s3_pata_settings_resume(void);
bool bare_settings_save(void);

#endif
