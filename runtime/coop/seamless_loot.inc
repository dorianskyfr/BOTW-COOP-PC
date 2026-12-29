// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// (BOTW Seamless Coop, LOOTSHARE) Classic co-op: what one player takes from an enemy, every player gets.
//
// Before, each game rolled its enemies' loot and only whoever stood there took it: a partner who was dead, far, loading or
// gone for a moment had none of it (real game of 2026-12-28). Now the thing lies in each world as before; the first of us to
// take it tells the others, whose games put the same (count, durability, bonus) in their bag and remove theirs from the
// ground. The register (seamless_loot.h) makes it once each: a second pick-up, a resend and a return after a crash find it
// there. A full bag: it waits and is tried again. What a player drops or throws is not an enemy's loot: it stays one thing.
// The other modes keep their rules: survival has one set of loot (enemyloot.inc), free co-op each their own, a shared
// inventory one bag. Limits: rupees and hearts are each game's own.
// SAVAGEWIND_COOP_LOOTSHARE=0: each player only what they pick up, as before (every player in the room the same).
#include "seamless_loot.h"
#define COOP_EV_SEAMLESS_LOOT 211
#define SL_ROOM_NS 5000000000ull
#define SL_SAY_NS 1500000000ull
#define SL_SEND_PER_FRAME 6
#define SL_INST 256
#define SL_FOES 512
#define SL_WATCHES 24
#define SL_OURS 255          // ord: a weapon owed to us alone, never told to the others
typedef struct {
    uint32_t foe;
    uint8_t life, ord, kind, flags;  // flags: 1 the enemy still stood, 2 no record: "send me yours"
    int16_t count;
    uint16_t pad;
    int32_t value;
    uint32_t mod, modval, who[SL_WHO];
    char name[SL_NAME];
} SlWire;
_Static_assert(sizeof(SlWire) == 96 && sizeof(SlWire) <= COOP_EVENT_DATA, "loot record");
static SlBook sl;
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
    uint32_t team[SL_WHO], players, area;
    int file_slot;     // the save's register is still to be read (-1: no)
    bool ask;
    int send_i;        // next record to send (-1: nothing)
    uint64_t next_ns, team_ns, hands_ns, say_ns, full_ns, clock, last_ns;
    char say[120];
} sls = {.file_slot = -1, .send_i = -1};
static const char *const sl_arrow[6] = {"NormalArrow", "FireArrow", "IceArrow", "ElectricArrow", "BombArrow_A", "AncientArrow"};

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
struct SlFile { char path[720]; size_t len; char text[]; };
static void *sl_file_write(void *p) {
    struct SlFile *f = p;
    pthread_mutex_lock(&sl_file_lock);
    bool ok = ss_write_file(f->path, f->text, f->len);
    pthread_mutex_unlock(&sl_file_lock);
    if (!ok) LOG("[seamless] loot: the register of this save could NOT be written\n");
    free(f);
    return NULL;
}
static bool sl_path(char *out, size_t cap, int slot) {
    return slot >= 0 && slot < HS_SLOTS && splay.id[0] && snprintf(out, cap, "%s/loot-%.8s-%d.txt", splay.dir, splay.id, slot) < (int)cap;
}
static void sl_saved(int slot) {  // (hostsave.inc: a save was just written)
    char path[720];
    if (!sl_on() || sls.file_slot >= 0 || !sl_path(path, sizeof path, slot)) return;
    size_t cap = sizeof(struct SlFile) + (size_t)sl.n * 220 + 64;
    struct SlFile *f = malloc(cap);
    if (!f) return;
    strcpy(f->path, path);
    f->len = 0;
    for (int i = 0; i < sl.n; i++) f->len += (size_t)sl_line(&sl.r[i], f->text + f->len, 220);
    f->len += (size_t)sprintf(f->text + f->len, "end %d\n", sl.n);
    pthread_t t;
    if (pthread_create(&t, NULL, sl_file_write, f)) sl_file_write(f);
    else pthread_detach(t);
}
static void sl_loaded(int slot) {  // (hostsave.inc: this save is being loaded)
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_watch, 0, sizeof sl_watch);
    if (revive.pending && dbag.have) return;  // (after a death the bag is given back as it was: so is the register)
    sl.n = 0, sls.file_slot = slot >= 0 && slot < HS_SLOTS ? slot : HS_SLOTS, sls.send_i = -1;
    memset(sl_foe, 0, sizeof sl_foe);
}
static void sl_file_frame(void) {
    if (sls.file_slot < 0 || !sj_restore_checked() || !splay.id[0]) return;
    char path[720];
    int slot = sls.file_slot, n = 0;
    sls.file_slot = -1, sls.ask = true;
    if (!sl_path(path, sizeof path, slot)) return;
    pthread_mutex_lock(&sl_file_lock);
    FILE *f = fopen(path, "rb");
    size_t cap = SL_MAX * 220 + 64;
    char *t = f ? malloc(cap + 1) : NULL;
    if (t) t[fread(t, 1, cap, f)] = 0, n = sl_read(&sl, t);
    if (f) fclose(f);
    pthread_mutex_unlock(&sl_file_lock);
    free(t);
    LOG("[seamless] loot: register of save %d: %s, %d records\n", slot, !f ? "none yet" : n < 0 ? "damaged, not used" : "read", sl.n);
}

// ---- the network
static bool sl_send(const SlRec *r, int flags) {
    SlWire w = {.foe = r->foe, .life = r->life, .ord = r->ord, .kind = r->kind, .flags = (uint8_t)(flags | (r->alive ? 1 : 0)),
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
    if (w.flags & 2) {  // (somebody's save was just loaded: one of us answers for all)
        uint32_t others = coop_net_players(5.0) & ~(1u << (origin & 7)) & ~1u;
        int me = coop_net_my_id();
        if (coop_net_is_host() || (origin == 0 && !(others & ((1u << me) - 1)))) sls.send_i = 0;
        return;
    }
    SlRec r = {.foe = w.foe, .life = w.life, .ord = w.ord, .kind = w.kind, .alive = w.flags & 1, .count = w.count, .value = w.value,
               .mod = w.mod, .modval = w.modval};
    memcpy(r.who, w.who, sizeof r.who);
    memcpy(r.name, w.name, sizeof r.name);
    if (!memchr(r.name, 0, sizeof r.name) || r.ord == SL_OURS) return;
    int got = sl_take(&sl, &r, sl_tag(sid.uid));
    if (!got) return;
    LOG("[seamless] loot: player %d took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", origin, r.name, r.count, r.ord,
        r.foe, r.life, r.value, r.mod, r.modval, got == 1 ? "ours to get too" : "from before we came");
    if (got != 1) return;
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].foe == r.foe && sl_inst[i].life == r.life && sl_inst[i].ord == r.ord &&
            !strcmp(sl_inst[i].name, r.name)) sl_remove(c, &sl_inst[i], "a partner took it for both");
}
static void sl_net_frame(uint64_t now) {
    if (now >= sls.team_ns) {  // everybody met since this game started
        sls.team_ns = now + 1000000000ull;
        for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
            uint32_t tag = p == coop_net_my_id() ? sl_tag(sid.uid) : sid_known(p) && sid_trusted(p) ? sl_tag(sid_uid_of(p)) : 0;
            int k = 0;
            while (tag && k < SL_WHO && sls.team[k] && sls.team[k] != tag) k++;
            if (tag && k < SL_WHO) sls.team[k] = tag;
        }
    }
    uint32_t players = coop_net_players(3.0);
    if (players & ~sls.players && sl.n && (coop_net_is_host() || !sls.players)) {
        sls.send_i = 0;
        LOG("[seamless] loot: a player appeared (%x -> %x): sending our %d records\n", sls.players, players, sl.n);
    }
    sls.players = players;
    if (!players || sls.file_slot >= 0) return;
    if (sls.ask) {
        SlRec q = {.foe = 1};
        if (sl_send(&q, 2)) sls.ask = false;
    }
    for (int k = 0; k < SL_SEND_PER_FRAME && sls.send_i >= 0; k++) {
        if (sls.send_i >= sl.n) { sls.send_i = -1; break; }
        if (sl.r[sls.send_i].ord != SL_OURS && !sl_send(&sl.r[sls.send_i], 0)) break;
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
    if (sls.say[0] && now > sls.say_ns) {
        inv_say(now, SAY("Butin partagé : %s", "Shared loot: %s"), sls.say);
        sls.say[0] = 0;
    }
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
                inv_say(now, SAY("Fais de la place : %s t'attend.", "Make room: %s is waiting for you."), st_label(item));
                LOG("[seamless] loot: no room for %s (#%d of %u): it waits\n", r->name, r->ord, r->foe);
            }
            sls.next_ns = now + SL_ROOM_NS;
            continue;
        }
        r->state = SL_HAVE;
        for (int k = 0; k < SL_INST; k++)
            if (sl_inst[k].actor && !sl_inst[k].done) {
                if (r->kind && sl_is_arrow(sl_inst[k].name)) sl_inst[k].arrows[r->kind - 1] += r->count;
                else if (!r->kind && !strcmp(sl_inst[k].name, r->name)) sl_inst[k].base += r->count;
            }
        LOG("[seamless] loot: %s x%d (#%d of %u, durability %d, bonus %x/%u) is in our bag\n", r->name, r->count, r->ord, r->foe, r->value,
            r->mod, r->modval);
        size_t n = strlen(sls.say);
        const char *label = st_label(item);
        if (!strstr(sls.say, label) && n + strlen(label) + 8 < sizeof sls.say) snprintf(sls.say + n, sizeof sls.say - n, "%s%s", n ? ", " : "", label);
        if (!n) sls.say_ns = now + SL_SAY_NS;
        sls.next_ns = now + 100000000ull;
        return;
    }
}

// (gate.inc) A chest's or a gift's weapon that did not fit in our bag. It used to be put on the ground, without its bonus, and
// was lost once we were far from it: it waits in the register, beside our save, until there is room.
static bool sl_owe(const char *name, const struct WBonus *b) {
    if (!sl_on() || pouch_count_of(name) < 0) return false;
    SlRec r = {.foe = (uint32_t)(plat_now_ns() / 1000) | 1u, .life = 1, .ord = SL_OURS, .state = SL_PENDING, .count = 1, .who = {sl_tag(sid.uid)}};
    if (b) r.mod = b->kind, r.modval = (uint32_t)b->value;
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
            if (!f->life || (f->dead && !f->ghost)) f->life = (uint8_t)sl_life(&sl, e->hash);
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
    memcpy(r.who, sls.team, sizeof r.who);
    bool fresh = sl_mine(&sl, &r);
    LOG("[seamless] loot: we took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", r.name, r.count, r.ord, r.foe, r.life,
        r.value, r.mod, r.modval, fresh ? "every player gets it" : "the others have it already");
    if (fresh && coop_net_players(5.0) && sls.send_i < 0) sl_send(&r, 0);  // (while the register is being sent, it goes with it)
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
    (void)c;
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
    sl.n = 0;
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_foe, 0, sizeof sl_foe), memset(sl_watch, 0, sizeof sl_watch);
    memset(&sls, 0, sizeof sls), sls.file_slot = sls.send_i = -1;
}
