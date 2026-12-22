"""voice_check.py AUDIO.wav NAME [LANG...]: is a voice line of the game really heard in an instance's recorded sound?

AUDIO.wav: what the instance played (run_multi.ps1 -Audio). NAME: the voice stream, e.g. Demo051_0. Each LANG (default
EUfr USen) is looked for: the user's own game files are decoded in memory, nothing is written or sent. Prints, per
language and line, the best normalised correlation over the line's loudest 4 s and where it is in the recording.
A line that plays stands far above the other languages' (the control). SEAMLESS_ROMFS: the extracted romfs."""
import glob, os, struct, sys
import numpy as np

ROMFS = os.environ.get("SEAMLESS_ROMFS") or os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                         *[".."] * 4, "sw071", "Savage Wind", "extracted", "romfs")
RATE = 8000


def bfstm(path):
    """DSP-ADPCM .bfstm -> (mono float samples, rate)"""
    d = open(path, "rb").read()
    assert d[:4] == b"FSTM" and d[0x40:0x44] == b"INFO" and d[0x60] == 2, path
    chans, = struct.unpack_from("<B", d, 0x62)
    rate, _, total, blocks, bsize, bsamp, lsize, lsamp, lpad = struct.unpack_from("<9I", d, 0x64)
    table = 0x48 + struct.unpack_from("<I", d, 0x5C)[0]
    start = next(struct.unpack_from("<I", d, 0x14 + 12 * i + 4)[0] for i in range(4)
                 if struct.unpack_from("<H", d, 0x14 + 12 * i)[0] == 0x4002) + 0x20
    out = np.zeros(total)
    for ch in range(chans):
        ref = table + struct.unpack_from("<I", d, table + 4 + 8 * ch + 4)[0]
        co = struct.unpack_from("<16h", d, ref + struct.unpack_from("<I", d, ref + 4)[0])
        h1 = h2 = pos = 0
        for b in range(blocks):
            last = b == blocks - 1
            p = start + b * bsize * chans + ch * (lpad if last else bsize)
            left = lsamp if last else bsamp
            while left > 0:
                head = d[p]
                scale, c1, c2 = 1 << (head & 15), co[(head >> 4) * 2], co[(head >> 4) * 2 + 1]
                for k in range(min(14, left)):
                    byte = d[p + 1 + k // 2]
                    n = byte & 15 if k & 1 else byte >> 4
                    s = ((n - 16 if n > 7 else n) * scale * 2048 + 1024 + c1 * h1 + c2 * h2) >> 11
                    h2, h1 = h1, max(-32768, min(32767, s))
                    out[pos] += h1
                    pos += 1
                left -= 14
                p += 8
    return out / 32768 / chans, rate


def to8k(x, rate):
    n = max(1, rate // RATE)
    x = np.convolve(x, np.ones(n) / n, "same")
    x = np.interp(np.arange(0, len(x) / rate, 1 / RATE), np.arange(len(x)) / rate, x)
    return np.diff(x, prepend=x[0])  # (less weight for the music's low end)


def wav(path):
    d = open(path, "rb").read(4096)
    i = d.index(b"fmt ")
    _, ch, rate = struct.unpack_from("<HHI", d, i + 8)
    bits, = struct.unpack_from("<H", d, i + 22)
    assert bits == 32
    x = np.fromfile(path, "<f4", offset=d.index(b"data") + 8)
    x = x[:len(x) // ch * ch].reshape(-1, ch)[:, :2].mean(axis=1)
    return np.nan_to_num(x), rate


def best(rec, line):
    w = min(len(line), 4 * RATE)
    e = np.convolve(line ** 2, np.ones(w), "valid")
    o = int(e.argmax())
    q = line[o:o + w] - line[o:o + w].mean()
    n = 1 << (len(rec) + w).bit_length()
    c = np.fft.irfft(np.fft.rfft(rec, n) * np.conj(np.fft.rfft(q, n)), n)[:len(rec) - w]
    cs = np.concatenate([[0], np.cumsum(rec ** 2)])
    r = np.abs(c) / np.sqrt(np.maximum(cs[w:w + len(c)] - cs[:len(c)], 1e-6) * (q ** 2).sum() + 1e-12)
    k = int(r.argmax())
    return r[k], (k - o) / RATE


if __name__ == "__main__":
    x, rate = wav(sys.argv[1])
    rec = to8k(x, rate)
    print("recording %.0f s, peak %.2f" % (len(x) / rate, np.abs(x).max()))
    for lang in sys.argv[3:] or ["EUfr", "USen"]:
        for f in sorted(glob.glob(os.path.join(ROMFS, "Voice", lang, "Stream_" + sys.argv[2], "*.bfstm"))):
            r, t = best(rec, to8k(*bfstm(f)))
            print("%s %-28s correlation %.2f at %.1f s" % (lang, os.path.basename(f), r, t))
