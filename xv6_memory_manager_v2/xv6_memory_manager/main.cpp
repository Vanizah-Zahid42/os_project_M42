// xv6-sim: Operating System Simulator, Memory Manager Module
//
//   User Interface -> Central Kernel -> Memory Manager -> Functionality -> Results
//
// Functionality 1: Fragmentation-Aware Smart Memory Allocation
// Functionality 2: Memory Leak Detection and Automatic Reclamation
// Functionality 3: Memory Usage Prediction and Optimization Analyzer
//
// Usage:
//   ./os_sim                 interactive menu
//   ./os_sim --demo          run the guided demo straight through (good for screenshots)
//   ./os_sim --memory 2048   start with a different amount of memory (KB)
//   ./os_sim --no-color      plain output, no ANSI colours

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include "console.h"
#include "kernel.h"
#include "ui/display.h"

using namespace std;

static bool g_inputClosed = false;
static bool g_pauses = true;

// ---------------------------------------------------------------------------
// Input helpers
// ---------------------------------------------------------------------------

static string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static bool askLine(const string& prompt, string& out) {
    cout << paint("  " + prompt, C_CYAN);
    if (!getline(cin, out)) {
        g_inputClosed = true;
        cout << "\n";
        return false;
    }
    out = trim(out);
    return true;
}

// Keeps asking until it gets a whole number in range, or input runs out.
static bool askInt(const string& prompt, int& value, int lo, int hi) {
    while (true) {
        string line;
        if (!askLine(prompt, line)) return false;
        try {
            size_t used = 0;
            int v = stoi(line, &used);
            if (used == line.size() && v >= lo && v <= hi) {
                value = v;
                return true;
            }
        } catch (...) {
        }
        printFail("Please enter a whole number between " + to_string(lo) + " and " + to_string(hi) + ".");
    }
}

static bool askYesNo(const string& prompt) {
    string line;
    if (!askLine(prompt + " (y/n): ", line)) return false;
    return !line.empty() && (line[0] == 'y' || line[0] == 'Y');
}

static void pauseForUser() {
    if (!g_pauses || g_inputClosed) return;
    string ignored;
    askLine("Press Enter to continue...", ignored);
}

// ---------------------------------------------------------------------------
// Menu actions
// ---------------------------------------------------------------------------

static void createProcess(Kernel& k) {
    printSection("CREATE A PROCESS");
    string name;
    if (!askLine("Process name (Enter for a default name): ", name)) return;
    int pid = k.createProcess(name);
    printOk("Created " + k.procLabel(pid) + ". It is RUNNABLE and can request memory now.");
}

static void changeState(Kernel& k) {
    printSection("CHANGE PROCESS STATE / TERMINATE");
    printProcessTable(k);
    if (k.procs().empty()) return;

    int pid;
    if (!askInt("PID: ", pid, 1, 1000000)) return;

    cout << "    1) RUNNABLE   2) RUNNING   3) SLEEPING   4) Terminate (exit)\n";
    int choice;
    if (!askInt("Choice: ", choice, 1, 4)) return;

    if (choice == 4) {
        ExitResult r = k.exitProcess(pid);
        if (!r.ok) {
            printFail(r.error);
            return;
        }
        printOk("PID " + to_string(pid) + " has terminated (ZOMBIE).");
        if (r.leftKB == 0) {
            printOk("It freed all its memory before exiting, so it was reaped right away.");
        } else if (r.autoReclaimed) {
            printWarn("It left " + kbStr(r.leftKB) + " allocated. Auto-reclaim is on, so cleanup ran now:");
            printCleanupReport(r.report, k);
        } else {
            printWarn("It left " + kbStr(r.leftKB) + " allocated in " + to_string(r.leftBlocks) +
                      " block(s). That memory is leaked until you run the leak scan (option 7).");
        }
        return;
    }

    ProcState states[] = {ProcState::RUNNABLE, ProcState::RUNNING, ProcState::SLEEPING};
    string error;
    if (k.setState(pid, states[choice - 1], error))
        printOk(k.procLabel(pid) + " is now " + stateName(states[choice - 1]) + ".");
    else
        printFail(error);
}

static void allocateMemory(Kernel& k) {
    printSection("SMART MEMORY ALLOCATION  (" + strategyName(k.memory().strategy()) + ")");
    printProcessTable(k);
    if (k.procs().empty()) return;

    int pid, size;
    if (!askInt("PID: ", pid, 1, 1000000)) return;
    if (!askInt("Size in KB: ", size, 1, 10000000)) return;

    cout << "\n";
    AllocationResult r = k.sysAlloc(pid, size);
    printAllocationResult(r, k);
    printMemoryMap(k);
}

static void freeMemory(Kernel& k) {
    printSection("FREE A MEMORY BLOCK");
    printMemoryTable(k);

    int blockId;
    if (!askInt("Block id to free: ", blockId, 1, 10000000)) return;

    string error;
    int freed = k.sysFree(blockId, error);
    if (freed < 0) {
        printFail(error);
        return;
    }
    printOk("Freed " + kbStr(freed) + ". Neighbouring free blocks were merged automatically.");
    printMemoryMap(k);
}

static void showMemory(Kernel& k) {
    printSection("MEMORY STATUS");
    printMemoryMap(k);
    printMemoryTable(k);
}

static void leakScan(Kernel& k) {
    printSection("MEMORY LEAK DETECTION");
    vector<LeakReport> reports = k.scanLeaks();
    printLeakReports(reports);
    if (reports.empty()) return;

    if (!askYesNo("Reclaim these blocks now?")) {
        printNote("Left as they are. You can scan again any time.");
        return;
    }
    CleanupReport rep = k.reclaimLeaks(reports);
    printCleanupReport(rep, k);
    printMemoryMap(k);
}

static void compareStrategies(Kernel& k) {
    printSection("STRATEGY COMPARISON");
    ComparisonResult cmp = k.memory().analyzer().compareStrategies(k.memory());
    printStrategyComparison(cmp);
}

static void settings(Kernel& k) {
    printSection("SETTINGS");
    PressureThresholds& th = k.memory().analyzer().thresholds();
    cout << "    1) Allocation strategy      (now: " << strategyName(k.memory().strategy()) << ")\n";
    cout << "    2) Pressure thresholds      (now: util " << th.mediumUtilization << "/" << th.highUtilization
         << "%, failures " << th.mediumFailRate << "/" << th.highFailRate << "%)\n";
    cout << "    3) Auto-reclaim on exit     (now: " << (k.autoReclaim() ? "ON" : "OFF") << ")\n";
    cout << "    0) Back\n";

    int choice;
    if (!askInt("Choice: ", choice, 0, 3)) return;

    if (choice == 1) {
        cout << "    1) First Fit   2) Best Fit   3) Worst Fit\n";
        int s;
        if (!askInt("Strategy: ", s, 1, 3)) return;
        Strategy all[] = {Strategy::FIRST_FIT, Strategy::BEST_FIT, Strategy::WORST_FIT};
        k.memory().setStrategy(all[s - 1]);
        printOk("Now using " + strategyName(all[s - 1]) + ".");
    } else if (choice == 2) {
        int mu, hu, mf, hf;
        if (!askInt("Medium pressure when utilization reaches (%): ", mu, 1, 100)) return;
        if (!askInt("High pressure when utilization reaches (%): ", hu, mu, 100)) return;
        if (!askInt("Medium pressure when failed requests reach (%): ", mf, 1, 100)) return;
        if (!askInt("High pressure when failed requests reach (%): ", hf, mf, 100)) return;
        th.mediumUtilization = mu;
        th.highUtilization = hu;
        th.mediumFailRate = mf;
        th.highFailRate = hf;
        k.log().add("CONFIG", "Pressure thresholds set to util " + to_string(mu) + "/" + to_string(hu) +
                              "%, failures " + to_string(mf) + "/" + to_string(hf) + "%");
        printOk("Thresholds updated.");
    } else if (choice == 3) {
        k.setAutoReclaim(!k.autoReclaim());
        printOk(string("Auto-reclaim is now ") + (k.autoReclaim() ? "ON. Leaked memory is reclaimed as soon as a process exits."
                                                                  : "OFF. Run the leak scan yourself."));
    }
}

// ---------------------------------------------------------------------------
// Guided demo: walks through all three functionalities on a fresh kernel.
// ---------------------------------------------------------------------------

static void demoStep(int n, const string& title, const string& story) {
    printSection("DEMO STEP " + to_string(n) + ": " + title);
    cout << "  " << paint(story, C_GRAY) << "\n";
}

static int firstBlockOf(const Kernel& k, int pid) {
    vector<MemoryBlock> owned = k.memory().blocksOwnedBy(pid);
    return owned.empty() ? -1 : owned.front().id;
}

static void runDemo(int totalKB) {
    Kernel k(totalKB, Strategy::BEST_FIT);
    auto kb = [totalKB](int v) { return max(1, v * totalKB / 1024); };   // scale with memory size
    string error;

    demoStep(1, "BOOT AND CREATE PROCESSES",
             "The kernel starts with one big free block. Five processes are created.");
    printBanner(k);
    int shell = k.createProcess("shell");
    int editor = k.createProcess("editor");
    int compiler = k.createProcess("compiler");
    int browser = k.createProcess("browser");
    int logger = k.createProcess("logger");
    printProcessTable(k);
    pauseForUser();

    demoStep(2, "FILL MEMORY", "Each process asks for some memory. Everything fits.");
    printAllocationResult(k.sysAlloc(shell, kb(100)), k);
    printAllocationResult(k.sysAlloc(editor, kb(250)), k);
    printAllocationResult(k.sysAlloc(compiler, kb(150)), k);
    printAllocationResult(k.sysAlloc(browser, kb(200)), k);
    printAllocationResult(k.sysAlloc(logger, kb(120)), k);
    printMemoryMap(k);
    pauseForUser();

    demoStep(3, "MAKE SOME HOLES", "The editor and the browser free their memory. Now there are gaps.");
    int editorBlock = firstBlockOf(k, editor);
    int browserBlock = firstBlockOf(k, browser);
    k.sysFree(editorBlock, error);
    k.sysFree(browserBlock, error);
    printOk("editor freed block #" + to_string(editorBlock) + ", browser freed block #" + to_string(browserBlock));
    showMemory(k);
    pauseForUser();

    demoStep(4, "BEST FIT IN ACTION",
             "The shell asks for 180 KB. First Fit would take the first hole that fits. "
             "Best Fit picks the tightest one and wastes less.");
    printAllocationResult(k.sysAlloc(shell, kb(180)), k);
    printMemoryMap(k);
    pauseForUser();

    demoStep(5, "ANOTHER REQUEST", "The compiler asks for 230 KB. Only one hole is big enough.");
    printAllocationResult(k.sysAlloc(compiler, kb(230)), k);
    printMemoryMap(k);
    pauseForUser();

    demoStep(6, "FRAGMENTATION WARNING",
             "The logger asks for 230 KB. There is enough free memory in total, "
             "but no single piece is big enough.");
    printAllocationResult(k.sysAlloc(logger, kb(230)), k);
    pauseForUser();

    demoStep(7, "A PROCESS EXITS WITHOUT FREEING",
             "The compiler crashes and exits without freeing its two blocks. "
             "It becomes a ZOMBIE, but its memory is still marked allocated.");
    ExitResult ex = k.exitProcess(compiler);
    printWarn("compiler exited and left " + kbStr(ex.leftKB) + " in " + to_string(ex.leftBlocks) + " block(s)");
    printMemoryMap(k);

    vector<LeakReport> leaks = k.scanLeaks();
    printLeakReports(leaks);
    printNote("Blocks owned by shell and logger are not flagged because those processes are still alive.");
    CleanupReport rep = k.reclaimLeaks(leaks);
    printCleanupReport(rep, k);
    printMemoryMap(k);
    pauseForUser();

    demoStep(8, "RETRY AFTER CLEANUP", "The logger tries its 230 KB request again. This time it works.");
    printAllocationResult(k.sysAlloc(logger, kb(230)), k);
    printMemoryMap(k);
    pauseForUser();

    demoStep(9, "ANALYSIS", "The shell goes to sleep for a while, then the analyzer looks at everything.");
    k.setState(shell, ProcState::SLEEPING, error);
    k.tick(15);
    printAnalysisReport(k);
    pauseForUser();

    demoStep(10, "ACTIVITY LOG", "Everything the memory manager did, in order.");
    printActivityLog(k.log(), 40);

    printSection("DEMO FINISHED");
    printNote("Back in the menu you can try your own processes and requests.");
}

// ---------------------------------------------------------------------------
// Main menu
// ---------------------------------------------------------------------------

static void printMenu(const Kernel& k) {
    MemoryStats s = k.memory().analyzer().stats(k.memory());
    printSection("MAIN MENU");
    cout << "  " << paint("tick " + to_string(k.ticks()) + "  |  " + to_string(k.procs().size()) +
                          " processes  |  " + kbStr(s.allocated) + " used, " + kbStr(s.freeKB) + " free  |  " +
                          strategyName(k.memory().strategy()), C_GRAY) << "\n\n";

    cout << paint("  Processes", C_BOLD) << "\n";
    cout << "    1) Create a process\n";
    cout << "    2) Change process state / terminate\n";
    cout << "    3) Show process table\n";
    cout << paint("  Memory (smart allocation)", C_BOLD) << "\n";
    cout << "    4) Allocate memory\n";
    cout << "    5) Free a memory block\n";
    cout << "    6) Show memory map and table\n";
    cout << paint("  Leak detection", C_BOLD) << "\n";
    cout << "    7) Scan for leaks and reclaim\n";
    cout << paint("  Analysis", C_BOLD) << "\n";
    cout << "    8) Memory usage & optimization report\n";
    cout << "    9) Compare allocation strategies\n";
    cout << paint("  System", C_BOLD) << "\n";
    cout << "   10) Settings (strategy, thresholds, auto-reclaim)\n";
    cout << "   11) Activity log\n";
    cout << "   12) Run the guided demo\n";
    cout << "    0) Shut down\n";
}

int main(int argc, char** argv) {
    setupConsole();

    int totalKB = 1024;
    bool demoOnly = false;

    for (int i = 1; i < argc; i++) {
        string arg = argv[i];
        if (arg == "--demo") {
            demoOnly = true;
        } else if (arg == "--no-color") {
            g_useColor = false;
        } else if (arg == "--memory" && i + 1 < argc) {
            totalKB = atoi(argv[++i]);
            if (totalKB < 64) {
                cerr << "Memory size should be at least 64 KB.\n";
                return 1;
            }
        } else if (arg == "--help" || arg == "-h") {
            cout << "Usage: " << argv[0] << " [--demo] [--memory KB] [--no-color]\n";
            return 0;
        } else {
            cerr << "Unknown option: " << arg << " (try --help)\n";
            return 1;
        }
    }

    if (demoOnly) {
        g_pauses = false;
        runDemo(totalKB);
        return 0;
    }

    Kernel kernel(totalKB, Strategy::BEST_FIT);
    printBanner(kernel);

    while (!g_inputClosed) {
        printMenu(kernel);
        int choice;
        if (!askInt("Select an option: ", choice, 0, 12)) break;

        switch (choice) {
            case 1:  createProcess(kernel); break;
            case 2:  changeState(kernel); break;
            case 3:  printSection("PROCESSES"); printProcessTable(kernel); break;
            case 4:  allocateMemory(kernel); break;
            case 5:  freeMemory(kernel); break;
            case 6:  showMemory(kernel); break;
            case 7:  leakScan(kernel); break;
            case 8:  printAnalysisReport(kernel); break;
            case 9:  compareStrategies(kernel); break;
            case 10: settings(kernel); break;
            case 11: printSection("ACTIVITY LOG"); printActivityLog(kernel.log()); break;
            case 12: runDemo(totalKB); break;
            case 0:
                printSection("SHUTTING DOWN");
                printNote("Ran for " + to_string(kernel.ticks()) + " ticks, handled " +
                          to_string(kernel.memory().successCount() + kernel.memory().failureCount()) +
                          " allocation requests. Bye.");
                return 0;
        }
        pauseForUser();
    }
    return 0;
}
