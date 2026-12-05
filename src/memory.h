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

#endif
