#include "allocator.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>

static uint8_t *heap_base = NULL;
static size_t total_heap_size = 0;

// HELPER FUNCTIONS
// Rounds size up to the next multiple of alignment, unless it is already a multiple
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

// Checksums are calculated using the data itself and recalculated at different points to see if the data has been unknowingly changed, which can be because of corruption
static uint64_t calculate_checksum(const uint8_t *data, size_t len)
{
    uint64_t hash = UINT64_C(14695981039346656037);

    for (size_t i = 0; i < len; i++)
    {
        hash ^= data[i];
        hash *= UINT64_C(1099511628211);
    }

    return hash;
}

// Creates the Footer of each block, which stores the size of the Block for use in Backwards Coalescing
static void write_footer(size_t block_offset, BlockHeader *block)
{
    size_t footer_offset = block_offset + block->block_size - sizeof(BlockFooter);

    BlockFooter *footer =
        (BlockFooter *)(heap_base + footer_offset);

    footer->block_size = block->block_size;
}

// Metadata Validation involving the Header and Footer (checksum is separate)
static BlockHeader *get_valid_block(void *ptr)
{
    if (heap_base == NULL || ptr == NULL)
        return NULL;

    uintptr_t heap_address = (uintptr_t)heap_base;
    uintptr_t ptr_address = (uintptr_t)ptr;

    if (ptr_address < heap_address ||
        ptr_address >= heap_address + total_heap_size)
        return NULL;

    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));
    size_t control_size = align_up(sizeof(HeapControl));

    size_t current = control_size;

    while (current < total_heap_size)
    {
        if (current > total_heap_size ||
            header_size > total_heap_size - current)
            return NULL;

        BlockHeader *block = (BlockHeader *)(heap_base + current);

        //printf("Block offset: %zu\n", current);
        //printf("Block size: %zu\n", block->block_size);
        //printf("Allocated: %d\n", block->allocated);
        //printf("Damaged: %d\n", block->damaged);

        if (block->block_size < header_size + footer_size ||
            block->block_size % ALIGNMENT != 0 ||
            block->block_size > total_heap_size - current)
            return NULL;

        size_t footer_offset = current + (block->block_size) - sizeof(BlockFooter);
        BlockFooter *footer = (BlockFooter *)(heap_base + footer_offset);

        //printf("Footer size: %zu\n", footer->block_size);

        if (block->block_size != footer->block_size){
            return NULL;
        }

        uint8_t *payload = heap_base + current + header_size;

        if ((uintptr_t)payload == ptr_address)
        {
            if (block->allocated != 1 || block->damaged != 0)
                return NULL;

            if (block->requested_size == 0 ||
                block->requested_size > block->block_size - header_size - footer_size)
                return NULL;

            return block;
        }

        current += block->block_size;
    }

    return NULL;
}

// Checks if an offset points to a valid memory location
static int valid_block_at(size_t offset)
{
    if (heap_base == NULL)
        return 0;

    size_t control_size = align_up(sizeof(HeapControl));
    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));

    // Check that the offset is inside the block region.
    if (offset < control_size ||
        offset >= total_heap_size ||
        offset % ALIGNMENT != 0)
        return 0;

    // Ensure there is enough room for the header.
    if (header_size > total_heap_size - offset)
        return 0;

    BlockHeader *block = (BlockHeader *)(heap_base + offset);

    // Validate the block size.
    if (block->block_size < header_size + footer_size + ALIGNMENT ||
        block->block_size % ALIGNMENT != 0 ||
        block->block_size > total_heap_size - offset)
        return 0;

    // Locate and validate the footer.
    size_t footer_offset = offset + block->block_size - sizeof(BlockFooter);

    BlockFooter *footer = (BlockFooter *)(heap_base + footer_offset);

    if (footer->block_size != block->block_size)
        return 0;

    return 1;
}

static int valid_free_link(size_t offset, size_t expected_offset, int check_next)
{
    if (offset == SIZE_MAX)
        return 1;

    if (!valid_block_at(offset))
        return 0;

    BlockHeader *neighbour = (BlockHeader *)(heap_base + offset);

    if (neighbour->allocated != 0 || neighbour->damaged != 0)
        return 0;

    if (check_next)
        return neighbour->next_free == expected_offset;

    return neighbour->prev_free == expected_offset;
}

// Forward Coalescing function, here as it is used in both mm_realloc() and mm_free()
static void coalesce_forward(size_t block_offset)
{
    HeapControl *control = (HeapControl *)heap_base;

    // Validate the current block.
    if (!valid_block_at(block_offset))
        return;

    BlockHeader *block =
        (BlockHeader *)(heap_base + block_offset);
    
    if (block->allocated != 0 || block->damaged != 0)
        return;

    size_t next_offset = block_offset + block->block_size;

    if (next_offset >= total_heap_size || !valid_block_at(next_offset))
        return;

    BlockHeader *next_block = (BlockHeader *)(heap_base + next_offset);

    if (next_block->allocated == 0 &&
        next_block->damaged == 0) {
        // Next block is free and is to be merged, delink the next block
        size_t previous_free = next_block->prev_free;
        size_t following_free = next_block->next_free;

        // Links must be valid before merging
        if (valid_free_link(next_block->prev_free, next_offset, 1) &&
            valid_free_link(next_block->next_free, next_offset, 0) &&
            (previous_free != SIZE_MAX || control->free_head == next_offset)){
                    
            // Delinking from free list
            if (previous_free != SIZE_MAX){
                BlockHeader *previous = (BlockHeader *)(heap_base + previous_free);

                previous->next_free = following_free;
            }
            else{
                control->free_head = following_free;
            }

            if (following_free != SIZE_MAX){
                BlockHeader *following = (BlockHeader *)(heap_base + following_free);

                following->prev_free = previous_free;
            }

            // Merging the sizes, in this case the offset goes unchanged.
            block->block_size += next_block->block_size;

            // Write footer
            write_footer(block_offset, block);
        }
    }
}

// MAIN FUNCTIONS
int mm_init(uint8_t *heap, size_t heap_size)
{
    if (heap == NULL || heap_size < PATTERN_SIZE){
        printf("Failure 1: invalid heap\n");
        return -1;
    }

    // Copies the initial PATTERN_SIZE bytes, which define the expected repeating pattern.
    uint8_t pattern[PATTERN_SIZE];

    for (size_t i = 0; i < PATTERN_SIZE; i++) {
        pattern[i] = heap[i];
    }

    // Verifies the pattern repeats
    for (size_t i = 0; i < heap_size; i++) {
        if (heap[i] != pattern[i % PATTERN_SIZE]) {
            printf("Failure 2: pattern mismatch at byte %zu\n", i);
            return -1;
        }
    }

    // Calculates size required for metadata (control), exits if control is bigger than heap, or if there is not enough space for the header + footer
    size_t control_size = align_up(sizeof(HeapControl));
    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));

    if (control_size > heap_size ||
        header_size > heap_size - control_size) {
        printf("Failure 3: metadata too large\n");
        return -1;
    }

    size_t available = heap_size - control_size;
    available -= available % ALIGNMENT;

    if (available < header_size + footer_size + ALIGNMENT){
        printf("Failure 4: insufficient available space\n");
        return -1;
    }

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
    first->requested_size = 0;
    first->damaged = 0;
    first->checksum = 0;

    write_footer(control_size, first);

    return 0;
}

void *mm_malloc(size_t size)
{
    // Reject zero-sized requests.
    if (size == 0)
        return NULL;

    // Calculate the aligned payload size.

    size_t payload_size = align_up(size);

    if (payload_size == SIZE_MAX)
        return NULL;

    // Calculate the total required block size.

    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));

    if (header_size == SIZE_MAX || footer_size == SIZE_MAX || payload_size > SIZE_MAX - header_size - footer_size)
        return NULL;

    size_t required_size = header_size + footer_size + payload_size;

    // Get the HeapControl structure.

    if (heap_base == NULL || size == 0)
        return NULL;

    HeapControl *control = (HeapControl *)heap_base;

    // Traverse the free list using first-fit, Validate metadata before trusting it.

    size_t current = control->free_head;

    BlockHeader *block = NULL;

    while (current != SIZE_MAX)
    {
        if (current > total_heap_size || header_size > total_heap_size - current)
            return NULL;

        block = (BlockHeader *)(heap_base + current);

        if (block->allocated != 0 ||
            block->block_size < header_size ||
            block->block_size > total_heap_size - current ||
            block->block_size % ALIGNMENT != 0)
        {
            return NULL;
        }

        if (block->block_size >= required_size)
        {
            break;
        }

        if (block->next_free != SIZE_MAX &&
            (block->next_free >= total_heap_size ||
            block->next_free % ALIGNMENT != 0))
        {
           return NULL;
        }

        current = block->next_free;

    }
    // If no suitable block exists, return NULL.

    if (current == SIZE_MAX)
    {
        return NULL;
    }

    // Determine whether the block can be split, if so, create a new free block.

    // Save original values
    size_t original_size = block->block_size;

    size_t previous_offset = block->prev_free;
    size_t next_offset = block->next_free;

    size_t remaining_size = original_size - required_size;

    if (remaining_size >= header_size + footer_size + ALIGNMENT)
    {
        size_t new_offset = current + required_size;

        BlockHeader *new_block = (BlockHeader *)(heap_base + new_offset);

        new_block->block_size = remaining_size;
        new_block->allocated = 0;
        new_block->requested_size = 0;

        new_block->checksum = 0;
        new_block->damaged = 0;

        new_block->next_free = next_offset;
        new_block->prev_free = previous_offset;

        if (previous_offset == SIZE_MAX){
            control->free_head = new_offset;
        }
        else{
            BlockHeader *previous = (BlockHeader *)(heap_base + previous_offset);

            previous->next_free = new_offset;
        }

        if (next_offset != SIZE_MAX){
            BlockHeader *next = (BlockHeader *)(heap_base + next_offset);

            next->prev_free = new_offset;
        }

        // Shrink the original block to the allocated size.
        block->block_size = required_size;

        write_footer(current, block);

        write_footer(new_offset, new_block);
    }
    else
    {
        // No split: remove the entire block from the free list.
        if (previous_offset == SIZE_MAX){
            control->free_head = next_offset;
        }
        else{
            BlockHeader *previous = (BlockHeader *)(heap_base + previous_offset);

            previous->next_free = next_offset;
        }

        if (next_offset != SIZE_MAX)
        {
            BlockHeader *next =
                (BlockHeader *)(heap_base + next_offset);

            next->prev_free = previous_offset;
        }

        write_footer(current, block);
    }

    // Mark the selected block as allocated and store the original requested size.

    block->allocated=1;
    block->requested_size=size;

    block->next_free = SIZE_MAX;
    block->prev_free = SIZE_MAX;

    block->checksum = calculate_checksum(heap_base + current + header_size, size);
    block->damaged = 0;

    // Return the address of the payload.

    return heap_base + current + header_size;
}

void *mm_realloc(void *ptr, size_t new_size)
{
    // Validation for inputs
    if (heap_base == NULL)
        return NULL;

    if (ptr == NULL)
        return mm_malloc(new_size);

    if (new_size == 0) {
        mm_free(ptr);
        return NULL;
    }

    // Checks if the pointer points towards a valid location
    BlockHeader *block = get_valid_block(ptr);

    if (block == NULL)
        return NULL;

    if (block->checksum != calculate_checksum(
        (uint8_t *)ptr, block->requested_size))
    {
        block->damaged = 1;
        return NULL;
    }

    if (new_size == block->requested_size)
        return ptr;

    HeapControl *control = (HeapControl *)heap_base;

    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));
    size_t new_payload_size = align_up(new_size);

    if (new_payload_size == SIZE_MAX ||
    new_payload_size > SIZE_MAX - header_size - footer_size)
        return NULL;

    size_t new_block_size = new_payload_size + footer_size + header_size;

    size_t old_block_size = block->block_size;
    size_t old_requested_size = block->requested_size;

    size_t block_offset = (uint8_t *)block - heap_base;

    if (new_block_size > old_block_size){// Grow in Place: If the following block is free, absorb part or all of it if large enough

        size_t next_offset = block_offset + block->block_size;

        if (next_offset < total_heap_size &&
        valid_block_at(next_offset)) {

            BlockHeader *next_block = (BlockHeader *)(heap_base + next_offset);

            if (next_block->allocated == 0 && next_block->damaged == 0) 
            {
                size_t combined_size = block->block_size + next_block->block_size;

                if (combined_size >= new_block_size) {

                    // Unlink the next free block
                    size_t previous_free = next_block->prev_free;
                    size_t following_free = next_block->next_free;

                    // Links must be valid before merging
                    if (valid_free_link(next_block->prev_free, next_offset, 1) &&
                        valid_free_link(next_block->next_free, next_offset, 0) &&
                        (previous_free != SIZE_MAX || control->free_head == next_offset)){
                    
                        // Delinking from free list
                        if (previous_free != SIZE_MAX){
                            BlockHeader *previous = (BlockHeader *)(heap_base + previous_free);

                            previous->next_free = following_free;
                        }
                        else{
                            control->free_head = following_free;
                        }

                        if (following_free != SIZE_MAX){
                            BlockHeader *following = (BlockHeader *)(heap_base + following_free);

                            following->prev_free = previous_free;
                        }
                    }

                    if (combined_size - new_block_size >= header_size + footer_size + ALIGNMENT){
                        // Split

                        block->block_size = new_block_size;
                        block->requested_size = new_size;

                        for (size_t i = old_requested_size; i < new_size; i++) {
                            ((uint8_t *)ptr)[i] = control->pattern[((size_t)((uint8_t *)ptr - heap_base) + i)% PATTERN_SIZE];
                        }

                        block->checksum = calculate_checksum(
                            (uint8_t *)ptr, new_size
                        );

                        write_footer(block_offset, block);

                        size_t new_offset = block_offset + new_block_size;
                        size_t remainder_size = combined_size - new_block_size;

                        BlockHeader *new_block = (BlockHeader *)(heap_base + new_offset);

                        new_block->block_size = remainder_size;
                        new_block->allocated = 0;
                        new_block->requested_size = 0;
                        new_block->checksum = 0;
                        new_block->damaged = 0;

                        write_footer(new_offset, new_block);

                        // Insert new free block into free list
                        new_block->prev_free = SIZE_MAX;
                        new_block->next_free = control->free_head;

                        if (control->free_head != SIZE_MAX) {
                            BlockHeader *old_head = (BlockHeader *)(heap_base + control->free_head);

                            old_head->prev_free = new_offset;
                        }

                        control->free_head = new_offset;

                        coalesce_forward(new_offset);
                    }
                    else{
                        // No Split, simply update the original block's size
                        block->block_size = combined_size;
                        block->requested_size = new_size;

                        for (size_t i = old_requested_size; i < new_size; i++) {
                            ((uint8_t *)ptr)[i] = control->pattern[((size_t)((uint8_t *)ptr - heap_base) + i)% PATTERN_SIZE];
                        }

                        block->checksum = calculate_checksum(
                            (uint8_t *)ptr, new_size
                        );

                        write_footer(block_offset, block);
                    }
                    return ptr;
                    
                }
            }
        }        
    }
    else if (new_block_size < old_block_size){// Shrink - reduce block size and create a remainder free block if there is enough space
        size_t remainder_size = old_block_size - new_block_size;

        if (remainder_size >= header_size + footer_size + ALIGNMENT){ 
            // Overwrite payload bytes with repeating pattern
            uint8_t *payload = (uint8_t *)ptr;

            for (size_t i = new_size; i < block->requested_size; i++)
            {
                payload[i] = control->pattern[((size_t)(payload - heap_base) + i) % PATTERN_SIZE];
            }

            // Update the old block
            block->block_size = new_block_size;
            block->requested_size = new_size;

            block->checksum = calculate_checksum(
                (uint8_t *)ptr, new_size
            );

            write_footer(block_offset, block);

            // Create new free block
            size_t new_offset = block_offset + new_block_size;

            BlockHeader *new_block = (BlockHeader *)(heap_base + new_offset);

            new_block->block_size = remainder_size;
            new_block->allocated = 0;
            new_block->requested_size = 0;
            new_block->checksum = 0;
            new_block->damaged = 0;

            write_footer(new_offset, new_block);

            // Insert new free block into free list
            new_block->prev_free = SIZE_MAX;
            new_block->next_free = control->free_head;

            if (control->free_head != SIZE_MAX) {
                BlockHeader *old_head = (BlockHeader *)(heap_base + control->free_head);

                old_head->prev_free = new_offset;
            }

            control->free_head = new_offset;

            coalesce_forward(new_offset);
        }
        else {
            // No split: keep the original physical block size.
            uint8_t *payload = (uint8_t *)ptr;

            for (size_t i = new_size; i < block->requested_size; i++) {
                payload[i] = control->pattern[
                    ((size_t)(payload - heap_base) + i) % PATTERN_SIZE
                ];
            }

            block->requested_size = new_size;

            block->checksum = calculate_checksum(payload, new_size);
        }
        return ptr;
    }

    // (Not implemented yet) Move: Allocate a new block, copy existing data and then release the original
    void *new_ptr = mm_malloc(new_size);

    if (new_ptr == NULL)
        return NULL;

    // Copy the original data into the new allocation.
    memcpy(new_ptr, ptr, old_requested_size);

    // Update the new block's checksum after changing its payload.
    BlockHeader *new_block = get_valid_block(new_ptr);

    if (new_block == NULL) {
        mm_free(new_ptr);
        return NULL;
    }

    new_block->checksum = calculate_checksum(
        (const uint8_t *)new_ptr,
        new_size
    );

    // Only free the original allocation after copying succeeds.
    mm_free(ptr);

    return new_ptr;
}

void mm_free(void *ptr){
    if (ptr == NULL || heap_base == NULL) // Validate the argument and global variable
        return;

    HeapControl *control = (HeapControl *)heap_base; // Get HeapControl

    // Find the Block using supplied pointer + validation
    size_t header_size = align_up(sizeof(BlockHeader));
    size_t footer_size = align_up(sizeof(BlockFooter));
    size_t first_block_offset = align_up(sizeof(HeapControl));

    uintptr_t heap_address = (uintptr_t)heap_base;
    uintptr_t ptr_address = (uintptr_t)ptr;

    if (ptr_address < heap_address || ptr_address >= heap_address + total_heap_size)
        return;

    size_t block_offset = (size_t)(ptr_address - heap_address) - header_size;

    if (block_offset < first_block_offset ||
        block_offset % ALIGNMENT != 0)
        return;

    BlockHeader *block = get_valid_block(ptr);

    if (block == NULL){
        return;
    }

    if (block->checksum != calculate_checksum(
            (uint8_t *)ptr, block->requested_size))
    {
        block->damaged = 1;
        return;
    }

    // Mark the block as free
    block->allocated = 0;
    block->requested_size = 0;

    // Backwards Coalescing
    if (block_offset > first_block_offset){

        // Attempts to find the footer of the previous block
        BlockFooter *previous_footer = (BlockFooter *)(heap_base + block_offset - sizeof(BlockFooter));

        // Takes the size of the previous block from the footer
        size_t previous_size = previous_footer->block_size;

        if (previous_size >= header_size + footer_size + ALIGNMENT &&
            previous_size % ALIGNMENT == 0 &&
            previous_size <= block_offset - first_block_offset){
            
            // Calculate where previous block starts
            size_t previous_offset = block_offset - previous_size;

            if (valid_block_at(previous_offset)){
                BlockHeader *previous = (BlockHeader *)(heap_base + previous_offset);

                // Coalesce after verifications and if the previous block is free
                if (previous->block_size == previous_size && 
                    previous->allocated == 0 &&
                    previous->damaged == 0){
                    
                    // Links must be valid before merging
                    if (valid_free_link(previous->prev_free, previous_offset, 1) &&
                        valid_free_link(previous->next_free, previous_offset, 0)){
                        // Delinking the block to-be-merged
                        if (previous->prev_free == SIZE_MAX){ 
                            control->free_head = previous->next_free;
                        }
                        else{ 
                            BlockHeader *preceding = (BlockHeader *)(heap_base + previous->prev_free);
                            preceding->next_free = previous->next_free;
                        }
                        if (previous->next_free != SIZE_MAX){ 
                            BlockHeader *after = (BlockHeader *)(heap_base + previous->next_free);

                            after->prev_free = previous->prev_free;
                        }

                        // Merge the previous block with the current block
                        previous->block_size += block->block_size;

                        // The merged block now starts at the previous block's offset
                        block = previous;
                        block_offset = previous_offset;

                        // Write a new footer for the merged block
                        write_footer(block_offset, block);
                    }
                }
            }
        }
    }

    // Forward Coalescing
    coalesce_forward(block_offset);

    // Overwrite what was in the data block with the 5 byte pattern
    size_t payload_capacity = block->block_size - header_size - footer_size;
    uint8_t *payload = heap_base + block_offset + header_size;

    for (size_t i = 0; i < payload_capacity; i++)
    {
        payload[i] = control->pattern[i % PATTERN_SIZE];
    }

    // Insert the new free block at the start of the linked list
    block->prev_free = SIZE_MAX;
    block->next_free = control->free_head;

    // Updates the original head of the linked lists previous pointer
    if (control->free_head != SIZE_MAX) {
        BlockHeader *old_head = (BlockHeader *)(heap_base + control->free_head);

        old_head->prev_free = block_offset;
    }

    control->free_head = block_offset;
}

size_t mm_read(void *ptr, size_t offset, void *buf, size_t len){
    if (ptr == NULL || buf == NULL || len == 0)
        return 0;

    BlockHeader *block = get_valid_block(ptr);

    if (block == NULL)
        return 0;

    if (offset > block->requested_size ||
        len > block->requested_size - offset)
        return 0;

    if (block->checksum != calculate_checksum((uint8_t *)ptr, block->requested_size)){
        block->damaged = 1;
        return 0;
    }

    memcpy(buf, (uint8_t *)ptr + offset, len);

    return len;
}

size_t mm_write(void *ptr, size_t offset, const void *src, size_t len){
    if (ptr == NULL || src == NULL || len == 0)
        return 0;

    BlockHeader *block = get_valid_block(ptr);

    if (block == NULL)
        return 0;

    if (offset > block->requested_size ||
        len > block->requested_size - offset)
        return 0;

    if (block->checksum != calculate_checksum((uint8_t *)ptr, block->requested_size)){
        block->damaged = 1;
        return 0;
    }

    memcpy((uint8_t *)ptr + offset, src, len);

    block->checksum = calculate_checksum((uint8_t *)ptr, block->requested_size);

    return len;
}