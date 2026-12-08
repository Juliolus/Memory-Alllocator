#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <string.h>

#include "allocator.h"

#define TEST_HEAP_SIZE 4096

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

static uint8_t heap[TEST_HEAP_SIZE];

static const uint8_t pattern[PATTERN_SIZE] = {
    0xA5, 0x5A, 0xC3, 0x3C, 0x96
};

// Reset the heap before each test.
static void reset_heap(void)
{
    for (size_t i = 0; i < TEST_HEAP_SIZE; i++) {
        heap[i] = pattern[i % PATTERN_SIZE];
    }

    int result = mm_init(heap, TEST_HEAP_SIZE);
    assert(result == 0);
}

// Get the header belonging to an allocated pointer.
static BlockHeader *get_header(void *ptr)
{
    size_t header_size = align_up(sizeof(BlockHeader));

    return (BlockHeader *)((uint8_t *)ptr - header_size);
}

// Get the offset of a block header relative to heap_base.
static size_t get_offset(BlockHeader *block)
{
    return (size_t)((uint8_t *)block - heap);
}

// Count the number of free blocks in the free list.
static size_t count_free_blocks(void)
{
    HeapControl *control = (HeapControl *)heap;
    size_t count = 0;
    size_t current = control->free_head;

    while (current != SIZE_MAX) {
        BlockHeader *block = (BlockHeader *)(heap + current);

        count++;
        current = block->next_free;

        assert(count < TEST_HEAP_SIZE);
    }

    return count;
}

// Find the free block at a particular offset.
static BlockHeader *find_free_block(size_t offset)
{
    HeapControl *control = (HeapControl *)heap;
    size_t current = control->free_head;

    while (current != SIZE_MAX) {
        BlockHeader *block = (BlockHeader *)(heap + current);

        if (current == offset) {
            return block;
        }

        current = block->next_free;
    }

    return NULL;
}

// Test 1: Backward coalescing.
static void test_backward_coalescing(void)
{
    printf("Test 1: Backward coalescing\n");

    reset_heap();

    void *a = mm_malloc(80);
    void *b = mm_malloc(80);

    assert(a != NULL);
    assert(b != NULL);

    BlockHeader *header_a = get_header(a);
    BlockHeader *header_b = get_header(b);

    size_t offset_a = get_offset(header_a);
    size_t size_a = header_a->block_size;
    size_t size_b = header_b->block_size;

    // Free A first, then B.
    mm_free(a);
    mm_free(b);

    // B should have merged backwards into A.
    BlockHeader *merged = find_free_block(offset_a);

    assert(merged != NULL);

    printf("A block size: %zu\n", size_a);
    printf("B block size: %zu\n", size_b);

    if (merged != NULL) {
        printf("Merged block size: %zu\n", merged->block_size);
        printf("Expected size: %zu\n", size_a + size_b);
    }
    else {
        printf("Merged block not found!\n");
    }

    printf("A offset: %zu\n", offset_a);
    printf("B offset: %zu\n", get_offset(header_b));

    printf("Initial free block size: %zu\n",
       TEST_HEAP_SIZE -
       align_up(sizeof(HeapControl)));

    printf("Final free block size: %zu\n", merged->block_size);

    assert(merged->block_size > size_a + size_b);

    // There should be only one free-list entry for the merged block
    // and the remaining unused heap space.
    assert(count_free_blocks() == 1);

    printf("  Passed\n");
}

// Test 2: Forward coalescing.
static void test_forward_coalescing(void)
{
    printf("Test 2: Forward coalescing\n");

    reset_heap();

    void *a = mm_malloc(80);
    void *b = mm_malloc(80);
    void *c = mm_malloc(80);

    assert(a != NULL && b != NULL && c != NULL);

    BlockHeader *header_a = get_header(a);
    BlockHeader *header_b = get_header(b);
    BlockHeader *header_c = get_header(c);

    size_t size_a = header_a->block_size;
    size_t size_b = header_b->block_size;

    // Free B first, then A.
    mm_free(b);
    mm_free(a);

    BlockHeader *merged = get_header(a);

    printf("A block size: %zu\n", size_a);
    printf("B block size: %zu\n", size_b);
    printf("Merged block size: %zu\n", merged->block_size);

    assert(merged->block_size == size_a + size_b);
    assert(header_c->allocated == 1);

    printf("  Passed\n");
}

// Test 3: Coalescing in both directions.
void test_both_directions(void)
{
    printf("Test 3: Coalescing in both directions\n");

    reset_heap();

    void *a = mm_malloc(80);
    void *b = mm_malloc(80);
    void *c = mm_malloc(80);
    void *d = mm_malloc(80);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    BlockHeader *header_a = get_header(a);
    BlockHeader *header_b = get_header(b);
    BlockHeader *header_c = get_header(c);
    BlockHeader *header_d = get_header(d);

    size_t size_a = header_a->block_size;
    size_t size_b = header_b->block_size;
    size_t size_c = header_c->block_size;

    size_t total_size = size_a + size_b + size_c;

    // Free A and C first, leaving B allocated.
    mm_free(a);
    mm_free(c);

    // Freeing B should merge backwards with A and forwards with C.
    mm_free(b);

    BlockHeader *merged = get_header(a);

    printf("A block size: %zu\n", size_a);
    printf("B block size: %zu\n", size_b);
    printf("C block size: %zu\n", size_c);
    printf("Merged block size: %zu\n", merged->block_size);
    printf("Expected size: %zu\n", total_size);

    assert(merged->block_size == total_size);
    assert(merged->allocated == 0);
    assert(header_d->allocated == 1);
    assert(count_free_blocks() == 2);

    printf("  Passed\n\n");
}

void test_no_coalescing(void)
{
    printf("Test 4: No coalescing with allocated neighbour\n");

    reset_heap();

    void *a = mm_malloc(80);
    void *b = mm_malloc(80);

    assert(a != NULL && b != NULL);

    BlockHeader *header_a = get_header(a);
    BlockHeader *header_b = get_header(b);

    size_t size_a = header_a->block_size;

    // Free A while B remains allocated.
    mm_free(a);

    BlockHeader *freed_a = get_header(a);

    printf("A block size: %zu\n", size_a);
    printf("Freed A block size: %zu\n", freed_a->block_size);
    printf("B allocated: %d\n", header_b->allocated);

    // A should remain its original size.
    assert(freed_a->block_size == size_a);

    // A must be free, while B must remain allocated.
    assert(freed_a->allocated == 0);
    assert(header_b->allocated == 1);

    // There should be two free blocks:
    // A and the remaining free space after B.
    assert(count_free_blocks() == 2);

    printf("  Passed\n\n");
}

int main(void)
{
    test_backward_coalescing();
    test_forward_coalescing();
    test_both_directions();
    test_no_coalescing();

    return 0;
}