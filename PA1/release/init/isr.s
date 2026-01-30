/*******************************************************************************
 * 
 * @file 	isr.h
 * @author  
 * @brief
 * 
 * The stubs for the first 32 CPU exceptions and interrupts + irqs are declared
 *  here.
 * 
 * These are the standard CPU exceptions and interrupts that are defined by the
 *  x86 architecture. These ISRs will be linked externally via the assembly
 *  implementations.
 * 
 * Note that interrupts 0-31 are reserved for CPU exceptions and interrupts, 
 *  and are not used for user-defined interrupts.
 *  Beyond that, you can define your own interrupts in the range 32-255.
 * 
 * **Exception classification:**
 * - Faults: These exceptions can be handled by the operating system, allowing
 *  		 it to recover. Ret address of the instruction that caused the 
 * 			 fault is pushed onto the stack, instead of the next one.
 * - Traps:  A trap is an exception that is reported immediately following
 * 			 the execution of the trapping instruction. Ret address of the next
 * 			 instruction is pushed.
 * - Aborts: An abort is an exception that does not always report the precise
 * 			 location of the instruction that caused the abort. It is used for
 * 			 unrecoverable errors, such as hardware failures. No return address
 * 			 is pushed onto the stack.
 * 
*******************************************************************************/

KERNEL_CODE_SEGMENT = 0x08      /* Kernel code segment offset in the GDT */
KERNEL_DATA_SEGMENT = 0x10      /* Kernel data segment offset in the GDT */

.extern    interrupt_dispatch   /* Declare the external C handler for ISRs */

/* Interrupt handlers entry points will look something like this:
    .globl isr0
isr0:
    pushl $0 # push dummy error code
    pushl $0 # push interrupt number
    jmp isr_common_handler # jump instead of a call


     */


/* We then call the macros to put in place handlers for all exceptions. Note
    that the definitions for all 256 entries will be provided on the per
    need basis. */

// -- ADD THE ASSEMBLY ENTRY POINTS HERE FOR THE 32 EXCEPTIONS -- //

// CPU exceptions

    .section .text
    .code32

    /* Exception handlers 0-31: Push error code and interrupt number */
    
    .globl isr0
isr0:
    pushl $0    # No error code for divide error
    pushl $0    # Interrupt vector 0
    jmp isr_common_handler

    .globl isr1
isr1:
    pushl $0    # No error code for debug exception
    pushl $1    # Interrupt vector 1
    jmp isr_common_handler

    .globl isr2
isr2:
    pushl $0    # No error code for NMI
    pushl $2    # Interrupt vector 2
    jmp isr_common_handler

    .globl isr3
isr3:
    pushl $0    # No error code for breakpoint
    pushl $3    # Interrupt vector 3
    jmp isr_common_handler

    .globl isr4
isr4:
    pushl $0    # No error code for overflow
    pushl $4    # Interrupt vector 4
    jmp isr_common_handler

    .globl isr5
isr5:
    pushl $0    # No error code for bound range exceeded
    pushl $5    # Interrupt vector 5
    jmp isr_common_handler

    .globl isr6
isr6:
    pushl $0    # No error code for invalid opcode
    pushl $6    # Interrupt vector 6
    jmp isr_common_handler

    .globl isr7
isr7:
    pushl $0    # No error code for device not available
    pushl $7    # Interrupt vector 7
    jmp isr_common_handler

    .globl isr8
isr8:
    # CPU automatically pushes error code for double fault
    pushl $8    # Interrupt vector 8
    jmp isr_common_handler

    .globl isr9
isr9:
    pushl $0    # No error code for coprocessor segment overrun
    pushl $9    # Interrupt vector 9
    jmp isr_common_handler

    .globl isr10
isr10:
    # CPU automatically pushes error code for invalid TSS
    pushl $10   # Interrupt vector 10
    jmp isr_common_handler

    .globl isr11
isr11:
    # CPU automatically pushes error code for segment not present
    pushl $11   # Interrupt vector 11
    jmp isr_common_handler

    .globl isr12
isr12:
    # CPU automatically pushes error code for stack segment fault
    pushl $12   # Interrupt vector 12
    jmp isr_common_handler

    .globl isr13
isr13:
    # CPU automatically pushes error code for general protection fault
    pushl $13   # Interrupt vector 13
    jmp isr_common_handler

    .globl isr14
isr14:
    # CPU automatically pushes error code for page fault
    pushl $14   # Interrupt vector 14
    jmp isr_common_handler

    .globl isr15
isr15:
    pushl $0    # No error code for reserved interrupt
    pushl $15   # Interrupt vector 15
    jmp isr_common_handler

    .globl isr16
isr16:
    pushl $0    # No error code for x87 floating point exception
    pushl $16   # Interrupt vector 16
    jmp isr_common_handler

    .globl isr17
isr17:
    # CPU automatically pushes error code for alignment check
    pushl $17   # Interrupt vector 17
    jmp isr_common_handler

    .globl isr18
isr18:
    pushl $0    # No error code for machine check
    pushl $18   # Interrupt vector 18
    jmp isr_common_handler

    .globl isr19
isr19:
    pushl $0    # No error code for SIMD floating point exception
    pushl $19   # Interrupt vector 19
    jmp isr_common_handler

    .globl isr20
isr20:
    pushl $0    # No error code for virtualization exception
    pushl $20   # Interrupt vector 20
    jmp isr_common_handler

    .globl isr21
isr21:
    pushl $0    # No error code for control protection exception
    pushl $21   # Interrupt vector 21
    jmp isr_common_handler

// reserved interrupts from 22 to 31

    .globl isr22
isr22:
    pushl $0    # Reserved interrupt
    pushl $22   # Interrupt vector 22
    jmp isr_common_handler

    .globl isr23
isr23:
    pushl $0    # Reserved interrupt
    pushl $23   # Interrupt vector 23
    jmp isr_common_handler

    .globl isr24
isr24:
    pushl $0    # Reserved interrupt
    pushl $24   # Interrupt vector 24
    jmp isr_common_handler

    .globl isr25
isr25:
    pushl $0    # Reserved interrupt
    pushl $25   # Interrupt vector 25
    jmp isr_common_handler

    .globl isr26
isr26:
    pushl $0    # Reserved interrupt
    pushl $26   # Interrupt vector 26
    jmp isr_common_handler

    .globl isr27
isr27:
    pushl $0    # Reserved interrupt
    pushl $27   # Interrupt vector 27
    jmp isr_common_handler

    .globl isr28
isr28:
    pushl $0    # Reserved interrupt
    pushl $28   # Interrupt vector 28
    jmp isr_common_handler

    .globl isr29
isr29:
    pushl $0    # Reserved interrupt
    pushl $29   # Interrupt vector 29
    jmp isr_common_handler

    .globl isr30
isr30:
    pushl $0    # Reserved interrupt
    pushl $30   # Interrupt vector 30
    jmp isr_common_handler

    .globl isr31
isr31:
    pushl $0    # Reserved interrupt
    pushl $31   # Interrupt vector 31
    jmp isr_common_handler

// The following are the IRQ definitions for the PIC generated interrupts.
// master pic IRQs are from 0 to 7, and slave pic IRQs are from 8 to 15.

    /* Hardware interrupt handlers 32-47 */
    .globl isr32
isr32:
    pushl $0    # No error code for hardware IRQs
    pushl $32   # IRQ0 - Timer interrupt
    jmp isr_common_handler

    .globl isr33
isr33:
    pushl $0    # No error code for hardware IRQs  
    pushl $33   # IRQ1 - Keyboard interrupt
    jmp isr_common_handler

    .globl isr34
isr34:
    pushl $0    # No error code for hardware IRQs
    pushl $34   # IRQ2 - Cascade interrupt
    jmp isr_common_handler

    .globl isr35
isr35:
    pushl $0    # No error code for hardware IRQs
    pushl $35   # IRQ3 - Serial port 2
    jmp isr_common_handler

    .globl isr36
isr36:
    pushl $0    # No error code for hardware IRQs
    pushl $36   # IRQ4 - Serial port 1
    jmp isr_common_handler

    .globl isr37
isr37:
    pushl $0    # No error code for hardware IRQs
    pushl $37   # IRQ5 - Parallel port 2
    jmp isr_common_handler

    .globl isr38
isr38:
    pushl $0    # No error code for hardware IRQs
    pushl $38   # IRQ6 - Floppy disk controller
    jmp isr_common_handler

    .globl isr39
isr39:
    pushl $0    # No error code for hardware IRQs
    pushl $39   # IRQ7 - Parallel port 1
    jmp isr_common_handler

    .globl isr40
isr40:
    pushl $0    # No error code for hardware IRQs
    pushl $40   # IRQ8 - Real time clock
    jmp isr_common_handler

    .globl isr41
isr41:
    pushl $0    # No error code for hardware IRQs
    pushl $41   # IRQ9 - CGA vertical retrace
    jmp isr_common_handler

    .globl isr42
isr42:
    pushl $0    # No error code for hardware IRQs
    pushl $42   # IRQ10 - Reserved
    jmp isr_common_handler

    .globl isr43
isr43:
    pushl $0    # No error code for hardware IRQs
    pushl $43   # IRQ11 - Reserved
    jmp isr_common_handler

    .globl isr44
isr44:
    pushl $0    # No error code for hardware IRQs
    pushl $44   # IRQ12 - PS/2 Mouse
    jmp isr_common_handler

    .globl isr45
isr45:
    pushl $0    # No error code for hardware IRQs
    pushl $45   # IRQ13 - Math coprocessor
    jmp isr_common_handler

    .globl isr46
isr46:
    pushl $0    # No error code for hardware IRQs
    pushl $46   # IRQ14 - Hard disk controller
    jmp isr_common_handler

    .globl isr47
isr47:
    pushl $0    # No error code for hardware IRQs
    pushl $47   # IRQ15 - Reserved
    jmp isr_common_handler

// interrupt 0x80 is used for system calls, so we configure the entry for that.

    /* System call interrupt handler */
    .globl isr128
isr128:
    pushl $0    # No error code for system calls
    pushl $128  # System call interrupt vector (0x80)
    jmp isr_common_handler

/**
 * @brief Common ISR handler that saves the state, calls the C handler, 
 *          and restores the state. This function is called by all ISRs to
 *          handle the interrupt. It saves the registers, sets up the segment
 *          registers, calls the C handler (interrupt_dispatch), and restores
 *          the state before returning.
 */

.type isr_common_handler, @function
isr_common_handler:
    
    /* 1. save the GP registers */
    /* in the order: eax, ecx, edx, ebx, old esp, ebp, esi, edi */
    pusha

    /* 2. save the data segment register */
    pushl %ds
    pushl %es
    pushl %fs
    pushl %gs

    /* Load kernel data segment into segment registers */
    movl $0x10, %eax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs

    /* 3. Call the C handler for the interrupt dispatching */   
    pushl %esp
    call interrupt_dispatch
    addl $4, %esp

    popl %gs
    popl %fs
    popl %es
    popl %ds
    popa

    /* remove err_code , int_no */
    addl $8, %esp

    iret

    /* stack as non-executable */
    .section .note.GNU-stack,"",@progbits
