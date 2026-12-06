#ifndef LEAK_DETECTOR_H
#define LEAK_DETECTOR_H

#include <string>
#include <vector>
#include "memory_block.h"
#include "proc.h"

using namespace std;

// Functionality 2: Memory Leak Detection and Automatic Reclamation

struct LeakReport {
    int blockId;
    int pid;
    string owner;     // process name, or "(gone)" if the pid no longer exists
    int start;
    int size;
    string reason;
};

struct SkippedBlock {
    LeakReport report;
    string why;
};

// The "Memory Cleanup Report" from the project plan.
struct CleanupReport {
    int flaggedBlocks = 0;
    int flaggedKB = 0;
    int reclaimedBlocks = 0;
    int reclaimedKB = 0;
    int protectedBlocks = 0;      // blocks of active processes we left alone
    int protectedKB = 0;
    int freeBefore = 0;
    int freeAfter = 0;
    int largestBefore = 0;
    int largestAfter = 0;
    double fragmentationBefore = 0.0;
    double fragmentationAfter = 0.0;
    vector<LeakReport> reclaimed;
    vector<SkippedBlock> skipped;
    vector<int> reapedPids;
};

class LeakDetector {
public:
    // Finds allocated blocks whose owner has terminated (ZOMBIE)
    // or whose owner doesn't exist anymore.
    vector<LeakReport> scan(const MemoryTable& mem, const ProcTable& procs) const;

    // Checked again right before reclaiming, because things may have changed
    // since the scan. Explains why in whyNot when the answer is no.
    bool isSafeToReclaim(const MemoryTable& mem, const ProcTable& procs,
                         const LeakReport& report, string& whyNot) const;
};

#endif
