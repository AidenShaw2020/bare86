/* SPDX-License-Identifier: GPL-3.0-or-later */
.code16gcc
.section .text.entry,"ax",@progbits
.globl _start
_start:
    cli
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movl $0x7c00, %esp
    cld
    sti
    movzbl %dl, %eax
    pushl %eax
    calll bios_installer_main
1:  cli
    hlt
    jmp 1b

.text
.globl bios_install_key
bios_install_key:
    pushal
    pushw %ds
    pushw %es
    xorw %ax, %ax
    int $0x16
    popw %es
    popw %ds
    cld
    testb %al, %al
    jnz 2f
    cmpb $0x4b, %ah
    je 3f
    cmpb $0x4d, %ah
    je 5f
    cmpb $0x48, %ah
    je 3f
    cmpb $0x50, %ah
    jne 2f
5:  movb $1, %al
3:  movb $1, %ah
    movzwl %ax, %eax
    jmp 4f
2:  movzbl %al, %eax
4:
    movl %eax, 28(%esp)
    popal
    retl

.globl bios_install_show
bios_install_show:
    pushal
    pushw %ds
    pushw %es
    movb 40(%esp), %al
    movw $7, %bx
    movb $0x0e, %ah
    int $0x10
    popw %es
    popw %ds
    cld
    popal
    retl

.globl bios_install_parameters
bios_install_parameters:
    pushal
    movb 36(%esp), %dl
    movw $0x55aa, %bx
    movb $0x41, %ah
    pushw %ds
    pushw %es
    int $0x13
    popw %es
    popw %ds
    cld
    jc failed
    cmpw $0xaa55, %bx
    jne failed
    testw $1, %cx
    jz failed
    movb 36(%esp), %dl
    movw 40(%esp), %si
    movw $0x4800, %ax
    jmp interrupt_disk

.globl bios_install_transfer
bios_install_transfer:
    pushal
    movb 36(%esp), %dl
    movw 40(%esp), %si
    movw 44(%esp), %ax
interrupt_disk:
    pushw %ds
    pushw %es
    int $0x13
    popw %es
    popw %ds
    cld
    setnc %al
    movzbl %al, %eax
    jmp result
failed:
    xorl %eax, %eax
result:
    movl %eax, 28(%esp)
    popal
    retl

.globl bios_line
bios_line:
    pushal
    pushw %ds
    pushw %es
    pushw %ds
    popw %es
    movw 40(%esp), %dx
    movw 44(%esp), %bp
    movw 48(%esp), %cx
    movw 52(%esp), %bx
    movw $0x1300, %ax
    int $0x10
    popw %es
    popw %ds
    cld
    popal
    retl

/* Relocate the verified update stage from the I/O buffer. The stub must
 * execute outside both the current loader and its replacement. */
.globl bios_stage_enter
bios_stage_enter:
    movl 4(%esp), %edx
    movl 8(%esp), %ebx
    cli
    cld
    movl $copy_stage, %esi
    movl $0x1000, %edi
    movl $(copy_end-copy_stage), %ecx
    rep movsb
    ljmp $0, $0x1000
copy_stage:
    movl $0x2000, %esi
    movl $0x8000, %edi
    movl $8192, %ecx
    rep movsw
    movl $0x7c00, %esp
    testl %ebx, %ebx
    jz 1f
    movl $0x31533842, %eax
    movl $0xceacc7bd, %ecx
    sti
1:  ljmp $0, $0x8000
copy_end:
