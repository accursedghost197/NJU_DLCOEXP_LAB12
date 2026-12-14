OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY {
    CODE (rx) : ORIGIN = 0x00010000, LENGTH = 32K
    DATA (rw) : ORIGIN = 0x00110000, LENGTH = 32K
}
SECTIONS {
    .text : {
        KEEP(*(.text.start))
        *(.text .text.*)
        . = ALIGN(4);
    } > CODE
    .data : {
        *(.rodata .rodata.* .srodata .srodata.*)
        *(.data .data.* .sdata .sdata.*)
        /* Keep a nonempty segment even for a program without globals. */
        LONG(0)
        . = ALIGN(4);
    } > DATA
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > DATA
    .init_array : { *(.init_array* .fini_array* .ctors* .dtors*) } > DATA
    ASSERT(SIZEOF(.init_array) == 0, "global constructors not supported")
    __stack_top = ORIGIN(DATA) + LENGTH(DATA);
    ASSERT(__bss_end <= __stack_top - 4096, "application RAM overflow")
}
