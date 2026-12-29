/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* Hooks in assembler, for the places in netemu that are patched to call straight into the module's image (ne_lat.c, ne_fix.c).
 * Rules: netemu may come here before the module is set up, and from its interrupt handler: no .data, no .bss, no stack, no calls. */
#ifndef PRISM_NE_HOOK_H
#define PRISM_NE_HOOK_H

#define STR(x)		#x
#define XSTR(x)		STR(x)
/* a function `name` for tools/ne_patch.py, its first instruction is `name`_code */
#define ENTRY(name, body) \
	__asm__( \
	".pushsection \".opd\",\"aw\"\n" \
	"	.align 3\n" \
	"	.globl " #name "\n" \
	"	.type " #name ",@function\n" \
	#name ":\n" \
	"	.quad " #name "_code,.TOC.@tocbase,0\n" \
	"	.size " #name ",24\n" \
	".popsection\n" \
	".pushsection \".text\"\n" \
	"	.align 2\n" \
	"	.globl " #name "_code\n" \
	#name "_code:\n" \
	body \
	".popsection\n")
/* the clock. Its low half reads 0 now and then (a fault of the chip): read again, as netemu does. The assembler's own mftb is another instruction */
#define CLOCK(reg, word) \
	"4:	.long	" word "\n" \
	"	cmpwi	0," reg ",0\n" \
	"	beq-	0,4b\n"

#endif
