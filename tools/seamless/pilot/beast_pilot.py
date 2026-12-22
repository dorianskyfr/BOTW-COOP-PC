"""beast_pilot.py PORT RUN_DIR SECONDS
Dark Beast Ganon pilot (assisted, documented). It goes round the Beast at 130 m, finds the glowing weak points in the
game's own picture (gold marks) and shoots at them with the Bow of Light. At 1 life it teleports above the head and shoots
the open eye. Every teleport is printed. Never writes life, flags or rewards. Needs Pillow and numpy."""
import math, os, re, sys, time
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
port, run, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
argv, sys.argv = sys.argv, ["x", str(port), os.path.join(run, "savagewind.log"), "0"]
os.environ["BLIGHT_BOSS"] = "Enemy_GanonBeast"
import blight_bow as b
sys.argv = argv
send = b.send
F = 772.0                                             # focal length in pixels, 1280 x 720, corrected by the loop
R = 130
SPOTS = [(0, R), (R*.7, R*.7), (R, 0), (R*.7, -R*.7), (0, -R), (-R*.7, -R*.7), (-R, 0), (-R*.7, R*.7)]
if "--mounted" in argv: send(port, "press x 4"); time.sleep(2)   # a teleport is refused on horseback

def state():
    send(port, "coop enemies"); time.sleep(0.15)
    L = b.tail(80)
    for i in range(len(L) - 2, -1, -1):
        m = b.ENE.search(L[i])
        if m and "not loaded" not in L[i]:
            q = b.POS.search(L[i + 1])
            on = re.findall(r"WeakPoint(\w+?)On", L[i])
            return int(m[1]), m[3], tuple(map(float, q.groups())) if q else None, on
    return None, "", None, []

def picture(n="v"):
    path = os.path.join(run, "build", "beast_%s.png" % n)
    send(port, "shot build/beast_%s.png" % n)
    for _ in range(20):
        try:
            return np.asarray(Image.open(path).convert("RGB")).astype(int)
        except (OSError, SyntaxError):
            time.sleep(0.03)
    return None

def marks(a):
    """Centres of the gold marks, best first: bright, yellow (blue well under red and green), not the pink fire."""
    r, g, bl = a[..., 0], a[..., 1], a[..., 2]
    m = (r > 235) & (g > 215) & (bl < 200) & (g - bl > 45) & (r - g < 45)
    m[:125, :] = False; m[500:, 1080:] = False; m[590:, :] = False; m[:200, :260] = False
    cell = 16
    h, w = m.shape[0] // cell, m.shape[1] // cell
    c = m[:h * cell, :w * cell].reshape(h, cell, w, cell).sum((1, 3))
    out = []
    for _ in range(4):
        y, x = np.unravel_index(c.argmax(), c.shape)
        if c[y, x] < 25: break
        y0, y1, x0, x1 = max(0, y - 2) * cell, (y + 3) * cell, max(0, x - 2) * cell, (x + 3) * cell
        ys, xs = np.nonzero(m[y0:y1, x0:x1])
        out.append((int(c[y, x]), x0 + xs.mean(), y0 + ys.mean()))
        c[max(0, y - 2):y + 3, max(0, x - 2):x + 3] = 0
    return out

def stand(p, spot):
    x, z = p[0] + spot[0], p[2] + spot[1]
    send(port, "release all"); send(port, "teleport forget"); send(port, "tp %.1f 150 %.1f" % (x, z)); time.sleep(2.2)
    d = b.me(); h = math.hypot(p[0] - d["x"], p[2] - d["z"])
    yaw = math.degrees(math.atan2(p[0] - d["x"], p[2] - d["z"])); pitch = math.degrees(math.atan2(p[1] + 28 - d["y"], h))
    print("ASSIST tp to spot %s, %.0f m" % (spot, h), flush=True)
    return yaw, min(pitch, 35)

def last_eye():
    """The eye on the forehead opens for a player in the air in front of it. The camera is set before the teleport: once
    time slows for the aim it no longer follows `look` in time."""
    time.sleep(11)                                    # (stamina back, feet on the ground)
    print("ASSIST tp in the air before the head", flush=True)
    send(port, "release all"); send(port, "teleport forget"); send(port, "look 2 8"); time.sleep(0.4)
    send(port, "tp -254 173 395"); time.sleep(0.2); send(port, "look 2 8"); time.sleep(0.1)
    send(port, "hold zr"); time.sleep(1.0); send(port, "release zr"); time.sleep(4)

def main():
    t0, shots, hits, spot = time.time(), 0, 0, 0
    while time.time() - t0 < secs:
        life, act, p, on = state()
        if life is None: time.sleep(0.5); continue
        if life <= 0: print("BEAST LIFE 0", flush=True); break
        if life == 1:
            last_eye(); time.sleep(4); continue
        if not act.startswith("Suffer"): time.sleep(0.7); continue      # (Zelda lights the points during these)
        yaw, pitch = stand(p, SPOTS[spot]); send(port, "look %.1f %.1f" % (yaw, pitch)); time.sleep(0.8)
        a = picture()
        # (not Link's own glowing bow, nor the grass and the title)
        g = [m for m in marks(a) if not (480 < m[1] < 800 and m[2] > 470) and 95 < m[2] < 560] if a is not None else []
        if not g: spot = (spot + 1) % len(SPOTS); continue
        # yaw 90 is +x and 0 is +z, so a mark on the right is at a smaller yaw
        y, q = yaw - math.degrees(math.atan((g[0][1] - 640) / F)), pitch - math.degrees(math.atan((g[0][2] - 360) / F))
        send(port, "look %.2f %.2f" % (y, q)); time.sleep(0.15); send(port, "hold zr"); time.sleep(1.4)
        send(port, "release zr"); shots += 1; time.sleep(1.6)
        l2 = state()[0]; hit = l2 is not None and l2 < life; hits += hit
        print("%.0f shot %d spot %d life %s -> %s %s" % (time.time() - t0, shots, spot, life, l2, "HIT" if hit else ""), flush=True)
        if not hit and shots % 3 == 0: spot = (spot + 1) % len(SPOTS)
    send(port, "release all"); print("end shots %d hits %d life %s" % (shots, hits, state()[0]), flush=True)

if __name__ == "__main__": main()
