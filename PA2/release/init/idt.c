#include <stdint.h>
#include <string.h>
#include "init/idt.h"

/* External assembly symbols for all ISR stubs */
extern void isr0(void);   extern void isr1(void);   extern void isr2(void);   extern void isr3(void);
extern void isr4(void);   extern void isr5(void);   extern void isr6(void);   extern void isr7(void);
extern void isr8(void);   extern void isr9(void);   extern void isr10(void);  extern void isr11(void);
extern void isr12(void);  extern void isr13(void);  extern void isr14(void);  extern void isr15(void);
extern void isr16(void);  extern void isr17(void);  extern void isr18(void);  extern void isr19(void);
extern void isr20(void);  extern void isr21(void);  extern void isr22(void);  extern void isr23(void);
extern void isr24(void);  extern void isr25(void);  extern void isr26(void);  extern void isr27(void);
extern void isr28(void);  extern void isr29(void);  extern void isr30(void);  extern void isr31(void);

/* Hardware IRQ stubs (32-47) */
extern void isr32(void);  extern void isr33(void);  extern void isr34(void);  extern void isr35(void);
extern void isr36(void);  extern void isr37(void);  extern void isr38(void);  extern void isr39(void);
extern void isr40(void);  extern void isr41(void);  extern void isr42(void);  extern void isr43(void);
extern void isr44(void);  extern void isr45(void);  extern void isr46(void);  extern void isr47(void);

/* System call stub */
extern void isr128(void);

/* External function to load IDT (implemented in assembly elsewhere) */
extern void load_idt(uint32_t);

/* IDT table and pointer */
#define IDT_ENTRIES 256
static idt_entry_t idt[IDT_ENTRIES];
static idt_ptr_t idt_ptr;

/* Kernel code segment selector - should match your GDT setup */
#ifndef KERNEL_CODE_SEGMENT
#define KERNEL_CODE_SEGMENT 0x08
#endif

/* Create a single IDT entry following specification */
void create_idt_entry(idt_entry_t *entry, uint32_t offset, uint16_t selector, uint8_t gate_type_attr) {
    if (!entry) return;

    /* Split the 32-bit offset into two 16-bit parts */
    entry->offset_low  = (uint16_t)(offset & 0xFFFF);
    entry->offset_high = (uint16_t)((offset >> 16) & 0xFFFF);
    
    /* Set segment selector */
    entry->selector = selector;
    
    /* Reserved field must always be 0 */
    entry->reserved = 0;
    
    /* Set type and attributes (includes present bit, DPL, and gate type) */
    entry->type_attr = gate_type_attr;
}

/* Initialize the complete IDT following specification */
void idt_init(void) {
    /* Initialize the table with NULL values */
    memset(idt, 0, sizeof(idt));

    /* Standard interrupt gate attributes: Present=1, DPL=0, Type=32-bit Interrupt Gate */
    uint8_t interrupt_gate_attr = IDT_ATTR_PRESENT | IDT_ATTR_DPL0 | IDT_GATE_TYPE_32_INT;
    
    /* Install CPU exception handlers (0-31) */
    create_idt_entry(&idt[0],  (uint32_t)isr0,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Divide by Zero
    create_idt_entry(&idt[1],  (uint32_t)isr1,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Debug
    create_idt_entry(&idt[2],  (uint32_t)isr2,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // NMI
    create_idt_entry(&idt[3],  (uint32_t)isr3,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Breakpoint
    create_idt_entry(&idt[4],  (uint32_t)isr4,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Overflow
    create_idt_entry(&idt[5],  (uint32_t)isr5,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Bound Range Exceeded
    create_idt_entry(&idt[6],  (uint32_t)isr6,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Invalid Opcode
    create_idt_entry(&idt[7],  (uint32_t)isr7,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Device Not Available
    create_idt_entry(&idt[8],  (uint32_t)isr8,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Double Fault
    create_idt_entry(&idt[9],  (uint32_t)isr9,  KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Coprocessor Segment Overrun
    create_idt_entry(&idt[10], (uint32_t)isr10, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Invalid TSS
    create_idt_entry(&idt[11], (uint32_t)isr11, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Segment Not Present
    create_idt_entry(&idt[12], (uint32_t)isr12, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Stack Segment Fault
    create_idt_entry(&idt[13], (uint32_t)isr13, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // General Protection Fault
    create_idt_entry(&idt[14], (uint32_t)isr14, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Page Fault
    create_idt_entry(&idt[15], (uint32_t)isr15, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[16], (uint32_t)isr16, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // x87 FP Exception
    create_idt_entry(&idt[17], (uint32_t)isr17, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Alignment Check
    create_idt_entry(&idt[18], (uint32_t)isr18, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Machine Check
    create_idt_entry(&idt[19], (uint32_t)isr19, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // SIMD FP Exception
    create_idt_entry(&idt[20], (uint32_t)isr20, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Virtualization Exception
    create_idt_entry(&idt[21], (uint32_t)isr21, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Control Protection Exception
    create_idt_entry(&idt[22], (uint32_t)isr22, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[23], (uint32_t)isr23, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[24], (uint32_t)isr24, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[25], (uint32_t)isr25, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[26], (uint32_t)isr26, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[27], (uint32_t)isr27, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[28], (uint32_t)isr28, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[29], (uint32_t)isr29, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[30], (uint32_t)isr30, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved
    create_idt_entry(&idt[31], (uint32_t)isr31, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // Reserved

    /* Install hardware IRQ handlers (32-47) */
    create_idt_entry(&idt[32], (uint32_t)isr32, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ0 - Timer
    create_idt_entry(&idt[33], (uint32_t)isr33, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ1 - Keyboard
    create_idt_entry(&idt[34], (uint32_t)isr34, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ2 - Cascade
    create_idt_entry(&idt[35], (uint32_t)isr35, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ3 - Serial 2
    create_idt_entry(&idt[36], (uint32_t)isr36, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ4 - Serial 1
    create_idt_entry(&idt[37], (uint32_t)isr37, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ5 - Parallel 2
    create_idt_entry(&idt[38], (uint32_t)isr38, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ6 - Floppy
    create_idt_entry(&idt[39], (uint32_t)isr39, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ7 - Parallel 1
    create_idt_entry(&idt[40], (uint32_t)isr40, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ8 - CMOS/RTC
    create_idt_entry(&idt[41], (uint32_t)isr41, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ9 - CGA
    create_idt_entry(&idt[42], (uint32_t)isr42, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ10
    create_idt_entry(&idt[43], (uint32_t)isr43, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ11
    create_idt_entry(&idt[44], (uint32_t)isr44, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ12 - PS/2 Mouse
    create_idt_entry(&idt[45], (uint32_t)isr45, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ13 - FPU
    create_idt_entry(&idt[46], (uint32_t)isr46, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ14 - Primary IDE
    create_idt_entry(&idt[47], (uint32_t)isr47, KERNEL_CODE_SEGMENT, interrupt_gate_attr);  // IRQ15 - Secondary IDE

    /* System call interrupt (vector 0x80) - allow user mode access with DPL=3 */
    uint8_t syscall_gate_attr = IDT_ATTR_PRESENT | IDT_ATTR_DPL3 | IDT_GATE_TYPE_32_INT;
    create_idt_entry(&idt[128], (uint32_t)isr128, KERNEL_CODE_SEGMENT, syscall_gate_attr);

    /* Load the IDT into CPU */
    idt_ptr.limit = (uint16_t)(sizeof(idt_entry_t) * IDT_ENTRIES - 1);
    idt_ptr.base  = (uint32_t)&idt;
    load_idt((uint32_t)&idt_ptr);
}