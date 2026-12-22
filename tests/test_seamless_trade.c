// Unit tests for the BOTW Seamless Coop trade ledger (runtime/coop/seamless_trade.h). No game, no network.
//   clang -O1 -Wall -Wno-unused-function -Iruntime tests/test_seamless_trade.c runtime/update_crypto.c -o build/tests/test_seamless_trade.exe
#include <stdio.h>
#include <unistd.h>

#include "coop/seamless_trade_store.h"
#include "coop/seamless_trade_wire.h"
#include "coop/seamless_trade_catalog.h"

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
    int8_t delta[ST_MAX];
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
    int8_t delta[ST_MAX];
    CHECK(st_reload_plan(&log.ledger, &saved, delta) && delta[0] == 1 && delta[1] == 1);
    CHECK(st_commit(&log, &incoming, ST_DELIVERED, 7) == 0);
    CHECK(fputs("partial", f) >= 0);
    StTrade next = mk("33333333333333333333333333333333", ST_GIVER, "Item_Fruit_A", 7, 2, 2, 0);
    CHECK(st_commit(&log, &next, ST_INTENT, 8) == -2 && log.ledger.n == 2 && !log.file);
    CHECK(!st_open(&log, f, &owner, false, debit, &saved));
    CHECK(st_commit(&log, &next, ST_INTENT, 9) == -2);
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
    int8_t delta[ST_MAX];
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
    StStore s = {0}, other = {0};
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
    CHECK(st_acquire(&s, journal, &owner, false) && st_trust(&s) && !s.frozen);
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

int main(void) {
    catalog();
    wire();
    storage();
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
