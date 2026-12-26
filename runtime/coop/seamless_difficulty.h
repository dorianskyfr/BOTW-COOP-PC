// (BOTW Seamless Coop) The adventure's difficulty, chosen once in the launcher when the adventure is created and told to
// every player's game: SAVAGEWIND_COOP_DIFFICULTY = normal | expert (absent: the title menu is the game's own).
// The game asks for it in its title menu, whose Master Mode and normal variants each list their own saves. Here a press
// on Continue / New Game in the other variant presses the menu's own "Play in Master Mode" / "Normal Mode" button
// instead, and that button does nothing once the menu is in the adventure's mode. No flag and no save is written.
// Included by ui/game_options.mm (rd32, wr32, rd64, pane_shown).
#pragma once
#include <stdlib.h>
#include <string.h>

#define SD_CONTINUE 0x69u
#define SD_NEWGAME 0x6au
#define SD_NEWGAME_HARD 0x6bu  // (Options in the normal variant)
#define SD_SWITCH 0x6fu        // the variant's switch

extern "C" void rt_seamless_notice(const char *text, unsigned ms);
extern "C" void seamless_title_seen(void);  // coop/seamless_newgame.inc
extern "C" int seamless_mode_live(void);

static uint64_t sd_button;  // a button pressed as the switch: its own id is put back at the menu's next update
static uint32_t sd_id;

static int sd_want(void) {  // 0 Normal, 1 Expert (Master Mode), -1 not chosen
    static int want = -2;
    if (want == -2) {
        const char *v = getenv("SAVAGEWIND_COOP_DIFFICULTY");
        want = !v ? -1 : !strcmp(v, "expert") ? 1 : !strcmp(v, "normal") ? 0 : -1;
    }
    return want;
}

static void sd_restore(void) {  // (every update of the title menu)
    seamless_title_seen();
    if (sd_button) wr32(sd_button + 0x44, sd_id), sd_button = 0;
}

// Is the switch offered (the add-on content is there)? The buttons are a ring of nodes at +8.
static bool sd_has_switch(uint64_t button) {
    uint64_t first = button + 8, node = first;
    for (int i = 0; i < 16 && node; i++) {
        uint64_t b = node - 8;
        if (rd32(b + 0x44) == SD_SWITCH && rd64(b + 0x18) && pane_shown(rd64(b + 0x18))) return true;
        node = rd64(node + 8);
        if (node == first) break;
    }
    return false;
}

// A press in the title menu (no_options: this variant has no Options, 0x6b is New Game). True: the menu does nothing
// with it. The variant alone does not tell the mode: with a save, Master Mode's menu has Options too (seen 2026-12-26).
static bool sd_press(uint32_t id, bool no_options, uint64_t button) {
    int want = sd_want(), live = seamless_mode_live();
    bool hard = live < 0 ? no_options : live == 1;
    if (want < 0 || !button) return false;
    const char *mode = want ? tr("This adventure is in Master Mode.") : tr("This adventure is in Normal Mode.");
    if (id == SD_SWITCH) {
        if (hard != (want == 1)) return false;
        rt_seamless_notice(mode, 5000);
        fprintf(stderr, "[seamless] difficulty: the title menu stays in %s\n", want ? "Expert" : "Normal");
        return true;
    }
    if (hard == (want == 1)) return false;
    if (id != SD_CONTINUE && id != SD_NEWGAME && !(no_options && id == SD_NEWGAME_HARD)) return false;
    rt_seamless_notice(mode, 5000);
    if (!sd_has_switch(button)) {
        fprintf(stderr, "[seamless] difficulty: %s wanted, the title menu has no switch (add-on content missing?)\n",
                want ? "Expert" : "Normal");
        return true;
    }
    sd_restore();
    sd_button = button, sd_id = id;
    wr32(button + 0x44, SD_SWITCH);
    fprintf(stderr, "[seamless] difficulty: button %#x pressed in the other mode's menu: switching to %s\n", id,
            want ? "Expert" : "Normal");
    return false;
}
