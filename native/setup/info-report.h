/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FENIX86_INFO_REPORT_H
#define FENIX86_INFO_REPORT_H
#include "disk-report.h"

enum { REPORT_INFO = 0x494e464f, INFO_LINES = 156 };
typedef struct { char key[17], value[51]; } InfoLine;
typedef struct { uint32_t state, count; InfoLine line[INFO_LINES]; } InfoReport;
_Static_assert(sizeof(InfoReport) <= sizeof(DiskReport), "shared diagnostic mailbox");
#endif
