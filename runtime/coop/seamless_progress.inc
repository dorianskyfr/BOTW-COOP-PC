// Part of runtime/coop.c (included there, same translation unit, after hostsave.inc).
// BOTW Seamless Coop: collective progression (gaps G1, G2, G3 of MIGRATION_AUDIT.md).
//
// Upstream shares a quest step live, as it happens: EV_WORLD names the flag and EV_ITEMs carry what it gave. A player
// who was not connected then never gets it ("Steps done while not connected are not caught up", world.inc). This
// module keeps every quest / story step of this world in a journal file (seamless_journal.h), and:
//   1. records our own steps and the partners' steps taken here, with their items;
//   2. sends the whole journal to each player who joins or comes back (a new session id): the receiver applies the
//      steps it lacks, in their order, with their items (catch-up), and only once (a step on here already: no item);
//   3. plays collective steps (seamless_steps.inc): a quest action that writes several flags at once is applied whole
//      (its flags set and cleared, the steps it needs first), and an item handed to an NPC leaves every pouch;
//   4. after loading an older save of the same playthrough, sets the steps it lacks again, with their items (the
//      save is older than them, so it holds neither) and without the items they handed over;
//   5. lifts upstream's distance rule for progress (gate.inc global_prog: as with "Shared progression").
// Flags are set with the game's own GameDataMgr setBool (gdt_set_bool), items with the pouch's own add / remove.
// SAVAGEWIND_COOP_SEAMLESS_PROGRESS=0: off (upstream behaviour).
#include "seamless_journal.h"
#include "seamless_store.h"
#include "seamless_keep.h"
#include "seamless_given.h"
static CrBare cr_bare;  // (CRASHKEEP) steps this load set again from our journal without their reward
static CrSave cr_save;  // (SAVEAFTER)
#include "seamless_steps.inc"

#define COOP_EV_SEAMLESS_ENTRY 200  // SjWireEntry: a journal entry (live step or catch-up)
#define COOP_EV_SEAMLESS_ITEM 201   // SjWireItem: an item of the entry just before it from the same player
typedef struct {
    uint8_t kind, n_items, catchup, pad;
    char flag[SJ_FLAG_LEN];
    uint8_t who[16];  // (G7) the durable id of the player who did it, binary (all zero: not known)
} SjWireEntry;
static void sj_who_pack(uint8_t out[16], const char *uid) {
    memset(out, 0, 16);
    if (!sj_uid_ok(uid)) return;
    for (int i = 0; i < 16; i++) {
        unsigned v = 0;
        sscanf(uid + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}
static void sj_who_unpack(const uint8_t in[16], char out[SJ_UID_LEN]) {
    bool any = false;
    for (int i = 0; i < 16; i++) any |= in[i] != 0;
    out[0] = 0;
    if (!any) return;
    for (int i = 0; i < 16; i++) snprintf(out + 2 * i, SJ_UID_LEN - 2 * i, "%02x", in[i]);
}
typedef struct {
    int32_t count;
    char name[SJ_ITEM_LEN];
} SjWireItem;
_Static_assert(sizeof(SjWireEntry) <= COOP_EVENT_DATA && sizeof(SjWireItem) <= COOP_EVENT_DATA, "seamless sizes");

static SjJournal sj;
static char sj_path[640];  // "" until a save is placed (the playthrough, and so the journal, is known then)

static uint32_t sj_crc(const char *s) { return crc_of(s); }

static bool seamless_prog_on(void) {
    static int on = -1;
    return sw_on_c(SEAMLESS_PROGRESS, &on);
}
// Free co-op: each player's story is their own, but only the host's save is made with theirs. Our own steps are still
// written down, so that a death gives them back; nothing of it is sent or taken (seen 2026-12-25: what was picked up since
// the save was lost at a death in this mode).
static bool sj_own_on(void) { return !seamless_prog_on() && ownstory_on(); }

static void sj_catchup_again(int p);
#include "seamless_identity.inc"

#include "../coop_ownflags.h"
// Progress the journal keeps besides the quest lists: a Divine Beast freed (its rewards: seamless_rewards.inc), a tower.
// (WORLDSHARE) A chest or a Korok, with a bag for each player: in the journal with what it gave. Before, a partner more than
// a few dozen metres away, or gone for a moment, had to come and open it again. (With unique loot, a shared inventory or
// each their own story, their own rules.) SAVAGEWIND_COOP_WORLDSHARE=0: near players only, as before.
#include "seamless_worldflag.h"
static bool seamless_money_on(void) {
    return seamless_prog_on() && foundrupees_on() && !enemyloot_on() && !shared_inv_on() && !ownstory_on();
}
static bool seamless_world_flag(const char *f) {
    static int on = -1;
    if (sw_placed_rupee(f)) return seamless_money_on() && sw_flag_object(f) != 0;
    return sw_world_flag(f) && sw_on_c(WORLDSHARE, &on) && seamless_prog_on() && !enemyloot_on() && !shared_inv_on() && !ownstory_on();
}
// (SHRINESHARE) The shrines, one orb for each player: finished, open to travel to, and their place on the map, for who is far
// away or gone too. Before, who was gone had to do them again, and a far shrine gave its orb but no travel point. (Shared
// progression has its own way.) SAVAGEWIND_COOP_SHRINESHARE=0: as before.
static int seamless_shrine_flag(const char *f, int *num) {
    static int on = -1;
    int kind = sw_shrine_flag(f, num);
    if (sw_training_reward(f)) return 0;
    return kind && sw_on_c(SHRINESHARE, &on) && seamless_prog_on() && !shared_prog_on() && !shared_inv_on() && !ownstory_on() ? kind : 0;
}
// (PASSAGES) A wall broken, ice melted, a blue lantern lit: for every player, at any distance, and for who is away.
#include "seamless_passage.h"
static bool passages_on(void);  // (seamless_passage.inc)
static void passages_forget(void);
static bool passage_want(const char *flag);
static void passage_frame(Cpu *c, uint64_t now);
static void pass_ev(const uint8_t *data, int len, int origin);
static void sdragon_ev(const uint8_t *data, int len, int origin);  // (dragon.inc)
static void baglog_ev(const uint8_t *data, int len, int origin);  // (seamless_baglog.inc)
static bool seamless_passage_flag(const char *f) {
    int kind = pass_flag(f, NULL, NULL);
    return (kind == PASS_KEEP || kind == PASS_LAMP) && seamless_prog_on() && passages_on();
}
// (PICSHARE) An entry of the Hyrule Compendium: everyone's (seamless_meet.h). SAVAGEWIND_COOP_PICSHARE=0: each their own.
static bool seamless_picture_flag(const char *f) {
    static int on = -1;
    return !strncmp(f, SPB_FLAG, sizeof SPB_FLAG - 1) && sw_on_c(PICSHARE, &on) && seamless_prog_on() && !ownstory_on() && spb_find(f) >= 0;
}
static bool seamless_story_flag(const char *f) {
    if (seamless_picture_flag(f)) return true;
    if (sw_training_reward(f)) return false;
    if (seamless_passage_flag(f)) return true;
    if (seamless_world_flag(f) || seamless_shrine_flag(f, NULL)) return true;
    if (seamless_flag_own(f)) return false;  // (an old journal's entry: each game keeps its own)
    return far_quest_flag(f) || !strncmp(f, "Clear_Remains", 13) || own_tower_flag(f) ||
           !strcmp(f, "IsPlayed_Demo147_0");  // (G5 victory)
}
static bool seamless_ending_entry(const char *flag);  // (seamless_ending.inc)
static void seamless_ending_owed(const char *why);

static void sj_catchup_restart(void);
static void sj_restore_again(void);
static void sj_restores_forget(void);
static bool sj_unread;    // the file is there but could not be read: lines may be added, never the whole file written
static bool sj_unsaved;   // an entry could not be added: the whole file is to be written again
static uint64_t sj_file_next_ns;
static SkFlush sj_flush;   // the lines added since the file was last written out to the disk (seamless_keep.h)
// The journal in memory is about to be replaced: what its file may still lack is written now, or kept until it can be.
static void sj_journal_leave(const char *file) {
    if (!sj_path[0] || !sj.n || !(sj_unread || sj_unsaved || sk_flush_pending(&sj_flush))) return;
    if (!sk_journal(file, &sj, sj_crc)) LOG("[seamless] progress journal: no memory to keep %s\n", file);
    int left = sk_turn(sj_crc);
    LOG("[seamless] progress journal: the one left (%d entries) %s\n", sj.n,
        left ? "could NOT be written yet: tried again until it works" : "written out first");
}
// Opens the journal of the playthrough just placed (splay_select): <save root>/seamless/<mode>/journal.tsv.
static void sj_seed_forget(void);
static void sj_journal_open(void) {
    if (sj_path[0]) passages_forget();  // (what was open in the game left says nothing of this one)
    sj_journal_leave(sj_path);
    sj_restores_forget();
    memset(&sj, 0, sizeof sj);
    sj_seed_forget();
    sj_unread = sj_unsaved = sj_flush.owed = false;
    snprintf(sj_path, sizeof sj_path, "%s/journal.tsv", splay.dir);
    SsRead r;
    bool ok = ss_journal_open(&sj, sj_path, sj_crc, &r);
    if (!r.found && !r.unreadable && splay.mode == 0) {
        // (a journal from before G7, one per data root: it becomes this Normal playthrough's, once)
        char legacy[620];
        snprintf(legacy, sizeof legacy, "%s/journal.tsv", sid.dir);
        if (rename(legacy, sj_path) == 0) {
            LOG("[seamless] progress journal: the old journal (%s) is now this playthrough's\n", legacy);
            ok = ss_journal_open(&sj, sj_path, sj_crc, &r);
        }
    }
    sj_catchup_restart();
    if (r.unreadable) sj_unread = true, LOG("[seamless] progress journal: %s cannot be read now: tried again\n", sj_path);
    else if (!r.found) LOG("[seamless] progress journal: new (%s)\n", sj_path);
    else LOG("[seamless] progress journal: %d entries from %d lines (%d unreadable%s)%s\n", sj.n, r.lines, r.bad,
             r.cut ? ", the last one cut" : "", !r.bad && !r.cut ? "" : ok ? ": repaired, the old file kept as .damaged"
                                                                             : ": could NOT be repaired yet");
    if (!ok && !r.unreadable) sj_unsaved = true;
    if (sk_reopen(sj_path, &sj, sj_crc)) {
        sj_unsaved = true;
        LOG("[seamless] progress journal: with the entries its file did not take before: %d\n", sj.n);
    }
}

static int sj_held[1600], sj_held_n;  // (sj_seed_frame: lines written together at its end, in one go)
static bool sj_hold;
static void sj_file_append(int k) {
    if (!sj_path[0] || k < 0 || k >= sj.n) return;
    if (sj_hold && sj_held_n < (int)(sizeof sj_held / sizeof *sj_held)) { sj_held[sj_held_n++] = k; return; }
    if (!sj_unsaved && ss_journal_append(sj_path, &sj.e[k], sj_crc)) {
        sj_flush.owed = true;
        return;
    }
    if (!sj_unsaved) LOG("[seamless] progress journal: could NOT write %s: tried again until it works\n", sj_path);
    sj_unsaved = true;
}
static void *sj_flush_thread(void *f) {  // (writing out to the disk may take long: not on the game thread)
    sk_flush_run(f, plat_file_flush);
    return NULL;
}
static void sj_file_frame(uint64_t now) {
    if (now < sj_file_next_ns) return;
    static bool said;
    int was = sk_flush_result(&sj_flush, sj_path);
    if (was == SK_FAILED) {
        if (!said) LOG("[seamless] progress journal: not written out to the disk yet: tried again until it works\n");
        said = true, sj_file_next_ns = now + 5000000000ull;
        return;
    }
    if (was == SK_DONE && said) said = false, LOG("[seamless] progress journal: written out to the disk at last\n");
    if (was == SK_GONE) sj_unsaved = true, LOG("[seamless] progress journal: %s is gone: written again\n", sj_path);
    if (sk_first) {
        int left = sk_turn(sj_crc);
        sj_file_next_ns = now + 5000000000ull;
        if (!left) LOG("[seamless] files that could not be written before: all written now\n");
    }
    if (!sj_path[0] || was == SK_BUSY || !(sj_unread || sj_unsaved || sj_flush.owed)) return;
    sj_file_next_ns = now + (sj_unread || sj_unsaved ? 5000000000ull : 1000000000ull);
    if (sj_unread) {
        int had = sj.n;
        SsRead r = ss_journal_read(&sj, sj_path, sj_crc);
        if (r.unreadable) return;
        sj_unread = false, sj_unsaved |= r.bad || r.cut;
        if (sj.n != had) sj_catchup_restart(), sj_restore_again();
        LOG("[seamless] progress journal: read at last: %d entries\n", sj.n);
    }
    if (sj_unsaved) {
        if (!ss_journal_write(sj_path, &sj, sj_crc)) return;
        sj_unsaved = sj_flush.owed = false;
        LOG("[seamless] progress journal: written again whole (%d entries)\n", sj.n);
        return;
    }
    pthread_t t;
    sk_flush_begin(&sj_flush, sj_path);
    if (pthread_create(&t, NULL, sj_flush_thread, &sj_flush)) {
        __atomic_store_n(&sj_flush.state, SK_FAILED, __ATOMIC_RELEASE);
        return;
    }
    pthread_detach(t);
}

// Records an entry (and its items) and writes it to the file when it is new or gained items.
static int sj_record_who(uint8_t kind, const char *flag, const SjItem *items, int n, int origin, const char *who) {
    if (!sj_path[0]) return -1;  // (no save placed yet: no playthrough)
    int before = -1, k0 = sj_find(&sj, flag, sj_crc);
    if (k0 >= 0) before = sj.e[k0].n_items;
    bool added;
    int k = sj_add(&sj, kind, flag, items, n, origin, (int64_t)time(NULL), sj_crc, &added);
    static bool said;
    if (k < 0 && sj.n >= SJ_MAX && !said) said = true, LOG("[seamless] progress journal: FULL (%d entries)\n", sj.n);
    if (k >= 0 && added) sj_set_who(&sj, k, who && who[0] ? who : sid_uid_of(origin));
    if (k >= 0 && (added || sj.e[k].n_items != before)) sj_file_append(k);
    return k;
}
static int sj_record(uint8_t kind, const char *flag, const SjItem *items, int n, int origin) {
    return sj_record_who(kind, flag, items, n, origin, NULL);
}

// ---- hooks called by upstream code (gate.inc)
// Our own step (acq_send / a same-tick flag): flag and what reached our pouch with it.
static void seamless_note_local(const char *flag, uint32_t hashid, const EvItem *items, int n, int32_t rupees) {
    if (!(seamless_prog_on() || sj_own_on()) || !seamless_story_flag(flag)) return;
    bool world = seamless_world_flag(flag);
    if (hashid && !world) return;
    // (a small key counts only in its shrine; what a challenge gives goes with it; without its item it is not told yet)
    if (world && ((acq.keys > 0 && !sw_placed_rupee(flag)) || trial_on() || (n <= 0 && rupees <= 0))) return;
    if (seamless_shrine_flag(flag, NULL)) {
        SjItem orb = {.name = "Obj_DungeonClearSeal", .count = 1};
        char name[32];
        bool got = false;
        for (int i = 0; i < n; i++) got |= !strcmp(items[i].name, orb.name);
        int what = sw_shrine_entry(flag, got, name);
        if (what && sj_record(SJ_KIND_FLAG, name, &orb, what == 2, coop_net_my_id()) >= 0)
            LOG("[seamless] journal: %s (ours%s)\n", name, what == 2 ? ", with its orb" : "");
        if (!what) LOG("[seamless] journal: %s NOT in it: no orb came with it here\n", flag);
        return;
    }
    SjItem it[SJ_ITEMS];
    int m = 0;
    for (int i = 0; i < n && m < SJ_ITEMS; i++) {
        struct WBonus b[WB_MAX];
        EvItem e = items[i];
        int bn = wb_unpack(e.name, sizeof e.name, b);
        sw_name_bonus(it[m].name, sizeof it[m].name, e.name, bn > 0 ? b[0].kind : 0, bn > 0 ? b[0].value : 0);
        it[m++].count = e.count;
    }
    if (rupees > 0 && m < SJ_ITEMS && foundrupees_on()) {  // (a quest paid in rupees: who was away gets them too)
        snprintf(it[m].name, sizeof it[m].name, "%s", FOUND_RUPEE_NAME);
        it[m++].count = rupees > 999 ? 999 : rupees;
    }
    if (sj_record(SJ_KIND_FLAG, flag, it, m, coop_net_my_id()) >= 0)
        LOG("[seamless] journal: %s (ours, %d item kinds)\n", flag, m);
}
// A partner's step taken here (world_event set the flag): its items follow (seamless_note_peer_item).
static struct { int k; uint64_t at_ns; } sj_peer_last[8] = {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0},
                                                         {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}};
static void seamless_note_peer(const char *flag, uint32_t hashid, int origin) {
    sj_peer_last[origin & 7].k = -1;  // (a chest opened right after a step: its item is not the step's reward)
    if (!seamless_prog_on() || hashid || !seamless_story_flag(flag) || !sid_trusted(origin)) return;
    int k = sj_record(SJ_KIND_FLAG, flag, NULL, 0, origin);
    sj_peer_last[origin & 7].k = k, sj_peer_last[origin & 7].at_ns = plat_now_ns();
}
static void seamless_note_peer_bonus(const char *name, int32_t count, int origin, const struct WBonus *b) {
    if (!seamless_prog_on()) return;
    int o = origin & 7, k = sj_peer_last[o].k;
    if (k < 0 || k >= sj.n || plat_now_ns() - sj_peer_last[o].at_ns > 15000000000ull) return;
    SjItem it;
    sw_name_bonus(it.name, sizeof it.name, name, b ? b->kind : 0, b ? b->value : 0);
    it.count = count;
    sj_record(sj.e[k].kind, sj.e[k].flag, &it, 1, sj.e[k].origin);
}

static void seamless_note_peer_item(const char *name, int32_t count, int origin) { seamless_note_peer_bonus(name, count, origin, NULL); }

// ---- received entries wait here until our game is calm (in the world, no scene, not saving)
#define SJ_PENDING (SJ_MAX + 64)  // (a few copies beside: ss_copy_of; a whole journal: it was 1024, and the rest of a long game was lost to who joined while busy)
static struct SjPending {
    SjEntry e;
    int origin;
    bool catchup, restore;
    uint64_t at_ns;
    bool said;
    char who[SJ_UID_LEN];  // (G7) who did it, as the sender knows it
    SsFrom from;           // whose items these are, and how many are still to come (seamless_store.h)
    uint8_t tries;
    bool gone;             // (done: taken out at the end of the frame)
    bool doubt;            // (its sender was not trusted when it came: once they left, nobody can tell any more)
    bool live;             // a step done just now by a partner, while we were busy (seamless_live_hold)
} sj_pend[SJ_PENDING];
static int sj_pend_n;
static int sj_rx_last[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // (the pending entry each player's items go to)

static int sj_step_index(const char *trigger) {
    for (int i = 0; i < SJ_N_STEPS; i++)
        if (!strcmp(sj_steps[i].trigger, trigger)) return i;
    return -1;
}

static int sj_live[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // (the held step each player's next items belong to)
static bool sj_pend_is(int i, uint32_t crc, const char *flag) {
    return sj_pend[i].e.crc == crc && !strcmp(sj_pend[i].e.flag, flag);
}
static void sj_pend_shut(int k) {  // (no item of a partner goes to this entry any more)
    for (int o = 0; o < 8; o++) {
        if (sj_rx_last[o] == k) sj_rx_last[o] = -1;
        if (sj_live[o] == k) sj_live[o] = -1;
    }
}
// An entry to apply; one waiting already serves again (ss_copy_of). *again: it is empty, its items come (a new one, or
// one its sender starts over).
static int sj_pend_add(uint8_t kind, const char *flag, int origin, bool catchup, bool restore, int want, bool *again) {
    uint32_t crc = crc_of(flag);
    *again = false;
    for (int i = 0; i < sj_pend_n; i++) {
        if (!sj_pend_is(i, crc, flag)) continue;
        struct SjPending *p = &sj_pend[i];
        // (CRASHKEEP: our journal has the step without its reward: a partner's copy with one is kept beside it)
        if (cr_beside(&cr_bare, crc, p->restore, restore, restore ? p->from.want + p->e.n_items : want)) continue;
        if (restore) {  // (our own journal's: its reward is the one of our journal, not a partner's copy on top)
            sj_pend_shut(i);
            p->restore = true, p->live = false, p->e.n_items = 0, memset(&p->from, 0, sizeof p->from);
            return i;
        }
        int same = ss_copy_of(&p->from, p->restore, sid_trusted(p->origin), origin, p->e.n_items, want);
        if (same == SS_OTHER) continue;
        if (same == SS_AGAIN) {
            for (int o = 0; o < 8; o++)  // (sj_live stays: an item of the live step still to come is not given beside)
                if (sj_rx_last[o] == i) sj_rx_last[o] = -1;
            p->e.n_items = 0, p->catchup = catchup, p->said = false, p->at_ns = plat_now_ns();
            *again = true;
        }
        return i;
    }
    if (sj_pend_n >= SJ_PENDING) {
        static bool said;
        if (!said) said = true, LOG("[seamless] progress: %d entries wait already: %s and more NOT taken\n", sj_pend_n, flag);
        return -1;
    }
    struct SjPending *p = &sj_pend[sj_pend_n];
    memset(p, 0, sizeof *p);
    p->e.kind = kind, p->e.crc = crc;
    snprintf(p->e.flag, sizeof p->e.flag, "%s", flag);
    p->origin = p->from.origin = origin, p->catchup = catchup, p->restore = restore, p->at_ns = plat_now_ns();
    *again = true;
    return sj_pend_n++;
}
static bool seamless_money_receive(const EvWorld *w, int origin) {
    int amount = sw_placed_rupee(w->flag);
    if (!amount) return false;
    if (!seamless_money_on() || !w->hashid || w->hashid != sw_flag_object(w->flag) || origin < 0 || !sid_trusted(origin)) return true;
    bool again;
    int k = sj_pend_add(SJ_KIND_FLAG, w->flag, origin, false, false, 1, &again);
    if (k >= 0 && again) {
        struct SjPending *p = &sj_pend[k];
        p->e.items[0] = (SjItem){.name = FOUND_RUPEE_NAME, .count = amount};
        p->e.n_items = 1;
        p->from = (SsFrom){.origin = origin, .ended = true};
        snprintf(p->who, sizeof p->who, "%s", sid_uid_of(origin));
    }
    return true;
}
// A copy of entry i with more items than it, from a player we trust (-1: none).
static int sj_pend_fuller(int i) {
    const struct SjPending *p = &sj_pend[i];
    if (p->restore) return -1;
    for (int j = 0; j < sj_pend_n; j++)
        if (j != i && !sj_pend[j].gone && sj_pend_is(j, p->e.crc, p->e.flag) && sid_trusted(sj_pend[j].origin) &&
            ss_poorer(&p->from, p->e.n_items, sj_pend[j].from.want))
            return j;
    return -1;
}
static void sj_pend_sweep(void) {  // (kept in order: a quest's steps are set in the order they were done)
    int at[8], live[8], w = 0;
    for (int o = 0; o < 8; o++) at[o] = live[o] = -1;
    for (int i = 0; i < sj_pend_n; i++) {
        if (sj_pend[i].gone) continue;
        for (int o = 0; o < 8; o++) {
            if (sj_rx_last[o] == i) at[o] = w;
            if (sj_live[o] == i) live[o] = w;
        }
        if (w != i) sj_pend[w] = sj_pend[i];
        w++;
    }
    sj_pend_n = w;
    memcpy(sj_rx_last, at, sizeof at);
    memcpy(sj_live, live, sizeof live);
}
// Another playthrough's journal is opened: the steps of the one before are not put back into this save.
static void sj_restores_forget(void) {
    for (int i = 0; i < sj_pend_n; i++) sj_pend[i].gone |= sj_pend[i].restore;
    sj_pend_sweep();
}

#include "seamless_trade_peer.inc"

static void zelda_ev(const uint8_t *data, int len, int origin);  // (zelda.inc)
static void talk_ev(const uint8_t *data, int len, int origin);   // (seamless_talk.inc)
static void page_ev(const uint8_t *data, int len, int origin);   // (seamless_pages.inc)
static void page_label_ev(const uint8_t *data, int len, int origin);
static void walls_ev(const uint8_t *data, int len);               // (seamless_walls.inc)
static void feet_ev(const uint8_t *data, int len, int origin);    // (seamless_feet.inc)
static void orbs_ev(const uint8_t *data, int len, int origin);  // (seamless_orbs.inc)
static void loot_ev(Cpu *c, const uint8_t *data, int len, int origin);  // (seamless_loot.inc)
static void guardlegs_ev(const uint8_t *data, int len, int origin);  // (seamless_guardlegs.inc)
static void horsemap_ev(const uint8_t *data, int len, int origin);  // (seamless_horsemap.inc)
// The network side (gate.inc world_event_from): true when the event was ours.
static bool seamless_event(Cpu *c, uint16_t type, const uint8_t *data, int len, int origin) {
    (void)c;
    type &= 0xff;
    if (type == COOP_EV_SEAMLESS_TRADE) {
        st_receive(origin, data, len);
        return true;
    }
    if (type == COOP_EV_SEAMLESS_INVITE) {  // (invite.inc: scripted fight invitations)
        invite_ev(data, len, origin);
        return true;
    }
    if (type == 206) {  // (COOP_EV_SEAMLESS_TALK: the story's conversations started together)
        talk_ev(data, len, origin);
        return true;
    }
    if (type == 207) {  // (COOP_EV_SEAMLESS_WALLS: the walls broken in the sender's shrine)
        walls_ev(data, len);
        return true;
    }
    if (type == 214) {  // (COOP_EV_SEAMLESS_SKY: the weather and the climate where the sender is; weather.inc)
        sky_ev(data, len, origin);
        return true;
    }
    if (type == 216) {  // (COOP_EV_SEAMLESS_DRAGON: where the sender's dragon is on its path)
        sdragon_ev(data, len, origin);
        return true;
    }
    if (type == 217) {  // (COOP_EV_SEAMLESS_BAGLOG: a numbered change of the shared things, or what is missing)
        baglog_ev(data, len, origin);
        return true;
    }
    if (type == 215) {  // (COOP_EV_SEAMLESS_PASSAGE: a malice eye the sender destroyed)
        pass_ev(data, len, origin);
        return true;
    }
    if (type == 208) {  // (COOP_EV_SEAMLESS_FEET: Naboris's feet in the sender's assault)
        feet_ev(data, len, origin);
        return true;
    }
    if (type == 209) {  // (COOP_EV_SEAMLESS_ORBS: Ruta's orbs in the sender's assault)
        orbs_ev(data, len, origin);
        return true;
    }
    if (type == 212) {  // (COOP_EV_SEAMLESS_PAGE: where the sender is in the words of a scene)
        page_ev(data, len, origin);
        return true;
    }
    if (type == 220) {  // (COOP_EV_SEAMLESS_PAGE_LABEL: the message the sender just confirmed there)
        page_label_ev(data, len, origin);
        return true;
    }
    if (type == COOP_EV_SEAMLESS_PUSH) {  // (213: a partner struck what our Stasis held)
        push_ev(data, len);
        return true;
    }
    if (type == 219) {  // (COOP_EV_SEAMLESS_LEGS: the legs of a Guardian the sender hurt or saw break)
        guardlegs_ev(data, len, origin);
        return true;
    }
    if (type == 218) {  // (COOP_EV_SEAMLESS_HORSE: the sender's horse, its name and where it is)
        horsemap_ev(data, len, origin);
        return true;
    }
    if (type == 211) {  // (COOP_EV_SEAMLESS_LOOT: what a partner took from an enemy)
        loot_ev(c, data, len, origin);
        return true;
    }
    if (type == COOP_EV_SEAMLESS_POOL) {  // (seamless_pool.inc: the enemies' reserve of life in Expert)
        pool_ev(data, len, origin);
        return true;
    }
    if (type == 205) {  // (COOP_EV_SEAMLESS_ZELDA, zelda.inc: Zelda's calls)
        zelda_ev(data, len, origin);
        return true;
    }
    if (type != COOP_EV_SEAMLESS_ENTRY && type != COOP_EV_SEAMLESS_ITEM && type != COOP_EV_SEAMLESS_HELLO) return false;
    if (!seamless_prog_on()) return true;
    if (type == COOP_EV_SEAMLESS_HELLO) {
        sid_hello_rx(data, len, origin);
        return true;
    }
    int o = origin & 7;
    if (type == COOP_EV_SEAMLESS_ENTRY) {
        SjWireEntry w;
        if (len != (int)sizeof w) return true;
        memcpy(&w, data, sizeof w);
        w.flag[sizeof w.flag - 1] = 0;
        // (a step done just now has no items and may come in the middle of a caught-up one, whose items follow it: the
        // reward was then dropped, and the step applied without it)
        bool alone = !w.n_items && !w.catchup;
        int before = sj_rx_last[o];
        if (!alone) {
            if (before >= 0 && before < sj_pend_n) sj_pend[before].from.ended = true;  // (whole: no matter)
            sj_rx_last[o] = -1;
        }
        // (packet check: a name the game could hold, and one of ours to share: a known step, or a quest flag)
        bool ok = sj_name_ok(w.flag, sizeof w.flag) && w.n_items <= SJ_ITEMS &&
                  ((w.kind == SJ_KIND_STEP && sj_step_index(w.flag) >= 0) ||
                   (w.kind == SJ_KIND_FLAG && seamless_story_flag(w.flag)));
        // (every game says hello first, on the same ordered link. Two guests have no link together: the host passes their
        // steps on, and it knows who sent them)
        if (ok && (coop_net_is_host() || !origin) && !sid_known(origin)) {
            LOG("[seamless] entry refused from player %d: they did not say who they are\n", origin);
            return true;
        }
        if (!ok) {
            LOG("[seamless] entry refused from player %d: kind %u '%.40s'\n", origin, w.kind, w.flag);
            return true;
        }
        bool again;
        int k = sj_pend_add(w.kind, w.flag, origin, w.catchup != 0, false, w.n_items, &again);
        if (k >= 0 && again) {
            sj_pend[k].doubt = !sid_trusted(origin);
            sj_pend[k].from = (SsFrom){origin, coop_net_player_session(origin), w.n_items, 0, false};
            if (!alone) sj_rx_last[o] = k;
        }  // (else waiting already: its items are not added a second time)
        if (k >= 0 && !sj_pend[k].who[0]) sj_who_unpack(w.who, sj_pend[k].who);
        return true;
    }
    SjWireItem it;
    if (len != (int)sizeof it) return true;
    memcpy(&it, data, sizeof it);
    it.name[sizeof it.name - 1] = 0;
    int k = sj_rx_last[o];
    // (not an entry of the player who had this place before)
    if (k >= 0 && k < sj_pend_n && sj_pend[k].from.session == coop_net_player_session(origin)) ss_item_take(&sj_pend[k].e, &sj_pend[k].from, it.name, it.count);
    return true;
}

// A partner's quest step while we are in a menu, or where saving is off (a boss, a timed challenge). It was set at once
// or held by QUESTBUSY, and its reward was dropped: held, or five minutes in the menu, or the queue lost with a crash.
// It waits here with its items like a step caught up; done by ourselves in the meantime, our own reward is the one.
static bool sj_restore_checked(void);
static bool sj_in_shrine(void) {
    char area[96] = "";
    local_area(area, sizeof area);
    return !strncmp(area, "CDungeon", 8);
}
static bool onehit_waits(const char *flag);  // (seamless_onehit.inc)
static bool seamless_live_hold(const EvWorld *w, int origin) {
    if (origin < 0) return false;
    int o = origin & 7;
    sj_live[o] = -1;
    if (!w) return false;
    int shrine = seamless_shrine_flag(w->flag, NULL);  // (while we are in one ourselves: seamless_shares.inc, our own monk may give our orb)
    if (shrine && sj_in_shrine()) return false;
    bool behind = false;  // (one held already: the next one behind it, in order)
    for (int i = 0; i < sj_pend_n; i++) behind |= sj_pend[i].live && sj_pend[i].origin == origin;
    if (!seamless_prog_on() || !seamless_story_flag(w->flag) || !sid_trusted(origin) || gdt_get_bool(w->flag) != 0 ||
        !(behind || local_paused() || save_forbidden_by_game() || !sj_restore_checked() ||
          ((shrine || rise_flag(w->flag) || meet_flag(w->flag)) && event_running()) || onehit_waits(w->flag)))
        // (right after a load our journal is not open yet, the step would not be in it. A shrine's flag during our own scene
        // of it would take that scene's actor away. Whom they met, in the middle of our own talk with that person, would turn it into another one)
        return false;
    bool again;
    int k = sj_pend_add(SJ_KIND_FLAG, w->flag, origin, false, false, 0, &again);
    if (k < 0) return false;
    peer_world_taken = again;  // (waiting already: with the items it came with)
    if (!again) return true;
    memset(&sj_pend[k].from, 0, sizeof sj_pend[k].from);
    sj_pend[k].live = true;
    sj_pend[k].from.origin = origin;
    snprintf(sj_pend[k].who, sizeof sj_pend[k].who, "%s", sid_uid_of(origin));
    sj_live[o] = k;
    LOG("[seamless] step %s from player %d waits with its items until we are free\n", w->flag, origin);
    return true;
}
static bool seamless_live_item(const EvItem *it, int origin) {
    if (origin < 0) return false;
    int k = sj_live[origin & 7];
    if (k < 0 || k >= sj_pend_n) return false;
    SsFrom one = {origin, 0, 1, 0};
    if (!ss_item_take(&sj_pend[k].e, &one, it->name, it->count))
        LOG("[seamless] step %s: %s x%d NOT kept with it\n", sj_pend[k].e.flag, it->name, it->count);
    return true;
}
// Whether an item reaches everybody another way: the shared pouch, the shared wallet.
static bool sj_item_pooled(const char *name) {
    if (!strcmp(name, FOUND_RUPEE_NAME)) return !foundrupees_on();
    return shared_inv_on() && sharedinv_handles_name(name);
}

static void sj_mark_applied(const char *flag) {  // (upstream's own record: not sent back, kept over a death reload)
    session_flag_record(flag, 0, 0);
    applied[applied_next].crc = crc_of(flag), applied[applied_next].at_ns = plat_now_ns();
    applied_next = (applied_next + 1) % 64;
}

static bool sj_step_done_here(int s, void *ctx) {
    (void)ctx;
    return s >= 0 && s < SJ_N_STEPS && sj_find(&sj, sj_steps[s].trigger, sj_crc) >= 0;
}

// A step's writes here: its flags set and cleared, its trigger, the handed item out of our pouch (not on a restore:
// the item went at the time).
static void sj_write_step(Cpu *c, int s, int origin, bool restore) {
    const SjStep *st = &sj_steps[s];
    int set = 0, cleared = 0, took = 0;
    for (const char *const *f = st->sets; *f; f++)
        if (gdt_get_bool(*f) == 0 && gdt_set_bool(c, *f, true)) sj_mark_applied(*f), set++;
    for (const char *const *f = st->clears; *f; f++)
        if (gdt_get_bool(*f) == 1 && gdt_set_bool(c, *f, false)) cleared++;
    if (gdt_get_bool(st->trigger) == 0 && gdt_set_bool(c, st->trigger, true)) sj_mark_applied(st->trigger);
    if (st->handed_item && pouch_count_of(st->handed_item) > 0) took = sinv_pouch_remove(c, st->handed_item, 1);
    sj_record(SJ_KIND_STEP, st->trigger, NULL, 0, origin);
    LOG("[seamless] step %s %s (player %d): %d flags set, %d cleared%s%s\n", st->label, restore ? "restored" : "applied",
        origin, set, cleared,
        st->handed_item ? (took > 0 ? ", handed item taken from our pouch: " : ", handed item not in our pouch: ")
                                    : "",
        st->handed_item ? st->handed_item : "");
}

// One collective step here, whole: the steps it needs first, its flags, its trigger, the handed item.
static bool sj_apply_step(Cpu *c, int s, int origin, bool *waiting) {
    *waiting = false;
    int ch = sj_chain_of(sj_chains, SJ_N_CHAINS, s);
    if (ch < 0) return false;
    if (gdt_get_bool(sj_chains[ch].requires) != 1) {  // (the quest is not accepted here yet: the step waits)
        *waiting = true;
        return false;
    }
    int order[64];
    int n = sj_step_order(sj_steps, SJ_N_STEPS, s, sj_step_done_here, NULL, order, 64);
    for (int k = 0; k < n; k++) sj_write_step(c, order[k], origin, false);
    return true;
}

static bool sj_free(void) {
    return local_in_world() && !local_paused() && !event_running() && !coop_save_busy() && !reload_guard() && !trial_on();
}
static bool sj_calm(void) { return sj_free() && !save_forbidden_by_game(); }

static bool sj_catchup_midway(void);
static int gdt_get_bool_at(uint32_t *at, uint32_t crc, const char *name);  // (seamless_deathbag.inc)
// (WORLDSHARE) A chest or a Korok done elsewhere: our copy of it, when it is loaded here, is done too.
static void sj_world_applied(Cpu *c, const char *flag, bool restore) {
    if (sw_placed_rupee(flag)) return;  // (the old actor, if loaded, was removed before setting its flag)
    uint32_t hid = sw_flag_object(flag);
    struct HashHit hit = {hid, 0};
    if (hid) walk_actors(c, share_actor_name, find_hashid, &hit);
    if (!sw_korok_flag(flag)) {
        if (hit.a && !chest_early_was(hit.a)) chest_lid_open(c, hit.a);
        else if (hit.a && !chest_lid_pending(hit.a)) chest_freeze(hit.a);
    } else {
        korok_note_shared(hid);
        if (hit.a) despawn_now(c, hit.a, ACTOR_DELETE_REASON);
        int32_t kn = 0;  // (after a load too: that save's count is without it)
        if (gdt_get_s32("HiddenKorok_Number", &kn) && kn >= 0 && kn < 900 && !(restore && kn >= session_korok_max && session_korok_max >= 0)) {
            gdt_set_s32(c, "HiddenKorok_Number", kn + 1);
            if (kn + 1 > session_korok_max) session_korok_max = kn + 1;
        }
        korok_recount_ns = plat_now_ns();
    }
}
// (SHRINESHARE) A shrine finished or opened elsewhere: a finished one is open to travel to as well, and both are on the map.
static void sj_shrine_applied(Cpu *c, int kind, int num) {
    char f[32];
    int32_t seen = 0;
    bool open = false, place = false;
    if (kind == SW_SHRINE_CHESTS) return;
    snprintf(f, sizeof f, "Open_Dungeon%03d", num);
    if (kind == SW_SHRINE_CLEAR && gdt_get_bool(f) == 0 && gdt_set_bool(c, f, true)) sj_mark_applied(f), open = true;
    snprintf(f, sizeof f, "Location_Dungeon%03d", num);
    if (gdt_get_s32(f, &seen) && seen == 0) place = gdt_set_s32(c, f, 1);
    LOG("[seamless] shrine %03d: %s%s\n", num, kind == SW_SHRINE_OPEN || open ? "we can travel there" : "its travel point was here", place ? ", on our map now" : "");
}
// Our doors opened (also those of our save): in the journal, which takes them to everyone. One a frame:
// all of them every two seconds or so.
static void sj_shrines_watch(void) {
    static int at;
    static uint32_t idx[SW_SHRINES], crc[SW_SHRINES];
    if (!local_in_world() || reload_guard() || !sj_restore_checked() || sj_catchup_midway()) return;
    for (int k = 0; k < 1; k++, at = (at + 1) % SW_SHRINES) {
        char f[32];
        snprintf(f, sizeof f, "Open_Dungeon%03d", at);
        if (!seamless_shrine_flag(f, NULL)) return;
        if (!crc[at]) crc[at] = crc_of(f);
        if (gdt_get_bool_at(&idx[at], crc[at], f) != 1 || sj_find(&sj, f, sj_crc) >= 0) continue;
        if (sj_record(SJ_KIND_FLAG, f, NULL, 0, coop_net_my_id()) >= 0) LOG("[seamless] journal: %s (open here)\n", f);
    }
}
// (seamless_seed.h) The Koroks found and the shrines finished in the save just loaded that the journal lacks. The flags are
// read once, here; the journal's lines follow one a frame, so 900 of them stop nothing.
#include "seamless_seed.h"
static SsdSeed sj_seed;
static int sj_seeded[2];  // (Koroks, shrines written down since that load)
static void sj_seed_scan(void) {
    ssd_begin(&sj_seed, crc_of);
    sj_seeded[0] = sj_seeded[1] = 0;
    uint64_t mgr = LD64(A_GDT_MGR), tp = in_guest(mgr) ? LD64(mgr + 0xc00) : 0;
    uint32_t count = in_guest(tp) ? LD32(tp + 0x08) : 0;
    uint64_t ptrs = count ? LD64(tp + 0x10) : 0;
    if (!count || count > FLAG_MAX || !in_guest(ptrs)) return;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t f = LD64(ptrs + 8ull * i);
        if (in_guest(f) && (LD8(f + 0xb) & 1)) ssd_see(&sj_seed, LD32(f + 0xc));
    }
    int32_t kn = -1;
    gdt_get_s32("HiddenKorok_Number", &kn);
    if (kn != sj_seed.koroks) korok_recount_ns = plat_now_ns();
    LOG("[seamless] save: %d Koroks found by its flags, %d by its count; %d flags to compare with the journal\n", sj_seed.koroks, kn, sj_seed.left);
}
// The Koroks found are counted by the game beside their flags (HiddenKorok_Number), one more for each flag: in every save
// looked at (127) the two are the same. A count we raise is only read back a moment later, so several Koroks that came
// together from a partner counted for one or two: 4 flags, a count of 2 (test s312), and the players' counts never met
// again. So once they have come and nothing else is going on, the count is made what the flags say.
static void korok_count_frame(Cpu *c) {
    uint64_t now = plat_now_ns();  // (not the frame's: what came in this very frame is later than that)
    if (!korok_recount_ns || now - korok_recount_ns < 1500000000ull || !sj_calm() || gdtq_n || !sj_restore_checked()) return;
    korok_recount_ns = 0;
    uint64_t mgr = LD64(A_GDT_MGR), tp = in_guest(mgr) ? LD64(mgr + 0xc00) : 0;
    uint32_t count = in_guest(tp) ? LD32(tp + 0x08) : 0;
    if (!count || count > FLAG_MAX || !sj_seed.ready) return;
    int on = 0, known = 0;
    for (int i = 0; i < SSD_COUNT; i++) {
        if (!ssd_korok(sj_seed.key[i].what)) continue;
        uint64_t f = gdt_flag_find(&gdt_idx[0], LD64(tp + 0x10), count, 0xc, sj_seed.key[i].crc);
        if (f) known++, on += LD8(f + 0xb) & 1;
    }
    int32_t kn = 0;
    if (known != SKI_COUNT || !gdt_get_s32("HiddenKorok_Number", &kn) || kn == on) return;
    bool ok = gdt_set_s32(c, "HiddenKorok_Number", on);
    session_korok_max = on;
    LOG("[seamless] Koroks found: our count said %d, our flags say %d: %s\n", kn, on, ok ? "set right" : "could NOT be set");
}
// The entries of our Compendium the journal lacks (taken or bought a moment ago, or those of our save). The game tells nobody
// when one is registered: four are looked at a frame, all of them in two seconds. The journal's lines go together at the end of
// a round: a full Compendium is not 394 writes.
static bool sj_pics_on;
static void sj_pictures_watch(void) {
    static int at;
    static uint32_t idx[SPB_COUNT], crc[SPB_COUNT];
    static int found;
    if (!local_in_world() || reload_guard() || !sj_restore_checked() || sj_catchup_midway()) return;
    for (int k = 0; k < 4; k++) {
        char f[96];
        spb_flag(at, SPB_FLAG, f, sizeof f);
        if (!seamless_picture_flag(f)) { sj_pics_on = false; return; }
        if (!crc[at]) crc[at] = crc_of(f);
        if (gdt_get_bool_at(&idx[at], crc[at], f) == 1 && sj_find(&sj, f, sj_crc) < 0) {
            sj_hold = true;
            if (sj_record(SJ_KIND_FLAG, f, NULL, 0, coop_net_my_id()) >= 0) sj_pics_on = true, found++ ? (void)0 : LOG("[seamless] journal: %s (in our Compendium)\n", f);
            sj_hold = false;
        }
        if (++at < SPB_COUNT) continue;
        if (found > 1) LOG("[seamless] journal: %d entries of our Compendium in all\n", found);
        at = found = 0, sj_pics_on = false;
        return;
    }
}
// An entry that came from a partner is marked new, as the game marks its own.
static void sj_picture_applied(Cpu *c, const char *flag) {
    char f[96];
    int i = spb_find(flag);
    if (i < 0) return;
    spb_flag(i, SPB_NEW, f, sizeof f);
    if (gdt_get_bool(f) == 0) gdt_set_bool(c, f, true);
}
static void sj_seed_forget(void) { sj_seed.left = 0, sj_held_n = 0, sj_pics_on = false; }  // (another playthrough's journal)
static void sj_seed_frame(void) {
    if ((sj_seed.left <= 0 && !sj_held_n) || !local_in_world() || reload_guard() || !sj_restore_checked() || sj_catchup_midway()) return;
    char f[48];
    const char *item;
    for (int k = 0, w; k < 8 && (w = ssd_next(&sj_seed, f, &item)) >= 0; k++) {
        if (!(ssd_korok(w) ? seamless_world_flag(f) : seamless_shrine_flag(f, NULL) != 0)) continue;  // (not shared in this mode)
        if (sj_find(&sj, f, sj_crc) >= 0) continue;
        SjItem it = {.count = 1};
        snprintf(it.name, sizeof it.name, "%s", item);
        sj_hold = true, cb_gone();  // (CRASHBAG: in our pouch long since)
        if (sj_record(SJ_KIND_FLAG, f, &it, 1, coop_net_my_id()) >= 0) sj_seeded[!ssd_korok(w)]++;
        sj_hold = false;
        break;
    }
    if (!sj_seed.left && sj_held_n && !sj_pics_on) {  // (the game stopped before this: found again at the next load)
        if (!sj_unsaved && ss_journal_append_many(sj_path, &sj, sj_held, sj_held_n, sj_crc)) sj_flush.owed = true;
        else sj_unsaved = true;
        sj_held_n = 0;
    }
    if (!sj_seed.left && sj_seeded[0] + sj_seeded[1])
        LOG("[seamless] journal: %d Koroks and %d finished shrines (in our save, not in the journal yet)\n", sj_seeded[0], sj_seeded[1]);
}
static void sj_give_items(Cpu *c, const SjEntry *e, char *list, size_t cap) {  // (an entry's reward into our pouch; list: what, for the log)
    int rupee = sw_placed_rupee(e->flag);
    for (int k = 0; k < e->n_items; k++) {
        if (rupee && (k || strcmp(e->items[k].name, FOUND_RUPEE_NAME) || e->items[k].count != rupee)) continue;
        if (sj_item_pooled(e->items[k].name)) continue;
        if (ss_item_single(e->items[k].name) && pouch_count_of(e->items[k].name) > 0) {
            snprintf(list + strlen(list), cap - strlen(list), " %s (ours already)", e->items[k].name);
            continue;
        }
        struct WBonus b = {0};
        char item[SJ_ITEM_LEN];
        snprintf(item, sizeof item, "%s", e->items[k].name);
        bool bonus = sw_name_split(item, &b.kind, &b.value) && wb_ok(&b);
        give_shared_item_bonus(c, item, e->items[k].count, &b, bonus ? 1 : 0);
        snprintf(list + strlen(list), cap - strlen(list), " %s x%d", e->items[k].name, (int)e->items[k].count);
    }
    if (e->n_items) cr_save_want(&cr_save, plat_now_ns());  // (SAVEAFTER)
}
static void sj_pending_frame(Cpu *c, uint64_t now) {
    if (!sj_pend_n || !sj_free() || !sj_restore_checked()) return;
    // (s9-ganon3: Ganon's sanctum forbids saving from its entrance on. A player who came back there after the victory
    // waited for ever; the victory alone does not wait for that)
    bool nosave = save_forbidden_by_game();
    int done = 0;
    bool any_gone = false;
    for (int i = 0; i < sj_pend_n && done < 4; i++) {
        struct SjPending *p = &sj_pend[i];
        if (p->gone) continue;
        bool remove = true;
        if (now - p->at_ns < 1000000000ull) break;  // (the later ones wait too)
        if (!p->restore && (!sid_trusted(p->origin) ||
                            (p->doubt && p->from.session != coop_net_player_session(p->from.origin)))) {  // (G7: the other mode, or a duplicated id)
            LOG("[seamless] %s from player %d dropped: that player's progress is not taken here (mode / id)\n",
                p->e.flag, p->origin);
            p->gone = any_gone = true;
            continue;
        }
        int items = p->restore ? SS_READY : ss_items_state(&p->from, coop_net_player_session(p->from.origin), now - p->at_ns);
        if (items == SS_WAIT) break;  // (its items are still on their way)
        int shrine_n = 0, shrine = seamless_shrine_flag(p->e.flag, &shrine_n);
        // (in a shrine ourselves: once out, our own monk may have given our orb. A door: a partner close by sees it open first)
        if (shrine == SW_SHRINE_CLEAR && sj_in_shrine()) continue;
        if (shrine == SW_SHRINE_OPEN && !p->restore && now - p->at_ns < 20000000000ull && gdt_get_bool(p->e.flag) == 0) continue;
        if (onehit_waits(p->e.flag)) continue;  // (our own one-hit challenge first; also in a save loaded from the middle of it)
        if (items == SS_LATE) {
            if (!p->said) p->said = true, LOG("[seamless] %s from player %d: %d of its %d items since a minute: NOT applied "
                                              "without the rest\n", p->e.flag, p->origin, p->from.got, p->from.want);
            continue;
        }
        if (items == SS_DROP) {
            LOG("[seamless] %s from player %d: %d of its %d items came: not applied, they send it again %s\n", p->e.flag,
                p->origin, p->from.got, p->from.want, p->from.ended ? "whole" : "when they are back");
            p->gone = any_gone = true;
            for (int j = 0; j < sj_pend_n && !p->doubt; j++)  // (nor a copy that lacks what this one had)
                if (j != i && sj_pend_is(j, p->e.crc, p->e.flag) && !sj_pend[j].restore &&
                    ss_poorer(&sj_pend[j].from, sj_pend[j].e.n_items, p->from.want))
                    sj_pend[j].gone = true;
            continue;
        }
        int fuller = sj_pend_fuller(i);
        if (fuller >= 0) {  // (that copy's reward here, at this one's place in the order; or once it is whole)
            struct SjPending *q = &sj_pend[fuller];
            if (q->from.got < q->from.want) {
                if (ss_items_state(&q->from, coop_net_player_session(q->from.origin), now - q->at_ns) == SS_WAIT) break;
                continue;
            }
            LOG("[seamless] %s from player %d: %d items with player %d's copy, %d here: theirs taken\n", p->e.flag, p->origin,
                q->e.n_items, q->origin, p->e.n_items);
            memcpy(p->e.items, q->e.items, sizeof p->e.items);
            p->e.n_items = q->e.n_items, p->from = q->from;
            q->gone = any_gone = true;
        }
        if (nosave && !seamless_ending_entry(p->e.flag) && !(p->live && now - p->at_ns > QUESTBUSY_MAX_NS)) continue;
        // (a step in our journal whose trigger is off here: this save is older than it; written again whole. Also
        // when it came as a partner's catch-up: nab-helm3, the journal alone said "done" and nothing was written.)
        if (p->e.kind == SJ_KIND_STEP && (p->restore || sj_step_done_here(sj_step_index(p->e.flag), NULL))) {
            int s = sj_step_index(p->e.flag);
            if (s >= 0 && gdt_get_bool(p->e.flag) == 0) sj_write_step(c, s, p->origin, true), done++;
        } else if (p->e.kind == SJ_KIND_STEP) {
            int s = sj_step_index(p->e.flag);
            bool waiting = false;
            if (s >= 0 && !sj_step_done_here(s, NULL)) {
                sj_apply_step(c, s, p->origin, &waiting);
                done++;
            }
            if (waiting) {
                remove = false;
                if (!p->said) {
                    p->said = true;
                    LOG("[seamless] step %s from player %d waits: its quest is not accepted here yet\n", p->e.flag,
                        p->origin);
                }
            }
        } else if (seamless_ending_entry(p->e.flag)) {
            int k = sj_find(&sj, p->e.flag, sj_crc);
            if (p->restore) {
                if (k >= 0 && sj_resume_ending(sj.e[k].who, sid.uid, gdt_get_bool("GameClear"),
                                               gdt_get_bool(p->e.flag), gdt_get_bool("IsGanonLiving")))
                    seamless_ending_owed("unfinished partner ending on reload");
            } else if (k < 0 && gdt_get_bool("GameClear") == 0) {
                sj_record_who(SJ_KIND_FLAG, p->e.flag, NULL, 0, p->origin, p->who);
                seamless_ending_owed(p->catchup ? "a partner won while we were away" : "a partner won far from us");
            }
        } else if (seamless_passage_flag(p->e.flag)) {  // (done by seamless_passage.inc, the thing first)
            if (gdt_get_bool(p->e.flag) == 0) {
                remove = passage_want(p->e.flag);
                if (remove) LOG("[seamless] passage: %s from player %d%s\n", p->e.flag, p->origin, p->restore ? " (our journal)" : "");
            }
            if (remove) sj_record_who(SJ_KIND_FLAG, p->e.flag, NULL, 0, p->origin, p->who);
        } else {
            int rupee = sw_placed_rupee(p->e.flag);
            if (rupee && (!seamless_money_on() || p->e.n_items != 1 ||
                          strcmp(p->e.items[0].name, FOUND_RUPEE_NAME) || p->e.items[0].count != rupee)) {
                LOG("[seamless] world rupee: %s ignored (invalid or disabled journal reward)\n", p->e.flag);
                p->gone = any_gone = true;
                continue;
            }
            int v = gdt_get_bool(p->e.flag);
            if (v == 0) {
                if (rupee) {
                    int32_t wallet;
                    if (!sinv_rupee_now(&wallet)) continue;
                    struct HashHit hit = {sw_flag_object(p->e.flag), 0};
                    walk_actors(c, world_rupee_actor, find_hashid, &hit);
                    if (hit.a && !despawn_now(c, hit.a, ACTOR_DELETE_REASON)) continue;
                }
                bool ok = gdt_set_bool(c, p->e.flag, true);
                char list[SJ_ITEMS * (SJ_ITEM_LEN + 20)] = "";
                if (ok) {
                    sj_mark_applied(p->e.flag);
                    quest_take_note(p->e.flag);  // (QUESTTAKE: an item the step consumes)
                    if (seamless_world_flag(p->e.flag)) sj_world_applied(c, p->e.flag, p->restore);
                    if (shrine) sj_shrine_applied(c, shrine, shrine_n);
                    if (seamless_picture_flag(p->e.flag)) sj_picture_applied(c, p->e.flag);
                    sj_give_items(c, &p->e, list, sizeof list);
                    if (p->e.n_items) cr_bare_drop(&cr_bare, p->e.crc);  // (CRASHKEEP)
                    int k = sj_record_who(SJ_KIND_FLAG, p->e.flag, p->e.items, p->e.n_items, p->origin, p->who);
                    if (p->live) sj_peer_last[p->origin & 7].k = k, sj_peer_last[p->origin & 7].at_ns = now;  // (an item still to come)
                } else if (++p->tries < 10) remove = false;  // (again at the next turn)
                LOG("[seamless] %s %s from player %d: %s%s%s\n", p->restore ? "restored" : p->catchup ? "caught up" : "step",
                    p->e.flag, p->origin, ok ? "set" : "could NOT be set", list[0] ? ", items:" : "", list);
                done++;
            } else if (v == 1) {
                // (done here already: no item twice. Its reward goes in our journal when that has none: whoever gets the step
                // from us later gets it whole)
                int k = sj_find(&sj, p->e.flag, sj_crc);
                if (!p->restore && k >= 0 && cr_bare_owed(&cr_bare, p->e.crc, sj.e[k].n_items, p->e.n_items)) {  // (CRASHKEEP)
                    char list[SJ_ITEMS * (SJ_ITEM_LEN + 20)] = "";
                    cr_bare_drop(&cr_bare, p->e.crc);
                    sj_give_items(c, &p->e, list, sizeof list);
                    LOG("[seamless] given: %s was set again without its reward (the game stopped between the two): player %d's copy has it:%s\n",
                        p->e.flag, p->origin, list);
                }
                if (p->e.n_items) cb_gone();  // (CRASHBAG: noted, not given)
                sj_record_who(SJ_KIND_FLAG, p->e.flag, p->e.items, k < 0 || !sj.e[k].n_items ? p->e.n_items : 0, p->origin, p->who);
                if (p->live) peer_ev_taken[p->origin & 7] = false;
            }
        }
        if (!remove) continue;
        p->gone = any_gone = true;
        for (int j = 0; j < sj_pend_n; j++)  // (another player's copy of it: done with this one)
            if (j != i && sj_pend_is(j, p->e.crc, p->e.flag) &&
                !cr_beside(&cr_bare, p->e.crc, p->restore, sj_pend[j].restore, sj_pend[j].from.want + sj_pend[j].e.n_items))  // (CRASHKEEP: its reward is still owed)
                sj_pend[j].gone = true;
    }
    if (any_gone) sj_pend_sweep();
}

// ---- our steps: a collective step's trigger that turned on here
static void sj_steps_watch(Cpu *c, uint64_t now) {
    static uint64_t next_ns;
    if (now < next_ns || !local_in_world() || reload_guard() || !sj_restore_checked()) return;
    if (sj_catchup_midway()) return;  // (next frame: not between an entry and its items)
    next_ns = now + 500000000ull;
    for (int s = 0; s < SJ_N_STEPS; s++) {
        if (sj_step_done_here(s, NULL) || gdt_get_bool(sj_steps[s].trigger) != 1) continue;
        uint32_t crc = crc_of(sj_steps[s].trigger);
        bool from_partner = false;
        for (int k = 0; k < 64; k++)
            if (applied[k].crc == crc && now - applied[k].at_ns < 60000000000ull) from_partner = true;
        if (from_partner) {  // (upstream set the trigger alone: the rest of the step is written here)
            bool waiting;
            sj_apply_step(c, s, -1, &waiting);
            continue;
        }
        sj_record(SJ_KIND_STEP, sj_steps[s].trigger, NULL, 0, coop_net_my_id());
        SjWireEntry w = {SJ_KIND_STEP, 0, 0, 0, {0}, {0}};
        snprintf(w.flag, sizeof w.flag, "%s", sj_steps[s].trigger);
        sj_who_pack(w.who, sid.uid);
        bool sent = coop_net_send_event(COOP_EV_SEAMLESS_ENTRY, &w, sizeof w);
        LOG("[seamless] step %s done here: journal%s\n", sj_steps[s].label, sent ? ", sent to the partners" : "");
    }
}

// ---- catch-up: the whole journal to each player whose session is new to us (a join, a reconnect)
static struct { uint64_t sess; int cursor; int item; bool hello; } sj_out[COOP_MAX_PLAYERS];
// Our playthrough and mode changed: tell every player, each until their queue took it (s9-naboris: the queue was full
// right after a load, the host's playthrough stayed unknown to the guest for the whole session).
static void sj_hello_all(void) {
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) sj_out[p].hello = true;
}
static void sj_catchup_restart(void) {  // (another journal opened: each player gets this one from the start)
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) sj_out[p].cursor = 0, sj_out[p].item = -1;
}
static void sj_catchup_again(int p) {
    if (p < 0 || p >= COOP_MAX_PLAYERS) return;
    LOG("[seamless] player %d opened another playthrough: our journal goes to them again\n", p);
    sj_out[p].cursor = 0, sj_out[p].item = -1;
}
static bool sj_catchup_midway(void) {  // an entry is sent whose items are not all sent yet
    for (int p = 0; p < COOP_MAX_PLAYERS; p++)
        if (sj_out[p].sess && sj_out[p].item >= 0 && sj_out[p].sess == coop_net_player_session(p)) return true;
    return false;
}
static void sj_catchup_frame(uint64_t now) {
    (void)now;
    int me = coop_net_my_id();
    if (me < 0) return;
    // (we joined again under a new session, seamless_rejoin.inc: for the others we are somebody new, hello and all)
    static uint64_t ours;
    uint64_t mine = coop_net_player_session(me);
    if (mine && mine != ours) {
        if (ours) for (int p = 0; p < COOP_MAX_PLAYERS; p++) sj_out[p].sess = 0;
        ours = mine;
    }
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (p == me) continue;
        uint64_t s = coop_net_player_session(p);
        if (!s) { sj_out[p].sess = 0; continue; }
        if (s != sj_out[p].sess) {
            if (!sid_hello_to(p)) continue;  // (G7: who we are, first; its queue is full: next frame)
            sj_out[p].sess = s, sj_out[p].cursor = 0, sj_out[p].item = -1;
            LOG("[seamless] player %d (new session): our journal of %d entries goes to them\n", p, sj.n);
        }
        if (sj_out[p].hello && sid_hello_to(p)) sj_out[p].hello = false;
        int sent = 0;
        while (sj_out[p].cursor < sj.n && (sent < 24 || sj_out[p].item >= 0)) {  // (an entry goes whole)
            SjEntry *e = &sj.e[sj_out[p].cursor];
            bool ok;
            if (sj_out[p].item < 0) {
                SjWireEntry w = {e->kind, e->n_items, 1, 0, {0}, {0}};
                snprintf(w.flag, sizeof w.flag, "%s", e->flag);
                sj_who_pack(w.who, e->who);
                ok = coop_net_send_event_to(p, COOP_EV_SEAMLESS_ENTRY, &w, sizeof w);
                if (ok) sj_out[p].item = 0;
            } else if (sj_out[p].item < e->n_items) {
                SjWireItem it = {e->items[sj_out[p].item].count, {0}};
                snprintf(it.name, sizeof it.name, "%s", e->items[sj_out[p].item].name);
                ok = coop_net_send_event_to(p, COOP_EV_SEAMLESS_ITEM, &it, sizeof it);
                if (ok) sj_out[p].item++;
            } else {
                sj_out[p].cursor++, sj_out[p].item = -1;
                ok = true;
            }
            if (!ok) break;  // (its queue is full: again next frame)
            sent++;
        }
    }
}

// ---- a save loaded: the journal's steps it lacks are set again (same playthrough only)
static int sj_on_flag(const char *flag, void *ctx) {
    (void)ctx;
    // (own flags may be off here for good; a wall or a rock broken after that save is no other story; a tower, a shrine or a Korok seeded from our own save says nothing of whose
    // playthrough it is)
    return seamless_flag_own(flag) || own_tower_flag(flag) || rise_flag(flag) || piece_flag(flag) || sm_meet(flag) || spb_find(flag) >= 0 ||
           pass_flag(flag, NULL, NULL) != PASS_NONE || sw_korok_flag(flag) ||
           sw_shrine_flag(flag, NULL) == SW_SHRINE_OPEN || sw_shrine_flag(flag, NULL) == SW_SHRINE_CLEAR ? -1 : gdt_get_bool(flag);
}
// (2026-12-20, reconnect test nab-helm3: a caught-up quest flag made the game set a step's trigger by itself before
// this check ran, so the step's other flags were never set again.) Nothing received is applied and no step of ours
// is recorded until this check has run for the current load (sj_restored_placed).
static uint64_t sj_restored_placed;
static bool sj_loading;
static uint64_t sj_settle_since;

static void attempts_forget(void);  // (seamless_attempts.inc)
static void sj_load_started(void) {
    // A same-area reload may retain last_local.placed_since_ns and the old
    // GameData values during teardown. Invalidate before any profile can reopen.
    sj_restored_placed = sj_settle_since = 0;
    sj_loading = true;
    attempts_forget();
    cr_bare.n = 0, cr_save_loaded(&cr_save);  // (CRASHKEEP, SAVEAFTER)
}

RT_ON_RESET(seamless_progress_load_reset) {
    sj_restored_placed = sj_settle_since = 0;
    sj_loading = false;
}
// Story progress this save has that the journal lacks (a save from before the journal, or from BOTW-COOP-mod): a
// Divine Beast freed. Recorded as ours, so a partner who joins later, or comes back, gets it (and its rewards).
static void sj_seed_story(void) {
    static const char *const beasts[] = {"Clear_RemainsWater", "Clear_RemainsFire", "Clear_RemainsWind",
                                         "Clear_RemainsElectric"};
    for (int b = 0; b < 4; b++)
        if (gdt_get_bool(beasts[b]) == 1 && sj_find(&sj, beasts[b], sj_crc) < 0 &&
            sj_record(SJ_KIND_FLAG, beasts[b], NULL, 0, coop_net_my_id()) >= 0)
            LOG("[seamless] journal: %s (in our save, not in the journal yet)\n", beasts[b]);
    int towers = 0;
    for (int t = 1; t <= 15; t++) {
        char f[16];
        snprintf(f, sizeof f, "MapTower_%02d", t);
        if (gdt_get_bool(f) == 1 && sj_find(&sj, f, sj_crc) < 0 &&
            sj_record(SJ_KIND_FLAG, f, NULL, 0, coop_net_my_id()) >= 0) towers++;
    }
    if (towers) LOG("[seamless] journal: %d towers (in our save, not in the journal yet)\n", towers);
    int rises = 0;  // (the quests before this rule: a partner may have them over with no shrine)
    for (size_t i = 0; i < sizeof rise_flags / sizeof *rise_flags; i++)
        if (rise_flag(rise_flags[i]) && gdt_get_bool(rise_flags[i]) == 1 && sj_find(&sj, rise_flags[i], sj_crc) < 0 &&
            sj_record(SJ_KIND_FLAG, rise_flags[i], NULL, 0, coop_net_my_id()) >= 0) rises++;
    for (int s = 0; s < PIECE_SETS; s++)
        for (int i = 0; i < PIECE_MAX && piece_sets[s].piece[i]; i++) {
            const char *f = piece_sets[s].piece[i];
            if (piece_flag(f) && gdt_get_bool(f) == 1 && sj_find(&sj, f, sj_crc) < 0) sj_record(SJ_KIND_FLAG, f, NULL, 0, coop_net_my_id());
        }
    for (int i = 0; i < SM_MEETS; i++) {  // (MEETSHARE: met before this rule)
        const char *f = sm_meets[i].flag;
        if (meet_flag(f) && gdt_get_bool(f) == 1 && sj_find(&sj, f, sj_crc) < 0) sj_record(SJ_KIND_FLAG, f, NULL, 0, coop_net_my_id());
    }
    if (rises) LOG("[seamless] journal: %d risen shrines (in our save, not in the journal yet)\n", rises);
    sj_seed_scan();
}
static bool dbag_returning(void);  // (seamless_deathbag.inc)
static void cb_decide(void);       // (seamless_crashbag.inc)
static bool sj_restore_checked(void) {
    return last_local.placed_since_ns && last_local.placed_since_ns == sj_restored_placed;
}
static void sj_restore_frame(uint64_t now) {
    uint64_t placed = last_local.placed_since_ns;
    if (sj_loading) {
        if (!placed || hsv.scene || hsv.gsm_st || hsv.ksm_st || reload_guard() || !local_in_world()) {
            sj_settle_since = 0;
            return;
        }
        if (!sj_settle_since) sj_settle_since = now;
        if (now - sj_settle_since < 2000000000ull || !sj_calm()) return;
        sj_loading = false;
        LOG("[seamless] save load settled: checking journal against loaded flags\n");
    }
    if (!placed || placed == sj_restored_placed || now - placed < 2000000000ull || !sj_calm()) return;
    sj_restored_placed = placed;
    // (G7) the playthrough of the save just placed: its profile and mode; another one opens its own journal
    if (splay_select()) {
        sj_journal_open();
        sj_hello_all();  // (our playthrough and mode, to everyone)
    }
    if (sj_unread) {  // (the journal's file is held by another program: nothing to compare with yet, and it is not written
        sj_seed_story();  // over; this runs again once it is read: sj_restore_again)
        return;
    }
    int have = 0, known = 0;
    if (sj.n && !sj_same_playthrough(&sj, sj_on_flag, NULL, &have, &known)) {
        // (a save of another playthrough copied into this profile: the profile's playthrough id says "same", its
        // flags say otherwise. Its journal and id are put aside, a new playthrough starts; the partners' journals
        // still bring this game what they did)
        char old[700], pt[660];
        long long t = (long long)time(NULL);
        snprintf(old, sizeof old, "%s.%lld.old", sj_path, t);
        // (its file cannot be moved: copied; neither: kept in memory until it can be written there. In both cases the
        // new journal is written over the file whole, never added behind the old one)
        bool moved = rename(sj_path, old) == 0, kept = moved || ss_copy_file(sj_path, old);
        if (!kept) sk_journal(old, &sj, sj_crc);
        else sj_journal_leave(old);
        sj_restores_forget();
        sj_flush.owed = false, sj_unsaved = !moved;
        snprintf(pt, sizeof pt, "%s/playthrough.txt", splay.dir);
        snprintf(old, sizeof old, "%s.%lld.old", pt, t);
        rename(pt, old);
        LOG("[seamless] loaded save: %d of the journal's first %d entries are on here: another playthrough; the "
            "journal is put aside%s and a new one starts\n", have, known, moved ? "" : kept ? " (copied)" : " (could NOT yet)");
        splay.id[0] = 0;
        splay_select();
        memset(&sj, 0, sizeof sj);
        passages_forget();
        sj_seed_forget();
        sj_catchup_restart();
        sj_hello_all();
        sj_seed_story();
        return;
    }
    sj_seed_story();
    cb_decide();
    if (!sj.n) return;
    int missing = 0, items = 0;
    bool own_pouch = !shared_inv_on() && !dbag_returning();
    for (int i = 0; i < sj.n; i++) {
        if (gdt_get_bool(sj.e[i].flag) != 0 || seamless_flag_own(sj.e[i].flag) || sw_training_reward(sj.e[i].flag)) continue;
        // (journal order: a step's earlier steps come back first)
        static int keep_c = -1;
        if (own_pouch && !sj.e[i].n_items && sj.e[i].kind == SJ_KIND_FLAG && sw_on_c(CRASHKEEP, &keep_c)) cr_bare_add(&cr_bare, sj.e[i].crc);
        bool again;
        int k = sj_pend_add(sj.e[i].kind, sj.e[i].flag, sj.e[i].origin, false, true, 0, &again);
        missing++;
        // Its reward with it: this save is from before both. Not after a death (the deathbag gives the pouch back) nor with
        // a shared pouch (the partners' is the right one). A small key only counts in its own shrine.
        if (k < 0 || !own_pouch) continue;
        for (int m = 0; m < sj.e[i].n_items; m++)
            if (strcmp(sj.e[i].items[m].name, FOUND_KEY_NAME) &&
                !(shared_rupees_on() && !strcmp(sj.e[i].items[m].name, FOUND_RUPEE_NAME)))
                sj_pend[k].e.items[sj_pend[k].e.n_items++] = sj.e[i].items[m], items++;
    }
    if (missing) LOG("[seamless] loaded save: %d journal steps missing here: set again (%d rewards with them)\n", missing, items);
}
static void sj_restore_again(void) { sj_restored_placed = 0; }  // (the journal was read late: compared with the save again)

static void sr_frame(Cpu *c, uint64_t now);  // (seamless_rewards.inc)
static void se_frame(uint64_t now);           // (seamless_ending.inc)
#include "seamless_trade_pouch.inc"
#include "seamless_trade_give.inc"
#include "seamless_ground.inc"
#include "seamless_deathbag.inc"
#include "seamless_loot.inc"
#include "seamless_crashbag.inc"
#include "seamless_walls.inc"
#include "seamless_feet.inc"
#include "seamless_orbs.inc"
#include "seamless_pieces.inc"
#include "seamless_onehit.inc"
#include "seamless_attempts.inc"
#include "seamless_safeback.inc"
#include "seamless_given.inc"

// Seamless G6: whose ledger the save being played belongs to. Also right for a save made before G7 has looked at it, or
// without co-op: the playthrough's id is read then, never made.
static bool st_who(StOwner *o, char *journal, size_t cap) {
    const char *root = sp_session_save_dir();
    char dir[600], path[640], play[SJ_UID_LEN] = "";
    int mode = seamless_mode_now();
    if (!root || !*root) return false;
    snprintf(dir, sizeof dir, "%s/seamless/%s", root, mode == 1 ? "expert" : "normal");
    if (splay.mode == mode && !strcmp(splay.dir, dir)) snprintf(play, sizeof play, "%s", splay.id);
    if (!sj_uid_ok(play)) {
        snprintf(path, sizeof path, "%s/playthrough.txt", dir);
        ss_id_read(path, "playthrough", play);
    }
    if (!sj_uid_ok(play)) return false;
    sid_load();
    if (!sj_uid_ok(sid.uid)) return false;
    *o = (StOwner){.mode = mode};
    strcpy(o->uid, sid.uid);
    strcpy(o->play, play);
    snprintf(journal, cap, "%s/g6-%s-%s.log", dir, play, sid.uid);
    return true;
}
// (lock held) create: co-op runs and G7 has identified the local profile and mode; else only a ledger that exists.
struct StOpen { StOwner owner; char journal[760]; bool create; };
static bool st_open_who(struct StOpen *o, bool create) {  // (the game thread: whose ledger. false: there is none to open)
    o->create = create;
    struct stat sb;
    if (!st_who(&o->owner, o->journal, sizeof o->journal)) { st_none = !create; return false; }
    for (int i = 0; i < HS_SLOTS; i++) snprintf(st_paths[i], sizeof st_paths[i], "%s/save_0/%d/game_data.sav", sp_session_save_dir(), i);
    if (!create && stat(o->journal, &sb) && errno == ENOENT) { st_none = true; return false; }
    return true;
}
static void st_open_run(const struct StOpen *o) {  // (up to eight saves read and as many receipts written: any thread)
    StStore *s = &st_store;
    const char *journal = o->journal, *paths[HS_SLOTS];
    for (int i = 0; i < HS_SLOTS; i++) paths[i] = st_paths[i];
    struct stat sb;
    bool missing = stat(journal, &sb) && errno == ENOENT;
    if (!st_acquire(s, journal, &o->owner, missing && o->create)) st_stop(s);
    else {
        st_first_marks(s, paths);
        if (st_accept) st_trust(s, st_before.ledger.t ? &st_before : NULL);
        else st_resume_slot(s, st_loaded_slot, st_loaded_slot >= 0 && st_loaded_slot < HS_SLOTS ? st_paths[st_loaded_slot] : NULL);
    }
    if (s->failed && !st_gifts_on()) {  // (DROPLEDGER alone: a save made without it is taken as it is, nobody has to say so)
        st_shutdown(s);
        bool gifts = !st_acquire(s, journal, &o->owner, false);
        for (int i = 0; !gifts && i < s->log.ledger.n; i++) gifts = !st_ground(&s->log.ledger.t[i]);
        if (gifts) st_stop(s);
        else st_trust(s, NULL), LOG("[seamless] ground: this save has no receipt: taken as it is\n");
    }
    st_accept = false;
    st_free(&st_before.ledger);
    st_in_n = st_ret_n = 0;
    st_early = !o->create;
    LOG("[seamless] G6 profile: %s (%d entries, %d owed)\n",
        s->failed ? "blocked" : s->frozen ? "awaiting first save" : "verified", s->log.ledger.n, s->log.n_owed);
}
static void st_open_profile(bool create) {  // (here and now: only where nothing may go on without it)
    struct StOpen o;
    if (st_open_who(&o, create)) st_open_run(&o);
}
static void *st_open_thread(void *p) {
    pthread_mutex_lock(&st_lock);
    st_open_run(p);
    free(p);
    st_work_done();
    return NULL;
}
// (lock held, the game thread) The same on a thread: st_enter says no until it is done.
static void st_open_start(bool create) {
    struct StOpen *o = malloc(sizeof *o);
    bool go = o && st_open_who(o, create);
    pthread_t t;
    __atomic_add_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);
    if (go && !pthread_create(&t, NULL, st_open_thread, o)) { pthread_detach(t); return; }
    if (go) st_open_run(o);
    free(o);
    st_work_done();
    pthread_mutex_lock(&st_lock);  // (the caller's)
}
static void st_profile_frame(void) {
    if (!st_enabled() || !sj_restore_checked() || !sj_uid_ok(splay.id) || !sj_uid_ok(sid.uid) || !st_enter()) return;
    static uint64_t opened;  // (the load whose ledger was asked for, +1)
    bool audit = false;
    StStore *s = &st_store;
    if (s->stream && (strcmp(s->log.owner.uid, sid.uid) || strcmp(s->log.owner.play, splay.id) ||
                      s->log.owner.mode != splay.mode)) {
        // (opened by a save before G7 found that this is another playthrough: its own ledger instead)
        if (!st_early) st_stop(s);
        else if (!s->epoch) st_shutdown(s);
    } else st_early = false;
    if (!s->stream && !s->failed && !hsv.kind) {
        opened = (uint64_t)st_load_gen + 1;
        st_open_start(true);
    } else if (opened == (uint64_t)st_load_gen + 1) opened = 0, audit = s->stream && !s->failed;
    pthread_mutex_unlock(&st_lock);
    if (audit) st_audit_pouch();
}

static void own_flags_frame(Cpu *c, uint64_t now);  // (seamless_rewards.inc)
static void seamless_frame(Cpu *c) {
    if (!(seamless_prog_on() || sj_own_on()) || !coop_net_on()) return;
    uint64_t now = plat_now_ns();
    sj_file_frame(now);
    if (sj_own_on()) {
        sj_restore_frame(now);
        dbag_frame(c, now);
        walls_frame(c, now);
    passage_frame(c, now);
        feet_frame(c, now);
        orbs_frame(now);
        pieces_frame(c, now);
        onehit_frame(c, now);
        attempts_frame(c, now);
        cr_frame(c, now);
        sj_pending_frame(c, now);
        own_flags_frame(c, now);
        return;
    }
    sj_restore_frame(now);
    st_profile_frame();
    st_give_frame(c, now);
    dbag_frame(c, now);
    sl_frame(c, now);
    walls_frame(c, now);
    passage_frame(c, now);
    feet_frame(c, now);
    orbs_frame(now);
    pieces_frame(c, now);
    onehit_frame(c, now);
    attempts_frame(c, now);
    cr_frame(c, now);
    sj_pending_frame(c, now);
    sj_steps_watch(c, now);
    sj_shrines_watch();
    sj_pictures_watch();
    sj_seed_frame();
    korok_count_frame(c);
    sj_catchup_frame(now);
    sr_frame(c, now);
    own_flags_frame(c, now);
    se_frame(now);
}
