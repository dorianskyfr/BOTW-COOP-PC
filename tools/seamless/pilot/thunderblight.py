"""thunderblight.py PORT RUN_DIR SECONDS [HEAL_BELOW]: Thunderblight pilot (assisted, documented). Keeps the
shield up and turned to the boss, strikes when its attack has rebounded on a shield, eats the food under the pouch's cursor
(left there beforehand) when fewer than HEAL_BELOW hearts show on the screen. Pad only: never writes life or flags."""
import json, math, os, re, sys, time
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send
port, run, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
low = float(sys.argv[4]) if len(sys.argv) > 4 else 7
LOG = os.path.join(run, "savagewind.log")
ENE = re.compile(r"\[coop\] enemy Enemy_SiteBoss_Sword(?:_Castle)?\s+hash\s+\d+\s+life (-?\d+)/(\d+).*?\bAS (\S+)")
POS = re.compile(r"actor \w+ at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)")
def me(): return json.loads(send(port, "pos"))["data"]
def quick():
    size = os.path.getsize(LOG); send(port, "coop enemies"); time.sleep(0.035)
    for _ in range(8):
        with open(LOG, encoding="utf-8", errors="ignore") as f: f.seek(size); ls = f.read().splitlines()
        for i, l in enumerate(ls[:-1]):
            m, p = ENE.search(l), POS.search(ls[i + 1])
            if m and p and "not loaded" not in l:
                global follows; follows = ", following" in l
                return int(m[1]), m[3], tuple(map(float, p.groups()))
        time.sleep(0.02)
    return None
def hearts():
    f = os.path.join(run, "build", "hud.png"); send(port, "shot build/hud.png"); time.sleep(0.2)
    try: a = np.asarray(Image.open(f).convert("RGB")).astype(int)
    except Exception: return None
    n = sum(bool(((c := a[34:46, 58 + 20 * i:74 + 20 * i])[..., 0] > 200).mean() > .35 and (c[..., 1] < 110).mean() > .4) for i in range(13))
    return n
def aim(p, lift):
    d = me(); dx, dz = p[0] - d["x"], p[2] - d["z"]
    send(port, "look %.1f %.1f" % (math.degrees(math.atan2(dx, dz)), math.degrees(math.atan2(p[1] + lift - d["y"] - 1.6, math.hypot(dx, dz)))))
    return math.hypot(dx, dz)
def eat(n):
    send(port, "release all"); send(port, "press plus 6"); time.sleep(1.3)
    for _ in range(n): send(port, "press a 4"); time.sleep(.6); send(port, "press a 4"); time.sleep(.9)
    for _ in range(3): send(port, "press b 4"); time.sleep(.5)   # (a question left open first, then the pouch)
OPEN = ("Rebound", "Stagger", "Damage", "SmallDamage", "BigDamage", "Down", "Faint", "Piyo", "Shock", "Miss")
HOLD = os.environ.get("BLIGHT_HOLD", "auto")   # 1: never strikes; auto: only while its copy follows the friend's (the owner's blows raise its shield)
follows = False
CASTLE = bool(os.environ.get("BLIGHT_CASTLE"))   # (the Sanctum instead of Naboris: another arena)
CX, CZ = (-254.0, -1060.0) if CASTLE else (0.0, -2.0)
PARRY = bool(os.environ.get("BLIGHT_PARRY"))   # (A as the attack starts: a perfect guard stuns it)
DODGE = bool(os.environ.get("BLIGHT_DODGE"))   # (jump back instead of blocking: a missed attack leaves it open for 2 s)
def main():
    t0, blows, hits, seen, life0, looked, held, hop = time.time(), 0, 0, None, None, 0, False, 0
    while time.time() - t0 < secs:
        q = quick()
        if not q: time.sleep(.5); continue
        life, act, p = q
        if act != seen: print("%.1f %d %s at %.0f %.0f %.0f" % ((time.time() - t0, life, act) + p), flush=True); seen = act
        if life0 is not None and life < life0: hits += 1; print("%.1f LIFE %d -> %d (%s)" % (time.time() - t0, life0, life, act), flush=True)
        life0 = life
        if life <= 0: print("BOSS LIFE 0 at %.0f s" % (time.time() - t0), flush=True); break
        if time.time() - looked > 4:
            h = hearts(); looked = time.time()
            if h and h < low and not act.startswith(OPEN):
                n = min(4, (13 - h + 2) // 3); print("%.1f hearts %d: eats %d" % (time.time() - t0, h, n), flush=True); eat(n); held = False; continue
        if (HOLD == '1' or HOLD == 'auto' and not follows) and act.startswith(('Rebound', 'Guard')): time.sleep(.05); continue   # (a friend strikes; our blows would raise its shield)
        if PARRY and held and act.startswith(("Attack", "WhirlSlash", "ShieldBash")) and time.time() - hop > .8:
            m = me(); d = math.hypot(p[0] - m["x"], p[2] - m["z"])
            if d < 6:
                send(port, "press a 3"); hop = time.time(); print("%.1f parry, %s %.1f m away" % (hop - t0, act, d), flush=True); continue
        if DODGE and act.startswith(("Attack", "WhirlSlash", "ShieldBash")):
            m = me(); d = math.hypot(p[0] - m["x"], p[2] - m["z"])
            if d < 9 and time.time() - hop > 1.2:
                if not held: send(port, "hold zl"); held = True
                send(port, "stick l 0 -1 12"); time.sleep(.03); send(port, "press x 4"); hop = time.time()
                print("%.1f hop, %s %.1f m away" % (hop - t0, act, d), flush=True)
            continue
        if act.startswith(OPEN):   # (the window is 0.7 s: strike first, locked on by ZL, look afterwards)
            for k in range(5 if act.startswith("Rebound") else 9):
                m = me(); d = math.hypot(p[0] - m["x"], p[2] - m["z"])
                if k == 0: print("%.1f open %s, %.1f m away%s" % (time.time() - t0, act, d, "" if follows else ", ours"), flush=True)
                if d > 3.2: send(port, "stick l 0 1 %d" % min(14, int((d - 2) * 7))); time.sleep(min(.22, (d - 2) * .11))
                else: send(port, "stick l 0 1 4")
                send(port, "press y 3"); blows += 1; time.sleep(.12)
                n = quick()
                if n: p = n[2]
                if n and not n[1].startswith(OPEN): break
            continue
        m = me()
        if (math.hypot(m["x"] - CX, m["z"] - CZ) > 15 if CASTLE else m["z"] < -11 or m["z"] > 10):   # (out of its arena, the boss goes home and waits)
            send(port, "release all"); held = False
            send(port, "look %.1f 0" % math.degrees(math.atan2(CX - m["x"], CZ - m["z"]))); time.sleep(.3); send(port, "stick l 0 1 60"); time.sleep(1.1); continue
        d = aim(p, 1.0)
        if not held: send(port, "hold zl"); held = True   # (the shield up, always turned to it)
        if d > 9 and act.startswith("Wait"): send(port, "stick l 0 1 12"); time.sleep(.1)
    send(port, "release all")
    print("end blows %d hits %d life %s" % (blows, hits, (quick() or [None])[0]), flush=True)
if __name__ == "__main__": main()
