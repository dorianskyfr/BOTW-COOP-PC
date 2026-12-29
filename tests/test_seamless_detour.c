// runtime/coop_detour.c on a function of our own: the hook runs, the original still works through what it returned.
#include "coop_detour.c"
#include <stdio.h>
static int (*orig)(int);
static int calls;
// push rbx; push rsi; push rdi; sub rsp,32; mov rbx,rcx; mov rsi,rcx; lea eax,[rbx+rbx+1]; add rsp,32; pop rdi; pop rsi; pop rbx; ret
static const uint8_t code[] = {0x53, 0x56, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xcb, 0x48, 0x89, 0xce, 0x90,
                               0x8d, 0x44, 0x1b, 0x01, 0x48, 0x83, 0xc4, 0x20, 0x5f, 0x5e, 0x5b, 0xc3};
static int hook(int x) { calls++; return x < 0 ? 0 : orig(x); }
int main(void) {
    int bad = 0;
#define OK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
    static const uint8_t game[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xce, 0x48};
    static const uint8_t call[] = {0x53, 0xe8, 0, 0, 0, 0, 0x53, 0x53, 0x53, 0x53, 0x53, 0x53, 0x53, 0x53, 0x53, 0x53};
    OK(coop_detour_span(game, 14) == 14 && coop_detour_span(call, 14) == 0 && coop_detour_span(code, 13) == 13);
    OK(coop_detour_span(code, 14) == 0);  // (a nop is not a function start: refused)
#if defined(_WIN32) && defined(__x86_64__)
    uint8_t *f = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(f, code, sizeof code);
    int (*fn)(int) = (int (*)(int))(void *)f;
    OK(fn(5) == 11 && !coop_detour(f, (void *)hook) && fn(5) == 11);  // refused: untouched
    f[13] = 0x53, memcpy(f + 14, "\x5b", 1), memcpy(f + 15, code + 14, 12);  // (push rbx; pop rbx instead of the nop)
    orig = (int (*)(int))coop_detour(f, (void *)hook);
    OK(orig != NULL);
    if (orig) OK(fn(5) == 11 && fn(-3) == 0 && fn(20) == 41 && calls == 3);
    // push rbx; push rsi; push rdi; sub rsp,32; mov rsi,rcx; mov rax,[rip+..]; lea eax,[rax+rcx]; add rsp,32; pop..; ret
    static const uint8_t load[] = {0x53, 0x56, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xce, 0x48, 0x8b, 0x05, 0, 0, 0, 0,
                                   0x8d, 0x04, 0x08, 0x48, 0x83, 0xc4, 0x20, 0x5f, 0x5e, 0x5b, 0xc3};
    uint8_t *g = f + 512;
    int64_t *global = (int64_t *)(f + 1024);
    int32_t disp = (int32_t)((uint8_t *)global - (g + 17));
    memcpy(g, load, sizeof load), memcpy(g + 13, &disp, 4), *global = 100;
    fn = (int (*)(int))(void *)g;
    OK(coop_detour_span(g, 14) == 17 && fn(7) == 107);
    orig = (int (*)(int))coop_detour(g, (void *)hook), calls = 0;
    OK(orig != NULL);
    *global = 200;  // (read each time, not a copy)
    if (orig) OK(fn(7) == 207 && fn(-1) == 0 && calls == 2);
#endif
    printf(bad ? "FAILED\n" : "detour ok\n");
    return bad != 0;
}
