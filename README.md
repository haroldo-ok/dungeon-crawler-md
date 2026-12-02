# Genesis Dungeon — The Lost Crown

A Sega Genesis / Mega Drive port of **SMS Dungeon**
([haroldo-ok/dungeon-crawler-sms](https://github.com/haroldo-ok/dungeon-crawler-sms)),
a first-person, grid-based dungeon crawler with a real-time textured renderer,
turn-based battles, a merchant, an automap and battery saves. The game and
its content come from the original's `tools/content.py`; the four dungeons are
expanded to 32×32 (below). The platform layer and renderer were rewritten for
the 68000 and the Genesis VDP.

`out/rom.bin` is a 1.6 MiB ROM with 32 KiB of battery SRAM, region JUE.

## The dungeons (32×32)

Each of the four 16×16 SMS levels is still there, unchanged, in the top-left
quarter of a 32×32 dungeon. Three new wings go around it, and the way down
now runs through them:

- **The Keep**: an east wing (armoury, chapel with holy water, great hall,
  barracks, treasury) and the old gardens to the south: a bailey, a hedge maze
  hiding a second key, and a graveyard whose locked mausoleum holds the stair.
- **The Crypt**: the old stair has fallen in. A nave of tombs with two side
  chapels, a hidden cache behind a secret wall, and a cloister where a silver
  key opens the gate down into the deep vaults, a maze around a moonlit
  cloister with the stair to the mines at its far end.
- **The Mines**: crystal caverns to the east, where a second lever clears a
  rock fall far below, and the deep workings past the rock golem, with an air
  shaft, rails and the stair chamber the rock fall sealed.
- **The Catacombs**: an ossuary to the east and the deepest tombs below. The
  Lich King's door is now locked; its key of carved bone lies deep in the
  tombs.

There are 91 objects (was 38), 73 decorations (was 24) and 71 events (was
32): new monster groups, 15 more chests, 4 more springs, keys, a lever and
hint messages. The XP curve is stretched so you level at about the old pace over
the longer quest, and the two bosses are tougher (golem 110 HP, Lich King
230 HP and 27 attack). `tools/balance.py` (2000 runs per play style):
careful play wins 100%, reckless play 96% (SMS levels: 92%), and you still
need to buy gear.

### People (from SMS Dungeon's NPC update)

Four NPCs from the upstream project's latest update (commit 3a6e1ad), with
branching dialogue and a quest across three levels. Walk into someone or
press B facing them; B shows the next line, and some lines are YES/NO
questions. What they say depends on quest flags (saved with the game), your
items, keys and gold.

- **The old guard** in the keep's courtyard gives you two potions, then hints
  (the key opens the door to the old gardens here).
- **Sister Mara** in the crypt prays for her brother **Brom**, trapped in a
  corner of the mines. Brom gives you his locket and, for 30 gold, blasts a
  shortcut to the rock golem. Take the locket back to Mara for her blessing (a
  full heal) and an elixir.
- **Sir Cedric**'s ghost waits by the catacomb stairs: a heal, three potions,
  and he fades away for good.

Events and NPC talk share upstream's script interpreter (`src/script.c`:
SAY, ASK, IF on flags/items/keys/gold, SET/CLEAR, PAY, TAKEITEM, SHOP...),
compiled by `tools/gen.py` from `tools/content.py`. The NPC sprites are
64×64 like every other sprite (upstream's are 32×32), redrawn in
`tools/art_spr.py`. Save magic 3: earlier saves are not loaded. As upstream
notes, `balance.py` doesn't count the NPCs' gifts, so the game is a little
easier than its win rates suggest.

The automap shows all 32 columns at 4×4 pixels per cell and the 24 rows
around you; the minimap follows you as before. Save data grew to 1 KiB of
visited/opened bitmaps, so saves from earlier builds are not loaded.

## Controls (3- or 6-button pad)

| Button | Exploring | Menus / battle |
|---|---|---|
| D-pad | Up/Down walk, Left/Right turn | move the cursor |
| **B** (or **A**) | tap: use / open / talk; hold + Left/Right: strafe | confirm |
| **C** | pause menu (Save, Item, Status, Map) | back |
| **Start** | pause menu; starts the game from the title | confirm |
| X / Z (6-button) | strafe left / right | |
| Y (6-button) | toggle quick / smooth stepping | |

## What changed from the SMS version

**The port itself**
- **ROM banks become pointers.** `tools/gen.py` still builds the SMS's 16 KiB
  data banks (pose ray tables, sprites, text, maps; textures are one blob per
  dungeon spanning consecutive banks).
  `tools/mdpack.py` lays them end to end in the ROM, and "mapping a bank" now
  just moves a base pointer (`S1`/`S2` in `src/engine.h`), so every SMS
  address inside the data still works as an offset.
- **Video:** H32 mode (256 px wide, the SMS's width and pixel aspect), all
  224 lines: the 3D view fills the top 256×192 and a 4-row HUD strip sits
  below it (see the full-screen view below). The HUD is on plane A (palette
  1), see-through over the view except where something is shown; the view is
  on plane B (palette 0). The VDP is only touched from interrupts: name-table writes go
  to a RAM shadow with a dirty-row mask, so there's no tearing. The battle
  target arrow is a 16×16 hardware sprite. The SMS palette is converted to
  Genesis 9-bit colour.
- **Save games** use cartridge SRAM through SGDK. The saved block is an
  explicit field list (`src/state.c`) rather than relying on linker variable
  order, which LTO doesn't guarantee. Pressing the console reset button starts
  clean, like power-on; the save survives.
- C semantics kept identical to SDCC's (16-bit `unsigned int` became
  `unsigned short`, and the build uses `-funsigned-char`).

**Graphics upgrades**
- **Full-screen view at 128×96:** the 3D view fills the screen, 256×192
  pixels, rendered at 128×96 with each pixel a 2×2 block (the SMS: 64×48 in a
  128×96 window; the first Genesis version: 128×48 there). Rays are cast for
  128 columns and every row is rendered, so walls, floors and sprites show
  twice the vertical detail of the windowed view and four times the SMS's.
  The HUD moved around it: a 4-row strip below the view (dungeon, HP, MP, hero level,
  keys, items, gold, controls); the minimap floats in the view's top-right
  corner; messages, menus and dialogue appear as bars across the bottom of
  the view and vanish when cleared; the status screen is a framed panel over
  the view. `tools/screens.txt` describes all of it (blanks over the view are
  see-through, frame interiors are opaque panels). The automap fills the view
  with 8×8-pixel cells; the title and ending logos double in size.
- **How it's drawn:** a view pixel is one byte (both nibbles of a Genesis
  tile byte), so the renderer copies doubled texels without masking; the
  buffer is 32×12 tiles, 12 KiB. Projection constants live in `tools/proj.py`
  (walls are a third of the view high at distance 1; the depth index q counts
  half rows, so all tables kept their size). Pose ray tables grew to about
  25 KiB each (twice the floor samples); the sprite scale tables moved to a
  bank of their own to make room. Walls use compiled scalers: one
  straight-line routine per depth q with its texel offsets baked in
  (`k_wallq`, 20 cycles a pixel instead of 30). The buffer is no longer
  cleared each frame: floor, ceiling and wall rows (black beyond the view
  distance) cover every pixel.
- **Vertical doubling by the VDP:** an H-interrupt every other line steps
  plane B's vertical scroll so each of the 96 rows is shown on two lines. A
  frame is 12 KiB of DMA, uploaded in four 3 KiB pieces, one per VBlank, then
  flipped first thing in the next one; a flip is one pointer write (both
  buffers are mapped in plane B once, and the interrupt's scroll table
  selects which one shows). The table's entries below the view hold the
  value for the view's first line: no H-interrupt precedes line 1, and the
  one the VInt latches as it re-enables them fires just afterwards.
- **Speed:** about 9 frames a second when turning or walking, with the
  half-detail motion frames below; the frame you stop on is full detail (the
  windowed 128×48 view managed about 14).
- **Four times the texture detail:** walls, doors and stairs are 64×64
  texels (SMS: 32×32), floors and ceilings 32×32 (16×16), the sky 128×48
  (64×24; one texel per view column and row). Every texture keeps its SMS design
  and palette but is painted natively at the higher resolution
  (`tools/art_hd.py`): one-texel mortar, grout and plank lines, finer stone
  grain and ordered dithering, and smooth curves and diagonals on rings,
  chains, crystals, flames, skulls and the lever. Each texel is stored once,
  doubled (colour × 0x11), one byte per view pixel. That replaces the SMS's parity copies
  and the separate doubled banks, so a dungeon's whole texture set (sky,
  flats, 8 wall types × 2 shades) is one 88 KiB blob reached by 32-bit
  pointers, drawn in a single wall pass. Frame rate is unchanged (motion
  is slightly faster).
- **Sprites at 64×64:** monsters, the merchant, items and scenery (35
  frames) are redrawn at double resolution (`tools/art_spr.py`) from the SMS
  designs, with smooth outlines, real faces and teeth, wood grain, fur,
  weathered stone, wheel spokes, and a one-texel shaded rim on each
  silhouette. Like the textures they are stored once with doubled texels
  (0x01 = transparent), four frames per 16 KiB, addressed directly.
- **Full detail at rest, half detail in motion:** the in-between frames of a
  step or turn are drawn as 64 column pairs (each ray fills two pixels). The
  frame you stop on, and every battle, is full 128-column detail.
  Neighbouring columns that would get identical pixels anyway are always
  drawn as one, losslessly.
- **Per-dungeon lighting:** the HUD moved to its own palette, so the view's
  16 colours are its own. Each dungeon tints them at the Genesis's finer
  8-level colour: daylight in the keep, cold stone in the crypt, torchlight in
  the mines, a sickly cast in the catacombs.
- The renderer's hot loops are unrolled 68000 assembly (`src/kernels.s`,
  generated by `tools/mkkernels.py`): the ray walk, floor/ceiling runs (one
  pixel or a column pair) and the compiled wall scalers. Every view, at rest
  and in motion, is pixel-identical to the straightforward C renderer
  (`-DC_KERNELS`, `tests/run_kernel_equiv.sh` checks both modes).

**Other upgrades**
- **XGM2 sound driver, VGM music, digital effects.** All sound runs on
  SGDK's XGM2 driver on the Z80; the 68000 never touches the sound chips.
  - Music: `tools/mkvgm.py` renders every song in `content.py` to a VGM file
    (`res/music/*.vgm`), which rescomp compiles to XGM2. The YM2612 plays an
    FM lead with gentle LFO vibrato, an FM bass, and a third FM channel that
    echoes the lead 10 frames late, softer and panned right. The PSG plays a
    drum part (noise hats and snare, a pitch-dropping kick) from a 16-step
    pattern per song. Songs loop through the VGM loop point; the VICTORY and
    GAMEOVER jingles end, and the game starts the next song when the driver
    reports it has stopped.
  - Effects: `tools/mksfx.py` synthesises nine digital effects (footstep,
    wall bump, menu click, sword hit, hurt, door creak and slam, pickup chime,
    magic shimmer, level-up sparkle) as 13,300 Hz WAVs, XGM2's own PCM rate.
    They play on PCM channels 2 and 3 with priorities, so a footstep never
    cuts off a sword hit.
  - The VBlank DMA raises XGM2's bus protection but doesn't halt the Z80: a
    view goes up in a 3 KiB DMA every VBlank, and halting the Z80 that long
    slowed the music by 6%. Music tempo is checked under full rendering load
    (`tests/audio.py`).
- **Genesis pad:** Start and 6-button extras (X/Z strafe, Y toggles step
  mode). On-screen text says B/C/Start instead of buttons 1/2.
- Genesis branding on the title logo and screens.

## Building

Needs SGDK 2.x (`GDK`), an m68k GCC, Java (for rescomp), and Python 3 with
Pillow and NumPy.

```sh
make            # content -> banks, VGMs, WAVs -> out/rom.bin
make EXTRA_FLAGS=-DPROFILE -f sgdk.mk release   # per-stage scanline profiler (prof_t[])
make check      # content checks + balance simulation (from the SMS project)
```

This was built with SGDK from git plus Ubuntu's `gcc-m68k-linux-gnu`
(`libmd.a` rebuilt with that compiler). `sgdk.mk` adds `-fno-store-merging`
and SGDK's 68000-safe `libgcc`.

## Tests

`tests/run_tests.sh` runs everything headlessly in Genesis Plus GX
(set `GPGX_CORE` to the libretro core). `tests/gpgx_drive.c` is a small
interactive libretro host that Python (`tests/emu.py`) drives frame by frame,
reading RAM by symbol.

- `rom_sanity.py`: header, checksum, SRAM, and no 68020-only branches in code.
- `audio.py`: XGM2 audio from captured WAVs. The title music has the
  right pitch (lead A4 440 Hz, bass A3 220 Hz), loops at the right time under
  rendering load, a wall bump's digital effect is audible over the music
  (about 1.8×), and the VICTORY jingle hands back to the level song.
- `play.py`: the whole quest on the pad alone, about 18 battles, with every
  NPC conversation (the guard's potions, Brom's locket and paid shortcut, back
  up to Mara for her elixir, Sir Cedric fading away) checked through quest
  flags, items, gold and the map, walking a
  shortest route on the content map (doors and secret walls opened with B on
  the way) and checking the hero's position after every step. Route: secret
  wall, iron key, locked door, gardens, hedge-maze key, mausoleum, crypt
  nave, silver key, vaults, mines lever, second lever, rock golem, deep
  workings, catacombs, bone key, Lich King, crown, ending, back to the title,
  then the automap. It saves a picture in each new area and at the first
  battle with each monster kind.
- `shop_save.py`: merchant (weapon, armour, potion, ether, inn), status, item,
  save, die and continue from SRAM, console reset then CONTINUE, and a
  three-bat battle with the sprite arrow.
- `run_kernel_equiv.sh`: builds the assembly and plain-C renderers (full
  detail) and compares the 3D view of every state both display during the
  title rotation and a long walk, in-between turn and step poses included
  (`kernel_equiv.py`).
- `record.py`: writes `media/gameplay.gif` and
  `media/title_then_keep_with_sfx.wav`.

The 6-button extras (X/Y/Z) aren't covered by the automated tests.

## Layout

```
src/      md.c (Genesis shell, VInt), core.c (counters, XGM2 music + effects),
          render.c + kernels.s (renderer), game.c battle.c menus.c hud.c state.c
tools/    content.py art.py music.py gen.py screens.txt (the SMS generator),
          mdpack.py (bank packing), mkkernels.py (asm kernels),
          mkaudio.py -> mkvgm.py (songs -> VGM) + mksfx.py (effects -> WAV)
res/      music/*.vgm, sfx/*.wav, audio.res (generated), resources.res
tests/    gpgx_drive.c emu.py play.py shop_save.py audio.py rom_sanity.py
docs/     SMS_README.md: the original project's documentation (engine and data design)
```
