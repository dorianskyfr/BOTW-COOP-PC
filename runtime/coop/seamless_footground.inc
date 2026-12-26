// Part of runtime/coop.c (included by footik.inc after fik_ground).
// BOTW Seamless Coop: the ground under a partner's foot is kept while the foot stays where it is. Four rays were cast per
// partner in every frame, also for a partner standing still: 0.5 ms per frame with 7 of them (profile of 2026-12-26).
// Asked again when the foot moved by more than 1 cm, when what the partner stands on moved, and after 0.2 s anyway (a
// door, a crate pushed under the foot).
static bool fik_ground_kept(Cpu *c, int k, float x, float y0, float y1, float z, float base, uint64_t now, float *gy) {
    float dx = x - rp->fik.kept[k].x, dz = z - rp->fik.kept[k].z;
    if (!rp->fik.kept[k].at_ns || now - rp->fik.kept[k].at_ns > 200000000ull || dx * dx + dz * dz > 0.0001f ||
        fabsf(base - rp->fik.kept[k].base) > 0.005f) {
        rp->fik.kept[k].x = x, rp->fik.kept[k].z = z, rp->fik.kept[k].base = base, rp->fik.kept[k].at_ns = now;
        rp->fik.kept[k].hit = fik_ground(c, x, y0, y1, z, &rp->fik.kept[k].g);
    }
    if (rp->fik.kept[k].hit) *gy = rp->fik.kept[k].g;
    return rp->fik.kept[k].hit;
}
