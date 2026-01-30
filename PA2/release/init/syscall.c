#include <proc/syscall.h>
#include <init/tty.h>
#include <interrupts.h>
#include <utils.h>
#include <stdint.h>
#include <stddef.h>

//! System call dispatch table - function pointers for each system call
typedef uint32_t (*syscall_handler_t)(uint32_t arg1, uint32_t arg2, uint32_t arg3, uint32_t arg4, uint32_t arg5);

//! Forward declarations for kernel-side system call handlers
static uint32_t sys_read(uint32_t buffer, uint32_t size, uint32_t unused1, uint32_t unused2, uint32_t unused3);
static uint32_t sys_write(uint32_t buffer, uint32_t size, uint32_t unused1, uint32_t unused2, uint32_t unused3);

//! System call dispatch table
static syscall_handler_t syscall_table[] = {
    [SYSCALL_READ]  = sys_read,
    [SYSCALL_WRITE] = sys_write,
    [SYSCALL_FORK]  = NULL,  // Not implemented yet
};

#define SYSCALL_TABLE_SIZE (sizeof(syscall_table) / sizeof(syscall_table[0]))

//! Kernel-side system call implementations

//! Read system call - reads from terminal input
static uint32_t sys_read(uint32_t buffer, uint32_t size, uint32_t unused1, uint32_t unused2, uint32_t unused3) {
    (void)unused1; (void)unused2; (void)unused3; // Suppress unused parameter warnings
    
    // Basic parameter validation
    if (buffer == 0 || size == 0) {
        return 0; // Invalid parameters
    }
    
    // Call terminal read function
    terminal_read((char*)buffer, size);
    
    // Return number of bytes read (simplified - just return size for now)
    return size;
}

//! Write system call - writes to terminal output
static uint32_t sys_write(uint32_t buffer, uint32_t size, uint32_t unused1, uint32_t unused2, uint32_t unused3) {
    (void)unused1; (void)unused2; (void)unused3; // Suppress unused parameter warnings
    
    // Basic parameter validation
    if (buffer == 0 || size == 0) {
        return 0; // Invalid parameters
    }
    
    // Call terminal write function
    terminal_write((const char*)buffer, size);
    
    // Return number of bytes written
    return size;
}

//! System call interrupt handler
void syscall_handler(interrupt_context_t* context) {
    // Re-enable interrupts for better system responsiveness
    sti();
    
    // Extract system call number from EAX register
    uint32_t syscall_num = context->eax;
    
    // Extract arguments from registers (Linux x86 convention)
    uint32_t arg1 = context->ebx;  // First argument
    uint32_t arg2 = context->ecx;  // Second argument
    uint32_t arg3 = context->edx;  // Third argument
    uint32_t arg4 = context->esi;  // Fourth argument
    uint32_t arg5 = context->edi;  // Fifth argument
    
    uint32_t return_value = 0;
    
    // Validate system call number and dispatch
    if (syscall_num < SYSCALL_TABLE_SIZE && syscall_table[syscall_num] != NULL) {
        // Call the appropriate system call handler
        return_value = syscall_table[syscall_num](arg1, arg2, arg3, arg4, arg5);
    } else {
        // Invalid system call number
        return_value = 0xFFFFFFFF; // Return error value
    }
    
    // Store return value in EAX register for return to user space
    context->eax = return_value;
}

//! Initialize system call subsystem
void syscall_init(void) {
    // Register system call handler at interrupt vector 0x80
    register_interrupt_handler(SYSCALL_VECTOR, syscall_handler);
}

//! User-space system call wrappers

//! Read system call wrapper
uint32_t read(char* buffer, uint32_t size) {
    uint32_t ret_val;
    
    // Use inline assembly to invoke system call
    __asm__ volatile (
        "int $0x80"                 // Trigger system call interrupt
        : "=a" (ret_val)            // Output: return value in EAX
        : "a" (SYSCALL_READ),       // Input: system call number in EAX
          "b" (buffer),             // Input: first argument in EBX
          "c" (size)                // Input: second argument in ECX
        : "memory"                  // Clobbered: memory
    );
    
    return ret_val;
}

//! Write system call wrapper
uint32_t write(const char* buffer, uint32_t size) {
    uint32_t ret_val;
    
    // Use inline assembly to invoke system call
    __asm__ volatile (
        "int $0x80"                 // Trigger system call interrupt
        : "=a" (ret_val)            // Output: return value in EAX
        : "a" (SYSCALL_WRITE),      // Input: system call number in EAX
          "b" (buffer),             // Input: first argument in EBX
          "c" (size)                // Input: second argument in ECX
        : "memory"                  // Clobbered: memory
    );
    
    return ret_val;
}