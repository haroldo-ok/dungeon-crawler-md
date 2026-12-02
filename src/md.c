/* The Genesis shell: VDP setup, the vertical interrupt (pad latch, music,
   view upload + flip, name-table flush, the battle arrow), tile conversion,
   SRAM.  This is the only file besides core.c and rom_header.c that sees
   SGDK; the game code goes through plat.h.

   Video: H32 (256 px) x 224 lines, 32x28 tiles: the 3D view fills the top
   32x24 tiles (256x192), a 4-row HUD strip sits below it.  Planes are 32x32,
   scrolled down one line (VOFS) so the view starts on an odd line.  Game
   tile n lives at VRAM tile TBASE + n.

   Plane A (palette 1) is the HUD: text, the minimap, messages and menus;
   over the view it holds a transparent tile except where something is shown.
   Plane B (palette 0, all 16 colours for the view) holds the view: 32x12
   tiles of 128x96 pixels two screen pixels wide.  Buffer 0 (game tiles
   0..383) sits in plane B rows 0..11, buffer 1 (384..767) in rows 16..27;
   both are mapped once at boot.  An H-interrupt every other line sets plane
   B's vertical scroll from a per-line table: each pixel row is shown on two
   lines (256x192 on screen for 96 rendered rows), and which table it reads
   selects the buffer, so a flip is one pointer write.  A finished view (12
   KiB) goes up in four 3 KiB DMAs, one per VBlank.

   Nothing outside the interrupts talks to the VDP while the game runs: name-
   table writes go to a RAM shadow + dirty-row mask, and a finished view is
   DMA'd to the back buffer and flipped in VBlanks.                        */
#include <genesis.h>
#include "engine.h"
#include "core.h"

#define TBASE      256               /* clear of SGDK's system + font tiles   */
#define ARROW_TILE (TBASE + T_POINTER)   /* 4 tiles: the 16x16 battle pointer */
#define VOFS       1                 /* odd, so the view starts on an odd line, where
                                        the every-other-line H-interrupt lands */
#define VIEW_LINES (VIEW_TROWS * 8)  /* 192 */
#define DMA_CHUNK  3072              /* view bytes uploaded per VBlank           */
#define HUD_ATTR   TILE_ATTR(PAL1, 0, 0, 0)

static u16 nt_shadow[32 * 32];       /* plane A */
static volatile u32 nt_dirty;
static u16 vs_tab[2][256];           /* plane B vertical scroll for the next line, per buffer */
static const u16 *volatile vs_cur = vs_tab[0];
static u8 hud_black;                 /* palette-1 slot that stands in for black */
volatile unsigned short title_skip;
static volatile u16 pad_cur;
static volatile s16 arrow_x, arrow_y;
static volatile u8 arrow_dirty;
TESTHOOK volatile u16 vint_lines, vint_start, vint_dma;   /* VInt timing (tests) */

unsigned short pad_status(void) { return pad_cur; }
void ints_off(void) { SYS_disableInts(); }
void ints_on(void) { SYS_enableInts(); }

void wait_vblank(void)
{
    u16 f = frame_count;
    while (frame_count == f) ;
}

/* ---- name table (RAM shadow) --------------------------------------------------- */
void nt_put(unsigned char x, unsigned char y, unsigned short t)
{
    nt_shadow[(y << 5) | (x & 31)] = HUD_ATTR | (TBASE + t);
    nt_dirty |= 1UL << (y & 31);
}

void nt_fill(unsigned char x, unsigned char y, unsigned char n, unsigned short t)
{
    u16 *p = nt_shadow + ((y << 5) | (x & 31));
    t = HUD_ATTR | (TBASE + t);
    while (n--) *p++ = t;
    nt_dirty |= 1UL << (y & 31);
}

/* plane B's scroll for the view's first lines: no H-interrupt comes before
   them (line 1), so the VInt sets it */
static void top_scroll(void)
{
    *(vu32 *)0xC00004 = 0x40020010;                 /* VSRAM write, plane B       */
    *(vu16 *)0xC00000 = vs_cur[0];
}

/* the view shows buffer buf */
static void show_buffer(u8 buf)
{
    vs_cur = vs_tab[buf];
    top_scroll();
}

/* line doubling.  vs(L) makes screen line L show plane B line L + vs(L):
   inside the view, plane line 16*8*buf + (L - VOFS) / 2.  The value only
   changes every second line, so an H-interrupt every other line, sampling
   the V counter, keeps it in step. */
static s16 vs_line(s16 L, u8 buf)
{
    if (L >= VOFS && L < VOFS + VIEW_LINES) return 16 * 8 * buf + ((L - VOFS) >> 1) - L;
    return -VOFS;
}

static u16 reg0_hint_off;            /* VDP register 0 write: H-interrupts off */
static u16 reg0_hint_on;

static HINTERRUPT_CALLBACK hint_cb(void)
{
    u16 l = *(vu8 *)0xC00008;                       /* V counter: line just drawn */
    *(vu32 *)0xC00004 = 0x40020010;                 /* VSRAM write, plane B       */
    *(vu16 *)0xC00000 = vs_cur[l];
    if (l >= VOFS + VIEW_LINES && l < 224)          /* below the view: off until  */
        *(vu16 *)0xC00004 = reg0_hint_off;          /* the next VInt (a latched one
                                                       fires right after it: ignore) */
}

/* ---- tiles --------------------------------------------------------------------- */
/* SMS tile: per row 4 bitplane bytes.  Genesis tile: per row 4 bytes, two
   pixels each, high nibble = left pixel. */
static void sms_to_md_map(const u8 *s, u32 *d, u8 zero)
{
    u16 y;
    for (y = 0; y < 8; y++, s += 4) {
        u32 v = 0;
        u16 x;
        for (x = 0; x < 8; x++) {
            u16 b = 0x80 >> x;
            u32 c = ((s[0] & b) ? 1 : 0) | ((s[1] & b) ? 2 : 0) | ((s[2] & b) ? 4 : 0) | ((s[3] & b) ? 8 : 0);
            if (!c) c = zero;                /* HUD: opaque black, not see-through */
            v |= c << (28 - 4 * x);
        }
        *d++ = v;
    }
}

static void sms_to_md(const u8 *s, u32 *d) { sms_to_md_map(s, d, 0); }

void md_upload_sms_tiles(const unsigned char *planar, unsigned short first, unsigned short count)
{
    static u32 buf[16 * 8];
    while (count) {
        u16 n = count > 16 ? 16 : count, i;
        for (i = 0; i < n; i++) sms_to_md_map(planar + i * 32, buf + i * 8, hud_black);
        SYS_disableInts();
        VDP_loadTileData(buf, TBASE + first, n, CPU);
        SYS_enableInts();
        planar += n * 32; first += n; count -= n;
    }
}

/* the arrow: the 8x8 HUD tile T_ARROW doubled to 16x16 (the SMS zoomed it) */
static void make_arrow(void)
{
    u32 src[8], dst[32];
    u16 tx, ty, y, x;
    sms_to_md(hud_tiles + (T_ARROW - T_BG) * 32, src);
    for (tx = 0; tx < 2; tx++)
        for (ty = 0; ty < 2; ty++)
            for (y = 0; y < 8; y++) {
                u32 row = src[ty * 4 + (y >> 1)], v = 0;
                for (x = 0; x < 8; x++) {
                    u32 c = (row >> (28 - 4 * (tx * 4 + (x >> 1)))) & 15;
                    v |= c << (28 - 4 * x);
                }
                dst[(tx * 2 + ty) * 8 + y] = v;       /* sprite tiles: column-major */
            }
    VDP_loadTileData(dst, ARROW_TILE, 4, CPU);
}

void md_arrow(short x, short y) { arrow_x = x; arrow_y = y + VOFS + 1; arrow_dirty = 1; }
void md_arrow_off(void) { arrow_y = -64; arrow_dirty = 1; }

/* ---- per-dungeon lighting ----------------------------------------------------------
   The view has palette 0 to itself (the HUD is palette 1), so each texture
   set gets its own tint of the SMS colours, at the Genesis's finer 8 levels
   per channel: daylight in the keep, cold stone in the crypt, torchlight in
   the mines, a sickly cast in the catacombs.  Written to CRAM in the VInt. */
static const u8 TINT[][3] = {        /* r, g, b in 1/16ths, per texture set */
    { 16, 16, 16 }, { 13, 14, 18 }, { 18, 15, 11 }, { 14, 15, 11 } };
static u16 view_pal[16];
static volatile u8 view_pal_dirty;

void md_view_tint(unsigned char theme)
{
    const u8 *m = TINT[theme < sizeof(TINT) / 3 ? theme : 0];
    u16 i, k;
    for (i = 0; i < 16; i++) {
        u8 c = pal_bg[i];
        u16 out = 0;
        for (k = 0; k < 3; k++) {                    /* SMS 2-bit level -> 0..255 -> tint -> 0..7 */
            u16 v = ((c >> (2 * k)) & 3) * 85 * m[k] / 16;
            if (v > 255) v = 255;
            out |= ((v * 7 + 127) / 255) << (1 + 4 * k);
        }
        view_pal[i] = out;
    }
    view_pal_dirty = 1;
}

/* ---- SRAM ------------------------------------------------------------------------ */
void sram_on(void) { SRAM_enable(); }
void sram_off(void) { SRAM_disable(); }
unsigned char sram_rd(unsigned short i) { return SRAM_readByte(i); }
void sram_wr(unsigned short i, unsigned char v) { SRAM_writeByte(i, v); }

/* ---- the vertical interrupt ------------------------------------------------------ */
static u16 read_pad(void)
{
    u16 j = JOY_readJoypad(JOY_1), m = j & 0x0F;
    if (j & (BUTTON_A | BUTTON_B)) m |= PORT_A_KEY_1;
    if (j & BUTTON_C) m |= PORT_A_KEY_2;
    if (j & BUTTON_START) m |= KEY_START;
    if (j & BUTTON_X) m |= KEY_SLEFT;
    if (j & BUTTON_Z) m |= KEY_SRIGHT;
    if (j & BUTTON_Y) m |= KEY_MODE;
    return m;
}

static u16 line_now(void)            /* lines since the VBlank began (224) */
{
    u16 v = *(vu8 *)0xC00008;
    return v >= 224 ? v - 224 : v + 38;
}

static void md_vint(void)
{
    u16 t0 = line_now();
    if (t0 > vint_start) vint_start = t0;
    *(vu16 *)0xC00004 = reg0_hint_on;               /* H-interrupts back on       */
    top_scroll();
    JOY_update();
    pad_cur = read_pad();
    frame_isr();                     /* counters, music, pad edges (core.c)    */

    if (!(flip_pending | nt_dirty | view_pal_dirty | arrow_dirty)) return;
    /* VDP work.  Raise XGM2's bus protection (the Z80 keeps playing from its
       own buffers and stays off the 68000 bus) but don't halt the Z80: a
       view goes up in a 3 KiB DMA every VBlank, and halting it that long
       (about 15 lines a frame) would slow the music by 6%. */
    Z80_enableBusProtection();
    if (flip_pending) {              /* 12 KiB of tiles in 3 KiB pieces, then a pointer */
        static u16 done;
        if (done >= VIEW_BYTES) {    /* all up last time: flip first thing, before   */
            done = 0;                /* any DMA can push it past the view's first line */
            show_buffer(pend_buf);
            flip_done();
        } else {
            u16 n = VIEW_BYTES - done > DMA_CHUNK ? DMA_CHUNK : VIEW_BYTES - done;
            u16 t1 = line_now();
            DMA_doDma(DMA_VRAM, view_buf[pend_src] + done, (TBASE + pend_buf * VIEW_TILES) * 32 + done, n / 2, 2);
            done += n;
            t1 = line_now() - t1;
            if (t1 > vint_dma) vint_dma = t1;
        }
    }
    if (nt_dirty) {
        u32 d = nt_dirty;
        u16 y;
        nt_dirty &= ~d;
        for (y = 0; y < 32; y++)
            if (d & (1UL << y)) DMA_doDma(DMA_VRAM, nt_shadow + (y << 5), VDP_BG_A + (y << 6), 32, 2);
    }
    if (view_pal_dirty) {
        view_pal_dirty = 0;
        PAL_setColors(0, view_pal, 16, CPU);
    }
    if (arrow_dirty) {
        arrow_dirty = 0;
        VDP_setSpriteFull(0, arrow_x, arrow_y, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL1, 1, 0, 0, ARROW_TILE), 0);
        VDP_updateSprites(1, CPU);
    }
    Z80_disableBusProtection();
    {   /* (tests: the latest line a VInt ever ended on; past 261 wraps to 0..) */
        u16 v = *(vu8 *)0xC00008;
        u16 l = v >= 224 ? v - 224 : v + 38;
        if (l > vint_lines) vint_lines = l;
    }
}

void md_init(void)
{
    u16 pal[16], i;
    SYS_disableInts();
    VDP_setEnable(FALSE);
    VDP_setScreenWidth256();
    VDP_setScreenHeight224();
    VDP_setPlaneSize(32, 32, TRUE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0);
    VDP_setVerticalScroll(BG_A, -VOFS);
    VDP_setVerticalScroll(BG_B, -VOFS);
    VDP_setBackgroundColor(0);       /* colour 0 is transparent: keep it black */

    /* SMS colour --BBGGRR -> Genesis 0BBB0GGG0RRR0 (2-bit levels 0,2,5,7) */
    for (i = 0; i < 16; i++) {
        static const u16 L[4] = { 0, 2, 5, 7 };
        u8 c = pal_bg[i];
        pal[i] = (L[(c >> 4) & 3] << 9) | (L[(c >> 2) & 3] << 5) | (L[c & 3] << 1);
    }
    PAL_setColors(0, pal, 16, CPU);          /* palette 0: the 3D view     */
    {   /* palette 1: the HUD, same colours, plus black in a slot the HUD
           tiles don't use (their colour 0 must not be see-through) */
        u16 used = 0, t, k;
        const u8 *mm = (const u8 *)(BANK_ADDR(DATA_BANK) + (MMT_DATA - 0x8000));
        for (t = 0; t < HUD_TILES * 32; t += 4)
            for (k = 0; k < 8; k++) {
                u16 b = 0x80 >> k;
                used |= 1 << (((hud_tiles[t] & b) ? 1 : 0) | ((hud_tiles[t + 1] & b) ? 2 : 0) |
                              ((hud_tiles[t + 2] & b) ? 4 : 0) | ((hud_tiles[t + 3] & b) ? 8 : 0));
            }
        for (t = 0; t < NTHEMES * 288; t += 4)
            for (k = 0; k < 8; k++) {
                u16 b = 0x80 >> k;
                used |= 1 << (((mm[t] & b) ? 1 : 0) | ((mm[t + 1] & b) ? 2 : 0) |
                              ((mm[t + 2] & b) ? 4 : 0) | ((mm[t + 3] & b) ? 8 : 0));
            }
        for (hud_black = 15; hud_black && (used & (1 << hud_black)); hud_black--) ;
        pal[hud_black] = pal[0];
        PAL_setColors(16, pal, 16, CPU);
    }

    VDP_fillTileData(0, TBASE, T_HOLE + 1, TRUE);
    md_upload_sms_tiles(hud_tiles, T_BG, HUD_TILES);
    make_arrow();
    for (i = 0; i < 32 * 32; i++) nt_shadow[i] = HUD_ATTR | (TBASE + T_BG);
    nt_dirty = 0xFFFFFFFFUL;
    {   /* plane B, once: the two view buffers at rows 0..11 and 16..27 */
        u16 row[32], b, tx, ty;
        for (ty = 0; ty < 32; ty++) {
            for (tx = 0; tx < 32; tx++) row[tx] = TBASE + T_HOLE;
            for (b = 0; b < 2; b++)
                if (ty >= 16 * b && ty < 16 * b + VIEW_TILES / 32)
                    for (tx = 0; tx < 32; tx++)
                        row[tx] = TILE_ATTR(PAL0, 0, 0, 0) |
                                  (TBASE + b * VIEW_TILES + tx * (VIEW_TILES / 32) + (ty - 16 * b));
            VDP_setTileMapDataRow(BG_B, row, ty, 0, 32, CPU);
        }
    }
    /* the H-interrupt fires after every odd line l and its value holds for
       lines l+1 and l+2: inside the view those two share a value; at the
       edges take the view's (the line outside is under the HUD frame) */
    for (i = 0; i < 256; i++) {
        u8 b;
        for (b = 0; b < 2; b++) {
            s16 L = (i + 1 >= VOFS && i + 1 < VOFS + VIEW_LINES) ? i + 1 : i + 2;
            /* below the view (plane B is under the opaque HUD strip there)
               hold the value for the view's first line: the last H-interrupt
               of a frame - and the latched one that fires as the VInt turns
               them back on - leave it for line 1, which no H-interrupt precedes */
            if (L >= VOFS + VIEW_LINES) L = VOFS;
            vs_tab[b][i] = (u16)vs_line(L, b);
        }
    }
    SYS_setHIntCallback(hint_cb);
    VDP_setHIntCounter(1);                   /* every other line            */
    VDP_setHInterrupt(TRUE);
    reg0_hint_on = 0x8000 | VDP_getReg(0);
    reg0_hint_off = reg0_hint_on & ~0x10;
    VDP_resetSprites();
    arrow_y = -64; arrow_x = 0; arrow_dirty = 1;

    music_init();                    /* the XGM2 sound driver onto the Z80     */
    SYS_setVIntCallback(md_vint);
    VDP_setEnable(TRUE);
    SYS_enableInts();
}

void game_main(void);                /* game.c */

int main(bool hardReset)
{
    if (!hardReset) SYS_hardReset();   /* reset button: start clean, like power-on (SRAM stays) */
    game_main();
    return 0;
}
