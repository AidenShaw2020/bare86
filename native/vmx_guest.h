/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FENIX86_VMX_GUEST_H
#define FENIX86_VMX_GUEST_H

#include "pc.h"

bool bare_vmx_start(PC *pc);
bool bare_vmx_host_irq_ready(void);
bool bare_vmx_step(PC *pc);
bool bare_vmx_reset_pc(PC *pc);

#endif
