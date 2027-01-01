// Part of runtime/coop.c (included by seamless_talk.inc, same translation unit).
// (BOTW Seamless Coop, PAGESYNC) A scene lived together: its pages are turned together.
//
// Real game of 2026-12-28, first tower: who had started the scene went on reading, the partner's words did not follow. The
// message window works in one function of the game (0x70013f4584): with a page fully shown (+0x368 = 2) it looks at its pad
// (+0x60, buttons just pressed at +8: bits 0 and 1). In a scene that both games play, a press is kept from it until every
// player of that scene has pressed too; then it gets it, and turns the page as it always does, sound included. Pages that turn
// by themselves (captions) and answers are left alone. A player who died, left, skipped the scene or was not heard is not
// waited for; one who confirms nothing for 45 s is not waited for any more in that scene. Rules: coop_pages.h.
// SAVAGEWIND_COOP_PAGESYNC=0: each at their own pace. Not in free co-op, nor with the host's "Shared cutscenes" off.
#include "../coop_pages.h"
#define COOP_EV_SEAMLESS_PAGE 212
#define COOP_EV_SEAMLESS_PAGE_LABEL 220
#define A_MSG_CALC 0x70013f4584ull
#define MSG_PAD 0x60
static GuestFn pg_calc_orig;
static PgState pgs;
static struct { uint64_t beat_ns, say_ns; volatile uint32_t there; bool told, said; } pgw;
static bool pagesync_on(void) {
    static int on = -1;
    return sw_on_c(PAGESYNC, &on) && !ownstory_on() && coop_net_shared_story() != 0;
}
static void pg_send(bool over) {
    PgWire w = {.scene = pgs.scene, .nth = pgs.nth, .page = pgs.page, .over = over};
    coop_net_send_event(COOP_EV_SEAMLESS_PAGE, &w, sizeof w);
}
static void page_ev(const uint8_t *data, int len, int origin) {
    PgWire w;
    if (len != (int)sizeof w || origin == (inv_me() & 7)) return;
    memcpy(&w, data, sizeof w);
    pthread_mutex_lock(&tk_lock);
    pg_heard(&pgs, origin, &w, plat_now_ns());
    pthread_mutex_unlock(&tk_lock);
}
static void page_label_ev(const uint8_t *data, int len, int origin) {
    PgLabel w;
    if (len != (int)sizeof w || origin == (inv_me() & 7)) return;
    memcpy(&w, data, sizeof w);
    pthread_mutex_lock(&tk_lock);
    bool was = pgs.p[origin & 7].apart;
    pg_label_heard(&pgs, origin, &w);
    bool now = pgs.p[origin & 7].apart;
    pthread_mutex_unlock(&tk_lock);
    if (now && !was) LOG("[seamless] pages: player %d reads another message %d than ours: each at their own pace\n", origin, w.nth);
}
// Our player confirmed a page (tk_lock held): a new message is told by its mark.
static void pg_confirm(uint32_t label, uint64_t now) {
    uint16_t was = pgs.nth;
    pg_press(&pgs, label, now);
    if (pgs.nth == was) return;
    PgLabel w = {.scene = pgs.scene, .label = label, .nth = pgs.nth};
    coop_net_send_event(COOP_EV_SEAMLESS_PAGE_LABEL, &w, sizeof w);
}
static bool pg_apart(int who) { return pgs.scene && pgs.p[who & 7].apart; }
static uint32_t pg_label(uint64_t w, char *b, size_t cap) {
    char a[96];
    return (tk_text_mark(LD64(w + MSG_TEXT_A), a, sizeof a) * 31u ^ tk_text_mark(LD64(w + MSG_TEXT_B), b, cap)) | 1u;
}
static void pg_calc_hook(Cpu *c) {
    uint64_t w = c->x[0];
    if (!pgs.scene || !in_guest(w) || !in_guest(w + 0x7a0)) { pg_calc_orig(c); return; }
    uint32_t st = LD32(w + MSG_STATE);
    uint64_t text = LD64(w + 0x318), pad = LD64(w + MSG_PAD), now = plat_now_ns();
    char b[96] = "";
    if (st == 2 && in_guest(pad) && LDF32(w + 0x5fc) == 0 /* no time limit: it waits for a press */ && !(in_guest(text) && (LD8(text + 0x5f) & 1))) {
        uint32_t btn = LD32(pad + 8);
        pthread_mutex_lock(&tk_lock);
        bool pressed = (btn & 3) && !pgs.held;
        if (pressed) {
            uint32_t label = pg_label(w, b, sizeof b);
            pg_confirm(label, now);
            pgw.told = false, pgw.say_ns = now + 700000000ull;
        }
        uint32_t wait = pg_waiting(&pgs, pgw.there, now);
        bool go = pgs.held && !wait;
        uint64_t held = now - pgs.held_ns;
        if (go) pgs.held = false;
        int nth = pgs.nth, page = pgs.page;
        pthread_mutex_unlock(&tk_lock);
        if (pressed && wait) LOG("[seamless] pages: message %d page %d \"%s\": read here, waits for players %x\n", nth, page, b, wait);
        if (go) LOG("[seamless] pages: message %d page %d: turned %.1f s after our press\n", nth, page, (double)held / 1e9);
        ST32(pad + 8, go ? btn | (btn & 3 ? 0 : 1) : btn & ~3u);
        pg_calc_orig(c);
        ST32(pad + 8, btn);
        return;
    }
    uint32_t label = st == 3 ? pg_label(w, b, sizeof b) : 0;
    pg_calc_orig(c);
    if (st == 3 && LD32(w + MSG_STATE) != 3) {  // (an answer is a page read too)
        pthread_mutex_lock(&tk_lock);
        pg_confirm(label, now), pgs.held = false, pgw.told = false;
        pthread_mutex_unlock(&tk_lock);
    }
}
static void pages_frame(Cpu *c, uint64_t now, uint64_t ev) {
    if (!pg_calc_orig || !pagesync_on()) return;
    char flow[64] = "", entry[64] = "";
    uint32_t scene = 0;
    if (in_guest(ev) && text_at(LD64(ev + 0x68), flow, sizeof flow) && text_at(LD64(ev + 0xc0), entry, sizeof entry) && (tkc.on || pg_scene(flow))) {
        scene = 2166136261u;
        for (const char *q = flow; *q; q++) scene = (scene ^ (uint8_t)*q) * 16777619u;
        for (const char *q = entry; *q; q++) scene = (scene ^ (uint8_t)*q) * 16777619u;
        scene |= 1u;
    }
    pgw.there = coop_net_world_players(3.0) & ~(1u << (inv_me() & 7));
    pthread_mutex_lock(&tk_lock);
    bool changed = scene != pgs.scene;
    if (changed) {
        if (!scene) pg_send(true);
        pg_enter(&pgs, scene), pgw.told = false;
    }
    if (scene && (!pgw.told || now >= pgw.beat_ns)) pg_send(false), pgw.told = true, pgw.beat_ns = now + 1000000000ull;
    uint32_t wait = pg_waiting(&pgs, pgw.there, now);
    pthread_mutex_unlock(&tk_lock);
    if (wait && now >= pgw.say_ns) {
        char who[COOP_NAME_LEN] = "";
        tk_name(__builtin_ctz(wait), who, sizeof who);
        tk_say(now, SAY("En attente de %.16s…", "Waiting for %.16s…"), who);
        pgw.say_ns = now + 5000000000ull, pgw.said = true;
    } else if (!wait && pgw.said) tk.say_until = 0, pgw.said = false;
}
static void pages_hook(void) {
    if (pg_calc_orig || !pagesync_on()) return;
    pg_calc_orig = (GuestFn)dispatch_lookup(A_MSG_CALC);  // (only called through the window's table of methods)
    if (pg_calc_orig) hle_override(A_MSG_CALC, pg_calc_hook, "coop shared scene pages");
    LOG("[seamless] pages: %s\n", pg_calc_orig ? "scenes lived together turn their pages together" : "not possible with this game code: off");
}
RT_ON_RESET(seamless_pages_reset) { memset(&pgs, 0, sizeof pgs), memset(&pgw, 0, sizeof pgw); }
