#include "memory_manager.h"

using namespace std;

MemoryManager::MemoryManager(int totalKB, Strategy strategy, ActivityLog& log)
    : table_(totalKB), strategy_(strategy), log_(log),
      requestCounter_(0), successes_(0), failures_(0) {}

void MemoryManager::setStrategy(Strategy s) {
    if (s == strategy_) return;
    log_.add("CONFIG", "Allocation strategy changed from " + strategyName(strategy_) +
                       " to " + strategyName(s));
    strategy_ = s;
}

AllocationResult MemoryManager::allocate(int pid, int size) {
    if (size <= 0) {
        // Bad input is rejected here and doesn't count as a real request.
        AllocationResult bad;
        bad.pid = pid;
        bad.requested = size;
        bad.strategy = strategy_;
        bad.message = "Request size must be a positive number of KB.";
        return bad;
    }

    int requestIndex = requestCounter_++;
    events_.push_back({MemoryEvent::ALLOC, pid, size, requestIndex});

    AllocationResult result = allocator_.allocate(table_, pid, size, strategy_, log_.now());

    AllocationRecord rec;
    rec.tick = log_.now();
    rec.pid = pid;
    rec.size = size;
    rec.success = result.success;
    rec.strategy = strategy_;
    rec.blockId = result.blockId;
    rec.leftover = result.leftover;
    rec.fragmentationWarning = result.fragmentationWarning;
    history_.push_back(rec);

    if (result.success) {
        successes_++;
        blockRequest_[result.blockId] = requestIndex;
        log_.add("ALLOC", "PID " + to_string(pid) + " got " + kbStr(size) + " in block #" +
                          to_string(result.blockId) + " (" + strategyName(strategy_) + ", " +
                          kbStr(result.leftover) + " left over)");
        if (!result.warning.empty()) log_.add("WARN", result.warning);
    } else {
        failures_++;
        log_.add("ALLOC", "PID " + to_string(pid) + " asked for " + kbStr(size) +
                          " and was refused: " + result.message);
        if (result.fragmentationWarning) log_.add("WARN", result.warning);
    }
    return result;
}

int MemoryManager::release(int blockId, const string& reason) {
    int index = SmartAllocator::findIndex(table_, blockId);
    if (index == -1 || table_.blocks[index].isFree()) return -1;

    int owner = table_.blocks[index].pid;
    int freed = allocator_.release(table_, blockId);
    if (freed < 0) return -1;

    int requestIndex = -1;
    auto it = blockRequest_.find(blockId);
    if (it != blockRequest_.end()) {
        requestIndex = it->second;
        blockRequest_.erase(it);
    }
    events_.push_back({MemoryEvent::FREE, owner, freed, requestIndex});

    log_.add("FREE", "Block #" + to_string(blockId) + " (" + kbStr(freed) + ", PID " +
                     to_string(owner) + ") released: " + reason);
    return freed;
}

vector<MemoryBlock> MemoryManager::blocksOwnedBy(int pid) const {
    vector<MemoryBlock> owned;
    for (const MemoryBlock& b : table_.blocks)
        if (!b.isFree() && b.pid == pid) owned.push_back(b);
    return owned;
}

int MemoryManager::memoryHeldBy(int pid) const {
    int sum = 0;
    for (const MemoryBlock& b : table_.blocks)
        if (!b.isFree() && b.pid == pid) sum += b.size;
    return sum;
}

vector<LeakReport> MemoryManager::scanForLeaks(const ProcTable& procs) {
    vector<LeakReport> reports = detector_.scan(table_, procs);

    if (reports.empty()) {
        log_.add("LEAK", "Leak scan finished: every allocated block has a live owner");
    } else {
        for (const LeakReport& r : reports) {
            log_.add("LEAK", "Flagged block #" + to_string(r.blockId) + " (" + kbStr(r.size) +
                             ", PID " + to_string(r.pid) + "): " + r.reason);
        }
    }
    return reports;
}

CleanupReport MemoryManager::reclaimLeaks(const vector<LeakReport>& reports, const ProcTable& procs) {
    CleanupReport rep;
    rep.freeBefore = SmartAllocator::totalFree(table_);
    rep.largestBefore = SmartAllocator::largestFree(table_);
    rep.fragmentationBefore = SmartAllocator::externalFragmentation(table_);
    rep.flaggedBlocks = (int)reports.size();

    for (const LeakReport& r : reports) {
        rep.flaggedKB += r.size;

        string whyNot;
        if (!detector_.isSafeToReclaim(table_, procs, r, whyNot)) {
            rep.skipped.push_back({r, whyNot});
            log_.add("RECLAIM", "Skipped block #" + to_string(r.blockId) + ": " + whyNot);
            continue;
        }

        if (release(r.blockId, "reclaimed by leak detector") >= 0) {
            rep.reclaimed.push_back(r);
            rep.reclaimedBlocks++;
            rep.reclaimedKB += r.size;
        }
    }

    // Count what we deliberately didn't touch, so the report proves the
    // safety rule held.
    for (const MemoryBlock& b : table_.blocks) {
        if (b.isFree()) continue;
        auto it = procs.find(b.pid);
        if (it != procs.end() && isActive(it->second.state)) {
            rep.protectedBlocks++;
            rep.protectedKB += b.size;
        }
    }

    rep.freeAfter = SmartAllocator::totalFree(table_);
    rep.largestAfter = SmartAllocator::largestFree(table_);
    rep.fragmentationAfter = SmartAllocator::externalFragmentation(table_);

    log_.add("RECLAIM", "Cleanup done: " + to_string(rep.reclaimedBlocks) + " block(s), " +
                        kbStr(rep.reclaimedKB) + " returned to the free pool");
    return rep;
}
