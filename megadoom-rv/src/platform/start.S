.section .entry,"ax"
    .global start
start:
#ifdef BOOT_TRACE
    li t4, 0x10000000
    li t5, 0xe00
    sw t5, 0(t4)
#endif
    la sp, _stack
    la t0, _load
    la t1, _data
    la t2, _edata
1:  bgeu t1, t2, 2f
    lw t3, 0(t0)
    sw t3, 0(t1)
    addi t0, t0, 4
    addi t1, t1, 4
    j 1b
2:
#ifdef BOOT_TRACE
    li t5, 0xee0
    sw t5, 0(t4)
#endif
    la t1, _bss
    la t2, _end
3:  bgeu t1, t2, 4f
    sw zero, 0(t1)
    addi t1, t1, 4
    j 3b
4:
#ifdef MEGA_GAME
    la t0, trap_report
    csrw mtvec,t0
#endif
    call main
5:  j 5b
#ifdef MEGA_GAME
    .balign 4
trap_report:
    # Do not recursively try to write a log if the crash handler itself faults.
    la t0, trap_stop
    csrw mtvec,t0
    csrr a0,mcause
    csrr a1,mepc
    csrr a2,mtval
    mv a3,sp
    mv a4,ra
    la sp,_trap_stack
    call crash_trap
    .balign 4
trap_stop:
    j trap_stop
#endif
