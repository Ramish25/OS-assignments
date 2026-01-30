#include "mm/kmm.h"
#include "mem.h"
#include <stddef.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <log.h>

/* Bootloader-provided addresses (fallback to 0 if not provided) */
#ifndef MEM_SIZE_LOC
#define MEM_SIZE_LOC 0x00000000U
#endif
#ifndef MEM_MAP_LOC
#define MEM_MAP_LOC 0x00000000U
#endif
#ifndef MEM_MAP_ENTRY_COUNT_LOC
#define MEM_MAP_ENTRY_COUNT_LOC 0x00000000U
#endif

/* Physmap base: set to your kernel's physmap base (0xC0000000 by default), or 0 if none */
#ifndef PHYSMAP_BASE
#define PHYSMAP_BASE 0xC0000000U
#endif

#ifndef ZERO_ON_ALLOC
#define ZERO_ON_ALLOC 0
#endif

/* External linker symbols for kernel footprint (must exist in your linker script) */
extern uint8_t kernel_start;
extern uint8_t kernel_end;

/* Internal constants/macros */
#define BITS_PER_UINT32 32u
#define UINT32S_FROM_BITS(b) (((b) + BITS_PER_UINT32 - 1) / BITS_PER_UINT32)

/* Private state */
static uint32_t *kmm_bitmap_virt = NULL;    /* writable virtual pointer to bitmap */
static uint32_t  kmm_bitmap_phys = 0;       /* physical address of bitmap */
static uint32_t  kmm_total_frames = 0;
static uint32_t  kmm_used_frames = 0;
static uint32_t  kmm_bitmap_size = 0;

/* Private prototypes */
static void kmm_parse_e801_memory(void);
static void kmm_mark_reserved_from_e820(void);
static void kmm_set_frame(uint32_t frame);
static void kmm_clear_frame(uint32_t frame);
static bool kmm_test_frame(uint32_t frame);
static uint32_t kmm_find_free_frame(void);

/* Parse E801: two 16-bit values at MEM_SIZE_LOC */
static void kmm_parse_e801_memory(void)
{
    if (MEM_SIZE_LOC == 0) {
        LOG_DEBUG("KMM: MEM_SIZE_LOC not defined - skipping E801 parse\n");
        return;
    }

    uint8_t *p = (uint8_t*)MEM_SIZE_LOC;
    /* read two little-endian 16-bit values */
    uint16_t memLow  = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    uint16_t memHigh = (uint16_t)p[2] | ((uint16_t)p[3] << 8);

    uint32_t total_bytes = 0x100000U; /* 1 MiB base */
    total_bytes += (uint32_t)memLow * 1024u;
    total_bytes += (uint32_t)memHigh * 64u * 1024u;

    if (total_bytes == 0) {
        LOG_DEBUG("KMM: E801 parsed 0 bytes - check bootloader\n");
        return;
    }

    kmm_total_frames = total_bytes / _KMM_BLOCK_SIZE;
    LOG_DEBUG("KMM: E801 total memory=%u bytes (%u frames)\n", total_bytes, kmm_total_frames);
}

/*
  Mark reserved frames based on E820 table (type != 1)
  E820 entries are 20 bytes: baseLow, baseHigh, lengthLow, lengthHigh, type */
static void kmm_mark_reserved_from_e820(void)
{
    if (MEM_MAP_LOC == 0 || MEM_MAP_ENTRY_COUNT_LOC == 0) {
        LOG_DEBUG("KMM: MEM_MAP_LOC or entry count not defined - skipping E820 reservation\n");
        return;
    }

    uint32_t entry_count = *(uint32_t*)MEM_MAP_ENTRY_COUNT_LOC;
    uint8_t *entries = (uint8_t*)MEM_MAP_LOC;

    for (uint32_t i = 0; i < entry_count; ++i) {
        uint8_t *e = entries + i * 20;

        uint32_t baseLow   = (uint32_t)e[0] | ((uint32_t)e[1] << 8) | ((uint32_t)e[2] << 16) | ((uint32_t)e[3] << 24);
        uint32_t baseHigh  = (uint32_t)e[4] | ((uint32_t)e[5] << 8)  | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
        uint32_t lengthLow = (uint32_t)e[8] | ((uint32_t)e[9] << 8)  | ((uint32_t)e[10] << 16) | ((uint32_t)e[11] << 24);
        uint32_t lengthHigh= (uint32_t)e[12]| ((uint32_t)e[13] << 8) | ((uint32_t)e[14] << 16) | ((uint32_t)e[15] << 24);
        uint32_t type      = (uint32_t)e[16] | ((uint32_t)e[17] << 8) | ((uint32_t)e[18] << 16) | ((uint32_t)e[19] << 24);

        /* skip >4GB ranges */
        if (baseHigh != 0 || lengthHigh != 0) continue;

        uint32_t base = baseLow;
        uint32_t len  = lengthLow;

        /* mark non-usable (type != 1) regions as reserved */
        if (type != 1 && len > 0) {
            uint32_t start_addr = (base + (_KMM_BLOCK_SIZE - 1)) & ~(_KMM_BLOCK_SIZE - 1);
            uint32_t end_addr   = (base + len) & ~(_KMM_BLOCK_SIZE - 1);

            for (uint32_t addr = start_addr; addr < end_addr; addr += _KMM_BLOCK_SIZE) {
                uint32_t frame = addr / _KMM_BLOCK_SIZE;
                if (frame < kmm_total_frames) kmm_set_frame(frame);
            }
        } else {
            /* optional debug: usable entries */
            LOG_DEBUG("KMM: e820 usable or zero len entry type=%u base=0x%08x len=%u\n", type, base, len);
        }
    }
}

/*
  Bitmap helpers (operate on writable virtual bitmap pointer)
  Only change kmm_used_frames when the bit actually changes.
 */
static void kmm_set_frame(uint32_t frame)
{
    if (frame >= kmm_total_frames) return;
    if (kmm_bitmap_virt == NULL) return;

    uint32_t idx = frame / BITS_PER_UINT32;
    uint32_t off = frame % BITS_PER_UINT32;
    uint32_t mask = (1u << off);

    if ((kmm_bitmap_virt[idx] & mask) == 0) {
        kmm_bitmap_virt[idx] |= mask;
        kmm_used_frames++;
    }
}

static void kmm_clear_frame(uint32_t frame)
{
    if (frame >= kmm_total_frames) return;
    if (kmm_bitmap_virt == NULL) return;

    uint32_t idx = frame / BITS_PER_UINT32;
    uint32_t off = frame % BITS_PER_UINT32;
    uint32_t mask = (1u << off);

    if ((kmm_bitmap_virt[idx] & mask) != 0) {
        kmm_bitmap_virt[idx] &= ~mask;
        if (kmm_used_frames > 0) kmm_used_frames--;
    }
}

static bool kmm_test_frame(uint32_t frame)
{
    if (frame >= kmm_total_frames) return true; /* out-of-range considered used */
    if (kmm_bitmap_virt == NULL) return true;
    uint32_t idx = frame / BITS_PER_UINT32;
    uint32_t off = frame % BITS_PER_UINT32;
    return (kmm_bitmap_virt[idx] & (1u << off)) != 0;
}

static uint32_t kmm_find_free_frame(void)
{
    if (kmm_bitmap_virt == NULL) return (uint32_t)-1;
    for (uint32_t f = 1; f < kmm_total_frames; ++f) { /* skip frame 0 */
        if (!kmm_test_frame(f)) return f;
    }
    return (uint32_t)-1;
}

/*
  Public: kmm_setup_memory_region
  Marks [base, base+size) reserved if is_reserved==true, otherwise marks usable (clears bits).
*/
void kmm_setup_memory_region(uint32_t base, uint32_t size, bool is_reserved)
{
    if (size == 0) return;
    if (kmm_total_frames == 0) return;
    if (kmm_bitmap_virt == NULL) return;

    /* Align addresses to frames */
    uint32_t start = (base + (_KMM_BLOCK_SIZE - 1)) & ~(_KMM_BLOCK_SIZE - 1); /* align up */
    uint32_t end = (base + size) & ~(_KMM_BLOCK_SIZE - 1);                    /* align down */

    if (end <= start) return;

    uint32_t start_frame = start / _KMM_BLOCK_SIZE;
    uint32_t end_frame = end / _KMM_BLOCK_SIZE;

    if (start_frame >= kmm_total_frames) return;
    if (end_frame > kmm_total_frames) end_frame = kmm_total_frames;

    for (uint32_t f = start_frame; f < end_frame; ++f) {
        if (is_reserved) kmm_set_frame(f);
        else kmm_clear_frame(f);
    }
}

/*
   kmm_init()
    parse E801 to compute total frames
    compute and place bitmap after kernel_end (physical)
    derive writable virtual pointer for bitmap (using PHYSMAP_BASE)
    initialize bitmap (all free) then mark reserved frames (E820 non-usable,
    low memory, kernel, bitmap, frame 0)
 */
void kmm_init(void)
{
    /* 1) parse total frames using E801 */
    kmm_parse_e801_memory();
    if (kmm_total_frames == 0) {
        LOG_DEBUG("KMM: no frames detected - abort init\n");
        return;
    }

    /* 2) compute bitmap size */
    uint32_t bits_needed = kmm_total_frames;
    uint32_t uint32s_needed = UINT32S_FROM_BITS(bits_needed);
    kmm_bitmap_size = uint32s_needed * sizeof(uint32_t);

    /* 3) compute kernel_end physical address */
    uint32_t kern_end_virt = (uint32_t)&kernel_end;
    uint32_t kern_end_phys;
    bool kernel_virtual_is_physmap = false;
    if (kern_end_virt >= PHYSMAP_BASE && PHYSMAP_BASE != 0) {
        kern_end_phys = kern_end_virt - PHYSMAP_BASE;
        kernel_virtual_is_physmap = true;
    } else {
        kern_end_phys = kern_end_virt;
    }

    /* 4) place bitmap physically after kernel_end, page-aligned */
    uint32_t bitmap_phys = (kern_end_phys + (_KMM_BLOCK_SIZE - 1)) & ~(_KMM_BLOCK_SIZE - 1);
    kmm_bitmap_phys = bitmap_phys;

    /* 5) derive writable virtual pointer for bitmap */
    uint32_t bitmap_virt_addr = (kernel_virtual_is_physmap && PHYSMAP_BASE != 0) ? (bitmap_phys + PHYSMAP_BASE) : bitmap_phys;
    kmm_bitmap_virt = (uint32_t*)bitmap_virt_addr;

    LOG_DEBUG("KMM: bitmap phys=0x%08x virt=0x%08x size=%u bytes\n", kmm_bitmap_phys, (uint32_t)kmm_bitmap_virt, kmm_bitmap_size);

    /* Sanity checks: ensure we have a page-aligned writable pointer */
    if (kmm_bitmap_virt == NULL) {
        LOG_DEBUG("KMM: bitmap virtual pointer NULL - abort\n");
        return;
    }
    if (((uint32_t)kmm_bitmap_virt & (_KMM_BLOCK_SIZE - 1)) != 0) {
        LOG_DEBUG("KMM: bitmap virtual pointer not page-aligned: 0x%08x\n", (uint32_t)kmm_bitmap_virt);
        /* proceed but be careful; we still attempt init */
    }

    /* 6) initialize bitmap to 0 = all free (we will explicitly mark reserved frames) */
    memset((void*)kmm_bitmap_virt, 0x00, kmm_bitmap_size);
    kmm_used_frames = 0;

    /* 7) mark reserved frames from E820 (type != 1) */
    kmm_mark_reserved_from_e820();

    /* 8) mark low memory (0 .. 1MB) reserved explicitly */
    for (uint32_t addr = 0; addr < 0x100000u; addr += _KMM_BLOCK_SIZE) {
        uint32_t frame = addr / _KMM_BLOCK_SIZE;
        if (frame < kmm_total_frames) kmm_set_frame(frame);
    }

    /* 9) reserve kernel region (kernel_start .. kernel_end) */
    uint32_t kern_start_virt = (uint32_t)&kernel_start;
    uint32_t kern_start_phys = (kern_start_virt >= PHYSMAP_BASE && PHYSMAP_BASE != 0) ? (kern_start_virt - PHYSMAP_BASE) : kern_start_virt;
    if (kern_end_phys > kern_start_phys) {
        uint32_t s = (kern_start_phys + (_KMM_BLOCK_SIZE - 1)) & ~(_KMM_BLOCK_SIZE - 1);
        for (uint32_t addr = s; addr < kern_end_phys; addr += _KMM_BLOCK_SIZE) {
            uint32_t frame = addr / _KMM_BLOCK_SIZE;
            if (frame < kmm_total_frames) kmm_set_frame(frame);
        }
    }

    /* 10) reserve bitmap frames (based on physical address) */
    uint32_t first_bitmap_frame = kmm_bitmap_phys / _KMM_BLOCK_SIZE;
    uint32_t bitmap_frames = (kmm_bitmap_size + _KMM_BLOCK_SIZE - 1) / _KMM_BLOCK_SIZE;
    for (uint32_t i = 0; i < bitmap_frames; ++i) {
        uint32_t f = first_bitmap_frame + i;
        if (f < kmm_total_frames) kmm_set_frame(f);
    }

    /* 11) ensure frame 0 reserved */
    kmm_set_frame(0);

    LOG_DEBUG("KMM: init complete: total_frames=%u used_frames=%u\n", kmm_total_frames, kmm_used_frames);
}

/* -------------------------
 * Allocation and free API
 * ------------------------- */
void* kmm_frame_alloc(void)
{
    uint32_t frame = kmm_find_free_frame();
    if (frame == (uint32_t)-1) return NULL;

    kmm_set_frame(frame);
    void *phys = (void*)(frame * _KMM_BLOCK_SIZE);

#if ZERO_ON_ALLOC != 0
    /* Zero the frame if requested and if we can map it via physmap */
    #if (PHYSMAP_BASE != 0)
    void *virt = (void*)((uint32_t)phys + PHYSMAP_BASE);
    memset(virt, 0, _KMM_BLOCK_SIZE);
    #endif
#endif

    return phys;
}

void kmm_frame_free(void* phys_addr)
{
    if (phys_addr == NULL) return;

    uint32_t addr = (uint32_t)phys_addr;
    if ((addr % _KMM_BLOCK_SIZE) != 0) {
        LOG_DEBUG("KMM: free called with unaligned address 0x%08x\n", addr);
        return;
    }

    uint32_t frame = addr / _KMM_BLOCK_SIZE;
    if (frame == 0) {
        LOG_DEBUG("KMM: attempt to free frame 0 ignored\n");
        return;
    }
    if (frame >= kmm_total_frames) {
        LOG_DEBUG("KMM: attempt to free invalid frame %u\n", frame);
        return;
    }

    kmm_clear_frame(frame);
}

//  Getters
uint32_t kmm_get_total_frames(void) { return kmm_total_frames; }
uint32_t kmm_get_used_frames(void)  { return kmm_used_frames; }
