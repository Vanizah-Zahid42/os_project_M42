// Test cases for the three Memory Manager functionalities.
// Build and run with:  make test

#include <cmath>
#include <iostream>
#include <string>
#include "../kernel.h"

using namespace std;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) {                                                              \
            g_passed++;                                                          \
        } else {                                                                 \
            g_failed++;                                                          \
            cout << "    FAILED: " << #cond << "  (line " << __LINE__ << ")\n";  \
        }                                                                        \
    } while (0)

static bool near(double a, double b) { return fabs(a - b) < 0.01; }

// The table must always cover memory exactly, with no gaps, no overlaps
// and no two free blocks side by side (they should have been merged).
static bool tableIsConsistent(const MemoryTable& t) {
    int expectedStart = 0;
    for (size_t i = 0; i < t.blocks.size(); i++) {
        const MemoryBlock& b = t.blocks[i];
        if (b.start != expectedStart || b.size <= 0) return false;
        if (i > 0 && b.isFree() && t.blocks[i - 1].isFree()) return false;
        if (b.isFree() && b.pid != -1) return false;
        expectedStart += b.size;
    }
    return expectedStart == t.totalSize;
}

// Builds the layout used in several tests:
//   [P1 100][hole 250][P3 150][hole 200][P5 120][hole 204]
static void makeHoles(Kernel& k, int& p1, int& p3, int& p5) {
    string err;
    p1 = k.createProcess("a");
    int p2 = k.createProcess("b");
    p3 = k.createProcess("c");
    int p4 = k.createProcess("d");
    p5 = k.createProcess("e");
    k.sysAlloc(p1, 100);
    int b2 = k.sysAlloc(p2, 250).blockId;
    k.sysAlloc(p3, 150);
    int b4 = k.sysAlloc(p4, 200).blockId;
    k.sysAlloc(p5, 120);
    k.sysFree(b2, err);
    k.sysFree(b4, err);
}

static void run(const string& name, void (*test)()) {
    int before = g_failed;
    test();
    cout << (g_failed == before ? "  [PASS] " : "  [FAIL] ") << name << "\n";
}

// --- Functionality 1 -------------------------------------------------------

static void testBestFitPicksTightestHole() {
    Kernel k(1024, Strategy::BEST_FIT);
    int p1, p3, p5;
    makeHoles(k, p1, p3, p5);
    AllocationResult r = k.sysAlloc(p1, 180);
    CHECK(r.success);
    CHECK(r.holeSize == 200);
    CHECK(r.leftover == 20);
    CHECK(r.candidates == 3);
    CHECK(r.start == 500);
    CHECK(tableIsConsistent(k.memory().table()));
}

static void testFirstAndWorstFit() {
    Kernel first(1024, Strategy::FIRST_FIT);
    int a, b, c;
    makeHoles(first, a, b, c);
    AllocationResult r1 = first.sysAlloc(a, 180);
    CHECK(r1.success && r1.holeSize == 250 && r1.start == 100);

    Kernel worst(1024, Strategy::WORST_FIT);
    makeHoles(worst, a, b, c);
    AllocationResult r2 = worst.sysAlloc(a, 100);
    CHECK(r2.success && r2.holeSize == 250);
}

static void testSplitCreatesFreeRemainder() {
    Kernel k(1024);
    int pid = k.createProcess("p");
    AllocationResult r = k.sysAlloc(pid, 300);
    const MemoryTable& t = k.memory().table();
    CHECK(r.success);
    CHECK(t.blocks.size() == 2);
    CHECK(t.blocks[0].size == 300 && !t.blocks[0].isFree());
    CHECK(t.blocks[1].start == 300 && t.blocks[1].size == 724 && t.blocks[1].isFree());
}

static void testFreeMergesNeighbours() {
    Kernel k(1024);
    string err;
    int pid = k.createProcess("p");
    int a = k.sysAlloc(pid, 100).blockId;
    int b = k.sysAlloc(pid, 100).blockId;
    int c = k.sysAlloc(pid, 100).blockId;
    k.sysFree(a, err);
    k.sysFree(c, err);   // merges with the tail
    CHECK(k.memory().table().blocks.size() == 3);
    k.sysFree(b, err);   // merges left and right: back to one block
    CHECK(k.memory().table().blocks.size() == 1);
    CHECK(k.memory().table().blocks[0].size == 1024);
    CHECK(tableIsConsistent(k.memory().table()));
}

static void testFragmentationWarning() {
    Kernel k(1024);
    int p1, p3, p5;
    makeHoles(k, p1, p3, p5);
    // Free: 250 + 200 + 204 = 654, largest 250
    AllocationResult r = k.sysAlloc(p3, 300);
    CHECK(!r.success);
    CHECK(r.fragmentationWarning);
    CHECK(!r.warning.empty());
}

static void testTooLargeHasNoFragmentationWarning() {
    Kernel k(1024);
    int pid = k.createProcess("p");
    AllocationResult r = k.sysAlloc(pid, 5000);
    CHECK(!r.success);
    CHECK(!r.fragmentationWarning);
    k.sysAlloc(pid, 900);
    AllocationResult r2 = k.sysAlloc(pid, 200);   // only 124 free
    CHECK(!r2.success && !r2.fragmentationWarning);
}

static void testFullMemory() {
    Kernel k(1024);
    int pid = k.createProcess("p");
    CHECK(k.sysAlloc(pid, 1024).success);
    CHECK(SmartAllocator::freeBlockCount(k.memory().table()) == 0);
    AllocationResult r = k.sysAlloc(pid, 1);
    CHECK(!r.success);
    CHECK(k.memory().failureCount() == 1);
}

static void testInvalidRequestsAreRejected() {
    Kernel k(1024);
    int pid = k.createProcess("p");
    CHECK(!k.sysAlloc(pid, 0).success);
    CHECK(!k.sysAlloc(999, 10).success);           // no such process
    CHECK(k.memory().history().empty());          // neither counted as a request
    string err;
    CHECK(k.sysFree(42, err) == -1);
}

// --- Functionality 2 -------------------------------------------------------

static void testLeakScanFlagsOnlyZombies() {
    Kernel k(1024);
    int alive = k.createProcess("alive");
    int dead = k.createProcess("dead");
    k.sysAlloc(alive, 100);
    k.sysAlloc(dead, 200);
    k.sysAlloc(dead, 50);
    ExitResult ex = k.exitProcess(dead);
    CHECK(ex.ok && ex.leftKB == 250 && ex.leftBlocks == 2 && !ex.reaped);

    vector<LeakReport> leaks = k.scanLeaks();
    CHECK(leaks.size() == 2);
    for (const LeakReport& r : leaks) CHECK(r.pid == dead);
}

static void testReclaimAndCleanupReport() {
    Kernel k(1024);
    int alive = k.createProcess("alive");
    int dead = k.createProcess("dead");
    k.sysAlloc(alive, 100);
    k.sysAlloc(dead, 200);
    k.sysAlloc(alive, 50);
    k.exitProcess(dead);

    CleanupReport rep = k.reclaimLeaks(k.scanLeaks());
    CHECK(rep.flaggedBlocks == 1 && rep.flaggedKB == 200);
    CHECK(rep.reclaimedBlocks == 1 && rep.reclaimedKB == 200);
    CHECK(rep.freeAfter - rep.freeBefore == 200);
    CHECK(rep.protectedBlocks == 2 && rep.protectedKB == 150);
    CHECK(rep.reapedPids.size() == 1 && rep.reapedPids[0] == dead);
    CHECK(k.procs().count(dead) == 0);
    CHECK(k.memory().memoryHeldBy(alive) == 150);
    CHECK(tableIsConsistent(k.memory().table()));
}

static void testNeverReclaimsActiveProcess() {
    Kernel k(1024);
    int alive = k.createProcess("alive");
    int block = k.sysAlloc(alive, 100).blockId;

    // A forged report pointing at a live process must be refused.
    LeakReport fake;
    fake.blockId = block;
    fake.pid = alive;
    fake.owner = "alive";
    fake.start = 0;
    fake.size = 100;
    fake.reason = "test";
    CleanupReport rep = k.reclaimLeaks(vector<LeakReport>{fake});
    CHECK(rep.reclaimedBlocks == 0);
    CHECK(rep.skipped.size() == 1);
    CHECK(k.memory().memoryHeldBy(alive) == 100);
}

static void testAutoReclaimOnExit() {
    Kernel k(1024);
    k.setAutoReclaim(true);
    int pid = k.createProcess("p");
    k.sysAlloc(pid, 300);
    ExitResult ex = k.exitProcess(pid);
    CHECK(ex.autoReclaimed);
    CHECK(ex.report.reclaimedKB == 300);
    CHECK(ex.reaped);
    CHECK(SmartAllocator::totalFree(k.memory().table()) == 1024);
}

static void testCleanExitIsReapedImmediately() {
    Kernel k(1024);
    string err;
    int pid = k.createProcess("p");
    int b = k.sysAlloc(pid, 100).blockId;
    k.sysFree(b, err);
    ExitResult ex = k.exitProcess(pid);
    CHECK(ex.ok && ex.leftKB == 0 && ex.reaped);
    CHECK(k.scanLeaks().empty());
}

// --- Functionality 3 -------------------------------------------------------

static void testStatsMatchManualMath() {
    Kernel k(1024);
    int p1, p3, p5;
    makeHoles(k, p1, p3, p5);
    MemoryStats s = k.memory().analyzer().stats(k.memory());
    // allocated: 100 + 150 + 120 = 370, free: 654, largest 250
    CHECK(s.allocated == 370);
    CHECK(s.freeKB == 654);
    CHECK(s.largestFree == 250);
    CHECK(s.freeBlocks == 3);
    CHECK(near(s.utilization, 370 * 100.0 / 1024));
    CHECK(near(s.fragmentation, (654 - 250) * 100.0 / 654));
    CHECK(s.requests == 5 && s.successes == 5 && s.failures == 0);
}

static void testPressureLevels() {
    MemoryAnalyzer an;
    MemoryStats s;
    s.utilization = 30;
    s.requests = 10;
    s.failRate = 0;
    CHECK(an.pressure(s).level == Pressure::LOW);
    s.utilization = 70;
    CHECK(an.pressure(s).level == Pressure::MEDIUM);
    s.utilization = 90;
    CHECK(an.pressure(s).level == Pressure::HIGH);
    s.utilization = 10;
    s.failRate = 30;
    CHECK(an.pressure(s).level == Pressure::HIGH);
    an.thresholds().highFailRate = 50;
    CHECK(an.pressure(s).level == Pressure::MEDIUM);
}

static void testStrategyReplayMatchesReality() {
    Kernel k(1024, Strategy::BEST_FIT);
    int p1, p3, p5;
    makeHoles(k, p1, p3, p5);
    k.sysAlloc(p1, 180);
    k.sysAlloc(p3, 230);
    k.sysAlloc(p5, 230);   // fails under Best Fit

    ComparisonResult cmp = k.memory().analyzer().compareStrategies(k.memory());
    CHECK(!cmp.usedSampleWorkload);
    CHECK(cmp.results.size() == 3);
    for (const StrategyResult& r : cmp.results) {
        if (r.isCurrent) {
            // Replaying our own history with our own strategy must give the same numbers.
            CHECK(r.successes == k.memory().successCount());
            CHECK(r.failures == k.memory().failureCount());
        }
    }
}

static void testComparisonWithNoHistoryUsesSample() {
    Kernel k(1024);
    ComparisonResult cmp = k.memory().analyzer().compareStrategies(k.memory());
    CHECK(cmp.usedSampleWorkload);
    CHECK(cmp.requestCount > 0);
}

static void testRepeatedAllocFreeStaysConsistent() {
    Kernel k(1024);
    string err;
    int pid = k.createProcess("stress");
    vector<int> live;
    for (int round = 0; round < 200; round++) {
        int size = 10 + (round * 37) % 120;
        AllocationResult r = k.sysAlloc(pid, size);
        if (r.success) live.push_back(r.blockId);
        if (round % 3 == 2 && !live.empty()) {
            int pick = (round * 7) % live.size();
            k.sysFree(live[pick], err);
            live.erase(live.begin() + pick);
        }
        if (!tableIsConsistent(k.memory().table())) {
            CHECK(false);
            return;
        }
    }
    for (int id : live) k.sysFree(id, err);
    CHECK(k.memory().table().blocks.size() == 1);
    CHECK(SmartAllocator::totalFree(k.memory().table()) == 1024);
}

int main() {
    cout << "\nMemory Manager test suite\n\n";

    cout << "Functionality 1: smart allocation\n";
    run("Best Fit picks the tightest hole", testBestFitPicksTightestHole);
    run("First Fit and Worst Fit choose correctly", testFirstAndWorstFit);
    run("Split leaves the remainder as a free block", testSplitCreatesFreeRemainder);
    run("Freeing merges neighbouring free blocks", testFreeMergesNeighbours);
    run("Fragmentation warning when no single block fits", testFragmentationWarning);
    run("No fragmentation warning when memory is just too small", testTooLargeHasNoFragmentationWarning);
    run("Full memory refuses new requests", testFullMemory);
    run("Invalid requests are rejected and not counted", testInvalidRequestsAreRejected);

    cout << "\nFunctionality 2: leak detection and reclamation\n";
    run("Leak scan flags only blocks of terminated processes", testLeakScanFlagsOnlyZombies);
    run("Reclaim frees leaked memory and reports correct totals", testReclaimAndCleanupReport);
    run("Memory of an active process is never reclaimed", testNeverReclaimsActiveProcess);
    run("Auto-reclaim cleans up right after exit", testAutoReclaimOnExit);
    run("Clean exit is reaped immediately", testCleanExitIsReapedImmediately);

    cout << "\nFunctionality 3: usage analysis\n";
    run("Utilization and fragmentation match manual math", testStatsMatchManualMath);
    run("Pressure levels follow the thresholds", testPressureLevels);
    run("Replaying with the current strategy matches reality", testStrategyReplayMatchesReality);
    run("Comparison works with no history (sample workload)", testComparisonWithNoHistoryUsesSample);

    cout << "\nIntegration\n";
    run("200 rounds of alloc/free keep the table consistent", testRepeatedAllocFreeStaysConsistent);

    cout << "\n" << g_passed << " checks passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}
