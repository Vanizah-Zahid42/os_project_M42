#ifndef ACTIVITY_LOG_H
#define ACTIVITY_LOG_H

#include <string>
#include <vector>

using namespace std;

struct LogEntry {
    long tick;
    string category;   // BOOT, PROC, ALLOC, FREE, WARN, LEAK, RECLAIM ...
    string message;
};

// A plain running log of everything the memory manager does.
// It reads the time from the kernel's tick counter so every line is stamped.
class ActivityLog {
public:
    explicit ActivityLog(const long* clock) : clock_(clock) {}

    void add(const string& category, const string& message) {
        entries_.push_back({now(), category, message});
    }

    long now() const { return clock_ ? *clock_ : 0; }
    const vector<LogEntry>& entries() const { return entries_; }

private:
    const long* clock_;
    vector<LogEntry> entries_;
};

#endif
