#ifndef _PROC_PROCESS_H
#define _PROC_PROCESS_H

#include <stdint.h>
#include <stdbool.h>
#include <interrupts.h>
#include <mm/vmm.h>

//-----------------------------------------------------------------------------
// CONSTANTS
//-----------------------------------------------------------------------------

#define MAX_PROCESS_NAME    32

//-----------------------------------------------------------------------------
// TYPES
//-----------------------------------------------------------------------------

typedef enum {
    STATE_READY = 0,
    STATE_RUNNING,
    STATE_BLOCKED,
    STATE_TERMINATED
} thread_state_t;

// Forward declarations
typedef struct _thread_t thread_t;
typedef struct _process_t process_t;

//-----------------------------------------------------------------------------
// THREAD STRUCTURE
//-----------------------------------------------------------------------------

struct _thread_t {
    uint32_t tid;
    thread_state_t state;
    int32_t priority;
    uint32_t time_slice;
    void* kstack;
    interrupt_context_t* trap_frame;
    process_t* parent_process;
    thread_t* next;           // For ready queue
    thread_t* proc_next;      // For process thread list
    bool in_queue;
    
    //ADD: Store entry point reliably
    void (*entry_point)(void*);
    void* entry_arg;
};  

//-----------------------------------------------------------------------------
// PROCESS STRUCTURE
//-----------------------------------------------------------------------------

struct _process_t {
    uint32_t pid;
    char name[MAX_PROCESS_NAME];
    int32_t priority;
    pagedir_t* page_dir;
    thread_t* thread_list;
    thread_t* main_thread;
    process_t* next;
};

//-----------------------------------------------------------------------------
// FUNCTION PROTOTYPES
//-----------------------------------------------------------------------------

// Process Management
void process_create(process_t* process, const char* name, int32_t priority);
void process_destroy(process_t* process);
int32_t process_spawn(const char* filename);
int32_t process_fork(void);
process_t* process_find_by_pid(uint32_t pid);
void process_exit(process_t* process, int32_t status);
thread_t* _get_main_thread(process_t* process);

// Thread Management
thread_t* thread_create(process_t* parent_process, void* entry, void* arg);
int32_t thread_destroy(thread_t* thread);

// Scheduler
void scheduler_init(void);
void scheduler_tick(interrupt_context_t* context);
void scheduler_switch(thread_t* next_thread);
void scheduler_post(thread_t* thread);

// Accessors
process_t* get_current_proc(void);
thread_t* get_current_thread(void);

#endif // _PROC_PROCESS_H