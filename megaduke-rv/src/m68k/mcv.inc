.macro  buff_init   addr
    move.w \addr, %d6
.endm

.macro dma_inc_len inc, len
    move.l #0x8f009300 + ((\inc << 16) & 0xff0000) + ((\len >> 1) & 0xff), (%a3)
.endm

.macro dma_len_src len, src
    move.l #0x94009500 + ((\len << 7) & 0xff0000) + ((\src >> 1) & 0xff), (%a3)
.endm

.macro dma_src_src src
    move.l #0x96009700 + ((\src << 7) & 0xff0000) + ((\src >> 17) & 0xff), (%a3)
.endm

.macro dma_dst_vram dst
    move.l #((0x4000 + ((\dst) & 0x3FFF)) << 16) + (((\dst) >> 14) + 0x80), (%a3)
.endm
|||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||| vram dma
.macro  dma_vram_int src, dst, len
    dma_inc_len     2,    \len  | ainc, len >> 1
    dma_len_src     \len, \src  | len >> 9, src >> 1
    dma_src_src     \src        | src >> 9, src >> 17
    dma_dst_vram    \dst        | dst    
.endm

.macro  dma_vram src, dst, len
   dma_vram_int (\src + 2), \dst, \len  | plus 2 for dma buffering
.endm
|||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||| cram dma

