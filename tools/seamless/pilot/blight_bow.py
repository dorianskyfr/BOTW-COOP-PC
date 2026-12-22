"""ruta2.py PORT LOG SECONDS [lift] [plat x y z]
Phase-2 Waterblight pilot (assisted, documented): stays on a platform, aims at the boss's live
actor position, fires only when the boss is not mid-attack, verifies each arrow left the pouch,
recovers (B, wait) when the draw does not happen. Never writes life, flags or rewards."""
import json, math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send

port, log, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
lift = float(sys.argv[4]) if len(sys.argv) > 4 else 8.0
plat = tuple(map(float, sys.argv[5:8])) if len(sys.argv) > 7 else (13.35, 6.08, -28.35)
BOSS = os.environ.get("BLIGHT_BOSS", "Enemy_SiteBoss_Spear")
ENE = re.compile(r"\[coop\] enemy " + BOSS + r"\s+hash\s+\d+\s+life (-?\d+)/(\d+).*?\bAS (\S+)")
POS = re.compile(r"actor \w+ at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)")
ARROW = os.environ.get("BLIGHT_ARROW", "BombArrow_A")
POUCH = re.compile(r"\[coop\] pouch " + ARROW + r" (\d+)")
BUSY = ("Throw_Ice_Bullet", "Chemical_Attack", "Demo", "Damage", "Dead", "Die", "Warp_Disappear")

def tail(n=400):
    with open(log, encoding="utf-8", errors="ignore") as f:
        f.seek(0, 2); size = f.tell(); f.seek(max(0, size - 200000))
        return f.read().splitlines()[-n:]

def boss():
    send(port, "coop enemies"); time.sleep(0.35)
    lines = tail()
    for i in range(len(lines) - 1, -1, -1):
        m = ENE.search(lines[i])
        if m and "not loaded" in lines[i]:
            return None, None, None, None  # (unloaded actor: life 0 is not a kill)
        if m and i + 1 < len(lines):
            p = POS.search(lines[i + 1])
            return int(m[1]), int(m[2]), m[3], (tuple(map(float, p.groups())) if p else None)
    return None, None, None, None

def arrows():
    send(port, "coop pouch " + ARROW); time.sleep(0.3)
    for l in reversed(tail(60)):
        m = POUCH.search(l)
        if m: return int(m[1])
    return None

def me():
    return json.loads(send(port, "pos"))["data"]

def on_plat():
    d = me()
    if d["y"] < plat[1] - 1 or math.hypot(d["x"] - plat[0], d["z"] - plat[2]) > 4:
        send(port, "release all"); send(port, "teleport forget")
        send(port, "tp %.2f %.2f %.2f" % (plat[0], plat[1] + 0.3, plat[2])); time.sleep(1.5)
        print("ASSIST tp back to platform", flush=True); d = me()
    return d

t0, shots, hits, misfire = time.time(), 0, 0, 0
life0 = None
while time.time() - t0 < secs:
    life, mx, act, bp = boss()
    if life is None or bp is None:
        time.sleep(1); continue
    if life0 is None: life0 = life
    if life <= 0:
        print("BOSS LIFE 0 at %.0fs, shots %d" % (time.time() - t0, shots), flush=True); break
    if any(b in act for b in BUSY):
        time.sleep(0.4); continue
    d = on_plat()
    dx, dz = bp[0] - d["x"], bp[2] - d["z"]
    dy = bp[1] + lift - (d["y"] + 1.6)
    yaw = math.degrees(math.atan2(dx, dz)); pitch = math.degrees(math.atan2(dy, math.hypot(dx, dz)))
    a0 = arrows()
    send(port, "look %.1f %.1f" % (yaw, pitch)); time.sleep(0.3)
    send(port, "hold zr"); time.sleep(0.6)
    send(port, "look %.1f %.1f" % (yaw, pitch)); time.sleep(0.6)
    send(port, "release zr"); time.sleep(1.2)
    a1 = arrows(); life2, _, act2, _ = boss()
    shots += 1
    fired = a0 is not None and a1 is not None and a1 < a0
    hit = life2 is not None and life2 < life
    hits += hit
    print("shot %d t=%.0fs AS=%s yaw=%.0f pitch=%.0f arrows %s->%s life %s->%s %s" % (
        shots, time.time() - t0, act, yaw, pitch, a0, a1, life, life2,
        "HIT" if hit else ("fired" if fired else "NO-DRAW")), flush=True)
    if not fired:
        misfire += 1
        send(port, "release all"); send(port, "press b 4"); time.sleep(1.5)
        if misfire >= 3:
            # Bow broken (no bow equipped: ZR does nothing, the quick menu needs a drawn bow). The pouch menu
            # reopens on its last tab and slot: once the Bows tab was left open there, "A, A" equips the bow under
            # the cursor ("Equiper" is the first choice); every other try moves the cursor left first, in case the
            # broken bow's slot is now empty. Set the Bows tab once by hand (see the evidence notes).
            # The right stick changes the pouch's tab (clamped): 6 times left = Weapons, once right = Bows.
            left = misfire % 2 == 0
            print("ASSIST %d draws failed: pouch menu, Bows tab, %sA, A" % (misfire, "left, " if left else ""), flush=True)
            send(port, "release all"); send(port, "press plus 6"); time.sleep(1.8)
            for _ in range(6): send(port, "stick r -1 0 6"); time.sleep(0.5)
            send(port, "stick r 1 0 6"); time.sleep(0.6)
            if left: send(port, "press left 4"); time.sleep(0.5)
            send(port, "press a 4"); time.sleep(0.8)
            send(port, "press a 4"); time.sleep(0.8)
            send(port, "press plus 6"); time.sleep(1.5)
    else:
        misfire = 0
print("end: shots %d hits %d life %s->%s" % (shots, hits, life0, boss()[0]), flush=True)



