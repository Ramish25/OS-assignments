#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include <interrupts.h>
#include <init/tty.h>
#include <driver/pic.h>
#include <init/syscall.h>

/* Default syscall identifiers if not defined in header */
#ifndef SYSCALL_READ
#define SYSCALL_READ  0
#endif

#ifndef SYSCALL_WRITE
#define SYSCALL_WRITE 1
#endif

/* System call dispatch table size */
#define SYSCALL_DISPATCH_TABLE_SIZE 16U

/* System call service routine type definition */
typedef uint32_t (*system_service_t)(interrupt_context_t*);

/* Internal service routine declarations */
static uint32_t process_read_request(interrupt_context_t* registers);
static uint32_t process_write_request(interrupt_context_t* registers);

/* Dispatch table for system call routing */
static system_service_t service_dispatch_table[SYSCALL_DISPATCH_TABLE_SIZE];

/* Initialize system call subsystem */
void syscall_init(void)
{
    /* Clear dispatch table entries */
    for (unsigned table_index = 0; table_index < SYSCALL_DISPATCH_TABLE_SIZE; ++table_index) {
        service_dispatch_table[table_index] = NULL;
    }

    /* Populate supported system call handlers */
    if (SYSCALL_READ < SYSCALL_DISPATCH_TABLE_SIZE)  
        service_dispatch_table[SYSCALL_READ] = process_read_request;
    if (SYSCALL_WRITE < SYSCALL_DISPATCH_TABLE_SIZE) 
        service_dispatch_table[SYSCALL_WRITE] = process_write_request;

    /* Register system call interrupt handler for vector 0x80 */
    register_interrupt_handler(0x80, syscall_handler);
}

/* Main system call interrupt handler */
void syscall_handler(interrupt_context_t* context)
{
    if (context == NULL) {
        return;
    }

    /* Extract system call number from EAX register */
    uint32_t service_number = (uint32_t) context->eax;

    /* Default error return value */
    uint32_t result_value = (uint32_t)-1;

    /* Validate system call number and dispatch */
    if (service_number < SYSCALL_DISPATCH_TABLE_SIZE) {
        system_service_t service_routine = service_dispatch_table[service_number];
        if (service_routine != NULL) {
            /* Use inline assembly to invoke the service routine with proper register handling */
            __asm__ volatile (
                "pushl %%eax\n\t"           // Save EAX
                "pushl %%ecx\n\t"           // Save ECX  
                "pushl %%edx\n\t"           // Save EDX
                "pushl %1\n\t"              // Push context parameter
                "call *%2\n\t"              // Call service routine
                "addl $4, %%esp\n\t"       // Clean up stack (remove context parameter)
                "movl %%eax, %0\n\t"       // Store return value
                "popl %%edx\n\t"            // Restore EDX
                "popl %%ecx\n\t"            // Restore ECX
                "popl %%eax"                // Restore EAX
                : "=m" (result_value)       // Output: result stored in result_value
                : "r" (context), "r" (service_routine)  // Input: context and function pointer
                : "memory"                  // Clobber memory
            );
        }
    }

    /* Store return value in EAX register for user space */
    context->eax = result_value;
}

/* System call service implementations */

/* Handle read system call requests */
static uint32_t process_read_request(interrupt_context_t* registers)
{
    if (registers == NULL) return 0;

    char* input_buffer = (char*) registers->ebx;
    uint32_t buffer_capacity = (uint32_t) registers->ecx;

    if (input_buffer == NULL || buffer_capacity == 0) {
        return 0;
    }

    /* Delegate to terminal subsystem for input processing */
    terminal_read(input_buffer, buffer_capacity);

    /* Calculate actual bytes read */
    uint32_t characters_read = 0;
    while (characters_read < buffer_capacity && input_buffer[characters_read] != '\0') {
        ++characters_read;
    }

    return characters_read;
}

/* Handle write system call requests */
static uint32_t process_write_request(interrupt_context_t* registers)
{
    if (registers == NULL) return 0;

    const char* output_data = (const char*) registers->ebx;
    uint32_t data_length = (uint32_t) registers->ecx;

    if (output_data == NULL || data_length == 0) {
        return 0;
    }

    /* Delegate to terminal subsystem for output processing */
    terminal_write(output_data, data_length);

    return data_length;
}

/* Kernel-internal system call wrappers */

uint32_t read(char* buffer, uint32_t size)
{
    if (buffer == NULL || size == 0) return 0;
    
    terminal_read(buffer, size);
    
    uint32_t bytes_processed = 0;
    while (bytes_processed < size && buffer[bytes_processed] != '\0') {
        ++bytes_processed;
    }
    
    return bytes_processed;
}

uint32_t write(const char* buffer, uint32_t size)
{
    if (buffer == NULL || size == 0) return 0;
    
    terminal_write(buffer, size);
    
    return size;
}