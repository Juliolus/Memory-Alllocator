
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "allocator.h"

#define PATTERN_SIZE 5

static uint8_t heap[8192];
static uint8_t small_heap[1024];

static const uint8_t pattern[PATTERN_SIZE] = {
    0xA5, 0x5A, 0xC3, 0x3C, 0x96
};

static int passed = 0;
static int failed = 0;

static void reset_heap(uint8_t *memory, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        memory[i] = pattern[i % PATTERN_SIZE];
    }

    if (mm_init(memory, size) != 0) {
        printf("Heap initialisation failed\n");
    }
}

static void check(int condition, const char *name)
{
    if (condition) {
        printf("PASS: %s\n", name);
        passed++;
    } else {
        printf("FAIL: %s\n", name);
        failed++;
    }
}

static int write_data(void *ptr, const char *data, size_t length)
{
    return mm_write(ptr, 0, data, length) == length;
}

static int check_data(void *ptr, const char *expected, size_t length)
{
    char buffer[256];

    if (length > sizeof(buffer))
        return 0;

    if (mm_read(ptr, 0, buffer, length) != length)
        return 0;

    return memcmp(buffer, expected, length) == 0;
}


// Test 1: Grow into the following free block, leaving a remainder.
static void test_grow_with_split(void)
{
    reset_heap(heap, sizeof(heap));

    void *a = mm_malloc(200);
    void *b = mm_malloc(200);
    void *c = mm_malloc(200);

    if (!a || !b || !c) {
        check(0, "Grow with split: setup");
        return;
    }

    const char data[] = "Original allocation data";

    write_data(a, data, sizeof(data));
    mm_free(b);

    void *grown = mm_realloc(a, 300);

    check(grown == a, "Grow with split: pointer unchanged");
    check(check_data(grown, data, sizeof(data)),
          "Grow with split: original data preserved");

    char extra[] = "Newly exposed space";
    check(write_data(grown, extra, sizeof(extra)),
          "Grow with split: new space writable");

    check(write_data(c, "C remains valid", 16),
          "Grow with split: following allocation remains valid");
}


// Test 2: Grow into the following free block without splitting.
static void test_grow_without_split(void)
{
    reset_heap(heap, sizeof(heap));

    void *a = mm_malloc(200);
    void *b = mm_malloc(200);

    if (!a || !b) {
        check(0, "Grow without split: setup");
        return;
    }

    const char data[] = "Keep this data";

    write_data(a, data, sizeof(data));
    mm_free(b);

    void *grown = mm_realloc(a, 380);

    check(grown == a, "Grow without split: pointer unchanged");
    check(check_data(grown, data, sizeof(data)),
          "Grow without split: original data preserved");

    char extra[] = "Additional data";
    check(write_data(grown, extra, sizeof(extra)),
          "Grow without split: new space writable");
}


// Test 3: Following block is allocated, so realloc must move.
static void test_grow_by_moving(void)
{
    reset_heap(heap, sizeof(heap));

    void *a = mm_malloc(200);
    void *b = mm_malloc(200);

    if (!a || !b) {
        check(0, "Moving growth: setup");
        return;
    }

    const char data[] = "Data that must survive moving";

    write_data(a, data, sizeof(data));

    void *grown = mm_realloc(a, 500);

    check(grown != NULL, "Moving growth: allocation succeeds");
    check(grown != a, "Moving growth: new pointer returned");

    if (grown != NULL) {
        check(check_data(grown, data, sizeof(data)),
              "Moving growth: original data preserved");

        check(write_data(grown, "New space", 10),
              "Moving growth: new space writable");

        check(write_data(b, "B is still valid", 16),
              "Moving growth: neighbouring allocation preserved");
    }
}


// Test 4: Not enough adjacent space, but replacement allocation succeeds.
static void test_grow_with_insufficient_adjacent_space(void)
{
    reset_heap(heap, sizeof(heap));

    void *a = mm_malloc(200);
    void *b = mm_malloc(200);
    void *c = mm_malloc(200);

    if (!a || !b || !c) {
        check(0, "Insufficient adjacent space: setup");
        return;
    }

    const char data[] = "Preserve this allocation";

    write_data(a, data, sizeof(data));

    mm_free(b);

    // C prevents the free block after B from being merged with A's
    // following block. The replacement allocation should use free space
    // elsewhere in the heap.
    void *grown = mm_realloc(a, 700);

    check(grown != NULL,
          "Insufficient adjacent space: replacement succeeds");

    if (grown != NULL) {
        check(grown != a,
              "Insufficient adjacent space: pointer moves");

        check(check_data(grown, data, sizeof(data)),
              "Insufficient adjacent space: data preserved");

        check(write_data(c, "C still works", 14),
              "Insufficient adjacent space: C remains valid");
    }
}


// Test 5: No room for growth, so the original allocation must survive.
static void test_grow_failure(void)
{
    reset_heap(small_heap, sizeof(small_heap));

    void *a = mm_malloc(600);

    if (!a) {
        check(0, "Failed growth: setup");
        return;
    }

    const char data[] = "Original data remains";

    write_data(a, data, sizeof(data));

    void *grown = mm_realloc(a, 900);

    check(grown == NULL, "Failed growth: returns NULL");

    check(check_data(a, data, sizeof(data)),
          "Failed growth: original data preserved");

    check(write_data(a, "Still usable", 13),
          "Failed growth: original allocation still writable");
}


int main(void)
{
    test_grow_with_split();
    test_grow_without_split();
    test_grow_by_moving();
    test_grow_with_insufficient_adjacent_space();
    test_grow_failure();

    printf("\nPassed: %d  Failed: %d\n", passed, failed);

    return failed == 0 ? 0 : 1;
}

