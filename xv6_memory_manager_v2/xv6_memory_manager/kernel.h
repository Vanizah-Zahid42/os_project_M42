#ifndef KERNEL_H
#define KERNEL_H

#include <string>
#include <vector>
#include "activity_log.h"
#include "memory_manager.h"
#include "proc.h"

using namespace std;

// What happened when a process called exit().
struct ExitResult {
    bool ok = false;
    string error;
    int leftBlocks = 0;      // blocks still allocated at exit
    int leftKB = 0;
    bool reaped = false;     // slot released (no memory left behind)
    bool autoReclaimed = false;
    CleanupReport report;
};

// The central kernel. The UI only talks to this class. It keeps the
// process table and the clock, and routes every memory request to the
// Memory Manager. It plays the same role xv6's proc.c + kalloc.c play together.
class Kernel {
public:
    explicit Kernel(int totalKB = 1024, Strategy strategy = Strategy::BEST_FIT);
    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    // Process management
    int createProcess(const string& name);
    bool setState(int pid, ProcState state, string& error);
    ExitResult exitProcess(int pid);

    // Memory system calls
    AllocationResult sysAlloc(int pid, int sizeKB);
    int sysFree(int blockId, string& error);

    // Leak detection
    vector<LeakReport> scanLeaks();
    CleanupReport reclaimLeaks(const vector<LeakReport>& reports);

    void tick(int n = 1) { ticks_ += n; }

    const ProcTable& procs() const { return procs_; }
    MemoryManager& memory() { return memory_; }
    const MemoryManager& memory() const { return memory_; }
    ActivityLog& log() { return log_; }
    const ActivityLog& log() const { return log_; }
    long ticks() const { return ticks_; }
    int totalMemory() const { return memory_.table().totalSize; }

    bool autoReclaim() const { return autoReclaim_; }
    void setAutoReclaim(bool on);

    string procLabel(int pid) const;   // "PID 3 (compiler)"

private:
    long ticks_;
    ActivityLog log_;
    ProcTable procs_;
    MemoryManager memory_;
    int nextPid_;
    bool autoReclaim_;

    vector<int> reapFinishedZombies();
};

#endif
