/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_VMX_GUEST_H
#define BARE86_VMX_GUEST_H

#include "pc.h"

bool bare_vmx_start(PC *pc);
bool bare_vmx_step(PC *pc);
bool bare_vmx_reset_pc(PC *pc);

#endif
