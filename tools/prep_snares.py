#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""BREAK KAP FM-1: the SNARE's samples, cut from the breaks' own snares.

    tools/prep_snares.py --header app/snare_data.h

Each line of SNARES is a break of breaks/ and its name on the screen. The snare is found where a snare is in a break,
on the beats 2 and 4: in each bar, the hit nearest each of those beats (within a third of a 16th) is a candidate; the one with
the longest clean tail before the next hit, and the most snare in it (its 1-6 kHz against its lows), is cut. It runs
from 1.5 ms before the hit to just before the next one (at most MAX_MS), its last 40 % faded out, its peak at
0.95, at 22,050 Hz, IMA ADPCM as the breaks (prep_breaks.py's encoder; perc.c reads it from flash as it plays)."""
import argparse
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prep_breaks import read_wav, resample, adpcm_encode, adpcm_decode   # noqa: E402

RATE = 22050
MAX_MS = 260.0
# file (relative to breaks/), its tempo, its bars, the name on the screen (up to 9 characters), a beat to take (or
# None: the best of beats 2 and 4)
SNARES = [
    ("classics/the_winstons_amen_brother.wav", 141.82, 4, "AMEN", None),
    ("classics/lyn_collins_think_about_it.wav", 113.78, 4, "THINK", None),
    ("classics/james_brown_funky_drummer.wav", 99.81, 4, "DRUMMER", None),
    ("classics/skull_snaps_its_a_new_day.wav", 94.81, 4, "SKULL", None),
    ("classics/bobby_byrd_hot_pants.wav", 114.78, 4, "HOT PANTS", None),
    ("classics/james_brown_cold_sweat.wav", 114.0, 4, "COLD SWEAT", None),
    ("classics/lightnin_rod_sport.wav", 120.69, 4, "SPORT", None),
    ("classics/jimmy_mcgriff_the_worm.wav", 109.79, 4, "THE WORM", None),
]


def flux(x, hop):
    env, prev = [], 0.0
    for i in range(0, len(x) - hop, hop):
        e = sum(v * v for v in x[i:i + hop])
        env.append(max(0.0, e - prev))
        prev = e
    return env


def bands(x, rate):
    """(lows < ~150 Hz, the snare's band ~1-6 kHz): their energies"""
    a_lo = 1.0 - math.exp(-2 * math.pi * 150.0 / rate)
    a_hp = 1.0 - math.exp(-2 * math.pi * 1000.0 / rate)
    a_lp = 1.0 - math.exp(-2 * math.pi * 6000.0 / rate)
    lo = hp = lp = 0.0
    el = eh = 0.0
    for v in x:
        lo += (v - lo) * a_lo
        hp += (v - hp) * a_hp
        h = v - hp
        lp += (h - lp) * a_lp
        el += lo * lo
        eh += lp * lp
    return el, eh


def find(path, bpm, bars, beat_only=None):
    x, rate = read_wav(path)
    beat = rate * 60.0 / bpm
    x = x[:int(beat * 4 * bars)]
    hop = 64
    env = flux(x, hop)
    en = [sum(v * v for v in x[i:i + hop]) for i in range(0, len(x) - hop, hop)]
    peak = max(env)
    reach = int(beat / 12 / hop)                   # a third of a 16th either side
    best = None
    for b in range(bars * 4):
        if b % 4 not in (1, 3) or (beat_only is not None and b % 4 != beat_only):
            continue
        c = int(b * beat / hop)
        lo, hi = max(1, c - reach), min(len(env) - 1, c + reach)
        j = max(range(lo, hi + 1), key=lambda k: env[k])
        if env[j] < peak * 0.08:
            continue
        start = max(0, j * hop - int(rate * 0.0015))
        # the next hit: from three quarters of a 16th on (a snare's own body peaks again inside its first few ms),
        # where the energy jumps (a hat in the snare's tail is quiet next to the snare, loud next to its tail)
        nxt = len(x)
        k = j + int(0.75 * beat / 4 / hop)
        ej = max(en[j:j + 4])
        while k < len(en):
            if en[k] > 2.0 * en[k - 2] and en[k] > ej * 0.004:
                nxt = (k - 1) * hop
                break
            k += 1
        n = min(nxt - start, int(rate * MAX_MS / 1000.0))
        el, eh = bands(x[start:start + min(n, int(rate * 0.08))], rate)
        snare = eh / (el + eh + 1e-12)
        score = min(n / rate, 0.2) * 5.0 + snare * 4.0 + (2.0 if n >= rate * 0.09 else 0.0)
        if best is None or score > best[0]:
            best = (score, start, n, snare, b)
    _, start, n, snare, b = best
    y = x[start:start + n]
    fade = int(len(y) * 0.4)                   # its last 40 % let down (as a snare dies, not cut off)
    for i in range(min(fade, len(y))):
        y[len(y) - 1 - i] *= (i / fade) ** 1.5
    for i in range(min(int(rate * 0.0005), len(y))):
        y[i] *= i / (rate * 0.0005)
    pk = max(1e-9, max(abs(v) for v in y))
    y = [v * 0.95 / pk for v in y]
    y = resample(y, rate, RATE)
    return y, {"bar": b // 4 + 1, "beat": b % 4 + 1, "ms": round(1000.0 * n / rate), "snare": round(snare, 2)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--header", default="app/snare_data.h")
    ap.add_argument("--wav", help="a folder: each snare as a WAV too, to hear")
    a = ap.parse_args()
    root = Path(__file__).resolve().parent.parent / "breaks"
    out = ["/* SPDX-License-Identifier: MPL-2.0 */",
           "/* BREAK KAP FM-1: the SNARE's samples, cut from the breaks' snares (tools/prep_snares.py; generated, don't",
           " * edit): IMA ADPCM at 22,050 Hz, low nibble first, as the break bank */",
           "#pragma once", "#include <stdint.h>", ""]
    names, lens, total = [], [], 0
    for i, (f, bpm, bars, name, bo) in enumerate(SNARES):
        y, info = find(root / f, bpm, bars, bo)
        data = adpcm_encode(y)
        total += len(data)
        print(f"{name:10s} bar {info['bar']} beat {info['beat']}  {info['ms']:4d} ms  snare {info['snare']}  "
              f"{len(data)} B", file=sys.stderr)
        if a.wav:
            import wave
            import struct
            Path(a.wav).mkdir(parents=True, exist_ok=True)
            d = adpcm_decode(data, len(y))
            with wave.open(str(Path(a.wav) / f"{i + 1:02d}_{name.replace(' ', '_')}.wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes(struct.pack(f"<{len(d)}h", *d))
        out.append(f"static const uint8_t SN_D{i}[{len(data)}] = {{")
        for k in range(0, len(data), 24):
            out.append("    " + ", ".join(f"0x{v:02x}" for v in data[k:k + 24]) + ",")
        out.append("};")
        names.append(name)
        lens.append(len(y))
    n = len(SNARES)
    out += ["", f"#define SN_COUNT {n}u", f"#define SN_RATE {RATE}u",
            "static const uint8_t *const SN_DATA[SN_COUNT] = {" + ", ".join(f"SN_D{i}" for i in range(n)) + "};",
            "static const uint32_t SN_LEN[SN_COUNT] = {" + ", ".join(f"{v}u" for v in lens) + "};",
            "static const char *const SN_NAME[SN_COUNT] = {" + ", ".join(f'"{v}"' for v in names) + "};", ""]
    Path(a.header).write_text("\n".join(out))
    print(f"{n} snares, {total} B", file=sys.stderr)


if __name__ == "__main__":
    main()
