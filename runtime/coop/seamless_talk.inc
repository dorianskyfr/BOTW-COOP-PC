// Part of runtime/coop.c (included after zelda.inc, same translation unit).
// (BOTW Seamless Coop, 1.0 brief §18-32, TALKSYNC) The important conversations of the main story start together.
//
// The game starts every event through evt::Manager::callEvent. When our player speaks to someone (A) and that
// conversation would advance the main story now (seamless_talk_table.inc: event names, the flag each can set, what
// that needs), the call is refused before anything ran: no flag, no reward, no scene. The other players are asked on
// screen; when all said yes, are free and near, it starts in every game (each with its own copy of the person, own
// language). Shops, inns, small talk, a conversation already lived, and playing alone: untouched.
// The rules are coop_talk.h (tests/test_coop_talk.c). SAVAGEWIND_COOP_TALKSYNC=0: off; also off with the host's
// "Shared cutscenes" setting.
#include "../coop_say.h"
#include "../coop_talk.h"
#include "../coop_talk_menu.h"
#include "../coop_detour.h"
#define COOP_EV_SEAMLESS_TALK 206
#define TK_NEAR 12.0f                  // metres from the person to count as being there
#define TK_NEAR_AUTO 25.0f             // the same for a scene that starts by itself (it puts every player in place)
#define TK_LEFT 40.0f                  // metres from where a scene starts by itself: gone from there
#define TK_BTN_A (1ull << 0)
#define TK_BTN_DOWN (1ull << 15)
#define TK_PRESS_NS 2000000000ull      // a conversation asked by the player starts this soon after A
#define TK_HOLD_NS 800000000ull
#define TK_TAP_NS 450000000ull
#define TK_SHOW_NS 25000000000ull      // the banner of an invitation, then it stays pending in silence
#define TK_GO_NS 10000000000ull        // a start the game refuses is tried again this long
#define TK_STEP_NS 20000000000ull      // after a load, the story steps the save did not have yet are set again by then
#define TK_PASS_NS 15000000000ull      // after the start: the game's own call of it passes
static const TkRow tk_tab[] = {
#include "seamless_talk_table.inc"
};
#define TK_ROWS ((int)(sizeof tk_tab / sizeof *tk_tab))
_Static_assert(sizeof(TkWire) <= COOP_EVENT_DATA, "talk event fits");

static pthread_mutex_t tk_lock = PTHREAD_MUTEX_INITIALIZER;
static TkSession tks[TK_PLAYERS];  // by initiator
static GuestFn tk_call_orig;
static TkConv tkc;                 // the conversation lived together now
static void tk_choice_hooks(void);
static void pages_hook(void);  // (seamless_pages.inc)
static bool pg_apart(int who);
static struct {
    volatile bool pass;          // our own event_start is calling
    volatile uint64_t a_ns;      // A last seen pressed
    int caught;                  // (hook -> frame) row of the conversation refused + 1
    uint64_t caught_actor;
    bool again;                  // (hook -> frame) our player walked into the scene they already ask for
    char who[64];                // the person's actor name
    uint64_t actor;
    int go;                      // row + 1 to start here
    float go_pos[3];
    uint64_t go_ns, go_try;
    uint64_t quiet_until;        // an automatic scene postponed: not asked again before
    int auto_row;                // row + 1 of a scene everyone agreed to, not seen starting yet
    float auto_pos[3];
    uint64_t auto_ns, auto_free_ns, auto_try;
    int auto_tries;
    float away[TK_PLAYERS];      // (game thread -> banner) metres to each invitation, tk_away
    int pass_row;                // row + 1 the game may start itself until pass_until
    uint64_t pass_until;
    bool done[TK_ROWS];          // visits lived together since the game started
    uint64_t load_ns;            // last seen loading
    uint32_t lived[TK_ROWS];     // situation in which each conversation was last lived here (0: never)
    uint64_t show_until, hold_ns, tap_ns, say_until, beat_ns, pos_ns;
    bool held, down;
    uint32_t shown_id, shown_rev, tp_id;
    char say[128];
    volatile int answer;         // from the co-op menu or `coop talk yes|no`: 1 yes, 2 no
    uint32_t n;
} tk;

static bool talksync_on(void) {
    static int on = -1;
    return sw_on_c(TALKSYNC, &on);
}
// Started by walking in, not by speaking: the game asks again every frame while the player stays there.
// (Riju's thanks are named like a conversation, yet the map starts them.)
static bool tk_auto(int row) { return !strstr(tk_tab[row].entry, "Talk") || !strcmp(tk_tab[row].entry, "Finish_Npc_oasis003_Talk"); }
// Of these, the ones a person starts by coming to the player: once refused the game may not ask again, and the flag that
// says it was lived travels between the games. So the initiator starts it, the shared scenes (story.inc) bring it to the
// others, and a game where it has not come after a few seconds starts its own.
static bool tk_comes(int row) { return tk_auto(row) && !strncmp(tk_tab[row].flow, "Npc_King_", 9); }
static int tk_flag(const char *name, void *ctx) { (void)ctx; return gdt_get_bool(name); }
static const char *tk_person(int row) {  // (after "parler" / "talk to")
    static const char *const who[][3] = {
        {"Npc_King", "au vieil homme", "the old man"}, {"FindDungeon", "au vieil homme", "the old man"}, {"Demo401_0", "à Sidon", "Sidon"}, {"GotoZoraVillage", "à Sidon", "Sidon"}, {"Demo380_0", "à Impa", "Impa"},
        {"Demo344_", "au roi Dorefah", "King Dorephan"}, {"Npc_Kakariko001", "à Impa", "Impa"}, {"AncientDoctor", "à Pru'ha", "Purah"},
        {"Npc_Zora003", "au roi Dorefah", "King Dorephan"}, {"Npc_Zora004", "à Meryth", "Muzu"},
        {"Npc_ZoraB001", "à Sidon", "Sidon"}, {"Water_Relic", "au roi Dorefah", "King Dorephan"},  // (the quest: after its people)
        {"Npc_oasis003", "à Riju", "Riju"}, {"Npc_oasis025", "à Cherisah", NULL}, {"Npc_SmallOasis006", "à Benjamin", NULL},
        {"Npc_SmallOasis008", "à Vivian", NULL}, {"Npc_Goron006", "à Buldo", "Bludo"}, {"Npc_Goron020", "à Yunobo", "Yunobo"},
        {"Npc_Goron030", "à Forjann", NULL}, {"Npc_HighMountain004", "à Kaï", NULL}, {"Npc_HighMountain005", "à Dézelle", NULL},
        {"Npc_ValleyVillage010", "à Teba", "Teba"}, {"Musician", "à Asarim", "Kass"}, {"DekuTree", "à l'Arbre Mojo", "the Great Deku Tree"},
        {"NPC_artist_009", "au peintre", "the painter"}};
    for (size_t i = 0; i < sizeof who / sizeof *who; i++)
        if (strstr(tk_tab[row].flow, who[i][0]) || strstr(tk_tab[row].entry, who[i][0]))
            return say_fr() ? who[i][1] : who[i][2] ? who[i][2] : "this person";
    return !strcmp(tk_tab[row].flow, "RememberTag") ? SAY("de ce souvenir", "about this memory") : SAY("à ce personnage", "this person");
}
// (MEETSHARE) Whom we met counts in the situation: Purah after her assistant is another conversation for the same step. Before,
// it was not asked again: the one who spoke to her had her introduction alone (real game of 2027-01-01).
static const char *tk_now(int row, uint32_t *mark) {
    const char *why = tk_important(tk_tab, TK_ROWS, row, tk_flag, NULL, mark);
    if (meet_flag(sm_meets[0].flag)) *mark = sm_mark(*mark, tk_tab[row].flow, tk_flag, NULL);
    return why;
}
static void tk_name(int pid, char *out, size_t cap) {
    if (!coop_net_player_name(pid, out, cap) || !out[0]) snprintf(out, cap, SAY("Joueur %d", "Player %d"), pid + 1);
}
static void tk_say(uint64_t now, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tk.say, sizeof tk.say, fmt, ap);
    va_end(ap);
    tk.say_until = now + 6000000000ull;
    LOG("[coop] talk: \"%s\"\n", tk.say);
}
// ---- the game's call
// A request's metadata keeps two fixed strings {vtable, text, size, buffer}: the flow at +0x28, the entry at +0x80
// (seen 2026-12-23 on a person's conversation, an "approach" event and a cutscene).
static bool tk_names(uint64_t meta, char flow[64], char entry[64]) {
    return in_guest(meta) && text_at(LD64(meta + 0x30), flow, 64) && text_at(LD64(meta + 0x88), entry, 64);
}
static bool tk_playing(const char *flow, const char *entry) {
    char f[64] = "", e[64] = "";
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    if (!in_guest(ev)) return false;
    text_at(LD64(ev + 0x68), f, sizeof f), text_at(LD64(ev + 0xc0), e, sizeof e);
    return !strcmp(f, flow) && !strcmp(e, entry);
}
static bool tk_catch(uint64_t req) {
    char flow[64] = "", entry[64] = "";
    static int trace = -1;
    if (trace < 0) trace = sw_text(TALKTRACE) != NULL;
    uint64_t meta = in_guest(req) ? LD64(req + 0x38) : 0;
    if (!tk_names(meta, flow, entry)) {
        if (trace) {
            LOG("[coop] talk: event call with other names (request %llx, metadata %llx)\n", (unsigned long long)req, (unsigned long long)meta);
            for (uint32_t o = 0; in_guest(meta) && o < 0x100; o += 8) {
                char t[64];
                if (text_at(LD64(meta + o), t, sizeof t)) LOG("[coop] talk:   +0x%x -> \"%s\"\n", o, t);
            }
        }
        return false;
    }
    uint64_t now = plat_now_ns();
    if (input_buttons_now() & TK_BTN_A) tk.a_ns = now;
    int row = tk_find(tk_tab, TK_ROWS, flow, entry);
    static char last[64];  // (an automatic event refused comes back every frame: once is enough)
    if (trace && strcmp(last, entry)) {
        snprintf(last, sizeof last, "%s", entry);
        LOG("[coop] talk: event call %s / %s (row %d, A %.1f s ago)\n", flow, entry, row, (now - tk.a_ns) / 1e9);
    }
    if (row < 0 || !coop_net_on() || coop_net_shared_story() == 0) return false;
    if (!tk_auto(row) && now - tk.a_ns > TK_PRESS_NS) return false;
    if (!(coop_net_world_players(5.0) & ~(1u << (inv_me() & 7)))) return false;  // (nobody else is connected)
    // (Ruta's assault: a player who fell, or comes late, joins those who are fighting; they cannot come and answer)
    if (!strcmp(tk_tab[row].flag, "Water_Relic_Step2") && orbs_partner_fights()) return false;
    // (the one-hit challenge is each player's own: a partner far away held the sword on its altar for ever, 2026-12-27)
    if (onehit_altar(flow)) return false;
    uint32_t mark;
    const char *why = tk_now(row, &mark);
    // (a visit: its flag is set as it begins, so a game cut in the middle had it noted as lived and everyone's next one
    //  started without asking, seen 2026-12-24. The game asks for it only while it is still to come: that decides.)
    if (tk_comes(row)) why = tk_tab[row].flag;
    else if (!why || tk.lived[row] == mark) return false;
    // (the game goes on asking for a visit while it plays: past the grace below, that was a second invitation in the middle
    //  of the conversation, seen 2026-12-24. The game refuses it by itself.)
    if (tk_auto(row) && tk_playing(flow, entry)) return false;
    if (tk.pass_row == row + 1 && now < tk.pass_until) {  // (everyone was ready, our player speaks to them again)
        tk.lived[row] = mark;
        return false;
    }
    // (seen 2026-12-25: our player died just after a visit; the save, older than it, asked for it again a moment before
    //  the journal set that step again, and that vote followed both players across the plateau)
    if (tk_comes(row) && tk.done[row] && now - tk.load_ns < TK_STEP_NS) return true;
    pthread_mutex_lock(&tk_lock);
    if (tk_auto(row)) {
        // (refused a moment ago: held in silence, asked again later; at once when our player asks for it, Impa's door)
        bool asked = now < tk.quiet_until && now - tk.a_ns > 1000000000ull;
        // (the same step has several ways in, Sidon's welcome three: one invitation for all of them)
        for (int p = 0; p < TK_PLAYERS; p++)
            asked |= tks[p].used && (tks[p].talk == row || (tk_auto(tks[p].talk) && !strcmp(tk_tab[tks[p].talk].flag, tk_tab[row].flag)));
        asked |= tk.auto_row && tk.auto_row != row + 1 && !strcmp(tk_tab[tk.auto_row - 1].flag, tk_tab[row].flag);
        // (the first player came back to it, or in by another way: it waits here now)
        const TkSession *mine = &tks[inv_me() & 7];
        if (mine->used && tk_auto(mine->talk) && !strcmp(tk_tab[mine->talk].flag, tk_tab[row].flag)) tk.again = true;
        if (asked) {
            pthread_mutex_unlock(&tk_lock);
            return true;
        }
    }
    bool fresh = tk.caught != row + 1;
    tk.caught = row + 1, tk.caught_actor = LD64(req + 0x48);
    pthread_mutex_unlock(&tk_lock);
    if (fresh) LOG("[coop] talk: %s / %s would set %s: held until everyone is ready\n", flow, entry, why);
    return true;
}
static void tk_call_hook(Cpu *c) {
    if (!tk.pass && tk_catch(c->x[1])) {
        c->x[0] = 0;  // (as the game's own refusal when an event already runs)
        return;
    }
    tk_call_orig(c);
}
static void talk_hooks_init(void) {
    if (!talksync_on()) return;
    // (the game calls it directly: hle_override would never be asked)
    if (!tk_call_orig) tk_call_orig = (GuestFn)coop_detour((void *)dispatch_lookup(A_EVT_CALL), (void *)tk_call_hook);
    LOG("[coop] talk: %d rows, hook %s\n", TK_ROWS, tk_call_orig ? "on" : "not possible with this game code: off");
    tk_choice_hooks();
    pages_hook();
}
// ---- messages
static uint32_t tk_table(void) {
    static uint32_t m;
    if (!m) m = tk_table_mark(tk_tab, TK_ROWS);
    return m;
}
static void tk_send(uint8_t op, const TkSession *s, int me) {
    TkWire w = {.ver = TK_VER, .op = op, .initiator = (uint8_t)s->initiator, .busy = s->busy[me], .id = s->id,
                .rev = s->rev, .table = tk_table(), .area = s->area, .members = s->members, .talk = s->talk};
    memcpy(w.pos, s->pos, sizeof w.pos);
    if (op == TK_OP_ANSWER) w.state = s->state[me];
    else for (int p = 0; p < TK_PLAYERS; p++) w.state |= (uint8_t)((s->state[p] == TK_READY) << p);
    coop_net_send_event(COOP_EV_SEAMLESS_TALK, &w, sizeof w);
}
static void talk_ev(const uint8_t *data, int len, int origin) {
    TkWire w;
    if (!talksync_on() || len != (int)sizeof w || origin < 0 || origin >= TK_PLAYERS) return;
    memcpy(&w, data, sizeof w);
    if (w.ver != TK_VER || w.table != tk_table() || w.initiator >= TK_PLAYERS || w.talk >= TK_ROWS ||
        !isfinite(w.pos[0]) || !isfinite(w.pos[1]) || !isfinite(w.pos[2])) {
        LOG("[coop] talk: packet from player %d refused (version or content)\n", origin);
        return;
    }
    uint64_t now = plat_now_ns();
    int me = inv_me();
    if (w.op == TK_OP_PICK || w.op == TK_OP_END) {  // (the conversation runs: w.area the question, w.rev its turn, w.state the answer)
        pthread_mutex_lock(&tk_lock);
        if (tkc.initiator == w.initiator && origin != me && tkc.on && tkc.id == w.id) {  // (an answer may be another player's: tk_take)
            if (w.op == TK_OP_END) tkc.over |= origin == tkc.initiator;
            else if (tk_conv_learn(&tkc, w.id, w.area, (int)w.rev, w.state))
                LOG("[coop] talk: player %d answers %d to question %08x (turn %u)\n", origin, w.state, w.area, w.rev);
        }
        pthread_mutex_unlock(&tk_lock);
        return;
    }
    TkSession *s = &tks[w.initiator];
    char who[COOP_NAME_LEN] = "";
    tk_name(origin, who, sizeof who);
    pthread_mutex_lock(&tk_lock);
    TkSession *mine = &tks[me & 7];
    if (w.op == TK_OP_ASK && mine->used && origin != me && tk_same(&tk_tab[mine->talk], &tk_tab[w.talk])) {
        // both spoke to the same person at once: one invitation, the lower player number's; the other's is a yes to it
        if (origin > me) {
            pthread_mutex_unlock(&tk_lock);
            return;
        }
        mine->used = false;
        tk_heard(s, origin, &w, me, now);
        // (a visit asked by both games by themselves is nobody's yes: two such calls in the same instant started one
        //  with no answer given, seen 2026-12-24)
        if (s->used) s->state[me] = tk_auto(w.talk) ? mine->state[me & 7] : TK_READY;
        LOG("[coop] talk: %s asks for the same one: joined\n", who);
    } else if (w.op == TK_OP_ASK) {
        if (tk_heard(s, origin, &w, me, now))
            LOG("[coop] talk: %s asks for %s / %s (id %u rev %u)\n", who, tk_tab[w.talk].flow, tk_tab[w.talk].entry, w.id, w.rev);
    } else if (w.op == TK_OP_ANSWER && w.initiator == me) {
        int was = s->state[origin], wb = s->busy[origin];
        if (tk_answer(s, origin, &w, now) && (was != w.state || wb != w.busy)) {
            LOG("[coop] talk: %s answers %d, busy %d\n", who, w.state, w.busy);
            if (w.state == TK_LATER) {
                tk_say(now, SAY("%s préfère plus tard. Rien n'a commencé : redemandez quand vous voulez.", "%s would rather do it later. Nothing has started: ask again when you like."), who);
                tk.quiet_until = now + 60000000000ull;
                tk_send(TK_OP_CANCEL, s, me);
                s->used = false;
            } else if (was != w.state) {
                tk.show_until = now + TK_SHOW_NS;
            }
        }
    } else if (w.op == TK_OP_GO && tk_go(s, origin, &w, me)) {
        tk.go = s->talk + 1, tk.go_ns = now, memcpy(tk.go_pos, s->pos, sizeof tk.go_pos);
        tk_conv_open(&tkc, origin, s->id, s->talk, now);
        s->used = false;
        if (mine->used && tk_same(&tk_tab[mine->talk], &tk_tab[w.talk])) mine->used = false;
    } else if (w.op == TK_OP_CANCEL && (origin == w.initiator || origin == 0) && s->used && s->id == w.id) {
        bool said = s->state[me] == TK_LATER;
        s->used = false;
        if (!said) tk_say(now, SAY("%s a annulé le dialogue important. Rien n'a commencé.", "%s cancelled the important conversation. Nothing has started."), who);
    }
    pthread_mutex_unlock(&tk_lock);
}
// ---- the answers (2026-12-24, from the game's code: every "GeneralChoice" of a conversation reads the message window's
// +0x604; the window writes it when an answer is confirmed, 0x70013f5c7c: x0 the window, whose +0x368 is 3 while the
// answers are shown, x1 the button, its place at +0x44). The initiator's answer is sent; elsewhere the confirmation
// waits for it, then gives that same answer. Nobody's reading is hurried: each player still presses A (once: the
// buttons are dead after a press, so the wait ends by itself when the answer comes).
#define A_MSG_CONFIRM 0x70013f5c7cull
#define MSG_STATE 0x368
#define MSG_ANSWER 0x604
#define MSG_TEXT_A 0x3d0
#define MSG_TEXT_B 0x4e8
static const struct { uint64_t fn; uint32_t n; } tk_draws[] = {
    {0x7000b59a3cull, 2}, {0x7000b59b84ull, 3}, {0x7000b59cdcull, 4}, {0x7000b59e24ull, 8}};  // RandomChoice2/3/4/8
static GuestFn tk_confirm_orig, tk_draw_orig[4];
static uint32_t tk_wait_key;      // the question our player tried to answer first (0: none)
static uint64_t tk_wait_win, tk_wait_btn;  // its window and button
static uint64_t tk_wait_say;
static uint64_t tk_wait_since, tk_wait_hold;  // since when our player waits for that answer; Down held since
static bool tk_part;             // their conversation went another way: our player answers for our game only
static bool tk_take;              // our player chooses for everyone: the initiator says nothing (tk_conv_silent)
static uint32_t tk_text_mark(uint64_t p, char *out, size_t cap) {
    out[0] = 0;
    if (!in_guest(p) || !text_at(p, out, cap)) return 0;
    uint32_t h = 2166136261u;
    for (const char *q = out; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    return h;
}
static uint32_t tk_question(uint64_t w) {
    char a[96], b[96];
    uint32_t x = tk_text_mark(LD64(w + MSG_TEXT_A), a, sizeof a), y = tk_text_mark(LD64(w + MSG_TEXT_B), b, sizeof b);
    LOG("[coop] talk: question \"%s\" \"%s\"\n", a, b);
    return (x * 31u ^ y) | 1u;
}
static void tk_send_conv(uint8_t op, uint32_t key, int nth, int value) {
    TkWire w = {.ver = TK_VER, .op = op, .initiator = (uint8_t)tkc.initiator, .state = (uint8_t)value, .id = tkc.id,
                .rev = (uint32_t)nth, .table = tk_table(), .area = key, .talk = (uint16_t)tkc.talk};
    coop_net_send_event(COOP_EV_SEAMLESS_TALK, &w, sizeof w);
}
static void tk_confirm_hook(Cpu *c) {
    uint64_t w = c->x[0], btn = c->x[1];
    if (!tkc.on || !in_guest(w) || LD32(w + MSG_STATE) != 3) { tk_confirm_orig(c); return; }
    uint32_t key = tk_question(w);
    int me = inv_me() & 7, value = -1;
    pthread_mutex_lock(&tk_lock);
    bool take = tk_take;
    tk_take = false;
    value = tk_conv_value(&tkc, key);  // (the initiator too: somebody may have chosen for them)
    bool passed = tkc.initiator != me && !tkc.over && !take && tk_part && value < 0;
    tk_part = false, tkc.parted |= passed;
    bool wait = tkc.initiator != me && value < 0 && !tkc.over && !take && !passed;
    if (wait) tk_wait_key = key, tk_wait_say = 0, tk_wait_win = w, tk_wait_btn = btn, tk_wait_since = plat_now_ns(), tk_wait_hold = 0;
    pthread_mutex_unlock(&tk_lock);
    if (wait) return;  // (the answers stay on screen)
    tk_confirm_orig(c);
    if (value >= 0) ST32(w + MSG_ANSWER, (uint32_t)value);
    pthread_mutex_lock(&tk_lock);
    int nth = tk_conv_nth(&tkc, key), got = (int)LD32(w + MSG_ANSWER);
    tk_conv_done(&tkc, key);
    tk_wait_key = 0;
    if (tkc.initiator == me || (take && value < 0)) tk_send_conv(TK_OP_PICK, key, nth, got);
    pthread_mutex_unlock(&tk_lock);
    LOG("[coop] talk: answer %d to question %08x (turn %d, %s)\n", got, key, nth,
        value >= 0 ? "already chosen" : tkc.initiator == me ? "ours, told the others" : take ? "ours, the initiator said nothing" : passed ? "ours, theirs went another way" : "ours, the initiator is done");
}
static void tk_draw(Cpu *c, int i) {
    if (!tkc.on) { tk_draw_orig[i](c); return; }
    pthread_mutex_lock(&tk_lock);
    c->x[0] = tk_conv_draw(&tkc, tk_draws[i].n);
    pthread_mutex_unlock(&tk_lock);
    LOG("[coop] talk: random line %d of %u\n", (int)c->x[0], tk_draws[i].n);
}
static void tk_draw2(Cpu *c) { tk_draw(c, 0); }
static void tk_draw3(Cpu *c) { tk_draw(c, 1); }
static void tk_draw4(Cpu *c) { tk_draw(c, 2); }
static void tk_draw8(Cpu *c) { tk_draw(c, 3); }
static void tk_choice_hooks(void) {
    static const GuestFn hook[4] = {tk_draw2, tk_draw3, tk_draw4, tk_draw8};
    static int on = -1;
    if (tk_confirm_orig || !sw_on_c(TALKPICK, &on)) return;
    // (all five are only called through the game's tables of methods)
    tk_confirm_orig = (GuestFn)dispatch_lookup(A_MSG_CONFIRM);
    hle_override(A_MSG_CONFIRM, tk_confirm_hook, "coop shared conversation answer");
    for (int i = 0; i < 4; i++) {
        tk_draw_orig[i] = (GuestFn)dispatch_lookup(tk_draws[i].fn);
        hle_override(tk_draws[i].fn, hook[i], "coop shared conversation random line");
    }
}
// The conversation lived together: over once no event runs any more.
static void tk_conv_frame(Cpu *c, uint64_t now, bool event, uint32_t others) {
    if (!tkc.on) return;
    int me = inv_me() & 7;
    if (tkc.initiator != me && !(others >> tkc.initiator & 1)) tkc.over = true;
    if (event) tkc.seen = true, tkc.idle_ns = 0;
    else if (!tkc.idle_ns) tkc.idle_ns = now;
    if (!event && now - tkc.idle_ns > (tkc.seen ? 2000000000ull : 60000000000ull)) {
        LOG("[coop] talk: the shared conversation is over (%d answers)\n", tkc.asked);
        if (tkc.initiator == me) tk_send_conv(TK_OP_END, 0, 0, 0);
        if (tkc.seen && tkc.talk >= 0 && tkc.talk < TK_ROWS && tk_comes(tkc.talk)) tk.done[tkc.talk] = true;
        uint32_t mark;  // (whom we met in it counts as lived with it)
        if (tkc.seen && tkc.talk >= 0 && tkc.talk < TK_ROWS && tk.lived[tkc.talk]) tk_now(tkc.talk, &mark), tk.lived[tkc.talk] = mark;
        tkc.on = false, tk_wait_key = 0;
        return;
    }
    if (!tk_wait_key) return;
    bool silent = tk_conv_silent(tk_wait_since, now);
    if (!silent || !(input_buttons_now() & TK_BTN_DOWN)) tk_wait_hold = 0;
    else if (!tk_wait_hold) tk_wait_hold = now;
    else if (now - tk_wait_hold >= TK_HOLD_NS) tk_take = true;
    if (now > tk_wait_since && tk_conv_part(&tkc, tk_wait_key, pg_apart(tkc.initiator), now - tk_wait_since)) tk_part = true;
    if (tk_conv_value(&tkc, tk_wait_key) >= 0 || tkc.over || tk_take || tk_part) {
        // our player pressed A before the answer was known: their press counts now
        uint64_t w = tk_wait_win, b = tk_wait_btn;
        tk_wait_key = 0;
        tk.say_until = 0;
        if (!event || !in_guest(w) || !in_guest(b) || LD32(w + MSG_STATE) != 3) { tk_take = tk_part = false; return; }
        Cpu saved = *c;
        c->x[0] = w, c->x[1] = b;
        tk_confirm_hook(c);
        *c = saved;
        return;
    }
    if (now >= tk_wait_say) {
        char who[COOP_NAME_LEN] = "";
        tk_name(tkc.initiator, who, sizeof who);
        if (silent) tk_say(now, SAY("%.16s ne répond pas. Bas (maintenir) : votre réponse compte pour tous.", "%.16s does not answer. Down (hold): your answer counts for everyone."), who);
        else tk_say(now, SAY("%.16s choisit la réponse pour tous.", "%.16s chooses the answer for everyone."), who);
        tk_wait_say = now + 5000000000ull;
    }
}
#include "seamless_pages.inc"
// ---- each frame (game thread)
static float tk_dist(const TkSession *s) {
    char an[96];
    if (local_area(an, sizeof an) != s->area) return 1e9f;
    return dist3((const float *)(uintptr_t)(player_info_ptr() + 0x88), s->pos);
}
// (game thread) The same, near the initiator counting as near for a scene that starts by itself. (Seen 2026-12-25: the first
// one went on 33 m, both stood side by side and were told to go to the place.)
static float tk_to_go(const TkSession *s) {
    float place = tk_dist(s), init = 1e9f;
    int p = s->initiator & 7;
    bool mine = p == (inv_me() & 7);
    if (tk_auto(s->talk) && !mine && place < 1e8f) {
        CoopState rs;
        double age = 99;
        coop_net_view(p);
        bool ok = coop_net_get_remote(&rs, &age);
        coop_net_view(-1);
        if (ok && age < 3.0 && (rs.flags & COOP_FLAG_IN_WORLD) && rs.area == s->area)
            init = dist3((const float *)(uintptr_t)(player_info_ptr() + 0x88), rs.pos);
    }
    return tk_away(tk_auto(s->talk), mine, s->busy[p] == TK_FAR, place, init, TK_LEFT);
}
// An enemy near our player really fights. (Two Stal bodies still buried 8 m from a shrine's door, neither seen nor to be
// beaten, held the old man's visit for good when any enemy close by counted.) Kept 3 s: between two blows it only stands.
static bool tk_fight_near(Cpu *c, uint64_t now) {
    static uint64_t seen_ns;
    const float *me = (const float *)(uintptr_t)(player_info_ptr() + 0x88);
    for (int i = 0; i < enemy_count; i++) {
        if (!enemies[i].actor || !enemy_alive(&enemies[i])) continue;
        const float *m = (const float *)(uintptr_t)(enemies[i].actor + ACTOR_MTX);
        if (dist3(me, (float[3]){m[3], m[7], m[11]}) >= 20.0f) continue;
        char as[64] = "";
        player_as_name(c, enemies[i].actor, as, sizeof as);
        if (battle_as(as)) seen_ns = now;
    }
    return seen_ns && now - seen_ns < 3000000000ull;
}
static int tk_busy(Cpu *c, const TkSession *s, uint64_t ev, uint64_t now) {
    if (!local_in_world() || framepace_loading_ui()) return TK_LOADING;
    if (downed_active()) return TK_DOWN;
    if (local_paused()) return TK_MENU;
    if (in_guest(ev) || framepace_in_event()) return TK_SCENE;
    if (tk.away[s->initiator & 7] > (tk_auto(s->talk) ? TK_NEAR_AUTO : TK_NEAR)) return TK_FAR;
    const char *why = zc_busy(ev);
    if (why && strcmp(why, "enemies close")) return TK_FIGHT;
    return tk_fight_near(c, now) ? TK_ENEMY : TK_FREE;
}
typedef struct { const char *want; const float *near; float best; uint64_t actor; } TkFind;
static const char *tk_find_name;
static bool tk_want(const char *name) { return !strcmp(name, tk_find_name); }
static void tk_seen(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)c, (void)name;
    TkFind *f = ctx;
    float p[3], d = actor_dist(a, f->near, p);
    if (d < f->best) f->best = d, f->actor = a;
}
static uint64_t tk_find_actor(Cpu *c, const char *name, const float near[3], float within) {
    TkFind f = {name, near, within, 0};
    tk_find_name = name;
    walk_actors(c, tk_want, tk_seen, &f);
    return f.actor;
}
// The actor who speaks in a conversation: named in the entry (Ready_Npc_Zora003_Talk) or by the flow itself.
static void tk_actor_name(int row, char out[64]) {
    const char *e = strstr(tk_tab[row].entry, "Npc_");
    if (!e) e = strstr(tk_tab[row].entry, "NPC_");
    if (!e || !strncmp(tk_tab[row].flow, "Npc_", 4) || !strncmp(tk_tab[row].flow, "NPC_", 4)) { snprintf(out, 64, "%s", tk_tab[row].flow); return; }
    snprintf(out, 64, "%s", e);
    char *cut = strstr(out, "_Talk");
    if (cut) *cut = 0;
    if ((cut = strstr(out, "_IsPlayed"))) *cut = 0;
}
// Starts it here; false: not possible yet (the person ends a greeting, a scene closes), to try again.
static bool tk_start_here(Cpu *c, int row, const float pos[3], uint64_t now, bool last) {
    uint32_t mark;
    const char *why = tk_now(row, &mark);
    const char *flow = tk_tab[row].flow, *entry = tk_tab[row].entry;
    if (!why && !tk_comes(row)) {
        tk_say(now, SAY("Vous avez déjà vécu ce dialogue : il se joue chez votre partenaire.", "You already lived this conversation: it plays in your partner's game."));
        return true;
    }
    if (tk_auto(row) && !tk_comes(row)) {  // (the game starts it itself for each player who is there; the shared scenes bring the others)
        tk.pass_row = row + 1, tk.pass_until = now + 300000000000ull;  // (a player a few steps below still has to climb in)
        tk.auto_row = row + 1, tk.auto_ns = now, tk.auto_free_ns = tk.auto_try = 0, tk.auto_tries = 0;
        memcpy(tk.auto_pos, pos, sizeof tk.auto_pos);
        LOG("[coop] talk: %s / %s: everyone is ready, the game may start it\n", flow, entry);
        return true;
    }
    char name[64];
    tk_actor_name(row, name);
    uint64_t a = tk_find_actor(c, name, pos, tk_comes(row) ? 60.0f : TK_NEAR);
    bool ok = false;
    if (a) {
        tk.pass = true;
        ok = event_start(c, a, flow, entry);
        tk.pass = false;
    }
    if (!ok && !last) return false;
    LOG("[coop] talk: start %s / %s with %s %llx: %s (%.1f s after everyone was ready)\n", flow, entry, name,
        (unsigned long long)a, ok ? "started" : a ? "refused by the game" : "nobody here", (now - tk.go_ns) / 1e9);
    tk.pass_row = row + 1, tk.pass_until = now + TK_PASS_NS;
    if (ok) tk.lived[row] = mark;
    else tk_say(now, SAY("Tout le monde est prêt : parlez %s (A).", "Everyone is ready: talk to %s (A)."), tk_person(row));
    return true;
}
// The game asks for such a scene as the player walks into its place, some only then: held once, it never came back for a
// player who had stayed inside (Sidon, 2026-12-25). Everyone agreed: not seen starting a moment later, it is started here
// as the game does, by the scene's own marker, in each game (the initiator's a moment before).
// (Riju's audience, 2026-12-25: its cutscene came to the other game by itself just before that game's own conversation:
// that player saw the cutscene alone, none of the words after it.)
static bool talk_scene_due(const char *flow, uint64_t now) {
    return tk.auto_row && now - tk.auto_ns < 6000000000ull && strcmp(tk_tab[tk.auto_row - 1].flow, flow) != 0;
}
static void tk_auto_frame(Cpu *c, uint64_t ev, uint64_t now) {
    if (!tk.auto_row) return;
    int row = tk.auto_row - 1;
    uint32_t mark;
    const char *flow = tk_tab[row].flow, *entry = tk_tab[row].entry;
    if (tk_playing(flow, entry) || !tk_now(row, &mark) || now - tk.auto_ns > 60000000000ull) {
        tk.auto_row = 0;
        return;
    }
    if (in_guest(ev) || framepace_in_event() || !local_in_world() || local_paused()) { tk.auto_free_ns = 0; return; }
    if (!tk.auto_free_ns) tk.auto_free_ns = now;
    if (now - tk.auto_free_ns < (tkc.initiator == (inv_me() & 7) ? 1500000000ull : 2500000000ull) || now - tk.auto_try < 1000000000ull) return;
    const float *me = (const float *)(uintptr_t)(player_info_ptr() + 0x88);
    if (dist3(me, tk.auto_pos) > TK_LEFT + TK_NEAR) return;  // (gone from there: the game asks when they walk in again)
    tk.auto_try = now;
    uint64_t tag = tk.auto_tries++ & 1 ? 0 : tk_find_actor(c, "EventTag", tk.auto_pos, 60.0f);
    tk.pass = true;
    bool ok = event_start(c, tag ? tag : LD64(player_info_ptr() + 0x60), flow, entry);
    tk.pass = false;
    LOG("[coop] talk: %s / %s did not come by itself, started with %s: %s\n", flow, entry, tag ? "its marker" : "our player",
        ok ? "yes" : "refused by the game");
    if (ok) tk.lived[row] = mark, tk.auto_row = 0;
}
static uint32_t tk_new_id(uint64_t now, int me) { return (uint32_t)(now / 1000000ull) << 6 | (tk.n++ & 7) << 3 | (uint32_t)me; }
static bool tk_left(const TkSession *s) { return tk_auto(s->talk) && s->busy[s->initiator & 7] == TK_FAR && tk_dist(s) > TK_LEFT; }
static void talk_frame(Cpu *c) {
    if (!talksync_on()) return;
    uint64_t now = plat_now_ns(), btn = input_buttons_now();
    if (btn & TK_BTN_A) tk.a_ns = now;
    if (!local_in_world()) tk.load_ns = now;
    if (!coop_net_on() || !player_info_ptr()) { memset(tks, 0, sizeof tks); tk.caught = tk.go = tk.auto_row = 0; return; }
    int me = inv_me() & 7;
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    uint32_t others = coop_net_world_players(5.0) & ~(1u << me);
    int start = 0;
    float start_pos[3] = {0};
    tk_conv_frame(c, now, in_guest(ev), others);
    pages_frame(c, now, ev);
    tk_auto_frame(c, ev, now);
    pthread_mutex_lock(&tk_lock);
    // our player spoke to someone important
    if (tk.caught) {
        int row = tk.caught - 1, found = -1;
        uint64_t actor = tk.caught_actor;
        tk.caught = 0;
        for (int p = 0; p < TK_PLAYERS; p++)  // (somebody already asks for the same one: speaking to them is a yes)
            if (tks[p].used && tk_same(&tk_tab[tks[p].talk], &tk_tab[row])) found = p;
        if (found >= 0) {
            if (!tk_auto(row)) tks[found].state[me] = TK_READY;
            // (two games, 2026-12-27: the partner had let the banner pass, and speaking to Riju again showed them nothing)
            if (found == me && !tk_auto(row) && tk_ask_again(&tks[me], tk_new_id(now, me), TK_SHOW_NS, now))
                LOG("[coop] talk: asked again (id %u)\n", tks[me].id);
            tk.beat_ns = 0;
        } else {
            float pos[3];
            char an[96];
            if (tks[me].used) tk_send(TK_OP_CANCEL, &tks[me], me);
            // (an automatic scene has no person to stand by: the place is where our player walked in)
            if (!tk_auto(row) && in_guest(actor)) actor_dist(actor, (float[3]){0}, pos);
            else memcpy(pos, (const void *)(uintptr_t)(player_info_ptr() + 0x88), sizeof pos);
            tk_open(&tks[me], me, tk_new_id(now, me), row, local_area(an, sizeof an), pos, others, now);
            if (tk_auto(row)) tks[me].state[me] = TK_ASKED;  // (the game asked, not our player: they answer as the others do)
            tk.beat_ns = 0;
        }
        tk.show_until = now + TK_SHOW_NS;
    }
    if (tk.again) {
        tk.again = false;
        TkSession *s = &tks[me];
        char an[96];
        if (s->used && tk_dist(s) > TK_NEAR) {
            memcpy(s->pos, (const void *)(uintptr_t)(player_info_ptr() + 0x88), sizeof s->pos);
            s->area = local_area(an, sizeof an);
            tk.beat_ns = 0, tk.show_until = now + TK_SHOW_NS;
        }
    }
    // each invitation: who is there, who is free
    bool beat = now - tk.beat_ns >= TK_BEAT_NS;
    if (beat) tk.beat_ns = now;
    for (int p = 0; p < TK_PLAYERS; p++) {
        TkSession *s = &tks[p];
        if (!s->used) continue;
        tk.away[p] = tk_to_go(s);
        int busy = tk_busy(c, s, ev, now);
        bool changed = busy != s->busy[me];
        s->busy[me] = (uint8_t)busy;
        if (p != me) {
            if (tk_lost(s, now)) {
                LOG("[coop] talk: no more news from player %d: invitation over\n", p);
                s->used = false, s->silent = true;
                continue;
            }
            if (beat || changed) tk_send(TK_OP_ANSWER, s, me);
            continue;
        }
        if (tk_members(s, others)) {
            if (tk_alone(s)) {
                s->used = false;
                tk_say(now, SAY("Votre partenaire est parti : reparlez-lui pour continuer sans attendre.", "Your partner left: speak again to go on without waiting."));
                continue;
            }
            tk_say(now, SAY("Un joueur est parti : maintenez Bas pour continuer avec les autres.", "A player left: hold Down to go on with the others."));
        }
        if (tk_may_start(s, me, now)) {
            tk_send(TK_OP_GO, s, me);
            tk.go = s->talk + 1, tk.go_ns = now, memcpy(tk.go_pos, s->pos, sizeof tk.go_pos);
            tk_conv_open(&tkc, me, s->id, s->talk, now);
            s->used = false;
            continue;
        }
        if (beat) tk_send(TK_OP_ASK, s, me);
    }
    bool brought = false;
    if (tk.go && tk_comes(tk.go - 1) && tkc.initiator != me) {
        if (tk.pass_row != tk.go) tk.pass_row = tk.go, tk.pass_until = now + 60000000000ull;
        if (in_guest(ev)) {
            LOG("[coop] talk: %s / %s came with the initiator's\n", tk_tab[tk.go - 1].flow, tk_tab[tk.go - 1].entry);
            tk.go = 0;
        } else {
            brought = now - tk.go_ns < 4000000000ull;
        }
    }
    if (tk.go && !brought && now - tk.go_try >= 250000000ull && (!in_guest(ev) || now - tk.go_ns > TK_GO_NS))
        start = tk.go, memcpy(start_pos, tk.go_pos, sizeof start_pos), tk.go_try = now;
    // the invitation on the banner: theirs without an answer first, then the one we said yes to, then ours
    // (a scene that starts where a player walks in is not shown while that player is away from there: "here" is not here)
    TkSession *s = NULL;
    for (int p = 0; p < TK_PLAYERS; p++)
        if (tks[p].used && p != me && tks[p].state[me] != TK_LATER && !tk_left(&tks[p]) &&
            (!s || tks[p].state[me] == TK_ASKED)) s = &tks[p];
    if (!s && tks[me].used && !tk_left(&tks[me])) s = &tks[me];
    if (s && (tk.shown_id != s->id || tk.shown_rev != s->rev))
        tk.shown_id = s->id, tk.shown_rev = s->rev, tk.show_until = now + TK_SHOW_NS;
    // (a loading, a menu or a scene hides the banner: its time only runs for a player who can read it)
    if (s && now < tk.show_until && (s->busy[me] == TK_LOADING || s->busy[me] == TK_MENU || s->busy[me] == TK_SCENE))
        tk.show_until = now + TK_SHOW_NS;
    // D-Pad Down held: yes (then, when far: go there; at the initiator: yes again); twice quickly: no
    bool down = (btn & TK_BTN_DOWN) != 0, held = false, twice = false;
    if (s && local_in_world() && !local_paused() && !rest_vote_open()) {
        if (down && !tk.down) {
            twice = tk.tap_ns && now - tk.tap_ns < TK_TAP_NS;
            tk.hold_ns = now, tk.held = false, tk.tap_ns = twice ? 0 : now;
        } else if (down && !tk.held && tk.hold_ns && now - tk.hold_ns >= TK_HOLD_NS) {
            tk.held = held = true, tk.tap_ns = 0;
        }
        if (!down) tk.hold_ns = 0;
    } else {
        tk.hold_ns = 0;
    }
    tk.down = down;
    int answer = tk.answer;
    if (answer) held = answer == 1, twice = answer == 2, tk.answer = 0;
    int tp = -1;
    if (s && held && !answer && now >= tk.show_until) {
        tk.show_until = now + TK_SHOW_NS;  // (hidden: shown again first, so nobody agrees to what they do not see)
    } else if (s && held) {
        if (s->state[me] != TK_READY) s->state[me] = TK_READY;
        else if (s->busy[me] == TK_FAR && s->initiator != me) tp = s->initiator;
        tk.show_until = now + TK_SHOW_NS, tk.beat_ns = 0;
    } else if (s && twice) {
        if (s->initiator == me) {
            tk_send(TK_OP_CANCEL, s, me);
            s->used = false;
            tk_say(now, SAY("Dialogue important annulé. Rien n'a commencé.", "Important conversation cancelled. Nothing has started."));
            tk.quiet_until = now + 60000000000ull;
        } else {
            s->state[me] = TK_LATER;
            tk_send(TK_OP_ANSWER, s, me);
            tk_say(now, SAY("Plus tard : rien n'a commencé, votre partenaire est prévenu.", "Later: nothing has started, your partner has been told."));
            tk.quiet_until = now + 60000000000ull;
        }
    }
    pthread_mutex_unlock(&tk_lock);
    if (tp >= 0 && !coop_tpbuddy_request(tp)) tk_say(now, SAY("Téléportation impossible pour l'instant : rejoignez-le à pied.", "Teleport not possible right now: join on foot."));
    if (start && tk_start_here(c, start - 1, start_pos, now, now - tk.go_ns > TK_GO_NS)) tk.go = 0;
}
// ---- the banner (rest.inc rest_hud_publish: after a rest vote, before the fights' invitations)
static bool talk_hud_fill(CoopRestHud *h, uint64_t now) {
    if (!talksync_on()) return false;
    if (now < tk.say_until) {
        h->kind = 3;
        snprintf(h->text, sizeof h->text, "%s", tk.say);
        return true;
    }
    if (now >= tk.show_until) return false;
    static const char *const why_fr[TK_BUSY_COUNT] = {"prêt", "trop loin", "dans un menu", "dans une scène", "en chargement",
                                                      "occupé ou en combat", "à terre", "attaqué par des ennemis"};
    static const char *const why_en[TK_BUSY_COUNT] = {"ready", "too far", "in a menu", "in a scene", "loading",
                                                      "busy or fighting", "down", "attacked by enemies"};
    const char *const *why = say_fr() ? why_fr : why_en;
    int me = inv_me() & 7, of = 0, n, wait = -1;
    pthread_mutex_lock(&tk_lock);
    TkSession s = {0};
    for (int p = 0; p < TK_PLAYERS; p++)
        if (tks[p].used && tks[p].id == tk.shown_id) s = tks[p];
    pthread_mutex_unlock(&tk_lock);
    if (!s.used || tk_left(&s)) return false;
    n = tk_ready_count(&s, &of);
    char who[COOP_NAME_LEN] = "";
    const char *person = tk_person(s.talk);
    h->secs = (int)((tk.show_until - now) / 1000000000ull) + 1;
    if (tk.hold_ns && now > tk.hold_ns) {
        float f = (float)(now - tk.hold_ns) / (float)TK_HOLD_NS;
        h->hold_frac = f > 1.0f ? 1.0f : f;
    }
    if (s.state[me] != TK_READY) {
        h->kind = 1;
        tk_name(s.initiator, who, sizeof who);
        float d = tk.away[s.initiator & 7];
        if (tk_auto(s.talk) && s.initiator != me && s.busy[me] == TK_FAR && d < 1e8f)  // (not "here" for a player who is elsewhere)
            snprintf(h->text, sizeof h->text, SAY("Un dialogue important attend %.16s (%d m). Prêts : %d/%d. Bas (maintenir) : rejoindre, Bas x2 : plus tard", "An important conversation awaits %.16s (%d m). Ready: %d/%d. Down (hold): join, Down x2: later"), who, (int)d, n, of);
        else if (tk_auto(s.talk))
            snprintf(h->text, sizeof h->text, SAY("Un dialogue important vous attend ici. Prêts : %d/%d. Bas (maintenir) : commencer, Bas x2 : plus tard", "An important conversation awaits here. Ready: %d/%d. Down (hold): start, Down x2: later"), n, of);
        else if (s.initiator == me)
            snprintf(h->text, sizeof h->text, SAY("Dialogue important, prêts : %d/%d. Bas (maintenir) : continuer, Bas x2 : annuler", "Important conversation, ready: %d/%d. Down (hold): go on, Down x2: cancel"), n, of);
        else
            snprintf(h->text, sizeof h->text, SAY("%.16s veut parler %s. Prêts : %d/%d. Bas (maintenir) : rejoindre, Bas x2 : plus tard", "%.16s wants to talk to %s. Ready: %d/%d. Down (hold): join, Down x2: later"),
                     who, person, n, of);
        return true;
    }
    h->kind = 2;
    if (s.busy[me] == TK_FAR) {
        float d = tk.away[s.initiator & 7];
        char m[24] = "";
        if (d < 1e8f) snprintf(m, sizeof m, " (%d m)", (int)d);
        if (s.initiator == me) snprintf(h->text, sizeof h->text, SAY("Prêts : %d/%d. Restez près de la personne%s. Bas x2 : annuler", "Ready: %d/%d. Stay near the person%s. Down x2: cancel"), n, of, m);
        else h->kind = 1, snprintf(h->text, sizeof h->text, SAY("Prêts : %d/%d. Rejoignez le lieu%s. Bas (maintenir) : téléportation, x2 : plus tard", "Ready: %d/%d. Go to the place%s. Down (hold): teleport, x2: later"), n, of, m);
        return true;
    }
    if (s.busy[me] == TK_ENEMY || s.busy[me] == TK_FIGHT) {  // (we are the one everybody waits for: say so)
        snprintf(h->text, sizeof h->text, SAY("Prêts : %d/%d. %s Bas x2 : %s", "Ready: %d/%d. %s Down x2: %s"), n, of,
                 s.busy[me] == TK_ENEMY ? SAY("Des ennemis vous attaquent : battez-les ou éloignez-vous.", "Enemies are after you: beat them or move away.") : SAY("Arrêtez-vous un instant au sol.", "Stand still on the ground for a moment."),
                 s.initiator == me ? SAY("annuler", "cancel") : SAY("plus tard", "later"));
        return true;
    }
    for (int p = 0; p < TK_PLAYERS && wait < 0; p++)
        if (p != me && (s.members >> p & 1) && (s.state[p] != TK_READY || s.busy[p])) wait = p;
    if (wait >= 0) {
        tk_name(wait, who, sizeof who);
        snprintf(h->text, sizeof h->text, SAY("Dialogue important, prêts : %d/%d. %.16s : %s. Bas x2 : %s", "Important conversation, ready: %d/%d. %.16s: %s. Down x2: %s"), n, of, who,
                 s.busy[wait] ? why[s.busy[wait]] : SAY("n'a pas encore répondu", "has not answered yet"), s.initiator == me ? SAY("annuler", "cancel") : SAY("plus tard", "later"));
    } else {
        snprintf(h->text, sizeof h->text, SAY("Dialogue important, prêts : %d/%d. Le dialogue va commencer.", "Important conversation, ready: %d/%d. It is about to start."), n, of);
    }
    return true;
}
// ---- the co-op menu's row (render thread)
bool coop_talk_pending(CoopTalkInfo *out) {
    if (!talksync_on() || !coop_net_on()) return false;
    int me = inv_me() & 7, of = 0;
    TkSession s = {0};
    pthread_mutex_lock(&tk_lock);
    for (int p = 0; p < TK_PLAYERS; p++)
        if (tks[p].used && tks[p].id == tk.shown_id) s = tks[p];
    pthread_mutex_unlock(&tk_lock);
    if (!s.used || !out) return s.used;
    char who[COOP_NAME_LEN] = "";
    tk_name(s.initiator, who, sizeof who);
    memset(out, 0, sizeof *out);
    out->mine = s.initiator == me, out->ready = s.state[me] == TK_READY;
    if (tk_auto(s.talk)) snprintf(out->title, sizeof out->title, SAY("Un dialogue important vous attend", "An important conversation awaits"));
    else snprintf(out->title, sizeof out->title, SAY("%.16s veut parler %s", "%.16s wants to talk to %s"), who, tk_person(s.talk));
    int n = tk_ready_count(&s, &of);
    snprintf(out->state, sizeof out->state, SAY("Joueurs prêts : %d/%d. Rien ne commence sans l'accord de tous.", "Players ready: %d/%d. Nothing starts until everyone agrees."), n, of);
    return true;
}
void coop_talk_answer(bool yes) { tk.answer = yes ? 1 : 2; }
// `coop talk` (state), `coop talk yes|no` (dev: the held / double press), `coop talk check <row>` (dev)
static void talk_cmd(int argc, char **argv, ControlReply *r) {
    if (argc >= 3 && (!strcmp(argv[2], "yes") || !strcmp(argv[2], "no"))) {
        tk.answer = argv[2][0] == 'y' ? 1 : 2;
        control_field_str(r, "queued", argv[2]);
        return;
    }
    pthread_mutex_lock(&tk_lock);
    for (int p = 0; p < TK_PLAYERS; p++) {
        const TkSession *s = &tks[p];
        if (!s->used) continue;
        int of, n = tk_ready_count(s, &of);
        control_text(r, "player %d: %s / %s, id %u rev %u, ready %d/%d, we: state %d busy %d", p, tk_tab[s->talk].flow,
                     tk_tab[s->talk].entry, s->id, s->rev, n, of, s->state[inv_me() & 7], s->busy[inv_me() & 7]);
    }
    pthread_mutex_unlock(&tk_lock);
    int now_important = 0;
    for (int i = 0; i < TK_ROWS; i++)
        if (!i || !tk_same(&tk_tab[i], &tk_tab[i - 1])) now_important += tk_important(tk_tab, TK_ROWS, i, tk_flag, NULL, NULL) != NULL;
    control_field_int(r, "important_now", now_important);
}
RT_ON_RESET(coop_talk_reset) { memset(tks, 0, sizeof tks); memset(&tkc, 0, sizeof tkc); memset(&tk, 0, sizeof tk); }
