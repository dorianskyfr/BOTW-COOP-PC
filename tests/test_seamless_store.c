// Files that survive a crash and the entries waiting to be applied (runtime/coop/seamless_store.h). No game, no network.
//   S1: a journal cut anywhere in its last line (a power cut) loses that line at most, never the one written after it
//   S2: a damaged byte is noticed; files of earlier versions (no checksum) are read; earlier versions read the new lines
//   S3: a process killed while it writes: every entry it had reported written is there (Windows and Linux, a real kill)
//   S4: the same entry from two partners gives its items once; items late, sender gone
//   S6: a write that fails (disk full, file held) is tried again until it works; a journal left behind loses nothing
//   S5: ids: a missing file, a damaged one, one that cannot be read
#include <stdio.h>
#include <stdlib.h>
#include "coop/seamless_keep.h"
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#include <windows.h>
#else
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif
static uint32_t crc(const char *s) {
    uint32_t c = 0xffffffffu;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xedb88320u & (uint32_t) - (int32_t)(c & 1));
    }
    return c ^ 0xffffffffu;
}
static SjJournal j, k;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
#define P "seamless_store_test.tsv"
static void clean(void) { remove(P), remove(P ".damaged"), remove(P ".tmp"); }
static void add(SjJournal *to, int i) {
    char name[40];
    SjItem it[2] = {{"Item_Reward", i % 999 + 1}, {"PlayerStole2", 1}};
    snprintf(name, sizeof name, "Quest_Step_%d", i);
    int e = sj_add(to, SJ_KIND_FLAG, name, it, 2, i % 8, 1700000000 + i, crc, NULL);
    sj_set_who(to, e, "0123456789abcdef0123456789abcdef");
}
static long size_of(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}
static void cut_to(const char *p, long n) {
    char *b = malloc((size_t)n + 1);
    FILE *f = fopen(p, "rb");
    size_t got = fread(b, 1, (size_t)n, f);
    fclose(f), f = fopen(p, "wb");
    fwrite(b, 1, got, f);
    fclose(f), free(b);
}
static void s1(void) {
    clean();
    memset(&j, 0, sizeof j);
    for (int i = 0; i < 3; i++) { add(&j, i); CHECK(ss_journal_append(P, &j.e[i], crc)); }
    long full = size_of(P);
    cut_to(P, full);
    char line[SS_LINE];
    long last = ss_format(&j.e[2], line, sizeof line, crc);
    for (long lost = 1; lost <= last; lost++) {
        clean();
        for (int i = 0; i < 3; i++) ss_journal_append(P, &j.e[i], crc);
        cut_to(P, full - lost);
        memset(&k, 0, sizeof k);
        SsRead r;
        CHECK(ss_journal_open(&k, P, crc, &r) && k.n == 2 && r.cut == (lost != last));
        CHECK(size_of(P ".damaged") == (lost == last ? -1 : full - lost));  // (the file as it was, kept)
        add(&k, 7);
        CHECK(ss_journal_append(P, &k.e[2], crc));  // (the entry written next: it was lost with the cut one)
        memset(&k, 0, sizeof k);
        CHECK(ss_journal_open(&k, P, crc, &r) && k.n == 3 && !r.bad && !r.cut && !strcmp(k.e[2].flag, "Quest_Step_7") &&
              k.e[2].n_items == 2 && k.e[2].items[0].count == 8);
    }
}
static void s2(void) {
    clean();
    memset(&j, 0, sizeof j);
    for (int i = 0; i < 5; i++) add(&j, i);
    CHECK(ss_journal_write(P, &j, crc));
    long n = size_of(P);
    FILE *f = fopen(P, "r+b");
    fseek(f, n / 2, SEEK_SET);
    int ch = fgetc(f);
    fseek(f, n / 2, SEEK_SET), fputc(ch ^ 1, f), fclose(f);
    memset(&k, 0, sizeof k);
    SsRead r;
    CHECK(ss_journal_open(&k, P, crc, &r) && r.bad == 1 && k.n == 4 && size_of(P ".damaged") == n);
    // an earlier version's file
    clean();
    f = fopen(P, "wb");
    fputs("1\tOld_Flag\t0\t5\tItem_A:2\n1\tOther_Flag\t1\t6\tItem_B:1\t0123456789abcdef0123456789abcdef\n", f);
    fclose(f);
    memset(&k, 0, sizeof k);
    CHECK(ss_journal_open(&k, P, crc, &r) && !r.bad && k.n == 2 && k.e[0].items[0].count == 2 && k.e[1].who[0]);
    // an earlier version reads our lines
    char line[SS_LINE];
    SjEntry e;
    ss_format(&j.e[3], line, sizeof line, crc);
    CHECK(sj_parse(line, &e, crc) && !strcmp(e.flag, "Quest_Step_3") && e.n_items == 2 && !strcmp(e.who, j.e[3].who));
    // the longest line
    SjEntry big = {.kind = 1, .n_items = SJ_ITEMS, .origin = 7, .time = 9999999999ll};
    memset(big.flag, 'F', SJ_FLAG_LEN - 1);
    for (int i = 0; i < SJ_ITEMS; i++) memset(big.items[i].name, 'A' + i, SJ_ITEM_LEN - 1), big.items[i].count = 999;
    snprintf(big.who, sizeof big.who, "0123456789abcdef0123456789abcdef");
    CHECK(ss_format(&big, line, sizeof line, crc) > 0 && ss_parse(line, &e, crc) && e.n_items == SJ_ITEMS && e.who[0]);
    // a folder where the file should be: nothing is said to be written
    CHECK(!ss_journal_append("no_such_folder/x.tsv", &j.e[0], crc) && !ss_write_file("no_such_folder/x", "a", 1));
}
static int writer(void) {  // (S3's child: entries one after the other, each number printed once written)
    for (int i = 0; i < SJ_MAX - 1; i++) {
        add(&j, i);
        if (!ss_journal_append(P, &j.e[i], crc)) return 1;
        if (i % 97 == 96 && !ss_journal_write(P, &j, crc)) return 2;
        FILE *f = fopen(P ".n", "r+b");
        if (!f) f = fopen(P ".n", "wb");
        fprintf(f, "%08d", i + 1), fclose(f);
    }
    for (;;) {}
}
static void s3(const char *exe) {
    for (int turn = 0; turn < 12; turn++) {
        clean(), remove(P ".n");
        int ms = 40 + turn * 23;
#ifdef _WIN32
        intptr_t p = _spawnl(_P_NOWAIT, exe, "store", "writer", NULL);
        Sleep((DWORD)ms);
        TerminateProcess((HANDLE)p, 9), WaitForSingleObject((HANDLE)p, INFINITE), CloseHandle((HANDLE)p);
#else
        pid_t p = fork();
        if (!p) execl(exe, "store", "writer", NULL), _exit(9);
        usleep((useconds_t)ms * 1000);
        kill(p, SIGKILL), waitpid(p, NULL, 0);
#endif
        char num[16] = "0";
        FILE *f = fopen(P ".n", "rb");
        if (f) num[fread(num, 1, 8, f)] = 0, fclose(f);
        int said = atoi(num);
        memset(&k, 0, sizeof k);
        SsRead r;
        CHECK(ss_journal_open(&k, P, crc, &r) && k.n >= said && k.n <= said + 1);
        for (int i = 0; i < k.n; i++) CHECK(k.e[i].n_items == 2 && k.e[i].items[0].count == i % 999 + 1);
        printf("killed after %d ms: %d entries reported, %d read\n", ms, said, k.n);
    }
    remove(P ".n");
}
static void s4(void) {
    SjEntry e = {0};
    SsFrom a = {.origin = 0, .session = 5, .want = 2};
    CHECK(ss_items_state(&a, 5, 2000000000ull) == SS_WAIT);      // (one second was enough to be applied without them)
    CHECK(ss_items_state(&a, 5, 61000000000ull) == SS_LATE);     // (after a minute it was applied without its reward)
    CHECK(ss_items_state(&a, 5, ~0ull) == SS_LATE);
    CHECK(ss_items_state(&a, 0, 0) == SS_DROP && ss_items_state(&a, 6, 0) == SS_DROP);
    CHECK(ss_item_take(&e, &a, "Item_A", 3) && ss_items_state(&a, 5, 0) == SS_WAIT);
    CHECK(!ss_item_take(&e, &a, "Item_A", 3) && e.n_items == 1 && ss_items_state(&a, 5, 0) == SS_READY);
    CHECK(!ss_item_take(&e, &a, "Item_B", 1) && e.n_items == 1);  // (more than announced)
    SjEntry g = {0};
    SsFrom b = {.origin = 1, .session = 9, .want = 1};
    CHECK(!ss_item_take(&g, &b, "bad name", 1) && !g.n_items && ss_items_state(&b, 9, 0) == SS_READY);
    CHECK(ss_item_single("Armor_006_Upper") && ss_item_single("PlayerStole2") && !ss_item_single("Obj_DungeonClearSeal") &&
          !ss_item_single("Obj_KorokNuts") && !ss_item_single("Item_Fruit_A") && !ss_item_single("Weapon_Sword_001"));
    // the sender goes on without the rest; the same entry comes again, from them or from somebody else
    SsFrom c = {.origin = 2, .session = 5, .want = 3, .got = 2};
    CHECK(ss_copy_of(&c, false, true, 2, 2, 3) == SS_AGAIN && ss_copy_of(&c, false, true, 3, 2, 3) == SS_OTHER);
    CHECK(ss_copy_of(&c, true, true, 3, 0, 3) == SS_SAME);  // (our own journal's)
    c.ended = true;
    CHECK(ss_items_state(&c, 5, 0) == SS_DROP);
    c.got = 3;
    CHECK(ss_items_state(&c, 5, 0) == SS_READY && ss_items_state(&c, 0, 0) == SS_READY);
    CHECK(ss_copy_of(&c, false, true, 3, 3, 3) == SS_SAME && ss_copy_of(&c, false, true, 2, 3, 3) == SS_SAME);
    CHECK(ss_copy_of(&c, false, false, 3, 3, 3) == SS_OTHER);  // (never applied: its sender is not trusted)
    CHECK(ss_copy_of(&c, false, true, 3, 2, 3) == SS_SAME);  // (one item was refused here: it would be with this copy too)
    // a step held live, its sender gone before the reward; then somebody's journal has it whole (its reward was lost)
    SsFrom live = {.origin = 2};
    CHECK(ss_copy_of(&live, false, true, 3, 0, 2) == SS_OTHER && ss_copy_of(&live, false, true, 2, 0, 2) == SS_AGAIN);
    CHECK(ss_copy_of(&live, false, true, 3, 2, 2) == SS_SAME && ss_copy_of(&live, false, true, 3, 0, 0) == SS_SAME);
    SsFrom none = {0};
    CHECK(ss_items_state(&none, 0, 0) == SS_READY);
}
static int waits;
static void wait_ms(int ms) { (void)ms; waits++; }
static bool put(const char *data, size_t n) {  // (an antivirus may hold the file for a moment: refused, tried again)
    for (int i = 0; i < 40; i++) {
        if (ss_write_file(P, data, n)) return true;
#ifdef _WIN32
        Sleep(25);
#endif
    }
    return false;
}
static void s5(void) {
    char id[SJ_UID_LEN];
    clean();
    CHECK(ss_id_file(P, "uid", id, wait_ms) == SS_ID_NONE && !id[0] && !waits);
    CHECK(put("# x\nuid=0123456789abcdef0123456789abcdef\n", 41) && ss_id_file(P, "uid", id, wait_ms) == SS_ID_OK && id[0]);
    CHECK(put("", 0) && ss_id_file(P, "uid", id, wait_ms) == SS_ID_BAD && size_of(P ".damaged") == 0);
#ifdef _WIN32
    HANDLE h = CreateFileA(P, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);  // (nobody else may open it)
    CHECK(ss_id_file(P, "uid", id, wait_ms) == SS_ID_HELD && waits == 20);
    memset(&k, 0, sizeof k);
    SsRead r;
    CHECK(!ss_journal_open(&k, P, crc, &r) && r.unreadable);
    CHECK(!put("x", 1));
    CloseHandle(h);
#endif
}
static int flush_err;
static bool flush_as_told(const char *path) { (void)path; errno = flush_err; return !flush_err; }
static void s6(void) {
    clean();
    // writing out to the disk: a failure is owed again, lines added meanwhile too
    SkFlush f = {.owed = true};
    sk_flush_begin(&f, P);
    CHECK(!f.owed && sk_flush_pending(&f) && sk_flush_result(&f, P) == SK_BUSY);
    flush_err = EIO, sk_flush_run(&f, flush_as_told);
    CHECK(sk_flush_pending(&f) && sk_flush_result(&f, P) == SK_FAILED && f.owed && f.state == SK_IDLE);
    sk_flush_begin(&f, P);
    f.owed = true;  // (a line added while it runs)
    flush_err = 0, sk_flush_run(&f, flush_as_told);
    CHECK(sk_flush_result(&f, P) == SK_DONE && f.owed && sk_flush_pending(&f));
    sk_flush_begin(&f, P);
    flush_err = ENOENT, sk_flush_run(&f, flush_as_told);
    CHECK(sk_flush_result(&f, P) == SK_GONE && !f.owed && !sk_flush_pending(&f));
    sk_flush_begin(&f, "another"), flush_err = EIO, sk_flush_run(&f, flush_as_told);
    CHECK(sk_flush_result(&f, P) == SK_IDLE && !f.owed);
    // a small file that cannot be written: its folder is not there yet; the latest contents win
    char dir[] = P ".dir", in[] = P ".dir/x";
    CHECK(!sk_write(in, "one", 3) && !sk_write(in, "two", 3) && sk_turn(crc) == 1 && sk_first && !sk_first->next);
    // a journal left behind: three entries in memory, one of them in the file, which has another one besides
    char jn[] = P ".dir/j";
    memset(&k, 0, sizeof k);
    SjItem it = {"Item_A", 2};
    sj_add(&k, SJ_KIND_FLAG, "F1", &it, 1, 0, 1, crc, NULL), sj_add(&k, SJ_KIND_FLAG, "F2", &it, 1, 0, 2, crc, NULL);
    CHECK(sk_journal(jn, &k, crc));
    sj_add(&k, SJ_KIND_FLAG, "F3", NULL, 0, 0, 3, crc, NULL);
    CHECK(sk_journal(jn, &k, crc) && sk_turn(crc) == 2);
#ifdef _WIN32
    _mkdir(dir);
#else
    mkdir(dir, 0755);
#endif
    SjJournal *file = calloc(1, sizeof *file);
    sj_add(file, SJ_KIND_FLAG, "F0", NULL, 0, 0, 0, crc, NULL), sj_add(file, SJ_KIND_FLAG, "F1", &it, 1, 0, 1, crc, NULL);
    CHECK(ss_journal_write(jn, file, crc));
#ifdef _WIN32
    HANDLE h = CreateFileA(jn, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);  // (held: never written over)
    CHECK(sk_turn(crc) == 1);
    CloseHandle(h);
#endif
    CHECK(sk_turn(crc) == 0 && !sk_first && size_of(in) == 3);
    memset(file, 0, sizeof *file);
    SsRead r;
    CHECK(ss_journal_open(file, jn, crc, &r) && file->n == 4 && !strcmp(file->e[0].flag, "F0") && !strcmp(file->e[3].flag, "F3") &&
          file->e[1].n_items == 1 && file->e[2].n_items == 1);
    // opened again before it could be written: what was owed joins it
    CHECK(sk_journal(jn, &k, crc));
    memset(file, 0, sizeof *file);
    CHECK(sk_reopen(jn, file, crc) && file->n == 3 && !sk_first && !sk_reopen(jn, file, crc));
    free(file);
    remove(in), remove(jn);
#ifdef _WIN32
    _rmdir(dir);
#else
    rmdir(dir);
#endif
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "writer")) return writer();
    s1(), s2(), s3(argv[0]), s4(), s5(), s6();
    clean();
    puts(fails ? "seamless store: FAILED" : "seamless store: ok");
    return fails != 0;
}
