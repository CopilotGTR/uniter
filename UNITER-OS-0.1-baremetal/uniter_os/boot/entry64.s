/*
 * UNITER OS 0.2 - 64-bit Long Mode Kernel Entry
 * Placed at physical address 0x10000 by linker.ld (.text.boot)
 */
.code64
.section .text.boot
.global _start64
.extern kernel_main
.extern _bss_start
.extern _bss_end

_start64:
    cli
    /* Reload 64-bit data segments */
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs

    /* Set up 64-bit kernel stack (64 KiB below 0x90000) */
    movq $0x90000, %rsp
    movq %rsp, %rbp

    /* Clear BSS section */
    movq $_bss_start, %rdi
    movq $_bss_end, %rcx
    subq %rdi, %rcx
    shrq $3, %rcx
    xorq %rax, %rax
    rep stosq

    /* Call C kernel entry point (System V AMD64 ABI, 16-byte aligned RSP) */
    call kernel_main

hang64:
    cli
    hlt
    jmp hang64
