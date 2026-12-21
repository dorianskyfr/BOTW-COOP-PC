"""Synthetic only. No game files or installed catalog needed."""
import contextlib
import io
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "seamless"))
import gen_steps as gen
import check_riju


class Generator(unittest.TestCase):
    def generate(self, changes, *options):
        with tempfile.TemporaryDirectory() as folder, patch.object(gen, "quest_flags", return_value={"Quest"}):
            a, b, catalog = (Path(folder) / x for x in ("a", "b", "flags"))
            catalog.write_text("type\tname\n" + "".join(f"bool\t{k}\n" for k in changes))
            for i, path in enumerate((a, b)):
                path.write_bytes(bytes(12) + b"".join(struct.pack("<II", zlib.crc32(k.encode()), v[i])
                                                      for k, v in changes.items()) + bytes(24))
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(io.StringIO()):
                gen.main(["step", str(a), str(b), "--catalog", str(catalog), "--label", "Test",
                          "--trigger", "Quest", *options])
            return buf.getvalue()

    def test_riju(self):
        giver = (1, 0, 0, 0, 0, 0, 0, 1)
        speaker = (0,) + giver[1:]
        final = (1, 1, 1, 1, 1, 1, 1, 0)
        check_riju.check(giver, speaker, final, final)
        with self.assertRaises(ValueError):
            check_riju.check(giver, giver, final, final)
        for i in range(len(final)):
            broken = list(final)
            broken[i] ^= 1
            with self.assertRaises(ValueError):
                check_riju.check(giver, speaker, broken, final)
            with self.assertRaises(ValueError):
                check_riju.check(giver, speaker, final, broken)

    def test_scope(self):
        row = self.generate({"Quest": (0, 1), "Other": (1, 0), "IsGet_BombArrow_A": (0, 1),
                             "GuideS_RelicControl": (0, 1), "GameClear": (0, 1)})
        self.assertIn('SJL("Other")', row)
        for excluded in ("IsGet_", "GuideS_", "GameClear"):
            self.assertNotIn(excluded, row)

    def test_reject(self):
        for changes in ({"Other": (0, 1)}, {"Quest": (0, 1)}, {"Quest": (1, 0), "Other": (0, 1)}):
            with self.assertRaises(SystemExit):
                self.generate(changes)
        for opts in (("--index", "*/"), ("--index", "2", "--after", "2"),
                     ("--label", '"'), ("--handed", 'a"'), ("--trigger", "IsGet_X")):
            with self.assertRaises(SystemExit):
                self.generate({"Quest": (0, 1), "Other": (0, 1), "IsGet_X": (0, 1)}, *opts)


if __name__ == "__main__":
    unittest.main()
