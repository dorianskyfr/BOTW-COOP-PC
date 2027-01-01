// Rules of the important conversations (runtime/coop_talk.h), with invented names.
#include "coop_talk.h"
#include <stdio.h>
static int bad;
#define OK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
#define S 1000000000ull
static const TkRow tab[] = {
    {"Elder", "Talk", "Met", ""},
    {"Elder", "Talk", "Gift", "+Met -Closed"},
    {"Smith", "Talk", "Order", ""},
};
typedef struct { int met, gift, closed; } World;
static int flag(const char *n, void *ctx) {
    World *w = ctx;
    return !strcmp(n, "Met") ? w->met : !strcmp(n, "Gift") ? w->gift : !strcmp(n, "Closed") ? w->closed : -1;
}
static TkWire answer(const TkSession *s, int state, int busy) {
    TkWire w = {.ver = TK_VER, .op = TK_OP_ANSWER, .id = s->id, .rev = s->rev, .state = state, .busy = busy};
    return w;
}
static TkWire ask(const TkSession *s) {
    TkWire w = {.ver = TK_VER, .op = TK_OP_ASK, .initiator = s->initiator, .id = s->id, .rev = s->rev,
                .members = s->members, .talk = s->talk};
    for (int p = 0; p < TK_PLAYERS; p++) w.state |= (s->state[p] == TK_READY) << p;
    return w;
}
int main(void) {
    // when a conversation matters
    World w = {0, 0, 0};
    uint32_t a, b;
    OK(tk_find(tab, 3, "Elder", "Talk") == 0 && tk_find(tab, 3, "Smith", "Talk") == 2 && tk_find(tab, 3, "Inn", "Talk") == -1);
    OK(!strcmp(tk_important(tab, 3, 0, flag, &w, &a), "Met"));
    w.met = 1;
    OK(!strcmp(tk_important(tab, 3, 0, flag, &w, &b), "Gift") && a != b);
    w.closed = 1;
    OK(!tk_important(tab, 3, 0, flag, &w, NULL));
    w.closed = 0, w.gift = 1;
    OK(!tk_important(tab, 3, 0, flag, &w, NULL));
    OK(!tk_important(tab, 3, 2, flag, &w, NULL));  // (a flag this game does not know asks nothing)
    // two players: no start before the yes, whatever the time
    float pos[3] = {1, 2, 3};
    TkSession s, g = {0};
    tk_open(&s, 0, 77, 0, 5, pos, 1u << 1, 10 * S);
    OK(!tk_may_start(&s, 0, 10 * S) && !tk_may_start(&s, 0, 100000 * S));
    TkWire q = ask(&s);
    OK(tk_heard(&g, 0, &q, 1, 10 * S) && !tk_heard(&g, 0, &q, 1, 11 * S) && g.state[1] == TK_ASKED && g.state[0] == TK_READY);
    TkWire go = {.op = TK_OP_GO, .id = 77, .rev = 1};
    OK(!tk_go(&g, 0, &go, 1));
    TkWire r = answer(&g, TK_READY, TK_FAR);
    OK(tk_answer(&s, 1, &r, 12 * S) && !tk_may_start(&s, 0, 12 * S));
    r = answer(&g, TK_READY, TK_FREE);
    OK(tk_answer(&s, 1, &r, 13 * S) && tk_may_start(&s, 0, 13 * S) && !tk_may_start(&s, 0, 30 * S));
    g.state[1] = TK_READY;
    OK(tk_go(&g, 0, &go, 1) && !tk_go(&g, 2, &go, 1));
    // the yes is kept while the invitation is only said again, taken back freely
    q = ask(&s);
    OK(!tk_heard(&g, 0, &q, 1, 13 * S) && g.state[1] == TK_READY);
    r = answer(&g, TK_ASKED, TK_FREE);
    OK(tk_answer(&s, 1, &r, 14 * S) && !tk_may_start(&s, 0, 14 * S));
    r = answer(&g, TK_LATER, TK_FREE);
    OK(tk_answer(&s, 1, &r, 14 * S) && !tk_may_start(&s, 0, 14 * S));
    // our own player busy
    r = answer(&g, TK_READY, TK_FREE);
    OK(tk_answer(&s, 1, &r, 14 * S));
    s.busy[0] = TK_MENU;
    OK(!tk_may_start(&s, 0, 14 * S));
    // an answer to another invitation, from a stranger, or malformed
    r.id = 76;
    OK(!tk_answer(&s, 1, &r, 15 * S));
    r.id = 77;
    OK(!tk_answer(&s, 3, &r, 15 * S) && !tk_answer(&s, 0, &r, 15 * S) && !tk_answer(&s, 9, &r, 15 * S));
    r.busy = 99;
    OK(!tk_answer(&s, 1, &r, 15 * S));
    // three players, one leaves: every answer is asked again, old ones are worthless
    tk_open(&s, 0, 90, 0, 5, pos, 1u << 1 | 1u << 2, 20 * S);
    memset(&g, 0, sizeof g);
    q = ask(&s);
    OK(tk_heard(&g, 0, &q, 1, 20 * S));
    TkWire old = answer(&s, TK_READY, TK_FREE);
    OK(tk_answer(&s, 1, &old, 20 * S) && tk_answer(&s, 2, &old, 20 * S) && tk_may_start(&s, 0, 20 * S));
    OK(tk_members(&s, 1u << 1) && s.rev == 2 && s.state[0] == TK_ASKED && !tk_may_start(&s, 0, 20 * S));
    OK(!tk_answer(&s, 1, &old, 21 * S));
    TkWire q2 = ask(&s);
    OK(tk_heard(&g, 0, &q2, 1, 21 * S) && !tk_heard(&g, 0, &q, 1, 21 * S) && g.rev == 2);
    r = answer(&s, TK_READY, TK_FREE);
    OK(tk_answer(&s, 1, &r, 21 * S) && !tk_may_start(&s, 0, 21 * S));
    s.state[0] = TK_READY;
    OK(tk_may_start(&s, 0, 21 * S));
    // one joins: asked too, the others keep their answer
    OK(!tk_members(&s, 1u << 1 | 1u << 3) && s.state[1] == TK_READY && !tk_may_start(&s, 0, 21 * S));
    int of;
    OK(tk_ready_count(&s, &of) == 2 && of == 3);
    // alone: over; the initiator's silence too
    tk_members(&s, 0);
    OK(tk_alone(&s) && !tk_may_start(&s, 0, 21 * S));
    OK(!tk_lost(&g, 22 * S) && tk_lost(&g, 60 * S));
    // the same invitation heard again after a silence: our yes still counts; a cancelled one starts from nothing
    TkSession z = {0};
    OK(tk_heard(&z, 0, &q2, 1, 21 * S));
    z.state[1] = TK_READY, z.used = false, z.silent = true;
    OK(tk_heard(&z, 0, &q2, 1, 40 * S) && z.used && z.state[1] == TK_READY && !tk_lost(&z, 41 * S));
    z.used = false;
    OK(tk_heard(&z, 0, &q2, 1, 42 * S) && z.state[1] == TK_ASKED);
    // eight players
    tk_open(&s, 7, 5, 0, 5, pos, 0x7f, 30 * S);
    r = answer(&s, TK_READY, TK_FREE);
    for (int p = 0; p < 7; p++) {
        OK(!tk_may_start(&s, 7, 30 * S));
        tk_answer(&s, p, &r, 30 * S);
    }
    OK(tk_may_start(&s, 7, 30 * S));
    // the answers: the initiator's, whatever the pace of the other game
    TkConv v = {0}, h;
    OK(!tk_conv_learn(&v, 9, 100, 0, 1));
    tk_conv_open(&v, 0, 9, 0, S), h = v;
    OK(tk_conv_value(&v, 100) == -1);
    OK(tk_conv_learn(&v, 9, 100, 0, 2) && !tk_conv_learn(&v, 9, 100, 0, 1) && !tk_conv_learn(&v, 8, 100, 1, 1));
    OK(tk_conv_learn(&v, 9, 100, 1, 0) && tk_conv_learn(&v, 9, 200, 0, 1));  // (the same question again, then another)
    OK(tk_conv_value(&v, 100) == 2 && tk_conv_value(&v, 200) == 1);
    tk_conv_done(&v, 100);
    OK(tk_conv_value(&v, 100) == 0 && tk_conv_value(&v, 200) == 1);
    tk_conv_done(&v, 100);
    OK(tk_conv_value(&v, 100) == -1);
    // a silent initiator: only after a long wait, and never without a press first
    OK(!tk_conv_silent(0, 10 * TK_SILENT_NS) && !tk_conv_silent(S, S + TK_SILENT_NS - 1) && tk_conv_silent(S, S + TK_SILENT_NS));
    OK(!tk_conv_silent(S, S - 1));
    OK(!tk_conv_learn(&v, 9, 300, 0, 8) && !tk_conv_learn(&v, 9, 300, -1, 0));
    for (int i = 0; i < 200; i++) tk_conv_learn(&v, 9, 1000 + i, 0, 1), tk_conv_done(&v, 1000 + i);
    OK(v.known == TK_PICKS && v.asked == TK_PICKS);
    v.drawn = 0;  // (the same draws in both games)
    int seen = 0;
    for (int i = 0; i < 60; i++) {
        uint32_t x = tk_conv_draw(&v, 4);
        OK(x == tk_conv_draw(&h, 4) && x < 4);
        seen |= 1 << x;
    }
    OK(seen == 15);
    // spoken to again after the partner let the banner pass: shown to them again; not while somebody said yes
    TkSession o, n1 = {0};
    tk_open(&o, 0, 500, 0, 5, pos, 1u << 1 | 1u << 2, 10 * S);
    q = ask(&o);
    OK(tk_heard(&n1, 0, &q, 1, 10 * S) && !tk_ask_again(&o, 501, 25 * S, 20 * S) && o.id == 500);
    OK(tk_ask_again(&o, 501, 25 * S, 40 * S) && o.id == 501 && o.state[0] == TK_READY);
    q = ask(&o);
    OK(tk_heard(&n1, 0, &q, 1, 41 * S) && n1.id == 501 && n1.state[1] == TK_ASKED);
    r = answer(&n1, TK_READY, TK_FREE);
    OK(tk_answer(&o, 1, &r, 42 * S) && !tk_ask_again(&o, 502, 25 * S, 90 * S) && o.id == 501);
    // where it waits: the first player walked on 33 m, their partner beside them is there; both gone is gone
    OK(tk_away(true, true, false, 33, 1e9f, 40) == 0 && tk_away(true, false, false, 33, 4, 40) == 4);
    OK(tk_away(true, true, true, 60, 1e9f, 40) == 60 && tk_away(true, false, true, 60, 4, 40) == 60);
    OK(tk_away(true, false, false, 3, 30, 40) == 3 && tk_away(false, true, false, 20, 0, 40) == 20);
    // the two conversations went different ways (2027-01-01, Purah): theirs answers what we were not asked yet
    TkConv way;
    tk_conv_open(&way, 1, 77, 0, S);
    OK(!tk_conv_passed(&way, 70));
    OK(tk_conv_learn(&way, 77, 70, 0, 1) && !tk_conv_passed(&way, 70));  // (the answer to this very question)
    tk_conv_done(&way, 70);
    OK(!tk_conv_passed(&way, 70) && !tk_conv_passed(&way, 71));          // (nothing ahead of us: they think it over)
    OK(!tk_conv_part(&way, 71, false, 60 * S) && !tk_conv_part(&way, 71, true, 7 * S) && tk_conv_part(&way, 71, true, 8 * S));
    OK(tk_conv_learn(&way, 77, 31, 0, 0) && tk_conv_passed(&way, 71) && !tk_conv_passed(&way, 31));
    OK(!tk_conv_part(&way, 71, false, 7 * S) && tk_conv_part(&way, 71, false, 8 * S));
    way.parted = true;
    OK(!tk_conv_part(&way, 71, false, S) && tk_conv_part(&way, 71, false, 2 * S));
    OK(tk_conv_value(&way, 31) == 0);  // (where the two ways meet again, theirs is still the answer)
    printf(bad ? "FAILED %d\n" : "talk rules ok\n", bad);
    return bad != 0;
}
