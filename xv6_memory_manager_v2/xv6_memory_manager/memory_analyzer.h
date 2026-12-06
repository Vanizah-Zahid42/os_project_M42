#ifndef MEMORY_ANALYZER_H
#define MEMORY_ANALYZER_H

#include <string>
#include <vector>
#include "memory_block.h"
#include "proc.h"
#include "smart_allocator.h"

using namespace std;

// Functionality 3: Memory Usage Prediction and Optimization Analyzer

class MemoryManager;    // defined in memory_manager.h
struct MemoryEvent;

enum class Pressure { LOW, MEDIUM, HIGH };
string pressureName(Pressure p);

// You can change these from the Settings menu.
struct PressureThresholds {
    double mediumUtilization = 60.0;
    double highUtilization = 85.0;
    double mediumFailRate = 10.0;
    double highFailRate = 25.0;
};

struct MemoryStats {
    int total = 0;
    int allocated = 0;
    int freeKB = 0;
    int largestFree = 0;
    int freeBlocks = 0;
    int allocatedBlocks = 0;
    double utilization = 0.0;
    double fragmentation = 0.0;
    int requests = 0;
    int successes = 0;
    int failures = 0;
    double successRate = 0.0;
    double failRate = 0.0;
};

struct PressureResult {
    Pressure level = Pressure::LOW;
    Pressure byUtilization = Pressure::LOW;
    Pressure byFailures = Pressure::LOW;
    string reason;
};

struct Prediction {
    bool enoughData = false;
    int window = 0;              // how many recent operations we looked at
    double avgRequest = 0.0;     // average size asked for in that window
    double netPerOperation = 0.0;// KB gained (+) or released (-) per operation
    int fitsNow = 0;             // how many average requests the free blocks can still hold
    long operationsUntilFull = -1;
    string summary;
};

struct StrategyResult {
    Strategy strategy = Strategy::BEST_FIT;
    int successes = 0;
    int failures = 0;
    double utilization = 0.0;
    double fragmentation = 0.0;
    int largestFree = 0;
    bool isCurrent = false;
};

struct ComparisonResult {
    vector<StrategyResult> results;
    bool usedSampleWorkload = false;
    int requestCount = 0;
    Strategy best = Strategy::BEST_FIT;
};

class MemoryAnalyzer {
public:
    MemoryStats stats(const MemoryManager& mm) const;
    PressureResult pressure(const MemoryStats& s) const;
    Prediction predict(const MemoryManager& mm, const MemoryStats& s, int window = 8) const;
    ComparisonResult compareStrategies(const MemoryManager& mm) const;
    vector<string> suggestions(const MemoryManager& mm, const ProcTable& procs, long now,
                               const MemoryStats& s, const PressureResult& p,
                               const Prediction& pred, const ComparisonResult& cmp) const;

    PressureThresholds& thresholds() { return thresholds_; }
    const PressureThresholds& thresholds() const { return thresholds_; }

private:
    PressureThresholds thresholds_;

    StrategyResult replay(const vector<MemoryEvent>& events, int totalKB, Strategy strategy) const;
    static vector<MemoryEvent> sampleWorkload(int totalKB);
};

#endif
