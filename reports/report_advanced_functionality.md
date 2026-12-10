# Advanced Functionality

## Reallocation
[^linux_realloc]
* Growing
    1. Checks if following physical block is free and large enough to grow into
    2. Delinks free block, checks if remainder can hold metadata for a valid block
    3. If splitting, restore pattern to new size and create footer. Then create and insert new free block
    4. If not splitting, update the original block's size. 
    5. Return block pointer

* Shrinking
    1. Checks for enough space to create a remainder free block by splitting
    2. If splitting, restore released payload to original pattern
    3. Update original and create new free block, insert it into free list and coalesce forward
    4. If not splitting, restore pattern until original size and update metadata
    5. Return block pointer

* Moving
    1. Allocates a second block with the new size
    2. Copy original data into the new allocation and update metadata
    3. Free original allocation after copying succeeds to preserve data in case of failure 
    4. Return pointer to new allocation

## In-place vs Moving realloc

| Growth Size (10,000 Iterations) | In-Place   | Moving     | Slower by |
| ------------------------------- | ---------- | ---------- | --------- |
| 200->400                        | 18.616 ms  | 35.041 ms  | 88.2%     |
| 200->2000                       | 78.161 ms  | 118.258 ms | 51.3%     |
| 200->4000                       | 152.012 ms | 224.123 ms | 47.4%     |

Both tests ran succesfully. From my findings, In-place is faster than Moving with an average difference of 62.3%. However, the proportion it is faster by decreases as the growth size increases with a 47.4% difference at 200->4000.

This demonstrates the relative advantage of In-Place decreases as growth size does, consistent with having to initialise/ copy larger memory blocks.

## Error Handling
`mm_realloc` passes tests including:
* Growing in place and by moving.
* Shrinking while preserving data.
* Reallocating to zero.
* NULL pointers.
* Impossible allocation sizes