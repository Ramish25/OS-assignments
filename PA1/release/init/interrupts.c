#include <stddef.h>     
#include <stdint.h>
#include <string.h>
#include "interrupts.h"
#include "init/idt.h"   
#include "driver/pic.h"

/* System configuration parameters */
#define MAX_INTERRUPT_VECTORS 256
#define MAX_HANDLERS_PER_VECTOR 8

/* Interrupt management data structures */
typedef struct {
    isr_t service_routines[MAX_INTERRUPT_VECTORS][MAX_HANDLERS_PER_VECTOR];
    uint8_t active_handler_counts[MAX_INTERRUPT_VECTORS];
} interrupt_manager_t;

static interrupt_manager_t irq_manager;

/* Initialize the complete interrupt management system */
void setup_x86_interrupts(void)
{
    /* Initialize interrupt management structure */
    memset(&irq_manager, 0, sizeof(interrupt_manager_t));

    /* Configure PIC controllers with base vectors 32 and 40 */
    pic_init(32, 40);

    /* Setup Interrupt Descriptor Table */
    idt_init();

    /* Activate global interrupt handling */
    asm volatile("sti" ::: "memory");
}

/* Add an interrupt handler for a specific vector */
void register_interrupt_handler(uint8_t int_no, isr_t handler)
{
    uint32_t vector_num = (uint32_t)int_no;
    
    /* Validate vector number is within range */
    if (vector_num >= MAX_INTERRUPT_VECTORS) return;

    uint8_t handler_slot = irq_manager.active_handler_counts[vector_num];
    
    /* Check if we have available slots */
    if (handler_slot < MAX_HANDLERS_PER_VECTOR) {
        irq_manager.service_routines[vector_num][handler_slot] = handler;
        irq_manager.active_handler_counts[vector_num]++;
    }
}

/* Remove all handlers for a specific interrupt vector */
void unregister_interrupt_handler(uint8_t int_no)
{
    uint32_t vector_num = (uint32_t)int_no;
    
    /* Validate vector number is within range */
    if (vector_num >= MAX_INTERRUPT_VECTORS) return;

    uint8_t total_handlers = irq_manager.active_handler_counts[vector_num];
    
    /* Clear all handler entries for this vector */
    for (uint8_t handler_idx = 0; handler_idx < total_handlers; ++handler_idx) {
        irq_manager.service_routines[vector_num][handler_idx] = NULL;
    }
    
    /* Reset handler count */
    irq_manager.active_handler_counts[vector_num] = 0;
}

/* Retrieve the primary handler for a given interrupt vector */
isr_t get_interrupt_handler(uint8_t int_no)
{
    uint32_t vector_num = (uint32_t)int_no;
    
    /* Validate vector number and check if handlers exist */
    if (vector_num >= MAX_INTERRUPT_VECTORS) return NULL;
    if (irq_manager.active_handler_counts[vector_num] == 0) return NULL;
    
    /* Return first registered handler */
    return irq_manager.service_routines[vector_num][0];
}

/* Main interrupt processing routine invoked from assembly stubs */
void interrupt_dispatch(interrupt_context_t *context)
{
    /* Validate context pointer */
    if (!context) return;

    uint8_t vector_id = (uint8_t)(context->int_no & 0xFF);
    uint32_t lookup_index = (uint32_t)vector_id;
    
    /* Process interrupt if vector is valid */
    if (lookup_index < MAX_INTERRUPT_VECTORS) {
        uint8_t num_handlers = irq_manager.active_handler_counts[lookup_index];
        
        /* Invoke all registered service routines for this vector */
        for (uint8_t routine_idx = 0; routine_idx < num_handlers; ++routine_idx) {
            isr_t service_routine = irq_manager.service_routines[lookup_index][routine_idx];
            if (service_routine != NULL) {
                service_routine(context);
            }
        }
    }

    /* Handle hardware interrupt acknowledgment for PIC interrupts (32-47) */
    if (vector_id >= 32 && vector_id <= 47) {
        pic_send_eoi(vector_id);
    }
}