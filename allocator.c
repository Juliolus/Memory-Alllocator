#include "allocator.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <limits.h>

typedef struct {
    size_t heap_size;
    size_t free_head;
    uint8_t pattern[PATTERN_SIZE];
} HeapControl;

typedef struct {
    size_t block_size;
    size_t next_free;
    size_t prev_free;
    int allocated;
    size_t requested_size;
} BlockHeader;

static uint8_t *heap_base = NULL;
static size_t total_heap_size = 0;

// Rounds size up to the next multiple of alignment, unless it is already a multiple
static size_t align_up(size_t size)
{
    size_t remainder = size % ALIGNMENT;

    if (remainder == 0)
        return size;

    size_t adjustment = ALIGNMENT - remainder;

    if (size > SIZE_MAX - adjustment)
        return SIZE_MAX;

    return size + adjustment;
}

int mm_init(uint8_t *heap, size_t heap_size)
{
    if (heap == NULL || heap_size < PATTERN_SIZE){
        printf("Failure 1: invalid heap\n");
        return -1;
    }

    // Copies the initial PATTERN_SIZE bytes, which define the expected repeating pattern.
    uint8_t pattern[PATTERN_SIZE];

    for (size_t i = 0; i < PATTERN_SIZE; i++) {
        pattern[i] = heap[i];
    }

    // Verifies the pattern repeats
    for (size_t i = 0; i < heap_size; i++) {
        if (heap[i] != pattern[i % PATTERN_SIZE]) {
            printf("Failure 2: pattern mismatch at byte %zu\n", i);
            return -1;
        }
    }

    // Calculates size required for metadata (control), exits if control is bigger than heap, or if there is not enough space for the header
    size_t control_size = align_up(sizeof(HeapControl));
    size_t header_size = align_up(sizeof(BlockHeader));

    if (control_size > heap_size ||
        header_size > heap_size - control_size) {
        printf("Failure 3: metadata too large\n");
        return -1;
    }

    size_t available = heap_size - control_size;
    available -= available % ALIGNMENT;

    if (available < header_size + ALIGNMENT){
        printf("Failure 4: insufficient available space\n");
        return -1;
    }

    // Stores heap info (heap size, pattern etc.) in global variables for other functions, as well as storing it internally in the control struct
    heap_base = heap;
    total_heap_size = heap_size;

    HeapControl *control = (HeapControl *)heap;

    control->heap_size = heap_size;
    control->free_head = control_size; // free_head is an offset to get to free space after the base

    for (size_t i = 0; i < PATTERN_SIZE; i++) { 
        control->pattern[i] = pattern[i];
    }

    // Creates initial block right after the header (and stores certain data about it)
    BlockHeader *first = (BlockHeader *)(heap + control_size);

    first->block_size = available; 
    first->next_free = SIZE_MAX; 
    first->prev_free = SIZE_MAX;
    first->allocated = 0; 

    return 0;
}

void *mm_malloc(size_t size)
{
    // Reject zero-sized requests.
    if (size == 0)
        return NULL;

    // Calculate the aligned payload size.

    size_t payload_size = align_up(size);

    if (payload_size == SIZE_MAX)
        return NULL;

    // Calculate the total required block size.

    size_t header_size = align_up(sizeof(BlockHeader));

    if (header_size == SIZE_MAX || payload_size > SIZE_MAX - header_size)
        return NULL;

    size_t required_size = header_size + payload_size;

    // Get the HeapControl structure.

    if (heap_base == NULL || size == 0)
    return NULL;

    HeapControl *control = (HeapControl *)heap_base;

    // Traverse the free list using first-fit, Validate metadata before trusting it.

    size_t current = control->free_head;

    BlockHeader *block = NULL;

    while (current != SIZE_MAX)
    {
        if (current > total_heap_size || header_size > total_heap_size - current)
            return NULL;

        block = (BlockHeader *)(heap_base + current);

        if (block->allocated != 0 ||
            block->block_size < header_size ||
            block->block_size > total_heap_size - current ||
            block->block_size % ALIGNMENT != 0)
        {
            return NULL;
        }

        if (block->block_size >= required_size)
        {
            break;
        }

        if (block->next_free != SIZE_MAX &&
            (block->next_free >= total_heap_size ||
            block->next_free % ALIGNMENT != 0))
        {
           return NULL;
        }

        current = block->next_free;

    }
    // If no suitable block exists, return NULL.

    if (current == SIZE_MAX)
    {
        return NULL;
    }

    // Determine whether the block can be split, if so, create a new free block.

    // Save original values
    size_t original_size = block->block_size;

    size_t previous_offset = block->prev_free;
    size_t next_offset = block->next_free;

    size_t remaining_size = original_size - required_size;

    if (remaining_size >= header_size + ALIGNMENT)
    {
        size_t new_offset = current + required_size;

        BlockHeader *new_block = (BlockHeader *)(heap_base + new_offset);

        new_block -> block_size = remaining_size;
        new_block -> allocated = 0;
        new_block -> requested_size = 0;

        new_block -> next_free = next_offset;
        new_block -> prev_free = previous_offset;

        if (previous_offset == SIZE_MAX){
            control->free_head = new_offset;
        }
        else{
            BlockHeader *previous = (BlockHeader *)(heap_base + previous_offset);

            previous->next_free = new_offset;
        }

        if (next_offset != SIZE_MAX){
            BlockHeader *next = (BlockHeader *)(heap_base + next_offset);

            next->prev_free = new_offset;
        }

        // Shrink the original block to the allocated size.
        block->block_size = required_size;
    }
    else
    {
        // No split: remove the entire block from the free list.
        if (previous_offset == SIZE_MAX){
            control->free_head = next_offset;
        }
        else{
            BlockHeader *previous = (BlockHeader *)(heap_base + previous_offset);

            previous->next_free = next_offset;
        }

        if (next_offset != SIZE_MAX)
        {
            BlockHeader *next =
                (BlockHeader *)(heap_base + next_offset);

            next->prev_free = previous_offset;
        }
    }

    // Mark the selected block as allocated and store the original requested size.

    block->allocated=1;
    block->requested_size=size;

    block->next_free = SIZE_MAX;
    block->prev_free = SIZE_MAX;

    // Return the address of the payload.

    return heap_base + current + header_size;
}
