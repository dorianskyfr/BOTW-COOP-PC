"""save_flags.py SAVE [SAVE...] : print key Divine Beast values from game_data.sav files (read-only).
SAVE_FLAGS_BEAST=Water (default) | Wind | Fire | Electric picks the beast; SAVE_FLAGS_EXTRA="Flag1,Flag2" adds names."""
import os, sys, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from gen_steps import read_pairs

B = os.environ.get("SAVE_FLAGS_BEAST", "Water")
NAMES = ["Die_PGanon" + B, "Clear_Remains" + B, B + "_Relic_Step5", "IsGet_App_" + B + "Relic",
         "Access_AllTerminal" + B, "Find_4Relic_1stClear", "Find_4Relic_2ndClear", "Find_4Relic_3rdClear",
         B + "_Relic_Finish", B + "_Relic_Dungeon", "MaxHartValue", "Enter_Remains" + B, "HeartUtuwa_Remains" + B]
NAMES += [n for n in os.environ.get("SAVE_FLAGS_EXTRA", "").split(",") if n]
for path in sys.argv[1:]:
    r = read_pairs(path)
    p = r if isinstance(r, dict) else dict(r)
    vals = []
    for n in NAMES:
        h = zlib.crc32(n.encode()) & 0xffffffff
        vals.append("%s=%s" % (n, p.get(h, "-")))
    print(path.split("runs\\")[-1]); print("  " + "  ".join(vals))
