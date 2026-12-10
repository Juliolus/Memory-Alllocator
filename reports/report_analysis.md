# Analysis
## Payload Utilisation
`BlockHeader` and `BlockFooter` are 56 and 8 bytes each. Rounded to alignment (40) this is 120 bytes total.

| Requested Size | Resultant Block Size | Payload Utilisation |
| -------------- | -------------------- | ------------------- |
| 200 bytes      | 320 bytes            | 62.5%               |
| 1150 bytes     | 1280 bytes           | 89.8%               |
| 4000 bytes     | 4120 bytes           | 97.1%               |

Although metadata reduces payload utilisation, it is required because:
* `BlockFooter` - allows coalescing to recover contiguous free space
* `BlockHeader` - stores allocation metadata for integrity checks
* `Alignment` - payload follows alignment requirements [^cppreference_alignment]

## Allocation/ Free performance

| Allocation Size          | Elapsed Time (100,000 Iterations) |
| ------------------------ | --------------------------------- |
| 200 Bytes                | 147.779 ms                        |
| 1000 Bytes               | 667.985 ms                        |
| 4000 Bytes               | 2,617.267 ms                      |
| 200 Bytes (before patch) | 93970 ms                          |

Runtime increases with payload size, because every time a block is freed, the program restores released payload bytes with the Five Byte pattern. This prevents old data remaining in memory

In initial tests, runtime was unexpectedly high due to a logic error where when coalescing, the program restored the coalesced block too instead of only the one being freed. When changed, runtime improved

## Fragmentation
External fragmentation can make it impossible for perform large allocations if many smaller blocks are freed, this was fixed through coalescing. [^illinois_malloc]

| Heap condition                 | 4000-byte allocation | Time     |
| ------------------------------ | -------------------- | -------- |
| Alternating blocks freed       | Failed               | 0.018 ms |
| All blocks freed and coalesced | Succeeded            | 0.015 ms |

After freeing, a 4000-byte allocation failed as separate blocks were too small. Through coalescing, blocks were merged allowing the allocation to go through.

## Corruption Detection
* Checksums - Checksums detect if a payload has been damaged by comparing a newly calculated checksum with the block's stored checksum [^fnv_hash]
* Metadata Validation - Headers and Footers are verified by checking if they agree on block size.
* Pointer Validation - Allocator ensures pointers target valid blocks and remain within requested payload boundaries

Before freeing/ reading/ writing, the payload and metadata must be validated. The test harnesses corruption tests (06,07,09) all passed after introducing checksum. However, through adding these checks, overhead is slightly increased