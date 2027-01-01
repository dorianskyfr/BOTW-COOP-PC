"""BOTW Seamless Coop: the entries of the Hyrule Compendium (writes runtime/coop/seamless_picnames.h).

An entry registered is kept by the game in a bool flag, IsRegisteredPictureBook_<actor>. Read from the user's own flag
catalog (see gen_steps.py). Only the names are written, no text, no picture and no code of the game.

  python -I tools/seamless/gen_picbook.py FLAGS.tsv
"""
import re
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent.parent / "runtime" / "coop" / "seamless_picnames.h"
names = {k: set() for k in ("IsRegisteredPictureBook_", "IsNewPictureBook_")}
for line in Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"bool\S*\t(IsRegisteredPictureBook_|IsNewPictureBook_)(\w+)\t", line)
    if m:
        names[m[1]].add(m[2])
both = sorted(names["IsRegisteredPictureBook_"])
if len(both) != 394 or set(both) != names["IsNewPictureBook_"]:
    sys.exit("not the 394 entries expected in this catalog")
text = ["// BOTW Seamless Coop: the entries of the Hyrule Compendium. Made by tools/seamless/gen_picbook.py, do not edit.",
        "#pragma once", f"#define SPB_COUNT {len(both)}", "static const char *const spb_names[SPB_COUNT] = {"]
text += [f'    "{n}",' for n in both]
OUT.write_text("\n".join(text + ["};", ""]), encoding="utf-8", newline="\n")
print(OUT)
