#include <stdio.h>
#include <stdint.h>
#include <string.h>

/**
 * @brief Total size of the heap memory in bytes.
 * Defines the static array size used for dynamic allocation.
 */
#define HEAP_SIZE 1024

/**
 * @brief Header structure for memory blocks in the heap.
 * * This structure sits at the beginning of every free block. It serves two purposes:
 * 1. It tracks the size of the block so we know how much memory is available.
 * 2. It acts as a node in the linked list, pointing to the next free block.
 * * @note This header is hidden from the user. The pointer returned to the user
 * points to the memory immediately *after* this structure.
 */
typedef struct BlockLock
{
    size_t xSize;                       /**< Total size of the block in bytes (including this header). */
    struct BlockLock *pxNextFreeBlock;  /**< Pointer to the next block in the free list, or NULL if end of list. */
} BlockLock_t;

/**
 * @brief The heap memory arena.
 * Statically allocated array that provides the raw bytes for the allocator.
 * Using uint8_t allows for precise byte-level pointer arithmetic.
 */
static uint8_t ucHeap[HEAP_SIZE];

/**
 * @brief The "Anchor" or "Start" of the free list.
 * * This is a permanent structure that points to the first actual free block
 * in the heap. It simplifies the linked list logic so we don't have to handle
 * a NULL head pointer separately.
 */
static BlockLock_t xStart;

/**
 * @brief Initializes the heap structure and the free list.
 * * This function must be called before any xMalloc calls. It sets up:
 * 1. The initial large free block covering the entire heap array.
 * 2. The Sentinel block at the end of the array to mark the limit.
 * 3. The xStart anchor pointing to the first free block.
 */
void ucHeapInit()
{
    // Point the first free block to the start of our heap array
    BlockLock_t *pxFirstFreeBlock = (BlockLock_t *)ucHeap;

    // Calculate the size of the initial block.
    // We subtract sizeof(BlockLock_t) to reserve space for the Sentinel at the very end.
    pxFirstFreeBlock->xSize = HEAP_SIZE - sizeof(BlockLock_t);

    // Create the Sentinel block at the end of the heap.
    // The Sentinel acts as a "stop sign" for our iteration loops.
    BlockLock_t *pxSentinal = (BlockLock_t *)(ucHeap + (HEAP_SIZE - sizeof(BlockLock_t)));

    // Mark the Sentinel size as 0 and its next pointer as NULL (end of list)
    pxSentinal->xSize = 0;
    pxSentinal->pxNextFreeBlock = NULL;

    // Link the first block to the Sentinel
    pxFirstFreeBlock->pxNextFreeBlock = pxSentinal;

    // Initialize the Start anchor to point to our first free block
    xStart.pxNextFreeBlock = pxFirstFreeBlock;
    xStart.xSize = 0;
}

/**
 * @brief Allocates a block of memory of the specified size.
 * * This function uses a "First Fit" algorithm to find the first free block
 * large enough to satisfy the request. It also handles:
 * - Alignment (rounding size up to the nearest multiple of 8).
 * - Splitting (chopping a large free block into an allocated part and a smaller free remainder).
 * * @param xRequiredSize The size of the memory buffer requested by the user (in bytes).
 * @return void* Pointer to the allocated memory, or NULL if no sufficient block was found.
 */
void *xMalloc(size_t xRequiredSize)
{
    BlockLock_t *xPreviousBlock = &xStart;
    BlockLock_t *xBlock = xStart.pxNextFreeBlock;
    void *pvReturn = NULL; // Initialize to NULL

    // Align the requested size:
    // 1. Add header size.
    // 2. Add alignment constant (7) to ensure we can round up.
    // 3. Mask off the lower bits to snap to the nearest 8-byte boundary.
    size_t xTotalCalculatedSize = (xRequiredSize + sizeof(BlockLock_t) + 7U) & ~(0x7);

    // Search Loop:
    // Iterate until we hit the end (Sentinel) or find a block big enough.
    while ((xBlock->pxNextFreeBlock != NULL) && (xBlock->xSize < xTotalCalculatedSize))
    {
        xPreviousBlock = xBlock;
        xBlock = xBlock->pxNextFreeBlock;
    }

    // Did we find a valid block? (If pxNextFreeBlock is NULL, we hit the Sentinel)
    if (xBlock->pxNextFreeBlock != NULL)
    {
        // 1. Unhook the block from the free list
        xPreviousBlock->pxNextFreeBlock = xBlock->pxNextFreeBlock;
        xBlock->pxNextFreeBlock = NULL;

        // 2. Splitting Logic
        // Check if the remaining space is large enough to form a new useful block.
        size_t xRemainingSize = xBlock->xSize - xTotalCalculatedSize;
        if (xRemainingSize > sizeof(BlockLock_t))
        {
            // Calculate the address of the new "leftover" block
            BlockLock_t *pxNewBlock = (BlockLock_t *)((uint8_t *)xBlock + xTotalCalculatedSize);
            pxNewBlock->xSize = xRemainingSize;

            // Insert the remainder back into the free list (at the same position)
            pxNewBlock->pxNextFreeBlock = xPreviousBlock->pxNextFreeBlock;
            xPreviousBlock->pxNextFreeBlock = pxNewBlock;

            // Update the allocated block's size to what we actually took
            xBlock->xSize = xTotalCalculatedSize;
        }

        // 3. Calculate the return pointer
        // Return the address immediately AFTER the header structure.
        pvReturn = (void *)(xBlock + 1);
    }

    return pvReturn;
}

/**
 * @brief Frees a previously allocated block of memory.
 * * This function returns the memory to the free list and performs "Coalescing".
 * It merges adjacent free blocks to prevent fragmentation.
 * * @param pAllocatedMem Pointer to the memory to free (must be a pointer returned by xMalloc).
 */
void xFree(void *pAllocatedMem)
{
    // Safety check: Don't try to free a NULL pointer
    if (pAllocatedMem == NULL) return;

    // 0. Backtrack from the user pointer to the hidden header
    BlockLock_t *pAllocatedBlock = ((BlockLock_t *)pAllocatedMem) - 1;

    // 1. Find Insertion Point
    // The free list is sorted by address. We look for the block immediately "to the left".
    BlockLock_t *pIterator = &xStart;
    while (pIterator->pxNextFreeBlock < pAllocatedBlock)
    {
        pIterator = pIterator->pxNextFreeBlock;
    }

    // 2. Link the block into the list
    // Insert 'pAllocatedBlock' between 'pIterator' and 'pIterator->next'
    pAllocatedBlock->pxNextFreeBlock = pIterator->pxNextFreeBlock;
    pIterator->pxNextFreeBlock = pAllocatedBlock;

    // 3. Merge Left (Iterator + Allocated)
    // Check if the end of pIterator touches the start of pAllocatedBlock
    if ((((uint8_t *)pIterator) + pIterator->xSize) == (uint8_t *)pAllocatedBlock)
    {
        pIterator->pxNextFreeBlock = pAllocatedBlock->pxNextFreeBlock;
        pIterator->xSize += pAllocatedBlock->xSize;

        // CRITICAL UPDATE: Our working block is now the merged block (pIterator)
        pAllocatedBlock = pIterator;
    }

    // 4. Merge Right (Allocated + Next)
    // Check if the end of pAllocatedBlock touches the start of the Next block
    if ((((uint8_t *)pAllocatedBlock) + pAllocatedBlock->xSize) == (uint8_t *)pAllocatedBlock->pxNextFreeBlock)
    {
        // Add the next block's size to ours
        pAllocatedBlock->xSize += pAllocatedBlock->pxNextFreeBlock->xSize;

        // Remove the next block from the list (skip over it)
        pAllocatedBlock->pxNextFreeBlock = pAllocatedBlock->pxNextFreeBlock->pxNextFreeBlock;
    }
}

int main()
{
    // A. Initialize the Heap
    printf("Initializing Heap...\n");
    ucHeapInit();

    // B. Test Allocation 1 (Integers)
    printf("Requesting memory for 3 integers (12 bytes)...\n");
    int *pInts = (int *)xMalloc(3 * sizeof(int));

    if (pInts != NULL)
    {
        pInts[0] = 10;
        pInts[1] = 20;
        pInts[2] = 30;
        printf("Alloc 1 Success! Address: %p | Values: %d, %d, %d\n", pInts, pInts[0], pInts[1], pInts[2]);
    }
    else
    {
        printf("Alloc 1 Failed!\n");
    }

    // C. Free the memory (should coalesce back into the main block)
    printf("Freeing Allocation 1...\n");
    xFree(pInts);

    // D. Test Allocation 2 (Almost Full Heap)
    // This proves that xFree successfully merged the blocks back together.
    printf("Requesting large block (992 bytes)...\n");
    char *pChar = (char *)xMalloc(992);
    if (pChar != NULL)
    {
        printf("Allocation 2 Succeeded! Coalescing worked.\n");
    }
    else
    {
        printf("Allocation 2 Failed! Fragmentation issue?\n");
    }

    return 0;
}