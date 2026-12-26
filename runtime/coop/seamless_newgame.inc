// (BOTW Seamless Coop) An Expert (Master Mode) adventure that has no save yet. The title menu, whose own button chooses
// the mode (coop/seamless_difficulty.h), only exists once there is a save: without one the game goes straight to a new
// game, in Normal (seen 2026-12-26), and nothing asks. When a game starts, new or loaded, the game takes its mode from
// that game's own flag (A_MODE_TAKE), before any enemy is placed. For the first game of an adventure created in Expert
// the flag is set just before, with the game's own setter, as a new game of the Expert menu has it. Never once the title
// menu has been seen: the choice, or a loaded save's own mode, is then the game's.
#define A_MODE_TAKE 0x70010d0e68ull  // the mode's object takes the mode from AoC_HardMode_Enabled
#define A_MODE_PTR 0x7001e39ab0ull   // -> that object
#define MODE_BITS 0x2c               // in that object, bit 0: Master Mode
void seamless_title_seen(void);
static bool ng_title;
static HwFn ng_orig;
void seamless_title_seen(void) { ng_title = true; }
int seamless_mode_live(void);
int seamless_mode_live(void) {  // the mode the game (its title menu too) is in: 1 Expert, 0 Normal, -1 not known
    uint64_t m = code_matches() ? LD64(A_MODE_PTR) : 0;
    return in_guest(m) ? (int)(LD32(m + MODE_BITS) & 1) : -1;
}
static void ng_hook(Cpu *c) {
    uint64_t m = c->x[0];
    const char *v = getenv("SAVAGEWIND_COOP_DIFFICULTY");
    bool first = !ng_title && v && !strcmp(v, "expert") && gdt_get_bool("AoC_HardMode_Enabled") == 0;
    if (first) {
        Cpu saved = *c;
        first = gdt_set_bool(c, "AoC_HardMode_Enabled", true);
        *c = saved;
    }
    ng_orig(c);
    // (the flag just set is only read back at the flags' next update: the bit the game would take from it then)
    if (first && in_guest(m)) ST32(m + MODE_BITS, LD32(m + MODE_BITS) | 1);
    if (in_guest(m)) LOG("[coop] difficulty: the game starts in %s%s\n", LD32(m + MODE_BITS) & 1 ? "Expert" : "Normal",
                         first ? ", as the adventure was created (no save yet)" : "");
}
static void newgame_init(void) {
    if (!getenv("SAVAGEWIND_COOP_DIFFICULTY") || ng_orig) return;
    ng_orig = (HwFn)coop_detour((void *)dispatch_lookup(A_MODE_TAKE), (void *)ng_hook);
    if (!ng_orig) LOG("[coop] difficulty: a first game can not be started in Expert with this game code\n");
}
