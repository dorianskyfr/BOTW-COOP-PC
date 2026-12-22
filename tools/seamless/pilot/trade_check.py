"""trade_check.py RUN_DIR: gifts between the two local players (gap G6), through the mod's own `coop trade` commands.
Both games must be in the world, with SAVAGEWIND_COOP_SEAMLESS_TRADE=1 and one save made. Test tools used: `give` (items
to hand over). Prints PASS / FAIL per scenario; every count is read back from the game's pouch."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send
run, base = sys.argv[1], int(os.environ.get("CONTROL_BASE", "47780"))
bad = 0

def rows(i, name=""):
    path = os.path.join(run, "p%d" % i, "savagewind.log")
    at = os.path.getsize(path)
    send(base + i, "coop trade")
    text, end = "", time.time() + 4
    while "G6 items:" not in text and time.time() < end:
        time.sleep(0.1)
        with open(path, "rb") as f:
            f.seek(at); text = f.read().decode("utf8", "replace")
    out = []
    for m in re.finditer(r"item (\d+)\. (\w+) x(\d+) value (-?\d+) bonus ([0-9a-f]+)/(\d+)", text):
        if name not in m[2]: continue
        out.append(dict(n=int(m[1]), item=m[2], count=int(m[3]), value=int(m[4]), mod=m[5], modval=int(m[6])))
    return out
def total(i, name): return sum(r["count"] for r in rows(i, name) if r["item"] == name)
def key(r): return (r["item"], r["value"], r["mod"], r["modval"])
def wait(f, t=15):
    end = time.time() + t
    while time.time() < end:
        if f(): return True
        time.sleep(0.5)
    return False
def check(name, ok, more=""):
    global bad
    bad += not ok
    print(("PASS " if ok else "FAIL ") + name + ("  " + more if more else ""), flush=True)
def give(i, to, r, count=1): return send(base + i, "coop trade give %d %d %d" % (to, r["n"], count))

if __name__ == "__main__":
    for i in (0, 1):
        print("J%d" % (i + 1), [(r["item"], r["count"], r["value"], r["mod"], r["modval"]) for r in rows(i)][:40])
    # stack: 3 of N
    for name, n in (("Item_Fruit_A", 3), ("NormalArrow", 7)):
        send(base, "give %s 10" % name); time.sleep(1.5)
        if not rows(0, name): check("%s listed" % name, False); continue
        a, b = total(0, name), total(1, name)
        give(0, 1, rows(0, name)[0], n)
        ok = wait(lambda: total(0, name) == a - n and total(1, name) == b + n)
        check("%d %s" % (n, name), ok, "J1 %d -> %d, J2 %d -> %d" % (a, total(0, name), b, total(1, name)))
    # one weapon, bow and shield, each way, with durability and bonus
    for i in (0, 1):
        for pre in ("Weapon_Sword", "Weapon_Bow", "Weapon_Shield"):
            mine = sorted(rows(i, pre), key=lambda r: r["mod"] == "0")   # one with a bonus first
            if not mine: print("SKIP J%d has no spare %s" % (i + 1, pre)); continue
            r = mine[0]; k = key(r)
            a, b = [key(x) for x in rows(i, pre)].count(k), [key(x) for x in rows(1 - i, pre)].count(k)
            give(i, 1 - i, r)
            f = lambda: [key(x) for x in rows(i, pre)].count(k) == a - 1 and [key(x) for x in rows(1 - i, pre)].count(k) == b + 1
            check("J%d -> J%d %s value %d bonus %s/%d" % (i + 1, 2 - i, r["item"], r["value"], r["mod"], r["modval"]), wait(f))
    # both give at the same moment
    for i in (0, 1): send(base + i, "give Item_Fruit_B 5")
    time.sleep(1.5)
    a, b = total(0, "Item_Fruit_B"), total(1, "Item_Fruit_B")
    give(0, 1, rows(0, "Item_Fruit_B")[0], 2); give(1, 0, rows(1, "Item_Fruit_B")[0], 4)
    check("two gifts at once", wait(lambda: total(0, "Item_Fruit_B") == a + 2 and total(1, "Item_Fruit_B") == b - 2),
          "J1 %d -> %d, J2 %d -> %d" % (a, total(0, "Item_Fruit_B"), b, total(1, "Item_Fruit_B")))
    print("result: %s" % ("all passed" if not bad else "%d failed" % bad))
