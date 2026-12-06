#include "leak_detector.h"
#include "smart_allocator.h"

using namespace std;

vector<LeakReport> LeakDetector::scan(const MemoryTable& mem, const ProcTable& procs) const {
    vector<LeakReport> found;

    for (const MemoryBlock& b : mem.blocks) {
        if (b.isFree()) continue;

        LeakReport report;
        report.blockId = b.id;
        report.pid = b.pid;
        report.start = b.start;
        report.size = b.size;

        auto it = procs.find(b.pid);
        if (it == procs.end()) {
            report.owner = "(gone)";
            report.reason = "Owner PID " + to_string(b.pid) + " no longer exists (orphaned block)";
        } else if (it->second.state == ProcState::ZOMBIE) {
            report.owner = it->second.name;
            report.reason = "Owner terminated (ZOMBIE) without freeing this block";
        } else {
            continue;   // owner is alive, this memory is legitimately in use
        }
        found.push_back(report);
    }
    return found;
}

bool LeakDetector::isSafeToReclaim(const MemoryTable& mem, const ProcTable& procs,
                                   const LeakReport& report, string& whyNot) const {
    int index = SmartAllocator::findIndex(mem, report.blockId);
    if (index == -1) {
        whyNot = "block no longer exists";
        return false;
    }

    const MemoryBlock& b = mem.blocks[index];
    if (b.isFree()) {
        whyNot = "block is already free";
        return false;
    }
    if (b.pid != report.pid) {
        whyNot = "block now belongs to a different process (PID " + to_string(b.pid) + ")";
        return false;
    }

    auto it = procs.find(b.pid);
    if (it != procs.end() && isActive(it->second.state)) {
        // The safety rule: never reclaim memory from a live process.
        whyNot = "owner PID " + to_string(b.pid) + " is " + stateName(it->second.state) +
                 ", so it may still be using this block";
        return false;
    }
    return true;
}
