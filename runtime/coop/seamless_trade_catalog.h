// Seamless G6. Match an exact local CanGetPouch actor, not just its name prefix.
#ifndef SEAMLESS_TRADE_CATALOG_H
#define SEAMLESS_TRADE_CATALOG_H
#include "seamless_trade.h"
#include "../items.h"

static bool st_catalog_match(const StTrade *t, const GameItem *it) {
    if (!it || !it->actor || !st_name_ok(t->item) || strcmp(t->item, it->actor) ||
        !st_family_ok(t) || it->stack != st_stackable(t->type)) return false;
    int cat;
    switch (t->type) {
        case 0: cat = ITEMCAT_WEAPON; break;
        case 1: cat = ITEMCAT_BOW; break;
        case 2: cat = ITEMCAT_ARROW; break;
        case 3: cat = ITEMCAT_SHIELD; break;
        case 7: cat = ITEMCAT_MATERIAL; break;
        default: return false;
    }
    return it->cat == cat && t->value > 0 &&
           (it->stack ? t->count == t->value && t->count <= 999 && !t->mod && !t->modval
                      : t->count == 1 && t->value <= 1000000);
}
#endif
