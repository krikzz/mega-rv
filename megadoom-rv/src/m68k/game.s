.section .text
    .long 0xfffffc,reset
    .rept 62
    .long fault
    .endr
    .org 0x200
fault:
    bra.s fault
reset:
    move.w #0x2700,%sr
    move.b 0xa10001,%d0
    andi.b #15,%d0
    beq.s copy
    move.l #0x53454741,0xa14000
copy:
    lea worker,%a0
    lea 0xff0000,%a1
    move.w #((worker_end-worker)/2-1),%d0
1:  move.w (%a0)+,(%a1)+
    dbra %d0,1b
    jmp 0xff0000

| After handover only console RAM and the FPGA scan ROM are executable.

    .org 0x1000
    .incbin "game.bin"
    .even
    | VRAM helpers from krikzz mega-ed-pub edapp/mcv/app/megacolor.s
    .include "../../src/m68k/mcv.inc"
worker:
    lea 0xc00000,%a2
    lea 0xc00004,%a3
    lea 0xc00008,%a4
    lea 0xa10003,%a1
    lea 0x300000,%a5
    | MD_SRSTFn restarts the 68000 but leaves the VDP running.
    | Clear any half command and let the last MegaColor DMA finish
    | before writing registers (Genesis Technical Bulletin 12).
wait_vdp_idle:
    move.w (%a3),%d0
    btst #1,%d0
    bne.s wait_vdp_idle
    move.w #0x8104,(%a3)
wait_fifo_empty:
    move.w (%a3),%d0
    btst #9,%d0
    beq.s wait_fifo_empty
    lea regs(%pc),%a0
    moveq #18,%d0
1:  move.w (%a0)+,(%a3)
    dbra %d0,1b
    moveq #0,%d0
    move.l #0x40000010,(%a3)
    move.l %d0,(%a2)
    move.l #0xc0000000,(%a3)
    moveq #31,%d7
2:  move.l %d0,(%a2)
    dbra %d7,2b
    move.l #0x40000000,(%a3)
    move.w #16383,%d7
3:  move.l %d0,(%a2)
    dbra %d7,3b
    lea maps(%pc),%a0
    move.l #0x41040000,%d6
    bsr.w plane
    move.l #0x41040002,%d6
    bsr.w plane
    move.b #0x40,6(%a1)
    bsr.w boot_console
    .ifdef QUICK_TIMEDEMO
    | Poll the V counter continuously. Eight lines per timestamp tick,
    | modulo 256. No DMA or wait for vertical blank in this test.
    moveq #8,%d1
    move.w #1,(%a5)
    move.w %d1,4(%a5)
    move.b (%a4),%d2
1:  move.b (%a4),%d3
    cmp.b %d3,%d2
    beq.s 2f
    move.b %d3,%d2
    addq.w #1,%d1
2:  tst.w 4(%a5)
    beq.s 1b
    move.w %d1,%d3
    lsr.w #3,%d3
    move.w %d3,(%a5)
    move.w %d3,4(%a5)
    bra.s 1b
    .endif
    .ifdef BOOT_TRACE
    move.w #0x8114,(%a3)
    | The first frame stays pending, so its tile buffer is immutable.
    moveq #1,%d3
    | Read back all font patterns and the title before the first tile DMA.
    move.l #0x10000003,(%a3)
    lea boot_font(%pc),%a0
    move.w #1535,%d1
1:  move.w (%a2),%d2
    cmp.w (%a0)+,%d2
    bne.s bad_console
    dbra %d1,1b
    move.l #0x01040003,(%a3)
    lea boot_title(%pc),%a0
    moveq #10,%d1
2:  moveq #0,%d2
    move.b (%a0)+,%d2
    addi.w #0x680-32,%d2
    cmp.w (%a2),%d2
    bne.s bad_console
    dbra %d1,2b
    bra.s console_checked
bad_console:
    ori.w #8,%d3
console_checked:
    moveq #7,%d7
verify_dma:
    buff_init 0x203200
    dma_vram 0x203200,0x1000,13824
    buff_init 0x206800
    dma_vram 0x206800,0x4600,13824
    move.l #0x10000000,(%a3)
    lea 0x203202,%a0
    move.w #13823,%d1
verify_word:
    move.w (%a0),%d2
    cmp.w (%a0)+,%d2
    beq.s verify_vram
    ori.w #2,%d3
verify_vram:
    cmp.w (%a2),%d2
    beq.s verify_next
    ori.w #4,%d3
verify_next:
    dbra %d1,verify_word
    dbra %d7,verify_dma
    move.w %d3,(%a5)
1:  cmpi.w #0xeee,(%a5)
    bne.s 1b
    move.w %d0,(%a5)
    .endif
    move.l #0xc0000000,(%a3)
    move.w %d0,(%a2)
    move.l #0x40000000,(%a3)
    move.w #0x8114,%d1
    move.w #0x8154,%d2
    move.l #0xc0020080,%d3
    move.l #0xc0420080,%d4
    move.w #0x931f,%d5
    moveq #0,%d7
    .ifdef DEMO_BENCH
    suba.l %a0,%a0
    .endif
    .ifdef BENCHMARK
    movea.w #258,%a0
    .endif
    move.w %d2,(%a3)
    | The first frame can become ready anywhere in the scan. Enter
    | the scan ROM from the negative half of the vertical counter.
1:  tst.w (%a4)
    bpl.s 1b
    bra.w stream
plane:
    moveq #23,%d1
4:  move.l %d6,(%a3)
    moveq #17,%d2
5:  move.l (%a0)+,(%a2)
    dbra %d2,5b
    addi.l #0x00800000,%d6
    dbra %d1,4b
    rts
regs:
    .word 0x8004,0x8104,0x8200,0x8300,0x8400,0x8500,0x8600,0x8700
    .word 0x8800,0x8900,0x8a00,0x8b00,0x8c81,0x8d00,0x8e00,0x8f02
    .word 0x9001,0x9100,0x9200
maps:
    .incbin "../../src/m68k/res/tile_map_0_36x24.dat"
    .incbin "../../src/m68k/res/tile_map_1_36x24.dat"
| TH transitions need settling time. Only d0 (result) and d6 are clobbered.
    .macro th value
    move.b #\value,(%a1)
    nop
    nop
    .endm
read_pad:
    th 0x40
    moveq #0,%d6
    move.b (%a1),%d6
    andi.w #63,%d6
    th 0
    move.b (%a1),%d0
    andi.w #48,%d0
    lsl.w #2,%d0
    or.w %d6,%d0
    eori.w #255,%d0
    th 0x40
    th 0
    th 0x40
    th 0
    move.b (%a1),%d6
    andi.w #15,%d6
    bne.s pad_three
    th 0x40
    move.b (%a1),%d6
    | Confirm the fourth low phase to reject simultaneous Up + Down
    | on a three-button controller or an adapter.
    move.w %d6,-(%sp)
    th 0
    move.b (%a1),%d6
    andi.w #15,%d6
    cmpi.w #15,%d6
    beq.s pad_six
    addq.l #2,%sp
    bra.s pad_three
pad_six:
    move.w (%sp)+,%d6
    th 0x40
    not.b %d6
    andi.w #15,%d6
    lsl.w #8,%d6
    or.w %d6,%d0
    rts
pad_three:
    th 0x40
    rts
stream:
    .ifdef DEMO_BENCH
    addq.l #1,%a0
    .else
    | Poll once per scan, before the timed MegaColor region.
    bsr.w read_pad
    .ifdef BENCHMARK
    | Keep the exact trace RISC-V executable and ignore controller input
    | until the M68K has published 258 frames.
    move.l %a0,%d6
    beq.s 1f
    moveq #0,%d0
1:
    .endif
    move.w %d0,(%a5)
    .endif
    moveq #0,%d0
    lea scan_done(%pc),%a6
    move.w %d2,(%a3)
    jmp 0x100000
scan_done:
    | The scan ROM leaves display off after the last CRAM burst.
    | A VRAM transfer keeps it off through the bottom border. On a
    | repeated frame wait past the last tile line (V=207) as well.
    tst.w 4(%a5)
    bne.s upload
1:  cmpi.w #0xd200,(%a4)
    bcs.s 1b
    bra.w stream
upload:
    cmpi.w #1,%d7
    beq.w second_b
    cmpi.w #2,%d7
    beq.w first_a
    cmpi.w #3,%d7
    beq.w second_a
    dma_vram 0x203200,0x9000,13824
    bra.w advance
second_b:
    dma_vram 0x206800,0xc600,13824
    move.w #0x8220,(%a3)
    move.w #0x8404,(%a3)
    bra.w publish
first_a:
    dma_vram 0x203200,0x1000,13824
    bra.w advance
second_a:
    dma_vram 0x206800,0x4600,13824
    move.w #0x8200,(%a3)
    move.w #0x8400,(%a3)
publish:
    .ifdef DEMO_BENCH
    | Send scan number modulo 256 through the pad mailbox before ACK.
    move.w %a0,(%a5)
    .endif
    .ifdef BENCHMARK
    move.l %a0,%d6
    beq.s 1f
    subq.l #1,%a0
1:
    .endif
    move.w %d0,4(%a5)
advance:
    addq.w #1,%d7
    andi.w #3,%d7
    move.w %d2,(%a3)
    bra.w stream
    .include "../../src/m68k/console.inc"
    .ifdef BOOT_TRACE
boot_title:
    .ascii "MegaDoom"
    .endif
worker_end:
