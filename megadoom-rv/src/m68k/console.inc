| Temporary 40-column VDP console. Both planes share a 64x32 name table
| at C000, font tiles start at D000. Keep two cells of CRT overscan.
boot_console:
    move.w #0x8230,(%a3)
    move.w #0x8406,(%a3)
    lea boot_font(%pc),%a0
    move.l #0x50000003,(%a3)
    move.w #767,%d7
1:  move.l (%a0)+,(%a2)
    dbra %d7,1b
    move.l #0xc01e0000,(%a3)
    move.w #0x0eee,(%a2)
    move.w #0x8144,(%a3)  | display on, no DMA during boot
    move.l #0x41040003,%d4
    moveq #0,%d3
    moveq #23,%d5
    moveq #0,%d2
    move.w #0x4d44,2(%a5)
wait_first:
    tst.w 4(%a5)
    bne.w boot_exit
    move.w (%a5),%d6
    cmpi.w #0x800,%d6
    beq.w boot_pad
    move.w %d6,%d1
    andi.w #0xc00,%d1
    cmpi.w #0x400,%d1
    bne.s wait_first
    | Unpack ASCII from the three writable CRAM channels.
    move.w %d6,%d1
    lsr.w #1,%d1
    andi.w #7,%d1
    move.w %d6,%d7
    lsr.w #2,%d7
    andi.w #56,%d7
    or.w %d7,%d1
    lsr.w #3,%d6
    andi.w #64,%d6
    or.w %d6,%d1
    cmpi.w #10,%d1
    beq.s boot_newline
    cmpi.w #8,%d1
    beq.s boot_back
    cmpi.w #12,%d1
    beq.w boot_clear
    cmpi.w #32,%d1
    bcs.w boot_ack
    cmpi.w #36,%d3
    bcs.s boot_print
    bsr.s boot_next
boot_print:
    moveq #0,%d7
    move.w %d3,%d7
    add.w %d7,%d7
    swap %d7
    add.l %d4,%d7
    move.l %d7,(%a3)
    addi.w #0x680-32,%d1
    move.w %d1,(%a2)
    addq.w #1,%d3
    bra.w boot_ack
boot_back:
    tst.w %d3
    beq.w boot_ack
    subq.w #1,%d3
    bra.w boot_ack
boot_newline:
    bsr.s boot_next
    bra.w boot_ack
boot_next:
    moveq #0,%d3
    addi.l #0x00800000,%d4
    andi.l #0x4fffffff,%d4
    tst.w %d5
    beq.s boot_scroll
    subq.w #1,%d5
    rts
boot_scroll:
    move.l %d4,(%a3)
    moveq #17,%d7
1:  move.l %d0,(%a2)
    dbra %d7,1b
    addq.w #8,%d2
    move.l #0x40000010,(%a3)
    move.w %d2,(%a2)
    move.w %d2,(%a2)
    rts
boot_clear:
    move.l #0x40000003,(%a3)
    move.w #1023,%d7
1:  move.l %d0,(%a2)
    dbra %d7,1b
    move.l #0x40000010,(%a3)
    move.l %d0,(%a2)
    move.l #0x41040003,%d4
    moveq #0,%d3
    moveq #23,%d5
    moveq #0,%d2
    bra.w boot_ack
boot_pad:
    | Space TH bursts beyond the six-button timeout, including on PAL.
    move.w #3999,%d6
1:  dbra %d6,1b
    bsr.w read_pad
    andi.w #255,%d0
    ori.w #0x100,%d0
    move.w %d0,(%a5)
    moveq #0,%d0
    bra.s boot_release
boot_ack:
    move.w #255,(%a5)
boot_release:
1:  tst.w (%a5)
    bne.s 1b
    move.w %d0,(%a5)
    bra.w wait_first
boot_exit:
    move.w #0x8104,(%a3)
    move.w #0x8200,(%a3)
    move.w #0x8400,(%a3)
    move.l #0x40000010,(%a3)
    move.l %d0,(%a2)
    move.l #0xc01e0000,(%a3)
    move.w %d0,(%a2)
    rts
boot_font:
    .incbin "../../src/m68k/res/font.dat",0,3072
