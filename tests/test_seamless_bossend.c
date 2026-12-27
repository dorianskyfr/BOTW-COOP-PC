// A Blight's death scene: once, and always (runtime/coop/seamless_bossend.h).
#include <stdio.h>
#include "coop/seamless_bossend.h"
#define S 1000000000ull
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
static int run(SsBossEnd *b, uint64_t actor, bool last, bool busy, int from, int to) {
    int n = 0;
    for (int f = from * 60; f < to * 60; f++) n += ss_bossend_step(b, actor, last, busy, 100 * S + f * S / 60);
    return n;
}
int main(void) {
    char f[16], e[16];
    CHECK(ss_blight_end("Enemy_SiteBoss_Bow_Castle", f, e) && !strcmp(f, "Demo712_0") && !strcmp(e, "Die_Castle"));
    CHECK(ss_blight_end("Enemy_SiteBoss_Lsword_Castle", f, e) && !strcmp(f, "Demo712_1") && !strcmp(e, "Die_Castle"));
    CHECK(ss_blight_end("Enemy_SiteBoss_Sword", f, e) && !strcmp(f, "Demo712_2") && !strcmp(e, "Die"));
    CHECK(ss_blight_end("Enemy_SiteBoss_Spear", f, e) && !strcmp(f, "Demo712_3") && !strcmp(e, "Die"));
    CHECK(!ss_blight_end("Enemy_SiteBoss_Bow_R", f, e) && !ss_blight_end("Enemy_SiteBoss_Bow_ChildDevice", f, e) &&
          !ss_blight_end("Enemy_Ganon", f, e));
    SsBossEnd b = {0};
    CHECK(run(&b, 1, true, false, 0, 5) == 0);    // (the game's own scene comes within a moment)
    CHECK(run(&b, 1, true, false, 5, 10) == 1);
    CHECK(run(&b, 1, true, true, 10, 100) == 0);  // (it runs)
    CHECK(run(&b, 1, false, false, 100, 200) == 0);
    b = (SsBossEnd){0};
    CHECK(run(&b, 1, true, false, 0, 60) == SS_BOSSEND_TRIES);  // (refused each time)
    CHECK(run(&b, 1, true, false, 60, 600) == 9);               // (then once a minute: never given up)
    CHECK(run(&b, 2, true, false, 600, 610) == 1);               // (another copy: a new count)
    b = (SsBossEnd){0};                                          // the room's first scene over it: counted from its end
    CHECK(run(&b, 1, true, true, 0, 60) == 0 && run(&b, 1, true, false, 60, 65) == 0 && run(&b, 1, true, false, 65, 67) == 1);
    printf("test_seamless_bossend: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
