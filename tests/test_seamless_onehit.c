// The one-hit challenge of the Champions' Ballad, each player's own (runtime/coop_onehit.h).
#include "coop_onehit.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))

typedef struct { int step2, step3, asked, appear; bool sword; } P;
static OneHitDue due(const P *p) { return onehit_due(p->step2, p->step3, p->asked, p->appear, p->sword); }
static void settle(P *p) {  // (what seamless_onehit.inc writes)
    OneHitDue d = due(p);
    if (d == ONEHIT_NOT_OURS) p->step2 = 0, p->appear = p->asked;
    if (d == ONEHIT_SWORD_BACK) p->appear = 1;
    if (d == ONEHIT_OVER) p->step2 = 1, p->appear = 0;
}
static bool leaving_scene(const P *p, bool plateau) { return p->step2 && !p->step3 && !plateau; }

int main(void) {
    CHECK(onehit_flag("BalladOfHeroes_Step02") && onehit_flag("BalladOfHeroes_Step2_Dungeon4") && onehit_flag("BalladOfHeroes_Step02_Dungeon03"));
    CHECK(onehit_flag("BalladOfHeroes_Retire_Dungeon04") && !onehit_flag("BalladOfHeroes_Retire"));
    CHECK(!onehit_flag("BalladOfHeroes_Step01") && !onehit_flag("BalladOfHeroes_Step03") && !onehit_flag("Lock_OneHitDungeon001"));
    CHECK(onehit_sword("Weapon_Sword_502") && onehit_sword("Weapon_Sword_503") && !onehit_sword("Weapon_Sword_070"));
    CHECK(onehit_scene("Demo601_1") && onehit_scene("Demo605_0") && !onehit_scene("Demo601_0") && !onehit_scene("Demo602_0"));
    CHECK(onehit_holds("BalladOfHeroes_Step03", 1, 0) && onehit_holds("BalladOfHeroes_Finish", 1, 0));
    CHECK(!onehit_holds("BalladOfHeroes_Step03", 0, 0) && !onehit_holds("BalladOfHeroes_Step03", 1, 1));
    CHECK(!onehit_holds("BalladOfHeroes_Step01", 1, 0) && !onehit_holds("BalladOfHeroes_Step03", -1, 0));
    // every state: settled at once and for good, never the leaving scene without the sword, never a sword taken away
    for (int s = 0; s < 32; s++) {
        P p = {s & 1, s >> 1 & 1, s >> 2 & 1, s >> 3 & 1, (s >> 4 & 1) != 0}, was = p;
        settle(&p);
        CHECK(due(&p) == ONEHIT_OK);
        CHECK(p.step3 == was.step3 && p.sword == was.sword);
        if (!p.sword) CHECK(!leaving_scene(&p, false));
        if (!p.sword && p.step3) CHECK(p.step2 && !p.appear);
        if (was.sword) CHECK(p.step2 == was.step2 && p.appear == was.appear);
    }
    P late = {0, 1, 1, 1, false};  // a partner won: no sword left on the altar, or it could be carried out of the plateau
    settle(&late);
    CHECK(late.appear == 0 && late.step2 == 1);
    P far = {0, 0, 1, 0, false};  // the sword was shown to a partner only
    settle(&far);
    CHECK(far.appear == 1 && far.step2 == 0);
    CHECK(onehit_due(-1, 0, 1, 0, false) == ONEHIT_OK && onehit_due(1, -1, 1, 0, false) == ONEHIT_OK);
    CHECK(onehit_due(0, 0, 0, 0, false) == ONEHIT_OK);  // nobody has begun
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
