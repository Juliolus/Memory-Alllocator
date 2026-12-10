#define _POSIX_C_SOURCE 200809L

#include "allocator.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define HEAP_SIZE (1024 * 1024)
#define ITERATIONS 100000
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

    // Initialise the heap with the required repeating pattern.
    for (size_t i = 0; i < HEAP_SIZE; i++)
        heap[i] = pattern[i % PATTERN_SIZE];

    if (mm_init(heap, HEAP_SIZE) != 0) {
        printf("Heap initialisation failed\n");
        free(heap);
        return 1;
    }

    struct timespec start, end;

    clock_gettime(CLOCK_MONOTONIC, &start);

    for (size_t i = 0; i < ITERATIONS; i++) {
        void *ptr = mm_malloc(4000);

        if (ptr == NULL) {
            printf("Allocation failed at iteration %zu\n", i);
            free(heap);
            return 1;
        }

        mm_free(ptr);
    }

    clock_gettime(CLOCK_MONOTONIC, &end);

    double total_ms = elapsed_ms(start, end);

    printf("Allocation/free benchmark\n");
    printf("Heap size: %d bytes\n", HEAP_SIZE);
    printf("Allocation size: 1000 bytes\n");
    printf("Iterations: %d\n", ITERATIONS);
    printf("Total time: %.3f ms\n", total_ms);
    printf("Average per allocation/free pair: %.6f ms\n",
           total_ms / ITERATIONS);

    free(heap);
    return 0;
}
