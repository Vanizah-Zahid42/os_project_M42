#ifndef DISPLAY_H
#define DISPLAY_H

#include <string>
#include <vector>
#include "../kernel.h"

using namespace std;

// Turned off with --no-color (handy when saving output to a file).
extern bool g_useColor;

const string C_RESET  = "\033[0m";
const string C_BOLD   = "\033[1m";
const string C_DIM    = "\033[2m";
const string C_RED    = "\033[38;5;203m";
const string C_GREEN  = "\033[38;5;78m";
const string C_YELLOW = "\033[38;5;220m";
const string C_BLUE   = "\033[38;5;75m";
const string C_CYAN   = "\033[38;5;80m";
const string C_GRAY   = "\033[38;5;245m";

string paint(const string& text, const string& color);
string fmtPercent(double value, int decimals = 1);
string padRight(const string& s, size_t width);
string padLeft(const string& s, size_t width);
string repeatStr(const string& s, int times);
string pidColor(int pid);

// A simple box-drawn table. Cells must be plain ASCII so widths line up.
class Table {
public:
    explicit Table(const vector<string>& headers);
    void addRow(const vector<string>& cells, const string& color = "");
    void alignRight(size_t column);
    void print(int indent = 2) const;

private:
    vector<string> headers_;
    vector<vector<string>> rows_;
    vector<string> rowColors_;
    vector<bool> rightAligned_;
};

struct ChartBar {
    string label;
    double value;
    string color;
};

void printBanner(const Kernel& k);
void printSection(const string& title);
void printSubsection(const string& title);
void printOk(const string& text);
void printFail(const string& text);
void printWarn(const string& text);
void printNote(const string& text);

void printBarChart(const string& title, const vector<ChartBar>& bars, const string& unit, int width = 36);
void printGauge(const string& label, double percent, double medium, double high, int width = 30);

void printMemoryMap(const Kernel& k);
void printMemoryTable(const Kernel& k);
void printFreeBlocks(const MemoryTable& mem);
void printProcessTable(const Kernel& k);

void printAllocationResult(const AllocationResult& r, const Kernel& k);
void printLeakReports(const vector<LeakReport>& reports);
void printCleanupReport(const CleanupReport& rep, const Kernel& k);
void printAnalysisReport(const Kernel& k);
void printStrategyComparison(const ComparisonResult& cmp);
void printActivityLog(const ActivityLog& log, size_t lastN = 25);

#endif
