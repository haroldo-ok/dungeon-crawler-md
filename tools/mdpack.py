#!/usr/bin/env python3
"""Lay the generated 16 KiB SMS-format banks end to end for the Genesis ROM
(bank 2 first: banks 0-1 were SMS code) and stage the generated C/headers
where SGDK's makefile.gen finds them.
usage: mdpack.py gendir"""
import os, re, shutil, sys
g = sys.argv[1]
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
banks = {}
for fn in os.listdir(g):
    m = re.match(r"bank(\d+)\.bin$", fn)
    if m:
        banks[int(m.group(1))] = open(os.path.join(g, fn), "rb").read()
hi = max(banks)

out = bytearray()
for k in range(2, hi + 1):
    b = banks.get(k, b"\xff" * 0x4000)
    assert len(b) == 0x4000, (k, len(b))
    out += b
open(os.path.join(root, "res", "banks.bin"), "wb").write(out)
os.makedirs(os.path.join(root, "src", "gen"), exist_ok=True)
os.makedirs(os.path.join(root, "inc"), exist_ok=True)
for f in ("gen.c", "gen_nt.c", "music.c"):
    shutil.copy(os.path.join(g, f), os.path.join(root, "src", "gen", f))
for f in ("gen.h", "music.h"):
    shutil.copy(os.path.join(g, f), os.path.join(root, "inc", f))
print(f"res/banks.bin: banks 2..{hi}, {len(out) // 1024} KiB")
