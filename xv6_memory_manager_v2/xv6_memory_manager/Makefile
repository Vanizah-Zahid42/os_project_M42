# Build on Ubuntu:   sudo apt install build-essential
# Build on MSYS2:    pacman -S mingw-w64-ucrt-x86_64-gcc make   (use the UCRT64 terminal)
#   make          build the simulator (./os_sim)
#   make run      start the interactive menu
#   make demo     run the guided demo of all three functionalities
#   make test     build and run the test cases

CXX      ?= g++
# -Wno-free-nonheap-object hides a known false warning in new GCC versions (harmless)
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2 -Wno-free-nonheap-object
CXXFLAGS += -I.

# On Windows (MSYS2) the compiler adds .exe to program names.
ifeq ($(OS),Windows_NT)
EXE = .exe
else
EXE =
endif

APP   = os_sim$(EXE)
TESTS = tests/run_tests$(EXE)

CORE    = kernel.cpp memory_manager.cpp smart_allocator.cpp leak_detector.cpp memory_analyzer.cpp
UI      = ui/display.cpp console.cpp
HEADERS = $(wildcard *.h) ui/display.h

all: $(APP)

$(APP): main.cpp $(CORE) $(UI) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ main.cpp $(CORE) $(UI)

$(TESTS): tests/test_memory.cpp $(CORE) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ tests/test_memory.cpp $(CORE)

run: $(APP)
	./$(APP)

demo: $(APP)
	./$(APP) --demo

test: $(TESTS)
	./$(TESTS)

clean:
	rm -f os_sim os_sim.exe tests/run_tests tests/run_tests.exe

.PHONY: all run demo test clean
