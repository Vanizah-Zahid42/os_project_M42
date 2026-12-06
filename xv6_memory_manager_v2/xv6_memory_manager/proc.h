#ifndef PROC_H
#define PROC_H

#include <map>
#include <string>

using namespace std;

// Same life cycle xv6 uses in kernel/proc.h:
//   enum procstate { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };
// In xv6 a process that calls exit() becomes a ZOMBIE and stays that way
// until its parent calls wait() and the slot goes back to UNUSED.
// Here ZOMBIE is the "Terminated" state the project plan talks about.
enum class ProcState { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };

struct Proc {
    int pid;
    string name;
    ProcState state;
    long createdAt;
};

// The process table, keyed by pid.
typedef map<int, Proc> ProcTable;

inline string stateName(ProcState s) {
    switch (s) {
        case ProcState::UNUSED:   return "UNUSED";
        case ProcState::USED:     return "USED";
        case ProcState::SLEEPING: return "SLEEPING";
        case ProcState::RUNNABLE: return "RUNNABLE";
        case ProcState::RUNNING:  return "RUNNING";
        case ProcState::ZOMBIE:   return "ZOMBIE";
    }
    return "?";
}

// "Active" means the process could still be using its memory.
// We never touch memory that belongs to an active process.
inline bool isActive(ProcState s) {
    return s == ProcState::USED || s == ProcState::SLEEPING ||
           s == ProcState::RUNNABLE || s == ProcState::RUNNING;
}

#endif
