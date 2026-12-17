/* Noyau du Raspberry Pi : chargé par le firmware à 0x80000 (physique), lié
 * dans la moitié haute à PHYS_MAP + 0x80000 (arch/aarch64/entry.S). */
ENTRY(_start)

SECTIONS
{
	. = 0xFFFF000000080000;
	.text : {
		KEEP(*(.text.boot))
		*(.text .text.*)
	}
	. = ALIGN(4096);
	.rodata : { *(.rodata .rodata.*) }
	. = ALIGN(4096);
	.data : { *(.data .data.*) }
	. = ALIGN(4096);
	.bss (NOLOAD) : {
		__bss_start = .;
		*(.bss .bss.* COMMON)
		. = ALIGN(16);
		__bss_end = .;
	}
	. = ALIGN(4096);
	__kernel_end = .;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
