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

/* ========================================================================= */
/* Part 2: Kernel Heap Allocator (kmalloc/kfree) & Unified MMU Diagnostics   */
/* ========================================================================= */
static heap_block_t* heap_head = NULL;
static int blocks_adjacent(const heap_block_t* first, const heap_block_t* second) {
    if (first == NULL || second == NULL) {
        return 0;
    }
    return ((const uint8_t*)first + sizeof(heap_block_t) + first->size) == (const uint8_t*)second;
}
static void merge_with_next(heap_block_t* block) {
    heap_block_t* next_blk = block->next;
    block->size += sizeof(heap_block_t) + next_blk->size;
    block->next = next_blk->next;
    if (next_blk->next != NULL) {
        next_blk->next->prev = block;
    }
    next_blk->magic = 0U;
}
static heap_block_t* coalesce_block(heap_block_t* block) {
    if (block == NULL) {
        return NULL;
    }
    if (block->next != NULL && block->next->is_free && blocks_adjacent(block, block->next)) {
        merge_with_next(block);
    }
    if (block->prev != NULL && block->prev->is_free && blocks_adjacent(block->prev, block)) {
        block = block->prev;
        merge_with_next(block);
    }
    return block;
}
static void split_block(heap_block_t* block, size_t aligned_size) {
    if (block == NULL) {
        return;
    }
    if (block->size >= aligned_size + sizeof(heap_block_t) + HEAP_MIN_SPLIT) {
        heap_block_t* remainder = (heap_block_t*)((uint8_t*)block + sizeof(heap_block_t) + aligned_size);
        remainder->magic    = HEAP_MAGIC;
        remainder->size     = block->size - aligned_size - sizeof(heap_block_t);
        remainder->is_free  = 1;
        remainder->prev     = block;
        remainder->next     = block->next;
        remainder->reserved = 0U;
        if (block->next != NULL) {
            block->next->prev = remainder;
        }
        block->next = remainder;
        block->size = aligned_size;
    }
}
static heap_block_t* heap_expand(size_t min_bytes) {
    size_t min_pages = ALIGN_UP(sizeof(heap_block_t) + min_bytes, PAGE_SIZE) / PAGE_SIZE;
    size_t pages     = (min_pages < HEAP_EXPAND_PAGES) ? HEAP_EXPAND_PAGES : min_pages;
    void* region = pmm_alloc_frames(pages);
    if (region == NULL && pages > min_pages) {
        pages  = min_pages;
        region = pmm_alloc_frames(pages);
    }
    if (region == NULL) {
        return NULL;
    }
    heap_block_t* new_block = (heap_block_t*)region;
    new_block->magic    = HEAP_MAGIC;
    new_block->size     = (pages * PAGE_SIZE) - sizeof(heap_block_t);
    new_block->is_free  = 1;
    new_block->prev     = NULL;
    new_block->next     = NULL;
    new_block->reserved = 0U;
    /* Insert in ascending address order so adjacent blocks can coalesce */
    if (heap_head == NULL || (uint32_t)new_block < (uint32_t)heap_head) {
        new_block->next = heap_head;
        if (heap_head != NULL) {
            heap_head->prev = new_block;
        }
        heap_head = new_block;
    } else {
        heap_block_t* curr = heap_head;
        while (curr->next != NULL && (uint32_t)curr->next < (uint32_t)new_block) {
            curr = curr->next;
        }
        new_block->next = curr->next;
        new_block->prev = curr;
        if (curr->next != NULL) {
            curr->next->prev = new_block;
        }
        curr->next = new_block;
    }
    return coalesce_block(new_block);
}
int heap_init(void) {
    if (heap_head != NULL) {
        return 1;
    }
    void* region = pmm_alloc_frames(HEAP_INITIAL_PAGES);
    if (region == NULL) {
        return 0;
    }
    heap_head           = (heap_block_t*)region;
    heap_head->magic    = HEAP_MAGIC;
    heap_head->size     = (HEAP_INITIAL_PAGES * PAGE_SIZE) - sizeof(heap_block_t);
    heap_head->is_free  = 1;
    heap_head->prev     = NULL;
    heap_head->next     = NULL;
    heap_head->reserved = 0U;
    return 1;
}
void memory_init(void) {
    pmm_init();
    heap_init();
}
void* kmalloc(size_t size) {
    if (size == 0U || size > (TOTAL_MEMORY_BYTES - sizeof(heap_block_t))) {
        return NULL;
    }
    if (heap_head == NULL && !heap_init()) {
        return NULL;
    }
    size_t        aligned_size = ALIGN_UP(size, HEAP_ALIGNMENT);
    heap_block_t* curr         = heap_head;
    while (curr != NULL) {
        if (curr->magic == HEAP_MAGIC && curr->is_free && curr->size >= aligned_size) {
            break;
        }
        curr = curr->next;
    }
    if (curr == NULL) {
        curr = heap_expand(aligned_size);
        if (curr == NULL || curr->size < aligned_size) {
            return NULL;
        }
    }
    split_block(curr, aligned_size);
    curr->is_free = 0;
    return (void*)((uint8_t*)curr + sizeof(heap_block_t));
}
void kfree(void* ptr) {
    if (ptr == NULL) {
        return;
    }
    heap_block_t* block = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (block->magic != HEAP_MAGIC || block->is_free) {
        return;
    }
    block->is_free = 1;
    coalesce_block(block);
}
void* kcalloc(size_t num, size_t size) {
    if (num == 0U || size == 0U || num > ((size_t)-1) / size) {
        return NULL;
    }
    size_t total = num * size;
    void*  ptr   = kmalloc(total);
    if (ptr != NULL) {
        kmemset(ptr, 0, total);
    }
    return ptr;
}
void* krealloc(void* ptr, size_t new_size) {
    if (ptr == NULL) {
        return kmalloc(new_size);
    }
    if (new_size == 0U) {
        kfree(ptr);
        return NULL;
    }
    if (new_size > (TOTAL_MEMORY_BYTES - sizeof(heap_block_t))) {
        return NULL;
    }
    heap_block_t* block = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (block->magic != HEAP_MAGIC || block->is_free) {
        return NULL;
    }
    size_t aligned_new = ALIGN_UP(new_size, HEAP_ALIGNMENT);
    if (block->size >= aligned_new) {
        split_block(block, aligned_new);
        return ptr;
    }
    if (block->next != NULL && block->next->is_free && blocks_adjacent(block, block->next) &&
        (block->size + sizeof(heap_block_t) + block->next->size) >= aligned_new) {
        merge_with_next(block);
        split_block(block, aligned_new);
        return ptr;
    }
    void* new_ptr = kmalloc(new_size);
    if (new_ptr == NULL) {
        return NULL;
    }
    kmemcpy(new_ptr, ptr, block->size);
    kfree(ptr);
    return new_ptr;
}
void memory_get_stats(memory_stats_t* stats) {
    if (stats == NULL) {
        return;
    }
    stats->total_frames     = pmm_get_total_frames();
    stats->used_frames      = pmm_get_used_frames();
    stats->free_frames      = pmm_get_free_frames();
    stats->heap_total_bytes = 0U;
    stats->heap_used_bytes  = 0U;
    stats->heap_free_bytes  = 0U;
    stats->heap_block_count = 0U;
    heap_block_t* curr = heap_head;
    while (curr != NULL && curr->magic == HEAP_MAGIC) {
        stats->heap_block_count++;
        stats->heap_total_bytes += (uint32_t)curr->size;
        if (curr->is_free) {
            stats->heap_free_bytes += (uint32_t)curr->size;
        } else {
            stats->heap_used_bytes += (uint32_t)curr->size;
        }
        curr = curr->next;
    }
}
