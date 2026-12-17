#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The functions exposed to the FM-1's 64-bit-multiply fault (base/bsp/docs/CPU.md): a 32x32->64 multiply inline
(rN_rM = rA * rB) within W instructions of a 16-bit load (h[...]). Reads the build's disassembly (app/build/*.dis)."""
import re, sys, collections
W = 4
MUL = re.compile(r"\br\d+_r\d+\s*=\s*r\d+\s*\*\s*r\d+")
MAC = re.compile(r"\br\d+_r\d+\s*[+-]=\s*r\d+\s*\*\s*r\d+")
LDH = re.compile(r"=\s*h\[")
FN = re.compile(r"^([0-9a-f]+) <([^>]+)>:")
hits = collections.Counter(); muls = collections.Counter(); fn = "?"; win = []
for ln in open(sys.argv[1], errors="replace"):
    m = FN.match(ln)
    if m:
        fn = m.group(2); win = []; continue
    if "\t" not in ln:
        continue
    ins = ln.split("\t")[-1].strip()
    is_mul = bool(MUL.search(ins) or MAC.search(ins)); is_h = bool(LDH.search(ins))
    if is_mul:
        muls[fn] += 1
    win.append((is_mul, is_h)); win = win[-(2 * W + 1):]
    if is_mul and any(h for _, h in win[:-1]):
        hits[fn] += 1
    elif is_h and any(mm for mm, _ in win[:-1]):
        hits[fn] += 1
print(f"scan64: {sum(muls.values())} 64-bit multiplies in {len(muls)} functions; beside 16-bit loads in {len(hits)}:")
for f, n in hits.most_common():
    print(f"  {n:4d}  {f}  ({muls[f]} multiplies)")
