/**
 * @file interrupts.h
 * @author Abdul Rafay (abdul.rafay@lums.edu.pk)
 * @brief Provides the interface to setup and manage interrupts in the x86 architecture. This includes defining the interrupt context, registering interrupt handlers, and setting up the IDT (Interrupt Descriptor Table) and PIC (Programmable Interrupt Controller).
 * @version 0.1
 * 
 * @copyright Copyright (c) 2025
 * 
 */

#ifndef _SYS_INTERRUPTS_H
#define _SYS_INTERRUPTS_H

#include <stdint.h>

/**
 * @brief Represents the context/state before servicing an interrupt. Note that this context is saved by the routine called `isr_common_handler` from the file `isr.s`, which is the common handler for all interrupts.
 * The order of the fields in this structure is important, as it matches the order in which the registers are pushed onto the stack by the `isr_common_handler` routine. Note that x86 calling convention dictates parameters are pushed onto the stack in reverse order, so the first parameter is pushed last.
 * 
 */

/*
 * interrupt_context_t (matches isr_common_handler stack layout)
 *
 * Memory layout at pointer passed to interrupt_dispatch (pointer -> gs):
 * 0x00: gs
 * 0x04: fs
 * 0x08: es
 * 0x0C: ds
 * 0x10: edi
 * 0x14: esi
 * 0x18: ebp
 * 0x1C: esp
 * 0x20: ebx
 * 0x24: edx
 * 0x28: ecx
 * 0x2C: eax
 * 0x30: int_no
 * 0x34: err_code
 * 0x38: eip
 * 0x3C: cs
 * 0x40: eflags
 */

struct interrupt_context {
  uint32_t gs, fs, es, ds;           // pushed by isr_common_handler (in that order)
  uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; // pusha order as stored on stack
  uint32_t int_no;                   // pushed by stub (top of stub pushes)
  uint32_t err_code;                 // pushed by stub (below int_no)
  uint32_t eip, cs, eflags;          // pushed by CPU on interrupt entry
};

typedef struct interrupt_context interrupt_context_t;

/**
 * @brief Defines the standard interface used by the interrupt handlers setup by the kernel.
 * After setting up the context, the generic irq stub should pass the control and context to the corresponding ISR.
 */
typedef void (*interrupt_service_t)(interrupt_context_t*);

/* backward-compatible alias used in previous headers/implementations */
typedef interrupt_service_t isr_t;

/* Function prototypes — no implementation in this header */
void register_interrupt_handler(uint8_t n, isr_t handler);
void unregister_interrupt_handler(uint8_t n);
isr_t get_interrupt_handler(uint8_t n);
void interrupt_dispatch(interrupt_context_t *ctx);
void setup_x86_interrupts(void);

/* This is a standard assignment of IRQ pins to the hardware devices in the 
   original PC AT. QEMU simulates that. */

//! defines for the IRQs and interrupt numbers
#define IRQ0_TIMER          32 // Timer interrupt
#define IRQ1_KEYBOARD       33 // Keyboard interrupt
#define IRQ3_SERIAL2        35 // Serial port 2 interrupt
#define IRQ4_SERIAL1        36 // Serial port 1 interrupt
#define IRQ5_PARALLEL2      37 // Parallel port 2 interrupt
#define IRQ6_FLOPPY         38 // Floppy disk controller interrupt
#define IRQ7_PARALLEL1      39 // Parallel port 1 interrupt
#define IRQ8_CMOSRTC        40 // CMOS real-time clock interrupt
#define IRQ9_CGA_VRETRACE   41 // CGA vertical retrace
#define IRQ13_FPU           45 // Floating Point Unit
#define IRQ14_HDC           46 // Hard Disk Controller

//! software generated interrupt for the system call
#define ISR128_SYSCALL      0x80 // syscall interrupt

#endif // !_SYS_INTERRUPTS_H
