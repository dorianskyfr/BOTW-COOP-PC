// The lines of the text log that become events of the diagnostic journal (runtime/coop_diag.c). Plain C, no game:
// tests/test_seamless_diag.c runs it on lines of real logs.
//
// Why from the log: what happens is already said there, at the very place it happens, in upstream's files and in ours. A second
// call beside each of these lines would touch some sixty places of upstream's code.
#pragma once
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "coop_diag.h"
// pattern: %w a word, %n a number, %* anything up to what follows. Out: $1.. the word or number in quotes, #1.. as a number,
// #m our player number.
typedef struct { int level; const char *kind, *pat, *out; } DgRow;
static const DgRow dg_rows[] = {
    // rewards and things
    {DG_WARN, "reward", "[coop] drops: picked up in both games at once: gave our %w ", "\"op\":\"twice\",\"src\":\"drop\",\"item\":$1,\"count\":1"},
    {DG_INFO, "reward", "[coop] drops: %w (id %w) picked up in both games at once: we keep it", "\"op\":\"have\",\"src\":\"drop\",\"item\":$1,\"count\":1,\"tx\":$2"},
    // (what enters and leaves the pouch is said once, from the pouch itself: coop/seamless_diag.inc; these say why)
    {DG_DEBUG, "item", "[coop] drops: picked up %w: pouch %n -> %n", "\"op\":\"add\",\"item\":$1,\"count\":1,\"src\":\"drop\""},
    {DG_INFO, "object", "[coop] drops: we dropped %w (%*, id %w)", "\"op\":\"create\",\"name\":$1,\"tx\":$3,\"why\":\"we dropped it\""},
    {DG_INFO, "object", "[coop] drops: the other player dropped %w (id %w,%*: made here", "\"op\":\"create\",\"name\":$1,\"tx\":$2,\"why\":\"dropped\""},
    {DG_INFO, "physfix", "[coop] drops: the shared %w (id %w) moved %n m (", "\"name\":$1,\"d\":#3,\"why\":\"lies there\""},
    {DG_INFO, "reward", "[coop] share from the other player: got rupees x%n", "\"op\":\"give\",\"src\":\"share\",\"item\":\"rupees\",\"count\":#1"},
    {DG_INFO, "reward", "[coop] share from the other player: got small key x%n", "\"op\":\"give\",\"src\":\"share\",\"item\":\"small key\",\"count\":#1"},
    {DG_INFO, "reward", "[coop] share from the other player: got %w x%n", "\"op\":\"give\",\"src\":\"share\",\"item\":$1,\"count\":#2"},
    {DG_DEBUG, "reward", "[coop] share from the other player: %w - already", "\"op\":\"have\",\"src\":\"share\",\"tx\":$1"},
    {DG_INFO, "reward", "[seamless] loot: no room for %w (#", "\"op\":\"wait\",\"src\":\"loot\",\"item\":$1"},
    {DG_INFO, "reward", "[seamless] loot: %w (bonus %*) did not fit in our bag", "\"op\":\"wait\",\"src\":\"loot\",\"item\":$1"},
    {DG_INFO, "reward", "[seamless] share %w from player %n waits", "\"op\":\"wait\",\"src\":\"share\",\"tx\":$1,\"p\":#2"},
    {DG_INFO, "reward", "[seamless] step %w from player %n waits", "\"op\":\"wait\",\"src\":\"step\",\"tx\":$1,\"p\":#2"},
    {DG_WARN, "reward", "[seamless] %n taken by two at once: our %w x%n put back", "\"op\":\"twice\",\"src\":\"chest\",\"tx\":$1,\"item\":$2,\"count\":#3"},
    {DG_WARN, "reward", "[seamless] bag log: place %w taken by two: %w %n", "\"op\":\"twice\",\"src\":\"chest\",\"tx\":$1,\"item\":$2,\"count\":#3"},
    {DG_WARN, "reward", "[seamless] bag log: level %w bought by two: %w %n", "\"op\":\"twice\",\"src\":\"level\",\"tx\":$1,\"item\":$2,\"count\":#3"},
    {DG_ERROR, "reward", "[seamless] deathbag: dish %w (effect %n) could not be given back", "\"op\":\"lost\",\"src\":\"restore\",\"item\":$1,\"count\":1"},
    {DG_DEBUG, "item", "[seamless] deathbag: %w x%n got since the save: back", "\"op\":\"add\",\"item\":$1,\"count\":#2,\"src\":\"restore\""},
    {DG_DEBUG, "item", "[seamless] deathbag: %w x%n used since the save: taken", "\"op\":\"remove\",\"item\":$1,\"count\":#2,\"src\":\"restore\""},
    {DG_DEBUG, "progress", "[seamless] journal: %w (ours", "\"flag\":$1,\"p\":#m"},
    // deaths and loads
    {DG_INFO, "death", "[coop] revive: our player died", "\"p\":#m"},
    {DG_INFO, "respawn", "[coop] reload: over (our Link is back)", "\"p\":#m"},
    {DG_INFO, "save", "[coop] hostsave: %* written to slot %n", "\"op\":\"written\",\"kind\":$1,\"slot\":#2"},
    {DG_INFO, "save", "[coop] save icon: native %w (state %n, worker %n)", "\"op\":\"indicator\",\"state\":#2,\"worker\":#3,\"display\":$1"},
    {DG_WARN, "save", "[coop] save icon: still up %n s after the last save (asked %n): %*", "\"op\":\"left up\",\"state\":#2,\"result\":$3"},
    {DG_WARN, "log", "[coop] slow: %* took %n ms in one frame", "\"op\":\"slow\",\"part\":$1,\"ms\":#2"},
    {DG_WARN, "save", "[coop] savestuck: the game's save has not finished for 20 s (state %n, save-file worker %n,", "\"op\":\"stalled\",\"state\":#1,\"worker\":#2"},
    {DG_INFO, "save", "[coop] savestuck: the game's save is idle again", "\"op\":\"idle\""},
    {DG_INFO, "save", "[seamless] given: autosave after a reward or a purchase: %*", "\"op\":\"requested\",\"result\":$1"},
    {DG_INFO, "marker", "[coop] ping: player %n's ping %n removed (%*)", "\"p\":#1,\"id\":#2,\"op\":\"removed\",\"reason\":$3"},
    {DG_INFO, "reward", "[seamless] world rupee: %w x%n %*", "\"op\":\"found\",\"src\":\"ground\",\"tx\":$1,\"count\":#2"},
    {DG_INFO, "reward", "[seamless] loot: loose %w: the one of that place we have already", "\"op\":\"have\",\"src\":\"loot\",\"item\":$1,\"count\":1"},
    {DG_INFO, "reward", "[seamless] loot: %w #%n of %n: just taken by us too", "\"op\":\"have\",\"src\":\"loot\",\"item\":$1,\"count\":1"},
    {DG_WARN, "reward", "[seamless] loot: %w #%n of %n went beside us", "\"op\":\"missed\",\"src\":\"loot\",\"item\":$1,\"count\":1"},
    {DG_INFO, "object", "[seamless] legs: leg %n of Guardian %n broke here", "\"op\":\"destroy\",\"obj\":$2,\"name\":\"Guardian leg\",\"why\":\"broken here\""},
    {DG_INFO, "object", "[seamless] legs: player %n hurt leg %n of Guardian %n: it breaks here too", "\"op\":\"destroy\",\"obj\":$3,\"name\":\"Guardian leg\",\"why\":\"broken by a partner\""},
    {DG_WARN, "physfix", "[coop] road %w %w: JUMPED %n m on our screen", "\"name\":$1,\"obj\":$2,\"d\":#3,\"why\":\"jumped on our screen\""},
    {DG_INFO, "authority", "[coop] road %w %w: route now follows id %w on the same actor", "\"name\":$1,\"obj\":$2,\"current\":$3,\"why\":\"route continued\""},
    {DG_WARN, "physfix", "[coop] chest motion: %w %n vertical %n m/s (owner %n, claim %n, ice %n, float %n, runes %n)",
     "\"name\":$1,\"obj\":$2,\"vy\":#3,\"owner\":#4,\"claim\":#5,\"ice\":#6,\"float\":#7,\"runes\":#8"},
    {DG_INFO, "object", "[coop] enemy %w %n died here", "\"op\":\"destroy\",\"obj\":$2,\"name\":$1,\"why\":\"killed here\""},
    {DG_INFO, "scene", "[coop] talk: event call %w / %w", "\"flow\":$1,\"entry\":$2"},
    // who runs what
    {DG_INFO, "authority", "[coop] objects: %w %n is the other player's now (claim %n, player %n)", "\"obj\":$2,\"name\":$1,\"to\":#4,\"why\":\"theirs\""},
    {DG_INFO, "authority", "[coop] objects: %w %n: player %n's -> player %n's now", "\"obj\":$2,\"name\":$1,\"from\":#3,\"to\":#4,\"why\":\"theirs\""},
    {DG_INFO, "authority", "[coop] objects: %w %n moved here: ours", "\"obj\":$2,\"name\":$1,\"to\":#m,\"why\":\"moved\""},
    {DG_INFO, "authority", "[coop] objects: %w %n lifted here: ours", "\"obj\":$2,\"name\":$1,\"to\":#m,\"why\":\"lifted\""},
    {DG_INFO, "authority", "[coop] objects: %w %n drifting, our player is at it: ours", "\"obj\":$2,\"name\":$1,\"to\":#m,\"why\":\"near\""},
    {DG_INFO, "authority", "[coop] objects: %w %n kept where it is: ours", "\"obj\":$2,\"name\":$1,\"to\":#m,\"why\":\"kept\""},
    {DG_INFO, "authority", "[coop] enemy %w %n: this side runs it now", "\"obj\":$2,\"name\":$1,\"to\":#m,\"why\":\"enemy\""},
    {DG_INFO, "authority", "[coop] enemy %w %n: the guest runs it now", "\"obj\":$2,\"name\":$1,\"from\":0,\"why\":\"enemy\""},
    {DG_INFO, "authority", "[coop] enemy %w %n: the host runs it now", "\"obj\":$2,\"name\":$1,\"to\":0,\"why\":\"enemy\""},
    // Sheikah powers
    {DG_INFO, "rune", "[coop] objects: %w %n held by our Magnesis", "\"op\":\"hold\",\"rune\":\"magnesis\",\"obj\":$2,\"name\":$1,\"p\":#m"},
    {DG_INFO, "rune", "[coop] objects: %w %n frozen by our Stasis", "\"op\":\"lock\",\"rune\":\"stasis\",\"obj\":$2,\"name\":$1,\"p\":#m"},
    {DG_INFO, "rune", "[coop] stasis: %w %n released here", "\"op\":\"release\",\"rune\":\"stasis\",\"obj\":$2,\"name\":$1,\"p\":#m"},
    {DG_INFO, "rune", "[coop] stasis: %w %n frozen by the other player's Stasis", "\"op\":\"lock\",\"rune\":\"stasis\",\"obj\":$2,\"name\":$1"},
    {DG_INFO, "rune", "[seamless] stasis: %w %n: %*", "\"op\":\"push\",\"rune\":\"stasis\",\"obj\":$2,\"name\":$1,\"detail\":$3"},
    {DG_INFO, "rune", "[coop] cryonis: our block %w placed at", "\"op\":\"create\",\"rune\":\"cryonis\",\"obj\":$1,\"p\":#m"},
    {DG_INFO, "rune", "[coop] cryonis: our block %w gone (%*)", "\"op\":\"gone\",\"rune\":\"cryonis\",\"obj\":$1,\"why\":$2"},
    {DG_INFO, "rune", "[coop] cryonis: copy %w gone (%*)", "\"op\":\"gone\",\"rune\":\"cryonis\",\"obj\":$1,\"why\":$2"},
    {DG_INFO, "fire", "[coop] fire: %w %n lit here at", "\"op\":\"lit\",\"obj\":$2,\"name\":$1,\"p\":#m"},
    {DG_INFO, "fire", "[coop] fire: %w %n put out here at", "\"op\":\"out\",\"obj\":$2,\"name\":$1,\"p\":#m"},
    // put right
    {DG_WARN, "physfix", "[seamless] foeground: %w %n went through the ground", "\"obj\":$2,\"name\":$1,\"why\":\"under the ground\""},
    {DG_INFO, "physfix", "[seamless] foeground: %w %n: speed", "\"obj\":$2,\"name\":$1,\"why\":\"fall speed cleared\""},
    {DG_INFO, "physfix", "[coop] objects: %w %n landed here at %* (theirs %*, %n m apart)", "\"obj\":$2,\"name\":$1,\"d\":#5,\"why\":\"landed\""},
    {DG_INFO, "physfix", "[seamless] fire: %w %n is %w here after its load, %w for the session", "\"obj\":$2,\"name\":$1,\"why\":\"fire state\""},
    {DG_INFO, "physfix", "[seamless] reload: %n enemies and %n items of the session put back", "\"why\":\"after a load\",\"enemies\":#1,\"items\":#2"},
    // ways opened, dragons, the horse, the slate (a passage that could not be set, or a bad event, is also said by dg_trouble)
    {DG_DEBUG, "progress", "[seamless] passage: %w destroyed by player %n", "\"flag\":$1,\"p\":#2"},
    {DG_DEBUG, "progress", "[seamless] passage: %w destroyed here: told", "\"flag\":$1,\"p\":#m"},
    {DG_DEBUG, "progress", "[seamless] passage: %w from player %n", "\"flag\":$1,\"p\":#2"},
    {DG_INFO, "object", "[seamless] passage: %w: gone here too", "\"op\":\"destroy\",\"name\":$1,\"why\":\"passage\""},
    {DG_WARN, "desync", "[seamless] passage: %w: its flag could NOT be set", "\"what\":\"passage flag not set\",\"name\":$1"},
    {DG_INFO, "physfix", "[seamless] dragon: %w placed where the partner's flies, %n m", "\"name\":$1,\"d\":#2,\"why\":\"dragon placed\""},
    {DG_INFO, "physfix", "[seamless] dragon: %w set where player %n's flies (%n m", "\"name\":$1,\"p\":#2,\"d\":#3,\"why\":\"dragon moved\""},
    {DG_INFO, "desync", "[seamless] horse: %w stays %n m behind while we ride", "\"what\":\"horse left behind\",\"name\":$1,\"d\":#2"},
    {DG_INFO, "physfix", "[seamless] slate: %w was missing beside the camera", "\"name\":$1,\"why\":\"slate flag put back\""},
    // the network
    {DG_WARN, "log", "[coop] player %n is behind: %*", "\"msg\":\"a player is behind: short-lived effects not sent\",\"p\":#1"},
    {DG_WARN, "log", "[coop] the host had given our place away: we join again (%n events", "\"msg\":\"the host had given our place away\",\"events\":#1"},
};
#define DG_ROWS (sizeof dg_rows / sizeof *dg_rows)

// Does the line begin that way? cap: where each %-part begins and how long it is.
typedef struct { const char *s; int n; } DgCap;
static bool dg_match(const char *p, const char *s, DgCap cap[8], int *nc) {
    int k = 0;
    while (*p) {
        if (*p != '%') {
            if (*p++ != *s++) return false;
            continue;
        }
        char kind = p[1];
        p += 2;
        const char *b = s;
        if (kind == 'n') {
            if (*s == '-' || *s == '+') s++;
            if (!isdigit((unsigned char)*s)) return false;
            while (isdigit((unsigned char)*s) || (*s == '.' && isdigit((unsigned char)s[1]))) s++;
        } else if (kind == 'w') {
            while (*s && *s != ' ' && *s != '\n' && !(*s == *p && (s[1] == p[1] || !p[1]))) s++;
            if (s == b) return false;
        } else {  // (anything up to the literal text that follows; none: the rest of the line)
            size_t lit = strcspn(p, "%");
            if (!lit) s += strcspn(s, "\n");
            else while (*s && strncmp(s, p, lit)) s++;
            if (lit && !*s) return false;
        }
        if (k < 8) cap[k++] = (DgCap){b, (int)(s - b)};
    }
    *nc = k;
    return true;
}
// text of n bytes as a JSON string into out (always closed); the number of bytes written.
static size_t dg_quote(char *out, size_t cap, const char *s, int n) {
    size_t w = 0;
    if (cap < 3) return 0;
    out[w++] = '"';
    for (int i = 0; i < n && w + 8 < cap; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '"' || ch == '\\') out[w++] = '\\', out[w++] = (char)ch;
        else if (ch < 0x20) w += (size_t)snprintf(out + w, cap - w, "\\u%04x", ch);
        else out[w++] = (char)ch;
    }
    while (w > 1 && ((unsigned char)out[w - 1] & 0xc0) == 0x80) {  // (cut inside a letter of several bytes: that letter goes)
        size_t b = w - 1;
        while (b > 1 && ((unsigned char)out[b] & 0xc0) == 0x80) b--;
        unsigned char l = (unsigned char)out[b];
        size_t want = l >= 0xf0 ? 4 : l >= 0xe0 ? 3 : l >= 0xc0 ? 2 : 1;
        if (w - b >= want) break;
        w = b;
    }
    if (w > 1 && (unsigned char)out[w - 1] >= 0xc0) w--;
    out[w++] = '"', out[w] = 0;
    return w;
}
static void dg_fill(char *out, size_t cap, const char *t, const DgCap *c, int nc, int me) {
    size_t w = 0;
    for (; *t && w + 1 < cap; t++) {
        int i = t[1] - '1';
        if ((*t == '$' || *t == '#') && i >= 0 && i < nc) {
            if (*t == '$') w += dg_quote(out + w, cap - w, c[i].s, c[i].n);
            else {
                char num[32];
                snprintf(num, sizeof num, "%.*s", c[i].n < 31 ? c[i].n : 31, c[i].s);
                w += (size_t)snprintf(out + w, cap - w, "%g", strtod(num, NULL));
            }
            t++;
        } else if (*t == '#' && t[1] == 'm') w += (size_t)snprintf(out + w, cap - w, "%d", me), t++;
        else out[w++] = *t;
        if (w >= cap) w = cap - 1;
    }
    out[w] = 0;
}
// A line of the log to an event; false: it says nothing for the journal.
static bool dg_event(const char *line, int me, const DgRow **row, char *out, size_t cap) {
    if (strncmp(line, "[coop] ", 7) && strncmp(line, "[seamless] ", 11)) return false;
    DgCap c[8];
    int nc = 0;
    for (size_t i = 0; i < DG_ROWS; i++) {
        if (!dg_match(dg_rows[i].pat, line, c, &nc)) continue;
        dg_fill(out, cap, dg_rows[i].out, c, nc, me);
        *row = &dg_rows[i];
        return true;
    }
    return false;
}
// Lines nobody listed that sound like trouble. (Not the graphics' and the setup's chatter: [vk], [fs]...)
static int dg_trouble(const char *l) {
    static const char *const bad[] = {"FATAL", "*** exception", "[hang]"};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) if (!strncmp(l, bad[i], strlen(bad[i]))) return DG_ERROR;
    if (strncmp(l, "[coop] ", 7) && strncmp(l, "[seamless] ", 11)) return -1;
    static const char *const warn[] = {"FAILED", "could NOT", "giving up", "not believed", "bad event", "invalid", "refused", "again and again", "no memory", ": FULL"};
    for (unsigned i = 0; i < sizeof warn / sizeof *warn; i++) if (strstr(l, warn[i])) return DG_WARN;
    return -1;
}
static bool dg_hex(char ch) { return isdigit((unsigned char)ch) || (ch >= 'a' && ch <= 'f'); }
// Nothing private in a line kept whole: quoted text, folders, addresses, ids of 32 digits, "(nickname)" after a player.
static void dg_clean(char *s) {
    for (char *p = s; *p; p++) {
        if (*p == '"') {
            char *e = strchr(p + 1, '"');
            if (!e) { *p = 0; return; }
            memset(p + 1, '*', (size_t)(e - p - 1)), p = e;
        } else if (p[0] && p[1] == ':' && (p[2] == '\\' || p[2] == '/') && isalpha((unsigned char)*p)) {
            while (*p && *p != ')' && *p != ',' && *p != '\n') *p++ = '*';  // (a folder may hold spaces)
            if (!*p) return;
        } else if (isdigit((unsigned char)*p) && (p == s || !(isalnum((unsigned char)p[-1]) || p[-1] == '.'))) {
            char *q = p;
            int dots = 0;
            while (isdigit((unsigned char)*q) || *q == 'x' || (*q == '.' && (isdigit((unsigned char)q[1]) || q[1] == 'x'))) dots += *q++ == '.';
            if (dots == 3) memset(p, '*', (size_t)(q - p));
            if (dots) p = q - 1;
        }
        if (dg_hex(*p) && (p == s || !isalnum((unsigned char)p[-1]))) {
            char *q = p;
            while (dg_hex(*q)) q++;
            if (q - p >= 32) memset(p, '*', (size_t)(q - p)), p = q - 1;
        }
        if (!strncmp(p, "player ", 7) && isdigit((unsigned char)p[7]) && p[8] == ' ' && p[9] == '(') {
            for (p += 10; *p && *p != ')'; p++) *p = '*';
            if (!*p) return;
        }
    }
}
