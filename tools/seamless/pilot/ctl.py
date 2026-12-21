"""ctl.py PORT cmd [args...] ; ctl.py PORT --seq "cmd1 / wait 2 / cmd2"  (dev driver, documented in evidence)"""
import socket, sys, time, shlex

def send(port, line, timeout=10):
    s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    s.sendall((line + "\n").encode())
    data = b""
    s.settimeout(timeout)
    try:
        while not data.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            data += chunk
    except socket.timeout:
        pass
    s.close()
    return data.decode(errors="replace").strip()

if __name__ == "__main__":
    port = int(sys.argv[1])
    if sys.argv[2] == "--seq":
        for step in sys.argv[3].split(" / "):
            step = step.strip()
            if step.startswith("wait "):
                time.sleep(float(step[5:])); continue
            print(step, "=>", send(port, step)[:400])
    else:
        print(send(port, " ".join(sys.argv[2:])))
