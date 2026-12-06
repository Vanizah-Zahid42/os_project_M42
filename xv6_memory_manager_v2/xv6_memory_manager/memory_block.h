#ifndef MEMORY_BLOCK_H
#define MEMORY_BLOCK_H

#include <string>
#include <vector>

using namespace std;

// A block is either sitting in the free pool or handed out to a process.
enum class BlockStatus { FREE, ALLOCATED };

// One contiguous slice of simulated main memory.
// Blocks in the table always touch each other: the block after this one
// starts exactly at start + size. That makes merging and splitting simple.
struct MemoryBlock {
    int id;              // unique id, never reused, so logs stay readable
    int start;           // first KB this block covers
    int size;            // length in KB
    BlockStatus status;
    int pid;             // owning process, -1 when the block is free
    long allocatedAt;    // kernel tick at the moment it was handed out

    MemoryBlock(int blockId, int startKB, int sizeKB)
        : id(blockId), start(startKB), size(sizeKB),
          status(BlockStatus::FREE), pid(-1), allocatedAt(0) {}

    int end() const { return start + size - 1; }
    bool isFree() const { return status == BlockStatus::FREE; }
};

// The shared memory table the kernel keeps. Blocks are ordered by address.
struct MemoryTable {
    int totalSize;
    int nextBlockId;
    vector<MemoryBlock> blocks;

    explicit MemoryTable(int totalKB) : totalSize(totalKB), nextBlockId(2) {
        // At boot the whole memory is one big free block.
        blocks.push_back(MemoryBlock(1, 0, totalKB));
    }
};

inline string kbStr(int kb) { return to_string(kb) + " KB"; }

#endif
