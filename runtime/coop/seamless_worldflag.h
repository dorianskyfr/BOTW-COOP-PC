// BOTW Seamless Coop (WORLDSHARE): the chests and Koroks kept in the adventure's journal, so that every player gets theirs
// at any distance, and whoever is away when they come back. Plain C, no game: tests/test_seamless_worldflag.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool sw_training_scene(const char *flow) { return !strcmp(flow, "Demo719_0") || !strcmp(flow, "TutorialDungeon"); }
static bool sw_training_actor(const char *name) { return !strcmp(name, "Enemy_Guardian_Mini_Practice"); }
static bool sw_training_reward(const char *flag) {
    return !strcmp(flag, "Clear_Dungeon099") || !strcmp(flag, "CompleteTreasure_Dungeon099");
}

static int sw_rupee_actor(const char *name, size_t len) {
    static const struct { const char *name; int value; } rupees[] = {
        {"PutRupee", 1}, {"PutRupee_Blue", 5}, {"PutRupee_Red", 20},
        {"PutRupee_Purple", 50}, {"PutRupee_Silver", 100}, {"PutRupee_Gold", 300},
    };
    for (size_t i = 0; i < sizeof rupees / sizeof rupees[0]; i++)
        if (len == strlen(rupees[i].name) && !strncmp(name, rupees[i].name, len)) return rupees[i].value;
    return 0;
}
static int sw_placed_rupee(const char *flag) {
    const char *actor = !strncmp(flag, "MainField_", 10) ? flag + 10 :
                        !strncmp(flag, "CDungeon_", 9) ? flag + 9 : NULL;
    if (!actor || strncmp(actor, "PutRupee_", 9)) return 0;
    const char *hash = strrchr(actor, '_');
    if (!hash[1] || strspn(hash + 1, "0123456789") != strlen(hash + 1)) return 0;
    return sw_rupee_actor(actor, (size_t)(hash - actor));
}

// A chest's or a Korok's flag: its map, what it is, and the map object's number at the end. The challenges' own maps are
// not in it (their chests come back with each try).
static bool sw_world_flag(const char *f) {
    if (strncmp(f, "MainField_", 10) && strncmp(f, "CDungeon_", 9) && strncmp(f, "MainFieldDungeon_", 17)) return false;
    return strstr(f, "_TBox_") || strstr(f, "_Npc_HiddenKorok");
}
static bool sw_korok_flag(const char *f) { return strstr(f, "_Npc_HiddenKorok") != NULL; }
static uint32_t sw_flag_object(const char *f) {
    const char *u = strrchr(f, '_');
    if (!u || !u[1] || strspn(u + 1, "0123456789") != strlen(u + 1)) return 0;
    unsigned long long v = strtoull(u + 1, NULL, 10);
    return v <= 0xffffffffu ? (uint32_t)v : 0;
}
// (SHRINESHARE) A shrine's flag: finished (its orb goes with it), its door opened (the travel point), all its chests found.
enum { SW_SHRINE_CLEAR = 1, SW_SHRINE_OPEN, SW_SHRINE_CHESTS };
#define SW_SHRINES 140
static int sw_shrine_flag(const char *f, int *num) {
    static const struct { const char *head; size_t len; } k[3] = {{"Clear_Dungeon", 13}, {"Open_Dungeon", 12}, {"CompleteTreasure_Dungeon", 24}};
    for (int i = 0; i < 3; i++) {
        if (strncmp(f, k[i].head, k[i].len)) continue;
        const char *d = f + k[i].len;
        if (strspn(d, "0123456789") != 3 || d[3]) return 0;
        int n = (d[0] - '0') * 100 + (d[1] - '0') * 10 + d[2] - '0';
        if (n >= SW_SHRINES) return 0;
        if (num) *num = n;
        return i + 1;
    }
    return 0;
}
// What of a shrine's flag goes in the journal, and under which name: the orb can come with the chests' flag, a moment
// before the shrine is marked as finished. A finished shrine whose orb was not seen is not told: marked without it, it
// would be lost for who was away. 0: nothing; 1: the flag alone; 2: with one orb.
static int sw_shrine_entry(const char *f, bool orb, char out[32]) {
    int n = 0, kind = sw_shrine_flag(f, &n);
    if (!kind || (kind == SW_SHRINE_CLEAR && !orb)) return 0;
    snprintf(out, 32, "%s%03d", kind == SW_SHRINE_OPEN ? "Open_Dungeon" : orb ? "Clear_Dungeon" : "CompleteTreasure_Dungeon", n);
    return orb && kind != SW_SHRINE_OPEN ? 2 : 1;
}
// A weapon's bonus goes along in the journal behind its name: "Weapon_Sword_004.b80000001.12".
static void sw_name_bonus(char *out, size_t cap, const char *name, uint32_t kind, int32_t value) {
    if (kind && value >= 0) snprintf(out, cap, "%s.b%x.%d", name, kind, value);
    else snprintf(out, cap, "%s", name);
}
static bool sw_name_split(char *name, uint32_t *kind, int32_t *value) {  // (cuts the bonus off the name)
    char *d = strstr(name, ".b");
    *kind = 0, *value = 0;
    if (!d) return false;
    unsigned k;
    int v, n = 0;
    bool ok = sscanf(d, ".b%x.%d%n", &k, &v, &n) == 2 && !d[n] && k && v >= 0;
    *d = 0;
    if (ok) *kind = k, *value = v;
    return ok;
}
