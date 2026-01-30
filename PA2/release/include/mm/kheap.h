#ifndef _KHEAP_H
#define _KHEAP_H

//*****************************************************************************
//*
//*  @file		[kheap.h]
//*  @author    
//*  @brief		Kernel Heap Management Header
//*  @version	
//*
//****************************************************************************/
//-----------------------------------------------------------------------------
// 		REQUIRED HEADERS
//-----------------------------------------------------------------------------

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

//-----------------------------------------------------------------------------
// INTERFACE DEFINES/TYPES
//-----------------------------------------------------------------------------

// Minimum block size (32 bytes)
#define KHEAP_MIN_BLOCK_SIZE    32

// Maximum order (determines max block size)
#define KHEAP_MAX_ORDER         20  // Allows blocks up to 32MB

// Magic number for block validation
#define KHEAP_BLOCK_MAGIC       0xDEADBEEF

// Block header flags
#define KHEAP_BLOCK_FREE        0x00
#define KHEAP_BLOCK_ALLOCATED   0x01

//-----------------------------------------------------------------------------
// INTERFACE DATA STRUCTURES
//-----------------------------------------------------------------------------

// Forward declaration for free block header
typedef struct _free_block_hdr free_block_hdr;

// Free block header for buddy system
struct _free_block_hdr {
    free_block_hdr* next;      // Next free block in the free list
    free_block_hdr* prev;      // Previous free block in the free list
    uint32_t order;            // Order of this block (size = min_size * 2^order)
};

// Allocated block header
typedef struct {
    uint32_t magic;            // Magic number for validation
    uint32_t size;             // Size of allocated block (including header)
    uint32_t flags;            // Allocation flags
} alloc_block_hdr;

// Buddy allocator state
typedef struct {
    free_block_hdr** free_lists;  // Array of free lists, one per order
    uint32_t max_order;           // Maximum order supported
    uint32_t min_block_size;      // Minimum block size
    uintptr_t heap_start;         // Start of heap region
    uintptr_t heap_end;           // End of heap region
    uint32_t total_size;          // Total heap size
    uint32_t used_size;           // Currently used size
} buddy_state;

// The heap descriptor structure (predefined - keep as is)
struct __heap_descriptor {
    void*             state;           // ptr to internal state (buddy_state*)
    uintptr_t         start;          // start address of the heap
    uintptr_t         end;            // end address of the heap
    uint32_t          max_size;       // maximum size of the heap
    uint8_t           is_supervisor;  // if the heap is supervisor only
    uint8_t           is_readonly;    // if the heap is read-only
};

typedef struct __heap_descriptor heap_t;

//-----------------------------------------------------------------------------
// KERNEL HEAP INSTANCE & WRAPPERS
//-----------------------------------------------------------------------------

/**
 * @brief Get pointer to the kernel's global heap descriptor
 * @return Pointer to kernel heap descriptor
 */
heap_t* get_kernel_heap(void);

/**
 * @brief Standard malloc wrapper for kernel heap
 * @param size Size in bytes to allocate
 * @return Pointer to allocated memory, or NULL on failure
 */
void* malloc(size_t size);

/**
 * @brief Standard free wrapper for kernel heap
 * @param ptr Pointer to memory to free
 */
void free(void* ptr);

/**
 * @brief Standard realloc wrapper for kernel heap
 * @param ptr Pointer to existing allocation (or NULL)
 * @param size New size in bytes
 * @return Pointer to reallocated memory, or NULL on failure
 */
void* realloc(void* ptr, size_t size);


//-----------------------------------------------------------------------------
// INTERFACE FUNCTION PROTOTYPES
//-----------------------------------------------------------------------------

// Initialize the kernel heap
void kheap_init(heap_t* heap, void* start, size_t size, ...);

// Allocate memory from the heap
void* kmalloc(heap_t* heap, size_t size);

// Free memory back to the heap
void kfree(heap_t* heap, void* ptr);

// Reallocate memory
void* krealloc(heap_t* heap, void* ptr, size_t new_size);

// Print heap statistics (optional/debugging)
void kheap_stats(heap_t* heap);

//*****************************************************************************
//**
//** 	END _[filename]
//**
//*****************************************************************************

#endif // !_KHEAP_H