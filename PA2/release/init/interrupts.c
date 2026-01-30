#include <stddef.h>     
#include <stdint.h>
#include <string.h>
#include "interrupts.h"
#include "init/idt.h"   
#include "driver/pic.h"


#define MAX_INTERRUPTS 256
#define MAX_HANDLERS_PER_VECTOR 8

/* Handler storage: per-vector fixed list */
static isr_t interrupt_handlers[MAX_INTERRUPTS][MAX_HANDLERS_PER_VECTOR];
static uint8_t handler_counts[MAX_INTERRUPTS];

/* Initialize interrupt subsystem */
void setup_x86_interrupts(void)
{
    memset(interrupt_handlers, 0, sizeof(interrupt_handlers));
    memset(handler_counts, 0, sizeof(handler_counts));

    
    pic_init(32, 40);

    idt_init();

    /* Enable interrupts globally */
    asm volatile("sti" ::: "memory");
}

/* Register a handler for vector n */
void register_interrupt_handler(uint8_t n, isr_t handler)
{
    unsigned int idx = (unsigned int)n;
    if (idx >= MAX_INTERRUPTS) return;

    uint8_t count = handler_counts[idx];
    if (count < MAX_HANDLERS_PER_VECTOR) {
        interrupt_handlers[idx][count] = handler;
        handler_counts[idx] = count + 1;
    }
}

/* Unregister all handlers for vector n */
void unregister_interrupt_handler(uint8_t n)
{
    unsigned int idx = (unsigned int)n;
    if (idx >= MAX_INTERRUPTS) return;

    for (uint8_t i = 0; i < handler_counts[idx]; ++i) {
        interrupt_handlers[idx][i] = NULL;
    }
    handler_counts[idx] = 0;
}

/* Return the first registered handler for vector n (compatibility helper) */
isr_t get_interrupt_handler(uint8_t n)
{
    unsigned int idx = (unsigned int)n;
    if (idx >= MAX_INTERRUPTS) return NULL;

    if (handler_counts[idx] == 0) return NULL;
    return interrupt_handlers[idx][0];
}

/* Dispatch: called from assembly ISR common handler */
void interrupt_dispatch(interrupt_context_t *ctx)
{
    if (!ctx) return;

    uint8_t vec = (uint8_t)(ctx->int_no & 0xFF);
    unsigned int idx = (unsigned int)vec;
    if (idx < MAX_INTERRUPTS) {
        uint8_t count = handler_counts[idx];
        for (uint8_t i = 0; i < count; ++i) {
            isr_t h = interrupt_handlers[idx][i];
            if (h) {
                h(ctx);
            }
        }
    }

    /* Acknowledge PIC if hardware IRQ (32-47) */
    if (vec >= 32 && vec <= 47) {
        
        pic_send_eoi(vec);
    }
}