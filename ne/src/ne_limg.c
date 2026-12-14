/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
#include "ne_limg.h"

#ifdef NE_HOST
#include <string.h>
#else
#include "ne_libc.h"
#endif

static void put32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24);
	p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);
	p[3] = (u8)v;
}

void ne_limg_header(u8 *buf, u32 size, u64 img_bytes, int is_cd, int is_raw)
{
	u32 secsz = (is_cd && is_raw) ? 0x930 : 0x800;

	memset(buf, 0, size);
	put32(buf + 0, 0x4C494D47u);
	put32(buf + 4, is_cd ? 2u : 1u);
	put32(buf + 8, (u32)(img_bytes / secsz));
	put32(buf + 12, secsz);
}
