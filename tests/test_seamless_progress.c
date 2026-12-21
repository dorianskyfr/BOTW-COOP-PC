// Unit tests for the BOTW Seamless Coop progression journal (runtime/coop/seamless_journal.h) and its step table
// (runtime/coop/seamless_steps.inc). No game, no network.
//   J1: entries are kept once (same flag twice, a resend after a reconnect), items merge, bad names are refused
//   J2: a line written and read back gives the same entry; broken lines are skipped
//   J3: a step's earlier steps come first; steps done here are not applied again; Medoh's cannons need only Teba
//   J4: the step table is sound (each `after` earlier in its chain, no flag both set and cleared, chains cover it)
//   J5: the Thunder Helm example: P1 beats Kohga, P2 gets the step without the helm, P2 hands it over, P1's helm goes
//   J6: a loaded save is recognised as the journal's playthrough (older save) or not (new game)
//
// Build & run:
//   clang -O1 -Wall -Wno-unused-function -Iruntime tests/test_seamless_progress.c -o build/tests/test_seamless_progress.exe

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "coop/seamless_journal.h"
#include "coop/seamless_steps.inc"

static uint32_t crc(const char *s) {
    uint32_t c = 0xffffffffu;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xedb88320u & (uint32_t) - (int32_t)(c & 1));
    }
    return c ^ 0xffffffffu;
}

static SjJournal j;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static void j1(void) {
    memset(&j, 0, sizeof j);
    bool added;
    SjItem helm = {"Obj_Armor_115_Head", 1}, orb = {"Obj_DungeonClearSeal", 1};
    int a = sj_add(&j, SJ_KIND_FLAG, "Electric_Relic_GetBack", &helm, 1, 0, 100, crc, &added);
    CHECK(a == 0 && added && j.n == 1 && j.e[0].n_items == 1);
    int b = sj_add(&j, SJ_KIND_FLAG, "Electric_Relic_GetBack", &helm, 1, 1, 200, crc, &added);
    CHECK(b == 0 && !added && j.n == 1 && j.e[0].n_items == 1 && j.e[0].origin == 0 && j.e[0].time == 100);
    sj_add(&j, SJ_KIND_FLAG, "Electric_Relic_GetBack", &orb, 1, 1, 300, crc, &added);
    CHECK(j.e[0].n_items == 2);
    CHECK(sj_add(&j, SJ_KIND_FLAG, "bad flag;rm", NULL, 0, 0, 1, crc, NULL) < 0);
    CHECK(sj_add(&j, SJ_KIND_FLAG, "", NULL, 0, 0, 1, crc, NULL) < 0);
    CHECK(sj_add(&j, 7, "Some_Flag", NULL, 0, 0, 1, crc, NULL) < 0);
    SjItem bad[3] = {{"Weapon_Sword_001", 0}, {"Weapon_Sword_001", 1000}, {"Bad name", 1}};
    int k = sj_add(&j, SJ_KIND_FLAG, "Other_Flag", bad, 3, 0, 1, crc, NULL);
    CHECK(k == 1 && j.e[1].n_items == 0);
    CHECK(sj_find(&j, "Other_Flag", crc) == 1 && sj_find(&j, "Missing", crc) < 0);
}

static void j2(void) {
    memset(&j, 0, sizeof j);
    SjItem it[2] = {{"Obj_Armor_115_Head", 1}, {"PlayerStole2", 3}};
    sj_add(&j, SJ_KIND_STEP, "Electric_Relic_Deliver", it, 2, 2, 1766300000, crc, NULL);
    char line[640];
    sj_format(&j.e[0], line, sizeof line);
    SjEntry e;
    CHECK(sj_parse(line, &e, crc));
    CHECK(e.kind == SJ_KIND_STEP && !strcmp(e.flag, "Electric_Relic_Deliver") && e.origin == 2 && e.time == 1766300000);
    CHECK(e.n_items == 2 && !strcmp(e.items[1].name, "PlayerStole2") && e.items[1].count == 3);
    CHECK(e.crc == crc("Electric_Relic_Deliver"));
    CHECK(!sj_parse("garbage\n", &e, crc));
    CHECK(!sj_parse("9\tFlag\t0\t1\t\n", &e, crc));
    CHECK(sj_parse("1\tFlag_Without_Items\t-1\t5\n", &e, crc) && e.n_items == 0 && e.origin == -1);
}

static bool done_set[64];
static bool done_fn(int s, void *ctx) { (void)ctx; return done_set[s]; }
static int idx(const char *trigger) {
    for (int i = 0; i < SJ_N_STEPS; i++)
        if (!strcmp(sj_steps[i].trigger, trigger)) return i;
    return -1;
}

static void j3(void) {
    int out[64];
    memset(done_set, 0, sizeof done_set);
    int n = sj_step_order(sj_steps, SJ_N_STEPS, idx("Fire_Relic_Battle3rdAttack"), done_fn, NULL, out, 64);
    CHECK(n == 4 && out[0] == idx("Fire_Relic_Bridge") && out[3] == idx("Fire_Relic_Battle3rdAttack"));
    done_set[idx("Fire_Relic_Bridge")] = done_set[idx("Fire_Relic_Battle1stAttack")] = true;
    n = sj_step_order(sj_steps, SJ_N_STEPS, idx("Fire_Relic_Battle3rdAttack"), done_fn, NULL, out, 64);
    CHECK(n == 2 && out[0] == idx("Fire_Relic_Battle2ndAttack"));
    done_set[idx("Fire_Relic_Battle2ndAttack")] = done_set[idx("Fire_Relic_Battle3rdAttack")] = true;
    CHECK(sj_step_order(sj_steps, SJ_N_STEPS, idx("Fire_Relic_Battle3rdAttack"), done_fn, NULL, out, 64) == 0);
    // Medoh: the rear cannon first is fine, it needs Teba's trial only
    memset(done_set, 0, sizeof done_set);
    n = sj_step_order(sj_steps, SJ_N_STEPS, idx("Wind_Relic_Battery_A_02_Die_Rear"), done_fn, NULL, out, 64);
    CHECK(n == 2 && out[0] == idx("Wind_Relic_ParashawlClear"));
    // a loop in a table is refused, not followed forever
    SjStep loop[2] = {{"a", "A", (const char *const[]){NULL}, (const char *const[]){NULL}, 1, NULL},
                      {"b", "B", (const char *const[]){NULL}, (const char *const[]){NULL}, 0, NULL}};
    memset(done_set, 0, sizeof done_set);
    CHECK(sj_step_order(loop, 2, 0, done_fn, NULL, out, 64) == 0);
}

static void j4(void) {
    int covered = 0;
    for (int c = 0; c < SJ_N_CHAINS; c++) {
        covered += sj_chains[c].count;
        for (int s = sj_chains[c].first; s < sj_chains[c].first + sj_chains[c].count; s++) {
            const SjStep *st = &sj_steps[s];
            CHECK(sj_chain_of(sj_chains, SJ_N_CHAINS, s) == c);
            CHECK(st->after < s && (st->after < 0 || st->after >= sj_chains[c].first));
            CHECK(sj_name_ok(st->trigger, SJ_FLAG_LEN));
            for (const char *const *f = st->sets; *f; f++) {
                CHECK(sj_name_ok(*f, SJ_FLAG_LEN) && strcmp(*f, st->trigger));
                for (const char *const *g = st->clears; *g; g++) CHECK(strcmp(*f, *g));
            }
            for (const char *const *g = st->clears; *g; g++) CHECK(strcmp(*g, st->trigger));
            for (int t = 0; t < s; t++) CHECK(strcmp(sj_steps[t].trigger, st->trigger));
        }
    }
    CHECK(covered == SJ_N_STEPS);
}

// J5: two players' game data as a small flag table; the module's apply logic in plain C (same rules).
typedef struct { const char *name; int v; } Flag;
typedef struct { Flag f[96]; int n; int helm; SjJournal jr; } Game;
static int g_get(Game *g, const char *n) {
    for (int i = 0; i < g->n; i++) if (!strcmp(g->f[i].name, n)) return g->f[i].v;
    return 0;
}
static void g_set(Game *g, const char *n, int v) {
    for (int i = 0; i < g->n; i++) if (!strcmp(g->f[i].name, n)) { g->f[i].v = v; return; }
    g->f[g->n].name = n, g->f[g->n++].v = v;
}
static Game *cur;
static bool g_done(int s, void *ctx) { (void)ctx; return sj_find(&cur->jr, sj_steps[s].trigger, crc) >= 0; }
static bool apply(Game *g, int s) {  // (seamless_progress.inc sj_apply_step / sj_write_step)
    int ch = sj_chain_of(sj_chains, SJ_N_CHAINS, s), order[64];
    if (ch < 0 || g_get(g, sj_chains[ch].requires) != 1) return false;
    cur = g;
    int n = sj_step_order(sj_steps, SJ_N_STEPS, s, g_done, NULL, order, 64);
    for (int k = 0; k < n; k++) {
        const SjStep *st = &sj_steps[order[k]];
        for (const char *const *f = st->sets; *f; f++) g_set(g, *f, 1);
        for (const char *const *f = st->clears; *f; f++) g_set(g, *f, 0);
        g_set(g, st->trigger, 1);
        if (st->handed_item && g->helm > 0) g->helm--;
        sj_add(&g->jr, SJ_KIND_STEP, st->trigger, NULL, 0, -1, 0, crc, NULL);
    }
    return true;
}
static void j5(void) {
    static Game p1, p2;
    memset(&p1, 0, sizeof p1), memset(&p2, 0, sizeof p2);
    g_set(&p1, "Electric_Relic_Activated", 1), g_set(&p2, "Electric_Relic_Activated", 1);
    // 1-2. P1 beats Kohga and gets the helm: its game writes the step, the watcher journals it
    g_set(&p1, "Electric_Relic_GetBack", 1), g_set(&p1, "IsGet_Obj_Armor_115_Head", 1), p1.helm = 1;
    sj_add(&p1.jr, SJ_KIND_STEP, "Electric_Relic_GetBack", NULL, 0, 0, 0, crc, NULL);
    // 3. P2 receives it: the step whole, no helm item
    CHECK(apply(&p2, idx("Electric_Relic_GetBack")));
    CHECK(g_get(&p2, "Electric_Relic_GetBack") == 1 && g_get(&p2, "IsGet_Obj_Armor_115_Head") == 1 &&
          g_get(&p2, "AssassinBoss_Create") == 1 && p2.helm == 0);
    // a resend (reconnect) changes nothing
    int n_before = p2.n;
    CHECK(apply(&p2, idx("Electric_Relic_GetBack")) && p2.n == n_before);
    // 4. P2 hands it to Riju (its own scene): the game writes the next step there
    g_set(&p2, "RemainsElectric_1st", 1);
    g_set(&p2, "Electric_Relic_Deliver", 1), g_set(&p2, "IsPlayed_Demo347_6", 1), g_set(&p2, "RemainsElectric_1st", 0);
    sj_add(&p2.jr, SJ_KIND_STEP, "Electric_Relic_Deliver", NULL, 0, 1, 0, crc, NULL);
    // 5. P1 receives it: the helm leaves P1's pouch, the quest moves on
    g_set(&p1, "RemainsElectric_1st", 1);
    CHECK(apply(&p1, idx("Electric_Relic_Deliver")));
    CHECK(p1.helm == 0 && g_get(&p1, "Electric_Relic_Deliver") == 1 && g_get(&p1, "RemainsElectric_2nd") == 1 &&
          g_get(&p1, "RemainsElectric_1st") == 0);
    // 6. the assault, done by P1, reaches P2 with both earlier steps done there: only itself
    g_set(&p1, "Electric_Relic_Invasion", 1);
    sj_add(&p1.jr, SJ_KIND_STEP, "Electric_Relic_Invasion", NULL, 0, 0, 0, crc, NULL);
    CHECK(apply(&p2, idx("Electric_Relic_Invasion")) && g_get(&p2, "Electric_Relic_Strategy") == 1 &&
          g_get(&p2, "Electric_Relic_SunazarashiRouge") == 0);
    // 7. a third player who joins late, quest accepted, gets all three in order from P1's journal
    static Game p3;
    memset(&p3, 0, sizeof p3);
    g_set(&p3, "Electric_Relic_Activated", 1);
    p3.helm = 0;
    for (int i = 0; i < p1.jr.n; i++) apply(&p3, idx(p1.jr.e[i].flag));
    CHECK(g_get(&p3, "Electric_Relic_GetBack") == 1 && g_get(&p3, "Electric_Relic_Deliver") == 1 &&
          g_get(&p3, "Electric_Relic_Invasion") == 1 && p3.jr.n == 3);
    // a player without the quest accepted gets nothing yet
    static Game p4;
    memset(&p4, 0, sizeof p4);
    CHECK(!apply(&p4, idx("Electric_Relic_GetBack")) && g_get(&p4, "Electric_Relic_GetBack") == 0);
}

static Game *on_game;
static int on_fn(const char *flag, void *ctx) { (void)ctx; return g_get(on_game, flag); }
static void j6(void) {
    memset(&j, 0, sizeof j);
    const char *early[] = {"Demo004_0", "Find_4Relic_1stClear", "IsGet_PlayerStole2", "Ready_Kakariko_Impa",
                           "Electric_Relic_Activated", "Electric_Relic_GetBack", "Electric_Relic_Deliver"};
    for (int i = 0; i < 7; i++) sj_add(&j, SJ_KIND_FLAG, early[i], NULL, 0, 0, i, crc, NULL);
    static Game older, fresh;
    memset(&older, 0, sizeof older), memset(&fresh, 0, sizeof fresh);
    for (int i = 0; i < 6; i++) g_set(&older, early[i], 1);  // (saved before the hand-over)
    int have, known;
    on_game = &older;
    CHECK(sj_same_playthrough(&j, on_fn, NULL, &have, &known) && have == 6 && known == 7);
    for (int i = 2; i < 7; i++) g_set(&older, early[i], 0);  // (2 of 7: under half, refused)
    CHECK(!sj_same_playthrough(&j, on_fn, NULL, &have, &known));
    g_set(&older, early[2], 1), g_set(&older, early[3], 1);  // (4 of 7: half or more, accepted)
    CHECK(sj_same_playthrough(&j, on_fn, NULL, &have, &known));
    on_game = &fresh;
    g_set(&fresh, "Demo004_0", 1);
    CHECK(!sj_same_playthrough(&j, on_fn, NULL, &have, &known));
    // a young journal (fewer than 4 entries known): the playthrough id decides, the check says "same"
    memset(&j, 0, sizeof j);
    sj_add(&j, SJ_KIND_FLAG, "Clear_RemainsFire", NULL, 0, 0, 1, crc, NULL);
    CHECK(sj_same_playthrough(&j, on_fn, NULL, &have, &known) && known == 1);
}

// G7: durable ids, the line format with who, duplicates, Normal / Expert
static void j7(void) {
    char a[SJ_UID_LEN], b[SJ_UID_LEN], c2[SJ_UID_LEN];
    sj_uid_make(1, 2, a), sj_uid_make(1, 3, b), sj_uid_make(1, 2, c2);
    CHECK(sj_uid_ok(a) && sj_uid_ok(b) && strcmp(a, b) && !strcmp(a, c2));
    CHECK(!sj_uid_ok("") && !sj_uid_ok("ABCDEF0123456789abcdef0123456789") && !sj_uid_ok("0123"));
    // who survives a line, and an old line (no who) is still read
    memset(&j, 0, sizeof j);
    SjItem it = {"Obj_HeroSoul_Zora", 1};
    int k = sj_add(&j, SJ_KIND_FLAG, "Clear_RemainsWater", &it, 1, 2, 77, crc, NULL);
    sj_set_who(&j, k, a);
    sj_set_who(&j, k, b);  // (kept once: the first)
    char line[640];
    sj_format(&j.e[k], line, sizeof line);
    SjEntry e;
    CHECK(sj_parse(line, &e, crc) && !strcmp(e.who, a) && e.n_items == 1 && e.origin == 2 && e.time == 77);
    CHECK(sj_parse("1\tOld_Flag\t0\t5\tItem_A:2\n", &e, crc) && e.who[0] == 0 && e.n_items == 1);
    CHECK(sj_parse("1\tNo_Items\t1\t5\t\t-\n", &e, crc) && e.who[0] == 0 && e.n_items == 0);
    CHECK(!sj_parse("1\tBad Flag\t1\t5\t\t-\n", &e, crc));
    // duplicates: our id, another connected player's id, a disconnected one's (no session: free)
    SjPeer peers[8];
    memset(peers, 0, sizeof peers);
    snprintf(peers[1].uid, sizeof peers[1].uid, "%s", b), peers[1].session = 5;
    CHECK(sj_id_check(peers, 8, 2, a, a) == SJ_ID_DUP_MINE);
    CHECK(sj_id_check(peers, 8, 2, b, a) == SJ_ID_DUP_OTHER);
    CHECK(sj_id_check(peers, 8, 1, b, a) == SJ_ID_OK);  // (its own slot again: a reconnect)
    peers[1].session = 0;
    CHECK(sj_id_check(peers, 8, 2, b, a) == SJ_ID_OK);
    // 8 players: all distinct ids accepted
    for (int p = 0; p < 8; p++) {
        char u[SJ_UID_LEN];
        sj_uid_make(100 + p, 7, u);
        CHECK(sj_id_check(peers, 8, p, u, a) == SJ_ID_OK);
        snprintf(peers[p].uid, sizeof peers[p].uid, "%s", u), peers[p].session = 10 + p;
    }
    // modes
    CHECK(sj_mode_compatible(0, 0) && sj_mode_compatible(1, 1) && !sj_mode_compatible(0, 1) &&
          sj_mode_compatible(-1, 1) && sj_mode_compatible(0, -1));
}

int main(void) {
    const char *partner = "abababababababababababababababab", *me = "11111111111111111111111111111111";
    assert(sj_resume_ending(partner, me, 0, 0, 1));
    assert(!sj_resume_ending(me, me, 0, 0, 1));
    assert(!sj_resume_ending("", me, 0, 0, 1));
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            for (int k = -1; k <= 1; ++k)
                assert(sj_resume_ending(partner, me, i, j, k) == (i == 0 && j == 0 && k == 1));
    j1(), j2(), j3(), j4(), j5(), j6(), j7();
    if (fails) {
        printf("test_seamless_progress: %d FAILED\n", fails);
        return 1;
    }
    printf("test_seamless_progress: all passed (%d steps, %d chains)\n", SJ_N_STEPS, SJ_N_CHAINS);
    return 0;
}
