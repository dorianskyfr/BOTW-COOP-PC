// BOTW Seamless Coop: important conversations started together (the rules, without the game: tests/test_coop_talk.c).
// A player talks to someone whose conversation would advance the main story: nothing starts. Every connected player is
// asked; it starts when each one said yes, is free and is there. No countdown starts it, nobody is moved, no answer is
// given in a player's name. One invitation per initiator; its id and revision make an old answer worthless.
#ifndef COOP_TALK_H
#define COOP_TALK_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define TK_VER 1
#define TK_PLAYERS 8
#define TK_BEAT_NS 1000000000ull    // an invitation and the answers are said again this often
#define TK_LOST_NS 8000000000ull    // no word from the initiator for this long: its invitation is over
#define TK_FRESH_NS 4000000000ull   // an answer older than this does not count for the start

enum { TK_OP_ASK = 1, TK_OP_ANSWER, TK_OP_GO, TK_OP_CANCEL, TK_OP_PICK, TK_OP_END };
enum { TK_ASKED, TK_READY, TK_LATER };
enum { TK_FREE, TK_FAR, TK_MENU, TK_SCENE, TK_LOADING, TK_FIGHT, TK_DOWN, TK_ENEMY, TK_BUSY_COUNT };

typedef struct TkRow { const char *flow, *entry, *flag, *when; } TkRow;

typedef struct TkWire {
    uint8_t ver, op, initiator, state, busy, pad[3];
    uint32_t id, rev, table, area, members;
    uint16_t talk, pad2;
    float pos[3];
} TkWire;
_Static_assert(sizeof(TkWire) == 44, "talk packet");

typedef struct TkSession {
    bool used, gone_said, silent;  // silent: over for want of news; heard again, our answer still counts
    int initiator;
    uint32_t id, rev, area, members;
    uint16_t talk;
    float pos[3];
    uint8_t state[TK_PLAYERS], busy[TK_PLAYERS];
    uint64_t heard[TK_PLAYERS], made_ns;
} TkSession;

// ---- is a conversation important now?
typedef int (*TkFlag)(const char *name, void *ctx);  // 1 on, 0 off, -1 unknown
static inline bool tk_conditions(const char *when, TkFlag flag, void *ctx) {
    while (*when) {
        char n[64];
        size_t k = 0;
        bool want = *when++ == '+';
        while (*when && *when != ' ' && k < sizeof n - 1) n[k++] = *when++;
        n[k] = 0;
        while (*when == ' ') when++;
        int v = flag(n, ctx);
        if (v >= 0 && (v == 1) != want) return false;
    }
    return true;
}
// The rows of one conversation are consecutive (the table is sorted): the first one, or -1.
static inline int tk_find(const TkRow *t, int n, const char *flow, const char *entry) {
    for (int i = 0; i < n; i++)
        if (!strcmp(t[i].flow, flow) && !strcmp(t[i].entry, entry)) return i;
    return -1;
}
static inline bool tk_same(const TkRow *a, const TkRow *b) { return !strcmp(a->flow, b->flow) && !strcmp(a->entry, b->entry); }
// The story flag it can set now (NULL: it changes nothing). *mark: the state of all its flags, to know the situation again.
static inline const char *tk_important(const TkRow *t, int n, int first, TkFlag flag, void *ctx, uint32_t *mark) {
    const char *hit = NULL;
    uint32_t h = 2166136261u;
    for (int i = first; i >= 0 && i < n && tk_same(&t[i], &t[first]); i++) {
        int v = flag(t[i].flag, ctx);
        bool now = v == 0 && tk_conditions(t[i].when, flag, ctx);
        h = (h ^ (uint32_t)(v * 2 + 2 + now)) * 16777619u;
        if (now && !hit) hit = t[i].flag;
    }
    if (mark) *mark = h;
    return hit;
}
static inline uint32_t tk_table_mark(const TkRow *t, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) {
        const char *s[4] = {t[i].flow, t[i].entry, t[i].flag, t[i].when};
        for (int k = 0; k < 4; k++)
            for (const char *p = s[k]; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    }
    return h;
}

// ---- the invitation, at the initiator
static inline void tk_open(TkSession *s, int me, uint32_t id, int talk, uint32_t area, const float pos[3],
                           uint32_t members, uint64_t now) {
    memset(s, 0, sizeof *s);
    s->used = true, s->initiator = me, s->id = id, s->rev = 1, s->talk = (uint16_t)talk, s->area = area;
    memcpy(s->pos, pos, sizeof s->pos);
    s->members = members | 1u << me, s->made_ns = now, s->state[me] = TK_READY;
}
// Who is connected now. True: somebody left, so every answer is asked again, the initiator's too.
static inline bool tk_members(TkSession *s, uint32_t members) {
    members |= 1u << s->initiator;
    uint32_t left = s->members & ~members, came = members & ~s->members;
    s->members = members;
    for (int p = 0; p < TK_PLAYERS; p++)
        if ((left | came) >> p & 1) s->state[p] = TK_ASKED, s->busy[p] = 0, s->heard[p] = 0;
    if (!left) return false;
    s->rev++;
    memset(s->state, TK_ASKED, sizeof s->state);
    return true;
}
// The initiator speaks to them again (wait: how long the first invitation was shown). True: it is asked again under a new
// id, so it is shown again to those who let it pass; not while somebody already said yes to it.
static inline bool tk_ask_again(TkSession *s, uint32_t id, uint64_t wait, uint64_t now) {
    if (!s->used || now - s->made_ns < wait) return false;
    for (int p = 0; p < TK_PLAYERS; p++)
        if (p != s->initiator && (s->members >> p & 1) && s->state[p] != TK_ASKED) return false;
    s->id = id, s->rev = 1, s->made_ns = now;
    return true;
}
static inline bool tk_alone(const TkSession *s) { return s->members == 1u << s->initiator; }
// An answer; false: not for this invitation as it stands.
static inline bool tk_answer(TkSession *s, int from, const TkWire *w, uint64_t now) {
    if (!s->used || from < 0 || from >= TK_PLAYERS || from == s->initiator || !(s->members >> from & 1) ||
        w->id != s->id || w->rev != s->rev || w->state > TK_LATER || w->busy >= TK_BUSY_COUNT) return false;
    s->state[from] = w->state, s->busy[from] = w->busy, s->heard[from] = now;
    return true;
}
static inline int tk_ready_count(const TkSession *s, int *of) {
    int n = 0, all = 0;
    for (int p = 0; p < TK_PLAYERS; p++)
        if (s->members >> p & 1) all++, n += s->state[p] == TK_READY;
    if (of) *of = all;
    return n;
}
// Everyone said yes, is free and near, and said so lately (me: this game's own player, whose state is always fresh).
static inline bool tk_may_start(const TkSession *s, int me, uint64_t now) {
    if (!s->used || tk_alone(s)) return false;
    for (int p = 0; p < TK_PLAYERS; p++) {
        if (!(s->members >> p & 1)) continue;
        if (s->state[p] != TK_READY || s->busy[p] != TK_FREE) return false;
        if (p != me && (!s->heard[p] || now - s->heard[p] > TK_FRESH_NS)) return false;
    }
    return true;
}

// How far a player is from where the conversation waits. A scene that starts by itself (automatic) waits where its first
// player walked in, and they walk on: near them is near it, as long as they are not gone from it themselves (left metres).
static inline float tk_away(bool automatic, bool mine, bool initiator_far, float place, float initiator, float left) {
    if (!automatic) return place;
    if (mine) return place <= left ? 0.0f : place;
    return !initiator_far && initiator < place ? initiator : place;
}

// ---- at the others
// An invitation heard (first time or again). True: a new one, or one whose answers are asked again.
static inline bool tk_heard(TkSession *s, int from, const TkWire *w, int me, uint64_t now) {
    if (w->initiator != from || from == me || !(w->members >> me & 1)) return false;
    bool same = s->id == w->id && s->rev == w->rev, fresh = !s->used || !same;
    if (s->used && s->id == w->id && w->rev < s->rev) return false;  // (an older packet, late)
    if (fresh && same && s->silent) {
        s->used = true, s->silent = false;
    } else if (fresh) {
        memset(s, 0, sizeof *s);
        s->used = true, s->initiator = from, s->id = w->id, s->rev = w->rev, s->made_ns = now;
    }
    s->talk = w->talk, s->area = w->area, s->members = w->members;
    memcpy(s->pos, w->pos, sizeof s->pos);
    for (int p = 0; p < TK_PLAYERS; p++)  // (state: bit per player who said yes, in the initiator's eyes)
        if (p != me) s->state[p] = w->state >> p & 1 ? TK_READY : TK_ASKED;
    s->heard[from] = now;
    return fresh;
}
static inline bool tk_lost(const TkSession *s, uint64_t now) {
    return s->used && now - s->heard[s->initiator] > TK_LOST_NS;
}
// The start: only for the invitation this player said yes to.
static inline bool tk_go(const TkSession *s, int from, const TkWire *w, int me) {
    return s->used && from == s->initiator && w->id == s->id && w->rev == s->rev && s->state[me] == TK_READY;
}

// ---- once started: the initiator picks the answers, the others get the same ones
// Each player reads at their own pace, so an answer is known by the question it belongs to (a mark of its message) and
// how many times that question was already asked in this conversation. Random lines are drawn from the invitation's id:
// the same ones in every game, nothing to send.
#define TK_PICKS 64
typedef struct TkPick { uint32_t key; uint8_t nth, value; } TkPick;
typedef struct TkConv {
    bool parted;              // a question was answered for our game alone: the initiator went another way
    bool on, over, seen;      // over: the initiator is done or gone, what is left is answered freely
    int initiator, talk;
    uint32_t id, drawn;
    int known, asked;
    TkPick pick[TK_PICKS];    // the initiator's answers
    uint32_t ask[TK_PICKS];   // the questions already answered in this game
    uint64_t open_ns, idle_ns;
} TkConv;
static inline void tk_conv_open(TkConv *v, int initiator, uint32_t id, int talk, uint64_t now) {
    memset(v, 0, sizeof *v);
    v->on = true, v->initiator = initiator, v->id = id, v->talk = talk, v->open_ns = now;
}
static inline int tk_conv_nth(const TkConv *v, uint32_t key) {
    int n = 0;
    for (int i = 0; i < v->asked; i++) n += v->ask[i] == key;
    return n;
}
// An answer of the initiator (said more than once: kept once, never changed).
static inline bool tk_conv_learn(TkConv *v, uint32_t id, uint32_t key, int nth, int value) {
    if (!v->on || v->id != id || nth < 0 || nth > 255 || value < 0 || value > 7 || v->known >= TK_PICKS) return false;
    for (int i = 0; i < v->known; i++)
        if (v->pick[i].key == key && v->pick[i].nth == nth) return false;
    v->pick[v->known++] = (TkPick){key, (uint8_t)nth, (uint8_t)value};
    return true;
}
// The initiator's answer to this question as asked now: 0.., or -1 (not given yet).
static inline int tk_conv_value(const TkConv *v, uint32_t key) {
    int nth = tk_conv_nth(v, key);
    for (int i = 0; i < v->known; i++)
        if (v->pick[i].key == key && v->pick[i].nth == nth) return v->pick[i].value;
    return -1;
}
// Our game asks something the initiator was never asked: they already answered a question this game has not come to. The two
// conversations went different ways (one of us had met that person, the other not): no answer will come for this one.
static inline bool tk_conv_passed(const TkConv *v, uint32_t key) {
    if (tk_conv_value(v, key) >= 0) return false;
    for (int i = 0; i < v->known; i++)
        if (v->pick[i].nth >= tk_conv_nth(v, v->pick[i].key)) return true;
    return false;
}
// That, or the pages already told it (coop_pages.h): which of the two has the longer way is not known here, and the two may
// meet again at this very question, so the answer is given some time to come. Once is enough: then only a moment.
static inline bool tk_conv_part(const TkConv *v, uint32_t key, bool apart, uint64_t waited) {
    return (apart || tk_conv_passed(v, key)) && waited >= (v->parted ? 2000000000ull : 8000000000ull);
}
// The initiator says nothing for a long time (away from the pad, or their scene is stuck): a player who already pressed A
// may choose for everyone, by holding Down. Never by itself: nobody's answer is given in their name.
#define TK_SILENT_NS 45000000000ull
static inline bool tk_conv_silent(uint64_t since, uint64_t now) { return since && now > since && now - since >= TK_SILENT_NS; }
static inline void tk_conv_done(TkConv *v, uint32_t key) {
    if (v->asked < TK_PICKS) v->ask[v->asked++] = key;
}
static inline uint32_t tk_conv_draw(TkConv *v, uint32_t n) {
    uint32_t h = v->id * 2654435761u + ++v->drawn * 0x9e3779b9u;
    h = (h ^ h >> 16) * 0x45d9f3bu, h = (h ^ h >> 16) * 0x45d9f3bu, h ^= h >> 16;
    return n ? h % n : 0;
}
#endif
