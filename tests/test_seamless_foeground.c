// (BOTW Seamless Coop, FOEGROUND) runtime/coop/seamless_foeground.h: through the floor, or only down a slope?
#include <assert.h>
#include <stdio.h>
#include "../runtime/coop/seamless_foeground.h"
int main(void) {
    assert(fg_kind("Enemy_Bokoblin_Middle") && fg_kind("Enemy_Moriblin_Junior") && fg_kind("Enemy_Lynel_Dark"));
    assert(!fg_kind("Enemy_Bokoblin_Bone_Junior") && !fg_kind("Enemy_Octarock") && !fg_kind("Enemy_Keese") && !fg_kind("Animal_Boar_A"));
    FgSpot f = {0};
    float on[3] = {10, 50, 10}, low[3] = {10.5f, 47, 10}, far[3] = {40, 47, 10}, step[3] = {10, 49, 10};
    assert(fg_step(&f, low, false, true) == FG_KEEP);     // its ground was never seen: nothing to go by
    assert(fg_step(&f, on, true, false) == FG_GOOD);
    assert(fg_step(&f, low, false, false) == FG_KEEP);    // in the air, off a ledge: no floor above it
    assert(fg_step(&f, step, false, true) == FG_KEEP);    // knee-deep only
    assert(fg_step(&f, far, false, true) == FG_KEEP);     // elsewhere: a cave, a bridge
    for (int i = 0; i < FG_BACK_MAX; i++) assert(fg_step(&f, low, false, true) == FG_BACK && f.good[1] == 50);
    assert(fg_step(&f, low, false, true) == FG_GIVE_UP);
    assert(fg_step(&f, low, false, true) == FG_KEEP);     // (said once)
    assert(fg_step(&f, on, true, false) == FG_GOOD && !f.backs);
    // a lower floor below it does not hide that it went through the first one
    assert(fg_step(&f, low, true, true) == FG_BACK);
    // not looked at for a while (the partner ran it): that old floor says nothing any more
    f = (FgSpot){0};
    fg_look(&f, 1000000000ull), fg_step(&f, on, true, false), fg_look(&f, 1600000000ull);
    assert(f.ok && fg_step(&f, low, false, true) == FG_BACK);
    fg_look(&f, 9000000000ull);
    assert(!f.ok && fg_step(&f, low, false, true) == FG_KEEP);
    float o1[3] = {0.05f, 0.9f, 0}, o2[3] = {0, -1.2f, 0}, o3[3] = {-620, 170, 1900}, o4[3] = {1.1f, 0.3f, 0}, o5[3] = {NAN, 0, 0};
    assert(fg_offset_ok(o1) && !fg_offset_ok(o2) && !fg_offset_ok(o3) && !fg_offset_ok(o4) && !fg_offset_ok(o5));
    puts("test_seamless_foeground: ok");
}
