#include "smart_allocator.h"

#include <iomanip>
#include <sstream>

using namespace std;

string strategyName(Strategy s) {
    switch (s) {
        case Strategy::FIRST_FIT: return "First Fit";
        case Strategy::BEST_FIT:  return "Best Fit";
        case Strategy::WORST_FIT: return "Worst Fit";
    }
    return "Unknown";
}

static string oneDecimal(double value) {
    ostringstream out;
    out << fixed << setprecision(1) << value;
    return out.str();
}

int SmartAllocator::findIndex(const MemoryTable& mem, int blockId) {
    for (size_t i = 0; i < mem.blocks.size(); i++) {
        if (mem.blocks[i].id == blockId) return (int)i;
    }
    return -1;
}

int SmartAllocator::totalFree(const MemoryTable& mem) {
    int sum = 0;
    for (const MemoryBlock& b : mem.blocks)
        if (b.isFree()) sum += b.size;
    return sum;
}

int SmartAllocator::largestFree(const MemoryTable& mem) {
    int best = 0;
    for (const MemoryBlock& b : mem.blocks)
        if (b.isFree() && b.size > best) best = b.size;
    return best;
}

int SmartAllocator::freeBlockCount(const MemoryTable& mem) {
    int count = 0;
    for (const MemoryBlock& b : mem.blocks)
        if (b.isFree()) count++;
    return count;
}

// External fragmentation = how much of the free memory is NOT inside the
// largest free block. 0% means all free space is one usable piece.
double SmartAllocator::externalFragmentation(const MemoryTable& mem) {
    int freeKB = totalFree(mem);
    if (freeKB == 0) return 0.0;
    return (freeKB - largestFree(mem)) * 100.0 / freeKB;
}

// Looks at every free block that is big enough and keeps the one the
// strategy prefers. Ties go to the lower address.
int SmartAllocator::chooseHole(const MemoryTable& mem, int size, Strategy strategy,
                               int& candidates) const {
    int chosen = -1;
    candidates = 0;

    for (int i = 0; i < (int)mem.blocks.size(); i++) {
        const MemoryBlock& b = mem.blocks[i];
        if (!b.isFree() || b.size < size) continue;

        candidates++;
        if (chosen == -1) {
            chosen = i;
            continue;
        }

        const MemoryBlock& current = mem.blocks[chosen];
        if (strategy == Strategy::BEST_FIT && b.size < current.size) chosen = i;
        if (strategy == Strategy::WORST_FIT && b.size > current.size) chosen = i;
        // First Fit keeps the first one it found.
    }
    return chosen;
}

AllocationResult SmartAllocator::allocate(MemoryTable& mem, int pid, int size,
                                          Strategy strategy, long tick) const {
    AllocationResult r;
    r.pid = pid;
    r.requested = size;
    r.strategy = strategy;

    if (size <= 0) {
        r.message = "Request size must be a positive number of KB.";
        return r;
    }
    if (size > mem.totalSize) {
        r.message = "Request of " + kbStr(size) + " is bigger than the whole memory (" +
                    kbStr(mem.totalSize) + ").";
        return r;
    }

    int index = chooseHole(mem, size, strategy, r.candidates);

    if (index == -1) {
        int freeKB = totalFree(mem);
        int largest = largestFree(mem);

        if (freeKB >= size) {
            // This is the case the plan calls out: there IS enough memory,
            // it's just chopped into pieces that are each too small.
            r.fragmentationWarning = true;
            r.message = "No single free block can hold " + kbStr(size) + ".";
            r.warning = "Fragmentation: " + kbStr(freeKB) + " is free in total, but it is split into " +
                        to_string(freeBlockCount(mem)) + " pieces and the largest is only " +
                        kbStr(largest) + ".";
        } else if (freeKB == 0) {
            r.message = "Memory is completely full. There are no free blocks left.";
        } else {
            r.message = "Not enough free memory: asked for " + kbStr(size) + ", only " +
                        kbStr(freeKB) + " is free.";
        }
        return r;
    }

    MemoryBlock& hole = mem.blocks[index];
    r.holeSize = hole.size;
    r.leftover = hole.size - size;
    r.blockId = hole.id;
    r.start = hole.start;

    if (r.leftover > 0) {
        // Split: the front part goes to the process, the tail stays free.
        MemoryBlock rest(mem.nextBlockId++, hole.start + size, r.leftover);
        hole.size = size;
        mem.blocks.insert(mem.blocks.begin() + index + 1, rest);
    }

    // insert() may have moved things around, so grab the block again.
    MemoryBlock& taken = mem.blocks[index];
    taken.status = BlockStatus::ALLOCATED;
    taken.pid = pid;
    taken.allocatedAt = tick;

    r.success = true;
    r.message = "Allocated " + kbStr(size) + " in block #" + to_string(r.blockId) +
                " [" + to_string(taken.start) + " - " + to_string(taken.end()) + "]";

    // Allocation worked, but warn early if free space is getting scattered.
    int pieces = freeBlockCount(mem);
    double frag = externalFragmentation(mem);
    if (pieces >= 3 && frag >= 50.0) {
        r.warning = "Free memory is now scattered across " + to_string(pieces) +
                    " pieces (" + oneDecimal(frag) + "% fragmentation). Large requests may start failing.";
    }
    return r;
}

void SmartAllocator::mergeAround(MemoryTable& mem, int index) const {
    // Merge with the block on the right first so the index stays valid.
    if (index + 1 < (int)mem.blocks.size() && mem.blocks[index + 1].isFree()) {
        mem.blocks[index].size += mem.blocks[index + 1].size;
        mem.blocks.erase(mem.blocks.begin() + index + 1);
    }
    // Then let the left neighbour swallow this one.
    if (index > 0 && mem.blocks[index - 1].isFree()) {
        mem.blocks[index - 1].size += mem.blocks[index].size;
        mem.blocks.erase(mem.blocks.begin() + index);
    }
}

int SmartAllocator::release(MemoryTable& mem, int blockId) const {
    int index = findIndex(mem, blockId);
    if (index == -1 || mem.blocks[index].isFree()) return -1;

    MemoryBlock& b = mem.blocks[index];
    int freed = b.size;
    b.status = BlockStatus::FREE;
    b.pid = -1;
    b.allocatedAt = 0;

    mergeAround(mem, index);
    return freed;
}
