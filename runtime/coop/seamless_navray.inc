// Part of runtime/coop.c (included after seamless_koroktarget.inc, same translation unit). (BOTW Seamless Coop, NAVRAY)
// Found by the 30 minutes run of 2027-01-02: a game went down in the middle of a fight, in the game's own code. A creature
// asks the navigation mesh how far it can walk in a direction. The ray function gives up at once (it returns 0) when the
// direction is not a unit vector (not a number, or too small to be normalized) or the length is refused, and then leaves
// the answer as it was made: the "face reached" (+0x38) is never written, not even by the function that prepares the
// answer. Its only caller (f_70012cadd0) does not look at the returned 0 and goes on with that face: whatever was on the
// stack there. A number past the loaded sections reads a wild pointer, and the game stops.
// The answer now starts with the face the ray starts from, and a ray that gives up has reached its own starting point:
// what this same caller answers for a direction of zero. A ray that runs writes both itself, as before.
// SAVAGEWIND_COOP_NAVRAY=0: off.
#define A_NAV_RAY 0x700026fb54ull  // (mesh collection, ray: +0 start, +0x10 end, +0x20 start face, +0x50 direction; answer)
#define NAV_HIT_FACE 0x38
#define NAV_HIT_POS 0x40
static GuestFn nav_ray_orig;
static bool nav_ray_fix;
static int nav_ray_break;  // tests only (SAVAGEWIND_COOP_NAVRAY_TEST=n): one ray in n is given a direction that is refused
static void nav_ray_hook(Cpu *c) {
    static unsigned rays, given_up;
    uint64_t ray = c->x[1], hit = c->x[2], caller = c->x[30];
    uint32_t face = LD32(ray + 0x20);
    unsigned n = __atomic_add_fetch(&rays, 1, __ATOMIC_RELAXED);
    if (nav_ray_break && n % (unsigned)nav_ray_break == 0) ST32(ray + 0x50, 0x7fc00000u);
    uint32_t left = LD32(hit + NAV_HIT_FACE);
    if (nav_ray_fix) ST32(hit + NAV_HIT_FACE, face);
    nav_ray_orig(c);
    if ((uint32_t)c->x[0]) return;
    if (nav_ray_fix) memcpy((void *)(uintptr_t)(hit + NAV_HIT_POS), (const void *)(uintptr_t)ray, 16);
    unsigned g = __atomic_add_fetch(&given_up, 1, __ATOMIC_RELAXED);
    if (g <= 5 || (g & (g - 1)) == 0) {
        const float *d = (const float *)(uintptr_t)(ray + 0x50);
        LOG("[seamless] navray: ray %u given up by the game (%u so far; direction %g %g %g, face %08x, left on the stack %08x, "
            "from %llx)%s\n", n, g, d[0], d[1], d[2], face, left, (unsigned long long)caller,
            nav_ray_fix ? ": stays at its start" : "");
    }
}
static void navray_hooks_init(void) {
    static int on = -1;
    const char *t = getenv("SAVAGEWIND_COOP_NAVRAY_TEST");
    nav_ray_fix = sw_on_c(NAVRAY, &on);
    nav_ray_break = t ? atoi(t) : 0;
    if (nav_ray_orig || (!nav_ray_fix && !nav_ray_break)) return;
    nav_ray_orig = (GuestFn)coop_detour((void *)dispatch_lookup(A_NAV_RAY), (void *)nav_ray_hook);
    LOG("[seamless] navray: hook %s\n", nav_ray_orig ? "on" : "not possible with this game code: off");
}
