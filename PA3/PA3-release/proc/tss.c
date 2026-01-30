#include <proc/tss.h>
#include <stdint.h>

#define LOG_MOD_NAME "TSS"
#define LOG_MOD_ENABLE 1
#define DEBUG 1
#include <log.h>

static tss_t g_tss;

void tss_flush(uint16_t selector)
{
    LOG_P("TSS: Loading task register with selector 0x%04x\n", selector);
    
    if (selector == 0) {
        LOG_ERROR("TSS: Invalid selector 0x0000\n");
        return;
    }
    
    __asm__ volatile("ltr %0" : : "r"(selector));
    
    LOG_P("TSS: Task register loaded successfully\n");
}

void tss_update_esp0(uint32_t esp0)
{
    LOG_DEBUG("TSS: Updating esp0 from 0x%08x to 0x%08x\n", g_tss.esp0, esp0);
    
    
    // Validate esp0 is not NULL (real bug)
    if (esp0 == 0) {
        LOG_ERROR("TSS: FATAL - esp0 is NULL, refusing update\n");
        return;
    }
    
    // Warn about suspicious values but don't block update
    if (esp0 < 0xC0000000) {
        LOG_ERROR("TSS: WARNING - esp0=0x%08x below kernel space\n", esp0);
    }
    
    if ((esp0 & 0xF) != 0) {
        LOG_ERROR("TSS: WARNING - esp0=0x%08x not 16-byte aligned\n", esp0);
    }
    
    // Always update unless NULL
    g_tss.esp0 = esp0;
    LOG_DEBUG("TSS: esp0 updated successfully\n");
}

tss_t* tss_get_global(void)
{
    return &g_tss;
}