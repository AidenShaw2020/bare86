/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "guest_power.h"
#include "laptop_power.h"
#include <uacpi/namespace.h>
#include <uacpi/uacpi.h>
#include <uacpi/utilities.h>

static uacpi_namespace_node *bays[ACPI_BATTERY_COUNT];
static unsigned bay_count;
static AcpiPower snapshot;

static uacpi_iteration_decision find_bay(void *unused, uacpi_namespace_node *node, uacpi_u32 depth)
{
    static const char *const battery_ids[] = {"PNP0C0A", NULL};
    (void)unused;
    (void)depth;
    if (uacpi_device_matches_pnp_id(node, battery_ids)) {
        bays[bay_count++] = node;
        if (bay_count == ACPI_BATTERY_COUNT)
            return UACPI_ITERATION_DECISION_BREAK;
    }
    return UACPI_ITERATION_DECISION_CONTINUE;
}

bool bare_guest_power_discover(void)
{
    bay_count = 0;
    snapshot = (AcpiPower){0};
    uacpi_namespace_for_each_child(uacpi_namespace_root(), find_bay, NULL,
                                   UACPI_OBJECT_DEVICE_BIT, UACPI_MAX_DEPTH_ANY, NULL);
    return bay_count != 0;
}

static bool battery_package(uacpi_namespace_node *node, const char *name,
                            const uint8_t *indices, uint32_t *output, unsigned count)
{
    uacpi_object *result;
    if (uacpi_eval_package(node, name, NULL, &result) != UACPI_STATUS_OK)
        return false;
    uacpi_object_array values;
    const bool unpacked = uacpi_object_get_package(result, &values) == UACPI_STATUS_OK;
    if (unpacked) {
        for (unsigned i = 0; i < count; ++i) {
            uacpi_u64 value;
            output[i] = indices[i] < values.count &&
                        uacpi_object_get_integer(values.objects[indices[i]], &value) == UACPI_STATUS_OK &&
                        value <= INT32_MAX ? (uint32_t)value : UINT32_MAX;
        }
    }
    uacpi_object_unref(result);
    return unpacked;
}

static uint32_t convert_charge_units(uint32_t value, uint32_t millivolts)
{
    if (value == UINT32_MAX || millivolts == UINT32_MAX || !millivolts)
        return UINT32_MAX;
    uint64_t converted = ((uint64_t)value * millivolts + 500) / 1000;
    return converted <= INT32_MAX ? (uint32_t)converted : UINT32_MAX;
}

static void sample_bay(uacpi_namespace_node *node, AcpiBattery *battery)
{
    uint32_t status;
    if (uacpi_eval_sta(node, &status) != UACPI_STATUS_OK)
        return;
    if (!(status & 0x10)) {
        /* ACPI reports the bay itself as present even when its pack is out. */
        *battery = (AcpiBattery){.value = {[ACPI_BAT_STATUS] = 0x0f}};
        return;
    }

    static const uint8_t bst_indices[] = {0, 1, 2, 3};
    _Static_assert((int)BARE_BATTERY_INFO_COUNT == (int)ACPI_BAT_STATE, "battery static field order");
    uint32_t info[BARE_BATTERY_INFO_COUNT];
    bare_laptop_battery_static(node, info);
    AcpiBattery current = {.value = {[ACPI_BAT_STATUS] = 0x1f}};
    for (unsigned i = ACPI_BAT_DESIGN; i < ACPI_BAT_FIELDS; ++i)
        current.value[i] = UINT32_MAX;
    for (unsigned i = ACPI_BAT_DESIGN; i < ACPI_BAT_STATE; ++i)
        current.value[i] = info[i] <= INT32_MAX ? info[i] : UINT32_MAX;
    battery_package(node, "_BST", bst_indices, &current.value[ACPI_BAT_STATE], sizeof(bst_indices));

    /* A guest can combine multiple packs only when they use the same units. */
    const uint32_t unit = info[BARE_BATTERY_INFO_UNIT];
    if (unit != 0) {
        const uint32_t nominal = unit == 1 ? current.value[ACPI_BAT_DESIGN_VOLTAGE] : UINT32_MAX;
        current.value[ACPI_BAT_DESIGN] = convert_charge_units(current.value[ACPI_BAT_DESIGN], nominal);
        current.value[ACPI_BAT_FULL] = convert_charge_units(current.value[ACPI_BAT_FULL], nominal);
        for (unsigned i = ACPI_BAT_WARNING; i <= ACPI_BAT_GRANULARITY2; ++i)
            current.value[i] = convert_charge_units(current.value[i], nominal);
        current.value[ACPI_BAT_REMAINING] = convert_charge_units(current.value[ACPI_BAT_REMAINING], nominal);
        current.value[ACPI_BAT_RATE] = convert_charge_units(current.value[ACPI_BAT_RATE],
            unit == 1 ? current.value[ACPI_BAT_VOLTAGE] : UINT32_MAX);
    }
    if (current.value[ACPI_BAT_TECH] > 1)
        current.value[ACPI_BAT_TECH] = 0;
    if (current.value[ACPI_BAT_STATE] != UINT32_MAX)
        current.value[ACPI_BAT_STATE] &= 7;
    *battery = current;
}

const AcpiPower *bare_guest_power_sample(AcpiAdapter adapter)
{
    for (unsigned i = 0; i < bay_count; ++i)
        sample_bay(bays[i], &snapshot.battery[i]);
    if (adapter != ACPI_ADAPTER_UNKNOWN)
        snapshot.adapter = adapter;
    return &snapshot;
}
