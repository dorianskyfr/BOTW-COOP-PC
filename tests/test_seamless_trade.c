// Unit tests for the BOTW Seamless Coop trade ledger (runtime/coop/seamless_trade.h). No game, no network.
//   clang -O1 -Wall -Wno-unused-function -Iruntime tests/test_seamless_trade.c runtime/update_crypto.c -o build/tests/test_seamless_trade.exe
#include <stdio.h>
#include <unistd.h>

#define ST_SAVE_BYTES 16384  // (small saves: hundreds of them are written here)
#include "coop/seamless_trade_store.h"
#include "coop/seamless_trade_wire.h"
#include "coop/seamless_trade_catalog.h"
#include "coop/seamless_ground.h"

static int fails;
#define CHECK(x)                                                        \
    do {                                                                \
        if (!(x)) {                                                     \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);         \
            fails++;                                                    \
        }                                                               \
    } while (0)

static const char *A = "0123456789abcdef0123456789abcdef", *B = "fedcba9876543210fedcba9876543210";
static StTrade mk(const char *tid, int role, const char *item, int type, int count, int value, unsigned mod) {
    StTrade t;
    memset(&t, 0, sizeof t);
    snprintf(t.tid, sizeof t.tid, "%s", tid);
    snprintf(t.giver, sizeof t.giver, "%s", A), snprintf(t.receiver, sizeof t.receiver, "%s", B);
    snprintf(t.item, sizeof t.item, "%s", item);
    t.type = type, t.count = count, t.value = value, t.mod = mod, t.modval = mod ? 10 : 0, t.role = (uint8_t)role;
    return t;
}
static const char *T1 = "11111111111111111111111111111111", *T2 = "22222222222222222222222222222222";

// a weapon with its bonus: giver INTENT -> ESCROW -> DELIVERED; receiver DELIVERED; repeats are idempotent
static void t1(void) {
    static StLedger g, r;
    StTrade w = mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, 0x1);
    CHECK(st_apply(&g, &w, ST_INTENT, 1) == 1);
    CHECK(st_apply(&g, &w, ST_ESCROW, 2) == 1);
    CHECK(st_apply(&g, &w, ST_ESCROW, 3) == 0);  // (a resend after a reconnect)
    StTrade wr = w;
    wr.role = ST_RECEIVER;
    CHECK(st_apply(&r, &wr, ST_DELIVERED, 4) == 1);
    CHECK(st_apply(&r, &wr, ST_DELIVERED, 5) == 0);  // (the offer again: no second item)
    CHECK(st_apply(&r, &wr, ST_CANCELLED, 6) == -1);  // (delivered: a cancel cannot take it back)
    CHECK(st_apply(&g, &w, ST_DELIVERED, 7) == 1);
    CHECK(st_apply(&g, &w, ST_REVERTED, 8) == -1);    // (delivered: never back to the giver too)
    CHECK(g.n == 1 && g.t[0].state == ST_DELIVERED && g.t[0].value == 2700 && g.t[0].mod == 1);
    // the same id with another item: refused
    StTrade other = mk(T1, ST_GIVER, "Weapon_Sword_001", 0, 1, 2700, 0x1);
    CHECK(st_apply(&g, &other, ST_DELIVERED, 9) == -1);
}

// refused (pouch full): giver ESCROW -> REVERTED; a cancel before the debit; a receiver's cancel ack
static void t2(void) {
    static StLedger g, r;
    StTrade m = mk(T2, ST_GIVER, "Item_Fruit_A", 7, 5, 5, 0);
    CHECK(st_apply(&g, &m, ST_INTENT, 1) == 1 && st_apply(&g, &m, ST_ESCROW, 2) == 1);
    CHECK(st_apply(&g, &m, ST_REVERTED, 3) == 1 && st_final(g.t[0].state));
    CHECK(st_apply(&g, &m, ST_DELIVERED, 4) == -1);
    StTrade c = mk("33333333333333333333333333333333", ST_GIVER, "Weapon_Bow_033", 1, 1, 2000, 0);
    CHECK(st_apply(&g, &c, ST_INTENT, 5) == 1 && st_apply(&g, &c, ST_CANCELLED, 6) == 1);
    CHECK(st_apply(&g, &c, ST_ESCROW, 7) == -1);  // (cancelled: the item never leaves)
    StTrade cr = c;
    cr.role = ST_RECEIVER;
    CHECK(st_apply(&r, &cr, ST_CANCELLED, 8) == 1 && st_apply(&r, &cr, ST_DELIVERED, 9) == -1);
    // bad trades
    StTrade bad = mk("44444444444444444444444444444444", ST_GIVER, "Bad Name", 0, 1, 10, 0);
    CHECK(st_apply(&g, &bad, ST_INTENT, 1) == -1);
    bad = mk("44444444444444444444444444444444", ST_GIVER, "Item_Fruit_A", 7, 5, 4, 0);  // (stack: value = count)
    CHECK(st_apply(&g, &bad, ST_INTENT, 1) == -1);
    bad = mk("44444444444444444444444444444444", ST_GIVER, "Obj_HeroSoul_Zora", 9, 1, 1, 0);  // (key item)
    CHECK(st_apply(&g, &bad, ST_INTENT, 1) == -1);
    bad = mk("44444444444444444444444444444444", ST_GIVER, "Weapon_Sword_001", 0, 1, 10, 0);
    snprintf(bad.receiver, sizeof bad.receiver, "%s", A);  // (to oneself)
    CHECK(st_apply(&g, &bad, ST_INTENT, 1) == -1);
}

// the file: lines written and replayed give the same ledger; a broken line is rejected
static void t3(void) {
    static StLedger g, back;
    StTrade w = mk(T1, ST_GIVER, "Weapon_Shield_003", 3, 1, 2200, 0x40);
    char lines[8][256];
    int n = 0;
    st_apply(&g, &w, ST_INTENT, 10), st_format(&g.t[0], lines[n++], 256);
    st_apply(&g, &w, ST_ESCROW, 11), st_format(&g.t[0], lines[n++], 256);
    st_apply(&g, &w, ST_DELIVERED, 12), st_format(&g.t[0], lines[n++], 256);
    for (int i = 0; i < n; i++) CHECK(st_replay(&back, lines[i]));
    CHECK(!st_replay(&back, "garbage\n"));
    CHECK(back.n == 1 && back.t[0].state == ST_DELIVERED && back.t[0].mod == 0x40 && back.t[0].modval == 10 &&
          back.t[0].value == 2200 && back.t[0].time == 12);
    // an illegal order in a file (DELIVERED then INTENT) is refused
    char again[256];
    StTrade x = back.t[0];
    x.state = ST_INTENT;
    st_format(&x, again, sizeof again);
    CHECK(!st_replay(&back, again) && back.t[0].state == ST_DELIVERED);
}

// Slots on opposite sides of the debit, followed by either an ACK or a refund.
static void t4(void) {
    static StLedger before, saved, now;
    static int32_t delta[ST_MAX];
    StTrade t = mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, 0);
    CHECK(st_apply(&saved, &t, ST_INTENT, 1) == 1);
    CHECK(st_apply(&saved, &t, ST_ESCROW, 2) == 1);
    CHECK(st_copy(&now, &saved));
    CHECK(st_apply(&now, &t, ST_DELIVERED, 3) == 1);
    CHECK(st_reload_plan(&now, &saved, delta) && delta[0] == 0);
    CHECK(st_reload_plan(&now, &before, delta) && delta[0] == -1);
    CHECK(st_copy(&now, &saved));
    CHECK(st_apply(&now, &t, ST_REVERTED, 4) == 1);
    CHECK(st_reload_plan(&now, &saved, delta) && delta[0] == 1);
    CHECK(st_reload_plan(&now, &before, delta) && delta[0] == 0);
    CHECK(!st_reload_plan(&now, NULL, delta));
    t.role = ST_RECEIVER;
    CHECK(st_apply(&before, &t, ST_DELIVERED, 1) == 1);
    CHECK(!st_reload_plan(&now, &before, delta));
    CHECK(st_reload_plan(&before, &before, delta) && delta[0] == 0);
    CHECK(st_reload_plan(&before, &(StLedger){0}, delta) && delta[0] == 1);
}

static void malformed(void) {
    static StLedger l;
    StTrade t = mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, UINT32_MAX);
    char line[ST_LINE];
    t.state = ST_ESCROW;
    st_format(&t, line, sizeof line);
    CHECK(!st_replay(&l, line) && !l.n);
    t.state = ST_INTENT;
    int len = st_format(&t, line, sizeof line);
    line[len - 1] = 0;
    CHECK(!st_replay(&l, line) && !l.n);
    strcat(line, "\n");
    CHECK(st_replay(&l, line));
    CHECK(!st_replay(&l, line));
    t.type = 1, t.state = ST_ESCROW;
    st_format(&t, line, sizeof line);
    CHECK(!st_replay(&l, line) && l.t[0].state == ST_INTENT);
    CHECK(st_apply(&l, &t, ST_ESCROW, 1) == -1);
}

// several trades at once (8 players: each gives to the next), all independent
static void t5(void) {
    static StLedger l;
    for (int i = 0; i < 8; i++) {
        char tid[33];
        snprintf(tid, sizeof tid, "%032x", i + 1);
        StTrade t = mk(tid, ST_GIVER, "Item_Enemy_00", 7, 3, 3, 0);
        CHECK(st_apply(&l, &t, ST_INTENT, i) == 1 && st_apply(&l, &t, ST_ESCROW, i) == 1);
    }
    CHECK(l.n == 8);
    for (int i = 0; i < 8; i++) CHECK(l.t[i].state == ST_ESCROW);
}

static void disk(void) {
    static StLog log;
    static StLedger saved;
    StOwner owner = { "0123456789abcdef0123456789abcdef", "11111111111111111111111111111111", 0 };
    StTrade t = mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, 1);
    FILE *f = tmpfile();
    CHECK(f != NULL);
    if (!f) return;
    CHECK(!st_open(&log, f, &owner, false, 0, NULL));
    CHECK(st_open(&log, f, &owner, true, 0, NULL));
    long start = log.end;
    CHECK(st_commit(&log, &t, ST_INTENT, 1) == 1);
    CHECK(st_commit(&log, &t, ST_ESCROW, 2) == 1);
    long debit = log.end;
    CHECK(st_commit(&log, &t, ST_ESCROW, 3) == 0 && log.end == debit);
    CHECK(st_commit(&log, &t, ST_REVERTED, 4) == 1);
    StTrade incoming = mk(T2, ST_RECEIVER, "Item_Fruit_A", 7, 3, 3, 0);
    CHECK(st_commit(&log, &incoming, ST_DELIVERED, 5) == -1);
    strcpy(incoming.giver, B), strcpy(incoming.receiver, A);
    CHECK(st_commit(&log, &incoming, ST_DELIVERED, 6) == 1);
    CHECK(!st_open(&log, f, &owner, true, 0, NULL));
    owner.mode = 1;
    CHECK(!st_open(&log, f, &owner, false, 0, NULL));
    owner.mode = 0;
    strcpy(owner.uid, B);
    CHECK(!st_open(&log, f, &owner, false, 0, NULL));
    strcpy(owner.uid, A);
    CHECK(!st_open(&log, f, &owner, false, debit - 1, &saved));
    CHECK(st_open(&log, f, &owner, false, start, &saved) && saved.n == 0);
    CHECK(st_open(&log, f, &owner, false, debit, &saved) && saved.n == 1);
    static int32_t delta[ST_MAX];
    CHECK(st_reload_plan(&log.ledger, &saved, delta) && delta[0] == 1 && delta[1] == 3);  // (in units: three apples)
    CHECK(st_commit(&log, &incoming, ST_DELIVERED, 7) == 0);
    CHECK(fputs("partial", f) >= 0);
    StTrade next = mk("33333333333333333333333333333333", ST_GIVER, "Item_Fruit_A", 7, 2, 2, 0);
    CHECK(st_commit(&log, &next, ST_INTENT, 8) == -2 && log.ledger.n == 2 && !log.file);
    // (the unfinished line goes: nothing was done after it)
    CHECK(st_open(&log, f, &owner, false, debit, &saved) && log.ledger.n == 2);
    CHECK(st_commit(&log, &next, ST_INTENT, 9) == 1 && st_open(&log, f, &owner, false, debit, &saved) && log.ledger.n == 3);
    fclose(f);
}

static void crossed(void) {
    static StLog a, b;
    StOwner oa = { "0123456789abcdef0123456789abcdef", "11111111111111111111111111111111", 0 };
    StOwner ob = oa;
    strcpy(ob.uid, B);
    FILE *fa = tmpfile(), *fb = tmpfile();
    CHECK(fa && fb);
    if (!fa || !fb) return;
    CHECK(st_open(&a, fa, &oa, true, 0, NULL) && st_open(&b, fb, &ob, true, 0, NULL));
    StTrade t = mk(T1, ST_GIVER, "Weapon_Bow_033", 1, 1, 2345, 2);
    CHECK(st_commit(&a, &t, ST_INTENT, 1) == 1 && st_commit(&a, &t, ST_ESCROW, 2) == 1);
    t = a.ledger.t[0];
    CHECK(st_offer(&b, B, &t, false, true, 3) == ST_IGNORE);
    CHECK(st_offer(&b, A, &t, false, false, 3) == ST_WAIT && !b.ledger.n);
    CHECK(st_offer(&b, A, &t, false, true, 4) == ST_ADD);
    StTrade got = t;
    got.role = ST_RECEIVER;
    CHECK(st_commit(&b, &got, ST_DELIVERED, 5) == 1);
    // Lost ACK, receiver restarts, then a late cancellation crosses the retry.
    CHECK(st_open(&b, fb, &ob, false, 0, NULL));
    CHECK(st_offer(&b, A, &t, true, false, 6) == ST_ACK);
    CHECK(st_offer(&b, A, &t, false, true, 7) == ST_ACK);
    got = b.ledger.t[0];
    CHECK(st_answer(&a, A, &got, true) == ST_IGNORE);
    got.modval++;
    CHECK(st_answer(&a, B, &got, true) == ST_IGNORE);
    got.modval--;
    CHECK(st_answer(&a, B, &got, false) == ST_CONFIRM);
    CHECK(st_commit(&a, &t, ST_DELIVERED, 8) == 1);
    CHECK(st_answer(&a, B, &got, true) == ST_IGNORE);
    // Cancellation arrives first. The late offer must never issue an add.
    t = mk(T2, ST_GIVER, "NormalArrow", 2, 15, 15, 0);
    CHECK(st_commit(&a, &t, ST_INTENT, 9) == 1 && st_commit(&a, &t, ST_ESCROW, 10) == 1);
    t = a.ledger.t[1];
    CHECK(st_offer(&b, A, &t, true, false, 11) == ST_NACK);
    CHECK(st_open(&b, fb, &ob, false, 0, NULL));
    CHECK(st_offer(&b, A, &t, false, true, 12) == ST_NACK);
    got = b.ledger.t[1];
    CHECK(st_answer(&a, B, &got, false) == ST_WAIT);
    CHECK(st_answer(&a, B, &got, true) == ST_RETURN);
    CHECK(st_commit(&a, &t, ST_REVERTED, 13) == 1);
    CHECK(st_answer(&a, B, &got, true) == ST_IGNORE);
    fclose(fa);
    fclose(fb);
    t = mk(T1, ST_GIVER, "Weapon_Bow_071", 1, 1, 1, 0);
    CHECK(!st_trade_ok(&t));
    t = mk(T1, ST_GIVER, "Weapon_Sword_070", 0, 1, 1, 0);
    CHECK(!st_trade_ok(&t));
    t = mk(T1, ST_GIVER, "Obj_HeroSoul_Zora", 7, 1, 1, 0);
    CHECK(!st_trade_ok(&t));
}

static void slots(void) {
    static StLog log;
    static StLedger scratch;
    static int32_t delta[ST_MAX];
    StOwner owner = { "0123456789abcdef0123456789abcdef", "11111111111111111111111111111111", 0 };
    FILE *f = tmpfile(), *save = tmpfile(), *marker = tmpfile(), *other = tmpfile();
    CHECK(f && save && marker && other);
    if (!f || !save || !marker || !other) return;
    CHECK(st_open(&log, f, &owner, true, 0, NULL));
    StTrade t = mk(T1, ST_GIVER, "Weapon_Spear_001", 0, 1, 200, 1);
    CHECK(st_commit(&log, &t, ST_INTENT, 1) == 1 && st_commit(&log, &t, ST_ESCROW, 2) == 1);
    CHECK(!st_mark(&log, save, marker));  // empty slot
    CHECK(fputs("slot A", save) >= 0 && fputs("slot B", other) >= 0);
    CHECK(st_mark(&log, save, marker));
    CHECK(!st_mark(&log, save, marker));  // do not overwrite an existing marker
    CHECK(st_commit(&log, &t, ST_DELIVERED, 3) == 1);
    CHECK(!st_restore(&log, f, &owner, other, marker, &scratch, delta) && !log.file);
    CHECK(st_restore(&log, f, &owner, save, marker, &scratch, delta) && delta[0] == 0);
    CHECK(scratch.t[0].state == ST_ESCROW && log.ledger.t[0].state == ST_DELIVERED);
    // Alter a timestamp in the saved prefix. It would still parse as a valid ledger.
    CHECK(!fseek(f, 0, SEEK_SET));
    char line[ST_LINE];
    CHECK(fgets(line, sizeof line, f) && fgets(line, sizeof line, f));
    CHECK(!fseek(f, -2, SEEK_CUR) && fputc('9', f) == '9');
    CHECK(!st_restore(&log, f, &owner, save, marker, &scratch, delta) && !log.file);
    fclose(marker);
    fclose(save);
    fclose(other);
    fclose(f);
}

static void storage(void) {
    char journal[128], path[128], mark[160];
    snprintf(journal, sizeof journal, "g6-test-%ld.log", (long)getpid());
    snprintf(path, sizeof path, "g6-test-%ld.sav", (long)getpid());
    snprintf(mark, sizeof mark, "%s.2.mark", journal);
    static StStore s, other;
    StOwner owner = {"0123456789abcdef0123456789abcdef", "11111111111111111111111111111111", 0};
    static uint8_t bytes[ST_SAVE_BYTES];
    FILE *save = fopen(path, "wbx");
    CHECK(save != NULL);
    if (!save) return;
    CHECK(fwrite(bytes, 1, sizeof bytes, save) == sizeof bytes && !fclose(save));
    if (!st_acquire(&s, journal, &owner, true)) {
        CHECK(false);
        remove(path);
        return;
    }
    CHECK(!st_acquire(&other, journal, &owner, false));
    st_shutdown(&other);
    StWrite w = {.epoch = 1};
    uc_sha256_init(&w.hash);
    st_write_chunk(&w, bytes, 0, 100, 99);
    CHECK(w.bad && !w.bytes);
    w.bad = false;
    st_write_chunk(&w, bytes, 10, 10, 10);
    CHECK(w.bad);
    w.bad = false;
    st_write_chunk(&w, bytes, 0, 100, 100);
    st_write_chunk(&w, bytes + 100, 100, sizeof bytes - 100, sizeof bytes - 100);
    uint8_t digest[32];
    uc_sha256_final(&w.hash, digest);
    CHECK(!w.bad && w.bytes == ST_SAVE_BYTES);
    StTrade t = mk(T1, ST_GIVER, "Item_Fruit_A", 7, 1, 1, 0);
    CHECK(st_resume_slot(&s, 2, path) && s.frozen);
    CHECK(st_begin_save(&s, 1));
    CHECK(st_record(&s, &t, ST_INTENT, 1) == -1);
    CHECK(!st_publish(&s, 2, path, digest) && s.failed); // no successful close
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(st_begin_save(&s, 2) && st_closed(&s, 2, 1, true));
    CHECK(!st_publish(&s, 2, path, digest) && s.failed); // wrong slot
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(st_begin_save(&s, 3) && st_closed(&s, 3, 2, true));
    CHECK(st_publish(&s, 2, path, digest) && !s.frozen);
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(st_resume_slot(&s, 2, path) && !s.frozen);
    for (int i = 1; i <= 600; i++) {
        snprintf(t.tid, sizeof t.tid, "%032x", i);
        CHECK(st_record(&s, &t, ST_INTENT, i) == 1);
    }
    CHECK(st_begin_save(&s, 4) && st_closed(&s, 4, 2, true));
    CHECK(st_publish(&s, 2, path, digest));
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(st_check_slot(&s, 2, path) && s.log.ledger.n == 600);
    snprintf(t.tid, sizeof t.tid, "%032x", 1);
    CHECK(st_record(&s, &t, ST_INTENT, 601) == 0);
    CHECK(st_record(&s, &t, ST_ESCROW, 602) == 1);
    // This save predates the debit: it is owed, and stays owed through a save made before it is applied.
    CHECK(st_check_slot(&s, 2, path) && s.log.n_owed == 1 && s.log.owed[0].d == -1 && !strcmp(s.log.owed[0].tid, t.tid));
    CHECK(st_begin_save(&s, 5) && st_closed(&s, 5, 2, true) && st_publish(&s, 2, path, digest));
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(st_check_slot(&s, 2, path) && s.log.n_owed == 1 && s.log.owed[0].d == -1);
    // Applied, then the gift is refused and comes back: the same old save is owed nothing any more once saved.
    s.log.n_owed = 0;
    CHECK(st_begin_save(&s, 6) && st_closed(&s, 6, 2, true) && st_publish(&s, 2, path, digest));
    CHECK(st_check_slot(&s, 2, path) && s.log.n_owed == 0);
    CHECK(st_record(&s, &t, ST_REVERTED, 603) == 1);
    CHECK(st_check_slot(&s, 2, path) && s.log.n_owed == 1 && s.log.owed[0].d == 1);
    st_shutdown(&s);
    // A save without a receipt blocks trades until the player accepts it as it is.
    CHECK(st_acquire(&s, journal, &owner, false) && !st_check_slot(&s, 3, path) && s.failed);
    CHECK(st_record(&s, &t, ST_DELIVERED, 604) == -2);
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false) && st_trust(&s, NULL) && !s.frozen);
    st_shutdown(&s);
    CHECK(st_acquire(&s, journal, &owner, false));
    CHECK(!st_begin_save(&s, 7) && s.failed); // unresolved restore cannot be overwritten
    st_shutdown(&s);
    CHECK(remove(journal) == 0);
    CHECK(!st_acquire(&s, journal, &owner, true) && s.failed);
    st_shutdown(&s);
    remove(mark);
    remove(path);
}

// ---- a whole player: a pouch, a world with items on the ground, eight save slots and the ledger. Killing the game keeps the
// files only, as in the real thing. One kind of item, so "how many exist" is a plain sum.
void seamless_trade_open(StWrite *w, const char *path) { (void)w, (void)path; }
void seamless_trade_closed(StWrite *w, bool ok) { (void)w, (void)ok; }
typedef struct { int32_t pouch, ground; } Game;
typedef struct {
    StStore s;
    StOwner owner;
    char base[80], path[8][100];
    const char *paths[8];
    Game g;
    int32_t room;       // the pouch holds no more than that
    uint64_t epoch;
    int loaded;
} Player;
static Player pa, pb;
static uint8_t image[ST_SAVE_BYTES];
static Player *writing;  // (the file worker's store)
void seamless_trade_ready(StWrite *w, const uint8_t hash[32]) { CHECK(st_prepare(&writing->s, w->epoch, w->slot, hash)); }

static void p_clean(Player *p) {
    static const char *const tail[] = {"", ".tmp", ".next"};
    st_shutdown(&p->s);
    remove(p->base);
    for (int i = 0; i < 24; i++) {
        char f[140];
        snprintf(f, sizeof f, "%s.%d.mark%s", p->base, i / 3, tail[i % 3]);
        remove(f);
    }
    for (int i = 0; i < 8; i++) remove(p->path[i]);
}
static void p_init(Player *p, const char *uid, const char *play, char name, int32_t pouch, int32_t ground) {
    snprintf(p->base, sizeof p->base, "g6-sim-%ld-%c.log", (long)getpid(), name);
    for (int i = 0; i < 8; i++) snprintf(p->path[i], sizeof p->path[i], "g6-sim-%ld-%c-%d.sav", (long)getpid(), name, i), p->paths[i] = p->path[i];
    p_clean(p);
    p->owner = (StOwner){.mode = 0};
    strcpy(p->owner.uid, uid), strcpy(p->owner.play, play);
    p->g = (Game){pouch, ground}, p->room = 999, p->loaded = -1;
}
static void p_image(const Player *p) { memcpy(image, &p->g, sizeof p->g); }
static bool p_open(Player *p) {  // (as st_open_profile)
    struct stat sb;
    bool create = stat(p->base, &sb) != 0;
    if (!st_acquire(&p->s, p->base, &p->owner, create)) return st_stop(&p->s);
    st_first_marks(&p->s, p->paths);
    return st_resume_slot(&p->s, p->loaded, p->loaded >= 0 ? p->path[p->loaded] : NULL);
}
static void p_kill(Player *p) { st_shutdown(&p->s), p->g = (Game){-1, -1}; }
static bool p_load(Player *p, int slot) {
    st_shutdown(&p->s);
    FILE *f = fopen(p->path[slot], "rb");
    CHECK(f && fread(&p->g, sizeof p->g, 1, f) == 1);
    if (f) fclose(f);
    p->loaded = slot;
    return p_open(p);
}
// A save, stopped after `steps` of its steps: begun, receipt ahead, file complete, closed, published.
#define SAVE_STEPS 5
static bool p_save(Player *p, int slot, int steps) {
    StWrite w = {.epoch = ++p->epoch, .slot = slot};
    uint8_t hash[32];
    uc_sha256_init(&w.hash);
    writing = p;
    if (steps < 1) return true;
    if (!st_begin_save(&p->s, w.epoch)) return false;
    p->s.opened = true;
    p_image(p);
    if (steps < 2) return true;
    st_write_chunk(&w, image, 0, 4096, 4096);
    st_write_ahead(&w, image + 4096, 4096, ST_SAVE_BYTES - 4096);
    if (steps < 3) return true;
    st_write_chunk(&w, image + 4096, 4096, ST_SAVE_BYTES - 4096, ST_SAVE_BYTES - 4096);
    FILE *f = fopen(p->path[slot], "wb");
    CHECK(f && fwrite(image, 1, sizeof image, f) == sizeof image && !fclose(f));
    if (steps < 4) return true;
    uc_sha256_final(&w.hash, hash);
    if (!st_closed(&p->s, w.epoch, slot, !w.bad && w.bytes == ST_SAVE_BYTES)) return false;
    return steps < 5 || st_publish(&p->s, slot, p->path[slot], hash);
}
static void p_raw_save(Player *p, int slot) {  // (a save the mod knows nothing of)
    p_image(p);
    FILE *f = fopen(p->path[slot], "wb");
    CHECK(f && fwrite(image, 1, sizeof image, f) == sizeof image && !fclose(f));
}
static int32_t p_move(void *ctx, const StOwed *o, const StTrade *t) {
    Player *p = ctx;
    if (o->d > 0) return p->g.pouch + t->count > p->room ? 0 : (p->g.pouch += t->count, t->count);
    int32_t n = p->g.pouch < t->count ? p->g.pouch : t->count;
    return p->g.pouch -= n, n;
}
static void p_pay(Player *p) { if (p->s.log.file && !p->s.frozen) st_settle(&p->s.log, p_move, p); }
static void p_pick(Player *p) { p->g.pouch += p->g.ground, p->g.ground = 0; }

// One offer from pa to pb with the answer, as the frames do. false: nothing left to offer.
static int64_t clock_now;
static bool exchange(void) {
    for (int i = 0; i < pa.s.log.ledger.n; i++) {
        StTrade t = pa.s.log.ledger.t[i];
        if (!st_may_offer(&pa.s.log, &t)) continue;
        int d = st_offer(&pb.s.log, pa.owner.uid, &t, false, true, ++clock_now);
        StTrade in = t;
        in.role = ST_RECEIVER;
        if (d == ST_ADD) {
            pb.g.pouch += t.count;
            CHECK(st_record(&pb.s, &in, ST_DELIVERED, ++clock_now) == 1);
        } else CHECK(d == ST_ACK);
        in = pb.s.log.ledger.t[st_find(&pb.s.log.ledger, t.tid)];
        CHECK(st_answer(&pa.s.log, pb.owner.uid, &in, true) == ST_CONFIRM && st_record(&pa.s, &t, ST_DELIVERED, ++clock_now) == 1);
        return true;
    }
    return false;
}
static StTrade gift(int32_t n) {
    return n > 1 ? mk(T1, ST_GIVER, "Item_Fruit_A", 7, n, n, 0) : mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, 0);
}
static void p_debit(const StTrade *t) {
    CHECK(st_record(&pa.s, t, ST_INTENT, ++clock_now) == 1);
    pa.g.pouch -= t->count;
    CHECK(st_record(&pa.s, t, ST_ESCROW, ++clock_now) == 1);
}
static int32_t exist(void) { return pa.g.pouch + pa.g.ground + pb.g.pouch + pb.g.ground; }

// The giver finds n items after the last save, gives them, the game saves, the other one gets them and saves. Stops after
// `stop` steps, both games running. Returns the steps there are.
static int story(int32_t n, int stop) {
    int k = 0;
    StTrade t = gift(n), in = t;
    in.role = ST_RECEIVER;
#define STEP(x) do { if (k++ == stop) return -1; x; } while (0)
    STEP(p_pick(&pa));
    STEP(CHECK(st_record(&pa.s, &t, ST_INTENT, ++clock_now) == 1));
    STEP(pa.g.pouch -= n);
    STEP(CHECK(st_record(&pa.s, &t, ST_ESCROW, ++clock_now) == 1); CHECK(!st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0])));
    for (int i = 1; i < SAVE_STEPS; i++)
        if (k++ == stop) { CHECK(p_save(&pa, 1, i)); return -1; }
    STEP(CHECK(p_save(&pa, 1, SAVE_STEPS)); CHECK(st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0])));
    STEP(pb.g.pouch += n);
    STEP(CHECK(st_record(&pb.s, &in, ST_DELIVERED, ++clock_now) == 1));
    for (int i = 1; i < SAVE_STEPS; i++)
        if (k++ == stop) { CHECK(p_save(&pb, 1, i)); return -1; }
    STEP(CHECK(p_save(&pb, 1, SAVE_STEPS)));
    STEP(CHECK(st_record(&pa.s, &t, ST_DELIVERED, ++clock_now) == 1));
#undef STEP
    return k;
}

// The game stopped at every step, at the giver's, the receiver's and both, then loaded from the newest or the oldest save.
static void stops(void) {
    for (int32_t n = 1; n <= 5; n += 4) {
        int steps = 99;
        for (int stop = 0; stop <= steps; stop++)
            for (int who = 1; who <= 3; who++)
                for (int old = 0; old < (n > 1 ? 2 : 1); old++) {
                    int before = fails;
                    p_init(&pa, A, T1, 'a', 0, n), p_init(&pb, B, T2, 'b', 0, 0);
                    CHECK(p_open(&pa) && p_open(&pb));
                    for (int slot = 0; slot < 2; slot++) CHECK(p_save(&pa, slot, 5) && p_save(&pb, slot, 5));
                    int k = story(n, stop);
                    if (k > 0) steps = k;
                    Player *all[] = {&pa, &pb};
                    for (int i = 0; i < 2; i++) {
                        // (the save in progress ends when the game goes on)
                        if (!(who >> i & 1)) {
                            if (all[i]->s.epoch) all[i]->s.epoch = 0, all[i]->s.closed = all[i]->s.opened = false, all[i]->s.frozen = false;
                            continue;
                        }
                        p_kill(all[i]);
                        CHECK(p_load(all[i], old ? 0 : 1));
                    }
                    // Killed at the very moment between the ledger and the pouch, a running game finishes its own step.
                    if (!(who & 1)) {
                        const StLedger *l = &pa.s.log.ledger;
                        if (l->n && l->t[0].state == ST_INTENT && !pa.g.pouch) pa.g.pouch += n;
                    }
                    if (!(who & 2) && pb.g.pouch && !pb.s.log.ledger.n) pb.g.pouch = 0;
                    for (int round = 0; round < 2; round++) {
                        p_pay(&pa), p_pay(&pb);
                        p_pick(&pa);
                        p_pay(&pa);
                        for (int i = 0; i < pa.s.log.ledger.n; i++) {
                            StTrade t = pa.s.log.ledger.t[i];
                            if (t.state == ST_INTENT) CHECK(st_record(&pa.s, &t, ST_CANCELLED, ++clock_now) == 1);
                        }
                        CHECK(p_save(&pa, 2, 5) && p_save(&pb, 2, 5));
                        exchange();
                    }
                    CHECK(exist() == n && !pa.s.log.n_owed && !pb.s.log.n_owed);
                    CHECK(!pa.s.log.ledger.n || pa.s.log.ledger.t[0].state != ST_DELIVERED || pb.g.pouch == n);
                    // The first and the last slot of both, loaded again later: still n in all.
                    for (int slot = 0; slot < 3; slot += 2) {
                        CHECK(p_load(&pa, slot) && p_load(&pb, slot));
                        p_pay(&pa), p_pay(&pb), p_pick(&pa), p_pay(&pa);
                        exchange();
                        CHECK(exist() == n);
                    }
                    if (fails != before) printf("  (n %d, stopped after %d, who %d, %s save)\n", (int)n, stop, who, old ? "old" : "newest");
                    p_clean(&pa), p_clean(&pb);
                }
        CHECK(steps == 17);
    }
}

static void owed(void) {
    p_init(&pa, A, T1, 'a', 0, 5);
    CHECK(p_open(&pa) && p_save(&pa, 0, 5));
    p_pick(&pa);
    StTrade t = gift(5);
    p_debit(&t);
    // Not offered before the save, offered after.
    CHECK(!st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]));
    CHECK(p_save(&pa, 1, 5) && st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]));
    // The save of before the find: owed, not there, still owed, never offered meanwhile.
    CHECK(p_load(&pa, 0) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 5 && !pa.s.log.owed[0].tried);
    p_pay(&pa);
    CHECK(pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 5 && pa.s.log.owed[0].tried);
    // A pile found in several times is paid in several times, across saves.
    pa.g.pouch = 3, pa.g.ground = 2;
    p_pay(&pa);
    CHECK(pa.g.pouch == 0 && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 2);
    CHECK(p_save(&pa, 2, 5) && !st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]));
    CHECK(p_load(&pa, 2) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 2 && pa.s.log.owed[0].d == -1);
    // The gift comes back meanwhile: what is owed to that save is the difference.
    CHECK(st_record(&pa.s, &t, ST_REVERTED, 3) == 1);
    CHECK(p_load(&pa, 2) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 3 && pa.s.log.owed[0].d == 1);
    pa.room = 2;
    p_pay(&pa);
    CHECK(pa.g.pouch == 0 && pa.s.log.owed[0].left == 3);  // (no room: waits)
    pa.room = 999;
    p_pay(&pa), p_pick(&pa);
    CHECK(pa.g.pouch == 5 && !pa.s.log.n_owed);
    CHECK(p_load(&pa, 0) && !pa.s.log.n_owed && p_load(&pa, 1) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 5);
    p_clean(&pa);
}

// A receipt written by the version before: whole items only, no count behind the sign.
static void old_files(void) {
    p_init(&pa, A, T1, 'a', 0, 5);
    CHECK(p_open(&pa) && p_save(&pa, 0, 5));
    StTrade t = gift(5);
    CHECK(st_record(&pa.s, &t, ST_INTENT, 1) == 1 && st_record(&pa.s, &t, ST_ESCROW, 2) == 1);
    CHECK(p_load(&pa, 0) && p_save(&pa, 1, 5));
    char marker[120], row[64];
    snprintf(marker, sizeof marker, "%s.1.mark", pa.base);
    FILE *f = fopen(marker, "r+b");
    CHECK(f && fgets(row, sizeof row, f) && !fseek(f, 64, SEEK_CUR) && fgets(row, sizeof row, f));
    if (!f) return;
    snprintf(row + 40, 24, "-\n");
    CHECK(strlen(row) == 34 && !strncmp(row, T1, 32) && !strcmp(row + 32, "-\n") && fgetc(f) == EOF);  // (the same bytes)
    fclose(f);
    CHECK(p_load(&pa, 1) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 5);
    // A count that is not written as we write it, or more than the gift: refused.
    static const char *const bad[] = {"-6\n", "-0\n", "-02\n", "-2", "-2 \n", "*2\n", "--2\n"};
    for (int i = 0; i < (int)(sizeof bad / sizeof *bad); i++) {
        f = fopen(marker, "r+b");
        CHECK(f && fgets(row, sizeof row, f) && !fseek(f, 64 + 32, SEEK_CUR));
        if (!f) return;
        CHECK(fputs(bad[i], f) >= 0 && !fclose(f));
        CHECK(!p_load(&pa, 1));
        CHECK(p_load(&pa, 0) && p_load(&pa, 0) && p_save(&pa, 1, 5));
    }
    p_clean(&pa);
}

// The game stopped after the save was complete and before its receipt took the old one's place.
static void between(void) {
    for (int steps = 1; steps <= SAVE_STEPS; steps++) {
        p_init(&pa, A, T1, 'a', 5, 0);
        CHECK(p_open(&pa) && p_save(&pa, 0, 5));
        StTrade t = gift(5);
        p_debit(&t);
        CHECK(p_save(&pa, 0, steps));
        p_kill(&pa);
        CHECK(p_load(&pa, 0));
        p_pay(&pa);
        CHECK(pa.g.pouch == 0 && !pa.s.log.n_owed);
        CHECK(st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]) == (steps >= 3));
        // The receipt took its place: another save stopped early does not lose it.
        CHECK(p_save(&pa, 0, 2));
        CHECK(p_load(&pa, 0));
        // A file that fits neither receipt stays refused.
        pa.g.pouch = 77, p_raw_save(&pa, 0);
        CHECK(!p_load(&pa, 0) && pa.s.failed);
        p_clean(&pa);
    }
}

// Saves from before the ledger, saves the mod did not see, a save the game refused.
static void others(void) {
    p_init(&pa, A, T1, 'a', 5, 0);
    p_raw_save(&pa, 3), p_raw_save(&pa, 4);
    pa.loaded = 3;
    CHECK(p_open(&pa) && !pa.s.frozen);  // (known at once)
    pa.g.pouch = 5, p_raw_save(&pa, 4);  // (played alone with the option off, nothing given yet)
    CHECK(p_load(&pa, 4));
    StTrade t = gift(5);
    p_debit(&t);
    CHECK(p_save(&pa, 0, 5));
    CHECK(p_load(&pa, 3) && pa.s.log.n_owed == 1);  // (an old slot, never seen by the ledger before the gift)
    p_pay(&pa);
    CHECK(pa.g.pouch == 0);
    // A solo save with its receipt (hostsave_idle), of the debt not paid yet too.
    CHECK(p_load(&pa, 4) && p_save(&pa, 5, 5) && p_load(&pa, 5) && pa.s.log.n_owed == 1);
    // A save the game refused changes nothing, and the next one is not blocked by it.
    p_pay(&pa);
    CHECK(st_begin_save(&pa.s, 900) && st_drop(&pa.s) && !pa.s.frozen && !pa.s.failed);
    CHECK(st_begin_save(&pa.s, 901) && p_save(&pa, 5, 5) && !pa.s.frozen);
    // With gifts, a save without a receipt stays blocked, and no receipt is made up for it.
    p_raw_save(&pa, 6);
    CHECK(!p_load(&pa, 6) && !p_load(&pa, 6));
    CHECK(st_record(&pa.s, &t, ST_DELIVERED, 3) == -2);
    // Accepted: nothing is offered before a save has been made.
    st_shutdown(&pa.s);
    CHECK(st_acquire(&pa.s, pa.base, &pa.owner, false) && st_trust(&pa.s, NULL));
    CHECK(!st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]) && p_save(&pa, 6, 5) && st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]));
    // Blocked by the disk with a debt open, then accepted: it is still owed.
    CHECK(p_load(&pa, 4) && pa.s.log.n_owed == 1);
    st_stop(&pa.s);
    static StLog was;
    was = pa.s.log, pa.s.log.ledger = (StLedger){0};
    st_shutdown(&pa.s);
    CHECK(st_acquire(&pa.s, pa.base, &pa.owner, false) && st_trust(&pa.s, &was) && pa.s.log.n_owed == 1 && pa.s.log.owed[0].left == 5);
    st_free(&was.ledger);
    p_clean(&pa);
}

static void wire(void) {
    StOwner a = {.mode = 0}, b = {.mode = 0};
    strcpy(a.uid, A); strcpy(b.uid, B);
    strcpy(a.play, T1); strcpy(b.play, T2);
    StTrade t = mk(T1, ST_GIVER, "Weapon_Sword_018", 0, 1, 2700, 1), got;
    t.state = ST_ESCROW;
    StWire w;
    CHECK(st_encode(&w, &a, &b, &t, ST_SEND_OFFER));
    CHECK(st_decode(&got, &a, &b, &w, sizeof w) == ST_SEND_OFFER && st_same(&got, &t));
    for (size_t i = 0; i < sizeof w; i++) CHECK(!st_decode(&got, &a, &b, &w, i));
    CHECK(!st_decode(&got, &b, &a, &w, sizeof w));
    b.mode = 1;
    CHECK(!st_decode(&got, &a, &b, &w, sizeof w));
    b.mode = 0;
    b.play[0] = '3';
    CHECK(!st_decode(&got, &a, &b, &w, sizeof w));
    b.play[0] = '2';
    w.item[38] = 'Z';
    CHECK(!st_decode(&got, &a, &b, &w, sizeof w));
    t = mk(T2, ST_GIVER, "Item_Fruit_A", 7, 45, 45, 0);
    t.state = ST_ESCROW;
    CHECK(st_encode(&w, &a, &b, &t, ST_SEND_CANCEL));
    CHECK(st_decode(&got, &a, &b, &w, sizeof w) == ST_SEND_CANCEL && st_same(&got, &t));
    t.role = ST_RECEIVER;
    t.state = ST_CANCELLED;
    CHECK(st_encode(&w, &b, &a, &t, ST_SEND_NACK));
    CHECK(st_decode(&got, &b, &a, &w, sizeof w) == ST_SEND_NACK && st_same(&got, &t));
    CHECK(!st_encode(&w, &b, &a, &t, ST_SEND_ACK));
    t.state = ST_DELIVERED;
    CHECK(st_encode(&w, &b, &a, &t, ST_SEND_ACK));
    CHECK(st_decode(&got, &b, &a, &w, sizeof w) == ST_SEND_ACK && st_same(&got, &t));
}

static void catalog(void) {
    const char *names[] = {"Weapon_Sword_018", "Weapon_Bow_001", "FireArrow", "Weapon_Shield_001", "Item_Fruit_A"};
    const int types[] = {0, 1, 2, 3, 7};
    const int cats[] = {ITEMCAT_WEAPON, ITEMCAT_BOW, ITEMCAT_ARROW, ITEMCAT_SHIELD, ITEMCAT_MATERIAL};
    for (int i = 0; i < 5; i++) {
        StTrade t = mk(T1, ST_GIVER, names[i], types[i], 1, 1, 0);
        GameItem it = {.actor = names[i], .cat = cats[i], .stack = st_stackable(types[i])};
        CHECK(st_catalog_match(&t, &it));
        CHECK(!st_catalog_match(&t, NULL));
        it.stack = !it.stack;
        CHECK(!st_catalog_match(&t, &it));
        it.stack = !it.stack;
        it.cat = ITEMCAT_ARMOR;
        CHECK(!st_catalog_match(&t, &it));
        it.cat = cats[i];
        it.actor = "Item_Fruit_X";
        CHECK(!st_catalog_match(&t, &it));
        it.actor = names[i];
        t.value = 0;
        CHECK(!st_catalog_match(&t, &it));
    }
}

// ---- DROPLEDGER: pa drops one of its things, pb picks it up. Whatever is saved, loaded or stopped in between, there are as many
// in the end as at the start, and nothing else is ever taken.
#define DROP_ID 0x0c123456u
static int32_t g_move(void *ctx, const StOwed *o, const StTrade *t) {
    Player *p = ctx;
    int what = sg_settle(t, o->d, p->g.pouch);
    if (what == SG_WAIT) return 0;
    if (what == SG_MOVE) p->g.pouch += o->d;
    return 1;
}
static void g_pay(Player *p) { if (p->s.log.file && !p->s.frozen) st_settle(&p->s.log, g_move, p); }
static StTrade g_trade(Player *p, int role, bool saving) {
    StTrade t = mk(T1, role, "Item_Fruit_A", 7, 1, 1, 0);
    snprintf(role == ST_GIVER ? t.giver : t.receiver, ST_ID_LEN, "%s", p->owner.uid);
    strcpy(role == ST_GIVER ? t.receiver : t.giver, ST_NOBODY);
    sg_tid(t.tid, DROP_ID, p->g.pouch, saving, p->owner.uid, ++clock_now);
    return t;
}
static void g_new(Player *p, int role, bool saving) {
    StTrade t = g_trade(p, role, saving);
    CHECK(st_record(&p->s, &t, role == ST_GIVER ? ST_ESCROW : ST_DELIVERED, clock_now) == 1);
}
static int g_to(Player *p, int role, int state) {
    int k = sg_find(&p->s.log.ledger, role, DROP_ID, clock_now);
    if (k < 0) return -9;
    StTrade t = p->s.log.ledger.t[k];
    return st_record(&p->s, &t, state, ++clock_now);
}
// Save slot i is made just before step i. Steps: 0 drop, 1 noted, 2 picked up by pb, 3 noted there, 4 pa hears of it.
#define G_STEPS 5
static void g_step(int k) {
    if (k == 0) pa.g.pouch--;
    if (k == 1) g_new(&pa, ST_GIVER, false);
    if (k == 2) pb.g.pouch++;
    if (k == 3) g_new(&pb, ST_RECEIVER, false);
    if (k == 4) CHECK(g_to(&pa, ST_GIVER, ST_DELIVERED) == 1);
}
static void ground(void) {
    for (int32_t n = 1; n <= 6; n += 5)
        for (int32_t has = 0; has <= 2; has += 2) {
            // A save of each player at every step (not between the pick-up and its note: a frame, and the next case).
            for (int a = -1; a <= G_STEPS; a++)
                for (int b = -1; b <= G_STEPS; b++) {
                    if (b == 3) continue;
                    int before = fails;
                    p_init(&pa, A, T1, 'a', n, 0), p_init(&pb, B, T2, 'b', has, 0);
                    CHECK(p_open(&pa) && p_open(&pb));
                    CHECK(p_save(&pa, 7, 5) && p_save(&pb, 7, 5));
                    for (int k = 0; k <= G_STEPS; k++) {
                        if (k == a) CHECK(p_save(&pa, 0, 5));
                        if (k == b) CHECK(p_save(&pb, 0, 5));
                        if (k < G_STEPS) g_step(k);
                    }
                    CHECK(pa.g.pouch == n - 1 && pb.g.pouch == has + 1);
                    if (a >= 0) { p_kill(&pa); CHECK(p_load(&pa, 0)); }
                    if (b >= 0) { p_kill(&pb); CHECK(p_load(&pb, 0)); }
                    for (int r = 0; r < 3; r++) g_pay(&pa), g_pay(&pb);
                    CHECK(pa.g.pouch == n - 1 && pb.g.pouch == has + 1 && !pa.s.log.n_owed && !pb.s.log.n_owed);
                    // saved again, and the oldest ones loaded once more
                    CHECK(p_save(&pa, 1, 5) && p_save(&pb, 1, 5));
                    for (int slot = 1; slot <= 7; slot += 6) {
                        CHECK(p_load(&pa, slot) && p_load(&pb, slot));
                        g_pay(&pa), g_pay(&pb);
                        CHECK(pa.g.pouch == n - 1 && pb.g.pouch == has + 1);
                    }
                    if (fails != before) printf("  (ground: n %d, pb had %d, saves before steps %d and %d)\n", (int)n, (int)has, a, b);
                    p_clean(&pa), p_clean(&pb);
                }
            // pa loads the save from before while the thing still lies there: it has it again, until pb picks it up.
            p_init(&pa, A, T1, 'a', n, 0), p_init(&pb, B, T2, 'b', has, 0);
            CHECK(p_open(&pa) && p_open(&pb) && p_save(&pa, 0, 5) && p_save(&pb, 0, 5));
            g_step(0), g_step(1);
            CHECK(p_load(&pa, 0));
            g_pay(&pa);
            CHECK(pa.g.pouch == n && pa.s.log.n_owed == 1);
            CHECK(p_save(&pa, 1, 5) && p_load(&pa, 1));  // (still so after another save)
            g_pay(&pa);
            CHECK(pa.g.pouch == n && pa.s.log.n_owed == 1);
            g_step(2), g_step(3), g_step(4);
            g_pay(&pa), g_pay(&pa);
            CHECK(pa.g.pouch == n - 1 && pb.g.pouch == has + 1 && !pa.s.log.n_owed);
            p_clean(&pa), p_clean(&pb);
        }
    // What was found after the save and dropped: the older save has nothing too many, its own things stay.
    p_init(&pa, A, T1, 'a', 4, 0);
    CHECK(p_open(&pa) && p_save(&pa, 0, 5));
    pa.g.pouch = 9, g_step(0), g_step(1);
    CHECK(g_to(&pa, ST_GIVER, ST_DELIVERED) == 1);
    CHECK(p_load(&pa, 0));
    g_pay(&pa);
    CHECK(pa.g.pouch == 4 && !pa.s.log.n_owed);
    pa.g.pouch++, g_pay(&pa);  // (one more found later: ours)
    CHECK(pa.g.pouch == 5);
    p_clean(&pa);
    // Dropped and picked up again by its owner: the save made in between gets it back, the one before has it already.
    p_init(&pa, A, T1, 'a', 3, 0);
    CHECK(p_open(&pa) && p_save(&pa, 0, 5));
    g_step(0), g_step(1);
    CHECK(p_save(&pa, 1, 5));
    pa.g.pouch++;
    CHECK(g_to(&pa, ST_GIVER, ST_REVERTED) == 1 && p_load(&pa, 1));
    g_pay(&pa);
    CHECK(pa.g.pouch == 3 && p_load(&pa, 0));
    g_pay(&pa);
    CHECK(pa.g.pouch == 3 && !pa.s.log.n_owed);
    p_clean(&pa);
    // Both picked it up at once and pb gave it back: pb's save made with it loses it again, once.
    p_init(&pb, B, T2, 'b', 2, 0);
    CHECK(p_open(&pb) && p_save(&pb, 1, 5));
    pb.g.pouch++, g_new(&pb, ST_RECEIVER, false);
    CHECK(p_save(&pb, 0, 5));
    pb.g.pouch--;
    CHECK(g_to(&pb, ST_RECEIVER, ST_REVERTED) == 1 && p_load(&pb, 0));
    g_pay(&pb);
    CHECK(pb.g.pouch == 2 && !pb.s.log.n_owed);
    p_clean(&pb);
    // Picked up while a save was being written, noted after it: that save may have it, the one before has not.
    for (int in = 0; in < 2; in++) {
        p_init(&pb, B, T2, 'b', 2, 0);
        CHECK(p_open(&pb) && p_save(&pb, 1, 5));
        if (in) pb.g.pouch++;
        CHECK(p_save(&pb, 0, 5));
        if (!in) pb.g.pouch++;
        g_new(&pb, ST_RECEIVER, true);
        for (int slot = 0; slot < 2; slot++) {
            CHECK(p_load(&pb, slot));
            g_pay(&pb);
            CHECK(pb.g.pouch == 3);
        }
        p_clean(&pb);
    }
    // The ledger is read again whole, and a ground trade never leaves as a gift.
    p_init(&pa, A, T1, 'a', 3, 0);
    CHECK(p_open(&pa) && p_save(&pa, 1, 5));
    g_step(0), g_step(1);
    CHECK(p_save(&pa, 0, 5) && !st_may_offer(&pa.s.log, &pa.s.log.ledger.t[0]));
    CHECK(g_to(&pa, ST_GIVER, ST_DELIVERED) == 1 && g_to(&pa, ST_GIVER, ST_REVERTED) == 1 && g_to(&pa, ST_GIVER, ST_DELIVERED) == 1);
    CHECK(g_to(&pa, ST_GIVER, ST_CANCELLED) == -1 && g_to(&pa, ST_GIVER, ST_ESCROW) == -1);
    CHECK(p_load(&pa, 0) && pa.s.log.ledger.n == 1 && pa.s.log.ledger.t[0].state == ST_DELIVERED);
    CHECK(sg_drop_of(pa.s.log.ledger.t[0].tid) == DROP_ID && sg_left(pa.s.log.ledger.t[0].tid) == 2 && !sg_saving(pa.s.log.ledger.t[0].tid));
    p_clean(&pa);
}

// The disk was full in the middle of a line: nobody acted on that line, it goes, and the ledger is read again.
static void torn(void) {
    p_init(&pa, A, T1, 'a', 3, 0);
    CHECK(p_open(&pa) && p_save(&pa, 0, 5));
    g_step(0), g_step(1);
    CHECK(p_save(&pa, 1, 5));
    p_kill(&pa);
    FILE *f = fopen(pa.base, "ab");
    CHECK(f && fputs("0c123457\t0\tESC", f) >= 0 && !fclose(f));
    CHECK(p_load(&pa, 1) && pa.s.log.ledger.n == 1 && !pa.s.log.n_owed);
    CHECK(g_to(&pa, ST_GIVER, ST_DELIVERED) == 1 && p_save(&pa, 2, 5) && p_load(&pa, 2) && pa.s.log.ledger.t[0].state == ST_DELIVERED);
    // (a whole line that says nothing: not ours to skip)
    p_kill(&pa);
    f = fopen(pa.base, "ab");
    CHECK(f && fputs("nonsense\n", f) >= 0 && !fclose(f) && !p_load(&pa, 2) && pa.s.failed);
    p_clean(&pa);
}

int main(void) {
    ground(), torn();
    catalog();
    wire();
    storage();
    owed(), old_files(), between(), others(), stops();
    slots();
    crossed();
    disk();
    t1(), t2(), t3(), t4(), t5(), malformed();
    if (fails) {
        printf("test_seamless_trade: %d FAILED\n", fails);
        return 1;
    }
    printf("test_seamless_trade: all passed\n");
    return 0;
}
