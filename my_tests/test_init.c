#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "allocator.h"

int main(void)
{
    size_t heap_size = 4096;

    // Create memory to simulate the RetroCore heap
    uint8_t *heap = malloc(heap_size);

    if (heap == NULL) {
        printf("Failed to allocate test heap\n");
        return 1;
    }

    // Create a recurring five-byte pattern
    uint8_t pattern[5] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE};

    // Fill the entire heap with the pattern
    for (size_t i = 0; i < heap_size; i++) {
        heap[i] = pattern[i % 5];
    }

    // Test initialisation
    int result = mm_init(heap, heap_size);

    // NULL heap
    if (mm_init(NULL, heap_size) != 0) {
    printf("PASS: NULL heap rejected\n");
    } else {
    printf("FAIL: NULL heap accepted\n");
    }

    // Heap is too small
    if (mm_init(heap, 4) != 0) {
        printf("PASS: Undersized heap rejected\n");
    } else {
        printf("FAIL: Undersized heap accepted\n");
    }

    // Incorrect recurring pattern
    heap[7] = 0x00;

    if (mm_init(heap, heap_size) != 0) {
        printf("PASS: Incorrect pattern rejected\n");
    } else {
        printf("FAIL: Incorrect pattern accepted\n");
    }

    // Valid Test
    if (result == 0) {
        printf("PASS: Heap initialised successfully\n");
    } else {
        printf("FAIL: Heap initialisation failed\n");
    }

    free(heap);
    return 0;
}
