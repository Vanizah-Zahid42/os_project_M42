// Windows console setup, kept in its own file on purpose.
//
// windows.h defines a type called 'byte', and C++17 has 'std::byte'.
// In a file with 'using namespace std' the two collide and the build fails.
// So this one file talks to Windows directly and does not use the std
// namespace. Every other file in the project is unaffected.

#include "console.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

void setupConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode)) {
        SetConsoleMode(out, mode | 0x0004);   // ENABLE_VIRTUAL_TERMINAL_PROCESSING
    }
#endif
}
