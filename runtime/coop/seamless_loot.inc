// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// (BOTW Seamless Coop, LOOTSHARE) Classic co-op: what one player takes from an enemy, every player gets.
//
// Before, each game rolled its enemies' loot and only whoever stood there took it: a partner who was dead, far, loading or
// gone for a moment had none of it (real game of 2026-12-28). Now the thing lies in each world as before; the first of us to
// take it tells the others, whose games put the same (count, durability, bonus) in their bag and remove theirs from the
// ground. The register (seamless_loot.h) makes it once each: a second pick-up, a resend and a return after a crash find it
// there. A full bag: it waits and is tried again. What a player drops or throws is not an enemy's loot: it stays one thing.
// The other modes keep their rules: survival has one set of loot (enemyloot.inc), free co-op each their own, a shared
// inventory one bag. Limits: rupees and hearts are each game's own, and so is the loot of an enemy the map does not number (one a
// scene or another enemy brings).
// SAVAGEWIND_COOP_LOOTSHARE=0: each player only what they pick up, as before (every player in the room the same).
#include "seamless_loot.h"
#include "../coop_pending.h"
#define COOP_EV_SEAMLESS_LOOT 211
#define SL_ROOM_NS 5000000000ull
#define SL_SEND_PER_FRAME 6
#define SL_INST 256
#define SL_FOES 512
#define SL_WATCHES 24
typedef struct {
    uint32_t foe;
    uint8_t life, ord, kind, flags;  // flags: SLF_*
    int16_t count;
    uint16_t pad;
    int32_t value;
    uint32_t mod, modval, who[SL_WHO];
    char name[SL_NAME];
} SlWire;
// the enemy still stood; no record, "send me yours"; one told again; no record, "that was all" (modval: the question's number)
enum { SLF_ALIVE = 1, SLF_ASK = 2, SLF_AGAIN = 4, SLF_END = 8 };
_Static_assert(sizeof(SlWire) == 96 && sizeof(SlWire) <= COOP_EVENT_DATA, "loot record");
static SlBook sl = {.unsure = true};
// Things of an enemy in our world: in its hands, or on the ground.
static struct SlInst {
    uint64_t actor, gone_ns;
    uint32_t id, foe;
    uint8_t life, ord;
    bool held, done;            // held: seen in the enemy's hands, not loose yet; done: taken, removed or lost
    int32_t base, arrows[6], value;
    struct WBonus wb;
    float pos[3];
    char name[SL_NAME];
} sl_inst[SL_INST];
static int sl_inst_next;
static struct SlFoe { uint32_t hash, id; uint64_t actor; int32_t hp; uint8_t life; bool dead, ghost; } sl_foe[SL_FOES];
static int sl_foe_next;
static struct SlWatch { uint64_t actor, dead_ns, gone_ns; uint32_t id, id_max, foe; uint8_t life; bool used, ghost, big; float pos[3]; } sl_watch[SL_WATCHES];
static uint32_t sl_own_drop[128];  // the actors players dropped or threw (drops.inc)
static unsigned sl_own_drop_n;
static struct {
    uint32_t players, area;
    uint32_t ask_no, asked[COOP_MAX_PLAYERS];  // our question's number; those still to be told that this was all
    uint64_t save;     // the sum of the save being loaded
    uint64_t ask_ns;
    int file_slot;     // the save's register is still to be read (-1: no)
    bool ask;
    int send_i;        // next record to send (-1: nothing)
    uint64_t next_ns, team_ns, hands_ns, full_ns, clock, last_ns;
} sls = {.file_slot = -1, .send_i = -1};
static const char *const sl_arrow[6] = {"NormalArrow", "FireArrow", "IceArrow", "ElectricArrow", "BombArrow_A", "AncientArrow"};
static pthread_mutex_t sl_hud_lock = PTHREAD_MUTEX_INITIALIZER;
static CoopPendingGear sl_hud[COOP_PENDING_TYPES];

void coop_pending_gear(CoopPendingGear out[COOP_PENDING_TYPES]) {
    pthread_mutex_lock(&sl_hud_lock);
    memcpy(out, sl_hud, sizeof sl_hud);
    pthread_mutex_unlock(&sl_hud_lock);
}

static void sl_hud_frame(bool show, uint64_t now) {
    static uint64_t next;
    static bool visible;
    if (show ? now < next : !visible) return;
    CoopPendingGear out[COOP_PENDING_TYPES] = {0};
    if (show) for (int i = 0; i < sl.n; i++) {
        const SlRec *r = &sl.r[i];
        if (r->state != SL_PENDING || strncmp(r->name, "Weapon_", 7)) continue;
        int type = !strncmp(r->name, "Weapon_Bow_", 11) ? COOP_PENDING_BOW :
                   !strncmp(r->name, "Weapon_Shield_", 14) ? COOP_PENDING_SHIELD : COOP_PENDING_WEAPON;
        CoopPendingGear *g = &out[type];
        if (!g->count++) {
            memcpy(g->actor, r->name, sizeof g->actor);
            g->durability = r->value;
            g->bonus = r->mod, g->bonus_value = r->modval;
        }
    }
    if (pthread_mutex_trylock(&sl_hud_lock)) return;
    memcpy(sl_hud, out, sizeof sl_hud);
    pthread_mutex_unlock(&sl_hud_lock);
    visible = out[0].count || out[1].count || out[2].count;
    next = now + 250000000ull;
}

static bool sl_on(void) {
    static int on = -1;
    return sw_on_c(LOOTSHARE, &on) && drops_on() && !enemyloot_on() && !ownstory_on() && !shared_inv_on();
}
static uint32_t sl_tag(const char *uid) { return uid && uid[0] ? crc_of(uid) | 1u : 0; }
static void sl_note_drop(uint32_t proc_id) { sl_own_drop[sl_own_drop_n++ % 128] = proc_id; }
static bool sl_dropped(uint32_t proc_id) {
    for (int i = 0; i < 128; i++) if (sl_own_drop[i] == proc_id) return true;
    return false;
}
static bool sl_is_arrow(const char *n) { return !strncmp(n, "Obj_", 4) && strstr(n, "Arrow"); }
static bool sl_want(const char *n) { return !strncmp(n, "Weapon_", 7) || !strncmp(n, "Item_", 5) || sl_is_arrow(n); }
static bool sl_thing(const char *n) { return (drop_name_ok(n) || sl_is_arrow(n)) && strncmp(n, "Animal_", 7) && sl_name_ok(n); }

// ---- the register's file, beside the save it belongs to (written by a thread of its own: no wait in the game)
static pthread_mutex_t sl_file_lock = PTHREAD_MUTEX_INITIALIZER;
struct SlFile { char path[720], save[1024]; int slot; unsigned no; SlBook b; };
static struct SlFile *sl_begun;  // the register as it was when the save now being written was begun
static unsigned sl_file_no[HS_SLOTS];
static void sl_save_path(char *out, size_t cap, int slot) { snprintf(out, cap, "%s/save_0/%d/game_data.sav", sp_session_save_dir(), slot); }
static uint64_t sl_save_sum(const char *path) {  // 0: no such save
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static _Thread_local unsigned char buf[65536];
    uint64_t h = 0;
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) h = sl_sum(h, buf, n);
    fclose(f);
    return h;
}
static void *sl_file_write(void *p) {
    struct SlFile *f = p;
    char *t = malloc(SL_TEXT);
    uint64_t was = 0;
    bool ok = t != NULL;
    for (int look = 0; ok && look < 2; look++) {  // (looked at again: the save's last bytes may still be on their way)
        if (look) plat_sleep_until_ns(plat_now_ns() + 2000000000ull);
        uint64_t sum = sl_save_sum(f->save);
        if (sum == was && look) break;
        pthread_mutex_lock(&sl_file_lock);
        bool last = sl_file_no[f->slot] == f->no;
        if (last) ok = sum && ss_write_file(f->path, t, sl_write(&f->b, sum, t, SL_TEXT));
        pthread_mutex_unlock(&sl_file_lock);
        if (!last) break;
        was = sum;
    }
    if (!ok) LOG("[seamless] loot: the register of this save could NOT be written\n");
    free(t), free(f);
    return NULL;
}
static bool sl_path(char *out, size_t cap, int slot) {
    return slot >= 0 && slot < HS_SLOTS && splay.id[0] && snprintf(out, cap, "%s/loot-%.8s-%d.txt", splay.dir, splay.id, slot) < (int)cap;
}
static void sl_save_begin(void) {  // (hostsave.inc: the game starts a save: what is taken from here on is not in it)
    free(sl_begun), sl_begun = NULL;
    if (!sl_on() || sls.file_slot >= 0 || !(sl_begun = malloc(sizeof *sl_begun))) return;
    sl_begun->b = sl;
}
static void sl_saved(int slot) {  // (hostsave.inc: it is written)
    struct SlFile *f = sl_begun;
    sl_begun = NULL;
    if (!f || !sl_path(f->path, sizeof f->path, slot)) { free(f); return; }
    sl_save_path(f->save, sizeof f->save, slot);
    pthread_mutex_lock(&sl_file_lock);
    f->slot = slot, f->no = ++sl_file_no[slot];
    pthread_mutex_unlock(&sl_file_lock);
    pthread_t t;
    if (pthread_create(&t, NULL, sl_file_write, f)) sl_file_write(f);
    else pthread_detach(t);
}
static void sl_forget(void) { memset(&sl, 0, sizeof sl), sl.unsure = true; }
static void sl_loaded(int slot) {  // (hostsave.inc: this save is being loaded; seamless_deathbag.inc: with co-op off too)
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_watch, 0, sizeof sl_watch);
    free(sl_begun), sl_begun = NULL;
    if (revive.pending && dbag.have) return;  // (after a death the bag is given back as it was: so is the register)
    sl_forget();
    sls.file_slot = slot >= 0 && slot < HS_SLOTS ? slot : HS_SLOTS, sls.send_i = -1, sls.save = 0;
    if (slot >= 0 && slot < HS_SLOTS) {
        char path[1024];
        sl_save_path(path, sizeof path, slot);
        sls.save = sl_save_sum(path);
    }
    memset(sl_foe, 0, sizeof sl_foe);
}
static void sl_ask(void) { sls.ask = true, sls.ask_no = arc4random() | 1u; }
static void sl_file_frame(void) {
    if (sls.file_slot < 0 || !sj_restore_checked() || !splay.id[0]) return;
    char path[720];
    int slot = sls.file_slot, n = -2;
    sls.file_slot = -1;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) if (sls.asked[p]) sls.send_i = 0;  // (asked while we were loading)
    if (sl_path(path, sizeof path, slot)) {
        pthread_mutex_lock(&sl_file_lock);
        FILE *f = fopen(path, "rb");
        char *t = f ? malloc(SL_TEXT + 1) : NULL;
        if (t) t[fread(t, 1, SL_TEXT, f)] = 0, n = sl_read(&sl, t, sls.save);
        if (f) fclose(f);
        pthread_mutex_unlock(&sl_file_lock);
        free(t);
    }
    sl_ask();
    LOG("[seamless] loot: register of save %d: %s, %d records%s\n", slot, n == -2 ? "none yet" : n < 0 ? "damaged, not used" : n ? "read" :
        "of another save: what it says was taken is kept, nothing owed", sl.n, sl.unsure ? " (the partners' older ones are only noted)" : "");
}

// ---- the network
static bool sl_send(const SlRec *r, int flags) {
    SlWire w = {.foe = r->foe, .life = r->life, .ord = r->ord, .kind = r->kind, .flags = (uint8_t)(flags | (r->alive ? SLF_ALIVE : 0)),
                .count = (int16_t)r->count, .value = r->value, .mod = r->mod, .modval = r->modval};
    memcpy(w.who, r->who, sizeof w.who);
    memcpy(w.name, r->name, sizeof w.name);
    return coop_net_send_event(COOP_EV_SEAMLESS_LOOT, &w, sizeof w);
}
static void sl_remove(Cpu *c, struct SlInst *in, const char *why) {
    if (in->done || in->held) return;
    bool del = despawn_now(c, in->actor, ACTOR_DELETE_REASON);
    LOG("[seamless] loot: %s #%d of %u on our ground: %s: %s\n", in->name, in->ord, in->foe, why, del ? "removed" : "could NOT be removed");
    in->done = true;
}
static void loot_ev(Cpu *c, const uint8_t *data, int len, int origin) {
    SlWire w;
    if (len != (int)sizeof w || !sl_on() || !sid_trusted(origin)) return;
    memcpy(&w, data, sizeof w);
    if (w.flags & SLF_ASK) {  // (somebody's save was just loaded: one of us answers for all)
        uint32_t others = coop_net_players(5.0) & ~(1u << (origin & 7)) & ~1u;
        int me = coop_net_my_id();
        if (coop_net_is_host() || (origin == 0 && !(others & ((1u << me) - 1)))) sls.send_i = 0, sls.asked[origin & 7] = w.modval;
        return;
    }
    if (w.flags & SLF_END) {
        if (sl.unsure && sls.file_slot < 0 && w.modval && w.modval == sls.ask_no) {
            sl.unsure = false;
            LOG("[seamless] loot: player %d told all they have: from now on what we lack is given\n", origin);
        }
        return;
    }
    bool again = w.flags & SLF_AGAIN;
    if (again && sls.file_slot >= 0) return;  // (we do not know yet what our save has: we ask for them once we do)
    SlRec r = {.foe = w.foe, .life = w.life, .ord = w.ord, .kind = w.kind, .alive = w.flags & SLF_ALIVE, .count = w.count, .value = w.value,
               .mod = w.mod, .modval = w.modval};
    memcpy(r.who, w.who, sizeof r.who);
    memcpy(r.name, w.name, sizeof r.name);
    struct WBonus wb = {.kind = r.mod, .value = (int32_t)r.modval};
    if (!memchr(r.name, 0, sizeof r.name) || r.ord == SL_OURS || !sl_thing(r.name) || (r.kind && !sl_is_arrow(r.name)) ||
        ((r.mod || r.modval) && !wb_ok(&wb))) return;
    int got = sl_take(&sl, &r, sl_tag(sid.uid), again);
    if (!got) return;
    LOG("[seamless] loot: player %d took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", origin, r.name, r.count, r.ord,
        r.foe, r.life, r.value, r.mod, r.modval, got == 1 ? "ours to get too" : sl.unsure && again ? "older than what we know of our bag: noted" : "from before we came");
    if (got != 1) return;
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].foe == r.foe && sl_inst[i].life == r.life && sl_inst[i].ord == r.ord &&
            !strcmp(sl_inst[i].name, r.name)) sl_remove(c, &sl_inst[i], "a partner took it for both");
}
static void sl_net_frame(uint64_t now) {
    uint32_t players = coop_net_players(3.0);
    if (now >= sls.team_ns) {  // everybody met in this game (kept with the register)
        sls.team_ns = now + 1000000000ull;
        uint32_t here[COOP_MAX_PLAYERS] = {sl_tag(sid.uid)};
        _Static_assert(COOP_MAX_PLAYERS == SL_WHO, "a record names every player");
        for (int p = 0, k = 1; p < COOP_MAX_PLAYERS && k < SL_WHO; p++)
            if (p != coop_net_my_id() && players >> p & 1 && sid_known(p) && sid_trusted(p)) here[k++] = sl_tag(sid_uid_of(p));
        for (int k = 0; k < SL_WHO; k++) sl_met(&sl, here[k], here);
    }
    if (players & ~sls.players && (coop_net_is_host() || !sls.players)) {
        sls.send_i = 0;
        if (coop_net_is_host()) sl_ask();  // (it may be our line that was down: they took things meanwhile)
        LOG("[seamless] loot: a player appeared (%x -> %x): sending our %d records\n", sls.players, players, sl.n);
    }
    sls.players = players;
    if (!players || sls.file_slot >= 0) return;
    if (sl.unsure && !sls.ask && now - sls.ask_ns > 60000000000ull) sls.ask = true;  // (whoever answered left before the end)
    if (sls.ask) {
        if (!sls.ask_no) sl_ask();
        SlRec q = {.foe = 1, .modval = sls.ask_no};
        if (sl_send(&q, SLF_ASK)) sls.ask = false, sls.ask_ns = now;
    }
    for (int k = 0; k < SL_SEND_PER_FRAME && sls.send_i >= 0; k++) {
        if (sls.send_i >= sl.n) {
            for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
                SlRec e = {.foe = 1, .modval = sls.asked[p]};
                if (!e.modval) continue;
                if (!sl_send(&e, SLF_END)) return;
                sls.asked[p] = 0;
            }
            sls.send_i = -1;
            break;
        }
        if (sl.r[sls.send_i].ord != SL_OURS && !sl_send(&sl.r[sls.send_i], SLF_AGAIN)) break;
        sls.send_i++;
    }
}

// ---- our bag
static bool sl_give(Cpu *c, const SlRec *r) {
    if (strncmp(r->name, "Weapon_", 7)) {
        const char *item = r->kind ? sl_arrow[r->kind - 1] : drop_pouch_name(r->name);
        int32_t have = pouch_count_of(item);
        if (have < 0 || have + r->count > 999) return false;
        int32_t got = sinv_pouch_add(c, item, r->count, NULL, 0);
        sinv_sync_other_baselines(item, pouch_count_of(item));
        return got > 0;
    }
    const GameItem *it = items_by_actor(r->name);
    StTrade t = {.type = !strncmp(r->name, "Weapon_Bow_", 11) ? 1 : !strncmp(r->name, "Weapon_Shield_", 14) ? 3 : 0,
                 .count = 1, .value = r->value > 0 ? r->value : it ? it->value : 0, .mod = r->mod, .modval = r->modval};
    snprintf(t.item, sizeof t.item, "%s", r->name);
    return st_put(c, &t);
}
static void sl_give_frame(Cpu *c, uint64_t now) {
    if (now < sls.next_ns || sls.file_slot >= 0 || !sj_free() || sp_busy() || spawn_hold()) return;
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr) || !in_guest(mgr + 0x44800)) return;
    for (int i = 0; i < sl.n; i++) {
        SlRec *r = &sl.r[i];
        if (r->state != SL_PENDING) continue;
        const char *item = r->kind ? sl_arrow[r->kind - 1] : drop_pouch_name(r->name);
        if (!sl_give(c, r)) {  // (no room: the next one may fit; all of them again in a while)
            if (now > sls.full_ns) {
                sls.full_ns = now + 60000000000ull;
                if (strncmp(r->name, "Weapon_", 7))
                    inv_say(now, SAY("Fais de la place : %s t'attend.", "Make room: %s is waiting for you."), st_label(item));
                LOG("[seamless] loot: no room for %s (#%d of %u): it waits\n", r->name, r->ord, r->foe);
            }
            sls.next_ns = now + SL_ROOM_NS;
            continue;
        }
        r->state = SL_HAVE;
        dbag_soon();
        for (int k = 0; k < SL_INST; k++)
            if (sl_inst[k].actor && !sl_inst[k].done) {
                if (r->kind && sl_is_arrow(sl_inst[k].name)) sl_inst[k].arrows[r->kind - 1] += r->count;
                else if (!r->kind && !strcmp(sl_inst[k].name, r->name)) sl_inst[k].base += r->count;
            }
        LOG("[seamless] loot: %s x%d (#%d of %u, durability %d, bonus %x/%u) is in our bag\n", r->name, r->count, r->ord, r->foe, r->value,
            r->mod, r->modval);
        if (pickup_toast_on() && getdemo_mode() >= 0) getdemo_push_mode(item, 0);
        sls.next_ns = now + 100000000ull;
        return;
    }
}

// (gate.inc) A chest's or a gift's weapon that did not fit in our bag. It used to be put on the ground, without its bonus, and
// was lost once we were far from it: it waits in the register, beside our save, until there is room.
static bool sl_owe(const char *name, const struct WBonus *b) {
    if (!sl_on() || pouch_count_of(name) < 0) return false;
    SlRec r = {.foe = (uint32_t)(plat_now_ns() / 1000) | 1u, .life = 1, .ord = SL_OURS, .state = SL_PENDING, .count = 1, .who = {sl_tag(sid.uid)}};
    if (b) r.mod = b->kind, r.modval = (uint32_t)b->value,
           r.value = b->life > 0 && b->life <= 1000000 ? b->life : 0;
    snprintf(r.name, sizeof r.name, "%s", name);
    if (!sl_ok(&r)) return false;
    while (sl_find(&sl, r.foe, 1, r.name, SL_OURS) >= 0) r.foe += 2;
    sl_put(&sl, &r);
    LOG("[seamless] loot: %s (bonus %x/%u) did not fit in our bag: it waits for room\n", name, r.mod, r.modval);
    return true;
}

// ---- our world
static struct SlInst *sl_inst_of(uint64_t a, uint32_t id) {
    for (int i = 0; i < SL_INST; i++) if (sl_inst[i].actor == a && sl_inst[i].id == id) return &sl_inst[i];
    return NULL;
}
static struct SlInst *sl_inst_add(Cpu *c, uint64_t a, const char *name, uint32_t foe, uint8_t life, bool held) {
    uint32_t id = LD32(a + PROC_ID);
    struct SlInst *in = sl_inst_of(a, id);
    if (in) return in;
    int ord = 0;
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && sl_inst[i].foe == foe && sl_inst[i].life == life && !strcmp(sl_inst[i].name, name) && sl_inst[i].ord >= ord)
            ord = sl_inst[i].ord + 1;
    int k = sl_inst_next;
    for (int n = 0; n < SL_INST && sl_inst[k].actor && !sl_inst[k].done; n++) k = (k + 1) % SL_INST;
    sl_inst_next = (k + 1) % SL_INST;
    in = &sl_inst[k];
    *in = (struct SlInst){.actor = a, .id = id, .foe = foe, .life = life, .ord = (uint8_t)ord, .held = held};
    snprintf(in->name, sizeof in->name, "%s", name);
    drop_read_pos(a, in->pos);
    if (sl_is_arrow(name)) for (int j = 0; j < 6; j++) in->arrows[j] = pouch_count_of(sl_arrow[j]);
    else in->base = pouch_count_of(name);
    LOG("[seamless] loot: enemy %u (life %d) %s %s #%d\n", foe, life, held ? "holds" : "left", name, ord);
    int r = sl_find(&sl, foe, life, name, ord);
    if (r >= 0 && sl.r[r].state != SL_KNOWN) sl_remove(c, in, "we have it already");
    return in;
}
static struct SlFoe *sl_foe_of(uint32_t hash) {
    for (int i = 0; i < SL_FOES; i++) if (sl_foe[i].hash == hash) return &sl_foe[i];
    struct SlFoe *f = &sl_foe[sl_foe_next++ % SL_FOES];
    *f = (struct SlFoe){.hash = hash};
    return f;
}
static bool sl_big(const char *n) {
    return !strncmp(n, "Enemy_Giant", 11) || !strncmp(n, "Enemy_Golem", 11) || !strncmp(n, "Enemy_Lynel", 11) ||
           !strncmp(n, "Enemy_Sandworm", 14) || !strncmp(n, "Enemy_Guardian", 14);
}
static void sl_foes_frame(Cpu *c, bool hands) {
    for (int i = 0; i < enemy_count; i++) {
        struct Enemy *e = &enemies[i];
        if (!e->actor || !e->unit_id || !e->hash) continue;
        int32_t hp = (int32_t)LD32(e->actor + ENEMY_LIFE);
        struct SlFoe *f = sl_foe_of(e->hash);
        if (f->actor != e->actor || f->id != e->unit_id) {  // set up here (again)
            // known dead, or what the game leaves of one it has already killed (life 1): it has no second loot
            f->ghost = sk_has(e->hash) || (f->dead && hp <= 1);
            int life = f->life && f->ghost ? f->life : sl_life(&sl, e->hash);  // (a partner may have seen its last one end, not we)
            if (life > f->life) f->life = (uint8_t)life;
            for (int k = 0; k < SL_INST; k++)
                if (sl_inst[k].foe == e->hash && sl_inst[k].held) sl_inst[k].actor = 0;  // (its things were set up with it)
            f->actor = e->actor, f->id = e->unit_id, f->hp = hp, f->dead = f->dead && f->ghost;
        }
        if (hands && hp > 0 && !f->ghost)
            for (int k = 0; k < EW_SLOTS; k++) {
                char gn[32];
                uint64_t w = ew_weapon(e->actor, k, gn, sizeof gn);
                if (!w || drop_by_actor(w) || sl_dropped(LD32(w + PROC_ID)) || !sl_name_ok(gn)) continue;
                uint32_t placed = actor_hash(c, w);  // (its own weapons bear the enemy's; one off a stand is the world's: shares)
                if (placed && placed != e->hash) continue;
                sl_inst_add(c, w, gn, e->hash, f->life, true);
            }
        bool died = hp <= 0 && f->hp > 0;
        f->hp = hp;
        if (!died || f->dead) continue;
        f->dead = true;
        if (!f->ghost && sl_died(&sl, e->hash, f->life) && coop_net_players(5.0))  // (the others may not have seen it fall)
            for (int i2 = 0; i2 < sl.n; i2++) if (sl.r[i2].foe == e->hash && sl.r[i2].life == f->life) sl_send(&sl.r[i2], SLF_AGAIN);
        int k = 0;
        while (k < SL_WATCHES && sl_watch[k].used) k++;
        if (k == SL_WATCHES) { LOG("[seamless] loot: %d deaths followed already: %u's loot is not shared\n", k, e->hash); continue; }
        sl_watch[k] = (struct SlWatch){.used = true, .actor = e->actor, .id = e->unit_id, .id_max = proc_id_max(), .foe = e->hash,
                                       .life = f->life, .ghost = f->ghost, .dead_ns = sls.clock, .big = sl_big(e->name)};
        drop_read_pos(e->actor, sl_watch[k].pos);
    }
}
static void sl_seen(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)ctx;
    uint32_t id = LD32(a + PROC_ID);
    if (!sl_thing(name) || drop_by_actor(a) || a == local_held() || sl_dropped(id) || sl_inst_of(a, id)) return;
    bool weapon = !strncmp(name, "Weapon_", 7);
    for (int k = 0; k < SL_WATCHES; k++) {
        struct SlWatch *w = &sl_watch[k];
        if (!w->used) continue;
        bool gear = weapon && id > w->id && id - w->id <= LOOT_GEAR_IDS;
        if (!gear && id <= w->id_max) continue;
        float p[3];
        if (actor_dist(a, w->pos, p) > (gear ? LOOT_WEAPON_M : w->big ? 9.0f : LOOT_NEAR_M)) continue;
        uint32_t placed = actor_hash(c, a);
        if (placed && !(gear && placed == w->foe)) continue;
        if (weapon && (drop_bone_dist(p) < GEAR_NEAR_M || !loot_resting(a, id, p, sls.clock))) return;
        if (w->ghost) {
            bool del = despawn_now(c, a, ACTOR_DELETE_REASON);
            LOG("[seamless] loot: enemy %u was dead already, its second %s: %s\n", w->foe, name, del ? "removed" : "could NOT be removed");
        } else sl_inst_add(c, a, name, w->foe, w->life, false);
        return;
    }
}
static void sl_taken(struct SlInst *in, int kind, int32_t gave) {
    in->done = true;
    struct SlFoe *f = sl_foe_of(in->foe);
    SlRec r = {.foe = in->foe, .life = in->life, .ord = in->ord, .kind = (uint8_t)kind, .count = gave, .alive = !f->dead};
    snprintf(r.name, sizeof r.name, "%s", in->name);
    if (!strncmp(in->name, "Weapon_", 7)) {
        r.count = 1, r.value = in->value > 0 && in->value <= 1000000 ? in->value : 0;
        if (in->wb.kind) r.mod = in->wb.kind, r.modval = (uint32_t)in->wb.value;
    }
    memcpy(r.who, sl.team, sizeof r.who);
    bool fresh = sl_mine(&sl, &r);
    LOG("[seamless] loot: we took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", r.name, r.count, r.ord, r.foe, r.life,
        r.value, r.mod, r.modval, fresh ? "every player gets it" : "the others have it already");
    if (fresh && coop_net_players(5.0)) sl_send(&r, 0);
}
static void sl_things_frame(Cpu *c, uint64_t now, bool hands) {
    float me[3];
    drop_me(me);
    for (int i = 0; i < SL_INST; i++) {
        struct SlInst *in = &sl_inst[i];
        if (!in->actor || in->done) continue;
        uint64_t u = in_guest(in->actor) ? LD64(in->actor + PROC_UNIT) : 0;
        bool alive = in_guest(u) && LD32(u + UNIT_ID) == in->id && LD64(u + UNIT_ACTOR) == in->actor && LD8(in->actor + PROC_STATE) != 3;
        if (alive) drop_read_pos(in->actor, in->pos);
        float d = dist3(me, in->pos);
        if (in->held && alive) {
            if (!hands || ew_held(in->actor)) continue;
            in->held = false, in->base = pouch_count_of(in->name);  // (out of its hands: knocked down, or the enemy fell)
            int r = sl_find(&sl, in->foe, in->life, in->name, in->ord);
            if (r >= 0 && sl.r[r].state != SL_KNOWN) { sl_remove(c, in, "a partner took it for both while the enemy held it here"); continue; }
        }
        bool weapon = !strncmp(in->name, "Weapon_", 7), arrow = sl_is_arrow(in->name);
        if (alive && weapon) {
            in->value = (int32_t)LD32(in->actor + DROP_LIFE_OFS);
            if (!wb_actor_get(in->actor, in->name, &in->wb)) in->wb = (struct WBonus){0};
        }
        if (alive && drop_by_actor(in->actor)) { in->done = true; continue; }  // (a player's own now)
        if (d > 4.0f) { if (!alive) in->done = true; continue; }
        bool gone = !alive || (weapon && drop_bone_dist(in->pos) < GEAR_NEAR_M);
        int kind = 0;
        int32_t gave = 0;
        for (int k = 0; arrow && k < 6; k++) {
            int32_t has = pouch_count_of(sl_arrow[k]);
            if (gone && has > in->arrows[k] && !gave) kind = k + 1, gave = has - in->arrows[k];
            if (has < in->arrows[k] || d > 3.0f) in->arrows[k] = has;
        }
        if (!arrow) {
            int32_t has = pouch_count_of(in->name);
            if (gone && has > in->base && in->base >= 0) gave = has - in->base;
            else if (has < in->base || d > 3.0f) in->base = has;  // (near it, what comes in may be this very thing)
        }
        if (gave > 0) {
            if (!arrow && gave > 1) gave = 1;
            for (int j = 0; j < SL_INST; j++)  // (the next one of that name counts its own)
                if (j != i && sl_inst[j].actor && !sl_inst[j].done) {
                    if (arrow && sl_is_arrow(sl_inst[j].name)) sl_inst[j].arrows[kind - 1] += gave;
                    else if (!arrow && !strcmp(sl_inst[j].name, in->name)) sl_inst[j].base += gave;
                }
            sl_taken(in, kind, gave > 99 ? 99 : gave);
        } else if (!alive) {  // (the bag may change a moment later)
            if (!in->gone_ns) in->gone_ns = now;
            if (now - in->gone_ns > 1000000000ull) in->done = true;
        } else in->gone_ns = 0;
    }
}
static void sl_frame(Cpu *c, uint64_t now) {
    if (!sl_on()) return;
    sl_file_frame();
    sl_net_frame(now);
    char area[96];
    uint32_t here = local_in_world() ? local_area(area, sizeof area) : 0;
    if (here != sls.area) {
        sls.area = here;
        memset(sl_inst, 0, sizeof sl_inst), memset(sl_watch, 0, sizeof sl_watch);
    }
    if (!here || trial_on()) return;
    if (sls.last_ns && !local_paused()) sls.clock += now - sls.last_ns < 250000000ull ? now - sls.last_ns : 250000000ull;
    sls.last_ns = now;
    bool hands = now >= sls.hands_ns;
    if (hands) sls.hands_ns = now + 250000000ull;
    sl_foes_frame(c, hands);
    bool any = false;
    for (int k = 0; k < SL_WATCHES; k++) {
        struct SlWatch *w = &sl_watch[k];
        if (!w->used) continue;
        if (!w->gone_ns) {
            struct LootWatch body = {.actor = w->actor, .id = w->id};
            if (loot_body_alive(&body)) drop_read_pos(w->actor, w->pos);
            else w->gone_ns = sls.clock;
        }
        if ((w->gone_ns && sls.clock - w->gone_ns > LOOT_AFTER_NS) || sls.clock - w->dead_ns > LOOT_MAX_NS) w->used = false;
        else any = true;
    }
    if (any) walk_actors(c, sl_want, sl_seen, NULL);
    sl_things_frame(c, now, hands);
    sl_give_frame(c, now);
    sl_hud_frame(true, now);
}
static void sl_cmd(ControlReply *r) {  // coop loot (dev): the register and what lies about, to the log
    static const char *const st[4] = {"?", "known", "PENDING", "have"};
    for (int i = 0; i < sl.n; i++)
        LOG("[seamless] loot record %d: %s x%d #%d of %u life %d: %s\n", i, sl.r[i].name, sl.r[i].count, sl.r[i].ord, sl.r[i].foe, sl.r[i].life,
            st[sl.r[i].state & 3]);
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor)
            LOG("[seamless] loot thing: %s #%d of %u life %d at %.1f %.1f %.1f%s%s base %d value %d\n", sl_inst[i].name, sl_inst[i].ord, sl_inst[i].foe,
                sl_inst[i].life, sl_inst[i].pos[0], sl_inst[i].pos[1], sl_inst[i].pos[2], sl_inst[i].held ? " held" : "",
                sl_inst[i].done ? " done" : "", sl_inst[i].base, sl_inst[i].value);
    control_field_num(r, "records", sl.n);
}
RT_ON_RESET(seamless_loot_reset) {
    sl_forget(), free(sl_begun), sl_begun = NULL;
    memset(sl_own_drop, 0, sizeof sl_own_drop), sl_own_drop_n = 0;
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_foe, 0, sizeof sl_foe), memset(sl_watch, 0, sizeof sl_watch);
    memset(&sls, 0, sizeof sls), sls.file_slot = sls.send_i = -1;
}
