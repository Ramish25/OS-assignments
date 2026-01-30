#include "mm/vmm.h"
#include "mm/kmm.h"
#include "mem.h"
#include "mm/pte.h"
#include "mm/pde.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <log.h>
#include <stdbool.h>

#define PAGE_FRAME_MASK 0xFFFFF000u

static pagedir_t* g_kernel_pagedir = NULL;
static pagedir_t* g_current_pagedir = NULL;

/* CPU helpers */
static inline uint32_t read_cr3(void) {
    uint32_t v;
    asm volatile("mov %%cr3, %0" : "=r"(v));
    return v;
}

static inline void write_cr3(uint32_t v) {
    asm volatile("mov %0, %%cr3" :: "r"(v) : "memory");
}

static inline void invlpg(void* addr) {
    asm volatile("invlpg (%0)" :: "r"(addr) : "memory");
}

/* Get kernel/current page directories */
pagedir_t* vmm_get_kerneldir(void) { 
    return g_kernel_pagedir; 
}

pagedir_t* vmm_get_current_pagedir(void) {
    return g_current_pagedir;
}

/* Create a new address space */
pagedir_t* vmm_create_address_space(void) {
    void* pd_phys = kmm_frame_alloc();
    if (!pd_phys) return NULL;
    
    pagedir_t* pd = (pagedir_t*)PHYS_TO_VIRT(pd_phys);
    memset(pd, 0, sizeof(pagedir_t));
    
    return pd;
}

/* Switch to a different page directory */
bool vmm_switch_pagedir(pagedir_t* new_pd) {
    if (!new_pd) return false;
    
    uint32_t pd_phys = (uint32_t)VIRT_TO_PHYS(new_pd);
    write_cr3(pd_phys);
    g_current_pagedir = new_pd;
    
    return true;
}

/* Create a page table for virtual address */
void vmm_create_pt(pagedir_t* pdir, void* virtual, uint32_t flags) {
    if (!pdir || !virtual) return;
    
    uint32_t dindex = DIR_INDEX(virtual);
    
    if (pdir->table[dindex] & PDE_PRESENT) return;
    
    void* pt_phys = kmm_frame_alloc();
    if (!pt_phys) {
        LOG_ERROR("VMM: Failed to allocate page table\n");
        return;
    }
    
    pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
    memset(pt, 0, sizeof(pagetable_t));
    
    uint32_t pde_flags = (flags & (PDE_USER | PDE_WRITABLE)) | PDE_PRESENT;
    pdir->table[dindex] = ((uint32_t)(uintptr_t)pt_phys & PAGE_FRAME_MASK) | pde_flags;
}

/* Map a virtual page to a physical frame */
void vmm_map_page(pagedir_t* pdir, void* virtual, void* physical, uint32_t flags) {
    if (!pdir || !virtual || !physical) return;
    
    uint32_t dindex = DIR_INDEX(virtual);
    uint32_t tindex = TABLE_INDEX(virtual);
    
    if (!(pdir->table[dindex] & PDE_PRESENT)) {
        vmm_create_pt(pdir, virtual, flags);
        if (!(pdir->table[dindex] & PDE_PRESENT)) return;
    }
    
    uint32_t pt_phys = pdir->table[dindex] & PAGE_FRAME_MASK;
    pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
    
    uint32_t phys = (uint32_t)(uintptr_t)physical & PAGE_FRAME_MASK;
    pt->table[tindex] = phys | (flags & 0xFFF) | PTE_PRESENT;
    
    if (pdir == g_current_pagedir) {
        invlpg(virtual);
    }
}

/* Get physical frame for virtual address */
void* vmm_get_phys_frame(pagedir_t* pdir, void* virtual) {
    if (!pdir || !virtual) return NULL;
    
    uint32_t dindex = DIR_INDEX(virtual);
    uint32_t tindex = TABLE_INDEX(virtual);
    
    pde_t pde = pdir->table[dindex];
    if (!(pde & PDE_PRESENT)) return NULL;
    
    uint32_t pt_phys = pde & PAGE_FRAME_MASK;
    pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
    
    pte_t pte = pt->table[tindex];
    if (!(pte & PTE_PRESENT)) return NULL;
    
    return (void*)(uintptr_t)(pte & PAGE_FRAME_MASK);
}

/* Allocate a physical frame for a PTE */
int32_t vmm_page_alloc(pte_t* pte, uint32_t flags) {
    if (!pte) return -1;
    if ((*pte) & PTE_PRESENT) return 0;
    
    void* phys = kmm_frame_alloc();
    if (!phys) return -1;
    
    void* virt = PHYS_TO_VIRT((uint32_t)(uintptr_t)phys);
    /* sanity check */
    if (virt == NULL) {
        LOG_DEBUG("vmm: PHYS_TO_VIRT returned NULL for phys=0x%08x\n", (uint32_t)(uintptr_t)phys);
        kmm_frame_free(phys);
        return -1;
    }
    memset(virt, 0, VMM_PAGE_SIZE);
    
    *pte = ((uint32_t)(uintptr_t)phys & PAGE_FRAME_MASK) | (flags & 0xFFF) | PTE_PRESENT;
    
    return 0;
}

/* Free a physical frame associated with PTE */
void vmm_page_free(pte_t* pte) {
    if (!pte) return;
    
    pte_t val = *pte;
    if (!(val & PTE_PRESENT)) {
        *pte = 0;
        return;
    }
    
    uint32_t phys = val & PAGE_FRAME_MASK;
    kmm_frame_free((void*)(uintptr_t)phys);
    *pte = 0;
}

/* Allocate a region of virtual memory */
bool vmm_alloc_region(pagedir_t* pdir, void* virtual, size_t size, uint32_t flags) {
    if (!pdir || !virtual || size == 0) return false;
    
    uintptr_t start = (uintptr_t)virtual & ~(VMM_PAGE_SIZE - 1);
    uintptr_t end = ((uintptr_t)virtual + size + VMM_PAGE_SIZE - 1) & ~(VMM_PAGE_SIZE - 1);
    
    for (uintptr_t addr = start; addr < end; addr += VMM_PAGE_SIZE) {
        void* vaddr = (void*)addr;
        uint32_t dindex = DIR_INDEX(vaddr);
        
        if (!(pdir->table[dindex] & PDE_PRESENT)) {
            vmm_create_pt(pdir, vaddr, flags);
            if (!(pdir->table[dindex] & PDE_PRESENT)) {
                vmm_free_region(pdir, virtual, addr - start);
                return false;
            }
        }
        
        uint32_t pt_phys = pdir->table[dindex] & PAGE_FRAME_MASK;
        pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
        uint32_t tindex = TABLE_INDEX(vaddr);
        
        if (vmm_page_alloc(&pt->table[tindex], flags) != 0) {
            vmm_free_region(pdir, virtual, addr - start);
            return false;
        }
    }
    
    return true;
}

/* Free a region of virtual memory */
bool vmm_free_region(pagedir_t* pdir, void* virtual, size_t size) {
    if (!pdir || !virtual || size == 0) return false;
    
    uintptr_t start = (uintptr_t)virtual & ~(VMM_PAGE_SIZE - 1);
    uintptr_t end = ((uintptr_t)virtual + size + VMM_PAGE_SIZE - 1) & ~(VMM_PAGE_SIZE - 1);
    
    for (uintptr_t addr = start; addr < end; addr += VMM_PAGE_SIZE) {
        void* vaddr = (void*)addr;
        uint32_t dindex = DIR_INDEX(vaddr);
        
        pde_t pde = pdir->table[dindex];
        if (!(pde & PDE_PRESENT)) continue;
        
        uint32_t pt_phys = pde & PAGE_FRAME_MASK;
        pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
        uint32_t tindex = TABLE_INDEX(vaddr);
        
        if (pt->table[tindex] & PTE_PRESENT) {
            vmm_page_free(&pt->table[tindex]);
            if (pdir == g_current_pagedir) {
                invlpg(vaddr);
            }
        }
    }
    
    // Clean up empty page tables
    pagedir_t* kernel = g_kernel_pagedir;
    for (uint32_t di = 0; di < VMM_PAGES_PER_DIR; di++) {
        pde_t pde = pdir->table[di];
        if (!(pde & PDE_PRESENT)) continue;
        
        // Don't free kernel page tables
        if (kernel && pdir->table[di] == kernel->table[di]) continue;
        
        uint32_t pt_phys = pde & PAGE_FRAME_MASK;
        pagetable_t* pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
        
        bool empty = true;
        for (uint32_t ti = 0; ti < VMM_PAGES_PER_TABLE; ti++) {
            if (pt->table[ti] & PTE_PRESENT) {
                empty = false;
                break;
            }
        }
        
        if (empty) {
            kmm_frame_free((void*)(uintptr_t)pt_phys);
            pdir->table[di] = 0;
        }
    }
    
    return true;
}

/* Clone a page table */
pagetable_t* vmm_clone_pagetable(pagetable_t* src) {
    if (!src) return NULL;
    
    void* new_pt_phys = kmm_frame_alloc();
    if (!new_pt_phys) return NULL;
    
    pagetable_t* new_pt = (pagetable_t*)PHYS_TO_VIRT(new_pt_phys);
    memset(new_pt, 0, sizeof(pagetable_t));
    
    for (uint32_t i = 0; i < VMM_PAGES_PER_TABLE; i++) {
        pte_t src_pte = src->table[i];
        if (!(src_pte & PTE_PRESENT)) continue;
        
        void* dst_phys = kmm_frame_alloc();
        if (!dst_phys) {
            // Cleanup
            for (uint32_t j = 0; j < i; j++) {
                if (new_pt->table[j] & PTE_PRESENT) {
                    kmm_frame_free((void*)(uintptr_t)(new_pt->table[j] & PAGE_FRAME_MASK));
                }
            }
            kmm_frame_free(new_pt_phys);
            return NULL;
        }
        
        uint32_t src_phys = src_pte & PAGE_FRAME_MASK;
        void* src_virt = PHYS_TO_VIRT(src_phys);
        void* dst_virt = PHYS_TO_VIRT((uint32_t)(uintptr_t)dst_phys);
        
        memcpy(dst_virt, src_virt, VMM_PAGE_SIZE);
        
        uint32_t flags = src_pte & 0xFFF;
        new_pt->table[i] = ((uint32_t)(uintptr_t)dst_phys & PAGE_FRAME_MASK) | flags;
    }
    
    return new_pt;
}

/* Clone current page directory */
pagedir_t* vmm_clone_pagedir(void) {
    pagedir_t* cur = g_current_pagedir;
    if (!cur) return NULL;
    
    pagedir_t* new_pd = vmm_create_address_space();
    if (!new_pd) return NULL;
    
    pagedir_t* kernel = g_kernel_pagedir;
    
    for (uint32_t di = 0; di < VMM_PAGES_PER_DIR; di++) {
        pde_t pde = cur->table[di];
        
        if (!(pde & PDE_PRESENT)) {
            new_pd->table[di] = 0;
            continue;
        }
        
        // Shallow copy kernel mappings
        if (kernel && kernel->table[di] == pde) {
            new_pd->table[di] = pde;
            continue;
        }
        
        // Deep copy user mappings
        uint32_t pt_phys = pde & PAGE_FRAME_MASK;
        pagetable_t* src_pt = (pagetable_t*)PHYS_TO_VIRT(pt_phys);
        pagetable_t* new_pt = vmm_clone_pagetable(src_pt);
        
        if (!new_pt) {
            // Cleanup
            for (uint32_t dj = 0; dj < di; dj++) {
                if (new_pd->table[dj] & PDE_PRESENT) {
                    if (!(kernel && kernel->table[dj] == new_pd->table[dj])) {
                        kmm_frame_free((void*)(uintptr_t)(new_pd->table[dj] & PAGE_FRAME_MASK));
                    }
                }
            }
            kmm_frame_free((void*)VIRT_TO_PHYS(new_pd));
            return NULL;
        }
        
        uint32_t new_pt_phys = (uint32_t)VIRT_TO_PHYS(new_pt);
        uint32_t flags = pde & 0xFFF;
        new_pd->table[di] = (new_pt_phys & PAGE_FRAME_MASK) | flags;
    }
    
    return new_pd;
}

/* Page fault handler */
void _vmm_page_fault_handler(interrupt_context_t* ctx) {
    uint32_t fault_addr;
    asm volatile("mov %%cr2, %0" : "=r"(fault_addr));
    
    uint32_t error = ctx ? ctx->err_code : 0;
    
    LOG_ERROR("Page fault at 0x%08x, error: 0x%08x\n", fault_addr, error);
    for (;;) asm volatile("hlt");
}

/* Initialize VMM - MINIMAL: Just record what bootloader set up */
void vmm_init(void) {
    register_interrupt_handler(14, _vmm_page_fault_handler);
    
    uint32_t cr3 = read_cr3() & PAGE_FRAME_MASK;
    
    // Access via physmap
    g_kernel_pagedir = (pagedir_t*)PHYS_TO_VIRT(cr3);
    g_current_pagedir = g_kernel_pagedir;
    
    LOG_DEBUG("VMM: init using bootloader pagedir phys=0x%08x virt=0x%p\n", 
              cr3, g_kernel_pagedir);
    
    // Dont try to extend physmap or modify anything during init
    // The bootloader already set up everything we need
    
    LOG_DEBUG("VMM: initialization complete\n");
}