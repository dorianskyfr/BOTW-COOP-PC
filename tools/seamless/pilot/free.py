"""free.py PORT LOG [SECONDS]: closes the tutorial hints (Demo049_0) of one instance, and only those: it reads the
running event from the log ("[coop] event now") and presses A while a hint is up. It never presses when Link is free, so
it never starts a talk with an NPC by mistake. Stops when no event has run for 6 s. Prints the last event."""
import os, re, subprocess, sys, time

port, log = sys.argv[1], sys.argv[2]
limit = time.time() + float(sys.argv[3] if len(sys.argv) > 3 else 60)
ctl = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ctl.py")


def current():
    last = ""
    with open(log, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.search(r"\[coop\] event now: \w+ (.*)", line)
            if m:
                last = m.group(1).strip().strip("/").strip()
    return last


idle = None
while time.time() < limit:
    ev = current()
    if ev.startswith("Demo049_0"):
        subprocess.run([sys.executable, ctl, port, "--seq", "press a"], stdout=subprocess.DEVNULL)
        idle = None
    elif ev:
        idle = None
    else:
        idle = idle or time.time()
        if time.time() - idle > 6:
            break
    time.sleep(1.2)
print("free" if idle else "still in: " + current())
