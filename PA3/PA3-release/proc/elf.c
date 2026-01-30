#include <proc/elf.h>
#include <fs/vfs.h>
#include <mm/vmm.h>
#include <mm/kheap.h>
#include <mem.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define LOG_MOD_NAME "ELF"
#define LOG_MOD_ENABLE 1
#define DEBUG 1
#include <log.h>

#define PAGE_SIZE 4096u
#define PAGE_ALIGN_DOWN(a)  ((a) & ~(PAGE_SIZE - 1))
#define PAGE_ALIGN_UP(a)    (((a) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))

#define USER_SPACE_START    0x00100000
#define USER_SPACE_END      0xBFFFFFFF

/* Validate ELF header */
bool elf_check_hdr(elf_header_t* hdr)
{
    LOG_DEBUG("ELF: elf_check_hdr(hdr=%p)\n", hdr);
    
    if (!hdr) {
        LOG_ERROR("ELF: NULL header pointer\n");
        return false;
    }

    // Check magic number
    if (hdr->e_ident[0] != 0x7F || hdr->e_ident[1] != 'E' ||
        hdr->e_ident[2] != 'L' || hdr->e_ident[3] != 'F') {
        LOG_ERROR("ELF: Invalid magic number\n");
        return false;
    }

    // Check class, data, version
    if (hdr->e_ident[4] != ELF_CLASS_32 ||
        hdr->e_ident[5] != ELF_DATA_LSB ||
        hdr->e_ident[6] != ELF_VERSION_CURRENT) {
        LOG_ERROR("ELF: Invalid class/data/version\n");
        return false;
    }

    // Check type, machine, version
    if ((hdr->e_type != ELF_TYPE_EXEC && hdr->e_type != ELF_TYPE_DYN) ||
        hdr->e_machine != ELF_MACHINE_X86 ||
        hdr->e_version != ELF_VERSION_CURRENT) {
        LOG_ERROR("ELF: Invalid type/machine/version\n");
        return false;
    }

    // Validate program headers exist
    if (hdr->e_phentsize == 0 || hdr->e_phnum == 0) {
        LOG_ERROR("ELF: No program headers\n");
        return false;
    }

    // Validate entry point in user space
    if (hdr->e_entry != 0) {
        if (hdr->e_entry < USER_SPACE_START || hdr->e_entry >= USER_SPACE_END) {
            LOG_ERROR("ELF: Entry point outside user space\n");
            return false;
        }
    }

    LOG_DEBUG("ELF: Header valid - entry=0x%08x, phnum=%u\n",
              hdr->e_entry, hdr->e_phnum);
    return true;
}

/* Seek to file offset by directly setting f_offset (per TA guidance) */
static int32_t skip_to_offset(file_t* file, uint32_t target_offset)
{
    if (!file) {
        LOG_ERROR("ELF: NULL file pointer in skip\n");
        return -1;
    }

    // Per TA: Just set f_offset directly, no vfs_seek needed
    file->f_offset = target_offset;
    
    return 0;
}

/* Load a single PT_LOAD segment */
int32_t elf_load_seg(file_t* file, pagedir_t* dir, elf_phdr_t* phdr)
{
    if (!file || !dir || !phdr) {
        LOG_ERROR("ELF: NULL parameter in load_seg\n");
        return -1;
    }
    
    // Only load PT_LOAD segments
    if (phdr->p_type != ELF_PT_LOAD) {
        return 0;
    }

    // Validate segment in user space
    if (phdr->p_vaddr < USER_SPACE_START || 
        phdr->p_vaddr >= USER_SPACE_END) {
        LOG_ERROR("ELF: Segment outside user space\n");
        return -1;
    }

    // Validate sizes
    if (phdr->p_memsz < phdr->p_filesz) {
        LOG_ERROR("ELF: memsz < filesz\n");
        return -2;
    }

    // Validate alignment
    if (phdr->p_align > 1) {
        if ((phdr->p_vaddr % phdr->p_align) != (phdr->p_offset % phdr->p_align)) {
            LOG_ERROR("ELF: Alignment mismatch\n");
            return -3;
        }
    }

    // Calculate segment range
    uint32_t seg_vstart = phdr->p_vaddr;
    uint32_t seg_vend   = phdr->p_vaddr + phdr->p_memsz;
    
    if (seg_vend < seg_vstart || seg_vend > USER_SPACE_END) {
        LOG_ERROR("ELF: Segment overflow\n");
        return -4;
    }

    // Calculate page-aligned range
    uint32_t page_start = PAGE_ALIGN_DOWN(seg_vstart);
    uint32_t page_end   = PAGE_ALIGN_UP(seg_vend);

    // Determine page flags
    uint32_t flags = PTE_PRESENT | PTE_USER;
    if (phdr->p_flags & ELF_PF_W) {
        flags |= PTE_WRITABLE;
    }

    // Allocate region
    size_t region_size = page_end - page_start;
    if (!vmm_alloc_region(dir, (void*)page_start, region_size, flags)) {
        LOG_ERROR("ELF: vmm_alloc_region failed\n");
        return -5;
    }

    // Read segment data if present
    if (phdr->p_filesz > 0) {
        if (skip_to_offset(file, phdr->p_offset) != 0) {
            LOG_ERROR("ELF: Failed to seek to segment\n");
            vmm_free_region(dir, (void*)page_start, region_size);
            return -6;
        }
        
        uint32_t remaining = phdr->p_filesz;
        uint32_t vaddr = seg_vstart;

        while (remaining > 0) {
            uint32_t page_va = PAGE_ALIGN_DOWN(vaddr);
            void* phys = vmm_get_phys_frame(dir, (void*)page_va);
            
            if (!phys) {
                LOG_ERROR("ELF: vmm_get_phys_frame failed\n");
                vmm_free_region(dir, (void*)page_start, region_size);
                return -7;
            }
            
            uint32_t offset_in_page = vaddr - page_va;
            uint32_t can_read = PAGE_SIZE - offset_in_page;
            if (can_read > remaining) {
                can_read = remaining;
            }
            
            uint8_t* dest = (uint8_t*)PHYS_TO_VIRT(phys) + offset_in_page;
            int32_t bytes_read = vfs_read(file, dest, can_read);
            
            if (bytes_read != (int32_t)can_read) {
                LOG_ERROR("ELF: vfs_read failed\n");
                vmm_free_region(dir, (void*)page_start, region_size);
                return -8;
            }
            
            remaining -= can_read;
            vaddr += can_read;
        }
    }
    
    LOG_P("ELF: Segment loaded at 0x%08x (size=0x%08x)\n",
          seg_vstart, phdr->p_memsz);
    return 0;
}

/* Main ELF loader - loads executable and returns entry point */
int32_t elf_load(const char* path, pagedir_t* dir, void** entry)
{
    LOG_P("ELF: elf_load(path='%s', dir=%p)\n", path ? path : "(null)", dir);
    
    if (!path || !dir || !entry) {
        LOG_ERROR("ELF: NULL parameter in elf_load\n");
        return -1;
    }

    // Copy path
    char path_copy[256];
    size_t path_len = strlen(path);
    
    if (path_len >= sizeof(path_copy)) {
        LOG_ERROR("ELF: Path too long\n");
        return -2;
    }
    
    strncpy(path_copy, path, sizeof(path_copy) - 1);
    path_copy[sizeof(path_copy) - 1] = '\0';

    // Open file
    file_t* file = vfs_open(path_copy, 0);
    if (!file) {
        LOG_ERROR("ELF: vfs_open failed for '%s'\n", path_copy);
        return -3;
    }

    int32_t result = 0;
    elf_phdr_t* phdrs = NULL;

    // Read and validate ELF header
    elf_header_t header;
    memset(&header, 0, sizeof(header));
    
    int32_t bytes_read = vfs_read(file, &header, sizeof(elf_header_t));
    if (bytes_read != sizeof(elf_header_t)) {
        LOG_ERROR("ELF: Failed to read header\n");
        result = -4;
        goto cleanup;
    }

    if (!elf_check_hdr(&header)) {
        LOG_ERROR("ELF: Header validation failed\n");
        result = -5;
        goto cleanup;
    }

    // Allocate program header table
    uint32_t phdr_table_size = header.e_phentsize * header.e_phnum;
    
    if (phdr_table_size > 0x10000) {
        LOG_ERROR("ELF: Program header table too large\n");
        result = -6;
        goto cleanup;
    }

    phdrs = (elf_phdr_t*)malloc(phdr_table_size);
    if (!phdrs) {
        LOG_ERROR("ELF: malloc failed for program headers\n");
        result = -7;
        goto cleanup;
    }

    // Read program headers
    if (skip_to_offset(file, header.e_phoff) != 0) {
        LOG_ERROR("ELF: Failed to seek to program headers\n");
        result = -8;
        goto cleanup;
    }

    bytes_read = vfs_read(file, phdrs, phdr_table_size);
    if (bytes_read != (int32_t)phdr_table_size) {
        LOG_ERROR("ELF: Failed to read program headers\n");
        result = -9;
        goto cleanup;
    }

    // Validate all PT_LOAD segments
    for (uint16_t i = 0; i < header.e_phnum; i++) {
        elf_phdr_t* ph = (elf_phdr_t*)((uint8_t*)phdrs + (i * header.e_phentsize));
        
        if (ph->p_type != ELF_PT_LOAD) {
            continue;
        }

        if (ph->p_vaddr < USER_SPACE_START || 
            ph->p_vaddr >= USER_SPACE_END ||
            ph->p_vaddr + ph->p_memsz > USER_SPACE_END) {
            LOG_ERROR("ELF: Segment validation failed\n");
            result = -10;
            goto cleanup;
        }

        if (ph->p_vaddr + ph->p_memsz < ph->p_vaddr) {
            LOG_ERROR("ELF: Segment overflow\n");
            result = -11;
            goto cleanup;
        }
    }

    // Load each PT_LOAD segment
    uint32_t segments_loaded = 0;
    
    for (uint16_t i = 0; i < header.e_phnum; i++) {
        elf_phdr_t* ph = (elf_phdr_t*)((uint8_t*)phdrs + (i * header.e_phentsize));
        
        if (ph->p_type != ELF_PT_LOAD) {
            continue;
        }

        int32_t seg_result = elf_load_seg(file, dir, ph);
        if (seg_result != 0) {
            LOG_ERROR("ELF: elf_load_seg failed for segment %u\n", i);
            
            // Cleanup already loaded segments
            for (uint16_t j = 0; j < i; j++) {
                elf_phdr_t* cleanup_ph = (elf_phdr_t*)((uint8_t*)phdrs + (j * header.e_phentsize));
                if (cleanup_ph->p_type == ELF_PT_LOAD) {
                    uint32_t page_start = PAGE_ALIGN_DOWN(cleanup_ph->p_vaddr);
                    uint32_t page_end = PAGE_ALIGN_UP(cleanup_ph->p_vaddr + cleanup_ph->p_memsz);
                    vmm_free_region(dir, (void*)page_start, page_end - page_start);
                }
            }
            result = seg_result;
            goto cleanup;
        }
        
        segments_loaded++;
    }

    // Set entry point
    *entry = (void*)(uintptr_t)header.e_entry;
    
    LOG_P("ELF: Load complete - %u segments loaded, entry=0x%08x\n",
          segments_loaded, header.e_entry);

cleanup:
    // Free allocated memory
    if (phdrs) {
        free(phdrs);
    }
    
    return result;
}