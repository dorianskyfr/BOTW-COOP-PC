// BOTW Seamless Coop (ICEBREAKER): which of the partner's Cryonis blocks does our player aim at? Plain C, no game:
// tests/test_seamless_iceaim.c.
#pragma once
#include <math.h>
#include <stdbool.h>
#define IA_COS 0.94f    // within 20 degrees of the middle of the screen
#define IA_ON_M 1.9f    // our Link stands on it or climbs it
// p: the middle of each block's foot (a block stands about 4 m out of the water). -1: none.
static int ia_pick(const float eye[3], const float at[3], const float me[3], const float (*p)[3], int n, float reach) {
    float f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    int best = -1;
    float bc = IA_COS;
    if (!(fl > 1e-4f)) return -1;
    for (int i = 0; i < n; i++) {
        float mx = p[i][0] - me[0], my = p[i][1] - me[1], mz = p[i][2] - me[2];
        if (!(mx * mx + my * my + mz * mz < reach * reach) || (fabsf(mx) < IA_ON_M && fabsf(mz) < IA_ON_M)) continue;
        for (int h = 0; h < 3; h++) {  // (its foot, its middle, its top)
            float d[3] = {p[i][0] - eye[0], p[i][1] + 2.0f * (float)h - eye[1], p[i][2] - eye[2]}, dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            float c = dl > 1e-4f ? (d[0] * f[0] + d[1] * f[1] + d[2] * f[2]) / (dl * fl) : -1;
            if (c > bc) bc = c, best = i;
        }
    }
    return best;
}
