/* memory.c - Memory Management Unit implementation for kacchiOS */
#include "memory.h"

/* Linker-exported symbol marking the end of the kernel image (4 KB aligned) */
extern uint32_t __kernel_end;

/* ========================================================================= */
/* Part 1: Freestanding Memory Utilities & Physical Page Frame Allocator     */
/* ========================================================================= */

static uint8_t  frame_bitmap[BITMAP_SIZE];
static uint32_t kernel_end_frame = 0;
static uint32_t used_frames      = TOTAL_FRAMES;

void* kmemset(void* dest, uint8_t value, size_t count) {
    uint8_t* ptr = (uint8_t*)dest;
    for (size_t i = 0; i < count; i++) {
        ptr[i] = value;
    }
    return dest;
}

void* kmemcpy(void* dest, const void* src, size_t count) {
    uint8_t*       d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;
    for (size_t i = 0; i < count; i++) {
        d[i] = s[i];
    }
    return dest;
}

int kmemcmp(const void* ptr1, const void* ptr2, size_t count) {
    const uint8_t* a = (const uint8_t*)ptr1;
    const uint8_t* b = (const uint8_t*)ptr2;
    for (size_t i = 0; i < count; i++) {
        if (a[i] != b[i]) {
            return (int)a[i] - (int)b[i];
        }
    }
    return 0;
}

static void bitmap_set(uint32_t frame_idx) {
    frame_bitmap[frame_idx / 8U] |= (uint8_t)(1U << (frame_idx % 8U));
}

static void bitmap_clear(uint32_t frame_idx) {
    frame_bitmap[frame_idx / 8U] &= (uint8_t)~(1U << (frame_idx % 8U));
}

static int bitmap_test(uint32_t frame_idx) {
    return (frame_bitmap[frame_idx / 8U] & (uint8_t)(1U << (frame_idx % 8U))) != 0;
}

void pmm_init(void) {
    uint32_t kernel_end_addr = ALIGN_UP((uint32_t)&__kernel_end, PAGE_SIZE);

    if (kernel_end_addr > TOTAL_MEMORY_BYTES) {
        kernel_end_addr = TOTAL_MEMORY_BYTES;
    }

    kernel_end_frame = kernel_end_addr / PAGE_SIZE;

    /* Start with all frames marked used (1) to protect BIOS/kernel memory */
    kmemset(frame_bitmap, 0xFF, BITMAP_SIZE);
    used_frames = TOTAL_FRAMES;

    /* Mark frames above __kernel_end up to TOTAL_MEMORY_BYTES as free (0) */
    for (uint32_t idx = kernel_end_frame; idx < TOTAL_FRAMES; idx++) {
        bitmap_clear(idx);
        used_frames--;
    }
}

void pmm_reserve_region(uint32_t start_addr, size_t size) {
    if (size == 0U || start_addr >= TOTAL_MEMORY_BYTES) {
        return;
    }

    uint32_t aligned_start = ALIGN_DOWN(start_addr, PAGE_SIZE);
    uint32_t max_remaining = TOTAL_MEMORY_BYTES - aligned_start;
    uint32_t span          = (size > max_remaining) ? max_remaining : (uint32_t)size;
    uint32_t end_addr      = ALIGN_UP(aligned_start + span, PAGE_SIZE);
    if (end_addr > TOTAL_MEMORY_BYTES || end_addr < aligned_start) {
        end_addr = TOTAL_MEMORY_BYTES;
    }

    uint32_t start_frame = aligned_start / PAGE_SIZE;
    uint32_t end_frame   = end_addr / PAGE_SIZE;
    for (uint32_t idx = start_frame; idx < end_frame; idx++) {
        if (!bitmap_test(idx)) {
            bitmap_set(idx);
            used_frames++;
        }
    }
}

int pmm_is_frame_free(void* frame) {
    if (frame == NULL) {
        return 0;
    }
    uint32_t addr = (uint32_t)frame;
    if ((addr % PAGE_SIZE) != 0U || addr >= TOTAL_MEMORY_BYTES) {
        return 0;
    }
    return !bitmap_test(addr / PAGE_SIZE);
}

void* pmm_alloc_frame(void) {
    uint32_t start_byte = kernel_end_frame / 8U;

    for (uint32_t byte_idx = start_byte; byte_idx < BITMAP_SIZE; byte_idx++) {
        if (frame_bitmap[byte_idx] == 0xFF) {
            continue;
        }
        for (uint32_t bit = 0; bit < 8U; bit++) {
            uint32_t frame_idx = (byte_idx * 8U) + bit;
            if (frame_idx < kernel_end_frame || frame_idx >= TOTAL_FRAMES) {
                continue;
            }
            if (!bitmap_test(frame_idx)) {
                bitmap_set(frame_idx);
                used_frames++;
                return (void*)(frame_idx * PAGE_SIZE);
            }
        }
    }
    return NULL;
}

void pmm_free_frame(void* frame) {
    if (frame == NULL) {
        return;
    }
    uint32_t addr = (uint32_t)frame;
    if ((addr % PAGE_SIZE) != 0U) {
        return;
    }
    uint32_t frame_idx = addr / PAGE_SIZE;
    if (frame_idx < kernel_end_frame || frame_idx >= TOTAL_FRAMES) {
        return;
    }
    if (bitmap_test(frame_idx)) {
        bitmap_clear(frame_idx);
        used_frames--;
    }
}

void* pmm_alloc_frames(size_t count) {
    if (count == 0U || count > (TOTAL_FRAMES - kernel_end_frame)) {
        return NULL;
    }

    uint32_t run_start = kernel_end_frame;
    size_t   run_len   = 0U;

    for (uint32_t idx = kernel_end_frame; idx < TOTAL_FRAMES; idx++) {
        if (!bitmap_test(idx)) {
            if (run_len == 0U) {
                run_start = idx;
            }
            run_len++;
            if (run_len == count) {
                for (size_t i = 0; i < count; i++) {
                    bitmap_set(run_start + (uint32_t)i);
                }
                used_frames += (uint32_t)count;
                return (void*)(run_start * PAGE_SIZE);
            }
        } else {
            run_len = 0U;
        }
    }
    return NULL;
}

void pmm_free_frames(void* first_frame, size_t count) {
    if (first_frame == NULL || count == 0U) {
        return;
    }
    uint32_t addr = (uint32_t)first_frame;
    if ((addr % PAGE_SIZE) != 0U) {
        return;
    }
    uint32_t start_idx = addr / PAGE_SIZE;
    if (start_idx < kernel_end_frame || start_idx >= TOTAL_FRAMES) {
        return;
    }
    if (count > (TOTAL_FRAMES - start_idx)) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        uint32_t idx = start_idx + (uint32_t)i;
        if (bitmap_test(idx)) {
            bitmap_clear(idx);
            used_frames--;
        }
    }
}

uint32_t pmm_get_total_frames(void) {
    return TOTAL_FRAMES;
}

uint32_t pmm_get_used_frames(void) {
    return used_frames;
}

uint32_t pmm_get_free_frames(void) {
    return TOTAL_FRAMES - used_frames;
}
