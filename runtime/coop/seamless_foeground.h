// (BOTW Seamless Coop, FOEGROUND) Has an enemy we run gone through the ground? Pure: see tests/test_seamless_foeground.c.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define FG_CHECK_NS 500000000ull
#define FG_DROP_M 1.5f      // lower than its last ground by that much, with a floor above its head
#define FG_NEAR_M 6.0f      // and still about there (it did not walk away)
#define FG_BACK_MAX 3       // put back so many times in a row, then left alone (said in the log)
typedef struct { float good[3]; uint64_t next_ns; bool ok; uint8_t backs; } FgSpot;
// Kinds that walk on the ground and never dig, fly or swim under it.
static bool fg_kind(const char *n) {
    if (strstr(n, "_Bone") || strstr(n, "Head")) return false;
    static const char *const k[] = {"Enemy_Bokoblin", "Enemy_Moriblin", "Enemy_Lizalfos", "Enemy_Lynel", "Enemy_Assassin", "Enemy_Giant"};
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++) if (!strncmp(n, k[i], strlen(k[i]))) return true;
    return false;
}
// Not looked at for a while (the other game ran it, a load): it may have gone down a floor meanwhile, that height says nothing.
static void fg_look(FgSpot *f, uint64_t now) {
    if (f->next_ns && now > f->next_ns + 1500000000ull) f->ok = false, f->backs = 0;
    f->next_ns = now + FG_CHECK_NS;
}
enum { FG_KEEP, FG_GOOD, FG_BACK, FG_GIVE_UP };
// under: a floor within reach below its feet; over: a floor between its last ground's height and its feet, straight above it.
static int fg_step(FgSpot *f, const float feet[3], bool under, bool over) {
    if (under && !over) {
        memcpy(f->good, feet, sizeof f->good);
        f->ok = true, f->backs = 0;
        return FG_GOOD;
    }
    if (!f->ok || !over || f->backs > FG_BACK_MAX) return FG_KEEP;
    float dx = feet[0] - f->good[0], dz = feet[2] - f->good[2];
    if (f->good[1] - feet[1] < FG_DROP_M || dx * dx + dz * dz > FG_NEAR_M * FG_NEAR_M) return FG_KEEP;
    return f->backs++ < FG_BACK_MAX ? FG_BACK : FG_GIVE_UP;
}
// A copy's body stands a little above its feet. A distance read while it was being set up or lay on its side is no use.
static bool fg_offset_ok(const float o[3]) {
    return isfinite(o[0] + o[1] + o[2]) && fabsf(o[0]) < 0.6f && fabsf(o[2]) < 0.6f && o[1] > -0.3f && o[1] < 4.0f;
}
