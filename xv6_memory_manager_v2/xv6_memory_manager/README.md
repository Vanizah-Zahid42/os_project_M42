# xv6-sim: Memory Manager Module

## Quick start (Ubuntu)

Open a terminal in the folder where you saved `xv6_memory_manager.zip` and run these commands one by one:

```bash
# 1. Install the compiler, make and unzip (only needed once)
sudo apt update
sudo apt install -y build-essential unzip

# 2. Unzip the project and go into the folder
unzip xv6_memory_manager.zip
cd xv6_memory_manager

# 3. Build the simulator
make

# 4. Run the guided demo (shows all three functionalities)
./os_sim --demo

# 5. Run the interactive menu
./os_sim

# 6. Run the test cases
make test
```

Other useful commands:

```bash
./os_sim --memory 2048                  # start with 2048 KB of memory instead of 1024
./os_sim --demo --no-color > demo.txt   # save the demo output to a text file for your report
./os_sim --help                         # show all options
make clean                              # delete the built files
```

If `make` is not available, build by hand:

```bash
g++ -std=c++17 -Wall -O2 -Wno-free-nonheap-object -I. -o os_sim main.cpp kernel.cpp memory_manager.cpp \
    smart_allocator.cpp leak_detector.cpp memory_analyzer.cpp ui/display.cpp console.cpp
./os_sim

g++ -std=c++17 -Wall -O2 -Wno-free-nonheap-object -I. -o tests/run_tests tests/test_memory.cpp kernel.cpp \
    memory_manager.cpp smart_allocator.cpp leak_detector.cpp memory_analyzer.cpp
./tests/run_tests
```

## Quick start (Windows with MSYS2)

1. Install MSYS2 from https://www.msys2.org (keep the default folder `C:\msys64`).
2. From the Start menu open **MSYS2 UCRT64** (the terminal with the yellow/brown icon).
   Use this terminal for everything below, not cmd or PowerShell.
3. Run these commands one by one:

```bash
# 1. Update MSYS2 (if it asks to close the window, close it, reopen MSYS2 UCRT64 and run it again)
pacman -Syu

# 2. Install the compiler, make and unzip (only needed once)
pacman -S --needed mingw-w64-ucrt-x86_64-gcc make unzip

# 3. Go to the folder that has the zip. Windows drives are under /c/, /d/ ...
#    Keep the quotes if the path has spaces. Example for a zip on the Desktop:
cd "/c/Users/<your-windows-username>/Desktop"

# 4. Unzip and go into the project
unzip xv6_memory_manager.zip
cd xv6_memory_manager

# 5. Build, then run
make
./os_sim --demo      # guided demo
./os_sim             # interactive menu
make test            # test cases
```

Notes for MSYS2:
- If `g++` is not found, you opened the wrong terminal. Close it and open **MSYS2 UCRT64**.
- Colours, tables and the memory map show correctly in the MSYS2 terminal. In cmd or PowerShell
  the box characters can look broken. If that happens, run `./os_sim --no-color` or just use the MSYS2 terminal.
- The program is built as `os_sim.exe`. Inside MSYS2 you can still start it as `./os_sim`.

## What it is

A C++ operating system simulator with a central **Kernel** and a **Memory Manager** module.
The module has three functionalities:

1. **Fragmentation-Aware Smart Memory Allocation**: First Fit, Best Fit and Worst Fit, block splitting, merging of neighbouring free blocks, and a fragmentation warning.
2. **Memory Leak Detection and Automatic Reclamation**: flags blocks still held by terminated (ZOMBIE) processes, reclaims them safely, prints a Memory Cleanup Report and keeps an activity log.
3. **Memory Usage Prediction and Optimization Analyzer**: utilization, external fragmentation, success and failure counts, a trend prediction, a Low/Medium/High pressure indicator, a strategy comparison and suggestions.

```
User Interface -> Central Kernel -> Memory Manager -> Functionality -> Results
```

## How it relates to xv6-riscv

The design follows [xv6-riscv](https://github.com/mit-pdos/xv6-riscv):

| xv6 | This simulator |
|---|---|
| `enum procstate { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE }` in `kernel/proc.h` | same states in `proc.h` |
| `exit()` turns a process into a ZOMBIE | `Kernel::exitProcess()` |
| `wait()` / `freeproc()` reaps a zombie and frees its slot | `Kernel::reapFinishedZombies()` |
| `kalloc()` / `kfree()` in `kernel/kalloc.c` | `Kernel::sysAlloc()` / `Kernel::sysFree()` |

xv6's real `kalloc` hands out fixed 4096-byte pages from a free list, so it never has
external fragmentation. This simulator uses variable-sized contiguous blocks instead, so
fragmentation, leaks and allocation strategies can actually be seen and measured.
Everything runs in user space. No real memory or operating system is changed.

## Files

| File | Purpose |
|---|---|
| `main.cpp` | Starts the application: menu, guided demo, command-line options |
| `kernel.h/.cpp` | Central Kernel: process table, clock, request routing |
| `proc.h` | Process states (same as xv6) |
| `memory_block.h` | Memory block (id, start, size, status, pid) and the shared memory table |
| `memory_manager.h/.cpp` | Main memory-management logic, connects the three functionalities |
| `smart_allocator.h/.cpp` | Functionality 1 |
| `leak_detector.h/.cpp` | Functionality 2 |
| `memory_analyzer.h/.cpp` | Functionality 3 |
| `activity_log.h` | Activity log with tick timestamps |
| `console.h/.cpp` | Turns on UTF-8 and colours in the Windows console (does nothing on Linux) |
| `ui/display.h/.cpp` | Tables, memory map, gauges, bar charts, reports |
| `tests/test_memory.cpp` | Test cases for all three functionalities |

## Trying it yourself

1. **Create** a few processes (option 1).
2. **Allocate** memory to them (option 4) and watch the memory map.
3. **Free** some blocks (option 5) to make holes. Then ask for a size that is smaller than the total free memory but bigger than any single hole. You'll get the fragmentation warning.
4. **Terminate** a process that still holds memory (option 2, then 4). Its blocks turn red in the map.
5. **Scan for leaks** (option 7), confirm, and read the Memory Cleanup Report.
6. Open the **analysis report** (option 8) and the **strategy comparison** (option 9).
7. In **Settings** (option 10) you can switch strategy, change the pressure thresholds or turn on auto-reclaim.
