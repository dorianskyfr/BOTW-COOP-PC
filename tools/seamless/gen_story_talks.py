"""BOTW Seamless Coop: which conversations advance the main story, and when.

Reads the user's own extracted game (romfs) and writes runtime/coop/seamless_talk_table.inc: names only (event flow,
entry, flag names), no text, no game code. Needs `pip install oead evfl`.

    python tools/seamless/gen_story_talks.py <romfs> runtime/coop/seamless_talk_table.inc

Method. The story flags are those of the main quests (QuestProduct, Type Main): every step's NextFlag, and the flags a
step depends on. From each entry a player starts by talking to someone, the flow is followed through its sub flows and
the cutscenes it calls. For each story flag it can set, the table keeps what every path to it has in common: the flags
that must be on or off, as the flow itself tests them. The conversation matters now if one of these flags is still off
and its conditions hold.
"""
import collections
import glob
import io
import re
import sys

import evfl
import oead
from evfl import event as E

DEPTH = 9
CONDS = 6

# Milestones the main quests do not name: the old man's meetings (each sets a flag of its own), and two first meetings
# whose step is set by the map after the conversation.
MILESTONES = {"King_Vagrant_FirstTalk"} | {
    f"Npc_King_{x}_Talk" for x in ("Vagrant001", "Vagrant003", "Vagrant004", "Vagrant005", "Vagrant006", "Parasail002",
                                   "Parasail004")}
EXTRA = [
    ("Npc_Kakariko001", "Talk", "Find_Impa_Finish", []),
    ("TwnObj_Village_Korok_DekuTree_A_01", "Talk", "Get_MasterSword_Activated", []),
    # Starts by itself when a player walks in (the Zora king's audience); the game asks again as long as they stay.
    ("Water_Relic", "Demo177_1_Start", "Water_Relic_Activated", []),
    # The old man comes down and speaks first: under the tower, after the first shrine, after the four; then the temple.
    ("Npc_King_Parasail002", "Appear", "Npc_King_Parasail002_Appear", []),
    ("Npc_King_Parasail004", "Appear", "Npc_King_Parasail004_Appear", []),
    ("Npc_King_Parasail005", "Appear", "Npc_King_Parasail005_Appear", []),
    ("FindDungeon", "Npc_King001_Appear", "FindDungeon_Finish", []),
    # Started by the map where a player walks in (EventTag), 2026-12-25: the king on the temple tower, Sidon at the bridge,
    # Riju's audience, the Zora king's thanks.
    ("FindDungeon", "Demo154_0", "FindDungeon_Finish", []),
    ("Demo401_0", "Demo401_0", "GotoZoraVillage_Activated", []),
    ("Npc_oasis003", "Demo176_0", "Electric_Relic_Activated", []),
    ("Demo344_4", "Demo344_4", "Water_Relic_Finished", [("Water_Relic_Step5", 1)]),
    # The rest of them, from every EventTag of the maps: Sidon's welcome (three ways into the village), the Zora king's
    # audience, Impa's first words.
    ("GotoZoraVillage", "ZoraArrival", "GotoZoraVillage_Step1", []),
    ("GotoZoraVillage", "ZoraArrival2", "GotoZoraVillage_Step1", []),
    ("GotoZoraVillage", "ZoraArrival3", "GotoZoraVillage_Step1", []),
    ("Demo344_0", "Demo344_0", "Water_Relic_Activated", []),
    ("Demo380_0", "FirstDemo", "Npc_Kakariko001_Talk", []),
]


def raw(b):
    return bytes(oead.yaz0.decompress(b)) if b[:4] == b"Yaz0" else bytes(b)


def load(rom):
    flows, quests = {}, None

    def flow(data):
        f = evfl.EventFlow()
        f.read(data)
        if f.flowchart and f.flowchart.name not in flows:
            flows[f.flowchart.name] = {ep.name: ep.main_event.v for ep in f.flowchart.entry_points}

    def pack(data):
        nonlocal quests
        for x in oead.Sarc(raw(data)).get_files():
            if x.name.endswith(".bfevfl"):
                flow(raw(bytes(x.data)))
            elif x.name.endswith(".sbeventpack"):
                pack(bytes(x.data))
            elif "QuestProduct" in x.name:
                quests = oead.byml.from_binary(raw(bytes(x.data)))

    for p in sorted(glob.glob(rom + "/Event/*.sbeventpack")) + sorted(glob.glob(rom + "/Pack/*.pack")):
        with open(p, "rb") as f:
            pack(f.read())
    return flows, quests


def story_flags(quests):
    out, step, before = set(MILESTONES), {}, {}
    for q in quests:
        if q["Type"] != "Main":
            continue
        for s in q["Steps"]:
            out.add(str(s["NextFlag"]))
            step[f"{q['Name']}:{s['Name']}"] = str(s["NextFlag"])
            step[f"{q['Name']}:"] = str(s["NextFlag"])  # (no step named: the quest's end; see Walk.run)
        if len(q["Steps"]) > 1:  # (a quest ends after its last step but one, whatever the conversation says before)
            before[str(q["Steps"][-1]["NextFlag"])] = str(q["Steps"][-2]["NextFlag"])
        for d in q["StepDependencyFlags"]:
            if str(d["DependencyFlagType"]) == "bool":
                out.add(str(d["DependencyFlag"]))
    out.discard("")
    return out, step, before


def params(p):
    return p.data if p else {}


# Facts: (flag, value, "if") a test every path went through, on the state before the conversation; (flag, value, "now")
# what the conversation itself wrote.
def test(f, written, flag, v):
    now = [x[1] for x in f if x[0] == flag]
    if now:
        return f if now[0] == v else None
    return f if flag in written else f | {(flag, v, "if")}


def write(f, written, flag, v):
    written.add(flag)
    return frozenset(x for x in f if x[0] != flag or x[2] == "if") - {(flag, 1 - v, "now")} | {(flag, v, "now")}


class Walk:
    def __init__(self, flows, story, step):
        self.flows, self.story, self.step = flows, story, step
        self.hits = {}
        self.stack = []
        self.written = set()

    def hit(self, flag, facts):
        old = self.hits.get(flag)
        self.hits[flag] = facts if old is None else old & facts

    def run(self, flow, entry, facts):
        """Facts (flag, value) common to every way out; None when the entry is unknown or already running."""
        start = self.flows.get(flow, {}).get(entry)
        if start is None or (flow, entry) in self.stack or len(self.stack) >= DEPTH:
            return facts
        self.stack.append((flow, entry))
        at, node, out = {id(start): facts}, {id(start): start}, None
        todo = collections.deque([id(start)])
        while todo:
            k = todo.popleft()
            ev, f = node[k], at[k]
            d = ev.data
            nexts = []
            if isinstance(d, E.SwitchEvent):
                query = d.actor_query.v.v if d.actor_query else ""
                flag = str(params(d.params).get("FlagName", "")) if query == "CheckFlag" else ""
                for v in sorted(set(d.cases) | ({0, 1} if flag else set())):
                    f2 = test(f, self.written, flag, v) if flag else f
                    if f2 is not None:  # (a value with no case leaves the flow)
                        nexts.append((d.cases[v].v if v in d.cases else None, f2))
                if not flag:
                    nexts.append((None, f))
            elif isinstance(d, E.ForkEvent):
                nexts = [(x.v, f) for x in d.forks] + [(d.join.v, f)]
            elif isinstance(d, E.SubFlowEvent):
                f2 = self.run(d.res_flowchart_name or flow, d.entry_point_name, f)
                nexts = [(d.nxt.v, f2)]
            elif isinstance(d, E.ActionEvent):
                a = d.actor_action.v.v if d.actor_action else ""
                p = params(d.params)
                name = str(p.get("FlagName", ""))
                if a == "Demo_FlagON":
                    if name in self.story:
                        self.hit(name, f)
                    f = write(f, self.written, name, 1)
                elif a == "Demo_FlagOFF":
                    f = write(f, self.written, name, 0)
                elif a == "Demo_AdvanceQuest":
                    quest, to = str(p.get("QuestName")), str(p.get("StepName") or "")
                    if not to and flow == quest:  # (the step this conversation belongs to: Ready_Npc_..._Talk)
                        to = entry.split("_")[0]
                    name = self.step.get(f"{quest}:{to}") or self.step.get(f"{quest}:")
                    if name:
                        self.hit(name, f)
                elif a == "Demo_CallDemo":
                    f = self.run(str(p.get("DemoName")), str(p.get("EntryPointName")), f)
                nexts = [(d.nxt.v, f)]
            else:
                nexts = [(getattr(getattr(d, "nxt", None), "v", None), f)]
            for n, nf in nexts:
                nf = frozenset(nf)
                if n is None:
                    out = nf if out is None else out & nf
                    continue
                i = id(n)
                merged = nf if i not in at else at[i] & nf
                if i not in at or merged != at[i]:
                    at[i], node[i] = merged, n
                    todo.append(i)
        self.stack.pop()
        return facts if out is None else out


def talk_entry(flow, entry):
    if re.match(r"(Battle|Parashawl)(Playing|Escape|Succeeded|Finished)_", entry):  # (said in the middle of a fight)
        return False
    return re.search(r"(^|_)Talk(_|$|\d)", entry) is not None


def main():
    rom, out = sys.argv[1], sys.argv[2]
    flows, quests = load(rom)
    story, step, before = story_flags(quests)
    rows = []
    for flow in sorted(flows):
        for entry in sorted(flows[flow]):
            if not talk_entry(flow, entry) or len(flow) >= 48 or len(entry) >= 48:
                continue
            w = Walk(flows, story, step)
            w.run(flow, entry, frozenset())
            for flag, facts in sorted(w.hits.items()):
                need = {(n, v) for n, v, kind in facts if kind == "if" and n != flag}
                if flag in before:
                    need.add((before[flag], 1))
                need = sorted(need)
                if (flag, 1, "if") in facts:
                    continue
                # (the main quests' own flags say most about where the story is: kept first)
                need.sort(key=lambda x: (x[0] not in story, x[0]))
                rows.append((flow, entry, flag, need[:CONDS]))
    # (every other conversation of the table starts with the A button: its entry says Talk)
    ours = {x[:3] for x in EXTRA}
    rows = sorted([r for r in rows if r[:3] not in ours] + EXTRA)
    b = io.StringIO()
    b.write("// Generated by tools/seamless/gen_story_talks.py from the user's own game: names only. Do not edit.\n")
    b.write("// {event flow, entry, story flag it can set, conditions: +flag on, -flag off}\n")
    for flow, entry, flag, need in rows:
        c = " ".join(("+" if v else "-") + n for n, v in need)
        b.write(f'{{"{flow}", "{entry}", "{flag}", "{c}"}},\n')
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(b.getvalue())
    print(len(flows), "flows,", len(story), "story flags,", len(rows), "rows,", len({r[:2] for r in rows}), "conversations")


if __name__ == "__main__":
    main()
