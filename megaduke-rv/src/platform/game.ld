ENTRY(start)
MEMORY {
    ROM (rx) : ORIGIN = 0x80001000, LENGTH = 4092K
    RAM (rw) : ORIGIN = 0x81000000, LENGTH = 512K
    DUKE (rw) : ORIGIN = 0x82540000, LENGTH = 1280K
    BUILD (rw) : ORIGIN = 0x82680000, LENGTH = 1536K
}
SECTIONS {
    .text : {
        KEEP(*(.entry))
        /* Keep Build and Duke at stable I-cache offsets when LTO changes
           the size of the platform drivers or diagnostic code. */
        . = ALIGN(16);
        *ENGINE.o(.text*)
        *CACHE1D.o(.text*)
        *duke_*.o(.text*)
        *(.text*)
        *(.rodata* .srodata*)
        . = ALIGN(4);
    } >ROM
    .data : {
        _data = .;
        *(.data* .sdata*)
        . = ALIGN(4);
        _edata = .;
    } >RAM AT>ROM
    _load = LOADADDR(.data);
    .bss (NOLOAD) : {
        _bss = .;
        /* Leave the large Build and Duke globals in their own PSRAM banks. */
        *(EXCLUDE_FILE (*ENGINE.o *CACHE1D.o *duke_*.o) .bss*)
        *(EXCLUDE_FILE (*ENGINE.o *CACHE1D.o *duke_*.o) .sbss*)
        *(EXCLUDE_FILE (*ENGINE.o *CACHE1D.o *duke_*.o) COMMON)
        . = ALIGN(512);
        _scratch_start = .;
        /* Frequently modified clipping and sprite-sort buffers in SRAM.
           Offset the sort arrays to avoid sharing the same L1D indices. */
        *ENGINE.o(.bss.lwall .bss.swall .bss.lplc .bss.swplc
                  .bss.dwall .bss.uwall .bss.dplc .bss.uplc
                  .bss.bakdmost .bss.bakumost .bss.dmost .bss.umost)
        *ENGINE.o(.bss.tspriteptr)
        . += 0x200;
        *ENGINE.o(.bss.spritesx)
        . += 0x200;
        *ENGINE.o(.bss.spritesy)
        . += 0x200;
        *ENGINE.o(.bss.spritesz)
        . += 0x200;
        *ENGINE.o(.bss.smostwall .bss.smostwalltype .bss.smoststart)
        *ENGINE.o(.bss.thewall .bss.p2)
        . = ALIGN(4);
        _scratch_end = .;
        _end = .;
    } >RAM
    .buildram (NOLOAD) : {
        _build_start = .;
        *(.buildram)
        /* Eight 8 KiB projection arrays otherwise evict each other on
           every access to the same wall in the direct-mapped L1D. */
        *ENGINE.o(.bss.xb1)
        . += 0x400;
        *ENGINE.o(.bss.yb1)
        . += 0x400;
        *ENGINE.o(.bss.xb2)
        . += 0x400;
        *ENGINE.o(.bss.yb2)
        . += 0x400;
        *ENGINE.o(.bss.rx1)
        . += 0x400;
        *ENGINE.o(.bss.ry1)
        . += 0x400;
        *ENGINE.o(.bss.rx2)
        . += 0x400;
        *ENGINE.o(.bss.ry2)
        . += 0x400;
        *ENGINE.o(.bss* .sbss* COMMON)
        *CACHE1D.o(.bss* .sbss* COMMON)
        . = ALIGN(4);
        _build_end = .;
    } >BUILD
    .dukeram (NOLOAD) : {
        _duke_start = .;
        *duke_*.o(.bss* .sbss* COMMON)
        . = ALIGN(4);
        _duke_end = .;
        *(.dosfile)
    } >DUKE
    _stack = ORIGIN(RAM) + LENGTH(RAM);
    /* A trap must not rely on the interrupted program's stack. */
    _trap_stack = 0x81058000;
    /* PCM banks at +0x40000 and +0x60000, 64 KiB each. */
    ASSERT(_end <= 0x81040000, "game data overlaps lower PCM bank")
    ASSERT(_trap_stack - 6144 >= 0x81050000 && _trap_stack <= 0x81060000, "emergency stack overlaps PCM")
}

