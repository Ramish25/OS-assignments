#include <proc/process.h>
#include <proc/elf.h>
#include <proc/tss.h>
#include <mm/vmm.h>
#include <mm/kheap.h>
#include <interrupts.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <utils.h>
#include <mem.h>

#define LOG_MOD_NAME "SCHED"
#define LOG_MOD_ENABLE 1
#define DEBUG 1
#include <log.h>


// CONSTANTS

#define KERNEL_STACK_SIZE       8192
#define TIME_SLICE_DEFAULT      10
#define INIT_THREAD_TID         0
#define INIT_PROCESS_PID        0
#define USER_SPACE_START        0x00100000
#define USER_SPACE_END          0xBFFFFFFF
#define KERNEL_SPACE_START      0xC0000000

// GLOBAL STATE

static uint32_t next_pid = 1;
static uint32_t next_tid = 1;
static thread_t* current_thread = NULL;
static thread_t* ready_queue_head = NULL;
static thread_t* ready_queue_tail = NULL;
static process_t* process_list_head = NULL;
static process_t init_process;
static thread_t init_thread;
static bool scheduler_initialized = false;
static interrupt_context_t init_trap_frame;


// FORWARD DECLARATIONS

static void enqueue_thread(thread_t* thread);
static thread_t* dequeue_thread(void);
static void remove_from_queue(thread_t* thread);
static void thread_trampoline(void);
static interrupt_context_t* setup_kernel_trap_frame(
    void* kstack, uint32_t stack_size, void* entry_point, void* arg);

// TRAP FRAME SETUP

static interrupt_context_t* setup_kernel_trap_frame(
    void* kstack, uint32_t stack_size, void* entry_point, void* arg)
{
    uint8_t* stack_top = (uint8_t*)kstack + stack_size;
    interrupt_context_t* frame = 
        (interrupt_context_t*)(stack_top - sizeof(interrupt_context_t));
    
    memset(frame, 0, sizeof(interrupt_context_t));
    
    // Kernel mode segments
    frame->ds = 0x10;
    frame->cs = 0x08;
    frame->ss = 0x10;
    frame->eip = (uint32_t)thread_trampoline;
    frame->eflags = 0x202;
    
    // Stack pointer below trap frame with safety margin
    uint32_t usable_stack_top = (uint32_t)frame - 128;
    usable_stack_top &= ~0xF;
    frame->esp = usable_stack_top;
    frame->useresp = usable_stack_top;
    frame->ebp = usable_stack_top;
    
    // Pass entry point and arg through registers
    frame->edi = (uint32_t)entry_point;
    frame->esi = (uint32_t)arg;
    
    frame->eax = frame->ebx = frame->ecx = frame->edx = 0;
    frame->error_code = 0;
    frame->interrupt_number = 0;
    
    return frame;
}


// THREAD TRAMPOLINE

static void __attribute__((noreturn)) thread_trampoline(void)
{
    sti();
    
    thread_t* current = get_current_thread();
    void (*entry)(void*) = current ? current->entry_point : NULL;
    void* arg = current ? current->entry_arg : NULL;
    
    LOG_DEBUG("SCHED: Thread TID=%u starting\n", current ? current->tid : 0);
    
    if (entry) {
        entry(arg);
    }
    
    // Thread finished - mark terminated and force context switch
    if (current) {
        cli();
        current->state = STATE_TERMINATED;
        remove_from_queue(current);
        sti();
    }
    
    __asm__ volatile("int $0x20");
    
    while (1) {
        cli();
        __asm__ volatile("hlt");
    }
}


// PROCESS MANAGEMENT

void process_create(process_t* process, const char* name, int32_t priority)
{
    if (!process || !name) {
        return;
    }

    process->pid = next_pid++;
    strncpy(process->name, name, sizeof(process->name) - 1);
    process->name[sizeof(process->name) - 1] = '\0';
    process->priority = priority;
    process->thread_list = NULL;
    process->main_thread = NULL;
    process->next = NULL;
    
    process->page_dir = vmm_create_address_space();
    if (!process->page_dir) {
        next_pid--;
        return;
    }
    
    // Copy identity mapping and kernel high memory
    pagedir_t* kernel_dir = vmm_get_kerneldir();
    if (kernel_dir) {
        process->page_dir->table[0] = kernel_dir->table[0];
        for (uint32_t i = 768; i < 1024; i++) {
            process->page_dir->table[i] = kernel_dir->table[i];
        }
    }
    
    // Add to process list
    cli();
    process->next = process_list_head;
    process_list_head = process;
    sti();
    
    LOG_DEBUG("SCHED: Process PID=%u '%s' created\n", process->pid, process->name);
}

void process_destroy(process_t* process)
{
    if (!process) {
        return;
    }

    LOG_DEBUG("SCHED: Destroying process PID=%u\n", process->pid);

    cli();
    
    // Destroy all threads
    thread_t* thread = process->thread_list;
    while (thread) {
        thread_t* next = thread->proc_next;
        
        if (thread != current_thread) {
            thread->state = STATE_TERMINATED;
            remove_from_queue(thread);
            
            if (thread->kstack) {
                free(thread->kstack);
            }
            free(thread);
        } else {
            thread->state = STATE_TERMINATED;
            remove_from_queue(thread);
        }
        
        thread = next;
    }
    
    process->thread_list = NULL;

    // Free user space memory
    if (process->page_dir && process->page_dir != vmm_get_kerneldir()) {
        vmm_free_region(process->page_dir, (void*)USER_SPACE_START, 
                       USER_SPACE_END - USER_SPACE_START);
    }

    // Remove from process list
    if (process_list_head == process) {
        process_list_head = process->next;
    } else {
        process_t* prev = process_list_head;
        while (prev && prev->next != process) {
            prev = prev->next;
        }
        if (prev) {
            prev->next = process->next;
        }
    }
    
    sti();
}

int32_t process_spawn(const char* filename)
{
    if (!filename) {
        return -1;
    }

    process_t* proc = (process_t*)malloc(sizeof(process_t));
    if (!proc) {
        return -2;
    }

    process_create(proc, filename, 0);
    
    if (!proc->page_dir) {
        free(proc);
        return -3;
    }

    void* entry_point = NULL;
    int32_t result = elf_load(filename, proc->page_dir, &entry_point);
    
    if (result != 0 || !entry_point) {
        process_destroy(proc);
        free(proc);
        return -4;
    }

    // Create main thread
    thread_t* main_thread = (thread_t*)malloc(sizeof(thread_t));
    if (!main_thread) {
        process_destroy(proc);
        free(proc);
        return -5;
    }

    void* kstack = malloc(KERNEL_STACK_SIZE);
    if (!kstack) {
        free(main_thread);
        process_destroy(proc);
        free(proc);
        return -6;
    }

    main_thread->tid = next_tid++;
    main_thread->state = STATE_READY;
    main_thread->priority = proc->priority;
    main_thread->time_slice = TIME_SLICE_DEFAULT;
    main_thread->kstack = kstack;
    main_thread->parent_process = proc;
    main_thread->next = NULL;
    main_thread->proc_next = NULL;
    main_thread->in_queue = false;
    main_thread->entry_point = (void (*)(void*))entry_point;
    main_thread->entry_arg = NULL;

    // Allocate user stack
    uint32_t stack_bottom = USER_STACK_TOP - USER_STACK_SIZE;
    if (!vmm_alloc_region(proc->page_dir, (void*)stack_bottom, 
                         USER_STACK_SIZE, 
                         PTE_PRESENT | PTE_WRITABLE | PTE_USER)) {
        free(kstack);
        free(main_thread);
        process_destroy(proc);
        free(proc);
        return -7;
    }

    // Setup trap frame for USER mode
    uint8_t* stack_top = (uint8_t*)kstack + KERNEL_STACK_SIZE;
    interrupt_context_t* frame = 
        (interrupt_context_t*)(stack_top - sizeof(interrupt_context_t));
    
    memset(frame, 0, sizeof(interrupt_context_t));
    
    frame->ds = 0x23;
    frame->cs = 0x1B;
    frame->ss = 0x23;
    frame->eip = (uint32_t)entry_point;
    frame->eflags = 0x202;
    
    uint32_t user_esp = (USER_STACK_TOP - 16) & ~0xF;
    frame->useresp = user_esp;
    frame->esp = (uint32_t)frame;
    frame->ebp = user_esp;
    
    frame->eax = frame->ebx = frame->ecx = frame->edx = 0;
    frame->esi = frame->edi = 0;
    
    main_thread->trap_frame = frame;
    proc->main_thread = main_thread;
    proc->thread_list = main_thread;

    scheduler_post(main_thread);
    
    LOG_P("SCHED: Process PID=%u '%s' spawned\n", proc->pid, filename);
    
    return proc->pid;
}

int32_t process_fork(void)
{
    process_t* parent = get_current_proc();
    thread_t* parent_thread = get_current_thread();
    
    if (!parent || !parent_thread || !parent_thread->trap_frame) {
        return -1;
    }

    process_t* child = (process_t*)malloc(sizeof(process_t));
    if (!child) {
        return -2;
    }

    child->pid = next_pid++;
    strncpy(child->name, parent->name, sizeof(child->name));
    child->priority = parent->priority;
    child->thread_list = NULL;
    child->main_thread = NULL;
    
    child->page_dir = vmm_clone_pagedir();
    if (!child->page_dir) {
        free(child);
        next_pid--;
        return -3;
    }

    thread_t* child_thread = (thread_t*)malloc(sizeof(thread_t));
    if (!child_thread) {
        free(child);
        next_pid--;
        return -4;
    }

    void* kstack = malloc(KERNEL_STACK_SIZE);
    if (!kstack) {
        free(child_thread);
        free(child);
        next_pid--;
        return -5;
    }

    child_thread->tid = next_tid++;
    child_thread->state = STATE_READY;
    child_thread->priority = parent_thread->priority;
    child_thread->time_slice = TIME_SLICE_DEFAULT;
    child_thread->kstack = kstack;
    child_thread->parent_process = child;
    child_thread->next = NULL;
    child_thread->proc_next = NULL;
    child_thread->in_queue = false;
    child_thread->entry_point = parent_thread->entry_point;
    child_thread->entry_arg = parent_thread->entry_arg;

    // Copy parent's trap frame to child's kernel stack
    uint8_t* stack_top = (uint8_t*)kstack + KERNEL_STACK_SIZE;
    interrupt_context_t* child_frame = 
        (interrupt_context_t*)(stack_top - sizeof(interrupt_context_t));
    
    memcpy(child_frame, parent_thread->trap_frame, sizeof(interrupt_context_t));
    child_frame->eax = 0;  // Child returns 0
    
    child_thread->trap_frame = child_frame;
    child->main_thread = child_thread;
    child->thread_list = child_thread;

    cli();
    child->next = process_list_head;
    process_list_head = child;
    sti();

    scheduler_post(child_thread);
    
    LOG_DEBUG("SCHED: Fork - parent PID=%u, child PID=%u\n",
              parent->pid, child->pid);
    
    return child->pid;
}

process_t* process_find_by_pid(uint32_t pid)
{
    cli();
    process_t* proc = process_list_head;
    while (proc) {
        if (proc->pid == pid) {
            sti();
            return proc;
        }
        proc = proc->next;
    }
    sti();
    return NULL;
}

void process_exit(process_t* process, int32_t status)
{
    if (!process) {
        return;
    }

    LOG_DEBUG("SCHED: Process exit - PID=%u, status=%d\n", 
              process->pid, status);

    cli();
    thread_t* thread = process->thread_list;
    while (thread) {
        thread->state = STATE_TERMINATED;
        remove_from_queue(thread);
        thread = thread->proc_next;
    }
    sti();
}

thread_t* _get_main_thread(process_t* process)
{
    if (!process) {
        return NULL;
    }
    
    if (process->main_thread) {
        return process->main_thread;
    }
    
    if (!process->thread_list) {
        thread_t* main = thread_create(process, thread_trampoline, NULL);
        process->main_thread = main;
    }
    
    return process->main_thread;
}


// THREAD MANAGEMENT


thread_t* thread_create(process_t* parent_process, void* entry, void* arg)
{
    if (!parent_process || !entry) {
        return NULL;
    }

    thread_t* thread = (thread_t*)malloc(sizeof(thread_t));
    if (!thread) {
        return NULL;
    }

    void* kstack = malloc(KERNEL_STACK_SIZE);
    if (!kstack) {
        free(thread);
        return NULL;
    }

    thread->tid = next_tid++;
    thread->state = STATE_READY;
    thread->priority = parent_process->priority;
    thread->time_slice = TIME_SLICE_DEFAULT;
    thread->kstack = kstack;
    thread->parent_process = parent_process;
    thread->next = NULL;
    thread->proc_next = NULL;
    thread->in_queue = false;
    thread->entry_point = (void (*)(void*))entry;
    thread->entry_arg = arg;
    
    thread->trap_frame = setup_kernel_trap_frame(kstack, KERNEL_STACK_SIZE, entry, arg);

    // Add to process thread list
    cli();
    thread->proc_next = parent_process->thread_list;
    parent_process->thread_list = thread;
    sti();

    LOG_DEBUG("SCHED: Thread TID=%u created\n", thread->tid);

    return thread;
}

int32_t thread_destroy(thread_t* thread)
{
    if (!thread || thread == current_thread) {
        return -1;
    }

    LOG_DEBUG("SCHED: Destroying thread TID=%u\n", thread->tid);

    cli();
    remove_from_queue(thread);

    if (thread->parent_process) {
        thread_t** list = &thread->parent_process->thread_list;
        while (*list && *list != thread) {
            list = &(*list)->proc_next;
        }
        if (*list) {
            *list = thread->proc_next;
        }
    }

    if (thread->kstack) {
        free(thread->kstack);
    }

    free(thread);
    sti();
    return 0;
}


// SCHEDULER QUEUE MANAGEMENT


static void enqueue_thread(thread_t* thread)
{
    if (!thread || thread->in_queue) {
        return;
    }

    thread->next = NULL;
    thread->in_queue = true;

    if (!ready_queue_head) {
        ready_queue_head = thread;
        ready_queue_tail = thread;
    } else {
        ready_queue_tail->next = thread;
        ready_queue_tail = thread;
    }
    
    LOG_DEBUG("SCHED: Thread TID=%u enqueued\n", thread->tid);
}

static thread_t* dequeue_thread(void)
{
    if (!ready_queue_head) {
        return NULL;
    }

    thread_t* thread = ready_queue_head;
    ready_queue_head = thread->next;

    if (!ready_queue_head) {
        ready_queue_tail = NULL;
    }

    thread->next = NULL;
    thread->in_queue = false;
    
    LOG_DEBUG("SCHED: Thread TID=%u dequeued\n", thread->tid);
    
    return thread;
}

static void remove_from_queue(thread_t* thread)
{
    if (!thread || !thread->in_queue) {
        return;
    }
    
    if (!ready_queue_head) {
        thread->in_queue = false;
        return;
    }

    if (ready_queue_head == thread) {
        ready_queue_head = thread->next;
        if (!ready_queue_head) {
            ready_queue_tail = NULL;
        }
        thread->next = NULL;
        thread->in_queue = false;
        return;
    }

    thread_t* prev = ready_queue_head;
    while (prev->next && prev->next != thread) {
        prev = prev->next;
    }

    if (prev->next == thread) {
        prev->next = thread->next;
        if (ready_queue_tail == thread) {
            ready_queue_tail = prev;
        }
        thread->next = NULL;
        thread->in_queue = false;
    } else {
        thread->in_queue = false;
    }
}


// SCHEDULER
void scheduler_init(void)
{
    if (scheduler_initialized) {
        return;
    }

    ready_queue_head = NULL;
    ready_queue_tail = NULL;

    init_process.pid = INIT_PROCESS_PID;
    strncpy(init_process.name, "init", sizeof(init_process.name));
    init_process.priority = 0;
    init_process.page_dir = vmm_get_kerneldir();
    init_process.thread_list = &init_thread;
    init_process.main_thread = &init_thread;
    init_process.next = NULL;

    init_thread.tid = INIT_THREAD_TID;
    init_thread.state = STATE_RUNNING;
    init_thread.priority = 0;
    init_thread.time_slice = TIME_SLICE_DEFAULT;
    init_thread.kstack = NULL;
    init_thread.trap_frame = &init_trap_frame;
    memset(&init_trap_frame, 0, sizeof(interrupt_context_t));
    init_thread.parent_process = &init_process;
    init_thread.next = NULL;
    init_thread.proc_next = NULL;
    init_thread.in_queue = false;
    init_thread.entry_point = NULL;
    init_thread.entry_arg = NULL;

    current_thread = &init_thread;
    process_list_head = &init_process;
    scheduler_initialized = true;
    
    LOG_P("SCHED: Scheduler initialized\n");
}

void scheduler_tick(interrupt_context_t* context)
{
    if (!scheduler_initialized || !context) {
        return;
    }

    // Initialize init thread context on first tick
    static bool first_tick = true;
    if (first_tick) {
        first_tick = false;
        memcpy(&init_trap_frame, context, sizeof(interrupt_context_t));
    }

    // Handle terminated thread immediately
    if (current_thread && current_thread->state == STATE_TERMINATED) {
        thread_t* terminated = current_thread;
        thread_t* next_thread = dequeue_thread();
        
        if (!next_thread) {
            // No threads available - switch to init
            if (&init_thread != terminated) {
                current_thread = &init_thread;
                init_thread.state = STATE_RUNNING;
                init_thread.time_slice = TIME_SLICE_DEFAULT;
                memcpy(context, &init_trap_frame, sizeof(interrupt_context_t));
                
                // Destroy the terminated thread (not init)
                if (terminated != &init_thread) {
                    thread_destroy(terminated);
                }
            }
            return;
        }
        
        if (next_thread->trap_frame) {
            scheduler_switch(next_thread);
            memcpy(context, next_thread->trap_frame, sizeof(interrupt_context_t));
            
            // Destroy the terminated thread after switching away
            if (terminated != &init_thread) {
                thread_destroy(terminated);
            }
        }
        return;
    }

    // Decrement time slice
    if (current_thread && current_thread->time_slice > 0) {
        current_thread->time_slice--;
    }

    // Decide if switch is needed
    bool should_switch = false;
    
    if (!current_thread) {
        should_switch = true;
    } else if (current_thread->state != STATE_RUNNING) {
        should_switch = true;
    } else if (current_thread->time_slice == 0 && ready_queue_head) {
        should_switch = true;
    }

    if (!should_switch) {
        return;
    }

    // Save current thread context
    if (current_thread && current_thread->trap_frame) {
        memcpy(current_thread->trap_frame, context, sizeof(interrupt_context_t));
    }

    // Save current thread state
    if (current_thread && current_thread->state == STATE_RUNNING) {
        current_thread->state = STATE_READY;
        current_thread->time_slice = TIME_SLICE_DEFAULT;
        enqueue_thread(current_thread);
    }

    // Get next thread
    thread_t* next_thread = dequeue_thread();
    
    if (!next_thread) {
        if (current_thread && current_thread->state == STATE_READY) {
            current_thread->state = STATE_RUNNING;
        }
        return;
    }

    if (!next_thread->trap_frame) {
        LOG_ERROR("SCHED: Next thread has no trap frame\n");
        enqueue_thread(next_thread);
        if (current_thread && current_thread->state == STATE_READY) {
            current_thread->state = STATE_RUNNING;
        }
        return;
    }

    // Skip and destroy terminated threads in queue
    while (next_thread && next_thread->state == STATE_TERMINATED) {
        thread_t* to_destroy = next_thread;
        next_thread = dequeue_thread();
        
        // Destroy the terminated thread
        if (to_destroy != &init_thread) {
            thread_destroy(to_destroy);
        }
    }
    
    if (!next_thread) {
        if (current_thread && current_thread->state == STATE_READY) {
            current_thread->state = STATE_RUNNING;
        }
        return;
    }

    // Perform switch
    scheduler_switch(next_thread);
    memcpy(context, next_thread->trap_frame, sizeof(interrupt_context_t));
}

void scheduler_switch(thread_t* next_thread)
{
    if (!next_thread || !next_thread->trap_frame) {
        return;
    }

    thread_t* old_thread = current_thread;
    
    current_thread = next_thread;
    next_thread->state = STATE_RUNNING;
    next_thread->time_slice = TIME_SLICE_DEFAULT;

    // Switch page directory if needed
    if (old_thread && old_thread->parent_process && 
        next_thread->parent_process &&
        old_thread->parent_process->page_dir != next_thread->parent_process->page_dir) {
        
        pagedir_t* new_dir = next_thread->parent_process->page_dir;
        pagedir_t* kernel_dir = vmm_get_kerneldir();
        
        // Ensure kernel mappings are present
        if (kernel_dir) {
            for (uint32_t i = 768; i < 1024; i++) {
                if (new_dir->table[i] == 0) {
                    new_dir->table[i] = kernel_dir->table[i];
                }
            }
        }
        
        vmm_switch_pagedir(new_dir);
    }

    // Update TSS for kernel stack
    if (next_thread->kstack) {
        uint32_t esp0 = ((uint32_t)next_thread->kstack + KERNEL_STACK_SIZE) & ~0xF;
        tss_update_esp0(esp0);
    }
}

void scheduler_post(thread_t* thread)
{
    if (!thread) {
        return;
    }

    cli();
    thread->state = STATE_READY;
    thread->time_slice = TIME_SLICE_DEFAULT;
    enqueue_thread(thread);
    sti();
    
    LOG_DEBUG("SCHED: Thread TID=%u posted\n", thread->tid);
}

process_t* get_current_proc(void)
{
    return current_thread ? current_thread->parent_process : NULL;
}

thread_t* get_current_thread(void)
{
    return current_thread;
}