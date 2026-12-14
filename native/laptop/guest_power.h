/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_LAPTOP_GUEST_POWER_H
#define BARE86_LAPTOP_GUEST_POWER_H

#include "acpi_power.h"
#include <stdbool.h>

#include "laptop_power.h"
const AcpiPower *bare_guest_power_sample(BareLaptopPower *osd, unsigned events);

#endif
