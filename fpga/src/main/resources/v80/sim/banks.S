/* The testbench seeds the first and last word of every 1 GiB window. */
.section .text.init,"ax"
.globl _start
_start:
    li s0, 0x100000000
    li s1, 0x40000000
    li s2, 0x100001000
    lw s3, 0(s2)
    li t0, 1
1:
    ld t1, 0(s0)
    bne t1, t0, 3f
    not t2, t0
    sd t2, 0(s0)
    add s0, s0, s1
    ld t1, -8(s0)
    bne t1, t2, 3f
    sd t0, -8(s0)
    addi t0, t0, 1
    bleu t0, s3, 1b
    /* The next bank must fault, including the system HBM PC in profile 3. */
    la t3, outside
    csrw mtvec, t3
    ld t1, 0(s0)
    j 3f
.balign 4
outside:
    csrr t3, mcause
    li t4, 5
    bne t3, t4, 3f
    li t1, 1
2:
    fence iorw, iorw
    sw t1, 4(s2)
4:
    wfi
    j 4b
3:
    li t1, 2
    j 2b
