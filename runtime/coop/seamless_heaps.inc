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

// the same for the heaps the game makes inside another one: a name here is a heap that could not be made
#define A_HEAP_TRYCREATE 0x7000003f10ull  // (size, &name, parent, alignment, direction, adjust)
static HwFn hc_orig;
static void hc_hook(Cpu *c) {
    uint64_t size = c->x[0], name_at = hw_u64(c->x[1] + 8), parent = c->x[2];
    char big[24] = "";  // (the lights' heap, 7 MB, made last in a stage: what is left there tells how full the stage is)
    if (name_at && control_mem_peek(name_at, big, sizeof big - 1) && !memcmp(big, "act::ClusteredRenderer", 22) && parent)
        heap_line(c, "for the lights", "stage", parent);
    hc_orig(c);
    if (c->x[0] || __atomic_fetch_add(&hw_n, 1, __ATOMIC_RELAXED) >= HW_LINES) return;
    char name[49] = "?", up[49] = "?";
    uint64_t ps = parent ? hw_u64(parent + 0x28) : 0;
    if (!name_at || !control_mem_peek(name_at, name, sizeof name - 1)) snprintf(name, sizeof name, "?");
    if (!ps || !control_mem_peek(ps, up, sizeof up - 1)) snprintf(up, sizeof up, "?");
    name[48] = up[48] = 0;
    LOG("[coop] heapwatch: no room to make \"%s\" (%llu bytes) in \"%s\" (%llu KB)\n", name, (unsigned long long)size, up,
        (unsigned long long)hw_u64(parent + 0x40) >> 10);
}

#define A_EXPHEAP_CREATE 0x7001402b58ull  // sead::ExpHeap::create(size, &name, parent, alignment, direction, adjust)
#define PARAM_HEAP_GAME 0x300000ull
// (Not more than needed: this heap and the stage's come out of the same memory. At 24 MB the stage of Ganon's room was
// 4 MB short for its lights' heap, and the game crashed there on the next loading, a Game Over for example, seen 2026-12-26.
// At 10 MB 10 MB are left over in the same place.)
#define PARAM_HEAP 0xa00000ull
static HwFn ph_orig;
static uint64_t param_heap;
static void ph_hook(Cpu *c) {
    static uint64_t want;
    if (!want) {
        const char *e = getenv("SAVAGEWIND_COOP_PARAMHEAP_MB");  // (developer: another size)
        int mb = e ? atoi(e) : 0;
        want = mb >= 3 && mb <= 64 ? (uint64_t)mb << 20 : PARAM_HEAP;
    }
    char name[17] = "";
    uint64_t s = c->x[0] == PARAM_HEAP_GAME ? hw_u64(c->x[1] + 8) : 0;
    if (!s || !control_mem_peek(s, name, sizeof name) || memcmp(name, "TmpActorParamMgr", 17)) { ph_orig(c); return; }
    Cpu saved = *c;
    c->x[0] = want;
    ph_orig(c);
    bool grown = c->x[0] != 0;
    if (!grown) { *c = saved; ph_orig(c); }
    param_heap = c->x[0];
    LOG("[coop] heaps: actor parameters: %llu MB%s\n", (unsigned long long)(grown ? want : PARAM_HEAP_GAME) >> 20,
        grown ? " (the game's own: 3 MB)" : ", no room for more");
}
static void param_heap_line(Cpu *c, const char *why) {
    if (param_heap) heap_line(c, why, "actor parameters", param_heap);
}
static void heaps_init(void) {
    const char *e = getenv("SAVAGEWIND_COOP_HEAPWATCH");
    if (e && !strcmp(e, "1") && !hw_orig) {
        hw_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_EXPHEAP_TRYALLOC), (void *)hw_hook);
        hc_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_HEAP_TRYCREATE), (void *)hc_hook);
        if (!hc_orig) LOG("[coop] heapwatch: heap creation is not watched\n");
        LOG("[coop] heapwatch: %s\n", hw_orig ? "on" : "not possible with this game code");
    }
    if (look_on("SAVAGEWIND_COOP_PARAMHEAP") && !ph_orig) {
        ph_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_EXPHEAP_CREATE), (void *)ph_hook);
        if (!ph_orig) LOG("[coop] heaps: actor parameters left at 3 MB (not possible with this game code)\n");
    }
}
