// (BOTW Seamless Coop) runtime/coop/seamless_seed.h: what a save did before the journal goes into it, once each.
#include <assert.h>
#include "../runtime/coop/seamless_seed.h"
static uint32_t crc(const char *s) {  // (the game's crc32)
    uint32_t c = ~0u;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
    }
    return ~c;
}
int main(void) {
    static SsdSeed s;
    char n[48];
    const char *item;
    ssd_begin(&s, crc);
    for (int i = 1; i < SSD_COUNT; i++) assert(s.key[i].crc != s.key[i - 1].crc);  // no two the same
    assert(ssd_next(&s, n, &item) == -1);  // nothing seen, nothing to write
    // flags that are neither a Korok nor a shrine, and the 137th "shrine", are not taken
    ssd_see(&s, crc("MainField_TBox_Field_Iron_123")), ssd_see(&s, crc("Clear_Dungeon136")), ssd_see(&s, crc("Open_Dungeon001"));
    assert(!s.left);
    ssd_see(&s, crc("Clear_Dungeon039")), ssd_see(&s, crc("MainField_Npc_HiddenKorokFly_611457876"));
    ssd_see(&s, crc("Clear_Dungeon039"));  // twice: once
    assert(s.left == 2 && s.koroks == 1);
    assert(ssd_korok(ssd_next(&s, n, &item)) && !strcmp(n, "MainField_Npc_HiddenKorokFly_611457876") && !strcmp(item, "Obj_KorokNuts"));
    assert(!ssd_korok(ssd_next(&s, n, &item)) && !strcmp(n, "Clear_Dungeon039") && !strcmp(item, "Obj_DungeonClearSeal"));
    assert(ssd_next(&s, n, &item) == -1);
    // a whole game: all of them, each once; another load starts again from that save alone
    ssd_begin(&s, crc);
    for (int i = 0; i < SSD_COUNT; i++) ssd_name(i, n), ssd_see(&s, crc(n));
    assert(s.koroks == 900 && s.left == 900 + 136);
    int got = 0;
    while (ssd_next(&s, n, &item) >= 0) got++;
    assert(got == 1036);
    ssd_begin(&s, crc);
    assert(!s.left && !s.koroks && ssd_next(&s, n, &item) == -1);
    puts("test_seamless_seed: ok");
    return 0;
}
