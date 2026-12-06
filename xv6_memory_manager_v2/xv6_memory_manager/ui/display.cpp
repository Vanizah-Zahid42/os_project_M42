#include "display.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace std;

bool g_useColor = true;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

string paint(const string& text, const string& color) {
    if (!g_useColor || color.empty()) return text;
    return color + text + C_RESET;
}

string fmtPercent(double value, int decimals) {
    ostringstream out;
    out << fixed << setprecision(decimals) << value << "%";
    return out.str();
}

string padRight(const string& s, size_t width) {
    return s.size() >= width ? s : s + string(width - s.size(), ' ');
}

string padLeft(const string& s, size_t width) {
    return s.size() >= width ? s : string(width - s.size(), ' ') + s;
}

string repeatStr(const string& s, int times) {
    string out;
    for (int i = 0; i < times; i++) out += s;
    return out;
}

// Each process gets its own colour so you can follow it around the map.
string pidColor(int pid) {
    static const int palette[] = {39, 208, 141, 42, 205, 220, 51, 170, 118, 214, 99, 45};
    int code = palette[(pid - 1 + 1200) % 12];
    return "\033[38;5;" + to_string(code) + "m";
}

static char pidSymbol(int pid) {
    static const string symbols = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    return symbols[(pid - 1 + 3500) % symbols.size()];
}

static string fullBar()  { return g_useColor ? "\xE2\x96\x88" : "#"; }   // █
static string emptyBar() { return g_useColor ? "\xE2\x96\x91" : "-"; }   // ░

static string ownerName(const Kernel& k, int pid) {
    auto it = k.procs().find(pid);
    return it == k.procs().end() ? "(gone)" : it->second.name;
}

static bool isLeaked(const Kernel& k, int pid) {
    auto it = k.procs().find(pid);
    return it == k.procs().end() || it->second.state == ProcState::ZOMBIE;
}

// ---------------------------------------------------------------------------
// Table
// ---------------------------------------------------------------------------

Table::Table(const vector<string>& headers)
    : headers_(headers), rightAligned_(headers.size(), false) {}

void Table::addRow(const vector<string>& cells, const string& color) {
    vector<string> row = cells;
    row.resize(headers_.size());
    rows_.push_back(row);
    rowColors_.push_back(color);
}

void Table::alignRight(size_t column) {
    if (column < rightAligned_.size()) rightAligned_[column] = true;
}

void Table::print(int indent) const {
    size_t cols = headers_.size();
    vector<size_t> width(cols);
    for (size_t c = 0; c < cols; c++) {
        width[c] = headers_[c].size();
        for (const vector<string>& row : rows_) width[c] = max(width[c], row[c].size());
    }

    string pad(indent, ' ');
    auto border = [&](const string& left, const string& mid, const string& right) {
        string line = pad + left;
        for (size_t c = 0; c < cols; c++) {
            line += repeatStr("\xE2\x94\x80", (int)width[c] + 2);   // ─
            line += (c + 1 < cols) ? mid : right;
        }
        cout << paint(line, C_GRAY) << "\n";
    };
    string bar = paint("\xE2\x94\x82", C_GRAY);   // │

    border("\xE2\x94\x8C", "\xE2\x94\xAC", "\xE2\x94\x90");   // ┌ ┬ ┐
    cout << pad << bar;
    for (size_t c = 0; c < cols; c++)
        cout << " " << paint(padRight(headers_[c], width[c]), C_BOLD) << " " << bar;
    cout << "\n";
    border("\xE2\x94\x9C", "\xE2\x94\xBC", "\xE2\x94\xA4");   // ├ ┼ ┤

    for (size_t r = 0; r < rows_.size(); r++) {
        cout << pad << bar;
        for (size_t c = 0; c < cols; c++) {
            string cell = rightAligned_[c] ? padLeft(rows_[r][c], width[c])
                                           : padRight(rows_[r][c], width[c]);
            cout << " " << paint(cell, rowColors_[r]) << " " << bar;
        }
        cout << "\n";
    }
    border("\xE2\x94\x94", "\xE2\x94\xB4", "\xE2\x94\x98");   // └ ┴ ┘
}

// ---------------------------------------------------------------------------
// Headings and status lines
// ---------------------------------------------------------------------------

void printBanner(const Kernel& k) {
    string rule = repeatStr("\xE2\x95\x90", 66);   // ═
    cout << "\n" << paint(rule, C_BLUE) << "\n";
    cout << paint("   xv6-sim  |  Operating System Simulator  |  Memory Manager", C_BOLD) << "\n";
    cout << paint(rule, C_BLUE) << "\n";
    cout << paint("   kernel: booting...", C_GRAY) << "\n";
    cout << "   memory manager  : " << kbStr(k.totalMemory()) << " simulated RAM, "
         << strategyName(k.memory().strategy()) << "\n";
    cout << "   leak detector   : ready (auto-reclaim "
         << (k.autoReclaim() ? "on" : "off") << ")\n";
    cout << "   usage analyzer  : ready\n";
    cout << paint("   init: kernel is up, waiting for requests", C_GREEN) << "\n";
}

void printSection(const string& title) {
    string rule = repeatStr("\xE2\x95\x90", 66);
    cout << "\n" << paint(rule, C_BLUE) << "\n";
    cout << "  " << paint(title, C_BOLD) << "\n";
    cout << paint(rule, C_BLUE) << "\n";
}

void printSubsection(const string& title) {
    cout << "\n  " << paint(title, C_BOLD + C_CYAN) << "\n";
    cout << "  " << paint(repeatStr("\xE2\x94\x80", (int)title.size()), C_GRAY) << "\n";
}

void printOk(const string& text)   { cout << "  " << paint("\xE2\x9C\x94 " + text, C_GREEN) << "\n"; }   // ✔
void printFail(const string& text) { cout << "  " << paint("\xE2\x9C\x98 " + text, C_RED) << "\n"; }     // ✘
void printWarn(const string& text) { cout << "  " << paint("\xE2\x9A\xA0 " + text, C_YELLOW) << "\n"; }  // ⚠
void printNote(const string& text) { cout << "  " << paint(text, C_GRAY) << "\n"; }

// ---------------------------------------------------------------------------
// Charts
// ---------------------------------------------------------------------------

void printBarChart(const string& title, const vector<ChartBar>& bars, const string& unit, int width) {
    cout << "\n  " << paint(title, C_BOLD) << "\n";
    if (bars.empty()) {
        printNote("  (nothing to show)");
        return;
    }

    double maxValue = 0;
    size_t labelWidth = 0;
    for (const ChartBar& b : bars) {
        maxValue = max(maxValue, b.value);
        labelWidth = max(labelWidth, b.label.size());
    }

    for (const ChartBar& b : bars) {
        int length = maxValue > 0 ? (int)round(b.value / maxValue * width) : 0;
        if (b.value > 0 && length == 0) length = 1;

        ostringstream value;
        if (unit == "%") value << fmtPercent(b.value);
        else value << (long)round(b.value) << unit;

        cout << "    " << padRight(b.label, labelWidth) << " " << paint("\xE2\x94\x82", C_GRAY)
             << paint(repeatStr(fullBar(), length), b.color.empty() ? C_BLUE : b.color)
             << " " << value.str() << "\n";
    }
}

void printGauge(const string& label, double percent, double medium, double high, int width) {
    double clamped = max(0.0, min(100.0, percent));
    int filled = (int)round(clamped / 100.0 * width);
    string color = percent >= high ? C_RED : (percent >= medium ? C_YELLOW : C_GREEN);

    cout << "  " << padRight(label, 26) << "[" << paint(repeatStr(fullBar(), filled), color)
         << paint(repeatStr(emptyBar(), width - filled), C_GRAY) << "] "
         << paint(fmtPercent(percent), color) << "\n";
}

// ---------------------------------------------------------------------------
// Memory views
// ---------------------------------------------------------------------------

void printMemoryMap(const Kernel& k) {
    const MemoryTable& t = k.memory().table();
    const int cells = 64;
    double perCell = (double)t.totalSize / cells;

    ostringstream scale;
    scale << fixed << setprecision(perCell < 10 ? 1 : 0) << perCell;
    printSubsection("Memory map  (" + kbStr(t.totalSize) + ", each cell is about " + scale.str() + " KB)");

    string left = "0 KB";
    string right = kbStr(t.totalSize);
    cout << "  " << paint(left + string(cells + 2 - left.size() - right.size(), ' ') + right, C_GRAY) << "\n";

    cout << "  [";
    size_t bi = 0;
    for (int c = 0; c < cells; c++) {
        int address = (int)((c + 0.5) * perCell);
        while (bi + 1 < t.blocks.size() && address > t.blocks[bi].end()) bi++;
        const MemoryBlock& b = t.blocks[bi];

        if (b.isFree()) {
            cout << (g_useColor ? paint("\xE2\x96\x91", C_GRAY) : ".");
        } else if (isLeaked(k, b.pid)) {
            cout << (g_useColor ? paint("\xE2\x96\x93", C_RED) : "x");   // ▓
        } else {
            cout << (g_useColor ? paint("\xE2\x96\x88", pidColor(b.pid)) : string(1, pidSymbol(b.pid)));
        }
    }
    cout << "]\n";

    // Legend: one entry per owner that currently holds memory, plus free.
    vector<string> legend;
    vector<int> seen;
    for (const MemoryBlock& b : t.blocks) {
        if (b.isFree() || find(seen.begin(), seen.end(), b.pid) != seen.end()) continue;
        seen.push_back(b.pid);

        string mark;
        if (isLeaked(k, b.pid)) mark = g_useColor ? paint("\xE2\x96\x93", C_RED) : "x";
        else mark = g_useColor ? paint("\xE2\x96\x88", pidColor(b.pid)) : string(1, pidSymbol(b.pid));

        string text = "P" + to_string(b.pid) + " " + ownerName(k, b.pid) + " " +
                      kbStr(k.memory().memoryHeldBy(b.pid));
        if (isLeaked(k, b.pid)) text += " (leaked)";
        legend.push_back(mark + " " + text);
    }
    string freeMark = g_useColor ? paint("\xE2\x96\x91", C_GRAY) : ".";
    legend.push_back(freeMark + " free " + kbStr(SmartAllocator::totalFree(t)));

    cout << "  ";
    for (size_t i = 0; i < legend.size(); i++) {
        cout << legend[i] << "    ";
        if ((i + 1) % 3 == 0 && i + 1 < legend.size()) cout << "\n  ";
    }
    cout << "\n";
}

void printMemoryTable(const Kernel& k) {
    printSubsection("Shared memory table");
    Table table({"Block", "Start", "End", "Size", "Status", "PID", "Owner", "Owner state"});
    table.alignRight(1);
    table.alignRight(2);
    table.alignRight(3);

    for (const MemoryBlock& b : k.memory().table().blocks) {
        if (b.isFree()) {
            table.addRow({"#" + to_string(b.id), to_string(b.start), to_string(b.end()),
                          kbStr(b.size), "FREE", "-", "-", "-"}, C_GRAY);
            continue;
        }
        auto it = k.procs().find(b.pid);
        string state = it == k.procs().end() ? "GONE" : stateName(it->second.state);
        string color = isLeaked(k, b.pid) ? C_RED : pidColor(b.pid);
        table.addRow({"#" + to_string(b.id), to_string(b.start), to_string(b.end()), kbStr(b.size),
                      "ALLOCATED", to_string(b.pid), ownerName(k, b.pid), state}, color);
    }
    table.print();
}

void printFreeBlocks(const MemoryTable& mem) {
    Table table({"Free block", "Start", "End", "Size"});
    table.alignRight(1);
    table.alignRight(2);
    table.alignRight(3);
    for (const MemoryBlock& b : mem.blocks) {
        if (b.isFree())
            table.addRow({"#" + to_string(b.id), to_string(b.start), to_string(b.end()), kbStr(b.size)});
    }
    table.print(4);
}

void printProcessTable(const Kernel& k) {
    printSubsection("Process table");
    if (k.procs().empty()) {
        printNote("No processes yet. Create one from the menu.");
        return;
    }

    Table table({"PID", "Name", "State", "Blocks", "Memory held", "Created at"});
    table.alignRight(0);
    table.alignRight(3);
    table.alignRight(4);
    table.alignRight(5);

    for (const auto& entry : k.procs()) {
        const Proc& p = entry.second;
        int blocks = (int)k.memory().blocksOwnedBy(p.pid).size();
        string color = p.state == ProcState::ZOMBIE ? C_RED : pidColor(p.pid);
        table.addRow({to_string(p.pid), p.name, stateName(p.state), to_string(blocks),
                      kbStr(k.memory().memoryHeldBy(p.pid)), "tick " + to_string(p.createdAt)}, color);
    }
    table.print();
}

// ---------------------------------------------------------------------------
// Functionality 1 output
// ---------------------------------------------------------------------------

void printAllocationResult(const AllocationResult& r, const Kernel& k) {
    string who = k.procLabel(r.pid);

    if (r.success) {
        const MemoryTable& t = k.memory().table();
        int index = SmartAllocator::findIndex(t, r.blockId);
        int end = index >= 0 ? t.blocks[index].end() : r.start + r.requested - 1;

        printOk("Allocated " + kbStr(r.requested) + " to " + who + " -> block #" + to_string(r.blockId) +
                " [" + to_string(r.start) + " - " + to_string(end) + "]");
        cout << "      Strategy        : " << strategyName(r.strategy) << " ("
             << r.candidates << " free block" << (r.candidates == 1 ? " was" : "s were")
             << " big enough)\n";
        cout << "      Block chosen    : a " << kbStr(r.holeSize) << " free block\n";
        if (r.leftover > 0)
            cout << "      Unused space    : " << kbStr(r.leftover) << " split off as a new free block\n";
        else
            cout << "      Unused space    : none, it was a perfect fit\n";
    } else {
        printFail("Allocation failed for " + who + " (" + kbStr(r.requested) + "): " + r.message);
    }

    if (!r.warning.empty()) {
        if (r.fragmentationWarning) {
            cout << "\n";
            printWarn("FRAGMENTATION WARNING");
            cout << "      " << paint(r.warning, C_YELLOW) << "\n";
            cout << "      Free blocks right now:\n";
            printFreeBlocks(k.memory().table());
        } else {
            printWarn(r.warning);
        }
    }
}

// ---------------------------------------------------------------------------
// Functionality 2 output
// ---------------------------------------------------------------------------

void printLeakReports(const vector<LeakReport>& reports) {
    printSubsection("Leak scan results");
    if (reports.empty()) {
        printOk("No leaks found. Every allocated block belongs to a live process.");
        return;
    }

    int total = 0;
    Table table({"Block", "PID", "Owner", "Start", "Size", "Why it was flagged"});
    table.alignRight(1);
    table.alignRight(3);
    table.alignRight(4);
    for (const LeakReport& r : reports) {
        table.addRow({"#" + to_string(r.blockId), to_string(r.pid), r.owner, to_string(r.start),
                      kbStr(r.size), r.reason}, C_RED);
        total += r.size;
    }
    table.print();
    printWarn(to_string(reports.size()) + " possible leak(s), " + kbStr(total) + " stuck in memory.");
}

void printCleanupReport(const CleanupReport& rep, const Kernel& k) {
    printSubsection("Memory Cleanup Report");

    Table table({"Measure", "Before", "After", "Change"});
    table.alignRight(1);
    table.alignRight(2);
    table.alignRight(3);

    auto signedKB = [](int v) { return (v > 0 ? "+" : "") + kbStr(v); };
    ostringstream fragChange;
    fragChange << showpos << fixed << setprecision(1)
               << (rep.fragmentationAfter - rep.fragmentationBefore) << "%";

    table.addRow({"Free memory", kbStr(rep.freeBefore), kbStr(rep.freeAfter),
                  signedKB(rep.freeAfter - rep.freeBefore)});
    table.addRow({"Largest free block", kbStr(rep.largestBefore), kbStr(rep.largestAfter),
                  signedKB(rep.largestAfter - rep.largestBefore)});
    table.addRow({"External fragmentation", fmtPercent(rep.fragmentationBefore),
                  fmtPercent(rep.fragmentationAfter), fragChange.str()});
    table.print();

    cout << "\n";
    cout << "  Flagged as leaked        : " << rep.flaggedBlocks << " block(s), " << kbStr(rep.flaggedKB) << "\n";
    cout << "  Reclaimed                : " << paint(to_string(rep.reclaimedBlocks) + " block(s), " +
                                                     kbStr(rep.reclaimedKB), C_GREEN) << "\n";
    cout << "  Skipped (not safe)       : " << rep.skipped.size() << " block(s)\n";
    cout << "  Active processes' memory : " << rep.protectedBlocks << " block(s), "
         << kbStr(rep.protectedKB) << " left untouched\n";

    for (const SkippedBlock& s : rep.skipped)
        printWarn("Block #" + to_string(s.report.blockId) + " was not reclaimed: " + s.why);

    if (!rep.reapedPids.empty()) {
        string list;
        for (size_t i = 0; i < rep.reapedPids.size(); i++) {
            if (i) list += ", ";
            list += to_string(rep.reapedPids[i]);
        }
        cout << "  Processes reaped         : PID " << list << " (slots released)\n";
    }

    if (rep.reclaimedKB > 0) {
        double share = k.totalMemory() > 0 ? rep.reclaimedKB * 100.0 / k.totalMemory() : 0;
        printOk(kbStr(rep.reclaimedKB) + " is available again (" + fmtPercent(share) + " of total memory).");
    } else if (rep.flaggedBlocks == 0) {
        printNote("Nothing was flagged, so there was nothing to reclaim.");
    }
}

// ---------------------------------------------------------------------------
// Functionality 3 output
// ---------------------------------------------------------------------------

void printStrategyComparison(const ComparisonResult& cmp) {
    printSubsection("Allocation strategy comparison");
    if (cmp.usedSampleWorkload)
        printNote("No requests recorded yet, so a built-in sample workload was used.");
    printNote("Same " + to_string(cmp.requestCount) +
              " requests (and frees) replayed on an empty memory for each strategy.");

    Table table({"Strategy", "Succeeded", "Failed", "Utilization", "Fragmentation", "Largest free", ""});
    for (size_t c = 1; c <= 5; c++) table.alignRight(c);

    vector<ChartBar> bars;
    for (const StrategyResult& r : cmp.results) {
        string tag;
        if (r.strategy == cmp.best) tag = "* best";
        if (r.isCurrent) tag += tag.empty() ? "(current)" : " (current)";

        table.addRow({strategyName(r.strategy), to_string(r.successes), to_string(r.failures),
                      fmtPercent(r.utilization), fmtPercent(r.fragmentation), kbStr(r.largestFree), tag},
                     r.strategy == cmp.best ? C_GREEN : "");

        int total = r.successes + r.failures;
        bars.push_back({strategyName(r.strategy), total ? r.successes * 100.0 / total : 0.0,
                        r.strategy == cmp.best ? C_GREEN : C_BLUE});
    }
    table.print();
    printBarChart("Allocation success rate per strategy", bars, "%");

    cout << "\n";
    printOk("Recommended strategy for this request pattern: " + strategyName(cmp.best));
}

void printAnalysisReport(const Kernel& k) {
    const MemoryManager& mm = k.memory();
    const MemoryAnalyzer& an = mm.analyzer();
    const PressureThresholds& th = an.thresholds();

    MemoryStats s = an.stats(mm);
    PressureResult pr = an.pressure(s);
    Prediction pred = an.predict(mm, s);
    ComparisonResult cmp = an.compareStrategies(mm);
    vector<string> tips = an.suggestions(mm, k.procs(), k.ticks(), s, pr, pred, cmp);

    printSection("MEMORY USAGE & OPTIMIZATION REPORT   (tick " + to_string(k.ticks()) + ")");

    printSubsection("Summary");
    Table table({"Metric", "Value"});
    table.alignRight(1);
    table.addRow({"Total memory", kbStr(s.total)});
    table.addRow({"Allocated memory", kbStr(s.allocated)});
    table.addRow({"Free memory", kbStr(s.freeKB)});
    table.addRow({"Utilization", fmtPercent(s.utilization)});
    table.addRow({"Allocated blocks", to_string(s.allocatedBlocks)});
    table.addRow({"Free blocks", to_string(s.freeBlocks)});
    table.addRow({"Largest free block", kbStr(s.largestFree)});
    table.addRow({"External fragmentation", fmtPercent(s.fragmentation)});
    table.addRow({"Allocation requests", to_string(s.requests)});
    table.addRow({"  succeeded", to_string(s.successes)});
    table.addRow({"  failed", to_string(s.failures)});
    table.addRow({"Success rate", s.requests ? fmtPercent(s.successRate) : "-"});
    table.addRow({"Current strategy", strategyName(mm.strategy())});
    table.print();

    printSubsection("Gauges");
    printGauge("Memory utilization", s.utilization, th.mediumUtilization, th.highUtilization);
    printGauge("External fragmentation", s.fragmentation, 30.0, 60.0);
    printGauge("Failed requests", s.failRate, th.mediumFailRate, th.highFailRate);

    printSubsection("Memory pressure");
    string color = pr.level == Pressure::HIGH ? C_RED : (pr.level == Pressure::MEDIUM ? C_YELLOW : C_GREEN);
    cout << "  Level: " << paint("[ " + pressureName(pr.level) + " ]", C_BOLD + color) << "\n";
    cout << "  " << pr.reason << "\n";
    printNote("Thresholds: utilization " + fmtPercent(th.mediumUtilization, 0) + " / " +
              fmtPercent(th.highUtilization, 0) + ", failed requests " + fmtPercent(th.mediumFailRate, 0) +
              " / " + fmtPercent(th.highFailRate, 0) + "  (medium / high)");

    // Who is using the memory.
    vector<ChartBar> perProcess;
    vector<int> seen;
    for (const MemoryBlock& b : mm.table().blocks) {
        if (b.isFree() || find(seen.begin(), seen.end(), b.pid) != seen.end()) continue;
        seen.push_back(b.pid);
        string label = "P" + to_string(b.pid) + " " + ownerName(k, b.pid);
        string barColor = isLeaked(k, b.pid) ? C_RED : pidColor(b.pid);
        perProcess.push_back({label, (double)mm.memoryHeldBy(b.pid), barColor});
    }
    perProcess.push_back({"free", (double)s.freeKB, C_GRAY});
    printBarChart("Memory held per process", perProcess, " KB");

    // What the free space looks like. Lots of short bars = fragmentation.
    vector<ChartBar> holes;
    for (const MemoryBlock& b : mm.table().blocks) {
        if (b.isFree())
            holes.push_back({"#" + to_string(b.id) + " @" + to_string(b.start), (double)b.size, C_GREEN});
    }
    printBarChart("Free block sizes (where free memory actually is)", holes, " KB");

    printMemoryMap(k);

    printSubsection("Prediction");
    if (pred.enoughData) {
        cout << "  Looked at the last " << pred.window << " operations\n";
        cout << "  Average request size           : " << kbStr((int)round(pred.avgRequest)) << "\n";
        ostringstream net;
        net << showpos << fixed << setprecision(1) << pred.netPerOperation << " KB";
        cout << "  Net change per operation       : " << net.str() << "\n";
        cout << "  Average requests that still fit: " << pred.fitsNow << "\n";
    }
    cout << "  " << paint(pred.summary, pred.enoughData && (pred.fitsNow == 0 ||
                         (pred.operationsUntilFull >= 0 && pred.operationsUntilFull <= 5)) ? C_YELLOW : "") << "\n";

    printStrategyComparison(cmp);

    printSubsection("Suggestions");
    for (size_t i = 0; i < tips.size(); i++)
        cout << "  " << (i + 1) << ". " << tips[i] << "\n";
}

void printActivityLog(const ActivityLog& log, size_t lastN) {
    const vector<LogEntry>& entries = log.entries();
    printSubsection("Activity log");
    if (entries.empty()) {
        printNote("Nothing logged yet.");
        return;
    }

    size_t from = entries.size() > lastN ? entries.size() - lastN : 0;
    if (from > 0)
        printNote("Showing the last " + to_string(lastN) + " of " + to_string(entries.size()) + " entries.");

    Table table({"Tick", "Type", "Event"});
    table.alignRight(0);
    for (size_t i = from; i < entries.size(); i++) {
        const LogEntry& e = entries[i];
        string color;
        if (e.category == "WARN" || e.category == "LEAK") color = C_YELLOW;
        else if (e.category == "RECLAIM") color = C_GREEN;
        else if (e.category == "BOOT" || e.category == "CONFIG") color = C_GRAY;
        table.addRow({to_string(e.tick), e.category, e.message}, color);
    }
    table.print();
}
