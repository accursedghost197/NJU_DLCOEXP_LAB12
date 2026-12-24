.section .text.start,"ax",@progbits
.globl _start
_start:
    la sp, __stack_top
#ifdef AUDIO_CORE
    la t0, __data_load
    la t1, __data_start
    la t2, __data_end
4:  bgeu t1, t2, 5f
    lw t3, 0(t0)
    sw t3, 0(t1)
    addi t0, t0, 4
    addi t1, t1, 4
    j 4b
5:
#else
    # Only a ROM-armed application return may reuse resident RAM.
    # SW0 clears the hardware reason even if RAM still has an old marker.
    li t0, 0x00600000
    lw t1, 0(t0)
    andi t1, t1, 0xf0
    beqz t1, 6f
    la t0, boot_resume
    lw t1, 0(t0)
    bnez t1, 2f
6:
#endif
    la t0, __bss_start
    la t1, __bss_end
1:  bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:  call main
3:  j 3b
