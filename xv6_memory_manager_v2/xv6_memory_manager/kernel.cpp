#include "kernel.h"

using namespace std;

Kernel::Kernel(int totalKB, Strategy strategy)
    : ticks_(0), log_(&ticks_), memory_(totalKB, strategy, log_),
      nextPid_(1), autoReclaim_(false) {
    log_.add("BOOT", "Kernel booted with " + kbStr(totalKB) + " of simulated memory, strategy " +
                     strategyName(strategy));
}

string Kernel::procLabel(int pid) const {
    auto it = procs_.find(pid);
    if (it == procs_.end()) return "PID " + to_string(pid);
    return "PID " + to_string(pid) + " (" + it->second.name + ")";
}

void Kernel::setAutoReclaim(bool on) {
    autoReclaim_ = on;
    log_.add("CONFIG", string("Auto-reclaim on exit turned ") + (on ? "ON" : "OFF"));
}

int Kernel::createProcess(const string& name) {
    ticks_++;
    int pid = nextPid_++;
    Proc p;
    p.pid = pid;
    p.name = name.empty() ? "proc" + to_string(pid) : name;
    p.state = ProcState::RUNNABLE;
    p.createdAt = ticks_;
    procs_[pid] = p;

    log_.add("PROC", "Created " + procLabel(pid) + ", state RUNNABLE");
    return pid;
}

bool Kernel::setState(int pid, ProcState state, string& error) {
    ticks_++;
    auto it = procs_.find(pid);
    if (it == procs_.end()) {
        error = "No process with PID " + to_string(pid) + ".";
        return false;
    }
    if (it->second.state == ProcState::ZOMBIE) {
        error = procLabel(pid) + " has already terminated and can't be scheduled again.";
        return false;
    }
    if (state == ProcState::ZOMBIE) {
        error = "Use terminate to end a process.";
        return false;
    }
    if (state == ProcState::UNUSED) {
        error = "UNUSED is only for empty slots.";
        return false;
    }

    ProcState old = it->second.state;
    it->second.state = state;
    log_.add("PROC", procLabel(pid) + ": " + stateName(old) + " -> " + stateName(state));
    return true;
}

ExitResult Kernel::exitProcess(int pid) {
    ExitResult r;
    ticks_++;

    auto it = procs_.find(pid);
    if (it == procs_.end()) {
        r.error = "No process with PID " + to_string(pid) + ".";
        return r;
    }
    if (it->second.state == ProcState::ZOMBIE) {
        r.error = procLabel(pid) + " has already terminated.";
        return r;
    }

    // Like xv6's exit(): the process becomes a ZOMBIE. Whatever memory it
    // didn't free is still marked allocated, and that's exactly the leak
    // the detector is built to catch.
    it->second.state = ProcState::ZOMBIE;
    r.ok = true;

    vector<MemoryBlock> owned = memory_.blocksOwnedBy(pid);
    r.leftBlocks = (int)owned.size();
    for (const MemoryBlock& b : owned) r.leftKB += b.size;

    if (owned.empty()) {
        log_.add("PROC", procLabel(pid) + " exited cleanly (no memory left behind)");
    } else {
        log_.add("PROC", procLabel(pid) + " exited but still holds " + kbStr(r.leftKB) + " in " +
                         to_string(r.leftBlocks) + " block(s)");
    }

    if (!owned.empty() && autoReclaim_) {
        // Safe rule: reclaim right away, but only what the detector flags.
        vector<LeakReport> flagged = memory_.scanForLeaks(procs_);
        r.report = memory_.reclaimLeaks(flagged, procs_);
        r.report.reapedPids = reapFinishedZombies();
        r.autoReclaimed = true;
    } else if (owned.empty()) {
        reapFinishedZombies();
    }

    r.reaped = (procs_.count(pid) == 0);
    return r;
}

// The part xv6 does in wait()/freeproc(): a zombie with nothing left to
// clean up gives its slot back.
vector<int> Kernel::reapFinishedZombies() {
    vector<int> reaped;
    for (auto it = procs_.begin(); it != procs_.end();) {
        if (it->second.state == ProcState::ZOMBIE && memory_.memoryHeldBy(it->first) == 0) {
            log_.add("PROC", procLabel(it->first) + " reaped, its slot is free again");
            reaped.push_back(it->first);
            it = procs_.erase(it);
        } else {
            ++it;
        }
    }
    return reaped;
}

AllocationResult Kernel::sysAlloc(int pid, int sizeKB) {
    ticks_++;

    AllocationResult rejected;
    rejected.pid = pid;
    rejected.requested = sizeKB;
    rejected.strategy = memory_.strategy();

    auto it = procs_.find(pid);
    if (it == procs_.end()) {
        rejected.message = "No process with PID " + to_string(pid) + ". Create it first.";
        return rejected;
    }
    if (!isActive(it->second.state)) {
        rejected.message = procLabel(pid) + " is " + stateName(it->second.state) +
                           ". Terminated processes can't allocate memory.";
        return rejected;
    }

    return memory_.allocate(pid, sizeKB);
}

int Kernel::sysFree(int blockId, string& error) {
    ticks_++;
    int index = SmartAllocator::findIndex(memory_.table(), blockId);
    if (index == -1) {
        error = "There is no block #" + to_string(blockId) + ".";
        return -1;
    }
    const MemoryBlock& b = memory_.table().blocks[index];
    if (b.isFree()) {
        error = "Block #" + to_string(blockId) + " is already free.";
        return -1;
    }

    int owner = b.pid;
    int freed = memory_.release(blockId, "freed by " + procLabel(owner));
    if (freed < 0) error = "Block #" + to_string(blockId) + " could not be freed.";
    return freed;
}

vector<LeakReport> Kernel::scanLeaks() {
    ticks_++;
    return memory_.scanForLeaks(procs_);
}

CleanupReport Kernel::reclaimLeaks(const vector<LeakReport>& reports) {
    ticks_++;
    CleanupReport rep = memory_.reclaimLeaks(reports, procs_);
    rep.reapedPids = reapFinishedZombies();
    return rep;
}
