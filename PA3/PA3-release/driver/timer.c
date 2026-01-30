#include <stdint.h>
#include <driver/timer.h>
#include <interrupts.h>
#include <driver/pic.h>
#include <utils.h>
#include <stdbool.h>

#define LOG_MOD_NAME "TIMER"
#define LOG_MOD_ENABLE 1
#define DEBUG 1
#include <log.h>

#define PIT_BASE_FREQUENCY      1193182U
#define PIC_HW_TIMER_IRQ        0U

static volatile uint32_t g_system_ticks = 0;
static uint32_t g_timer_frequency = 0;
static volatile uint32_t g_interrupt_count = 0;
static volatile bool g_timer_initialized = false;

static void _timer_interrupt_handler(interrupt_context_t* context);
extern void scheduler_tick(interrupt_context_t* context);

void init_system_timer(uint32_t frequency)
{
    LOG_P("TIMER: Initializing with frequency %u Hz\n", frequency);
    
    if (g_timer_initialized) {
        LOG_ERROR("TIMER: Already initialized, reinitializing\n");
    }
    
    if (frequency == 0) {
        LOG_ERROR("TIMER: Zero frequency, using default 100 Hz\n");
        frequency = 100U;
    }
    
    if (frequency > 1000) {
        LOG_ERROR("TIMER: Frequency too high, clamping to 1000 Hz\n");
        frequency = 1000;
    }

    g_timer_frequency = frequency;
    g_system_ticks = 0;
    g_interrupt_count = 0;

    // Calculate divisor
    uint32_t divisor = PIT_BASE_FREQUENCY / g_timer_frequency;
    
    if (divisor == 0) {
        divisor = 1;
    } else if (divisor > 0xFFFFU) {
        divisor = 0xFFFFU;
    }
    
    uint32_t actual_freq = PIT_BASE_FREQUENCY / divisor;
    if (actual_freq != frequency) {
        LOG_DEBUG("TIMER: Actual frequency will be %u Hz\n", actual_freq);
    }

    // Program PIT: Channel 0, Mode 3 (square wave), 16-bit access
    uint8_t command = PIT_SELECT_CHANNEL0 | PIT_ACCESS_MODE_LO_HI | 
                      PIT_MODE_SQUARE_WAVE | PIT_BINARY_MODE;

    outb(command, PIT_COMMAND_PORT);
    outb((uint8_t)(divisor & 0xFFU), PIT_CHANNEL0_DATA_PORT);
    outb((uint8_t)((divisor >> 8) & 0xFFU), PIT_CHANNEL0_DATA_PORT);

    // Register interrupt handler
    register_interrupt_handler(IRQ0_TIMER, _timer_interrupt_handler);
    
    g_timer_initialized = true;
    
    LOG_P("TIMER: Initialization complete - %u Hz, divisor=%u\n",
          actual_freq, divisor);
}

uint32_t get_system_tick_count(void)
{
    return g_system_ticks;
}

void sleep(uint32_t ms)
{
    if (!g_timer_initialized || g_timer_frequency == 0) {
        LOG_ERROR("TIMER: sleep() called but timer not initialized\n");
        return;
    }

    // Convert milliseconds to ticks
    uint32_t ms_div = ms / 1000U;
    uint32_t ms_mod = ms % 1000U;
    uint32_t freq_div = g_timer_frequency / 1000U;
    uint32_t freq_mod = g_timer_frequency % 1000U;

    uint32_t ticks = ms_div * g_timer_frequency;
    ticks += ms_mod * freq_div;
    ticks += (ms_mod * freq_mod + 999U) / 1000U;

    if (ticks == 0) {
        ticks = 1;
    }

    uint32_t start = g_system_ticks;
    
    while ((uint32_t)(g_system_ticks - start) < ticks) {
        __asm__ volatile("hlt");
    }
}

static void _timer_interrupt_handler(interrupt_context_t* context)
{
    g_system_ticks++;
    g_interrupt_count++;
    
    // Log first few interrupts for verification
    if (g_interrupt_count <= 3) {
        LOG_DEBUG("TIMER: Interrupt #%u - tick=%u\n",
                  g_interrupt_count, g_system_ticks);
    }
    
    if (!context) {
        LOG_ERROR("TIMER: NULL context in timer interrupt\n");
        pic_send_eoi(PIC_HW_TIMER_IRQ);
        return;
    }

    pic_send_eoi(PIC_HW_TIMER_IRQ);

    // Call scheduler for preemption
    scheduler_tick(context);
}