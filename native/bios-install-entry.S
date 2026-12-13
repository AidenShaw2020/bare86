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
    movzbl %al, %eax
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
