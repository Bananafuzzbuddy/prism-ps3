# s64 ne_hvcall(u64 n, u64 *regs)
#   An lv1 call through netemu's own kernel, as netemu makes them: "sc" with r11 = 0x80000000 | n.
#   The kernel's proxy (0xC00 -> 0xc4c) checks a permission byte (Cobra grants all 256), saves r4-r6 in
#   SPRGs, does "sc 1" and returns lv1's r3..r10 untouched (lr/re_notes/netemu_online_feasibility).
#   regs[0..7] go in as r3..r10 and come back as lv1 left them. Returns r3 (the lv1 status).
	.section ".text"
	.align 2
	.globl ne_hvcall
	.section ".opd","aw"
	.align 3
ne_hvcall:
	.quad .L.ne_hvcall,.TOC.@tocbase,0
	.previous
	.type ne_hvcall, @function
.L.ne_hvcall:
	mflr	0
	std	0, 16(1)
	stdu	1, -128(1)
	std	2, 40(1)
	std	31, 120(1)
	std	30, 112(1)
	mr	31, 4			# regs
	mr	30, 3			# n
	ld	3, 0(31)
	ld	4, 8(31)
	ld	5, 16(31)
	ld	6, 24(31)
	ld	7, 32(31)
	ld	8, 40(31)
	ld	9, 48(31)
	ld	10, 56(31)
	mr	11, 30
	oris	11, 11, 0x8000
	sc
	std	3, 0(31)
	std	4, 8(31)
	std	5, 16(31)
	std	6, 24(31)
	std	7, 32(31)
	std	8, 40(31)
	std	9, 48(31)
	std	10, 56(31)
	ld	30, 112(1)
	ld	31, 120(1)
	ld	2, 40(1)
	addi	1, 1, 128
	ld	0, 16(1)
	mtlr	0
	blr
	.size ne_hvcall,.-.L.ne_hvcall
