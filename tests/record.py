#!/usr/bin/env python3
"""media/: a WAV of the FM music (title, then the keep) and a gameplay GIF."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu import Emu, ROOT
from PIL import Image
M = os.path.join(ROOT, "media"); os.makedirs(M, exist_ok=True)
E = Emu()
frames = []
def grab():
    p = "/tmp/_g.ppm"; E.shot(p); frames.append(Image.open(p).convert("RGB").copy())
E.wait_until(lambda: E.peek("in_title") == 1, 900, "title")
E.cmd(f"wav {M}/title_then_keep_with_sfx.wav")
for i in range(150):                       # 10 s of title, every 4th frame
    E.run(4); grab() if i % 2 == 0 else None
E.press("start", 60)
E.wait_until(lambda: E.peek("game_ready") == 1, 3000, "game")
E.poke("ai_off", 1)
plan = ["up"] * 5 + ["left", "up", "up", "up", "up", "up", "up", "right", "right", "up", "up", "left", "up", "up", "up"]
for b in plan:
    E.run(4, b); E.run(1)
    for _ in range(9):
        E.run(4); grab()
E.cmd("wavstop")
E.close()
frames[0].save(f"{M}/gameplay.gif", save_all=True, append_images=frames[1:], duration=67, loop=0, optimize=True)
print(len(frames), "frames")
