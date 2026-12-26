"""BOTW Seamless Coop: what is bought, given or received once, by flag (writes runtime/coop/seamless_paid.inc).

After a death DEATHBAG gives our pouch and rupees back as they were, but the save it loaded has forgotten what they were
spent on, and who gave us something once. This tool lists the flags to put back with them, from the event flows of the
user's own RomFS. A flag is listed when an event that gives, takes, buys or sells something turns it on, and:
  - the game saves it, and never resets it by itself;
  - no event ever turns it off: having it on again is always right;
  - it is not one the quests already share and keep (runtime/coop/world.inc, seamless_steps.inc).

  python tools/seamless/gen_paid.py ROMFS FLAGS.tsv      (needs the oead and evfl modules; FLAGS.tsv: gen_steps.py)

Only flag names are written, no text and no code of the game.
"""
import collections
import glob
import re
import sys
from pathlib import Path

import evfl
import oead
from evfl import event as E

REPO = Path(__file__).resolve().parent.parent.parent
GIVES = {"Demo_" + a for a in (
    "IncreasePorchItem IncreaseRupee AppearRupee AddGameDataToRupee IncreaseNumHeroSeal IncreaseNumKorokNuts GetItem "
    "IncreaseNumDungeonClrSeal IncreasePlayerMaxHeart IncreasePlayerMaxStamina SellItem BuyItem OpenItemDownloadDemo "
    "AppearRupeeInMiniGame").split()}
# The challenges with a pouch of their own (seamless_trial.inc), the horse ridden last, the help pages.
NOT = re.compile(r"^(OneHundred_|Horse_Is_|Guide_)|FinalTrial")
# Set by the great fairies' event under a name it is given: not readable in the flow.
MORE = [f"RevivalGreatFairy{i}" for i in (1, 2, 4, 5)] + [f"GreatFairy{i}_Talk" for i in range(1, 5)]
# Horse gear, given or bought once: these flags are the gear itself.
MORE += [f"IsGet_GameRomHorse{p}_{i:02}" for p in ("Reins", "Saddle") for i in (1, 2, 3, 4, 5, 10)]


def raw(b):
    return bytes(oead.yaz0.decompress(b)) if b[:4] == b"Yaz0" else bytes(b)


def flows(data, out):
    for f in oead.Sarc(raw(data)).get_files():
        if f.name.endswith(".sbeventpack"):
            flows(bytes(f.data), out)
        elif f.name.endswith(".bfevfl"):
            flow = evfl.EventFlow()
            flow.read(raw(bytes(f.data)))
            chart = flow.flowchart
            if chart and chart.name not in out:
                out[chart.name] = [(e.data.actor_action.v.v, dict(e.data.params.data) if e.data.params else {})
                                   for e in chart.events if isinstance(e.data, E.ActionEvent) and e.data.actor_action]


def main():
    rom, tsv = Path(sys.argv[1]), Path(sys.argv[2])
    out = {}
    for p in sorted(glob.glob(str(rom / "Event/*.sbeventpack")) + glob.glob(str(rom / "Pack/*.pack"))):
        flows(Path(p).read_bytes(), out)
    cat = {}
    for line in tsv.read_text(encoding="utf8").splitlines():
        c = line.split("\t")
        if len(c) > 10 and c[0] == "bool_data":
            cat[c[1]] = c[9] == "True" and c[10] == "0"
    text = "".join((REPO / "runtime/coop" / f).read_text(encoding="utf8") for f in ("world.inc", "seamless_steps.inc"))
    known = {f"{q}_{s}" for q, steps in re.findall(r'"([A-Za-z0-9_]+):([A-Za-z0-9_,]+)"', text) for s in steps.split(",")}
    known |= set(re.findall(r'"([A-Za-z]\w+)"', text))
    on, off = collections.defaultdict(bool), set()
    for events in out.values():
        gives = any(a in GIVES for a, _ in events)
        for a, p in events:
            if a == "Demo_FlagON":
                on[p.get("FlagName")] |= gives
            elif a in ("Demo_FlagOFF", "Demo_SetInstEventFlag"):
                off.add(p.get("FlagName"))
    names = {f for f, gives in on.items() if gives and cat.get(f) and f not in off}
    names = sorted(f for f in (names | {m for m in MORE if cat.get(m)}) - known if not NOT.search(f))
    lines, row = [], "   "
    for n in names:
        if len(row) + len(n) + 5 > 120:
            lines.append(row)
            row = "   "
        row += f' "{n}",'
    lines.append(row)
    (REPO / "runtime/coop/seamless_paid.inc").write_text(
        "// Made by tools/seamless/gen_paid.py (what it lists and why: there). Used by seamless_deathbag.inc.\n"
        "static const char *const paid_flags[] = {\n" + "\n".join(lines) + "\n};\n", encoding="utf8", newline="\n")
    print(len(out), "flows,", len(names), "flags")


main()
