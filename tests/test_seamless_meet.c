// (BOTW Seamless Coop) runtime/coop/seamless_meet.h: who was met, and the entries of the Compendium.
#include <assert.h>
#include "../runtime/coop/seamless_meet.h"
static const struct { const char *flow, *entry, *flag, *when; } rows[] = {
#include "../runtime/coop/seamless_talk_table.inc"
};
static const char *on[3];
static int flag(const char *n, void *ctx) {
    (void)ctx;
    for (int i = 0; i < 3; i++) if (on[i] && !strcmp(on[i], n)) return 1;
    return 0;
}
int main(void) {
    assert(sm_meet("AncientLabo_AncientDoctor001_First") && !sm_meet("AncientLabo_AncientDoctor001_GetSSLv1") && !sm_meet(""));
    // Purah after her assistant was spoken to is another conversation; Pikango met meanwhile changes nothing for her
    uint32_t a = sm_mark(7, "CarryingBlueFireEXMini", flag, NULL);
    on[0] = "AncientLabo_AncientAssistant001_First";
    uint32_t b = sm_mark(7, "CarryingBlueFireEXMini", flag, NULL);
    on[1] = "Artist_FirstTalk";
    assert(a != b && sm_mark(7, "CarryingBlueFireEXMini", flag, NULL) == b);
    on[2] = "AncientLabo_AncientDoctor001_First";
    assert(sm_mark(7, "CarryingBlueFireEXMini", flag, NULL) != b && sm_mark(7, "Water_Relic", flag, NULL) == 7);
    for (int i = 0; i < SM_MEETS; i++) {  // (each one belongs to a conversation that is lived together)
        bool used = false;
        for (size_t k = 0; k < sizeof rows / sizeof *rows; k++) used |= !strncmp(rows[k].flow, sm_meets[i].flow, strlen(sm_meets[i].flow));
        if (!used) printf("no conversation: %s\n", sm_meets[i].flow);
        assert(used);
    }
    // every entry is found at its place, its two flags fit, nothing else is an entry
    for (int i = 0; i < SPB_COUNT; i++) {
        char f[96], w[96];
        spb_flag(i, SPB_FLAG, f, sizeof f), spb_flag(i, SPB_NEW, w, sizeof w);
        assert(spb_find(f) == i && spb_find(w) == -1 && strlen(f) < 80);  // (an entry's name in the journal)
        if (i) assert(strcmp(spb_names[i - 1], spb_names[i]) < 0);
    }
    assert(spb_find("IsRegisteredPictureBook_") == -1 && spb_find("IsRegisteredPictureBook_Link") == -1 && spb_find("PictureBookSize_Animal_Bear_A") == -1);
    puts("test_seamless_meet: ok");
    return 0;
}
