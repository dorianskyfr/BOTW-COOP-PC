"""Read-only verification of the bytes pinned by one G6 marker on a profile copy.

Usage: python -I tools/seamless/check_trade_marker.py PROFILE
PROFILE is an instance data root (containing save/save_0). The report omits
identifiers and paths. A valid digest alone never authorizes a pouch change.
"""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import sys


def verify(profile, marker):
    match = re.fullmatch(r"(g6-[a-f0-9]{32}-[a-f0-9]{32}\.log)\.([0-7])\.mark", marker.name)
    if not match:
        raise ValueError("invalid marker name")
    log, slot = match.groups()
    with marker.open("rb") as f:
        line = f.readline(24)
        digests = f.read(65)
    if not re.fullmatch(rb"[1-9][0-9]{0,18}\n", line) or len(digests) != 64:
        raise ValueError("invalid marker format")
    offset = int(line)
    journal = marker.with_name(log)
    save = profile / "save" / "save_0" / slot / "game_data.sav"
    if save.stat().st_size != 1027248 or offset > journal.stat().st_size:
        raise ValueError("invalid save size or truncated ledger")
    if sha256(save.read_bytes()).digest() != digests[:32]:
        raise ValueError("save mismatch")
    digest = sha256()
    remaining = offset
    with journal.open("rb") as f:
        while remaining:
            chunk = f.read(min(remaining, 65536))
            if not chunk:
                raise ValueError("short ledger read")
            digest.update(chunk)
            remaining -= len(chunk)
    if digest.digest() != digests[32:]:
        raise ValueError("ledger mismatch")
    return slot, offset


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", type=Path)
    profile = parser.parse_args().profile
    found = failed = 0
    for marker in profile.rglob("g6-*.mark"):
        found += 1
        try:
            slot, offset = verify(profile, marker)
            print(f"slot {slot}: save and ledger prefix ({offset} bytes) match")
        except (ValueError, OSError) as exc:
            failed += 1
            print(str(exc) if isinstance(exc, ValueError) else "file access failed", file=sys.stderr)
    if not found:
        print("no G6 marker found", file=sys.stderr)
    return int(not found or failed != 0)


if __name__ == "__main__":
    sys.exit(main())
