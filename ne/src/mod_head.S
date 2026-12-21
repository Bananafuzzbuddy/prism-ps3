/* ne_mod_hdr (ne.h) at the very start of the module image. The crc field is filled in by
 * tools/ne_patch.py pack after linking. ABI 2 (11-30): the image is part of the FLASH file (ra_text is
 * read-only at run time), and .data / .bss live in netemu's data area (mod.ld). */
	.section .start,"ax",@progbits
	.align 3
	.globl ne_mod_hdr
ne_mod_hdr:
	.quad	0x50524E454D4F4431		/* "PRNEMOD1" */
	.long	6				/* NE_ABI */
	.long	__mod_size
	.long	0				/* crc */
	.long	__mod_bss_size
	.quad	ne_mod_init			/* descriptors */
	.quad	h_open_iso
	.quad	h_fstat_iso
	.quad	h_read_iso_size
	.quad	0
	.quad	0
	.quad	0
	.quad	h_cdvd_read
9:	.ascii	"2026-12-08-ne21b"
	.space	32 - (. - 9b)			/* 12-01: a fixed "32 - 14" shifted the header when the string grew */
	.quad	__data_lma			/* ABI 2 */
	.quad	__data_vma
	.quad	__data_size
	.quad	__bss_start
	.quad	h_jit				/* ABI 3 (ne16) */
	.quad	h_usleep			/* ABI 4 (ne17) */
	.quad	h_pmk				/* ABI 5 (ne34) */
	.quad	h_pml
	.quad	ne_btpad_run			/* ABI 6 (ne65bt) */
