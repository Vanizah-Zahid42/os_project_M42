#ifndef SMART_ALLOCATOR_H
#define SMART_ALLOCATOR_H

#include <string>
#include <vector>
#include "memory_block.h"

using namespace std;

// Functionality 1: Fragmentation-Aware Smart Memory Allocation

enum class Strategy { FIRST_FIT, BEST_FIT, WORST_FIT };

string strategyName(Strategy s);

// Everything the caller (and the UI) needs to explain what just happened.
struct AllocationResult {
    bool success = false;
    int pid = -1;
    int requested = 0;
    Strategy strategy = Strategy::BEST_FIT;
    int blockId = -1;
    int start = -1;
    int holeSize = 0;       // size of the free block the allocator picked
    int leftover = 0;       // space split off and returned to the free pool
    int candidates = 0;     // how many free blocks were big enough
    bool fragmentationWarning = false;
    string message;
    string warning;
};

// The allocator holds no state of its own. It works on whatever table it
// is given, which lets the analyzer replay the same requests on a scratch
// copy of memory to compare strategies.
class SmartAllocator {
public:
    AllocationResult allocate(MemoryTable& mem, int pid, int size,
                              Strategy strategy, long tick) const;

    // Frees a block and merges it with free neighbours.
    // Returns the number of KB freed, or -1 if the block can't be freed.
    int release(MemoryTable& mem, int blockId) const;

    static int totalFree(const MemoryTable& mem);
    static int largestFree(const MemoryTable& mem);
    static int freeBlockCount(const MemoryTable& mem);
    static double externalFragmentation(const MemoryTable& mem);
    static int findIndex(const MemoryTable& mem, int blockId);

private:
    int chooseHole(const MemoryTable& mem, int size, Strategy strategy,
                   int& candidates) const;
    void mergeAround(MemoryTable& mem, int index) const;
};

#endif
