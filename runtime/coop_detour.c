// See coop_detour.h. x86-64 Windows only; elsewhere it always answers NULL (the feature that asked stays off).
#include "coop_detour.h"
#include <string.h>

// mov r64, [rip+disp32] with a plain register (not rsp / rbp, whose [r] form is another one): the only relative one, rewritten.
static int rip_load(const uint8_t *p) {
    int r = p[2] >> 3 & 7;
    return (p[0] == 0x48 && p[1] == 0x8b && (p[2] & 0xc7) == 0x05 && r != 4 && r != 5) ? r : -1;
}
// A compiler's function start: register saves, the stack frame, register copies, a constant, a global read.
static size_t movable(const uint8_t *p) {
    if (p[0] >= 0x50 && p[0] <= 0x57) return 1;                                         // push r
    if (p[0] == 0x41 && p[1] >= 0x50 && p[1] <= 0x57) return 2;                         // push r8..r15
    if (p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xec) return 4;                         // sub rsp, imm8
    if (p[0] == 0x48 && p[1] == 0x81 && p[2] == 0xec) return 7;                         // sub rsp, imm32
    if ((p[0] & 0xf8) == 0x48 && (p[1] == 0x89 || p[1] == 0x8b) && p[2] >= 0xc0) return 3;  // mov r64, r64
    if (rip_load(p) >= 0) return 7;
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
// The same instructions at `to`; a relative load becomes the address itself, then the load through it. Returns their size there.
static size_t move_code(uint8_t *to, const uint8_t *f, size_t n) {
    size_t at = 0;
    for (size_t i = 0; i < n;) {
        size_t k = movable(f + i);
        int r = rip_load(f + i);
        if (r < 0) memcpy(to + at, f + i, k), at += k;
        else {
            int32_t disp;
            memcpy(&disp, f + i + 3, 4);
            const uint8_t *p = f + i + 7 + disp;
            to[at] = 0x48, to[at + 1] = (uint8_t)(0xb8 + r), memcpy(to + at + 2, &p, 8);
            to[at + 10] = 0x48, to[at + 11] = 0x8b, to[at + 12] = (uint8_t)(r << 3 | r);
            at += 13;
        }
        i += k;
    }
    return at;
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
    size_t m = move_code(t, f, n);
    put_jump(t + m, f + n);
    DWORD old;
    if (!VirtualProtect(t, 4096, PAGE_EXECUTE_READ, &old) || !VirtualProtect(f, JUMP, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(t, 0, MEM_RELEASE);
        return NULL;
    }
    put_jump(f, hook);
    VirtualProtect(f, JUMP, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, JUMP);
    FlushInstructionCache(GetCurrentProcess(), t, m + JUMP);
    return t;
}
#else
void *coop_detour(void *function, void *hook) { (void)function, (void)hook, (void)move_code; return NULL; }
#endif
