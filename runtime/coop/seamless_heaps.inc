// (BOTW Seamless Coop) The game's small fixed heaps that the co-op's own actors fill.
// PARAMHEAP: the game keeps the parameters of every actor file it has loaded in one heap of 3 MB ("TmpActorParamMgr",
// made once at start), enough for its own actors. Each piece of clothing, weapon or horse of the partners is one more
// file: after about forty different ones it was full, the next actor's parameters came back empty and the game crashed
// reading them (seen 2026-12-25). It is made with PARAM_HEAP bytes (all 420 clothes one after another take 8 MB). SAVAGEWIND_COOP_PARAMHEAP=0: the game's own size.
// HEAPWATCH (developer tool, SAVAGEWIND_COOP_HEAPWATCH=1): every allocation the game's expandable heaps refuse is named in
// the log: which heap, its size, how much was asked, who asked.
#include "../coop_detour.h"

#define A_EXPHEAP_TRYALLOC 0x700000218cull  // sead::ExpHeap::tryAlloc(this, size, alignment)
#define HW_LINES 400
typedef void (*HwFn)(Cpu *);
static HwFn hw_orig;
static unsigned hw_n;

static uint64_t hw_u64(uint64_t a) {
    uint64_t v = 0;
    return (a & 7) || !control_mem_peek(a, &v, sizeof v) ? 0 : v;
}
static void hw_hook(Cpu *c) {
    uint64_t heap = c->x[0], size = c->x[1], lr = c->x[30], fp = c->x[29];
    hw_orig(c);
    if (c->x[0]) return;
    unsigned n = __atomic_fetch_add(&hw_n, 1, __ATOMIC_RELAXED);
    if (n >= HW_LINES) return;
    char name[49] = "?", up[49] = "?", from[160] = "";
    uint64_t s = hw_u64(heap + 0x28), parent = hw_u64(heap + 0x30), ps = parent ? hw_u64(parent + 0x28) : 0;
    if (!s || !control_mem_peek(s, name, sizeof name - 1)) snprintf(name, sizeof name, "?");
    if (!ps || !control_mem_peek(ps, up, sizeof up - 1)) snprintf(up, sizeof up, "?");
    name[48] = up[48] = 0;
    int k = snprintf(from, sizeof from, "%llx", (unsigned long long)lr);
    for (int i = 0; i < 9 && fp && k < (int)sizeof from - 16; i++) {
        uint64_t up_fp = hw_u64(fp);
        k += snprintf(from + k, sizeof from - k, " %llx", (unsigned long long)hw_u64(fp + 8));
        if (up_fp <= fp) break;
        fp = up_fp;
    }
    LOG("[coop] heapwatch: \"%s\" (in \"%s\", %llu KB) refuses %llu bytes, spare heap %llx; from %s\n", name, up,
        (unsigned long long)hw_u64(heap + 0x40) >> 10, (unsigned long long)size,
        (unsigned long long)hw_u64(heap + 0x110), from);
}

#define A_EXPHEAP_CREATE 0x7001402b58ull  // sead::ExpHeap::create(size, &name, parent, alignment, direction, adjust)
#define PARAM_HEAP_GAME 0x300000ull
#define PARAM_HEAP 0x1800000ull
static HwFn ph_orig;
static uint64_t param_heap;
static void ph_hook(Cpu *c) {
    char name[17] = "";
    uint64_t s = c->x[0] == PARAM_HEAP_GAME ? hw_u64(c->x[1] + 8) : 0;
    if (!s || !control_mem_peek(s, name, sizeof name) || memcmp(name, "TmpActorParamMgr", 17)) { ph_orig(c); return; }
    Cpu saved = *c;
    c->x[0] = PARAM_HEAP;
    ph_orig(c);
    bool grown = c->x[0] != 0;
    if (!grown) { *c = saved; ph_orig(c); }
    param_heap = c->x[0];
    LOG("[coop] heaps: actor parameters: %llu MB%s\n", (unsigned long long)(grown ? PARAM_HEAP : PARAM_HEAP_GAME) >> 20,
        grown ? " (the game's own: 3 MB)" : ", no room for more");
}
static void param_heap_line(Cpu *c, const char *why) {
    if (param_heap) heap_line(c, why, "actor parameters", param_heap);
}
static void heaps_init(void) {
    const char *e = getenv("SAVAGEWIND_COOP_HEAPWATCH");
    if (e && !strcmp(e, "1") && !hw_orig) {
        hw_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_EXPHEAP_TRYALLOC), (void *)hw_hook);
        LOG("[coop] heapwatch: %s\n", hw_orig ? "on" : "not possible with this game code");
    }
    if (look_on("SAVAGEWIND_COOP_PARAMHEAP") && !ph_orig) {
        ph_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_EXPHEAP_CREATE), (void *)ph_hook);
        if (!ph_orig) LOG("[coop] heaps: actor parameters left at 3 MB (not possible with this game code)\n");
    }
}
