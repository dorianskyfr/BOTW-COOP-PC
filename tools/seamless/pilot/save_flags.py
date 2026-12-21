"""flags.py SAVE [SAVE...] : print key Ruta/G4 values from game_data.sav files (read-only)."""
import os, sys, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from gen_steps import read_pairs

NAMES = ["Die_PGanonWater", "Clear_RemainsWater", "Water_Relic_Step5", "IsGet_App_WaterRelic",
         "Access_AllTerminalWater", "Find_4Relic_1stClear", "Find_4Relic_2ndClear", "Water_Relic_Finish",
         "IsPlayed_Demo121_0", "MaxHartValue", "Enter_RemainsWater", "HeartUtuwa_RemainsWater"]
for path in sys.argv[1:]:
    p = dict(read_pairs(path)) if not isinstance(read_pairs(path), dict) else read_pairs(path)
    vals = []
    for n in NAMES:
        h = zlib.crc32(n.encode()) & 0xffffffff
        vals.append("%s=%s" % (n, p.get(h, "-")))
    print(path.split("runs\\")[-1]); print("  " + "  ".join(vals))

