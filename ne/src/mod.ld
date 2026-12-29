OUTPUT_FORMAT("elf64-powerpc")
OUTPUT_ARCH(powerpc:common64)

/* NE module, ABI 2 (11-30). netemu maps EA 0..0x300000 read-only + executable and 0x800000..0x3200000
 * read/write + no-exec (its boot map, ne.h). So:
 *   code, rodata, toc, opd  at NE_MOD_BASE 0x292000, in the FLASH file, never written;
 *   .data                   RUNS at NE_MOD_DATA 0x3177000, its initial bytes stored in the image right after
 *                           .opd (AT); the loader copies them;
 *   .bss                    at NE_MOD_DATA after .data, NOLOAD; zeroed by netemu's patched boot clear and by the loader.
 * prism_ne_raw.bin (objcopy -O binary, by load address) is the contiguous flash image. */
__base = 0x292000;
__data_base = 0x3177000;
ENTRY(ne_mod_hdr)
/* ne75mc: netemu's card code calls these by address (tools/ne_patch.py CARD_CALLS); nothing in the module refers to them */
EXTERN(ne_mc_load ne_mc_save ne_mc_erase ne_mc_write ne_mc_read)
EXTERN(ne_vo_choose ne_vo_draw ne_vo_list ne_vo_buf ne_vo_av)	/* ne77vo */
EXTERN(ne_lat_frame ne_lat_start ne_lat_late ne_lat_queued ne_lat_given ne_lat_pads ne_lat_read ne_lat_tv ne_lat_wake)	/* ne78lat */
EXTERN(ne_fix_pads ne_fix_given ne_fix_tv)	/* ne79fix */
EXTERN(ne_tick)	/* ne65cht: ne_patch.py points a netemu call straight at it */

PHDRS {
	mod	PT_LOAD FLAGS(5);
	dat	PT_LOAD FLAGS(6);
}

SECTIONS {
	. = __base;
	.start : { *(.start) } :mod = 0
	. = ALIGN(32);
	.text : { *(.text) *(.text.*) } :mod
	. = ALIGN(32);
	.rodata : { *(.rodata) *(.rodata.*) } :mod
	. = ALIGN(256);
	__toc_start = .;
	__toc = . + 0x8000;
	.toc : { *(.toc) *(.toc.*) *(.got) } :mod
	.opd : { *(.opd) *(.opd.*) . = ALIGN(32); } :mod
	__data_lma = .;
	.data __data_base : AT(__data_lma) { __data_vma = .; *(.data) *(.data.*) *(.sdata) *(.sdata.*) . = ALIGN(32); __data_end = .; } :dat
	__mod_image_end = __data_lma + SIZEOF(.data);
	.bss (NOLOAD) : { __bss_start = .; *(.sbss) *(.sbss.*) *(COMMON) *(.bss) *(.bss.*) . = ALIGN(32); __bss_end = .; } :dat
	__mod_size = __mod_image_end - __base;
	__mod_bss_size = __bss_end - __bss_start;
	__data_size = __data_end - __data_vma;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
