"""equip_bow.py PORT RUN_DIR [TAB] [INDEX]: equips one item of a pouch tab through the game's own menu.
TAB: 0 weapons, 1 bows (default), 2 shields. INDEX: its place in the grid, from 0 (default 0; 5 per row).
It reads the open tab, the cursor and the equipped item (blue) in the game's picture, and does nothing when the item is
equipped already. Prints what it saw. Needs Pillow and numpy."""
import os, sys, time
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send

def look(port, run):
    path = os.path.join(run, "build", "equip.png")
    send(port, "shot build/equip.png"); time.sleep(0.25)
    a = np.asarray(Image.open(path).convert("RGB")).astype(int)
    tabs = [int((a[158:184, x - 16:x + 16].min(2) > 200).sum()) for x in range(186, 560, 58)]
    tab = int(np.argmax(tabs)) if max(tabs) > 40 else -1
    cur, blue = -1, []
    for i in range(20):
        x, y = 164 + 98 * (i % 5), 262 + 98 * (i // 5)
        if y > 560: break
        c = a[y - 40:y + 41, x - 40:x + 41]
        if c.shape[:2] != (81, 81): continue
        if min(c[0:3, 0:3].min(), c[0:3, 78:81].min(), c[78:81, 0:3].min()) > 170: cur = i
        if ((c[..., 2] > 200) & (c[..., 0] < 90)).mean() > 0.25: blue.append(i)
    return tab, cur, blue

def equip(port, run, tab=1, index=0):
    def do(c, w): send(port, c); time.sleep(w)
    do("release all", 0.3); do("press plus 6", 1.8)
    ok = False
    for _ in range(40):
        t, cur, blue = look(port, run)
        if t < 0:                                          # (a hint is in the way: A closes it)
            do("press a 4", 1.2); do("press a 4", 0.6); do("press plus 6", 1.8); continue
        if t != tab: do("stick r %d 0 6" % (1 if t < tab else -1), 0.8); continue
        if index in blue: ok = True; break
        if cur < 0: do("stick l 0 1 4", 0.5); continue      # (the cursor is on a lower row or between two places)
        if cur != index:
            # (the column first: down does nothing where the row below is empty)
            dx, dy = index % 5 - cur % 5, index // 5 - cur // 5
            do("stick l %d 0 4" % (1 if dx > 0 else -1) if dx else "stick l 0 %d 4" % (-1 if dy > 0 else 1), 0.45); continue
        do("press a 4", 0.8); do("press a 4", 0.9)
    print("port %d tab %d item %d equipped=%s (equipped here: %s)" % (port, tab, index, ok, blue), flush=True)
    do("press plus 6", 1.2)
    return ok

if __name__ == "__main__":
    a = sys.argv
    equip(int(a[1]), a[2], int(a[3]) if len(a) > 3 else 1, int(a[4]) if len(a) > 4 else 0)
