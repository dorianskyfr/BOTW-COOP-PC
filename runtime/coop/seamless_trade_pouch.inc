// Seamless G6. Read on the game thread only, using the same list as dish_scan.
// No pointers retained. Equipment matches are not transferable until its bonus
// record and exact removal have been verified independently.
#include "seamless_trade_catalog.h"

static void st_audit_pouch(void) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr) || !in_guest(mgr + 0x80) || items_count() <= 0) return;
    uint64_t head = mgr + 0x68, node = LD64(head + 8);
    int matched[8] = {0}, skipped = 0;
    for (int step = 0; node != head; ++step) {
        if (step >= 420 || !in_guest(node) || !in_guest(node + 16)) return;
        uint64_t item = node - (int32_t)LD32(head + 0x14);
        node = LD64(node + 8);
        if (!in_guest(item) || !in_guest(item + 0x38)) return;
        if (!LD8(item + 0x25) || LD8(item + 0x24)) continue;
        StTrade t = {.type = (int32_t)LD32(item + 0x18), .value = (int32_t)LD32(item + 0x20)};
        if (t.type < 0 || (t.type > 3 && t.type != 7)) continue;
        uint64_t name = LD64(item + 0x30);
        if (!in_guest(name) || !in_guest(name + sizeof t.item)) return;
        const char *text = (const char *)(uintptr_t)name;
        size_t n = strnlen(text, sizeof t.item);
        if (n == sizeof t.item) { skipped++; continue; }
        memcpy(t.item, text, n);
        t.count = st_stackable(t.type) ? t.value : 1;
        if (st_catalog_match(&t, items_by_actor(t.item))) matched[t.type]++;
        else skipped++;
    }
    LOG("[seamless] G6 catalog (read only): weapons %d bows %d arrows %d shields %d materials %d excluded %d\n",
        matched[0], matched[1], matched[2], matched[3], matched[7], skipped);
}
