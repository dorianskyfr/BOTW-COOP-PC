"""Verify the split Riju scenario on four save copies. Never changes game data.

The giver already has the recovery flag and the speaker does not. Neither
has handed in the helm. Inventory counts still require live pouch probes.
"""
import argparse
from pathlib import Path
import struct
import zlib

FLAGS = ("Electric_Relic_GetBack", "Electric_Relic_Deliver", "IsPlayed_Demo347_6",
         "Electlic_Relic_raimeinokabuto", "Demo347_2RougeGenFlg", "RemainsElectric_2nd",
         "IsPlayed_Demo153_0", "RemainsElectric_1st")


def read_state(path):
    data = path.read_bytes()
    if len(data) != 1027248:
        raise ValueError("unexpected save size")
    wanted = {zlib.crc32(name.encode()): name for name in FLAGS}
    values = {}
    for off in range(12, len(data) - 7, 8):
        key, value = struct.unpack_from("<II", data, off)
        if key in wanted:
            if key in values or value not in (0, 1):
                raise ValueError(f"ambiguous flag {wanted[key]}")
            values[key] = value
    if len(values) != len(wanted):
        raise ValueError("missing quest flags")
    return tuple(values[k] for k in wanted)


def check(before_a, before_b, after_a, after_b):
    if before_a[:2] != (1, 0) or before_b[:2] != (0, 0):
        raise ValueError("expected only the giver to have recovered the helm")
    for player, state in enumerate((after_a, after_b), 1):
        for name, actual, expected in zip(FLAGS, state, (1, 1, 1, 1, 1, 1, 1, 0), strict=True):
            if actual != expected:
                raise ValueError(f"player {player}: {name} is {actual}, expected {expected}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ("giver_before", "speaker_before", "giver_after", "speaker_after"):
        cli.add_argument(key, type=Path)
    args = cli.parse_args()
    try:
        check(*(read_state(p) for p in vars(args).values()))
    except ValueError as exc:
        cli.error(str(exc))
    print("Riju: distinct starting states and all eight final flags verified for both saves")
