# Solution Design

## Memory Structure
`HeapControl` is stored at the start of the Heap containing global allocator information.

Blocks each have a `BlockHeader` storing allocation metadata, its Payload and a `BlockFooter` that enables backwards coalescing

In the heap, blocks are physically adjacent, but free blocks are stored in a Doubly Linked Free List  using offsets as pointers to other free blocks [^illinois_malloc]

![Allocator Design](MemoryStructure.png){This is how the allocator's memory structure is designed}

## Metadata and Corruption Handling
* `HeapControl`
    * `heap_size` - For bound checks
    * `free_head` - List head, used for traversal
    * `pattern` - Five byte pattern in free blocks, used to initialise and restore memory

The pattern is found in `mm_init()` by detecting the pattern and verifying its repetition

* `BlockHeader`
    * `block_size` - block size including metadata
    * `next_free` and `prev_free` - offsets to access adjacent free blocks
    * `allocated` - identifies if block is allocated or not
    * `requested_size` - payload size, used for bounds checking
    * `checksum` - detects modifications made to payload
    * `damaged` - if a block has failed integrity checks

## Allocation and Freeing
* Allocation
    1. Traverses free list for a suitable block using first fit [^illinois_malloc]
    2. Checks if block can store payload and metadata
    3. Splits free block if there is enough space for metadata
    4. Update free list and metadata

* Freeing
    1. Validates pointer and block metadata
    2. Checksum validated before restoring pattern
    3. Adjacent free blocks are coalesced into freed block [^illinois_malloc]
    4. Update free list and metadata

# Memory Manipulation
* Reading - Copies data from a block after bound checks and checksum validation
* Writing - Writes supplied data after validation, then calculates a checksum