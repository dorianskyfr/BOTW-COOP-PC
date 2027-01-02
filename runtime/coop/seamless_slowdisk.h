// BOTW Seamless Coop, tests only: SAVAGEWIND_SLOW_DISK=<ms>, every write put through to the disk takes that much longer. What
// makes the game wait for the disk shows at once ("slow:" lines). Plain C, no game.
#pragma once
#include <stdlib.h>
#ifdef _WIN32
__declspec(dllimport) void __stdcall Sleep(unsigned long);
#else
#include <unistd.h>
#endif
static inline void slow_disk(void) {
    static int ms = -1;
    if (ms < 0) { const char *v = getenv("SAVAGEWIND_SLOW_DISK"); ms = v ? atoi(v) : 0; }
    if (ms <= 0) return;
#ifdef _WIN32
    Sleep((unsigned long)ms);
#else
    usleep((unsigned)ms * 1000u);
#endif
}
