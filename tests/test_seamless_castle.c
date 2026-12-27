// A castle Blight beaten together is passed after a death, and only that one (runtime/coop/seamless_castle.inc).
// Beta 8 and 9 had Fireblight and Thunderblight swapped: beating the one passed the other.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { int unused; } Cpu;
struct Enemy { char name[40]; uint32_t base, own, own_base, remote_base, hash; uint64_t actor; };
static struct Enemy enemies[8];
static int enemy_count;
static struct { uint64_t event_mgr; } g_site = {0x1000};
static const char *s_flow = "HyruleCastle", *s_entry = "BossRoom0";
static char set_names[16][48];
static int set_count;
static uint32_t here_life;
static uint64_t now_ns = 1000000000ull;
static const char *here_as = "";
static char started[48];
#define sw_on_c(name, cache) ((void)(cache), true)
#define LOG(...) ((void)0)
static uint64_t LD64(uint64_t a) {
    if (a == 0x1000) return 0x2000;
    if (a == 0x2000 + 0x1d2b8) return 0x3000;
    return a == 0x3000 + 0x68 ? 1 : a == 0x3000 + 0xc0 ? 2 : 0;
}
static bool in_guest(uint64_t a) { return a != 0; }
static bool text_at(uint64_t a, char *o, size_t n) { snprintf(o, n, "%s", a == 1 ? s_flow : s_entry); return true; }
static bool reload_guard(void) { return false; }
static int coop_net_players(double age) { (void)age; return 2; }
static uint32_t coop_net_remote_damage(uint32_t hash) { return hash == 7 ? 1200 : 0; }
static void applied_add(const char *n) { (void)n; }
static bool was_set(const char *n) {
    for (int i = 0; i < set_count; i++) if (!strcmp(set_names[i], n)) return true;
    return false;
}
static int gdt_get_bool(const char *n) { return was_set(n); }
static bool gdt_set_bool(Cpu *c, const char *n, bool v) {
    (void)c; (void)v;
    snprintf(set_names[set_count++], 48, "%s", n);
    return true;
}
#define ENEMY_LIFE 0x100
static uint32_t LD32(uint64_t a) { return a == 0x5000 + ENEMY_LIFE ? here_life : 0; }
static uint64_t player_info_ptr(void) { return 0x7000; }
static bool local_in_world(void) { return true; }
static uint64_t plat_now_ns(void) { return now_ns; }
static void player_as_name(Cpu *c, uint64_t a, char *o, size_t n) { (void)c; (void)a; snprintf(o, n, "%s", here_as); }
static bool event_start(Cpu *c, uint64_t a, const char *f, const char *e) {
    (void)c; (void)a;
    snprintf(started, sizeof started, "%s/%s", f, e);
    return true;
}
#include "coop/seamless_bossend.h"
#include "coop/seamless_castle.inc"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
static void fight(const char *actor, uint32_t own, uint64_t here) {
    memset(enemies, 0, sizeof enemies);
    set_count = 0; enemy_count = 1;
    snprintf(enemies[0].name, sizeof enemies[0].name, "%s", actor);
    enemies[0].base = 2000; enemies[0].own = own; enemies[0].hash = 7; enemies[0].actor = here;
}
int main(void) {
    static const char *const kind[4][3] = {
        {"Enemy_SiteBoss_Bow_Castle", "Wind", "0"}, {"Enemy_SiteBoss_Lsword_Castle", "Fire", "1"},
        {"Enemy_SiteBoss_Sword_Castle", "Electric", "2"}, {"Enemy_SiteBoss_Spear_Castle", "Water", "3"}};
    Cpu c = {0};
    char dead[48], played[48];
    for (int i = 0; i < 4; i++) {
        snprintf(dead, sizeof dead, "IsHyruleCastlePGanon%sDead", kind[i][1]);
        snprintf(played, sizeof played, "IsPlayed_Demo141_%s", kind[i][2]);
        fight(kind[i][0], 800, 0);  // beaten: 800 here, 1200 by the friend
        seamless_castle_frame(&c);
        CHECK(set_count == 2 && was_set(dead) && was_set(played));
        fight(kind[i][0], 799, 0);  // one point left
        seamless_castle_frame(&c);
        CHECK(set_count == 0);
        fight(kind[i][0], 800, 0x5000);  // it stands here: it falls by itself
        seamless_castle_frame(&c);
        CHECK(set_count == 0);
        fight(kind[i][0], 800, 0);  // the partner's "dead" flag alone came first: the scene's is still set here
        gdt_set_bool(&c, dead, true);
        seamless_castle_frame(&c);
        CHECK(was_set(played));
        int n = set_count;
        seamless_castle_frame(&c);
        CHECK(set_count == n);  // (both set: nothing more)
        // our own copy has fallen: it asks for its death scene itself; a partner's does not play before it
        char flow[16];
        snprintf(flow, sizeof flow, "Demo712_%s", kind[i][2]);
        fight(kind[i][0], 800, 0x5000);
        here_life = 0;
        CHECK(seamless_bossend_ours(flow, "Die_Castle") && !seamless_bossend_ours(flow, "Die"));
        here_life = 5;
        CHECK(!seamless_bossend_ours(flow, "Die_Castle"));
    }
    // at 0 life in its last loop and no scene: started after 6 s, not while another scene runs
    fight(kind[0][0], 800, 0x5000);
    here_life = 0, here_as = "Damage_Last_Loop";
    for (int k = 0; k < 20; k++) now_ns += 1000000000ull, seamless_bossend_frame(&c);
    CHECK(!started[0]);  // (the room's scene runs)
    g_site.event_mgr = 0;
    for (int k = 0; k < 5; k++) now_ns += 1000000000ull, seamless_bossend_frame(&c);
    CHECK(!started[0]);
    for (int k = 0; k < 4; k++) now_ns += 1000000000ull, seamless_bossend_frame(&c);
    CHECK(!strcmp(started, "Demo712_0/Die_Castle"));
    g_site.event_mgr = 0x1000;
    fight(kind[1][0], 800, 0);
    s_entry = "Other";
    seamless_castle_frame(&c);
    CHECK(set_count == 0);
    puts(fails ? "seamless castle: FAILED" : "seamless castle: ok");
    return fails != 0;
}
