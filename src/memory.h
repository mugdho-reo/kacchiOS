/* memory.h - Memory Management Unit interface for kacchiOS */
#ifndef MEMORY_H
#define MEMORY_H

#include "../types.h"

/* Page and physical memory layout constants (matches QEMU -m 64M and link.ld) */
#define PAGE_SIZE           4096U
#define TOTAL_MEMORY_BYTES  (64U * 1024U * 1024U)
#define TOTAL_FRAMES        (TOTAL_MEMORY_BYTES / PAGE_SIZE)
#define BITMAP_SIZE         (TOTAL_FRAMES / 8U)

/* Address alignment helpers */
#define ALIGN_UP(addr, align)   (((addr) + ((align) - 1U)) & ~((align) - 1U))
#define ALIGN_DOWN(addr, align) ((addr) & ~((align) - 1U))

/* Freestanding low-level memory utilities */
void* kmemset(void* dest, uint8_t value, size_t count);
void* kmemcpy(void* dest, const void* src, size_t count);
int   kmemcmp(const void* ptr1, const void* ptr2, size_t count);

/* Physical Memory Manager (PMM) - 4 KB page frame allocator */
void     pmm_init(void);
void     pmm_reserve_region(uint32_t start_addr, size_t size);
int      pmm_is_frame_free(void* frame);
void*    pmm_alloc_frame(void);
void     pmm_free_frame(void* frame);
void*    pmm_alloc_frames(size_t count);
void     pmm_free_frames(void* first_frame, size_t count);
uint32_t pmm_get_total_frames(void);
uint32_t pmm_get_used_frames(void);
uint32_t pmm_get_free_frames(void);

/* Kernel Heap configuration */
#define HEAP_MAGIC          0x4B414348U /* "KACH" */
#define HEAP_ALIGNMENT      8U
#define HEAP_MIN_SPLIT      8U
#define HEAP_INITIAL_PAGES  16U         /* 64 KB initial kernel heap */
#define HEAP_EXPAND_PAGES   4U          /* 16 KB minimum expansion */
/* Heap block metadata header (24 bytes on 32-bit x86, 8-byte aligned) */
typedef struct heap_block {
    uint32_t           magic;
    size_t             size;
    int                is_free;
    struct heap_block* prev;
    struct heap_block* next;
    uint32_t           reserved;
} heap_block_t;
/* Unified memory statistics snapshot */
typedef struct memory_stats {
    uint32_t total_frames;
    uint32_t used_frames;
    uint32_t free_frames;
    uint32_t heap_total_bytes;
    uint32_t heap_used_bytes;
    uint32_t heap_free_bytes;
    uint32_t heap_block_count;
} memory_stats_t;
/* Unified MMU & Kernel Heap Allocator */
void  memory_init(void);
int   heap_init(void);
void* kmalloc(size_t size);
void  kfree(void* ptr);
void* kcalloc(size_t num, size_t size);
void* krealloc(void* ptr, size_t new_size);
void  memory_get_stats(memory_stats_t* stats);

#endif
