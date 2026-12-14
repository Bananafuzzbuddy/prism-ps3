/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
#ifndef PRISM_NE_LIMG_H
#define PRISM_NE_LIMG_H

#include "ne.h"

/* Fill buf (size >= 16) with the "LIMG" header the emulator's first disc-image read expects. */
void ne_limg_header(u8 *buf, u32 size, u64 img_bytes, int is_cd, int is_raw);

#endif
