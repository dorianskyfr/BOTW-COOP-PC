// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// BOTW Seamless Coop: durable identities (gap G7 of MIGRATION_AUDIT.md) and the playthrough a journal belongs to.
//
// - Each installation (SAVAGEWIND_DATA_ROOT) has a player id made once, kept in <data root>/seamless/identity.txt:
//   32 hex digits, never the nickname nor the connection slot. A host restart, a crash or a reconnect keeps it.
// - Each save profile has a playthrough id per mode, kept next to its saves: <save root>/seamless/<normal|expert>/
//   playthrough.txt (save root: the profile folder holding save_0, as the achievements count a playthrough). The
//   progress journal lives in that folder too, so Normal and Expert (Master Mode) progress never share a journal, and
//   loading an older slot of the same profile is the same playthrough (no more guessing from flags alone).
// - Players say hello (COOP_EV_SEAMLESS_HELLO) to each new session: id, playthrough, mode, nickname. The players met are
//   kept in <data root>/seamless/roster.tsv (id, last nickname, first / last seen, times met).
// - Two connected players with the same id (a copied data folder): the one in the higher slot makes itself a new id
//   and says hello again; meanwhile the duplicate is logged and its entries are not trusted.
// - A player whose mode is the other one (Normal / Expert): its journal entries are refused (logged once).
#define COOP_EV_SEAMLESS_HELLO 202
typedef struct {
    uint8_t ver, mode, pad[2];  // mode: 0 Normal, 1 Expert, 0xff not known yet
    char uid[SJ_UID_LEN];
    char play[SJ_UID_LEN];
    char name[32];
} SjHello;
_Static_assert(sizeof(SjHello) <= COOP_EVENT_DATA, "seamless hello size");

static struct {
    bool loaded;
    char uid[SJ_UID_LEN];
    char name[32];
    char dir[560];  // <data root>/seamless
} sid;
static SjPeer sid_peer[COOP_MAX_PLAYERS];
static struct {
    char id[SJ_UID_LEN];
    int mode;        // -1: no save loaded yet
    char dir[600];   // <save root>/seamless/<normal|expert>
} splay = {"", -1, ""};

static uint64_t sid_seed(void) {
    volatile int here = 0;
    return plat_now_ns() ^ ((uint64_t)time(NULL) << 20) ^ (uint64_t)(uintptr_t)&here ^ ((uint64_t)getpid() << 40) ^
           (uint64_t)clock();
}

static void sid_clean_name(char *out, size_t cap, const char *in) {
    size_t n = 0;
    for (; in && *in && n + 1 < cap; in++)
        if ((unsigned char)*in >= 0x20 && *in != '\t' && *in != 0x7f) out[n++] = *in;
    out[n] = 0;
    if (!n) snprintf(out, cap, "Joueur");
}

static void sid_wait_ms(int ms) { nanosleep(&(struct timespec){0, ms * 1000000L}, NULL); }
static void sid_write(void) {
    char p[620], text[200];
    snprintf(p, sizeof p, "%s/identity.txt", sid.dir);
    int n = snprintf(text, sizeof text, "# BOTW Seamless Coop: this installation's player id. Keep it; do not copy it to another PC.\nuid=%s\n",
                     sid.uid);
    if (!sk_write(p, text, (size_t)n)) LOG("[seamless] identity: could NOT write %s: tried again until it works\n", p);
}

static void sid_load(void) {
    if (sid.loaded) return;
    sid.loaded = true;
    const char *root = getenv("SAVAGEWIND_DATA_ROOT");
    snprintf(sid.dir, sizeof sid.dir, "%s/seamless", root && *root ? root : ".");
    mkdir(sid.dir, 0755);
    sid_clean_name(sid.name, sizeof sid.name, sw_text(NAME));
    char p[620];
    snprintf(p, sizeof p, "%s/identity.txt", sid.dir);
    int got = ss_id_file(p, "uid", sid.uid, sid_wait_ms);
    if (sid.uid[0]) {
        LOG("[seamless] identity: %s (%s)\n", sid.uid, sid.name);
        return;
    }
    sj_uid_make(sid_seed(), crc_of(sid.dir) ^ ((uint64_t)crc_of(sid.name) << 32), sid.uid);
    if (got == SS_ID_HELD) {  // (the real id is in there: not written over, used again at the next start)
        LOG("[seamless] identity: %s cannot be read now: a passing id for this session (%s)\n", p, sid.name);
        return;
    }
    sid_write();
    LOG("[seamless] identity: new player id %s (%s)%s\n", sid.uid, sid.name,
        got == SS_ID_BAD ? " (the file held none: kept as .damaged)" : "");
}

// ---- the roster file: the players met (bounded; rewritten whole)
#define SID_ROSTER_MAX 64
static struct SidMet {
    char uid[SJ_UID_LEN];
    char name[32];
    long long first, last;
    int times;
} sid_met[SID_ROSTER_MAX];
static int sid_met_n = -1;
static void sid_roster_load(void) {
    if (sid_met_n >= 0) return;
    sid_met_n = 0;
    char p[620], line[200];
    snprintf(p, sizeof p, "%s/roster.tsv", sid.dir);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f) && sid_met_n < SID_ROSTER_MAX) {
        struct SidMet m = {0};
        char uid[40] = "", name[40] = "";
        if (sscanf(line, "%39[^\t]\t%39[^\t]\t%lld\t%lld\t%d", uid, name, &m.first, &m.last, &m.times) != 5 ||
            !sj_uid_ok(uid))
            continue;
        snprintf(m.uid, sizeof m.uid, "%s", uid);
        snprintf(m.name, sizeof m.name, "%s", name);
        sid_met[sid_met_n++] = m;
    }
    fclose(f);
}
static void sid_roster_met(const char *uid, const char *name) {
    sid_roster_load();
    long long now = (long long)time(NULL);
    int k = 0;
    while (k < sid_met_n && strcmp(sid_met[k].uid, uid)) k++;
    if (k == sid_met_n) {
        if (sid_met_n == SID_ROSTER_MAX) {  // (full: the one met longest ago makes room)
            int old = 0;
            for (int i = 1; i < sid_met_n; i++)
                if (sid_met[i].last < sid_met[old].last) old = i;
            k = old;
        } else k = sid_met_n++;
        memset(&sid_met[k], 0, sizeof sid_met[k]);
        snprintf(sid_met[k].uid, sizeof sid_met[k].uid, "%s", uid);
        sid_met[k].first = now;
    }
    snprintf(sid_met[k].name, sizeof sid_met[k].name, "%s", name);
    sid_met[k].last = now, sid_met[k].times++;
    char p[620];
    static char all[SID_ROSTER_MAX * 160];
    size_t n = 0;
    snprintf(p, sizeof p, "%s/roster.tsv", sid.dir);
    for (int i = 0; i < sid_met_n; i++)
        n += (size_t)snprintf(all + n, sizeof all - n, "%s\t%s\t%lld\t%lld\t%d\n", sid_met[i].uid, sid_met[i].name,
                              sid_met[i].first, sid_met[i].last, sid_met[i].times);
    if (!sk_write(p, all, n)) LOG("[seamless] roster: could NOT write %s: tried again until it works\n", p);
}

// ---- the playthrough: chosen when a save is placed (its mode is known then)
static int seamless_mode_now(void) {
    int v = gdt_get_bool("AoC_HardMode_Enabled");
    return v < 0 ? 0 : v;  // (no such flag: a game without the DLC flags: Normal)
}
// Returns true when the playthrough changed (another profile, or the other mode).
static bool splay_select(void) {
    sid_load();
    int mode = seamless_mode_now();
    const char *root = sp_session_save_dir();
    char dir[600];
    snprintf(dir, sizeof dir, "%s/seamless", root && *root ? root : sid.dir);
    mkdir(dir, 0755);
    snprintf(dir + strlen(dir), sizeof dir - strlen(dir), "/%s", mode == 1 ? "expert" : "normal");
    if (splay.mode == mode && !strcmp(splay.dir, dir) && splay.id[0]) return false;
    mkdir(dir, 0755);
    splay.mode = mode;
    snprintf(splay.dir, sizeof splay.dir, "%s", dir);
    splay.id[0] = 0;
    char p[640];
    snprintf(p, sizeof p, "%s/playthrough.txt", dir);
    int got = ss_id_file(p, "playthrough", splay.id, sid_wait_ms);
    if (!splay.id[0]) {
        sj_uid_make(sid_seed(), crc_of(dir), splay.id);
        char text[400];
        int n = snprintf(text, sizeof text,
                         "# BOTW Seamless Coop: the playthrough of this save profile (%s)\nplaythrough=%s\nmode=%s\n"
                         "created_by=%s\ncreated=%lld\n",
                         mode == 1 ? "Expert" : "Normal", splay.id, mode == 1 ? "expert" : "normal", sid.uid, (long long)time(NULL));
        if (got == SS_ID_HELD) LOG("[seamless] playthrough: %s cannot be read now: not written over\n", p);
        else if (!sk_write(p, text, (size_t)n)) LOG("[seamless] playthrough: could NOT write %s: tried again until it works\n", p);
        LOG("[seamless] playthrough: new id %s (%s) in %s\n", splay.id, mode == 1 ? "Expert" : "Normal", dir);
    } else
        LOG("[seamless] playthrough: %s (%s)\n", splay.id, mode == 1 ? "Expert" : "Normal");
    return true;
}

// ---- hello
static bool sid_hello_to(int p) {  // p < 0: everyone
    sid_load();
    SjHello h;
    memset(&h, 0, sizeof h);
    h.ver = 1, h.mode = splay.mode < 0 ? 0xff : (uint8_t)splay.mode;
    snprintf(h.uid, sizeof h.uid, "%s", sid.uid);
    snprintf(h.play, sizeof h.play, "%s", splay.id);
    snprintf(h.name, sizeof h.name, "%s", sid.name);
    return p < 0 ? coop_net_send_event(COOP_EV_SEAMLESS_HELLO, &h, sizeof h)
                 : coop_net_send_event_to(p, COOP_EV_SEAMLESS_HELLO, &h, sizeof h);
}

static void sid_hello_rx(const uint8_t *data, int len, int origin) {
    if (len != (int)sizeof(SjHello) || origin < 0 || origin >= COOP_MAX_PLAYERS) return;
    SjHello h;
    memcpy(&h, data, sizeof h);
    h.uid[SJ_UID_LEN - 1] = h.play[SJ_UID_LEN - 1] = h.name[sizeof h.name - 1] = 0;
    if (!sj_uid_ok(h.uid)) {
        LOG("[seamless] hello from player %d refused: not an id\n", origin);
        return;
    }
    sid_load();
    SjPeer *pe = &sid_peer[origin];
    bool fresh = strcmp(pe->uid, h.uid) != 0 || pe->session != coop_net_player_session(origin);
    // (they loaded a save of another playthrough or mode in the same session: it lacks what we sent for the other one)
    if (!fresh && pe->play[0] && sj_uid_ok(h.play) && strcmp(pe->play, h.play)) sj_catchup_again(origin);
    int chk = sj_id_check(sid_peer, COOP_MAX_PLAYERS, origin, h.uid, sid.uid);
    snprintf(pe->uid, sizeof pe->uid, "%s", h.uid);
    snprintf(pe->play, sizeof pe->play, "%s", sj_uid_ok(h.play) ? h.play : "");
    sid_clean_name(pe->name, sizeof pe->name, h.name);
    pe->session = coop_net_player_session(origin);
    pe->mode = h.mode == 0xff ? -1 : (int8_t)(h.mode ? 1 : 0);
    pe->dup = chk != SJ_ID_OK;
    if (chk == SJ_ID_DUP_MINE) {
        int me = coop_net_my_id();
        LOG("[seamless] identity: player %d (%s) has OUR id %s (a copied data folder?)%s\n", origin, pe->name, h.uid,
            me > origin ? ": we are the later slot, we make a new id" : ": they make a new one");
        if (me > origin) {
            char old[SJ_UID_LEN];
            snprintf(old, sizeof old, "%s", sid.uid);
            sj_uid_make(sid_seed() ^ 0x5eed, crc_of(old), sid.uid);
            sid_write();
            LOG("[seamless] identity: new player id %s (was %s)\n", sid.uid, old);
            sid_hello_to(-1);
        }
        return;
    }
    if (chk == SJ_ID_DUP_OTHER) {
        // (2026-12-20, test g4-rudania1: a player restarted and came back in a new slot while its old slot was still
        // listed until its 30 s timeout.) The latest hello holds the id: the other slot (a stale session, or a copy of
        // the same data folder) is the one not trusted any more.
        pe->dup = false;
        for (int k = 0; k < COOP_MAX_PLAYERS; k++)
            if (k != origin && !strcmp(sid_peer[k].uid, h.uid) && sid_peer[k].session) {
                sid_peer[k].dup = true;
                LOG("[seamless] identity: player %d (%s) is %s, as player %d was: a reconnect in a new slot (or a "
                    "copy): player %d's entries are not trusted any more\n", origin, pe->name, h.uid, k, k);
            }
    }
    // (between two guests: what a guest tells the host reaches the others there, not who joins later. They hear it from
    // us in answer; once in 5 s, so two games do not answer each other for ever)
    static uint64_t told_ns[COOP_MAX_PLAYERS];
    uint64_t now = plat_now_ns();
    if (origin && !coop_net_is_host() && (!told_ns[origin] || now - told_ns[origin] > 5000000000ull) && sid_hello_to(origin))
        told_ns[origin] = now;
    if (fresh) {
        sid_roster_met(h.uid, pe->name);
        LOG("[seamless] player %d is %s (%s), playthrough %s, %s\n", origin, h.uid, pe->name,
            pe->play[0] ? pe->play : "(no save yet)", pe->mode < 0 ? "mode not known yet" : pe->mode ? "Expert" : "Normal");
    }
    if (pe->mode >= 0 && splay.mode >= 0 && !sj_mode_compatible(splay.mode, pe->mode))
        LOG("[seamless] player %d (%s) plays in %s, we play in %s: progress is NOT shared between the two modes\n",
            origin, pe->name, pe->mode ? "Expert" : "Normal", splay.mode ? "Expert" : "Normal");
}

// The durable id of the player in a slot ("" : not known), and whether its progress may be taken here.
static const char *sid_uid_of(int slot) {
    if (slot == coop_net_my_id()) return sid.uid;
    if (slot < 0 || slot >= COOP_MAX_PLAYERS || !sid_peer[slot].uid[0] ||
        sid_peer[slot].session != coop_net_player_session(slot))
        return "";
    return sid_peer[slot].uid;
}
static const char *sid_play_of(int slot) { return sid_uid_of(slot)[0] && slot != coop_net_my_id() ? sid_peer[slot].play : ""; }  // ("": not known)
static bool sid_known(int slot) {  // its hello came in this very session
    return slot >= 0 && slot < COOP_MAX_PLAYERS && sid_peer[slot].uid[0] && sid_peer[slot].session &&
           sid_peer[slot].session == coop_net_player_session(slot);
}
static bool sid_trusted(int slot) {
    if (slot < 0 || slot >= COOP_MAX_PLAYERS || slot == coop_net_my_id()) return true;
    const SjPeer *pe = &sid_peer[slot];
    if (pe->dup && pe->session == coop_net_player_session(slot)) return false;
    return sj_mode_compatible(splay.mode, pe->uid[0] && pe->session == coop_net_player_session(slot) ? pe->mode : -1);
}
