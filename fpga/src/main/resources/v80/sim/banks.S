/* Check host-written signatures through the one cacheable memory port. */
.section .text.init,"ax"
.globl _start
_start:
    li s0, 0x80000000
    li s1, 0x40000000
    li t0, 1
    li t3, 0x80100000
1:
    ld t1, 0(t3)
    bne t1, t0, fail
    add s0, s0, s1
    ld t1, -8(s0)
    not t2, t0
    bne t1, t2, fail
    mv t3, s0
    addi t0, t0, 1
    li t4, 33
    bne t0, t4, 1b
    la t3, outside
    csrw mtvec, t3
    ld t1, 0(s0)
    j fail
.balign 4
outside:
    csrr t3, mcause
    li t4, 5
    bne t3, t4, fail
    li a0, 'P'
    j report
fail:
    li a0, 'F'
report:
    li t0, 0x10020000
    li t1, 433
    sw t1, 24(t0)
    li t1, 1
    sw t1, 8(t0)
    sw a0, 0(t0)
1:  wfi
    j 1b
