#ifndef _VMM_H
#define _VMM_H
//*****************************************************************************
//*
//*  @file		vmm.h
//*  @author    
//*  @brief	    Defines the interface for the virtual memory manager (VMM).
//*  @version	
//*
//****************************************************************************/
//-----------------------------------------------------------------------------
// 		REQUIRED HEADERS
//-----------------------------------------------------------------------------

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <interrupts.h>
#include <mm/pde.h>
#include <mm/pte.h>

//-----------------------------------------------------------------------------
// INTERFACE DEFINES/TYPES
//-----------------------------------------------------------------------------

#define VMM_PAGE_SIZE           4096    // 4KB page size
#define VMM_PAGES_PER_TABLE     1024    // 1024 entries per page table
#define VMM_PAGES_PER_DIR       1024    // 1024 entries per page directory

// Physmap constants
#define PHYSMAP_BASE            0xC0000000  // 3GB mark
#define PHYSMAP_SIZE            0x40000000  // 1GB


// Page alignment macros
#define PAGE_ALIGN(addr)        ((uintptr_t)(addr) & ~(VMM_PAGE_SIZE - 1))
#define PAGE_ALIGN_UP(addr)     (((uintptr_t)(addr) + VMM_PAGE_SIZE - 1) & ~(VMM_PAGE_SIZE - 1))

// Extract indices from virtual address
#define DIR_INDEX(vaddr)        (((uintptr_t)(vaddr) >> 22) & 0x3FF)
#define TABLE_INDEX(vaddr)      (((uintptr_t)(vaddr) >> 12) & 0x3FF)
#define PAGE_OFFSET(vaddr)      ((uintptr_t)(vaddr) & 0xFFF)

// Aliases for test compatibility
#define VMM_DIR_INDEX(vaddr)    DIR_INDEX(vaddr)
#define VMM_TABLE_INDEX(vaddr)  TABLE_INDEX(vaddr)

//-----------------------------------------------------------------------------
// INTERFACE DATA STRUCTURES
//-----------------------------------------------------------------------------

// Represents a single page table in memory
typedef struct {

    //! array of page table entries
    pte_t table[VMM_PAGES_PER_TABLE];

} pagetable_t;

//! represents a page directory
typedef struct {

    //! array of page directory entries
    pde_t table[VMM_PAGES_PER_DIR];

} pagedir_t;

// Interrupt context structure (from interrupts.h)
typedef struct interrupt_context interrupt_context_t;

//-----------------------------------------------------------------------------
// INTERFACE FUNCTION PROTOTYPES
//-----------------------------------------------------------------------------

// Initialize the Virtual Memory Manager
void vmm_init(void);

// Get kernel and current page directories
pagedir_t* vmm_get_kerneldir(void);
pagedir_t* vmm_get_current_pagedir(void);

// Address space management
pagedir_t* vmm_create_address_space(void);
bool vmm_switch_pagedir(pagedir_t* new_pagedir);

// Page table operations
void vmm_create_pt(pagedir_t* pdir, void* virtual, uint32_t flags);

// Page mapping operations
void vmm_map_page(pagedir_t* pdir, void* virtual, void* physical, uint32_t flags);
void* vmm_get_phys_frame(pagedir_t* pdir, void* virtual);

// Page allocation and deallocation
int32_t vmm_page_alloc(pte_t* pte, uint32_t flags);
void vmm_page_free(pte_t* pte);

// Region allocation and deallocation
bool vmm_alloc_region(pagedir_t* pdir, void* virtual, size_t size, uint32_t flags);
bool vmm_free_region(pagedir_t* pdir, void* virtual, size_t size);

// Cloning operations for process creation
pagetable_t* vmm_clone_pagetable(pagetable_t* src);
pagedir_t* vmm_clone_pagedir(void);

// Page fault handler
void _vmm_page_fault_handler(interrupt_context_t* ctx);

//*****************************************************************************
//**
//** END vmm.h
//** 
//*****************************************************************************

#endif // _VMM_H