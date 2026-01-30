#*******************************************************************************
# @file  isr.s (merged)
# @brief Dummy description + full ISR stubs and common handler (AT&T syntax)
#         This file contains the placeholder/dummy content you provided followed
#         by the concrete implementation of the ISR stubs and isr_common_handler.
#*******************************************************************************

# Dummy / placeholder content (kept verbatim as comments)
# KERNEL_CODE_SEGMENT = 0x08      /* Kernel code segment offset in the GDT */
# KERNEL_DATA_SEGMENT = 0x10      /* Kernel data segment offset in the GDT */
#
# .extern    interrupt_dispatch   /* Declare the external C handler for ISRs */
#
# /* Interrupt handlers entry points will look something like this:
#     .globl isr0
# isr0:
#     pushl $0 # push dummy error code
#     pushl $0 # push interrupt number
#     jmp isr_common_handler # jump instead of a call
#  */
#
# /* We then call the macros to put in place handlers for all exceptions. Note
#     that the definitions for all 256 entries will be provided on the per
#     need basis. */
#
# // -- ADD THE ASSEMBLY ENTRY POINTS HERE FOR THE 32 EXCEPTIONS -- //
#
# // CPU exceptions
#
# // reserved interrupts from 22 to 31
#
# // The following are the IRQ definitions for the PIC generated interrupts.
# // master pic IRQs are from 0 to 7, and slave pic IRQs are from 8 to 15.
#
# // interrupt 0x80 is used for system calls, so we configure the entry for that.
#
# /**
#  * @brief Common ISR handler that saves the state, calls the C handler, 
#  *          and restores the state. This function is called by all ISRs to
#  *          handle the interrupt. It saves the registers, sets up the segment
#  *          registers, calls the C handler (interrupt_dispatch), and restores
#  *          the state before returning.
#  */

    .section .text
    .code32

    /* 0..31 exceptions: each stub pushes (err_code, int_no) or pushes int_no and a dummy err_code.
       We push err_code first, then int_no so the layout matches the C struct below.
    */

    .globl isr0
isr0:
    pushl $0
    pushl $0
    jmp isr_common_handler

    .globl isr1
isr1:
    pushl $0
    pushl $1
    jmp isr_common_handler

    .globl isr2
isr2:
    pushl $0
    pushl $2
    jmp isr_common_handler

    .globl isr3
isr3:
    pushl $0
    pushl $3
    jmp isr_common_handler

    .globl isr4
isr4:
    pushl $0
    pushl $4
    jmp isr_common_handler

    .globl isr5
isr5:
    pushl $0
    pushl $5
    jmp isr_common_handler

    .globl isr6
isr6:
    pushl $0
    pushl $6
    jmp isr_common_handler

    .globl isr7
isr7:
    pushl $0
    pushl $7
    jmp isr_common_handler

    .globl isr8
isr8:
    # CPU pushes error code for vector 8 normally; when using a stub we keep a single push
    pushl $8
    jmp isr_common_handler

    .globl isr9
isr9:
    pushl $0
    pushl $9
    jmp isr_common_handler

    .globl isr10
isr10:
    pushl $10
    jmp isr_common_handler

    .globl isr11
isr11:
    pushl $11
    jmp isr_common_handler

    .globl isr12
isr12:
    pushl $12
    jmp isr_common_handler

    .globl isr13
isr13:
    pushl $13
    jmp isr_common_handler

    .globl isr14
isr14:
    pushl $14
    jmp isr_common_handler

    .globl isr15
isr15:
    pushl $0
    pushl $15
    jmp isr_common_handler

    .globl isr16
isr16:
    pushl $0
    pushl $16
    jmp isr_common_handler

    .globl isr17
isr17:
    pushl $17
    jmp isr_common_handler

    .globl isr18
isr18:
    pushl $0
    pushl $18
    jmp isr_common_handler

    .globl isr19
isr19:
    pushl $0
    pushl $19
    jmp isr_common_handler

    .globl isr20
isr20:
    pushl $0
    pushl $20
    jmp isr_common_handler

    .globl isr21
isr21:
    pushl $0
    pushl $21
    jmp isr_common_handler

    .globl isr22
isr22:
    pushl $0
    pushl $22
    jmp isr_common_handler

    .globl isr23
isr23:
    pushl $0
    pushl $23
    jmp isr_common_handler

    .globl isr24
isr24:
    pushl $0
    pushl $24
    jmp isr_common_handler

    .globl isr25
isr25:
    pushl $0
    pushl $25
    jmp isr_common_handler

    .globl isr26
isr26:
    pushl $0
    pushl $26
    jmp isr_common_handler

    .globl isr27
isr27:
    pushl $0
    pushl $27
    jmp isr_common_handler

    .globl isr28
isr28:
    pushl $0
    pushl $28
    jmp isr_common_handler

    .globl isr29
isr29:
    pushl $0
    pushl $29
    jmp isr_common_handler

    .globl isr30
isr30:
    pushl $0
    pushl $30
    jmp isr_common_handler

    .globl isr31
isr31:
    pushl $0
    pushl $31
    jmp isr_common_handler


    .globl isr33
.globl isr32
isr32:
    pushl $0
    pushl $32
    jmp isr_common_handler

    /* IRQ1 keyboard -> vector 33 after PIC remap */
.globl isr33
isr33:
    pushl $0
    pushl $33
    jmp isr_common_handler


.globl isr34
isr34:
    pushl $0
    pushl $34
    jmp isr_common_handler


.globl isr35
isr35:
    pushl $0
    pushl $35
    jmp isr_common_handler


.globl isr36
isr36:
    pushl $0
    pushl $36
    jmp isr_common_handler


.globl isr37
isr37:
    pushl $0
    pushl $37
    jmp isr_common_handler


.globl isr38
isr38:
    pushl $0
    pushl $38
    jmp isr_common_handler


.globl isr39
isr39:
    pushl $0
    pushl $39
    jmp isr_common_handler


.globl isr40
isr40:
    pushl $0
    pushl $40
    jmp isr_common_handler


.globl isr41
isr41:
    pushl $0
    pushl $41
    jmp isr_common_handler


.globl isr42
isr42:
    pushl $0
    pushl $42
    jmp isr_common_handler


.globl isr43
isr43:
    pushl $0
    pushl $43
    jmp isr_common_handler


.globl isr44
isr44:
    pushl $0
    pushl $44
    jmp isr_common_handler


.globl isr45
isr45:
    pushl $0
    pushl $45
    jmp isr_common_handler


.globl isr46
isr46:
    pushl $0
    pushl $46
    jmp isr_common_handler


.globl isr47
isr47:
    pushl $0
    pushl $47
    jmp isr_common_handler


/* syscall vector 0x80 */
.globl isr128
isr128:
    pushl $0
    pushl $128
    jmp isr_common_handler

#------------------------------------------------------------------------------
# isr_common_handler: builds context and calls C dispatcher
# Stack at this point (top -> down):
#   gs, fs, es, ds, edi, esi, ebp, esp, ebx, edx, ecx, eax, int_no, err_code, eip, cs, eflags
#------------------------------------------------------------------------------

    .globl isr_common_handler
isr_common_handler:
    pusha                   # eax, ecx, edx, ebx, esp, ebp, esi, edi (push order)
    pushl %ds
    pushl %es
    pushl %fs
    pushl %gs

    /* set data segments to kernel data (0x10 typical) */
    movl $0x10, %eax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs

    /* pass pointer to context (current esp points at gs) */
    pushl %esp
    call interrupt_dispatch
    addl $4, %esp

    popl %gs
    popl %fs
    popl %es
    popl %ds
    popa

    /* remove int_no and err_code pushed by stubs (8 bytes) */
    addl $8, %esp

    iret

    /* non-executable stack marker */
    .section .note.GNU-stack,"",@progbits
