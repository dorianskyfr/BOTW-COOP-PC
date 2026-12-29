// A reward is not lost when the game stops just after it (runtime/coop/seamless_given.h). No game, no network.
//   G1: our own step: the game is stopped before / after the flag, the item, the note, the save, the journal's line. In the
//       end we have one item, and the partner has one
//   G2: a partner's step, stopped between its journal line and its reward, and around the save: one item in the end
//   G3: the notes' file: cut anywhere, it gives nothing; whole, it gives back names, counts and bonuses
//   G4: when a save is asked: once settled, one a minute at most, again for what came after the save began
#include <stdio.h>
#include "coop/seamless_given.h"

static uint32_t crc(const char *s) {
    uint32_t c = 0xffffffffu;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xedb88320u & (uint32_t) - (int32_t)(c & 1));
    }
    return c ^ 0xffffffffu;
}
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
#define FLAG "Quest_Test_Finish"
static const SjItem gift = {"Weapon_Sword_004.b80000001.12", 1};

typedef struct { int flag, items; } Bag;       // what a save holds of it
static SjJournal jr;                           // our journal (its lines are on the disk at once)
static CrNotes notes;                          // our notes as the disk has them
static CrBare bare;

static int journal_items(void) { int k = sj_find(&jr, FLAG, crc); return k < 0 ? -1 : jr.e[k].n_items; }
static void record(int n) { sj_add(&jr, SJ_KIND_FLAG, FLAG, &gift, n, 0, 1, crc, NULL); }
static SjEntry entry(int n) {
    SjEntry e = {.kind = SJ_KIND_FLAG, .origin = -1, .time = 1};
    strcpy(e.flag, FLAG), e.crc = crc(FLAG), e.n_items = (uint8_t)n;
    if (n) e.items[0] = gift;
    return e;
}
static void through_file(void) {
    static char t[CR_TEXT + 1];
    cr_write(&notes, t, sizeof t, crc);
    CHECK(cr_read(&notes, t, crc) >= 0);
}
// The save is loaded in a new game: the notes, then the journal's restore (seamless_given.inc, sj_restore_frame).
static void load(Bag *me) {
    memset(&bare, 0, sizeof bare);
    through_file();
    int i = cr_find(&notes, FLAG);
    if (i >= 0) {
        SjEntry e = notes.e[i];
        int v = cr_verdict(&e, me->flag, journal_items());
        if (v == CR_JOURNAL) record(e.n_items);
        if (v != CR_KEEP) cr_drop(&notes, FLAG);
    }
    if (journal_items() >= 0 && !me->flag) {
        me->flag = 1, me->items += journal_items();
        if (!journal_items()) cr_bare_add(&bare, crc(FLAG));
    }
}
// A partner's whole copy comes (sj_pending_frame). its: how many items it has.
static void copy_comes(Bag *me, int its) {
    if (!me->flag) me->flag = 1, me->items += its, cr_bare_drop(&bare, crc(FLAG));
    else if (cr_bare_owed(&bare, crc(FLAG), journal_items(), its)) me->items += its, cr_bare_drop(&bare, crc(FLAG));
    if (journal_items() <= 0) record(its);
}

static void own_step(void) {
    // 0 flag and item in the game; 1 noted (flag alone); 2 noted with its item; 3 in the journal and told; 4 the note is gone
    for (int stop = 0; stop <= 5; stop++)
        for (int save = -1; save < stop; save++)  // (the last save: after that step; -1: from before all of it)
            for (int told = 0; told <= 1; told++) {
                Bag me = {0}, disk = {0}, partner = {0};
                memset(&jr, 0, sizeof jr), memset(&notes, 0, sizeof notes);
                SjEntry e;
                for (int s = 0; s < stop; s++) {
                    if (s == 0) me.flag = 1, me.items = 1;
                    if (s == 1) e = entry(0), cr_put(&notes, &e);
                    if (s == 2) e = entry(1), cr_put(&notes, &e);
                    if (s == 3) { record(1); if (told) partner = (Bag){1, 1}; }
                    if (s == 4) cr_drop(&notes, FLAG);
                    if (s == save) disk = me;
                }
                me = disk;
                load(&me);
                if (!me.flag) {  // (still to be done here: done now, as the first time)
                    CHECK(journal_items() < 0);
                    me.flag = 1, me.items++;
                    record(1), cr_drop(&notes, FLAG);
                }
                bool unseen = journal_items() < 0;
                if (!partner.flag && journal_items() >= 0) partner.flag = 1, partner.items += journal_items();
                CHECK(me.flag == 1 && me.items == 1);
                CHECK(partner.items == (unseen ? 0 : 1) && partner.flag == partner.items);  // (never the step without its reward)
                CHECK(unseen == (save >= 0 && stop <= 2));  // (saved, and stopped before the reward was noted: a quarter of a second)
                Bag again = me;  // (loaded once more: nothing on top)
                load(&again);
                CHECK(again.items == 1 && notes.n == 0);
                Bag old = {0};  // (and from the old save, once the journal has it)
                if (!unseen) load(&old);
                CHECK(unseen || old.items == 1);
            }
}
static void partner_step(void) {
    // 0 the flag here; 1 the journal's line; 2 the item here; 3 the line with its item
    for (int stop = 0; stop <= 4; stop++)
        for (int save = 0; save <= 1; save++)
            for (int twice = 0; twice <= 1; twice++) {
                Bag me = {0}, disk = {0};
                memset(&jr, 0, sizeof jr), memset(&notes, 0, sizeof notes);
                for (int s = 0; s < stop; s++) {
                    if (s == 0) me.flag = 1;
                    if (s == 1) record(0);
                    if (s == 2) me.items = 1;
                    if (s == 3) record(1);
                }
                if (save && stop == 4) disk = me;  // (flag and item come in the same moment: no save between them)
                me = disk;
                load(&me);
                if (twice) { me = disk; load(&me); }
                copy_comes(&me, 1), copy_comes(&me, 1);
                CHECK(me.flag == 1 && me.items == 1);
                me = disk;
                load(&me), copy_comes(&me, 1);
                CHECK(me.items == 1 && jr.n == 1);
            }
    // The save has the step, its journal line has no reward: nobody can say whether the bag has it. Not given.
    Bag me = {1, 1};
    memset(&jr, 0, sizeof jr), record(0);
    load(&me), copy_comes(&me, 1);
    CHECK(me.items == 1);
    cr_bare_add(&bare, 7);
    CHECK(cr_beside(&bare, 7, true, false, 1) && cr_beside(&bare, 7, false, true, 1));
    CHECK(!cr_beside(&bare, 7, true, false, 0) && !cr_beside(&bare, 7, false, false, 1) && !cr_beside(&bare, 8, true, false, 1));
}
static void file(void) {
    static char t[CR_TEXT + 1], cut[CR_TEXT + 1];
    CrNotes a = {0}, b;
    SjEntry e = entry(1);
    CHECK(cr_put(&a, &e) && !cr_put(&a, &e));
    e = entry(0), strcpy(e.flag, "MainField_TBox_Field_Iron_123"), e.crc = crc(e.flag);
    CHECK(cr_put(&a, &e) && a.n == 2);
    size_t n = cr_write(&a, t, sizeof t, crc);
    CHECK(cr_read(&b, t, crc) == 2 && !strcmp(b.e[0].items[0].name, gift.name) && b.e[0].items[0].count == 1);
    for (size_t i = 0; i + 1 < n; i++) {
        memcpy(cut, t, i), cut[i] = 0;
        CHECK(cr_read(&b, cut, crc) == -1 && b.n == 0);
    }
    for (int i = 0; i < 40; i++) snprintf(e.flag, sizeof e.flag, "Step_%d", i), e.crc = crc(e.flag), cr_put(&a, &e);
    CHECK(a.n == CR_NOTES && cr_find(&a, "Step_39") >= 0 && cr_find(&a, "Step_0") < 0);
    CHECK(cr_write(&a, t, sizeof t, crc) < CR_TEXT && cr_read(&b, t, crc) == CR_NOTES);
    // the verdicts one by one
    SjEntry paid = entry(1), unseen = entry(0), plain = entry(0);
    strcpy(plain.flag, "Quest_Test_Step1");
    CHECK(cr_verdict(&paid, -1, -1) == CR_KEEP && cr_verdict(&paid, 0, -1) == CR_KEEP && cr_verdict(&paid, 1, -1) == CR_JOURNAL);
    CHECK(cr_verdict(&paid, 1, 0) == CR_JOURNAL && cr_verdict(&paid, 1, 1) == CR_DROP && cr_verdict(&paid, 0, 1) == CR_DROP);
    CHECK(cr_verdict(&unseen, 1, -1) == CR_UNSURE && cr_verdict(&plain, 1, -1) == CR_JOURNAL && cr_verdict(&plain, 1, 0) == CR_DROP);
}
#define S 1000000000ull
static int asked_at(CrSave *s, int from, int to, bool can) {  // the first second it is due
    for (int t = from; t <= to; t++) if (cr_save_due(s, (uint64_t)t * S, can)) return t;
    return -1;
}
static void saves(void) {
    CrSave s = {0};
    CHECK(asked_at(&s, 1, 100, true) == -1);
    s.calm_ns = 0, cr_save_want(&s, 100 * S), cr_save_want(&s, 103 * S);
    CHECK(asked_at(&s, 100, 200, false) == -1);
    CHECK(asked_at(&s, 200, 300, true) == 202);                      // (calm for a while first)
    cr_save_asked(&s, 202 * S, false);
    CHECK(asked_at(&s, 203, 300, true) == 217);                      // refused: again later
    cr_save_asked(&s, 217 * S, true), cr_save_begun(&s, 217 * S);
    cr_save_want(&s, 218 * S);                                       // bought while it is written: not in it
    cr_save_done(&s);
    CHECK(s.first_ns == 218 * S && asked_at(&s, 219, 400, true) == 277);
    cr_save_begun(&s, 277 * S), cr_save_done(&s);
    CHECK(!s.first_ns && asked_at(&s, 278, 900, true) == -1);
    cr_save_want(&s, 900 * S), cr_save_loaded(&s);                   // an older save is loaded: nothing to save
    CHECK(asked_at(&s, 901, 999, true) == -1);
    cr_save_want(&s, 1000 * S), cr_save_begun(&s, 1001 * S);         // a save that never ended covers nothing
    CHECK(s.first_ns && asked_at(&s, 1002, 1100, true) == 1061);
}
int main(void) {
    own_step(), partner_step(), file(), saves();
    printf(fails ? "%d failures\n" : "given: ok\n", fails);
    return fails != 0;
}