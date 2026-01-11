# Custom Coalescing Heap Allocator (C)

A lightweight, First-Fit memory allocator implementation in C. This project mimics the behavior of the FreeRTOS `heap_4` scheme, featuring dynamic allocation, deallocation, and automatic **memory coalescing** (merging adjacent free blocks) to prevent fragmentation.

## Features

* **First-Fit Algorithm:** Efficiently finds the first available block that satisfies the request.
* **Memory Coalescing:** Automatically merges adjacent free blocks upon deallocation. This allows the heap to recover from fragmentation and re-allocate large blocks after smaller ones are freed.
* **Alignment Safety:** All allocations are automatically aligned to 8-byte boundaries, ensuring safety on 32-bit and 64-bit architectures.
* **No External Dependencies:** Uses a static `uint8_t` array as the heap source. Does not rely on system `malloc`/`free`.

## How It Works

### The Data Structure
The allocator uses a **Singly Linked List** embedded directly into the free memory blocks. Every free block starts with a hidden header:

```c
typedef struct BlockLock
{
    size_t xSize;                       // Size of the block
    struct BlockLock *pxNextFreeBlock;  // Pointer to the next free block
} BlockLock_t;