// BOTW Seamless Coop: the diagnostic journal (runtime/coop_diag.h; the format: telemetry/CONTRACT.md).
//
// The threads of the game put lines in a queue in memory and never wait for the disk; one thread writes them every second.
// Too many lines: they are left out and counted ("lost"). What the text log says is turned into events by coop_diag_text.h.
#include "coop_diag.h"
#include "coop_diag_text.h"
#include "platform.h"
#include "rt.h"
#include "seamless_log.h"
#include "update_crypto.h"
#include <dirent.h>
#include <pthread.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define dg_mkdir(d) _mkdir(d)
#else
#define dg_mkdir(d) mkdir(d, 0755)
#endif
#define DG_QUEUE (1u << 20)
#define DG_LINE 1024
#define DG_FILES 20                 // files kept, this one included
#define DG_KEEP_BYTES (200ull << 20)
#define DG_FILE_BYTES (48ull << 20)  // from there on, only warnings; at twice that, nothing
#define DG_BURST 400                // lines of one kind in 10 s, warnings aside
#define DG_HEAD_WAIT_NS 45000000000ull  // (only at the very first start: no id file yet)
#ifndef SEAMLESS_VERSION
#define SEAMLESS_VERSION "?"
#endif

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, file_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;
static char *q;
static size_t used;
static FILE *out;
static char run_id[33], player[17], hide[24][32];
static uint64_t start_ns, session, seq, lost, written;
static int me = -1, level = DG_INFO, hide_at;
static bool head_done, ended;
static uint64_t detail_until;  // (a bug was just reported: everything until then)
static char link_now[96], link_file[1200];
static int fig_cpu = -1, fig_mem = -1, fig_gpu = -1;

static uint64_t utc_ms(void) {
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}
bool coop_diag_on(void) { return q != NULL; }
const char *coop_diag_q(const char *s) {
    static __thread char b[8][160];
    static __thread int k;
    k = (k + 1) & 7;
    if (!s) s = "";
    int n = 0;
    while (n < 120 && s[n]) n++;
    dg_quote(b[k], sizeof b[k], s, n);
    return b[k];
}
// (lock held) A whole line in the queue, or counted as lost.
static void put(const char *l, size_t n) {
    if (used + n > DG_QUEUE) { lost++; return; }
    memcpy(q + used, l, n), used += n;
    if (used > DG_QUEUE / 4) pthread_cond_signal(&more);
}
static bool too_many(const char *kind, uint64_t now) {  // (lock held)
    static struct { char kind[16]; uint64_t from; int n; } win[32];
    int at = -1;
    for (int i = 0; i < 32 && at < 0; i++) {
        if (!win[i].kind[0]) snprintf(win[i].kind, sizeof win[i].kind, "%s", kind);
        if (!strncmp(win[i].kind, kind, sizeof win[i].kind - 1)) at = i;
    }
    if (at < 0) return false;
    if (now - win[at].from > 10000000000ull) win[at].from = now, win[at].n = 0;
    return ++win[at].n > DG_BURST;
}
static bool wanted(int lv) { return q && !ended && (lv >= level || plat_now_ns() < detail_until); }
void coop_diag_detail(unsigned s) { detail_until = plat_now_ns() + s * 1000000000ull; }
static void event(int lv, const char *kind, const char *members) {
    if (!wanted(lv)) return;
    static const char *const names[] = {"debug", "info", "warn", "error"};
    char l[DG_LINE];
    uint64_t now = plat_now_ns(), ts = utc_ms();
    pthread_mutex_lock(&lock);
    if (lv < DG_WARN && (written > DG_FILE_BYTES || too_many(kind, now))) lost++;
    else if (written < 2 * DG_FILE_BYTES) {
        char s[48] = "";
        if (session) snprintf(s, sizeof s, ",\"s\":\"%016llx\",\"me\":%d", (unsigned long long)session, me);
        int n = snprintf(l, sizeof l, "{\"ts\":%llu,\"up\":%llu,\"n\":%llu,\"k\":\"%s\",\"lv\":\"%s\"%s%s%s}\n", (unsigned long long)ts,
                         (unsigned long long)((now - start_ns) / 1000000u), (unsigned long long)++seq, kind, names[lv & 3], s,
                         members[0] ? "," : "", members);
        if (n > 0 && n < (int)sizeof l) put(l, (size_t)n);  // (one too long for a line would not be JSON: its number is missing)
    }
    pthread_mutex_unlock(&lock);
}
void coop_diag_ev(int lv, const char *kind, const char *members, ...) {
    if (!wanted(lv)) return;
    char m[DG_LINE - 160];
    va_list ap;
    va_start(ap, members);
    int n = vsnprintf(m, sizeof m, members, ap);
    va_end(ap);
    if (n >= 0 && n < (int)sizeof m) event(lv, kind, m);
}
void coop_diag_player(const char *p) {
    if (!q || !p || strlen(p) != 16) return;
    pthread_mutex_lock(&lock);
    if (!player[0]) snprintf(player, sizeof player, "%s", p);
    pthread_mutex_unlock(&lock);
}
const char *coop_diag_who(const char *uid) {
    static __thread char o[17];
    uint8_t h[32];
    UcSha256 s;
    uc_sha256_init(&s);
    uc_sha256_update(&s, "botw-seamless-diag:", 19);
    uc_sha256_update(&s, uid, strlen(uid));
    uc_sha256_final(&s, h);
    for (int i = 0; i < 8; i++) snprintf(o + 2 * i, 3, "%02x", h[i]);
    return o;
}
// The id file of this installation (coop/seamless_identity.inc), read here so that the head line does not wait for the game.
static void who_early(const char *beside) {
    char p[1100], line[200];
    snprintf(p, sizeof p, "%s../seamless/identity.txt", beside);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "uid=", 4) && line[4]) { coop_diag_player(coop_diag_who(line + 4)); break; }
    }
    fclose(f);
}
void coop_diag_session(uint64_t id, int m) {
    if (!q) return;
    pthread_mutex_lock(&lock);
    session = id, me = m;
    pthread_mutex_unlock(&lock);
}
void coop_diag_hide(const char *name) {
    if (!q || !name || strlen(name) < 2) return;
    pthread_mutex_lock(&lock);
    bool known = false;
    for (int i = 0; i < 24; i++) known |= !strncmp(hide[i], name, sizeof hide[i] - 1);
    if (!known) snprintf(hide[hide_at], sizeof hide[0], "%s", name), hide_at = (hide_at + 1) % 24;
    pthread_mutex_unlock(&lock);
}
static void hide_names(char *s) {
    char names[24][32];
    pthread_mutex_lock(&lock);
    memcpy(names, hide, sizeof names);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < 24; i++) {
        size_t n = strlen(names[i]);
        for (char *p = s; n && (p = strstr(p, names[i])); p += n) memset(p, '*', n);  // (a short one too, inside a word too)
    }
}
void coop_diag_perf(int *cpu, int *mem, int *gpu) { *cpu = fig_cpu, *mem = fig_mem, *gpu = fig_gpu; }
static void figures(const char *l) {  // "[perf] t=... gpu 39% busy ... (this game 18%) ... MB (this game 4333)"
    const char *g = strstr(l, " gpu "), *c = strstr(l, "(this game "), *m = c ? strstr(c + 1, "(this game ") : NULL;
    if (!g || !m) return;
    fig_gpu = isdigit((unsigned char)g[5]) ? atoi(g + 5) : -1;
    fig_cpu = isdigit((unsigned char)c[11]) ? atoi(c + 11) : -1;
    fig_mem = isdigit((unsigned char)m[11]) ? atoi(m + 11) : -1;
}
void coop_diag_tap(const char *line, size_t n) {
    if (!q || n < 8 || (line[0] != '[' && line[0] != 'F' && line[0] != '*')) return;
    if (!strncmp(line, "[perf] t=", 9)) { figures(line); return; }
    if (line[1] == 'v' || line[1] == 'p') return;  // ([vk]: by far the most)
    char m[DG_LINE - 160];
    const DgRow *r;
    int who = me;
    if (dg_event(line, who < 0 ? 0 : who, &r, m, sizeof m)) { event(r->level, r->kind, m); return; }
    int lv = dg_trouble(line);
    if (lv < 0) return;
    char s[400], text[420];
    snprintf(s, sizeof s, "%.*s", (int)(n < 380 ? n : 380), line);
    s[strcspn(s, "\r\n")] = 0;
    // (the same trouble again and again: once in 10 s)
    static uint32_t last[16];
    static uint64_t last_ns[16];
    uint32_t h = 2166136261u;
    for (const char *p = s; *p; p++) if (!isdigit((unsigned char)*p)) h = (h ^ (unsigned char)*p) * 16777619u;
    uint64_t now = plat_now_ns();
    pthread_mutex_lock(&lock);
    bool again = last[h & 15] == h && now - last_ns[h & 15] < 10000000000ull;
    if (!again) last[h & 15] = h, last_ns[h & 15] = now;
    pthread_mutex_unlock(&lock);
    if (again) return;
    dg_clean(s), hide_names(s);
    dg_quote(text, sizeof text, s, (int)strlen(s));
    snprintf(m, sizeof m, "\"msg\":%s", text);
    event(lv, "log", m);
}

// ---- the file
static void write_out(bool force) {  // (file_lock held)
    static char part[DG_QUEUE];
    char head[400] = "";
    pthread_mutex_lock(&lock);
    if (!head_done) {
        if (!player[0] && !force && plat_now_ns() - start_ns < DG_HEAD_WAIT_NS) { pthread_mutex_unlock(&lock); return; }
        extern int coop_net_protocol(void);
        snprintf(head, sizeof head, "{\"k\":\"head\",\"v\":1,\"ts\":%llu,\"run\":\"%s\",\"player\":\"%s\",\"mod\":%s,\"proto\":%d,\"os\":\"%s\",\"level\":\"%s\"}\n",
                 (unsigned long long)(utc_ms() - (plat_now_ns() - start_ns) / 1000000u), run_id, player[0] ? player : "0000000000000000",
                 coop_diag_q(SEAMLESS_VERSION), coop_net_protocol(),
#ifdef _WIN32
                 "windows",
#elif defined(__APPLE__)
                 "macos",
#else
                 "linux",
#endif
                 level == DG_DEBUG ? "debug" : "normal");
        head_done = true;
    }
    size_t n = used;
    memcpy(part, q, n), used = 0;
    uint64_t gone = lost;
    lost = 0, written += n + strlen(head);
    pthread_mutex_unlock(&lock);
    if (out && (n || head[0])) {
        if (head[0]) fwrite(head, 1, strlen(head), out);
        if (n) fwrite(part, 1, n, out);
        fflush(out);
    }
    if (gone) {
        char m[48];
        snprintf(m, sizeof m, "\"count\":%llu", (unsigned long long)gone);
        event(DG_WARN, "lost", m);
    }
}
// How the launcher reaches the others, which only it knows: it keeps diag/link.txt, one line: "direct", "relay", "lan" or "mixed", a
// blank, then why in plain words (the direct path that would not open). Read here, never by the game's threads.
static void link_look(void) {
    static unsigned turn;
    if (turn++ % 5) return;
    char s[96] = "", m[200], w[2][200];
    FILE *f = fopen(link_file, "rb");
    if (f) {
        size_t n = fread(s, 1, sizeof s - 1, f);
        fclose(f), s[n] = 0, s[strcspn(s, "\r\n")] = 0;
    }
    if (!strcmp(s, link_now)) return;
    char *why = strchr(s, ' ');
    char path[16];
    snprintf(path, sizeof path, "%.*s", (int)(why ? why - s : (long)strlen(s)), s);
    if (*path && strcmp(path, "direct") && strcmp(path, "relay") && strcmp(path, "lan") && strcmp(path, "mixed")) return;
    pthread_mutex_lock(&lock);
    snprintf(link_now, sizeof link_now, "%s", s);
    pthread_mutex_unlock(&lock);
    if (!*path) return;
    if (why) dg_clean(why);
    dg_quote(w[0], sizeof w[0], path, (int)strlen(path)), dg_quote(w[1], 120, why ? why + 1 : "", why ? (int)strlen(why + 1) : 0);
    snprintf(m, sizeof m, "\"path\":%s,\"why\":%.120s", w[0], w[1]);
    event(DG_INFO, "path", m);
}
void coop_diag_path(char *to, size_t cap) {
    pthread_mutex_lock(&lock);
    snprintf(to, cap, "%.*s", (int)strcspn(link_now, " "), link_now);
    pthread_mutex_unlock(&lock);
}
static void *writer(void *arg) {
    (void)arg;
    for (;;) {
        link_look();
        struct timespec ts;
        timespec_get(&ts, TIME_UTC);
        ts.tv_sec += 1;
        pthread_mutex_lock(&lock);
        pthread_cond_timedwait(&more, &lock, &ts);
        pthread_mutex_unlock(&lock);
        pthread_mutex_lock(&file_lock);
        write_out(false);
        pthread_mutex_unlock(&file_lock);
    }
    return NULL;
}
bool coop_diag_flush(unsigned ms) {
    if (!q) return true;
    for (unsigned i = 0;; i++) {  // (never waits on a lock: the thread that crashed may hold it)
        if (!pthread_mutex_trylock(&file_lock)) {
            bool ok = !pthread_mutex_trylock(&lock);
            if (ok) pthread_mutex_unlock(&lock), write_out(true);
            pthread_mutex_unlock(&file_lock);
            if (ok) return true;
        }
        if (i >= ms) return false;
        struct timespec ts = {0, 1000000};
        nanosleep(&ts, NULL);
    }
}
void coop_diag_crash(const char *what) {
    if (!q || ended) return;
    char m[200];
    snprintf(m, sizeof m, "\"msg\":%s", coop_diag_q(what));
    if (!pthread_mutex_trylock(&lock)) pthread_mutex_unlock(&lock), event(DG_ERROR, "log", m);
    ended = true;  // (no "end" line: a crash)
    coop_diag_flush(500);
}
void coop_diag_end(const char *reason) {
    if (!q || ended) return;
    char m[48];
    snprintf(m, sizeof m, "\"reason\":\"%s\"", reason);
    event(DG_INFO, "end", m);
    ended = true;
    coop_diag_flush(1000);
}
static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void old_files(const char *dir) {  // the oldest go: 19 files and 200 MB stay
    DIR *d = opendir(dir);
    if (!d) return;
    char *name[512];
    int n = 0;
    for (struct dirent *e; n < 512 && (e = readdir(d));) {
        size_t k = strlen(e->d_name);
        if (!strncmp(e->d_name, "run-", 4) && k > 6 && !strcmp(e->d_name + k - 6, ".jsonl") && (name[n] = strdup(e->d_name))) n++;
    }
    closedir(d);
    qsort(name, (size_t)n, sizeof *name, by_name);  // (the date comes first in the name)
    unsigned long long sum = 0;
    for (int i = n - 1; i >= 0; i--) {
        char p[1200];
        struct stat st;
        snprintf(p, sizeof p, "%s/%s", dir, name[i]);
        if (!stat(p, &st)) sum += (unsigned long long)st.st_size;
        if (n - i > DG_FILES - 1 || sum > DG_KEEP_BYTES) remove(p);
        free(name[i]);
    }
}
void coop_diag_start(void) {
    const char *e = getenv("SAVAGEWIND_COOP_DIAG"), *lv = getenv("SAVAGEWIND_DIAG_LEVEL");
    if (q || (e && !strcmp(e, "0"))) return;
    if (lv && !strcmp(lv, "debug")) level = DG_DEBUG;
    char dir[1004] = "", path[1200];
    const char *log = plat_log_path();  // (beside the text log: the game data folder)
    if (log && *log && strlen(log) < sizeof dir - 8) {
        snprintf(dir, sizeof dir, "%s", log);
        char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\');
        if (b > a) a = b;
        if (a) a[1] = 0;
        else dir[0] = 0;
    }
    snprintf(dir + strlen(dir), sizeof dir - strlen(dir), "diag");
    dg_mkdir(dir);
    snprintf(link_file, sizeof link_file, "%s/link.txt", dir);
    remove(link_file);  // (of the last game)
    old_files(dir);
    unsigned char r[16] = {0};
    for (int i = 0; i < 16; i++) r[i] = (unsigned char)arc4random();
    for (int i = 0; i < 16; i++) snprintf(run_id + 2 * i, 3, "%02x", r[i]);
    time_t t = time(NULL);
    struct tm g;
#ifdef _WIN32
    gmtime_s(&g, &t);
#else
    gmtime_r(&t, &g);
#endif
    char when[32];
    strftime(when, sizeof when, "%Y%m%d-%H%M%S", &g);
    snprintf(path, sizeof path, "%s/run-%s-%s.jsonl", dir, when, run_id);
    out = fopen(path, "ab");
    char *mem = out ? malloc(DG_QUEUE) : NULL;
    pthread_t th;
    start_ns = plat_now_ns();
    if (!mem || (q = mem, pthread_create(&th, NULL, writer, NULL))) {
        LOG("[diag] the diagnostic journal could not be opened\n");
        if (out) fclose(out);
        free(mem), q = NULL, out = NULL;
        return;
    }
    pthread_detach(th);
    strcat(dir, "/"), who_early(dir);
    seamless_log_tap = coop_diag_tap;
    LOG("[diag] journal: diag/run-%s-%.8s....jsonl\n", when, run_id);
}
