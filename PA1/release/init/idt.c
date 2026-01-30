#include <stdint.h>
#include <string.h>
#include "init/idt.h"
#include  <stddef.h>
// External ISR stubs for CPU exceptions
extern void isr0(void);   
extern void isr1(void);   
extern void isr2(void);   
extern void isr3(void);
extern void isr4(void);   
extern void isr5(void);   
extern void isr6(void);   
extern void isr7(void);
extern void isr8(void);   
extern void isr9(void);   
extern void isr10(void);  
extern void isr11(void);
extern void isr12(void);  
extern void isr13(void);  
extern void isr14(void);  
extern void isr15(void);
extern void isr16(void);  
extern void isr17(void);  
extern void isr18(void);  
extern void isr19(void);
extern void isr20(void);  
extern void isr21(void);  
extern void isr22(void);  
extern void isr23(void);
extern void isr24(void);  
extern void isr25(void);  
extern void isr26(void);  
extern void isr27(void);
extern void isr28(void);  
extern void isr29(void);  
extern void isr30(void);  
extern void isr31(void);

// External ISR stubs for hardware interrupts & System call interrupt stub
extern void isr32(void);  extern void isr33(void);  
extern void isr34(void);  extern void isr35(void);
extern void isr36(void);  extern void isr37(void);  
extern void isr38(void);  extern void isr39(void);
extern void isr40(void);  extern void isr41(void);  
extern void isr42(void);  extern void isr43(void);
extern void isr44(void);  extern void isr45(void);  
extern void isr46(void);  extern void isr47(void);
extern void isr128(void);

//loading IDT
extern void load_idt(uint32_t);

// IDT storage and management
#define MAX_IDT_ENTRIES 256
static idt_entry_t interrupt_table[MAX_IDT_ENTRIES];
static idt_ptr_t idtr_struct;

// Kernel code segment - must match GDT configuration
#ifndef KERNEL_CODE_SEGMENT
#define KERNEL_CODE_SEGMENT 0x08
#endif

// Setup individual IDT gate entry
void create_idt_entry(idt_entry_t *field, uint32_t offset, uint16_t selector, uint8_t gate_type_attr) {
    if (field == NULL) return;

    // Setup handler address (split into high and low parts)
    field->base_lo = offset & 0xFFFF;
    field->base_hi = (offset >> 16) & 0xFFFF;
    
    // Configure segment selector
    field->sel = selector;
    
    // Reserved field must be zero
    field->zero = 0;
    
    // Set gate attributes and type
    field->flags = gate_type_attr;
}

// Initialize IDT with all required handlers
void idt_init(void) {
    // Clear the entire IDT first
    memset(interrupt_table, 0, sizeof(interrupt_table));

    // Prepare standard gate attributes for kernel interrupts
    uint8_t kernel_gate = IDT_ATTR_PRESENT | IDT_ATTR_DPL0 | IDT_GATE_TYPE_32_INT;
    
    // Setup CPU exception handlers (vectors 0-31)
    create_idt_entry(&interrupt_table[0],  (uint32_t)isr0,  KERNEL_CODE_SEGMENT, kernel_gate);  // Division Error
    create_idt_entry(&interrupt_table[1],  (uint32_t)isr1,  KERNEL_CODE_SEGMENT, kernel_gate);  // Debug Exception
    create_idt_entry(&interrupt_table[2],  (uint32_t)isr2,  KERNEL_CODE_SEGMENT, kernel_gate);  // Non-maskable Interrupt
    create_idt_entry(&interrupt_table[3],  (uint32_t)isr3,  KERNEL_CODE_SEGMENT, kernel_gate);  // Breakpoint
    create_idt_entry(&interrupt_table[4],  (uint32_t)isr4,  KERNEL_CODE_SEGMENT, kernel_gate);  // Overflow
    create_idt_entry(&interrupt_table[5],  (uint32_t)isr5,  KERNEL_CODE_SEGMENT, kernel_gate);  // Bound Range Exceeded
    create_idt_entry(&interrupt_table[6],  (uint32_t)isr6,  KERNEL_CODE_SEGMENT, kernel_gate);  // Invalid Opcode
    create_idt_entry(&interrupt_table[7],  (uint32_t)isr7,  KERNEL_CODE_SEGMENT, kernel_gate);  // Device Not Available
    create_idt_entry(&interrupt_table[8],  (uint32_t)isr8,  KERNEL_CODE_SEGMENT, kernel_gate);  // Double Fault
    create_idt_entry(&interrupt_table[9],  (uint32_t)isr9,  KERNEL_CODE_SEGMENT, kernel_gate);  // Coprocessor Segment Overrun
    create_idt_entry(&interrupt_table[10], (uint32_t)isr10, KERNEL_CODE_SEGMENT, kernel_gate);  // Invalid TSS
    create_idt_entry(&interrupt_table[11], (uint32_t)isr11, KERNEL_CODE_SEGMENT, kernel_gate);  // Segment Not Present
    create_idt_entry(&interrupt_table[12], (uint32_t)isr12, KERNEL_CODE_SEGMENT, kernel_gate);  // Stack Segment Fault
    create_idt_entry(&interrupt_table[13], (uint32_t)isr13, KERNEL_CODE_SEGMENT, kernel_gate);  // General Protection Fault
    create_idt_entry(&interrupt_table[14], (uint32_t)isr14, KERNEL_CODE_SEGMENT, kernel_gate);  // Page Fault
    create_idt_entry(&interrupt_table[15], (uint32_t)isr15, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[16], (uint32_t)isr16, KERNEL_CODE_SEGMENT, kernel_gate);  // x87 Floating-Point Exception
    create_idt_entry(&interrupt_table[17], (uint32_t)isr17, KERNEL_CODE_SEGMENT, kernel_gate);  // Alignment Check
    create_idt_entry(&interrupt_table[18], (uint32_t)isr18, KERNEL_CODE_SEGMENT, kernel_gate);  // Machine Check
    create_idt_entry(&interrupt_table[19], (uint32_t)isr19, KERNEL_CODE_SEGMENT, kernel_gate);  // SIMD Floating-Point Exception
    create_idt_entry(&interrupt_table[20], (uint32_t)isr20, KERNEL_CODE_SEGMENT, kernel_gate);  // Virtualization Exception
    create_idt_entry(&interrupt_table[21], (uint32_t)isr21, KERNEL_CODE_SEGMENT, kernel_gate);  // Control Protection Exception
    
    // Setup reserved exception vectors (22-31)
    create_idt_entry(&interrupt_table[22], (uint32_t)isr22, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[23], (uint32_t)isr23, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[24], (uint32_t)isr24, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[25], (uint32_t)isr25, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[26], (uint32_t)isr26, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[27], (uint32_t)isr27, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[28], (uint32_t)isr28, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[29], (uint32_t)isr29, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[30], (uint32_t)isr30, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved
    create_idt_entry(&interrupt_table[31], (uint32_t)isr31, KERNEL_CODE_SEGMENT, kernel_gate);  // Reserved

    // Setup hardware interrupt handlers (vectors 32-47) - these are PIC remapped IRQs
    create_idt_entry(&interrupt_table[32], (uint32_t)isr32, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ0 Timer
    create_idt_entry(&interrupt_table[33], (uint32_t)isr33, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ1 Keyboard
    create_idt_entry(&interrupt_table[34], (uint32_t)isr34, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ2 Cascade
    create_idt_entry(&interrupt_table[35], (uint32_t)isr35, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ3 Serial Port 2
    create_idt_entry(&interrupt_table[36], (uint32_t)isr36, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ4 Serial Port 1
    create_idt_entry(&interrupt_table[37], (uint32_t)isr37, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ5 Parallel Port 2
    create_idt_entry(&interrupt_table[38], (uint32_t)isr38, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ6 Floppy Disk
    create_idt_entry(&interrupt_table[39], (uint32_t)isr39, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ7 Parallel Port 1
    create_idt_entry(&interrupt_table[40], (uint32_t)isr40, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ8 CMOS Real-time Clock
    create_idt_entry(&interrupt_table[41], (uint32_t)isr41, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ9 CGA Vertical Retrace
    create_idt_entry(&interrupt_table[42], (uint32_t)isr42, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ10 Reserved
    create_idt_entry(&interrupt_table[43], (uint32_t)isr43, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ11 Reserved
    create_idt_entry(&interrupt_table[44], (uint32_t)isr44, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ12 PS/2 Mouse
    create_idt_entry(&interrupt_table[45], (uint32_t)isr45, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ13 Math Coprocessor
    create_idt_entry(&interrupt_table[46], (uint32_t)isr46, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ14 Hard Disk Controller
    create_idt_entry(&interrupt_table[47], (uint32_t)isr47, KERNEL_CODE_SEGMENT, kernel_gate);  // IRQ15 Reserved

    // syscall interrupt (0x80) with user-level access
    uint8_t user_gate = IDT_ATTR_PRESENT | IDT_ATTR_DPL3 | IDT_GATE_TYPE_32_INT;
    create_idt_entry(&interrupt_table[128], (uint32_t)isr128, KERNEL_CODE_SEGMENT, user_gate);

    // Configure IDT descriptor and load into CPU
    idtr_struct.limit = (uint16_t)(sizeof(idt_entry_t) * MAX_IDT_ENTRIES - 1);
    idtr_struct.base  = (uint32_t)&interrupt_table[0];
    load_idt((uint32_t)&idtr_struct);
}