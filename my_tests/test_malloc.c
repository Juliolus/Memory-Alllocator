
#include <stdio.h>
#include <stdint.h>
#include <assert.h>

#include "allocator.h"

int main(void)
{
    // Create and initialise the test heap.
    uint8_t heap[4096];

    uint8_t pattern[PATTERN_SIZE] = {
        0xA5, 0x5A, 0xC3, 0x3C, 0x96
    };

    for (size_t i = 0; i < sizeof(heap); i++) {
        heap[i] = pattern[i % PATTERN_SIZE];
    }

    int result = mm_init(heap, sizeof(heap));

    printf("mm_init returned: %d\n", result);
    assert(result == 0);

    // Test 1: Zero-sized allocation.
    void *ptr = mm_malloc(0);
    assert(ptr == NULL);

    printf("Test 1 passed: zero-sized allocation\n");

    // Test 2: Basic allocation.
    ptr = mm_malloc(50);
    assert(ptr != NULL);

    printf("Test 2 passed: basic allocation\n");

    // Test 3: Alignment.
    assert(((uint8_t *)ptr - heap) % ALIGNMENT == 0);

    printf("Test 3 passed: alignment\n");

    // Test 4: Two separate allocations.
    void *first = mm_malloc(80);
    void *second = mm_malloc(80);

    assert(first != NULL);
    assert(second != NULL);
    assert(first != second);

    printf("Test 4 passed: separate allocations\n");

    // Test 5: Payload isolation.
    uint8_t *a = mm_malloc(40);
    uint8_t *b = mm_malloc(40);

    assert(a != NULL);
    assert(b != NULL);

    a[0] = 0xAA;
    b[0] = 0xBB;

    assert(a[0] == 0xAA);
    assert(b[0] == 0xBB);

    printf("Test 5 passed: payload isolation\n");

    // Test 6: Multiple allocations do not overlap.
    void *c = mm_malloc(100);
    void *d = mm_malloc(100);

    assert(c != NULL);
    assert(d != NULL);

    uint8_t *c_end = (uint8_t *)c + 100;
    assert(c_end <= (uint8_t *)d ||
           (uint8_t *)d + 100 <= (uint8_t *)c);

    printf("Test 6 passed: multiple allocations do not overlap\n");

    // Test 7: Heap exhaustion.
    size_t allocation_count = 0;

    while (mm_malloc(40) != NULL) {
        allocation_count++;
    }

    assert(allocation_count > 0);

    printf("Test 7 passed: heap exhaustion (%zu additional allocations)\n",
           allocation_count);

    printf("\nAll tests passed!\n");

    return 0;
}
