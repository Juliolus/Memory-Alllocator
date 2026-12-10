
#define _POSIX_C_SOURCE 200809L

#include "allocator.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define HEAP_SIZE (1024 * 1024)
#define BLOCK_SIZE 200
#define LARGE_SIZE 4000
#define MAX_BLOCKS 10000
#define PATTERN_SIZE 5

static const uint8_t pattern[PATTERN_SIZE] = {
    0xA5, 0x5A, 0xC3, 0x3C, 0x96
};

static double elapsed_ms(struct timespec start, struct timespec end)
{
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1000000.0;
}

int main(void)
{
    uint8_t *heap = malloc(HEAP_SIZE);

    if (heap == NULL)
        return 1;

    for (size_t i = 0; i < HEAP_SIZE; i++)
        heap[i] = pattern[i % PATTERN_SIZE];

    if (mm_init(heap, HEAP_SIZE) != 0) {
        printf("Heap initialisation failed\n");
        free(heap);
        return 1;
    }

    void *blocks[MAX_BLOCKS];
    size_t count = 0;

    // Fill the heap with 200-byte allocations.
    while (count < MAX_BLOCKS) {
        void *ptr = mm_malloc(BLOCK_SIZE);

        if (ptr == NULL)
            break;

        blocks[count++] = ptr;
    }

    printf("Fragmentation benchmark\n");
    printf("Heap size: %d bytes\n", HEAP_SIZE);
    printf("Allocated blocks: %zu\n", count);

    // Free every other block.
    for (size_t i = 0; i < count; i += 2)
        mm_free(blocks[i]);

    printf("Freed blocks: %zu\n", (count + 1) / 2);

    // Try a large allocation while the heap is fragmented.
    struct timespec start, end;

    clock_gettime(CLOCK_MONOTONIC, &start);
    void *fragmented_ptr = mm_malloc(LARGE_SIZE);
    clock_gettime(CLOCK_MONOTONIC, &end);

    printf("\nAfter fragmentation:\n");
    printf("4000-byte allocation: %s\n",
           fragmented_ptr ? "SUCCESS" : "FAILED");
    printf("Allocation time: %.6f ms\n",
           elapsed_ms(start, end));

    if (fragmented_ptr != NULL)
        mm_free(fragmented_ptr);

    // Free the remaining blocks to allow coalescing.
    for (size_t i = 1; i < count; i += 2)
        mm_free(blocks[i]);

    // Try the same allocation after coalescing.
    clock_gettime(CLOCK_MONOTONIC, &start);
    void *coalesced_ptr = mm_malloc(LARGE_SIZE);
    clock_gettime(CLOCK_MONOTONIC, &end);

    printf("\nAfter coalescing:\n");
    printf("4000-byte allocation: %s\n",
           coalesced_ptr ? "SUCCESS" : "FAILED");
    printf("Allocation time: %.6f ms\n",
           elapsed_ms(start, end));

    free(heap);
    return 0;
}
