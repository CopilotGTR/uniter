/*
 * UNITER OS 0.2 - Real 16-bit BIOS MBR Bootloader -> 64-bit Long Mode
 * Linked at 0x7C00 (--oformat=binary). Strictly 512 bytes ending in 0x55AA.
 */

.ifndef KERNEL_SECTORS
.set KERNEL_SECTORS, 64
.endif

.code16
.section .text
.global _boot_start

_boot_start:
    cli
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $0x7C00, %sp
    cld
    movb %dl, 0x0504         /* save boot drive in low scratch area */
    ljmp $0x0000, $_norm

_norm:
    sti
    movw $msg_boot, %si
    call puts16

    /* Enable A20 via BIOS then Fast A20 (port 0x92) */
    movw $0x2401, %ax
    int $0x15
    inb $0x92, %al
    orb $0x02, %al
    outb %al, $0x92

    /* Detect physical memory map via BIOS E820 -> 0x0500 (count), 0x0508 (entries) */
    movw $0x0508, %di
    xorl %ebx, %ebx
    xorw %bp, %bp
e820_lp:
    movl $0xE820, %eax
    movl $0x534D4150, %edx
    movl $24, %ecx
    movl $1, 20(%di)
    int $0x15
    jc e820_done
    cmpl $0x534D4150, %eax
    jne e820_done
    jcxz e820_nx
    incw %bp
    addw $24, %di
    cmpw $32, %bp
    jae e820_done
e820_nx:
    testl %ebx, %ebx
    jnz e820_lp
e820_done:
    movzwl %bp, %eax
    movl %eax, 0x0500

    /* Load kernel from LBA 1..KERNEL_SECTORS into physical 0x10000 */
    movw $0x1000, %ax
    movw %ax, %es
    movw $KERNEL_SECTORS, %cx
    movl $1, %edi
load_lp:
    pushw %cx
    movw $dap, %si
    movl %edi, 8(%si)
    movw %es, 6(%si)
    movb $0x42, %ah
    movb 0x0504, %dl
    int $0x13
    jnc rd_ok
    /* CHS fallback (18 SPT, 2 heads for 1.44 MiB floppy emulation) */
    movl %edi, %eax
    xorl %edx, %edx
    movl $18, %ebx
    divl %ebx
    movb %dl, %cl
    incb %cl
    xorl %edx, %edx
    movl $2, %ebx
    divl %ebx
    movb %al, %ch
    movb %dl, %dh
    movb 0x0504, %dl
    xorw %bx, %bx
    movw $0x0201, %ax
    int $0x13
    jc err_halt
rd_ok:
    movw %es, %ax
    addw $0x20, %ax
    movw %ax, %es
    incl %edi
    popw %cx
    loop load_lp

    /* Verify x86_64 Long Mode via CPUID 0x80000001 EDX[29] */
    movl $0x80000000, %eax
    cpuid
    cmpl $0x80000001, %eax
    jb err_halt
    movl $0x80000001, %eax
    cpuid
    btl $29, %edx
    jnc err_halt

    /* Enter 32-bit Protected Mode using unified GDT (0x08=code32, 0x10=data, 0x18=code64) */
    cli
    lgdt gdt_desc
    movl %cr0, %eax
    orb $0x01, %al
    movl %eax, %cr0
    ljmp $0x08, $pm32

err_halt:
    movw $msg_err, %si
    call puts16
1:  cli
    hlt
    jmp 1b

puts16:
    lodsb
    testb %al, %al
    jz 2f
    movb $0x0E, %ah
    int $0x10
    jmp puts16
2:  ret

.code32
pm32:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movl $0x90000, %esp

    /* Zero PML4(0x1000), PDPT(0x2000), PD(0x3000) */
    movl $0x1000, %edi
    xorl %eax, %eax
    movl $(0x3000 / 4), %ecx
    rep stosl

    movl $0x2003, 0x1000
    movl $0x3003, 0x2000

    /* Identity map first 1 GiB (512 x 2 MiB huge pages) */
    movl $0x3000, %edi
    movl $0x00000083, %eax
    movl $512, %ecx
fill_pd:
    movl %eax, (%edi)
    addl $0x200000, %eax
    addl $8, %edi
    loop fill_pd

    movl $0x1000, %eax
    movl %eax, %cr3

    movl %cr4, %eax
    orb $0x20, %al           /* PAE */
    movl %eax, %cr4

    movl $0xC0000080, %ecx
    rdmsr
    orb $0x01, %ah           /* EFER.LME (bit 8) */
    wrmsr

    movl %cr0, %eax
    orl $0x80000000, %eax    /* PG */
    movl %eax, %cr0

    /* Far jump directly into 64-bit Long Mode descriptor 0x18 */
    ljmp $0x18, $0x10000

msg_boot: .asciz "UNITER OS 0.2\r\n"
msg_err:  .asciz "BOOT ERR\r\n"

.align 4
dap:
    .byte 0x10, 0x00
    .word 1
    .word 0x0000, 0x1000
    .long 1, 0

.align 8
gdt:
    .quad 0                  /* 0x00: null */
    .quad 0x00CF9A000000FFFF /* 0x08: 32-bit code */
    .quad 0x00CF92000000FFFF /* 0x10: flat data (32/64-bit) */
    .quad 0x00AF9A000000FFFF /* 0x18: 64-bit code */
gdt_desc:
    .word gdt_desc - gdt - 1
    .long gdt

.org 510
.word 0xAA55
