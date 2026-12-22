"""ganon_kit.py PORT RUN_DIR [SWORD_PLACE] [SHIELD_PLACE]: gets one player ready for ganon_pilot.py (assisted, documented).
Closes the tutorial hints, gives fairies, arrows, a one-handed sword and two Hylian shields, and equips the sword, the
shield and a bow through the game's own menu. A two-handed weapon or a missing shield makes every beam parry fail."""
import os, subprocess, sys, time
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
port, run = int(sys.argv[1]), sys.argv[2]
import equip_bow as e
from ctl import send

subprocess.run([sys.executable, os.path.join(here, "free.py"), str(port), os.path.join(run, "savagewind.log"), "25"])
for g in ("Animal_Insect_F 15", "Weapon_Sword_024 1", "Weapon_Shield_030 1", "Weapon_Shield_030 1",
          "Weapon_Bow_033 1", "NormalArrow 300"):
    print("ASSIST give", g); send(port, "give " + g); time.sleep(0.4)

# (the new sword is the 4th weapon, the first Hylian shield the 2nd shield of the prepared saves)
e.equip(port, run, 0, int(sys.argv[3]) if len(sys.argv) > 3 else 3)
e.equip(port, run, 2, int(sys.argv[4]) if len(sys.argv) > 4 else 1)
