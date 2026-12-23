// See coop_detour.h. x86-64 Windows only; elsewhere it always answers NULL (the feature that asked stays off).
#include "coop_detour.h"
#include <string.h>

// A compiler's function start: register saves, the stack frame, register copies, a constant. No relative address.
static size_t movable(const uint8_t *p) {
    if (p[0] >= 0x50 && p[0] <= 0x57) return 1;                                         // push r
    if (p[0] == 0x41 && p[1] >= 0x50 && p[1] <= 0x57) return 2;                         // push r8..r15
    if (p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xec) return 4;                         // sub rsp, imm8
    if (p[0] == 0x48 && p[1] == 0x81 && p[2] == 0xec) return 7;                         // sub rsp, imm32
    if ((p[0] & 0xf8) == 0x48 && (p[1] == 0x89 || p[1] == 0x8b) && p[2] >= 0xc0) return 3;  // mov r64, r64
    if ((p[0] & 0xfe) == 0x48 && p[1] >= 0xb8 && p[1] <= 0xbf) return 10;               // mov r64, imm64
    return 0;
}
size_t coop_detour_span(const uint8_t *code, size_t need) {
    size_t n = 0;
    while (n < need) {
        size_t k = movable(code + n);
        if (!k) return 0;
        n += k;
    }
    return n;
}
#if defined(_WIN32) && defined(__x86_64__)
#include <windows.h>
#define JUMP 14  // jmp [rip+0]; address
static void put_jump(uint8_t *at, const void *to) {
    static const uint8_t op[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(at, op, 6);
    memcpy(at + 6, &to, 8);
}
void *coop_detour(void *function, void *hook) {
    uint8_t *f = function;
    size_t n = f && hook ? coop_detour_span(f, JUMP) : 0;
    if (!n) return NULL;
    uint8_t *t = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!t) return NULL;
    memcpy(t, f, n);
    put_jump(t + n, f + n);
    DWORD old;
    if (!VirtualProtect(t, 4096, PAGE_EXECUTE_READ, &old) || !VirtualProtect(f, JUMP, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(t, 0, MEM_RELEASE);
        return NULL;
    }
    put_jump(f, hook);
    VirtualProtect(f, JUMP, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, JUMP);
    FlushInstructionCache(GetCurrentProcess(), t, n + JUMP);
    return t;
}
#else
void *coop_detour(void *function, void *hook) { (void)function, (void)hook; return NULL; }
#endif
