"""BOTW Seamless Coop: collective step generator (read-only on saves).

A collective step is one quest action that writes several flags at once in the acting player's game
(runtime/coop/seamless_steps.inc). This tool measures it the way BOTW-COOP-mod did on Switch: by comparing a save made
just before the action with one made just after it, then prints the step row for seamless_steps.inc.

  python -I tools/seamless/gen_steps.py diff BEFORE.sav AFTER.sav [--catalog flags.tsv] [--all]
      the bool flags that changed, each tagged:
        quest  : already shared live by upstream at any distance (FARQUEST lists in runtime/coop/world.inc)
        own    : stays each player's own (time, weather, places seen, map objects with a HashId, entrances...)
        step   : candidate for the step (the rest)
  python -I tools/seamless/gen_steps.py step BEFORE.sav AFTER.sav --label "Ruta: ..." --trigger FLAG
                                         [--after N] [--handed ITEM] [--catalog flags.tsv]
      the C row: the trigger, the "step" + "quest" flags set and cleared (quest flags are kept in the step so it is
      applied whole even before upstream's own copy arrives)

The catalog (flag names) is made from the user's own RomFS by BOTW-COOP-mod tools/gamedata_names.py; it is never
committed (derived from the game). Saves are never modified. Nothing here comes from exlaunch / GPL code.
"""
import argparse
import os
import re
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DEFAULT_CATALOG = Path(os.environ.get("SEAMLESS_FLAG_CATALOG", REPO.parent.parent / "Co ops zelda" / "build" / "gamedata" / "flags.tsv"))

# Flags that stay each player's own (never part of a collective step).
OWN = [
    r"^WM_", r"^Location_", r"^Enter_", r"^IsVisited", r"^PlayerSavePos", r"^Horse", r"_Horse", r"^IsGet_", r"^GuideS_", r"^GameClear$", r"^IsGanonLiving$", r"^IsPlayed_Demo14[578]_",
    r"^MapTower_\d+$", r"_\d{6,}$", r"^Defeated_", r"^SaveProhibition", r"^IsDemoPlayed_Dummy", r"^Open_Dungeon",
    r"^Clear_Dungeon", r"^CompleteTreasure_", r"^IsPlayed_Demo1[34]\d_0_Pre", r"^FirstTouchdown", r"^BloodyMoon",
    r"Playing$", r"_AreaInAppear$", r"^KorokNuts", r"^IsGet_PlayerStole", r"^Npc_.*_Talk$", r"_talk$",
]


def read_pairs(path):
    data = Path(path).read_bytes()
    if len(data) < 0x20:
        raise SystemExit(f"{path}: not a game_data.sav")
    out = {}
    for off in range(0x0C, len(data) - 7, 8):
        h, v = struct.unpack_from("<II", data, off)
        out.setdefault(h, v)
    return out


def bool_names(catalog):
    names = []
    for line in Path(catalog).read_text(encoding="utf-8", errors="replace").splitlines()[1:]:
        cols = line.split("\t")
        if len(cols) > 1 and cols[0].startswith("bool"):
            names.append(cols[1])
    return names


def quest_flags():
    """Upstream's FARQUEST flags (world.inc quest_steps 'Quest:Step,Step' and quest_deps)."""
    src = (REPO / "runtime" / "coop" / "world.inc").read_text(encoding="utf-8", errors="replace")
    out = set()
    m = re.search(r"quest_deps\[\]\s*=\s*\{(.*?)\};", src, re.S)
    if m:
        out.update(re.findall(r'"([A-Za-z0-9_]+)"', m.group(1)))
    m = re.search(r"quest_steps\[\]\s*=\s*\{(.*?)\};", src, re.S)
    if m:
        for q in re.findall(r'"([^"]+)"', m.group(1)):
            name, _, steps = q.partition(":")
            out.add(name)
            for s in steps.split(","):
                out.add(f"{name}_{s}")
    return out


def classify(name, quests):
    if name in quests:
        return "quest"
    if any(re.search(p, name) for p in OWN):
        return "own"
    return "step"


def changes(a, b, names):
    pa, pb = read_pairs(a), read_pairs(b)
    for n in names:
        h = zlib.crc32(n.encode()) & 0xFFFFFFFF
        va, vb = pa.get(h), pb.get(h)
        if va is not None and vb is not None and va != vb and va in (0, 1) and vb in (0, 1):
            yield n, va, vb


def c_list(flags, indent):
    if not flags:
        return "SJ_NONE"
    parts, line, lines = [f'"{f}"' for f in flags], "", []
    for p in parts:
        if line and len(line) + len(p) + 2 > 100:
            lines.append(line + ",")
            line = p
        else:
            line = f"{line}, {p}" if line else p
    lines.append(line)
    return "SJL(" + ("\n" + " " * (indent + 4)).join(lines) + ")"


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument("mode", choices=["diff", "step"])
    cli.add_argument("before")
    cli.add_argument("after")
    cli.add_argument("--catalog", default=str(DEFAULT_CATALOG))
    cli.add_argument("--all", action="store_true", help="diff: also the 'own' flags")
    cli.add_argument("--label")
    cli.add_argument("--trigger")
    cli.add_argument("--after", type=int, default=-1, dest="after_step")
    cli.add_argument("--handed")
    cli.add_argument("--index", default="N")
    args = cli.parse_args(argv)
    if not Path(args.catalog).is_file():
        raise SystemExit(f"no flag catalog at {args.catalog} (BOTW-COOP-mod tools/gamedata_names.py makes it)")
    names, quests = bool_names(args.catalog), quest_flags()
    rows = [(n, va, vb, classify(n, quests)) for n, va, vb in changes(args.before, args.after, names)]
    if args.mode == "diff":
        for n, va, vb, k in sorted(rows, key=lambda r: (r[3], r[0])):
            if k != "own" or args.all:
                print(f"{k}\t{va}->{vb}\t{n}")
        print(f"# {len(rows)} bool flags changed: "
              + ", ".join(f"{k} {sum(1 for r in rows if r[3] == k)}" for k in ("step", "quest", "own")), file=sys.stderr)
        return 0
    if not args.label or not args.trigger:
        raise SystemExit("step: --label and --trigger are needed")
    if not re.fullmatch(r"[A-Za-z0-9 :.,'()_-]+", args.label):
        cli.error("unsafe C label")
    if args.index != "N" and not re.fullmatch("[0-9]+", args.index):
        cli.error("invalid index")
    if args.after_step < -1 or (args.index != "N" and args.after_step >= int(args.index)):
        cli.error("the prerequisite must precede the new step")
    if args.handed and not re.fullmatch("[A-Za-z0-9_]+", args.handed):
        cli.error("invalid handed item")
    trig = [r for r in rows if r[0] == args.trigger]
    if len(trig) != 1 or trig[0][1:3] != (0, 1) or trig[0][3] == "own":
        cli.error("expected a single rising collective trigger")
    if not all(re.fullmatch("[A-Za-z0-9_]+", r[0]) for r in rows):
        cli.error("invalid flag name")
    if not args.handed and all(r[3] != "step" for r in rows):
        cli.error("already covered by FARQUEST")
    keep = [r for r in rows if r[3] != "own" and r[0] != args.trigger]
    sets = sorted(n for n, va, vb, _ in keep if vb == 1)
    clears = sorted(n for n, va, vb, _ in keep if vb == 0)
    handed = f'"{args.handed}"' if args.handed else "NULL"
    print(f'    /* {args.index} */ {{"{args.label}", "{args.trigger}",')
    print(f"             {c_list(sets, 13)},")
    print(f"             {c_list(clears, 13)}, {args.after_step}, {handed}}},")
    return 0


if __name__ == "__main__":
    sys.exit(main())
