// BOTW Seamless Coop: what a save has already done that the adventure's journal does not know: Koroks found and shrines
// finished before the journal began, or with a version that did not write them down. Everyone else then never got them: the
// players' counts stayed different for good (17 Koroks counted by the host, 13 in the journal, session of 2026-12-31).
// The store of flags is read once per loaded save (ssd_see, by crc); what is found goes into the journal a little at a time.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seamless_korokids.h"
#define SSD_SHRINES 136  // (Dungeon000 to 135: the shrines with a monk and an orb)
#define SSD_COUNT (SKI_COUNT + SSD_SHRINES)
typedef struct { uint32_t crc; uint16_t what; } SsdKey;
typedef struct {
    SsdKey key[SSD_COUNT];  // by crc
    bool ready;
    uint8_t want[SSD_COUNT];
    int at, left, koroks;  // left: still to look at; koroks: found in this save
} SsdSeed;

static bool ssd_korok(int what) { return what < SKI_COUNT; }
static void ssd_name(int what, char out[48]) {
    if (ssd_korok(what)) snprintf(out, 48, "MainField_Npc_HiddenKorok%s_%u", what < SKI_GROUND ? "Ground" : "Fly", ski_ids[what]);
    else snprintf(out, 48, "Clear_Dungeon%03d", what - SKI_COUNT);
}
static int ssd_cmp(const void *a, const void *b) {
    uint32_t x = ((const SsdKey *)a)->crc, y = ((const SsdKey *)b)->crc;
    return x < y ? -1 : x > y;
}
// Before the flags of a save are shown to it.
static void ssd_begin(SsdSeed *s, uint32_t (*crc)(const char *)) {
    if (!s->ready) {
        for (int i = 0; i < SSD_COUNT; i++) {
            char n[48];
            ssd_name(i, n);
            s->key[i].crc = crc(n), s->key[i].what = (uint16_t)i;
        }
        qsort(s->key, SSD_COUNT, sizeof *s->key, ssd_cmp);
        s->ready = true;
    }
    memset(s->want, 0, sizeof s->want);
    s->at = s->left = s->koroks = 0;
}
// A flag that is on in the save.
static void ssd_see(SsdSeed *s, uint32_t crc) {
    SsdKey k = {crc, 0};
    const SsdKey *f = (const SsdKey *)bsearch(&k, s->key, SSD_COUNT, sizeof *s->key, ssd_cmp);
    if (!f || s->want[f->what]) return;
    s->want[f->what] = 1, s->left++;
    if (ssd_korok(f->what)) s->koroks++;
}
// The next one to look at (-1: none left), its flag's name and what it gives.
static int ssd_next(SsdSeed *s, char name[48], const char **item) {
    while (s->left > 0 && s->at < SSD_COUNT) {
        int w = s->at++;
        if (!s->want[w]) continue;
        s->left--;
        ssd_name(w, name);
        *item = ssd_korok(w) ? "Obj_KorokNuts" : "Obj_DungeonClearSeal";
        return w;
    }
    s->left = 0;
    return -1;
}
