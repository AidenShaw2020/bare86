/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FENIX86_MIRROR_H
#define FENIX86_MIRROR_H
#include "boot.h"
#include "settings.h"

bool chv_mirror_capture(void);
bool chv_mirror_enable(void);
void chv_mirror_disable(void);
bool chv_mirror_active(void);
void bare_mirror_register(const BareFramebuffer *primary, const BareFramebuffer *other, bool trained);
const BareFramebuffer *bare_mirror_target(const BareFramebuffer *primary);
#endif
