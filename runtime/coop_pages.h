// BOTW Seamless Coop, PAGESYNC: the pages of a scene lived together are turned together (the rules, without the game:
// tests/test_coop_pages.c). Each player presses A when they have read; the page turns once everyone in that same scene did.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define PG_PLAYERS 8
#define PG_SILENT_NS 45000000000ull  // a partner who confirms nothing that long is not waited for again in this scene
#define PG_AGE_NS 6000000000ull      // a partner whose state was not heard for that long is not in the scene any more
// Where a player is: the scene (0: none), the last page they confirmed (messages counted from 1, pages of it from 0).
typedef struct { uint32_t scene; uint16_t nth; uint8_t page, over; } PgWire;
// The message a player just confirmed, by its mark (the same in every language). Two games that show another message at the
// same place went different ways (one had met that person before, the other not): waiting for each other's pages is over for
// that scene, or both stand still until PG_SILENT_NS (real game of 2027-01-01, Purah).
#define PG_LABELS 48
typedef struct { uint32_t scene, label; uint16_t nth, pad; } PgLabel;
typedef struct {
    uint32_t scene, label;   // our scene; the message last confirmed
    uint16_t nth;
    uint8_t page;
    bool held;               // our player pressed A, the page waits
    uint64_t held_ns;
    struct { uint32_t scene; uint16_t nth; uint8_t page; uint64_t heard_ns, moved_ns; bool ignored, apart; uint32_t lab_scene, lab[PG_LABELS]; } p[PG_PLAYERS];
    uint32_t lab[PG_LABELS];  // (ours, by their number)
} PgState;
static void pg_enter(PgState *s, uint32_t scene) {
    if (s->scene == scene) return;
    s->scene = scene, s->label = 0, s->nth = 0, s->page = 0, s->held = false;
    memset(s->lab, 0, sizeof s->lab);
    for (int i = 0; i < PG_PLAYERS; i++) s->p[i].ignored = s->p[i].apart = false;
}
static void pg_heard(PgState *s, int who, const PgWire *w, uint64_t now) {
    if (who < 0 || who >= PG_PLAYERS) return;
    if (s->p[who].scene != w->scene || s->p[who].nth != w->nth || s->p[who].page != w->page) s->p[who].moved_ns = now;
    if (w->over) s->p[who].lab_scene = 0;
    s->p[who].scene = w->over ? 0 : w->scene, s->p[who].nth = w->nth, s->p[who].page = w->page, s->p[who].heard_ns = now;
}
static void pg_compare(PgState *s, int who, int nth) {
    if (!s->scene || s->p[who].lab_scene != s->scene || nth < 1 || nth >= PG_LABELS) return;
    if (s->lab[nth] && s->p[who].lab[nth] && s->lab[nth] != s->p[who].lab[nth]) s->p[who].apart = true;
}
static void pg_label_heard(PgState *s, int who, const PgLabel *w) {
    if (who < 0 || who >= PG_PLAYERS || !w->scene || !w->label || w->nth < 1 || w->nth >= PG_LABELS) return;
    if (s->p[who].lab_scene != w->scene || w->nth == 1) memset(s->p[who].lab, 0, sizeof s->p[who].lab);  // (the scene again)
    s->p[who].lab_scene = w->scene, s->p[who].lab[w->nth] = w->label;
    pg_compare(s, who, w->nth);
}
// Our player confirms the page shown (a press again on a page that waits changes nothing).
static void pg_press(PgState *s, uint32_t label, uint64_t now) {
    if (s->held) return;
    if (s->nth && s->label == label) s->page++;
    else {
        s->nth++, s->page = 0, s->label = label;
        if (s->nth < PG_LABELS) s->lab[s->nth] = label;
        for (int i = 0; i < PG_PLAYERS; i++) pg_compare(s, i, s->nth);
    }
    s->held = true, s->held_ns = now;
}
// Players in our scene, there (bits), who have not confirmed as far as we did.
static uint32_t pg_waiting(PgState *s, uint32_t there, uint64_t now) {
    uint32_t w = 0;
    if (!s->scene || !s->held) return 0;
    for (int i = 0; i < PG_PLAYERS; i++) {
        if (!(there >> i & 1) || s->p[i].scene != s->scene || now - s->p[i].heard_ns > PG_AGE_NS || s->p[i].ignored || s->p[i].apart) continue;
        if (s->p[i].nth > s->nth || (s->p[i].nth == s->nth && s->p[i].page >= s->page)) continue;
        uint64_t since = s->p[i].moved_ns > s->held_ns ? s->p[i].moved_ns : s->held_ns;
        if (now - since > PG_SILENT_NS) s->p[i].ignored = true;
        else w |= 1u << i;
    }
    return w;
}
// Scenes whose words both games show at the same time. Not each player's own small ones (a chest, a meal, a bed, a statue...).
static bool pg_scene(const char *flow) {
    static const char *const own[] = {"Demo000_", "Demo001_", "Demo002_", "Demo005_", "Demo006_", "Demo007_", "Demo010_", "Demo011_",
                                      "Demo017_", "Demo025_", "Demo029_", "Demo034_", "Demo042_", "Demo043_", "Demo045_", "Demo048_", "Demo707_"};
    if (strncmp(flow, "Demo", 4) && strncmp(flow, "SDemo_", 6) && strncmp(flow, "Npc_King_", 9)) return false;
    for (unsigned i = 0; i < sizeof own / sizeof *own; i++) if (!strncmp(flow, own[i], 8)) return false;
    return true;
}
