"""mem.py: read-only look at the game's memory for the pilots (positions, faster than the log). Never writes."""
import ctypes as C, ctypes.wintypes as W, struct, subprocess
k = C.WinDLL("kernel32", use_last_error=True); k.OpenProcess.restype = W.HANDLE
k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
H = None
def attach(port):
    """The game that listens on this control port."""
    global H
    for l in subprocess.check_output("netstat -ano", text=True, errors="replace").splitlines():
        p = l.split()
        if len(p) > 4 and p[1].endswith(":%d" % port) and p[2].endswith(":0"):
            H = k.OpenProcess(0x410, False, int(p[4])); return
    raise SystemExit("no game on port %d" % port)
def rd(a, f):
    n = struct.calcsize(f); b = C.create_string_buffer(n)
    return struct.unpack(f, b.raw) if k.ReadProcessMemory(H, a, b, n, None) else None
def pos(actor):
    m = rd(actor + 0x398, "<12f")
    return (m[3], m[7], m[11]) if m else None
def held():
    """The actor Magnesis holds (0: none)."""
    m = rd(0x7001e15f18, "<Q")
    if not m or not m[0] or not (rd(m[0] + 0x331, "<B") or (0,))[0]: return 0
    c = rd(m[0] + 0x318, "<Q")
    return (rd(c[0] + 8, "<Q") or (0,))[0] if c and c[0] else 0
