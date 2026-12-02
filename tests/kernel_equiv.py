#!/usr/bin/env python3
"""The assembly renderer against the plain C one.
Drives the same pad input through two builds:
    make EXTRA_FLAGS=-DNO_HALF=1 -f sgdk.mk release              (asm kernels)
    make EXTRA_FLAGS="-DC_KERNELS -DNO_HALF=1" -f sgdk.mk release (C)
and compares the 3D view of every state (cell, facing, pose) both showed:
the title's rotation and a walk round the keep, in-between poses included.
usage: kernel_equiv.py ROM_ASM SYMS_ASM ROM_C SYMS_C"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu import Emu
import json
from PIL import Image, ImageChops, ImageDraw
_m = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'gen', 'meta.json')))
MM_X, MM_Y, MM_W, MM_H = _m['minimap']

PLAN = (["up"] * 5 + ["right", "right", "up", "up", "up", "up", "left", "up", "up", "up", "up", "up",
        "right", "up", "up", "up", "left", "left", "up", "up", "right", "right", "up", "up", "up", "left",
        "up", "up", "up", "up", "right", "right", "right", "up", "up", "left", "up", "up"])


def states(rom, sym):
    E = Emu(rom, sym)
    got = {}
    def grab(tag):
        key = (tag, E.peek("shown_cx"), E.peek("shown_cy"), E.peek("shown_f"), E.peek("shown_pose"))
        if key not in got:
            E.shot("/tmp/_ke.ppm")
            im = Image.open("/tmp/_ke.ppm").convert("RGB").crop((0, 1, 256, 193))   # the view
            d = ImageDraw.Draw(im)           # minus the HUD drawn over it (its timing differs):
            d.rectangle([MM_X * 8, MM_Y * 8, (MM_X + MM_W) * 8 - 1, (MM_Y + MM_H) * 8 - 1], fill=0)
            got[key] = im
    E.wait_until(lambda: E.peek("in_title") == 1, 900, "title")
    for _ in range(800):                       # the title's turning courtyard
        E.run(1); grab("title")
    E.press("start", 60)
    E.wait_until(lambda: E.peek("game_ready") == 1, 3000, "game")
    E.poke("ai_off", 1)
    E.run(60)
    for b in PLAN:
        for k in range(70):
            E.run(1, b if k < 3 else "none"); grab("walk")
    E.close()
    return got


a = states(sys.argv[1], sys.argv[2])
c = states(sys.argv[3], sys.argv[4])
common = sorted(set(a) & set(c))
bad = [k for k in common if ImageChops.difference(a[k], c[k]).getbbox() is not None]
print(f"{len(common)} states compared ({len(a)} / {len(c)} seen), {len(bad)} differ")
for k in bad[:10]:
    print("  differs:", k, ImageChops.difference(a[k], c[k]).getbbox())
sys.exit(1 if bad or len(common) < 50 else 0)
