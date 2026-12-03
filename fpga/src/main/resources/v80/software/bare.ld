ENTRY(_start)
PHDRS {
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0x80000000;
    .text : { *(.text.init) *(.text*) } :text
    .rodata : { *(.rodata*) } :text
    . = ALIGN(16);
    .data : { *(.sdata*) *(.data*) } :data
    .bss (NOLOAD) : { *(.sbss*) *(.bss*) *(COMMON) } :data
    PROVIDE(end = .);
}
