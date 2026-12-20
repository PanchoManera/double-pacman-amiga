ENTRY(_start)
SECTIONS { . = 0; .text : { KEEP(*(.text.start)) *(.text*) } .rodata : { *(.rodata*) } .data : { *(.data*) } .chipdata : ALIGN(4) { *(.chipdata*) } .chipbss (NOLOAD) : ALIGN(4) { *(.bss.chip*) } .bss : ALIGN(4) { *(.bss*) *(COMMON) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) } }
