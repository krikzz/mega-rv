ENTRY(start)
MEMORY {
    ROM (rx) : ORIGIN = 0x80001000, LENGTH = 4092K
    RAM (rw) : ORIGIN = 0x81000000, LENGTH = 512K
}
SECTIONS {
    .text : { KEEP(*(.entry)) *(.text*) *(.rodata* .srodata*) . = ALIGN(4); } >ROM
    .data : {
        _data = .;
        *(.data* .sdata*)
        . = ALIGN(4);
        _edata = .;
    } >RAM AT>ROM
    _load = LOADADDR(.data);
    .bss (NOLOAD) : {
        _bss = .;
        *(.bss* .sbss*) *(COMMON)
        . = ALIGN(4);
        _end = .;
    } >RAM
    _stack = ORIGIN(RAM) + LENGTH(RAM);
    /* A trap must not rely on the interrupted program's stack. */
    _trap_stack = 0x81058000;
    ASSERT(_end <= _trap_stack - 6144, "emergency stack overlaps game data")
}

