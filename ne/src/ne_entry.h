/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* NE_ENTRY: a C function netemu calls with ITS OWN r2 (a patched bl, or Cobra's long jump).
 * The wrapper saves the caller's r2, finds our toc from the wrapper's own address, calls the
 * body (_name), and restores r2 (ne55rel: written clean-room from cleanroom/ENTRY_SPEC.md). Everything NOT called by netemu code directly (usbd ops,
 * transfer callbacks, the module's hooks and init) is an ordinary function: those callers load
 * r2 from the descriptor. */
#ifndef PRISM_NE_ENTRY_H
#define PRISM_NE_ENTRY_H

/* Wrapper body, shared by both forms. `pre` is extra code run once the caller's LR is in r0 (NE_ENTRY_LR: r4 = LR).
 * name: .opd descriptor (global); .L.name: the code, which a foreign bl may also target.
 * r2 = link-time __toc + (run-time position - link-time position): bcl/mflr gives the run-time address of the
 * label, and (__toc - label)@ha/@l is resolved by the linker as a pc-relative (REL16) value, so nothing is
 * relocated at run time. */
#define NE_ENTRY_ASM(name, pre) \
	__asm__( \
	".pushsection \".opd\",\"aw\"\n" \
	"	.align 3\n" \
	"	.globl " #name "\n" \
	"	.type " #name ",@function\n" \
	#name ":\n" \
	"	.quad .L." #name ",.TOC.@tocbase,0\n" \
	"	.size " #name ",24\n" \
	".popsection\n" \
	".pushsection \".text\"\n" \
	"	.align 2\n" \
	".L." #name ":\n" \
	"	mflr	0\n" \
	"	std	0,16(1)\n" \
	"	stdu	1,-128(1)\n" \
	"	std	2,40(1)\n" \
	pre \
	"	bcl	20,31,.L." #name ".p\n" \
	".L." #name ".p:\n" \
	"	mflr	2\n" \
	"	addis	2,2,(__toc-.L." #name ".p)@ha\n" \
	"	addi	2,2,(__toc-.L." #name ".p)@l\n" \
	"	bl	._" #name "\n" \
	"	nop\n" \
	"	ld	2,40(1)\n" \
	"	addi	1,1,128\n" \
	"	ld	0,16(1)\n" \
	"	mtlr	0\n" \
	"	blr\n" \
	".popsection\n");

#define NE_ENTRY(ret, name, args) \
	NE_ENTRY_ASM(name, "") \
	ret name args; \
	ret _##name args

#define NE_ENTRY_LR(ret, name, args) \
	NE_ENTRY_ASM(name, "	mr	4,0\n") \
	ret name args; \
	ret _##name args


/* a netemu (or Cobra) function as a callable descriptor. UNSAFE as a direct call: at -O2 gcc may drop the compound
 * literal's stores, since the call through it reads memory gcc does not see (ne16's ne_tr_jit jumped to 0 in the
 * stand-in). Use a static const ne_fdesc instead. */
typedef struct
{
	unsigned long long addr, toc;
} ne_fdesc;

#define NE_FN(type, addr)	((type)(void *)&(ne_fdesc){ (addr), 0x751280ULL })

#endif
