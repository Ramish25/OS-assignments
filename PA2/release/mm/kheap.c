// mm/kheap.c - Kernel Heap Implementation using Buddy Allocator

#include "mm/kheap.h"
#include "mm/vmm.h"
#include "mem.h"
#include "log.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdbool.h>

// Helper macros
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define IS_POWER_OF_TWO(x) ((x) && !((x) & ((x) - 1)))
#define ALIGN_UP(x, align) (((x) + (align) - 1) & ~((align) - 1))

// Calculate order from size
static uint32_t size_to_order(buddy_state* state, size_t size) {
    size_t block_size = state->min_block_size;
    uint32_t order = 0;
    
    while (block_size < size && order < state->max_order) {
        block_size <<= 1;
        order++;
    }
    
    return order;
}

// Calculate size from order
static size_t order_to_size(buddy_state* state, uint32_t order) {
    return state->min_block_size << order;
}

// Get buddy address
static free_block_hdr* get_buddy(buddy_state* state, free_block_hdr* block, uint32_t order) {
    uintptr_t block_addr = (uintptr_t)block;
    uintptr_t offset = block_addr - state->heap_start;
    size_t block_size = order_to_size(state, order);
    
    // XOR with block size to get buddy offset
    uintptr_t buddy_offset = offset ^ block_size;
    uintptr_t buddy_addr = state->heap_start + buddy_offset;
    
    // Check if buddy is within heap bounds
    if (buddy_addr >= state->heap_end) {
        return NULL;
    }
    
    return (free_block_hdr*)buddy_addr;
}

// Add block to free list
static void add_to_free_list(buddy_state* state, free_block_hdr* block, uint32_t order) {
    block->order = order;
    block->next = state->free_lists[order];
    block->prev = NULL;
    
    if (state->free_lists[order]) {
        state->free_lists[order]->prev = block;
    }
    
    state->free_lists[order] = block;
}

// Remove block from free list
static void remove_from_free_list(buddy_state* state, free_block_hdr* block, uint32_t order) {
    if (block->prev) {
        block->prev->next = block->next;
    } else {
        state->free_lists[order] = block->next;
    }
    
    if (block->next) {
        block->next->prev = block->prev;
    }
    
    block->next = NULL;
    block->prev = NULL;
}

// Check if block is free
static bool is_block_free(buddy_state* state, free_block_hdr* block, uint32_t order) {
    free_block_hdr* current = state->free_lists[order];
    
    while (current) {
        if (current == block) {
            return true;
        }
        current = current->next;
    }
    
    return false;
}

// Split a block
static free_block_hdr* split_block(buddy_state* state, free_block_hdr* block, uint32_t order, uint32_t target_order) {
    while (order > target_order) {
        order--;
        size_t half_size = order_to_size(state, order);
        
        // Calculate buddy (second half)
        free_block_hdr* buddy = (free_block_hdr*)((uintptr_t)block + half_size);
        
        // Add buddy to free list
        add_to_free_list(state, buddy, order);
    }
    
    return block;
}

// Initialize the kernel heap
void kheap_init(heap_t* heap, void* start, size_t size, ...) {
    if (!heap || !start || size == 0) {
        LOG_ERROR("kheap_init: Invalid parameters\n");
        return;
    }
    
    // Align start address and size
    uintptr_t aligned_start = ALIGN_UP((uintptr_t)start, KHEAP_MIN_BLOCK_SIZE);
    uintptr_t end = (uintptr_t)start + size;
    size_t aligned_size = end - aligned_start;
    
    // Ensure size is power of two friendly
    size_t heap_size = aligned_size & ~(KHEAP_MIN_BLOCK_SIZE - 1);
    
    // Initialize heap descriptor
    heap->start = aligned_start;
    heap->end = aligned_start + heap_size;
    heap->max_size = heap_size;
    heap->is_supervisor = 1;  // Kernel heap is supervisor only
    heap->is_readonly = 0;
    
    // Allocate buddy state (place at beginning of heap)
    buddy_state* state = (buddy_state*)aligned_start;
    heap->state = state;
    
    // Calculate maximum order based on heap size
    uint32_t max_order = 0;
    size_t max_block_size = KHEAP_MIN_BLOCK_SIZE;
    while (max_block_size < heap_size && max_order < KHEAP_MAX_ORDER) {
        max_block_size <<= 1;
        max_order++;
    }
    
    // Initialize buddy state
    state->min_block_size = KHEAP_MIN_BLOCK_SIZE;
    state->max_order = max_order;
    state->heap_start = aligned_start;
    state->heap_end = heap->end;
    state->total_size = heap_size;
    state->used_size = 0;
    
    // Allocate free lists array after buddy state
    size_t state_size = sizeof(buddy_state);
    size_t free_lists_size = sizeof(free_block_hdr*) * (max_order + 1);
    state->free_lists = (free_block_hdr**)((uintptr_t)state + ALIGN_UP(state_size, sizeof(void*)));
    
    // Clear free lists
    memset(state->free_lists, 0, free_lists_size);
    
    // Calculate actual heap start (after metadata)
    uintptr_t heap_data_start = (uintptr_t)state->free_lists + ALIGN_UP(free_lists_size, KHEAP_MIN_BLOCK_SIZE);
    heap_data_start = ALIGN_UP(heap_data_start, KHEAP_MIN_BLOCK_SIZE);
    
    // Adjust heap boundaries
    state->heap_start = heap_data_start;
    size_t available_size = state->heap_end - state->heap_start;
    
    // Find the largest power-of-two block that fits
    uint32_t initial_order = 0;
    size_t block_size = KHEAP_MIN_BLOCK_SIZE;
    while (block_size <= available_size && initial_order < max_order) {
        if (block_size * 2 > available_size) {
            break;
        }
        block_size <<= 1;
        initial_order++;
    }
    
    // Map the heap region using VMM (only if VMM is initialized)
    pagedir_t* pdir = vmm_get_current_pagedir();
    if (pdir) {
        uint32_t flags = PTE_PRESENT | PTE_WRITABLE;
        if (!vmm_alloc_region(pdir, (void*)heap->start, heap_size, flags)) {
            LOG_ERROR("kheap_init: Failed to map heap region\n");
            return;
        }
    }
    
    // Add initial free block
    free_block_hdr* initial_block = (free_block_hdr*)state->heap_start;
    add_to_free_list(state, initial_block, initial_order);
    
    LOG_DEBUG("kheap_init: Heap initialized at 0x%p-0x%p, size=%u, max_order=%u\n",
              (void*)heap->start, (void*)heap->end, heap_size, max_order);
}

// Allocate memory from the heap
void* kmalloc(heap_t* heap, size_t size) {
    if (!heap || !heap->state || size == 0) {
        return NULL;
    }
    
    buddy_state* state = (buddy_state*)heap->state;
    
    // Add space for header
    size_t total_size = size + sizeof(alloc_block_hdr);
    
    // Find required order
    uint32_t order = size_to_order(state, total_size);
    if (order > state->max_order) {
        LOG_ERROR("kmalloc: Requested size %u too large (max order %u)\n", size, state->max_order);
        return NULL;
    }
    
    // Find a free block
    free_block_hdr* block = NULL;
    uint32_t current_order = order;
    
    while (current_order <= state->max_order) {
        if (state->free_lists[current_order]) {
            block = state->free_lists[current_order];
            remove_from_free_list(state, block, current_order);
            break;
        }
        current_order++;
    }
    
    if (!block) {
        LOG_ERROR("kmalloc: Out of memory (size=%u)\n", size);
        return NULL;
    }
    
    // Split block if necessary
    if (current_order > order) {
        block = split_block(state, block, current_order, order);
    }
    
    // Set up allocation header
    alloc_block_hdr* hdr = (alloc_block_hdr*)block;
    hdr->magic = KHEAP_BLOCK_MAGIC;
    hdr->size = order_to_size(state, order);
    hdr->flags = KHEAP_BLOCK_ALLOCATED;
    
    // Update statistics
    state->used_size += hdr->size;
    
    // Return user pointer (after header)
    return (void*)((uintptr_t)hdr + sizeof(alloc_block_hdr));
}

// Free memory back to the heap
void kfree(heap_t* heap, void* ptr) {
    if (!heap || !heap->state || !ptr) {
        return;
    }
    
    buddy_state* state = (buddy_state*)heap->state;
    
    // Get allocation header
    alloc_block_hdr* hdr = (alloc_block_hdr*)((uintptr_t)ptr - sizeof(alloc_block_hdr));
    
    // Validate header
    if (hdr->magic != KHEAP_BLOCK_MAGIC) {
        LOG_ERROR("kfree: Invalid magic number (ptr=0x%p)\n", ptr);
        return;
    }
    
    if (!(hdr->flags & KHEAP_BLOCK_ALLOCATED)) {
        LOG_ERROR("kfree: Double free detected (ptr=0x%p)\n", ptr);
        return;
    }
    
    // Calculate order from size
    uint32_t order = size_to_order(state, hdr->size);
    
    // Update statistics
    state->used_size -= hdr->size;
    
    // Clear header to detect double frees
    hdr->magic = 0;
    hdr->flags = KHEAP_BLOCK_FREE;
    
    // Cast to free block
    free_block_hdr* block = (free_block_hdr*)hdr;
    
    // Coalesce with buddies iteratively
    uint32_t final_order = order;
    while (final_order < state->max_order) {
        free_block_hdr* buddy = get_buddy(state, block, final_order);
        
        // Check if buddy exists and is free at this order
        if (!buddy || !is_block_free(state, buddy, final_order)) {
            break;
        }
        
        // Remove buddy from its free list
        remove_from_free_list(state, buddy, final_order);
        
        // Merge blocks: use the lower address as the merged block
        if ((uintptr_t)buddy < (uintptr_t)block) {
            block = buddy;
        }
        
        // Increase order for the merged block
        final_order++;
    }
    
    // Add the final coalesced block to the appropriate free list
    add_to_free_list(state, block, final_order);
}

// Reallocate memory
void* krealloc(heap_t* heap, void* ptr, size_t new_size) {
    if (!heap || !heap->state) {
        return NULL;
    }
    
    // If ptr is NULL, behave like kmalloc
    if (!ptr) {
        return kmalloc(heap, new_size);
    }
    
    // If new_size is 0, behave like kfree
    if (new_size == 0) {
        kfree(heap, ptr);
        return NULL;
    }
    
    // Get current allocation header
    alloc_block_hdr* hdr = (alloc_block_hdr*)((uintptr_t)ptr - sizeof(alloc_block_hdr));
    
    // Validate header
    if (hdr->magic != KHEAP_BLOCK_MAGIC) {
        LOG_ERROR("krealloc: Invalid magic number (ptr=0x%p)\n", ptr);
        return NULL;
    }
    
    // Check if current block can accommodate new size
    size_t current_usable = hdr->size - sizeof(alloc_block_hdr);
    if (new_size <= current_usable) {
        return ptr;  // Current block is sufficient
    }
    
    // Need to allocate new block
    void* new_ptr = kmalloc(heap, new_size);
    if (!new_ptr) {
        return NULL;
    }
    
    // Copy old data
    size_t copy_size = MIN(current_usable, new_size);
    memcpy(new_ptr, ptr, copy_size);
    
    // Free old block
    kfree(heap, ptr);
    
    return new_ptr;
}

// Print heap statistics 
void kheap_stats(heap_t* heap) {
    if (!heap || !heap->state) {
        LOG_DEBUG("kheap_stats: Invalid heap\n");
        return;
    }
    
    buddy_state* state = (buddy_state*)heap->state;
    
    LOG_DEBUG("=== Kernel Heap Statistics ===\n");
    LOG_DEBUG("Heap range: 0x%p - 0x%p\n", (void*)heap->start, (void*)heap->end);
    LOG_DEBUG("Total size: %u bytes\n", state->total_size);
    LOG_DEBUG("Used size: %u bytes\n", state->used_size);
    LOG_DEBUG("Free size: %u bytes\n", state->total_size - state->used_size);
    LOG_DEBUG("Min block size: %u bytes\n", state->min_block_size);
    LOG_DEBUG("Max order: %u\n", state->max_order);
    
    LOG_DEBUG("\nFree blocks by order:\n");
    for (uint32_t order = 0; order <= state->max_order; order++) {
        uint32_t count = 0;
        free_block_hdr* block = state->free_lists[order];
        
        while (block) {
            count++;
            block = block->next;
        }
        
        if (count > 0) {
            size_t block_size = order_to_size(state, order);
            LOG_DEBUG("  Order %2u (size %8u): %u blocks\n", order, block_size, count);
        }
    }
    
    LOG_DEBUG("==============================\n");
}

// KERNEL GLOBAL HEAP & LIBC-STYLE WRAPPERS

/**
  Global kernel heap descriptor.
  Initialized by calling kheap_init(get_kernel_heap(), ...) from kmain.
 */
static heap_t kernel_heap = {0};

/**
  @brief Get pointer to the kernel's global heap
  @return Pointer to kernel heap descriptor 
 */
heap_t* get_kernel_heap(void) {
    return &kernel_heap;
}

/**
  @brief Standard malloc wrapper - allocates from kernel heap
  @param size Number of bytes to allocate
  @return Pointer to allocated memory, or NULL on failure
 */
void* malloc(size_t size) {
    return kmalloc(get_kernel_heap(), size);
}

/**
  @brief Standard free wrapper - frees memory to kernel heap
  @param ptr Pointer to memory to free (NULL is safe) 
 */
void free(void* ptr) {
    if (!ptr) {
        return;  // free(NULL) is a no-op
    }
    kfree(get_kernel_heap(), ptr);
}

/**
 @brief Standard realloc wrapper - resizes allocation in kernel heap
 @param ptr Pointer to existing allocation (or NULL for new allocation)
 @param size New size in bytes (0 to free)
 @return Pointer to reallocated memory, or NULL on failure
 */
void* realloc(void* ptr, size_t size) {
    return krealloc(get_kernel_heap(), ptr, size);
}