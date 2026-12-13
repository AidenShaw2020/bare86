/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "laptop_power.h"
#include <uacpi/uacpi.h>
#include <uacpi/utilities.h>

static bool package_integer(uacpi_object_array values, unsigned index, uacpi_u64 *value)
{
    return index < values.count &&
           uacpi_object_get_integer(values.objects[index], value) == UACPI_STATUS_OK;
}

static bool battery_information(uacpi_namespace_node *node, bool extended,
                                uint32_t info[BARE_BATTERY_INFO_COUNT], uint32_t *unit)
{
    static const uint8_t bix_indices[] = {1, 2, 3, 4, 5, 6, 7, 14, 15};
    const unsigned unit_index = extended ? 1 : 0;
    const unsigned full_index = extended ? 3 : 2;
    uacpi_object *result;
    if (uacpi_eval_package(node, extended ? "_BIX" : "_BIF", NULL, &result) != UACPI_STATUS_OK)
        return false;
    uacpi_object_array values;
    uacpi_u64 revision, power_unit, full;
    bool valid = uacpi_object_get_package(result, &values) == UACPI_STATUS_OK &&
                 (!extended || (package_integer(values, 0, &revision) && revision <= 1)) &&
                 package_integer(values, unit_index, &power_unit) && power_unit <= 1;
    if (valid) {
        *unit = (uint32_t)power_unit;
        valid = package_integer(values, full_index, &full) && full <= UINT32_MAX &&
                (!extended || full != 0);
    }
    if (valid) {
        for (unsigned i = 0; i < BARE_BATTERY_INFO_COUNT; ++i) {
            uacpi_u64 value;
            const unsigned offset = extended ? bix_indices[i] : i;
            info[i] = package_integer(values, offset, &value) && value <= UINT32_MAX ?
                      (uint32_t)value : UINT32_MAX;
        }
    }
    uacpi_object_unref(result);
    return valid;
}

void bare_laptop_battery_static(uacpi_namespace_node *node, uint32_t info[BARE_BATTERY_INFO_COUNT])
{
    uint32_t bix_unit = UINT32_MAX, bif_unit = UINT32_MAX;
    if (battery_information(node, true, info, &bix_unit))
        return;
    /* _BST shares the unit with static metadata. A recognizable _BIX unit
       rules out an incompatible _BIF even when _BIX has a malformed field. */
    if (battery_information(node, false, info, &bif_unit) &&
        (bix_unit == UINT32_MAX || bix_unit == bif_unit))
        return;
    for (unsigned i = 0; i < BARE_BATTERY_INFO_COUNT; ++i)
        info[i] = UINT32_MAX;
}

static BareBattery read_battery(uacpi_namespace_node *node)
{
    BareBattery battery = {.percent = BARE_BATTERY_UNKNOWN_PERCENT};
    uacpi_object *result;
    if (uacpi_eval_package(node, "_BST", NULL, &result) != UACPI_STATUS_OK)
        return battery;
    uacpi_object_array values;
    uacpi_u64 state, remaining = UINT32_MAX;
    if (uacpi_object_get_package(result, &values) == UACPI_STATUS_OK) {
        if (package_integer(values, 0, &state) && state < UINT32_MAX) {
            battery.state_known = true;
            battery.discharging = (state & 1) != 0;
            battery.charging = (state & 2) != 0;
            battery.critical = (state & 4) != 0;
        }
        package_integer(values, 2, &remaining);
    }
    uacpi_object_unref(result);
    if (remaining < UINT32_MAX) {
        uint32_t info[BARE_BATTERY_INFO_COUNT];
        bare_laptop_battery_static(node, info);
        const uint32_t full = info[BARE_BATTERY_INFO_FULL];
        if (full && full != UINT32_MAX)
            battery.percent = remaining >= full ? 100 : (uint8_t)((remaining * 100 + full / 2) / full);
    }
    return battery;
}

static uacpi_iteration_decision battery_device(void *user, uacpi_namespace_node *node, uacpi_u32 depth)
{
    (void)depth;
    BareLaptopPower *power = user;
    uacpi_u64 state;
    const uacpi_status status = uacpi_eval_integer(node, "_STA", NULL, &state);
    if (status != UACPI_STATUS_NOT_FOUND && (status != UACPI_STATUS_OK || !(state & 0x10)))
        return UACPI_ITERATION_DECISION_CONTINUE;
    if (power->battery_count == BARE_LAPTOP_MAX_BATTERIES) {
        power->battery_list_incomplete = true;
        return UACPI_ITERATION_DECISION_BREAK;
    }
    power->battery[power->battery_count++] = read_battery(node);
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static uacpi_iteration_decision lid_device(void *user, uacpi_namespace_node *node, uacpi_u32 depth)
{
    (void)depth;
    uacpi_u64 state;
    if (uacpi_eval_integer(node, "_LID", NULL, &state) != UACPI_STATUS_OK)
        return UACPI_ITERATION_DECISION_CONTINUE;
    BareLid *sample = user;
    const BareLid reported = state ? BARE_LID_OPEN : BARE_LID_CLOSED;
    if (*sample != BARE_LID_UNKNOWN && *sample != reported) {
        *sample = BARE_LID_UNKNOWN;
        return UACPI_ITERATION_DECISION_BREAK;
    }
    *sample = reported;
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static uacpi_iteration_decision ac_device(void *user, uacpi_namespace_node *node, uacpi_u32 depth)
{
    (void)depth;
    uacpi_u64 state;
    if (uacpi_eval_integer(node, "_PSR", NULL, &state) != UACPI_STATUS_OK || state > 1)
        return UACPI_ITERATION_DECISION_CONTINUE;
    ((BareLaptopPower *)user)->ac = state ? BARE_AC_ONLINE : BARE_AC_OFFLINE;
    return state ? UACPI_ITERATION_DECISION_BREAK : UACPI_ITERATION_DECISION_CONTINUE;
}

void bare_laptop_power_read(BareLaptopPower *power)
{
    *power = (BareLaptopPower){0};
    uacpi_find_devices("PNP0C0A", battery_device, power);
    power->lid = bare_laptop_lid_read();
    uacpi_find_devices("ACPI0003", ac_device, power);
}

BareLid bare_laptop_lid_read(void)
{
    BareLid sample = BARE_LID_UNKNOWN;
    if (uacpi_find_devices("PNP0C0D", lid_device, &sample) != UACPI_STATUS_OK)
        return BARE_LID_UNKNOWN;
    return sample;
}

BareAcPower bare_laptop_ac_read(void)
{
    BareLaptopPower power = {0};
    uacpi_find_devices("ACPI0003", ac_device, &power);
    return power.ac;
}
