// Part of runtime/coop.c (included there, same translation unit), before rest.inc.
// (BOTW Seamless Coop, Sprint 7, INVITE) Invitations to scripted fights.
//
// A scripted fight is a Divine Beast Blight, a castle Blight, Ganon or the Dark Beast (shared_boss_name: never an
// ordinary enemy, a camp or a random encounter). A fight is known by its boss actor's hash. While a player's game
// has that boss set up near its Link (INV_NEAR m, alive, its full life known), that player is a participant and says
// so every INV_SEND_NS (COOP_EV_SEAMLESS_INVITE, a world event: the host relays it to every guest). When the boss
// dies there, the participant says the fight ended. Each game keeps the list of the fights it heard of (INV_MAX).
//
// A player who is not a participant gets a non-blocking banner for INV_NOTICE_NS (rest.inc's banner):
//   « [player] a commencé le combat contre [boss] » - hold D-Pad Down: join.
// Its three answers:
//   - join: hold D-Pad Down INV_HOLD_NS while the banner shows, or later `coop fight join <n>` / the co-op menu;
//   - later: let the banner pass; the fight stays in the list (`coop fights`) while it runs;
//   - ignore: `coop fight ignore <n>` (or nothing at all): no teleport, no wait, no block. The victory's progress and
//     rewards reach every player anyway (seamless_progress.inc, seamless_rewards.inc).
// Joining never trusts a place from the message: it asks "teleport to partner" (tpbuddy.inc) for a participant. That
// code picks the spot in this game (ground raycasts, the stage's own warp for a Divine Beast or a shrine) and refuses
// while we are in an event, loading, riding, downed... The boss's life then comes from the shared damage (own /
// theirs), its runner stays put (BOSSLOCK), and our late intro is not replayed to the others (LATEINTRO).
// Refused, with a reason on the banner: the fight ended or went quiet, our own game has this Blight dead already
// (incompatible progress), we are in another scripted fight, teleport to partner is off, or a join was asked less
// than INV_RETRY_NS ago (no teleport loops). Nothing is ever done automatically.
// SAVAGEWIND_COOP_INVITE=0: off (no message, no banner).
#include "coop_tpbuddy.h"
#include "coop_invite.h"

#define COOP_EV_SEAMLESS_INVITE 204
#define INV_VER 1
#define INV_OP_LIVE 1
#define INV_OP_END 2
#define INV_MAX 8
#define INV_NEAR 55.0f  // (the arena: s7-invite3, a player at Medoh's entrance 100 m away counted as in the fight)
#define INV_NEAR_BEAST 400.0f
#define INV_SEND_NS 2000000000ull
#define INV_FRESH_NS 6000000000ull       // a participant not heard of for this long is gone
#define INV_KEEP_NS 60000000000ull       // an ended or silent fight leaves the list after this
#define INV_NOTICE_NS 15000000000ull
#define INV_HOLD_NS 800000000ull
#define INV_RETRY_NS 20000000000ull
#define INV_SAY_NS 4000000000ull
#define INV_BTN_DOWN (1ull << 15)  // BTN_DOWN (runtime/hle/input.c), as rest.inc

typedef struct {
    uint8_t ver, op;
    uint8_t initiator;   // the player who started it (as the sender knows it)
    uint8_t owner;       // the sender when its game runs the boss's AI, else 255
    uint32_t hash;       // the boss actor's hash: the fight's identity
    uint32_t area;       // the sender's area (local_area): a hint for the list, never a destination
    int32_t life, base;
    uint32_t age_ms;     // how long the fight has run at the sender
    char name[40];       // the boss actor (checked: shared_boss_name)
} InvWire;

typedef struct {
    bool used, ended, ignored, noticed, here;
    uint32_t hash, area;
    char name[40];
    int initiator, owner;
    int32_t life, base;
    uint64_t start_ns;              // when it started (sender's age folded in)
    uint64_t seen_ns[COOP_MAX_PLAYERS];  // last message per participant (0: never)
    uint64_t last_ns, end_ns, join_ns, sent_ns;
} InvFight;

static bool rest_vote_open(void);  // (rest.inc, included next)
#include "../coop_say.h"
static InvFight inv[INV_MAX];
static pthread_mutex_t inv_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    int shown;                  // index of the fight on the banner (-1: none)
    uint64_t until_ns, hold_ns;
    char say[128];
    uint64_t say_until_ns;
    volatile int req_join, req_ignore;  // control thread -> game thread (index + 1)
    int wait_k;                         // the fight whose join teleport we wait for (-1: none)
    uint64_t wait_until_ns, wait_queued_ns;
} invs = {.shown = -1, .wait_k = -1};

static bool invite_on(void) {
    static int c = -1;
    return env_on("SAVAGEWIND_COOP_INVITE", &c);
}
static int inv_me(void) {
    int me = coop_net_my_id();
    return me < 0 || me >= COOP_MAX_PLAYERS ? (coop_net_is_host() ? 0 : 1) : me;
}
// The name a player sees: the game's titles
static const char *inv_boss_title(const char *n) {
    bool castle = strstr(n, "_Castle") != NULL;
    if (!strncmp(n, "Enemy_SiteBoss_Bow", 18)) return castle ? SAY("l'Ombre de vent (château)", "Windblight Ganon (castle)") : SAY("l'Ombre de vent", "Windblight Ganon");
    if (!strncmp(n, "Enemy_SiteBoss_Spear", 20)) return castle ? SAY("l'Ombre d'eau (château)", "Waterblight Ganon (castle)") : SAY("l'Ombre d'eau", "Waterblight Ganon");
    if (!strncmp(n, "Enemy_SiteBoss_Lsword", 21)) return castle ? SAY("l'Ombre de feu (château)", "Fireblight Ganon (castle)") : SAY("l'Ombre de feu", "Fireblight Ganon");
    if (!strncmp(n, "Enemy_SiteBoss_Sword", 20)) return castle ? SAY("l'Ombre de foudre (château)", "Thunderblight Ganon (castle)") : SAY("l'Ombre de foudre", "Thunderblight Ganon");
    if (!strncmp(n, "Enemy_GanonBeast", 16)) return SAY("la Bête Ganon", "Dark Beast Ganon");
    if (!strncmp(n, "Enemy_Ganon", 11)) return "Ganon";
    return SAY("un boss", "a boss");
}
// This game's own progress: the Blight of a Divine Beast already dead here (Die_PGanon*): its fight cannot be joined
static const char *inv_die_flag(const char *n) {
    if (strstr(n, "_Castle")) return NULL;
    if (!strncmp(n, "Enemy_SiteBoss_Bow", 18)) return "Die_PGanonWind";
    if (!strncmp(n, "Enemy_SiteBoss_Spear", 20)) return "Die_PGanonWater";
    if (!strncmp(n, "Enemy_SiteBoss_Lsword", 21)) return "Die_PGanonFire";
    if (!strncmp(n, "Enemy_SiteBoss_Sword", 20)) return "Die_PGanonElectric";
    return NULL;
}
// How far from the boss a player still fights it: the Dark Beast is shot from across its field (s9-ganon: hits from 130 m)
static float inv_near(const char *n) { return !strncmp(n, "Enemy_GanonBeast", 16) ? INV_NEAR_BEAST : INV_NEAR; }
static bool inv_name_ok(const char *n, size_t cap) {
    size_t i = 0;
    for (; i < cap && n[i]; i++)
        if (!((n[i] >= 'A' && n[i] <= 'Z') || (n[i] >= 'a' && n[i] <= 'z') || (n[i] >= '0' && n[i] <= '9') || n[i] == '_'))
            return false;
    return i > 0 && i < cap && shared_boss_name(n);
}
static void inv_say(uint64_t now, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(invs.say, sizeof invs.say, fmt, ap);
    va_end(ap);
    invs.say_until_ns = now + INV_SAY_NS;
    LOG("[coop] invite: %s\n", invs.say);
}
// (lock held) the fight with this hash, or a free / the oldest slot for it
static InvFight *inv_slot(uint32_t hash, bool make) {
    int free_i = -1, old_i = 0;
    for (int i = 0; i < INV_MAX; i++) {
        if (inv[i].used && inv[i].hash == hash) return &inv[i];
        if (!inv[i].used && free_i < 0) free_i = i;
        if (inv[i].last_ns < inv[old_i].last_ns) old_i = i;
    }
    if (!make) return NULL;
    InvFight *f = &inv[free_i >= 0 ? free_i : old_i];
    memset(f, 0, sizeof *f);
    f->used = true, f->hash = hash, f->initiator = -1, f->owner = -1;
    return f;
}
static uint32_t inv_live_mask(const InvFight *f, uint64_t now) {
    uint32_t m = 0;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++)
        if (f->seen_ns[p] && now - f->seen_ns[p] < INV_FRESH_NS) m |= 1u << p;
    return m;
}
// (lock held) fold one participant's view in. Initiator: the one whose fight started first (ties: lower id).
static void inv_fold(InvFight *f, int from, const InvWire *w, uint64_t now) {
    uint64_t start = now - (uint64_t)w->age_ms * 1000000ull;
    int ini = w->initiator < COOP_MAX_PLAYERS ? w->initiator : from;
    if (f->initiator < 0 || start + 3000000000ull < f->start_ns ||
        (start < f->start_ns + 3000000000ull && f->start_ns < start + 3000000000ull && ini < f->initiator)) {
        if (f->initiator != ini && f->initiator >= 0)
            LOG("[coop] invite: %s %u: started first by player %d (was %d)\n", f->name, f->hash, ini, f->initiator);
        f->initiator = ini;
        if (!f->start_ns || start < f->start_ns) f->start_ns = start;
    }
    if (w->owner < COOP_MAX_PLAYERS) f->owner = w->owner;
    snprintf(f->name, sizeof f->name, "%s", w->name);
    f->area = w->area;
    if (w->base > 1) f->base = w->base;
    if (!f->life || w->life < f->life || now - f->last_ns > INV_FRESH_NS) f->life = w->life;  // (the lowest view)
    f->seen_ns[from] = now;
    f->last_ns = now;
}

// (gate.inc world_event_from, through seamless_event) a participant's message
static void invite_ev(const uint8_t *data, int len, int origin) {
    if (!invite_on()) return;
    InvWire w;
    if (len != (int)sizeof w || origin < 0 || origin >= COOP_MAX_PLAYERS || origin == inv_me()) return;
    memcpy(&w, data, sizeof w);
    w.name[sizeof w.name - 1] = 0;
    // (never trusted as is: our version, a known kind, a boss name, a life that makes sense)
    if (w.ver != INV_VER || (w.op != INV_OP_LIVE && w.op != INV_OP_END) || !inv_name_ok(w.name, sizeof w.name) ||
        w.base < 2 || w.base > 100000 || w.life < 0 || w.life > w.base || w.age_ms > 6u * 3600u * 1000u) {
        static uint64_t said;
        uint64_t now = plat_now_ns();
        if (now - said > 5000000000ull)
            said = now, LOG("[coop] invite: message refused from player %d (ver %u op %u '%.40s' life %d/%d)\n", origin,
                            w.ver, w.op, w.name, w.life, w.base);
        return;
    }
    uint64_t now = plat_now_ns();
    pthread_mutex_lock(&inv_lock);
    InvFight *f = inv_slot(w.hash, w.op == INV_OP_LIVE);
    if (f) {
        bool fresh = !f->last_ns;
        if (w.op == INV_OP_END) {
            if (!f->ended) LOG("[coop] invite: %s %u ended (player %d)\n", w.name, w.hash, origin);
            f->ended = true, f->end_ns = now, f->life = 0, f->last_ns = now;
            f->seen_ns[origin] = 0;
        } else if (!f->ended) {
            inv_fold(f, origin, &w, now);
            if (fresh)
                LOG("[coop] invite: %s %u heard from player %d: started by player %d, life %d/%d\n", w.name, w.hash,
                    origin, f->initiator, w.life, w.base);
        }
    }
    pthread_mutex_unlock(&inv_lock);
}

static void inv_send(uint8_t op, const struct Enemy *e, const InvFight *f, uint64_t now) {
    InvWire w = {0};
    char area[64];
    w.ver = INV_VER, w.op = op;
    w.initiator = (uint8_t)(f->initiator >= 0 ? f->initiator : inv_me());
    w.owner = e && e->mine ? (uint8_t)inv_me() : 255;
    w.hash = f->hash, w.area = local_area(area, sizeof area);
    w.life = op == INV_OP_END ? 0 : f->life, w.base = f->base;
    w.age_ms = f->start_ns && now > f->start_ns ? (uint32_t)((now - f->start_ns) / 1000000ull) : 0;
    snprintf(w.name, sizeof w.name, "%s", f->name);
    coop_net_send_event(COOP_EV_SEAMLESS_INVITE, &w, sizeof w);
}

// (beast.inc) metres from our Link to the nearest partner heard of in the last 2 s in our area (1e30: none)
static float inv_partner_dist(void) {
    uint64_t pi = player_info_ptr();
    if (!pi) return 1e30f;
    const float *me = (const float *)(uintptr_t)(pi + 0x88);
    char an[96];
    uint32_t here = local_area(an, sizeof an);
    float best = 1e30f;
    for (int pid = 0; pid < COOP_MAX_PLAYERS; pid++) {
        if (pid == coop_net_my_id()) continue;
        CoopState rs;
        double age = 99;
        coop_net_view(pid);
        bool have = coop_net_get_remote(&rs, &age) && age < 2.0;
        coop_net_view(-1);
        if (have && rs.area == here && dist3(me, rs.pos) < best) best = dist3(me, rs.pos);
    }
    return best;
}
// (story.inc LATEINTRO) our Link has been in a scripted fight for more than `ns` (its boss set up near us)
static bool invite_in_fight_for(uint64_t ns) {
    uint64_t now = plat_now_ns();
    bool yes = false;
    pthread_mutex_lock(&inv_lock);
    for (int i = 0; i < INV_MAX && !yes; i++)
        yes = inv[i].used && inv[i].here && !inv[i].ended && inv[i].start_ns && now - inv[i].start_ns > ns;
    pthread_mutex_unlock(&inv_lock);
    return yes;
}
// (game thread) a join asked here: checked against our own game, then "teleport to partner"
static void inv_join(int k, uint64_t now) {
    pthread_mutex_lock(&inv_lock);
    InvFight f = k >= 0 && k < INV_MAX ? inv[k] : (InvFight){0};
    uint32_t live = f.used ? inv_live_mask(&f, now) : 0;
    if (f.used && k >= 0) inv[k].join_ns = now;
    pthread_mutex_unlock(&inv_lock);
    if (!f.used) { inv_say(now, SAY("Ce combat n'est plus dans la liste", "This fight is no longer in the list")); return; }
    const char *title = inv_boss_title(f.name);
    if (f.ended || f.life <= 0) { inv_say(now, SAY("Le combat contre %s est terminé", "The fight against %s is over"), title); return; }
    if (!live) { inv_say(now, SAY("Plus personne ne combat %s : rien à rejoindre", "Nobody is fighting %s any more: nothing to join"), title); return; }
    if (f.here) { inv_say(now, SAY("Vous êtes déjà dans ce combat", "You are already in this fight")); return; }
    if (f.join_ns && now - f.join_ns < INV_RETRY_NS) { inv_say(now, SAY("Une demande vient d'être faite : patientez", "Already asked: please wait")); return; }
    const char *other = shared_boss_fighting();
    if (other) { inv_say(now, SAY("Vous êtes déjà dans un autre combat (%s)", "You are already in another fight (%s)"), inv_boss_title(other)); return; }
    const char *die = inv_die_flag(f.name);
    if (die && gdt_get_bool(die) == 1) { inv_say(now, SAY("%s est déjà vaincue dans votre partie", "%s is already beaten in your game"), title); return; }
    if (!coop_tpbuddy_enabled()) { inv_say(now, SAY("« Téléportation vers un partenaire » est désactivée (Options > Co-op)", "Teleport to partner is off (Options > Co-op)")); return; }
    int to = f.owner >= 0 && (live >> f.owner & 1) ? f.owner : f.initiator >= 0 && (live >> f.initiator & 1) ? f.initiator : -1;
    for (int p = 0; to < 0 && p < COOP_MAX_PLAYERS; p++)
        if (live >> p & 1) to = p;
    if (to < 0 || to == inv_me()) { inv_say(now, SAY("Aucun participant joignable", "No participant can be reached")); return; }
    bool ok = coop_tpbuddy_request(to);
    char who[COOP_NAME_LEN] = "";
    if (!coop_net_player_name(to, who, sizeof who) || !who[0]) snprintf(who, sizeof who, SAY("Joueur %d", "Player %d"), to + 1);
    if (ok) {
        inv_say(now, SAY("Vers %s contre %s...", "Going to %s, against %s..."), who, title);
        invs.wait_k = k, invs.wait_until_ns = now + 160000000000ull;  // (tpbuddy.inc's far jump gives up at 150 s)
        invs.wait_queued_ns = now + 20000000000ull;  // (not picked up by then: taken back)
    } else {
        inv_say(now, SAY("Téléportation impossible pour l'instant (occupé ou en chargement) : réessayez", "Teleport not possible right now (busy or loading): try again"));
        pthread_mutex_lock(&inv_lock);
        inv[k].join_ns = 0;  // (nothing started: a new try is allowed at once)
        pthread_mutex_unlock(&inv_lock);
    }
}
// (game thread) the result of our join's teleport (tpbuddy.inc): said on the banner; a refusal allows a new try at once
static void inv_join_result(uint64_t now) {
    if (invs.wait_k < 0) return;
    int st = coop_tpbuddy_status(true);
    if (st == TP_QUEUED) {  // (not picked up: our game is paused - a tutorial pop-up, the menu - or busy)
        pthread_mutex_lock(&inv_lock);
        bool over = invs.wait_k < INV_MAX && (!inv[invs.wait_k].used || inv[invs.wait_k].ended);
        pthread_mutex_unlock(&inv_lock);
        if (local_paused()) invs.wait_queued_ns = now + 20000000000ull;  // (asked in the pause menu: it goes when it closes)
        bool late = now >= invs.wait_queued_ns;
        if ((late || over) && coop_tpbuddy_cancel()) {  // (no jump long after the player stopped waiting for it)
            int k = invs.wait_k;
            invs.wait_k = -1;
            LOG("[coop] invite: join %d taken back (%s)\n", k + 1, over ? "the fight ended" : "still not started after 20 s");
            if (over) inv_say(now, SAY("Le combat est terminé : téléportation annulée", "The fight is over: teleport cancelled"));
            else inv_say(now, SAY("Téléportation annulée (occupé : scène ou bulle d'aide) : réessayez depuis le menu Co-op", "Teleport cancelled (busy: scene or help bubble): try again from the Co-op menu"));
            pthread_mutex_lock(&inv_lock);
            if (k >= 0 && k < INV_MAX) inv[k].join_ns = 0;
            pthread_mutex_unlock(&inv_lock);
            return;
        }
    }
    if (st == TP_QUEUED || st == TP_GOING) {
        if (now < invs.wait_until_ns) return;
        st = TP_FAILED;
    }
    if (st == TP_IDLE && now < invs.wait_until_ns) return;  // (not picked up yet)
    int k = invs.wait_k;
    invs.wait_k = -1;
    static const char *const why_fr[] = {
        [TP_NO_PARTNER] = "participant introuvable", [TP_LOADING] = "chargement en cours",
        [TP_ELSEWHERE] = "le participant est dans une autre zone", [TP_NOT_GROUND] = "le participant n'est pas au sol",
        [TP_TOO_CLOSE] = "vous êtes déjà à côté", [TP_COOLDOWN] = "délai entre deux téléportations",
        [TP_BUSY] = "vous êtes occupé (scène, monture, menu...)", [TP_FAILED] = "échec de la téléportation"};
    static const char *const why_en[] = {
        [TP_NO_PARTNER] = "player not found", [TP_LOADING] = "loading",
        [TP_ELSEWHERE] = "the player is in another area", [TP_NOT_GROUND] = "the player is not on the ground",
        [TP_TOO_CLOSE] = "you are already next to them", [TP_COOLDOWN] = "too soon after the last teleport",
        [TP_BUSY] = "you are busy (scene, mount, menu...)", [TP_FAILED] = "the teleport failed"};
    _Static_assert(sizeof why_fr == sizeof why_en, "both languages");
    const char *const *why = say_fr() ? why_fr : why_en;
    if (st == TP_DONE) {
        inv_say(now, SAY("Arrivé : vous participez au combat", "Arrived: you are in the fight"));
        return;
    }
    const char *w = st >= 0 && st < (int)(sizeof why_fr / sizeof *why_fr) && why[st] ? why[st] : SAY("refusée", "refused");
    inv_say(now, SAY("Pas de téléportation (%s) : réessayez depuis le menu Co-op", "No teleport (%s): try again from the Co-op menu"), w);
    pthread_mutex_lock(&inv_lock);
    if (k >= 0 && k < INV_MAX) inv[k].join_ns = 0;
    pthread_mutex_unlock(&inv_lock);
}

static void invite_frame(Cpu *c) {
    (void)c;
    if (!invite_on()) return;
    uint64_t now = plat_now_ns();
    int rj = invs.req_join, ri = invs.req_ignore;
    if (rj) invs.req_join = 0, inv_join(rj - 1, now);
    inv_join_result(now);
    if (ri) {
        invs.req_ignore = 0;
        pthread_mutex_lock(&inv_lock);
        if (ri - 1 < INV_MAX && inv[ri - 1].used) {
            inv[ri - 1].ignored = true;
            LOG("[coop] invite: %s %u ignored here\n", inv[ri - 1].name, inv[ri - 1].hash);
        }
        if (invs.shown == ri - 1) invs.shown = -1;
        pthread_mutex_unlock(&inv_lock);
    }
    // Our own scripted fights: a shared boss set up here, alive, near our Link
    const float *me = (const float *)(uintptr_t)(player_info_ptr() + 0x88);
    bool inw = local_in_world();
    pthread_mutex_lock(&inv_lock);
    for (int i = 0; i < INV_MAX; i++) inv[i].here = false;
    for (int i = 0; inw && i < enemy_count; i++) {
        struct Enemy *e = &enemies[i];
        if (!e->actor || e->spawned || !shared_boss_name(e->name) || e->base <= 1) continue;
        float p[3];
        int32_t life = (int32_t)LD32(e->actor + ENEMY_LIFE);
        // (life 1: a dormant or re-attached copy - Medoh's boss came back with 1/800 after its death scene - and a
        // Blight already dead in this game is no fight)
        const char *die = inv_die_flag(e->name);
        if (life == 1 || (life > 0 && die && gdt_get_bool(die) == 1)) continue;
        // (a boss set up but far away makes no entry: one without news was dropped and made again every frame)
        bool near = life > 0 && actor_dist(e->actor, me, p) <= inv_near(e->name);
        InvFight *f = inv_slot(e->hash, near);
        if (!f) continue;
        if (life <= 0) {
            if (!f->ended && f->base > 1) {
                f->ended = true, f->end_ns = now, f->life = 0, f->last_ns = now;
                inv_send(INV_OP_END, e, f, now);
                LOG("[coop] invite: %s %u: the boss died here: fight ended\n", e->name, e->hash);
            }
            continue;
        }
        if (f->ended || !near) continue;
        if (!f->start_ns) {
            f->start_ns = now;
            snprintf(f->name, sizeof f->name, "%s", e->name);
            uint32_t live = inv_live_mask(f, now);
            if (f->initiator < 0 || !(live >> f->initiator & 1)) f->initiator = inv_me();
            LOG("[coop] invite: %s %u: our scripted fight (started by player %d), life %d/%d\n", e->name, e->hash,
                f->initiator, life, e->base);
        }
        f->here = true, f->noticed = true;
        f->base = e->base, f->life = life, f->last_ns = now, f->seen_ns[inv_me()] = now;
        if (e->mine) f->owner = inv_me();
        if (now - f->sent_ns >= INV_SEND_NS) f->sent_ns = now, inv_send(INV_OP_LIVE, e, f, now);
    }
    // The list: drop old entries; the banner for a new fight we are not in
    for (int i = 0; i < INV_MAX; i++) {
        InvFight *f = &inv[i];
        if (!f->used) continue;
        uint64_t idle = f->ended ? now - f->end_ns : now - f->last_ns;
        if (idle > INV_KEEP_NS) {
            LOG("[coop] invite: %s %u leaves the list (%s)\n", f->name, f->hash, f->ended ? "ended" : "no news");
            memset(f, 0, sizeof *f);
            if (invs.shown == i) invs.shown = -1;
            continue;
        }
        // (not while a scene, a talk or a tutorial runs here: the banner would pass unseen; it waits for the end)
        if (invs.shown < 0 && !f->noticed && !f->ignored && !f->ended && !f->here && inv_live_mask(f, now) && inw &&
            !framepace_in_event() && !shared_boss_fighting()) {
            f->noticed = true;
            invs.shown = i, invs.until_ns = now + INV_NOTICE_NS, invs.hold_ns = 0;
            LOG("[coop] invite: banner: player %d started the fight with %s %u\n", f->initiator, f->name, f->hash);
        }
    }
    int shown = invs.shown;
    bool gone = shown >= 0 && (now >= invs.until_ns || inv[shown].ended || !inv[shown].used || inv[shown].here);
    pthread_mutex_unlock(&inv_lock);
    if (gone) {
        invs.shown = -1, invs.hold_ns = 0;
        return;
    }
    // Hold D-Pad Down while the banner shows: join (not during a rest vote: rest.inc reads the same button)
    if (shown >= 0 && inw && !rest_vote_open()) {
        if (input_buttons_now() & INV_BTN_DOWN) {
            if (!invs.hold_ns) invs.hold_ns = now;
            else if (now - invs.hold_ns >= INV_HOLD_NS) {
                invs.shown = -1, invs.hold_ns = 0;
                inv_join(shown, now);
            }
        } else {
            invs.hold_ns = 0;
        }
    }
}

// (rest.inc rest_hud_publish, when no rest vote or notice is up) our banner
static void invite_hud_fill(CoopRestHud *h, uint64_t now) {
    if (!invite_on()) return;
    if (invs.shown >= 0 && now < invs.until_ns) {
        pthread_mutex_lock(&inv_lock);
        InvFight f = inv[invs.shown];
        pthread_mutex_unlock(&inv_lock);
        if (!f.used) return;
        char who[COOP_NAME_LEN] = "";
        if (f.initiator < 0 || !coop_net_player_name(f.initiator, who, sizeof who) || !who[0])
            snprintf(who, sizeof who, SAY("Joueur %d", "Player %d"), f.initiator + 1);
        int secs = (int)((invs.until_ns - now + 999999999ull) / 1000000000ull);
        h->kind = 1, h->secs = secs;
        if (invs.hold_ns && now > invs.hold_ns) {
            float fr = (float)(now - invs.hold_ns) / (float)INV_HOLD_NS;
            h->hold_frac = fr > 1.0f ? 1.0f : fr;
        }
        // (no em dash: the UI font holds Latin-1 and the translations' own glyphs only)
        snprintf(h->text, sizeof h->text, SAY("Combat scénarisé : « %s a commencé le combat contre %s. » Bas : rejoindre (%ds)", "Story fight: %s started the fight against %s. Down: join (%ds)"),
                 who, inv_boss_title(f.name), secs);
    } else if (now < invs.say_until_ns && invs.say[0]) {
        h->kind = 3;
        snprintf(h->text, sizeof h->text, "%s", invs.say);
    }
}

// `coop fights` / `coop fight join <n>` / `coop fight ignore <n>` (n: the list's number, from 1)
// ---- the co-op menu's "Fights in progress" (coop_invite.h; render thread)
bool coop_invite_enabled(void) { return invite_on() && coop_net_on(); }
int coop_invite_list(CoopFightInfo *out, int max) {
    if (!coop_invite_enabled()) return 0;
    uint64_t now = plat_now_ns();
    int idx[INV_MAX], n = 0;
    pthread_mutex_lock(&inv_lock);
    for (int i = 0; i < INV_MAX; i++)
        if (inv[i].used && !inv[i].ended && inv[i].life > 0 && inv_live_mask(&inv[i], now)) idx[n++] = i;
    for (int a = 1; a < n; a++)  // (oldest first: the rows keep their order while fights come and go)
        for (int b = a; b > 0 && inv[idx[b]].start_ns < inv[idx[b - 1]].start_ns; b--) {
            int t = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = t;
        }
    int m = 0;
    for (int j = 0; j < n && m < max; j++) {
        const InvFight *f = &inv[idx[j]];
        CoopFightInfo *o = &out[m++];
        memset(o, 0, sizeof *o);
        o->slot = idx[j];
        snprintf(o->boss, sizeof o->boss, "%s", inv_boss_title(f->name));
        o->initiator = f->initiator, o->life = f->life, o->base = f->base;
        uint32_t live = inv_live_mask(f, now);
        for (int p = 0; p < COOP_MAX_PLAYERS; p++) o->players += (live >> p) & 1;
        o->here = f->here, o->ignored = f->ignored;
    }
    pthread_mutex_unlock(&inv_lock);
    return m;
}
void coop_invite_join(int slot) { if (slot >= 0 && slot < INV_MAX) invs.req_join = slot + 1; }
void coop_invite_ignore(int slot) { if (slot >= 0 && slot < INV_MAX) invs.req_ignore = slot + 1; }

static void invite_cmd(int argc, char **argv, ControlReply *r) {
    if (argc >= 2 && !strcmp(argv[1], "fights")) {
        uint64_t now = plat_now_ns();
        int n = 0;
        pthread_mutex_lock(&inv_lock);
        for (int i = 0; i < INV_MAX; i++) {
            const InvFight *f = &inv[i];
            if (!f->used) continue;
            n++;
            control_text(r, "%d. %s %u: %s, started by player %d, runner %d, life %d/%d, participants 0x%x%s%s", i + 1,
                         f->name, f->hash, f->ended ? "ended" : "running", f->initiator, f->owner, f->life, f->base,
                         inv_live_mask(f, now), f->here ? ", we are in it" : "", f->ignored ? ", ignored" : "");
            LOG("[coop] invite: list %d. %s %u %s initiator %d runner %d life %d/%d live 0x%x%s%s\n", i + 1, f->name,
                f->hash, f->ended ? "ended" : "running", f->initiator, f->owner, f->life, f->base, inv_live_mask(f, now),
                f->here ? " here" : "", f->ignored ? " ignored" : "");
        }
        pthread_mutex_unlock(&inv_lock);
        control_field_int(r, "fights", n);
        return;
    }
    if (argc == 4 && !strcmp(argv[1], "fight")) {
        int k = atoi(argv[3]);
        if (k < 1 || k > INV_MAX) { control_fail(r, "Usage: coop fight join|ignore <n> (n from `coop fights`)"); return; }
        if (!strcmp(argv[2], "join")) invs.req_join = k;
        else if (!strcmp(argv[2], "ignore")) invs.req_ignore = k;
        else { control_fail(r, "Usage: coop fight join|ignore <n>"); return; }
        control_field_str(r, "queued", argv[2]);
        return;
    }
    control_fail(r, "Usage: coop fights | coop fight join|ignore <n>");
}
