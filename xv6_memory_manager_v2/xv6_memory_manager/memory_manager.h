#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H

#include <map>
#include <string>
#include <vector>
#include "activity_log.h"
#include "leak_detector.h"
#include "memory_analyzer.h"
#include "memory_block.h"
#include "proc.h"
#include "smart_allocator.h"

using namespace std;

// One row of allocation history (successful or not).
struct AllocationRecord {
    long tick;
    int pid;
    int size;
    bool success;
    Strategy strategy;
    int blockId;
    int leftover;
    bool fragmentationWarning;
};

// The sequence of operations, kept so the analyzer can replay it.
// A FREE event points back at the ALLOC request that created the block,
// which still works when block ids come out differently in a replay.
struct MemoryEvent {
    enum Kind { ALLOC, FREE };
    Kind kind;
    int pid;
    int size;
    int requestIndex;
};

// The Memory Manager module. It owns the shared memory table and has the
// three functionalities plugged into it. The kernel talks only to this class.
class MemoryManager {
public:
    MemoryManager(int totalKB, Strategy strategy, ActivityLog& log);

    // Functionality 1: smart allocation
    AllocationResult allocate(int pid, int size);
    int release(int blockId, const string& reason);

    // Functionality 2: leak detection and reclamation
    vector<LeakReport> scanForLeaks(const ProcTable& procs);
    CleanupReport reclaimLeaks(const vector<LeakReport>& reports, const ProcTable& procs);

    // Functionality 3: the analyzer works on our data
    MemoryAnalyzer& analyzer() { return analyzer_; }
    const MemoryAnalyzer& analyzer() const { return analyzer_; }

    vector<MemoryBlock> blocksOwnedBy(int pid) const;
    int memoryHeldBy(int pid) const;

    const MemoryTable& table() const { return table_; }
    Strategy strategy() const { return strategy_; }
    void setStrategy(Strategy s);

    const vector<AllocationRecord>& history() const { return history_; }
    const vector<MemoryEvent>& events() const { return events_; }
    int successCount() const { return successes_; }
    int failureCount() const { return failures_; }

private:
    MemoryTable table_;
    SmartAllocator allocator_;
    LeakDetector detector_;
    MemoryAnalyzer analyzer_;
    Strategy strategy_;
    ActivityLog& log_;

    vector<AllocationRecord> history_;
    vector<MemoryEvent> events_;
    map<int, int> blockRequest_;   // live block id -> request index that created it
    int requestCounter_;
    int successes_;
    int failures_;
};

#endif
