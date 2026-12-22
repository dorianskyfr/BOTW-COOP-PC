"""equip_bow.py PORT [SHOT]: equips the first bow of the pouch through the game's own menu (Bows tab, first slot, A, A)."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send

def equip(port, shot=None):
    def do(c, w): send(port, c); time.sleep(w)
    do("release all", 0.3); do("press plus 6", 2.2)
    for _ in range(6): do("stick r -1 0 6", 0.6)      # Weapons, whatever the tab was
    do("stick r 1 0 6", 0.8)                          # Bows
    for _ in range(4): do("press left 4", 0.35)       # first slot; one press too many goes to the Weapons page
    do("stick r -1 0 6", 0.6); do("stick r 1 0 6", 0.8)
    do("press a 4", 0.9); do("press a 4", 0.9)
    if shot: do("shot " + shot, 0.2)
    do("press plus 6", 1.2)

if __name__ == "__main__":
    equip(int(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else None)