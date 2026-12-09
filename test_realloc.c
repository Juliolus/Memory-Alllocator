#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#include "allocator.h"

#define HEAP_SIZE 8192
#define PATTERN_SIZE 5

static uint8_t heap[HEAP_SIZE];

static int tests_passed = 0;
static int tests_failed = 0;

// Initialise a fresh heap before each test.
static int reset_heap(void)
{
    const uint8_t pattern[PATTERN_SIZE] = {
        0xA5, 0x5A, 0xC3, 0x3C, 0x96
    };

    for (size_t i = 0; i < HEAP_SIZE; i++) {
        heap[i] = pattern[i % PATTERN_SIZE];
    }

    return mm_init(heap, HEAP_SIZE);
}

static void pass(const char *name)
{
    printf("PASS: %s\n", name);
    tests_passed++;
}

static void fail(const char *name)
{
    printf("FAIL: %s\n", name);
    tests_failed++;
}

// --------------------------------------------------
// Test 1: Shrinking with enough space to split.
// --------------------------------------------------
static void test_shrink_with_split(void)
{
    const char *name = "Shrink with splitting";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    uint8_t *ptr = mm_malloc(800);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    // Fill the original allocation with data.
    uint8_t original[800];

    for (size_t i = 0; i < sizeof(original); i++) {
        original[i] = (uint8_t)(i % 256);
    }

    if (mm_write(ptr, 0, original, sizeof(original)) != sizeof(original)) {
        fail(name);
        return;
    }

    void *new_ptr = mm_realloc(ptr, 160);

    if (new_ptr != ptr) {
        fail(name);
        return;
    }

    // Check that the retained payload is unchanged.
    uint8_t result[160];

    if (mm_read(new_ptr, 0, result, sizeof(result)) != sizeof(result)) {
        fail(name);
        return;
    }

    if (memcmp(original, result, sizeof(result)) != 0) {
        fail(name);
        return;
    }

    // Check that the newly created free space can be reused.
    void *another = mm_malloc(400);

    if (another == NULL) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 2: Shrinking without enough space to split.
// --------------------------------------------------
static void test_shrink_without_split(void)
{
    const char *name = "Shrink without splitting";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    uint8_t *ptr = mm_malloc(160);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    uint8_t original[160];
    memset(original, 0xAB, sizeof(original));

    if (mm_write(ptr, 0, original, sizeof(original)) != sizeof(original)) {
        fail(name);
        return;
    }

    void *new_ptr = mm_realloc(ptr, 120);

    if (new_ptr != ptr) {
        fail(name);
        return;
    }

    uint8_t result[120];

    if (mm_read(new_ptr, 0, result, sizeof(result)) != sizeof(result)) {
        fail(name);
        return;
    }

    if (memcmp(original, result, sizeof(result)) != 0) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 3: Forward coalescing after shrinking.
// --------------------------------------------------
static void test_shrink_forward_coalescing(void)
{
    const char *name = "Shrink with forward coalescing";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    void *a = mm_malloc(800);
    void *b = mm_malloc(800);
    void *c = mm_malloc(800);

    if (a == NULL || b == NULL || c == NULL) {
        fail(name);
        return;
    }

    // Free the block immediately after A.
    mm_free(b);

    // Shrinking A should create a remainder next to B.
    void *new_a = mm_realloc(a, 160);

    if (new_a != a) {
        fail(name);
        return;
    }

    // This should fit into the combined remainder and B.
    void *large = mm_malloc(1000);

    if (large == NULL) {
        fail(name);
        return;
    }

    // C should still be valid.
    uint8_t value = 0x42;
    uint8_t result = 0;

    if (mm_write(c, 0, &value, 1) != 1 ||
        mm_read(c, 0, &result, 1) != 1 ||
        result != value) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 4: Reallocating to the same size.
// --------------------------------------------------
static void test_same_size(void)
{
    const char *name = "Realloc to same size";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    void *ptr = mm_malloc(200);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    void *result = mm_realloc(ptr, 200);

    if (result != ptr) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 5: Growing is not supported yet.
// --------------------------------------------------
static void test_grow_not_supported(void)
{
    const char *name = "Reject unsupported growth";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    void *ptr = mm_malloc(100);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    void *result = mm_realloc(ptr, 300);

    if (result != NULL) {
        fail(name);
        return;
    }

    // Original allocation should remain usable.
    uint8_t value = 0x55;
    uint8_t read_value = 0;

    if (mm_write(ptr, 0, &value, 1) != 1 ||
        mm_read(ptr, 0, &read_value, 1) != 1 ||
        read_value != value) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 6: NULL pointer behaves like malloc.
// --------------------------------------------------
static void test_null_pointer(void)
{
    const char *name = "NULL pointer behaves like malloc";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    void *ptr = mm_realloc(NULL, 100);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    uint8_t value = 0x77;
    uint8_t result = 0;

    if (mm_write(ptr, 0, &value, 1) != 1 ||
        mm_read(ptr, 0, &result, 1) != 1 ||
        result != value) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 7: Zero size frees the allocation.
// --------------------------------------------------
static void test_zero_size(void)
{
    const char *name = "Zero size frees allocation";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    void *ptr = mm_malloc(200);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    void *result = mm_realloc(ptr, 0);

    if (result != NULL) {
        fail(name);
        return;
    }

    // The released space should be available again.
    void *replacement = mm_malloc(200);

    if (replacement == NULL) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Test 8: Detect payload corruption.
// --------------------------------------------------
static void test_corrupted_payload(void)
{
    const char *name = "Reject corrupted payload";

    if (reset_heap() != 0) {
        fail(name);
        return;
    }

    uint8_t *ptr = mm_malloc(200);

    if (ptr == NULL) {
        fail(name);
        return;
    }

    uint8_t value = 0xAA;

    if (mm_write(ptr, 0, &value, 1) != 1) {
        fail(name);
        return;
    }

    // Directly corrupt the payload, bypassing mm_write().
    ptr[0] ^= 0xFF;

    void *result = mm_realloc(ptr, 100);

    if (result != NULL) {
        fail(name);
        return;
    }

    pass(name);
}

// --------------------------------------------------
// Run all tests.
// --------------------------------------------------
int main(void)
{
    printf("\n===== MM_REALLOC TEST SUITE =====\n\n");

    test_shrink_with_split();
    test_shrink_without_split();
    test_shrink_forward_coalescing();
    test_same_size();
    test_grow_not_supported();
    test_null_pointer();
    test_zero_size();
    test_corrupted_payload();

    printf("\n===== RESULTS =====\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed == 0 ? 0 : 1;
}
