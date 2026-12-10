
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include "allocator.h"

#define HEAP_SIZE 65536
#define ITERATIONS 10000

static uint8_t heap[HEAP_SIZE];

static const uint8_t pattern[5] = {
    0xA5, 0x5A, 0xC3, 0x3C, 0x96
};

static void reset_heap(void)
{
    for (size_t i = 0; i < HEAP_SIZE; i++) {
        heap[i] = pattern[i % 5];
    }

    if (mm_init(heap, HEAP_SIZE) != 0) {
        printf("Heap initialisation failed\n");
    }
}

static double elapsed_ms(struct timespec start,
                         struct timespec end)
{
    double seconds = (double)(end.tv_sec - start.tv_sec);
    double nanoseconds = (double)(end.tv_nsec - start.tv_nsec);

    return seconds * 1000.0 + nanoseconds / 1000000.0;
}

int main(void)
{
    struct timespec start, end;

    double inplace_total = 0.0;
    double moving_total = 0.0;

    int inplace_success = 0;
    int moving_success = 0;

    /*
     * Test A: In-place realloc
     */
    for (int i = 0; i < ITERATIONS; i++) {
        reset_heap();

        void *ptr = mm_malloc(200);
        void *neighbour = mm_malloc(400);

        if (ptr == NULL || neighbour == NULL)
            continue;

        mm_free(neighbour);

        clock_gettime(CLOCK_MONOTONIC, &start);

        void *result = mm_realloc(ptr, 400);

        clock_gettime(CLOCK_MONOTONIC, &end);

        inplace_total += elapsed_ms(start, end);

        if (result != NULL && result == ptr)
            inplace_success++;

        if (result != NULL)
            mm_free(result);
    }

    /*
     * Test B: Moving realloc
     */
    for (int i = 0; i < ITERATIONS; i++) {
        reset_heap();

        void *ptr = mm_malloc(200);
        void *blocker = mm_malloc(400);

        if (ptr == NULL || blocker == NULL)
            continue;

        clock_gettime(CLOCK_MONOTONIC, &start);

        void *result = mm_realloc(ptr, 400);

        clock_gettime(CLOCK_MONOTONIC, &end);

        moving_total += elapsed_ms(start, end);

        if (result != NULL && result != ptr)
            moving_success++;

        if (result != NULL)
            mm_free(result);

        mm_free(blocker);
    }

    printf("\nRealloc Performance Benchmark\n");
    printf("==============================\n");

    printf("Iterations: %d\n\n", ITERATIONS);

    printf("In-place realloc:\n");
    printf("Successful operations: %d\n", inplace_success);
    printf("Total measured time: %.3f ms\n", inplace_total);
    printf("Average time: %.6f ms\n\n",
           inplace_total / ITERATIONS);

    printf("Moving realloc:\n");
    printf("Successful operations: %d\n", moving_success);
    printf("Total measured time: %.3f ms\n", moving_total);
    printf("Average time: %.6f ms\n",
           moving_total / ITERATIONS);

    return 0;
}
