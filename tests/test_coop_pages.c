// (BOTW Seamless Coop, PAGESYNC) runtime/coop_pages.h: two games turn the pages of one scene together, and never get stuck.
#include <assert.h>
#include <stdio.h>
#include "../runtime/coop_pages.h"
#define S 1000000000ull
static PgWire wire(const PgState *s) { return (PgWire){.scene = s->scene, .nth = s->nth, .page = s->page}; }
static void tell(PgState *to, int from, const PgState *s, uint64_t t) { PgWire w = wire(s); pg_heard(to, from, &w, t); }
int main(void) {
    assert(pg_scene("Demo166_0") && pg_scene("Demo004_0") && pg_scene("Demo164_0") && pg_scene("Npc_King_Vagrant004") && pg_scene("Demo033_0"));
    assert(!pg_scene("Demo000_0") && !pg_scene("Demo006_0") && !pg_scene("Npc_TripMaster_01") && !pg_scene("Demo707_0"));
    PgState a = {0}, b = {0};
    uint64_t t = 100 * S;
    pg_enter(&a, 7), pg_enter(&b, 7), tell(&a, 1, &b, t), tell(&b, 0, &a, t);
    // A reads faster: their page waits; pressed again and again, it still waits
    pg_press(&a, 11, t), pg_press(&a, 11, t + 1), tell(&b, 0, &a, t);
    assert(a.nth == 1 && a.page == 0 && pg_waiting(&a, 3, t) == 2);
    // B confirms: both turn it
    pg_press(&b, 11, t + S), tell(&a, 1, &b, t + S);
    assert(!pg_waiting(&a, 3, t + S) && !pg_waiting(&b, 3, t + S));
    a.held = b.held = false;
    // the second page of the same message
    pg_press(&b, 11, t + 2 * S), tell(&a, 1, &b, t + 2 * S);
    assert(b.page == 1 && pg_waiting(&b, 3, t + 2 * S) == 1);
    // a language with fewer pages: A is already at the next message, that is further
    pg_press(&a, 12, t + 3 * S), tell(&b, 0, &a, t + 3 * S);
    assert(!pg_waiting(&b, 3, t + 3 * S) && pg_waiting(&a, 3, t + 3 * S) == 2);
    // B is dead, gone, or in another scene: nobody is waited for
    assert(!pg_waiting(&a, 1, t + 3 * S));
    assert(!pg_waiting(&a, 3, t + 9 * S));       // (not heard any more)
    PgWire other = {.scene = 9};
    pg_heard(&a, 1, &other, t + 4 * S);
    assert(!pg_waiting(&a, 3, t + 4 * S));
    // B left their pad: 45 s, then never again in this scene; the next scene counts them again
    for (int i = 4; i < 48; i++) tell(&a, 1, &b, t + i * S), assert(pg_waiting(&a, 3, t + i * S) == 2);
    tell(&a, 1, &b, t + 50 * S);
    assert(!pg_waiting(&a, 3, t + 50 * S));
    a.held = false, pg_press(&a, 13, t + 51 * S), tell(&a, 1, &b, t + 51 * S);
    assert(!pg_waiting(&a, 3, t + 51 * S));
    pg_enter(&a, 8), pg_enter(&b, 8), tell(&a, 1, &b, t + 60 * S), pg_press(&a, 1, t + 60 * S);
    assert(pg_waiting(&a, 3, t + 60 * S) == 2);
    // Purah, 2027-01-01: the same scene, but one of them had met her: another message at the same place. Nobody waits any more.
    PgState h = {0}, g = {0};
    pg_enter(&h, 20), pg_enter(&g, 20), pg_press(&h, 69, t), pg_press(&g, 33, t), tell(&h, 1, &g, t), tell(&g, 0, &h, t);
    h.held = g.held = false, pg_press(&h, 70, t), tell(&g, 0, &h, t);
    assert(pg_waiting(&h, 3, t) == 2);
    PgLabel l = {20, 33, 1, 0}, m = {20, 69, 1, 0};
    pg_label_heard(&h, 1, &l), pg_label_heard(&g, 0, &m);
    assert(h.p[1].apart && g.p[0].apart && !pg_waiting(&h, 3, t));
    // the scene again, the same words this time: together again; what was heard before we come in counts too
    PgWire gone = {.scene = 20, .over = 1};
    pg_heard(&h, 1, &gone, t), pg_enter(&h, 0), l.label = 69;
    pg_label_heard(&h, 1, &l), pg_enter(&h, 20), pg_press(&h, 69, t);
    assert(!h.p[1].apart);
    l.nth = 2, l.label = 5, pg_label_heard(&h, 1, &l);
    assert(!h.p[1].apart);
    h.held = false, pg_press(&h, 6, t);
    assert(h.p[1].apart);
    l.nth = PG_LABELS, pg_label_heard(&h, 1, &l), l.nth = 0, pg_label_heard(&h, 1, &l), pg_label_heard(&h, 9, &l);
    puts("test_coop_pages: ok");
}
