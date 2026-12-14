OUTPUT_FORMAT("elf64-powerpc")
OUTPUT_ARCH(powerpc:common64)

/* NE loader: lives in the RWX gap of ps2_netemu.elf, written into the FILE by ne_patch.py, so
 * its data and bss are zeros in the file. Must end by NE_LDR_END (0x291F00). */
__base = 0x290400;
ENTRY(ne_tr_open_iso)

PHDRS {
	ldr	PT_LOAD FLAGS(7);
}

SECTIONS {
	. = __base;
	/* the entry stubs, then mark() and the open_iso body: all inside page 0x290000, the one the 11-30 crash
	 * left unquestioned (mark() must run even if pages from 0x291000 up are not usable) */
	.text : { *(.text) *(.text.0mark) *(.text._ne_tr_open_iso) *(.text.*) } :ldr = 0
	. = ALIGN(32);
	.rodata : { *(.rodata) *(.rodata.*) }
	. = ALIGN(32);
	.data : { *(.data) *(.data.*) *(.sdata) *(.sdata.*) }
	ASSERT(SIZEOF(.data) == 0, "the loader may have no initialised mutable data: ra_text is read-only")
	. = ALIGN(256);
	__toc_start = .;
	__toc = . + 0x8000;
	.toc : { *(.toc) *(.toc.*) *(.got) }
	.opd : { *(.opd) *(.opd.*) }
	__ldr_end = .;
	/* mutable state lives in netemu's data area (ne.h NE_LDR_DATA): ra_text is read-only at run time (11-30) */
	.bss 0x3176100 (NOLOAD) : { *(.sbss) *(.sbss.*) *(COMMON) *(.bss) *(.bss.*) . = ALIGN(8); __ldr_bss_end = .; }
	ASSERT(__ldr_bss_end <= 0x3177000, "loader bss overruns NE_MOD_DATA")
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
