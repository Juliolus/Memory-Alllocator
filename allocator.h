#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#define ALIGNMENT 40
#define PATTERN_SIZE 5

#include <stddef.h>
#include <stdint.h>

// Move back after done testing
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
    uint64_t checksum;
    int damaged;
} BlockHeader;

typedef struct {
    size_t block_size;
} BlockFooter;

int mm_init(uint8_t *heap, size_t heap_size);
void *mm_malloc(size_t size);
void *mm_realloc(void *ptr, size_t new_size);
size_t mm_read(void *ptr, size_t offset, void *buf, size_t len);
size_t mm_write(void *ptr, size_t offset, const void *src, size_t len);
void mm_free(void *ptr);

#endif
