"""gear.py PORT RUN_DIR/pN FOOD [WEAPON]: before a round of a fight, through the game's own menu: draws the weapon at place
WEAPON (default 3) and the first shield when none is equipped any more, leaves the cursor on the food at place FOOD (what
thunderblight.py eats). Broken arms shift the grid, so the same places serve as long as spares last."""
import sys, time
from equip_bow import look, send
port, run, food = int(sys.argv[1]), sys.argv[2], int(sys.argv[3]); weapon = int(sys.argv[4]) if len(sys.argv) > 4 else 3
def do(c, w): send(port, c); time.sleep(w)
def goto(tab, index):
    """Cursor on a place of a tab; index None: just the tab. Returns what is equipped there."""
    for _ in range(30):
        t, cur, blue = look(port, run)
        if t < 0: do("press b 4", .6); do("press plus 6", 1.3); continue
        if t != tab: do("stick r %d 0 6" % (1 if t < tab else -1), .5); continue
        if index is None or cur == index or (index != food and blue): return blue
        if cur < 0: do("stick l 0 1 4", .35); continue
        dx, dy = index % 5 - cur % 5, index // 5 - cur // 5
        do("stick l %d 0 4" % (1 if dx > 0 else -1) if dx else "stick l 0 %d 4" % (-1 if dy > 0 else 1), .3)
    return None
do("release all", .2); do("press plus 6", 1.4); out = []
for tab, index in ((0, weapon), (2, 0)):
    blue = goto(tab, index)
    if not blue: do("press a 4", .6); do("press a 4", .9); out.append("tab %d: %d equipped again" % (tab, index))
goto(4, food); do("press b 5", .5)
print("port", port, out or "arms in hand", flush=True)
