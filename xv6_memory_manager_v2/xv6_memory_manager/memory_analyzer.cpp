#include "memory_analyzer.h"
#include "memory_manager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>

using namespace std;

string pressureName(Pressure p) {
    switch (p) {
        case Pressure::LOW:    return "LOW";
        case Pressure::MEDIUM: return "MEDIUM";
        case Pressure::HIGH:   return "HIGH";
    }
    return "?";
}

static string num(double value, int decimals = 1) {
    ostringstream out;
    out << fixed << setprecision(decimals) << value;
    return out.str();
}

static Pressure levelFor(double value, double medium, double high) {
    if (value >= high) return Pressure::HIGH;
    if (value >= medium) return Pressure::MEDIUM;
    return Pressure::LOW;
}

MemoryStats MemoryAnalyzer::stats(const MemoryManager& mm) const {
    MemoryStats s;
    const MemoryTable& t = mm.table();
    s.total = t.totalSize;

    for (const MemoryBlock& b : t.blocks) {
        if (b.isFree()) {
            s.freeKB += b.size;
            s.freeBlocks++;
            if (b.size > s.largestFree) s.largestFree = b.size;
        } else {
            s.allocated += b.size;
            s.allocatedBlocks++;
        }
    }

    s.utilization = s.total > 0 ? s.allocated * 100.0 / s.total : 0.0;
    s.fragmentation = SmartAllocator::externalFragmentation(t);

    s.successes = mm.successCount();
    s.failures = mm.failureCount();
    s.requests = s.successes + s.failures;
    if (s.requests > 0) {
        s.successRate = s.successes * 100.0 / s.requests;
        s.failRate = s.failures * 100.0 / s.requests;
    }
    return s;
}

PressureResult MemoryAnalyzer::pressure(const MemoryStats& s) const {
    PressureResult p;
    const PressureThresholds& th = thresholds_;

    p.byUtilization = levelFor(s.utilization, th.mediumUtilization, th.highUtilization);
    p.byFailures = s.requests > 0 ? levelFor(s.failRate, th.mediumFailRate, th.highFailRate)
                                  : Pressure::LOW;
    p.level = (int)p.byUtilization >= (int)p.byFailures ? p.byUtilization : p.byFailures;

    if (p.level == Pressure::LOW) {
        p.reason = "Utilization (" + num(s.utilization) + "%) and failed requests (" +
                   num(s.failRate) + "%) are both below their thresholds.";
        return p;
    }

    string parts;
    if (p.byUtilization != Pressure::LOW) {
        parts += "utilization is " + num(s.utilization) + "% (" + pressureName(p.byUtilization) +
                 " starts at " + num(p.byUtilization == Pressure::HIGH ? th.highUtilization
                                                                     : th.mediumUtilization, 0) + "%)";
    }
    if (p.byFailures != Pressure::LOW) {
        if (!parts.empty()) parts += " and ";
        parts += num(s.failRate) + "% of requests failed (" + pressureName(p.byFailures) +
                 " starts at " + num(p.byFailures == Pressure::HIGH ? th.highFailRate
                                                                  : th.mediumFailRate, 0) + "%)";
    }
    parts[0] = (char)toupper(parts[0]);
    p.reason = parts + ".";
    return p;
}

Prediction MemoryAnalyzer::predict(const MemoryManager& mm, const MemoryStats& s, int window) const {
    Prediction pred;
    const vector<MemoryEvent>& events = mm.events();
    const vector<AllocationRecord>& history = mm.history();

    int n = (int)events.size();
    int from = n > window ? n - window : 0;
    pred.window = n - from;

    int net = 0;
    int attempts = 0;
    long requestedSum = 0;

    for (int i = from; i < n; i++) {
        const MemoryEvent& e = events[i];
        if (e.kind == MemoryEvent::ALLOC) {
            attempts++;
            requestedSum += e.size;
            if (e.requestIndex >= 0 && e.requestIndex < (int)history.size() &&
                history[e.requestIndex].success) {
                net += e.size;
            }
        } else {
            net -= e.size;
        }
    }

    if (attempts == 0 || pred.window < 3) {
        pred.summary = "Not enough activity yet to spot a trend. Run a few allocations first.";
        return pred;
    }

    pred.enoughData = true;
    pred.avgRequest = (double)requestedSum / attempts;
    pred.netPerOperation = (double)net / pred.window;

    // How many more average-sized requests could the current free blocks
    // actually hold? This takes fragmentation into account, unlike a plain
    // "free / average" division.
    for (const MemoryBlock& b : mm.table().blocks) {
        if (b.isFree() && pred.avgRequest > 0)
            pred.fitsNow += (int)(b.size / pred.avgRequest);
    }

    if (pred.netPerOperation > 0.5) {
        pred.operationsUntilFull = (long)floor(s.freeKB / pred.netPerOperation);
    }

    string avg = kbStr((int)round(pred.avgRequest));
    if (pred.fitsNow == 0) {
        pred.summary = "None of the free blocks can hold even one more average request (~" + avg +
                       "). New requests of that size will fail unless memory is freed.";
    } else if (pred.operationsUntilFull >= 0 && pred.operationsUntilFull <= 5) {
        pred.summary = "Memory is filling fast (about +" + num(pred.netPerOperation) +
                       " KB per operation). Free memory may run out in about " +
                       to_string(pred.operationsUntilFull) + " more operations if this pattern continues.";
    } else if (pred.operationsUntilFull > 5) {
        pred.summary = "Usage is growing slowly (about +" + num(pred.netPerOperation) +
                       " KB per operation). At this rate free memory lasts roughly " +
                       to_string(pred.operationsUntilFull) + " more operations.";
    } else {
        pred.summary = "Recent activity frees about as much as it allocates. Memory usage looks stable.";
    }
    return pred;
}

StrategyResult MemoryAnalyzer::replay(const vector<MemoryEvent>& events, int totalKB,
                                      Strategy strategy) const {
    MemoryTable scratch(totalKB);
    SmartAllocator allocator;
    map<int, int> live;   // request index -> block id in this replay
    StrategyResult r;
    r.strategy = strategy;

    for (const MemoryEvent& e : events) {
        if (e.kind == MemoryEvent::ALLOC) {
            AllocationResult a = allocator.allocate(scratch, e.pid, e.size, strategy, 0);
            if (a.success) {
                r.successes++;
                live[e.requestIndex] = a.blockId;
            } else {
                r.failures++;
            }
        } else {
            auto it = live.find(e.requestIndex);
            if (it != live.end()) {
                allocator.release(scratch, it->second);
                live.erase(it);
            }
        }
    }

    int freeKB = SmartAllocator::totalFree(scratch);
    r.utilization = (totalKB - freeKB) * 100.0 / totalKB;
    r.fragmentation = SmartAllocator::externalFragmentation(scratch);
    r.largestFree = SmartAllocator::largestFree(scratch);
    return r;
}

// Used when nothing has been allocated yet, so the comparison still has
// something to chew on. Sizes scale with the configured memory size.
vector<MemoryEvent> MemoryAnalyzer::sampleWorkload(int totalKB) {
    vector<MemoryEvent> ev;
    int next = 0;
    auto scale = [totalKB](int kb) { return max(1, kb * totalKB / 1024); };
    auto alloc = [&](int pid, int kb) {
        ev.push_back({MemoryEvent::ALLOC, pid, scale(kb), next});
        return next++;
    };
    auto release = [&](int request, int pid, int kb) {
        ev.push_back({MemoryEvent::FREE, pid, scale(kb), request});
    };

    int a = alloc(1, 120);
    int b = alloc(2, 260);
    int c = alloc(3, 90);
    int d = alloc(4, 200);
    alloc(5, 150);
    release(a, 1, 120);
    release(c, 3, 90);
    int f = alloc(6, 100);
    alloc(7, 60);
    release(d, 4, 200);
    alloc(8, 230);
    alloc(9, 180);
    alloc(10, 120);
    release(f, 6, 100);
    release(b, 2, 260);
    alloc(11, 140);
    alloc(12, 300);
    alloc(13, 90);
    return ev;
}

ComparisonResult MemoryAnalyzer::compareStrategies(const MemoryManager& mm) const {
    ComparisonResult cmp;
    vector<MemoryEvent> events = mm.events();

    for (const MemoryEvent& e : events)
        if (e.kind == MemoryEvent::ALLOC) cmp.requestCount++;

    if (cmp.requestCount == 0) {
        events = sampleWorkload(mm.table().totalSize);
        cmp.usedSampleWorkload = true;
        for (const MemoryEvent& e : events)
            if (e.kind == MemoryEvent::ALLOC) cmp.requestCount++;
    }

    Strategy all[] = {Strategy::FIRST_FIT, Strategy::BEST_FIT, Strategy::WORST_FIT};
    for (Strategy s : all) {
        StrategyResult r = replay(events, mm.table().totalSize, s);
        r.isCurrent = (s == mm.strategy());
        cmp.results.push_back(r);
    }

    // Winner: fewest failures, then least fragmentation, then biggest free block.
    const StrategyResult* best = &cmp.results[0];
    for (const StrategyResult& r : cmp.results) {
        if (r.failures != best->failures) {
            if (r.failures < best->failures) best = &r;
        } else if (fabs(r.fragmentation - best->fragmentation) > 0.05) {
            if (r.fragmentation < best->fragmentation) best = &r;
        } else if (r.largestFree > best->largestFree) {
            best = &r;
        }
    }
    cmp.best = best->strategy;
    return cmp;
}

vector<string> MemoryAnalyzer::suggestions(const MemoryManager& mm, const ProcTable& procs, long now,
                                           const MemoryStats& s, const PressureResult& p,
                                           const Prediction& pred, const ComparisonResult& cmp) const {
    vector<string> tips;

    // 1. Memory still held by terminated or missing processes.
    int zombieKB = 0;
    int zombieBlocks = 0;
    for (const MemoryBlock& b : mm.table().blocks) {
        if (b.isFree()) continue;
        auto it = procs.find(b.pid);
        if (it == procs.end() || it->second.state == ProcState::ZOMBIE) {
            zombieKB += b.size;
            zombieBlocks++;
        }
    }
    if (zombieKB > 0) {
        tips.push_back(kbStr(zombieKB) + " in " + to_string(zombieBlocks) +
                       " block(s) is still held by terminated processes. Run the leak scan to get it back.");
    }

    // 2. Big blocks owned by processes that have been asleep a while.
    for (const MemoryBlock& b : mm.table().blocks) {
        if (b.isFree()) continue;
        auto it = procs.find(b.pid);
        if (it == procs.end() || it->second.state != ProcState::SLEEPING) continue;
        long age = now - b.allocatedAt;
        if (b.size * 10 >= s.total && age >= 10) {
            tips.push_back("Block #" + to_string(b.id) + " (" + kbStr(b.size) + ") belongs to '" +
                           it->second.name + "' which is SLEEPING and has held it for " +
                           to_string(age) + " ticks. Check whether it still needs that much memory.");
        }
    }

    // 3. Scattered free space.
    if (s.freeBlocks >= 2 && s.fragmentation >= 40.0) {
        tips.push_back("Free memory is split into " + to_string(s.freeBlocks) + " pieces (" +
                       num(s.fragmentation) + "% fragmentation; largest piece " + kbStr(s.largestFree) +
                       "). Freeing blocks that sit next to existing holes will merge them into bigger usable space.");
    }

    // 4. A different strategy would have done better on the same requests.
    const StrategyResult* current = nullptr;
    const StrategyResult* best = nullptr;
    for (const StrategyResult& r : cmp.results) {
        if (r.isCurrent) current = &r;
        if (r.strategy == cmp.best) best = &r;
    }
    if (current && best && best->strategy != current->strategy &&
        best->failures < current->failures) {
        tips.push_back("On the same request set, " + strategyName(best->strategy) + " had " +
                       to_string(current->failures - best->failures) + " fewer failed allocation(s) than " +
                       strategyName(current->strategy) + ". Consider switching in Settings.");
    }

    // 5. Pressure and trend.
    if (p.level == Pressure::HIGH) {
        tips.push_back("Memory pressure is HIGH. Terminate idle processes or reduce request sizes before new work arrives.");
    }
    if (pred.enoughData && pred.fitsNow == 0) {
        tips.push_back("Nothing average-sized fits anymore. Free some memory before the next request.");
    } else if (pred.enoughData && pred.operationsUntilFull >= 0 && pred.operationsUntilFull <= 5) {
        tips.push_back("At the current pace memory runs low within about " +
                       to_string(pred.operationsUntilFull) + " operations. Plan to free memory soon.");
    }

    if (tips.empty()) tips.push_back("Memory looks healthy. Nothing needs attention right now.");
    return tips;
}
