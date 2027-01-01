"""BOTW Seamless Coop: the numbers of the 900 hidden Koroks (writes runtime/coop/seamless_korokids.h).

A Korok found is kept by the game in a bool flag, MainField_Npc_HiddenKorok<Ground|Fly>_<number>. A save from before the
journal says which are found, but only by the flag's crc; the journal needs the name. This lists the numbers, from the
user's own flag catalog (see gen_steps.py). Only numbers are written, no text and no code of the game.

  python -I tools/seamless/gen_koroks.py FLAGS.tsv
"""
import re
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent.parent / "runtime" / "coop" / "seamless_korokids.h"
ids = {"Ground": [], "Fly": []}
for line in Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"bool\S*\tMainField_Npc_HiddenKorok(Ground|Fly)_(\d+)\t", line)
    if m:
        ids[m[1]].append(int(m[2]))
if len(ids["Ground"]) + len(ids["Fly"]) != 900:
    sys.exit("not 900 Koroks in this catalog")
text = ["// BOTW Seamless Coop: the numbers of the 900 hidden Koroks. Made by tools/seamless/gen_koroks.py, do not edit.",
        "#pragma once", f"#define SKI_GROUND {len(ids['Ground'])}  // (the first ones; the rest: HiddenKorokFly)",
        "#define SKI_COUNT 900", "static const uint32_t ski_ids[SKI_COUNT] = {"]
all_ids = sorted(ids["Ground"]) + sorted(ids["Fly"])
text += ["    " + " ".join(f"{v}u," for v in all_ids[i:i + 9]) for i in range(0, 900, 9)]
OUT.write_text("\n".join(text + ["};", ""]), encoding="utf-8", newline="\n")
print(OUT)
