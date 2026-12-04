#include "allocator.h"
#include <stdint.h>
#include <stddef.h>
#include <limits.h>

#define ALIGNMENT _Alignof(max_align_t)
#define PATTERN_SIZE 5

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
} BlockHeader;

static uint8_t *heap_base = NULL;
static size_t total_heap_size = 0;

// Rounds size up to the next multiple of alignment, unless it is already a multiple
static size_t align_up(size_t size)
{
    size_t remainder = size % ALIGNMENT;

    if (remainder == 0)
        return size;

    return size + (ALIGNMENT - remainder);
}

int mm_init(uint8_t *heap, size_t heap_size)
{
    if (heap == NULL || heap_size < PATTERN_SIZE)
        return -1;

    // Copies the initial PATTERN_SIZE bytes, which define the expected repeating pattern.
    uint8_t pattern[PATTERN_SIZE];

    for (size_t i = 0; i < PATTERN_SIZE; i++) {
        pattern[i] = heap[i];
    }

    // Verifies the pattern repeats
    for (size_t i = 0; i < heap_size; i++) {
        if (heap[i] != pattern[i % PATTERN_SIZE]) {
            return -1;
        }
    }

    // Calculates size required for metadata (control), exits if control is bigger than heap, or if there is not enough space for the header
    size_t control_size = align_up(sizeof(HeapControl));
    size_t header_size = align_up(sizeof(BlockHeader));

    if (control_size > heap_size ||
        header_size > heap_size - control_size) {
        return -1;
    }

    size_t available = heap_size - control_size;
    available -= available % ALIGNMENT;

    if (available < header_size + ALIGNMENT)
        return -1;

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

