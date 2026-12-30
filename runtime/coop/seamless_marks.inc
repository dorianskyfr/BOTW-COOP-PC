// Part of runtime/coop.c (included by mapmark.inc before its events, same translation unit).
// (BOTW Seamless Coop, MARKSYNC) The shared markers of the session (seamless_marks.h) and our map say the same: after a
// death, a load, or for a player who comes (back) in. SAVAGEWIND_COOP_MARKSYNC=0: told once, as before.
#include "seamless_marks.h"
static SmList sm_list;
static int sm_send_i = -1;
static uint32_t sm_players;
static bool sm_on(void) { static int on = -1; return sw_on_c(MARKSYNC, &on); }
static uint32_t sm_colours(const MarkNow *now, int n) {
    uint32_t u = 0;
    for (int i = 0; i < n; i++) if (mapmark_is_pin(now[i].no)) u |= 1u << (now[i].no - 37);
    return u;
}
static bool sm_place(Cpu *c, SmMark *m) {
    MarkNow now[256];
    int n = mapmark_list(now, 256), here = sm_pick(m->no, n > 0 ? sm_colours(now, n) : 0);
    if (n < 0 || !mapmark_place(c, here, m->pos)) return false;
    m->here = (int8_t)here;
    mm_known_add(here, m->pos, true);
    if (mm_known_n) mm_known[mm_known_n - 1].got = !m->ours;
    return true;
}
// A marker event from another player. true: done here.
static bool sm_event(Cpu *c, const CoopMapMark *e) {
    if (!sm_on()) return false;
    SmMark *m = sm_find(&sm_list, e->no, e->pos);
    uint64_t now_ns = plat_now_ns(), then = now_ns > e->age_s * 1000000000ull ? now_ns - e->age_s * 1000000000ull : 1;
    if (m && !fk_newer(m->changed_ns, e->age_s, now_ns)) return true;  // (told again, and older than what we know)
    if (e->what == COOP_MAPMARK_ADD) {
        if (m && m->alive) return true;  // (known: told again to all when somebody comes in)
        MarkNow now[256];
        for (int i = 0, n = mapmark_list(now, 256); i < n; i++)
            if (now[i].no == e->no && mm_near(now[i].pos, e->pos)) {  // (both saves had it)
                m = sm_put(&sm_list, e->no, e->pos, e->no), m->ours = true, m->changed_ns = then;
                for (int k = 0; k < mm_known_n; k++)
                    if (mm_known[k].no == e->no && mm_near(mm_known[k].pos, e->pos)) mm_known[k].shared = true;
                return true;
            }
        m = sm_put(&sm_list, e->no, e->pos, 0), m->ours = false, m->changed_ns = then;
        bool ok = sm_place(c, m);
        LOG("[seamless] marks: got marker No %d at %.1f %.1f: %s%s\n", e->no, e->pos[0], e->pos[2],
            ok ? "placed" : "not placed yet", ok && m->here != m->no ? " in another colour (ours is in use)" : "");
        return true;
    }
    if (!m) {
        // A deletion can precede an older replay of the marker, including on a fresh join.
        m = sm_put(&sm_list, e->no, e->pos, 0);
        m->alive = false, m->ours = false, m->changed_ns = then;
        return true;
    }
    if (!m->alive) { m->changed_ns = then; return true; }
    m->alive = false, m->changed_ns = then;
    for (int i = mm_known_n - 1; i >= 0; i--)
        if (mm_known[i].no == m->here && mm_near(mm_known[i].pos, m->pos)) mm_known_del(i);
    bool ok = mapmark_remove(c, m->here, m->pos);
    LOG("[seamless] marks: marker No %d at %.1f %.1f removed by the other player: %s\n", e->no, e->pos[0], e->pos[2],
        ok ? "removed here" : "not here");
    return true;
}
// (mapmark_poll) one of ours is new / one is gone from our map. The number the others know it by.
static void sm_new(int no, const float pos[3], bool share) {
    if (!sm_on() || !share) return;
    SmMark *m = sm_put(&sm_list, no, pos, no);
    m->ours = true, m->changed_ns = plat_now_ns();
}
static void sm_forget(void) { sm_list.n = 0, sm_send_i = -1; }  // (a save loaded with co-op off: another game)
static int sm_gone(int here, const float pos[3], bool moved_by_ours) {
    SmMark *m = sm_on() ? sm_find_here(&sm_list, here, pos) : NULL;
    if (!m) return here;
    if (moved_by_ours) m->here = 0;  // (our own pin took its colour: placed again in another)
    else m->alive = false, m->changed_ns = plat_now_ns();
    return m->no;
}
// Just after a load: ours are shared ones still; those removed since the save go.
static void sm_primed(Cpu *c) {
    if (!sm_on()) return;
    int gone = 0, back = 0;
    for (int i = 0; i < sm_list.n; i++) {
        SmMark *m = &sm_list.m[i];
        if (!m->alive && !m->here) continue;  // (a deletion heard before we ever placed it)
        int at = -1;
        for (int k = 0; k < mm_known_n && at < 0; k++)
            if (mm_known[k].no == (m->here ? m->here : m->no) && mm_near(mm_known[k].pos, m->pos)) at = k;
        if (at >= 0 && m->alive) mm_known[at].shared = true, mm_known[at].got = !m->ours;
        else if (at >= 0) mm_known_del(at), gone += mapmark_remove(c, m->here ? m->here : m->no, m->pos);
        else if (m->alive) m->here = 0, m->tries = 0, back++;
    }
    if (gone || back) LOG("[seamless] marks: after the load: %d shared marker(s) to put back, %d removed since the save taken off\n", back, gone);
}
static void sm_frame(Cpu *c) {  // (with each look at our map, after what changed there was seen)
    if (!sm_on() || !sharemarks_on()) { sm_players = 0; return; }
    for (int i = 0; i < sm_list.n; i++) {
        SmMark *m = &sm_list.m[i];
        if (!m->alive || m->here || m->tries >= 20) continue;
        m->tries++;
        if (sm_place(c, m)) LOG("[seamless] marks: marker No %d at %.1f %.1f put back on our map (as No %d)\n", m->no, m->pos[0], m->pos[2], m->here);
        break;
    }
    uint32_t players = coop_net_players(10.0);
    if (players & ~sm_players && sm_list.n) sm_send_i = 0, LOG("[seamless] marks: a player came: our %d shared markers told again\n", sm_list.n);
    sm_players = players;
    for (int k = 0; k < 2 && sm_send_i >= 0 && sm_send_i < sm_list.n; k++, sm_send_i++)
        mapmark_send(sm_list.m[sm_send_i].alive ? COOP_MAPMARK_ADD : COOP_MAPMARK_DEL, sm_list.m[sm_send_i].no, sm_list.m[sm_send_i].pos,
                     fk_age(sm_list.m[sm_send_i].changed_ns, plat_now_ns()));
    if (sm_send_i >= sm_list.n) sm_send_i = -1;
}
