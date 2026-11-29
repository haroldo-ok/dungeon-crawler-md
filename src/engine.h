#ifndef ENGINE_H
#define ENGINE_H
#include "gen.h"
#include "plat.h"

/* ---- ROM banks ----------------------------------------------------------------
   tools/gen.py still builds the game data as the SMS's 16 KiB banks (2..N).
   On the Genesis they sit end to end in ROM (res: banks_bin) and "mapping a
   bank" just moves a base pointer, so every SMS address in the data (slot 1 =
   0x4000-0x7FFF, slot 2 = 0x8000-0xBFFF, little-endian pointers inside pose
   and text banks) is used unchanged as an offset:  S1 + 0x4xxx, S2 + 0x8xxx. */
extern const unsigned char banks_bin[];
extern const unsigned char *S1, *S2;
#define BANK_ADDR(b)  ((unsigned long)banks_bin + ((unsigned long)(b) - 2) * 0x4000UL)
#define MAP_SLOT1(b)  do { if ((b) >= 2) S1 = (const unsigned char *)(BANK_ADDR(b) - 0x4000UL); } while (0)
#define MAP_SLOT2(b)  (S2 = (const unsigned char *)(BANK_ADDR(b) - 0x8000UL))
/* a little-endian 16-bit value at any address.  The empty asm stops GCC from
   fusing the two byte loads into one word load + rotate, which is an address
   error on the 68000 when p is odd. */
static inline unsigned short le16(const unsigned char *p)
{
    unsigned short lo = p[0], hi = p[1];
    __asm__("" : "+d"(hi));
    return lo | (hi << 8);
}
#define LE16(p) le16(p)

/* ---- RAM (was a fixed Z80 RAM map) ------------------------------------------
   The view is 128x48 logical pixels, drawn straight into Genesis tile format:
   16x6 tiles, column-major (tile = tx*6 + ty), one tile row per logical row.
   The VDP shows every row twice (an H-interrupt steps plane B's vertical
   scroll, md.c), so on screen it is 128x96 with 1x2 pixels.
   Pixel (x, y) is a nibble of FB_COL(x)[4*y]: the high one for even x, the
   low one for odd x.  Wall, floor, ceiling and sky texels are stored once,
   doubled (colour * 0x11): a single column masks its nibble (0xF0 even x,
   0x0F odd x) and ORs it into a buffer that is cleared every frame; a column
   pair (or the half-detail view) writes the byte as is.  Sprites keep the
   SMS's parity copies and mask-replace.  Two buffers: one is drawn while the
   VInt DMAs the other. */
#define VIEW_BYTES 3072
extern unsigned char view_buf[2][VIEW_BYTES];
extern unsigned char *fb_cur;
extern unsigned char fb_idx;
#define FB_COL(x) (fb_cur + (unsigned short)((x) >> 3) * 192 + (((x) & 7) >> 1))
#define SPR_CLEAR 0xFF               /* transparent sprite texel */

extern unsigned char cell_fc[512], cell_w[256];
#define CELL_FP(i) cell_fc[2 * (i)]       /* floor: flat*4 + facing (1 KiB units)  */
#define CELL_CP(i) cell_fc[2 * (i) + 1]   /* ceiling: flat*4 + facing + 1, 0 = sky */
#define CELL_W cell_w      /* wall type+1 per visible cell, 0 = open         */
extern unsigned char map_ram_[MAP_CELLS];
#define map_ram map_ram_   /* MAP_W x MAP_W live map, index y*MAP_W + x       */
#define MAP_IDX(x, y) (((unsigned short)((y) & (MAP_W - 1)) << MAP_SHIFT) | ((x) & (MAP_W - 1)))

extern unsigned char r_cx, r_cy, r_f, r_pose, r_buf, flip_buf;

/* per screen column, from the ray walk (one block: src/kernels.s k_raywalk
   addresses it with fixed offsets) */
struct ColV {
    unsigned char W[VIEW_W], q[VIEW_W];
    unsigned short tex[VIEW_W];      /* wall column index ((type-1)*2+shade)*TEX_W + tc, TEX_NONE */
    unsigned short acc[VIEW_W], step[VIEW_W];
};
extern struct ColV colv;
#define col_W    colv.W
#define col_q    colv.q
#define col_tex  colv.tex
#define col_acc  colv.acc
#define col_step colv.step

void render_set_theme(unsigned char t);   /* the level's texture set + cell kinds */
extern const unsigned char *tex_sky, *tex_flat, *tex_wall;   /* the level's texture blob */
#define LVL_BITS     (MAP_CELLS / 8)       /* one bit per cell                */
extern unsigned char lvlstate[NLEVELS * 2 * LVL_BITS];
#define LVLSTATE     lvlstate
#define LVLSTATE_LEN (NLEVELS * 2 * LVL_BITS)
#define VISITED(l)   (lvlstate + (unsigned short)(l) * LVL_BITS)
#define OPENED(l)    (lvlstate + NLEVELS * LVL_BITS + (unsigned short)(l) * LVL_BITS)
void render_frame(void);             /* draws the view into the RAM framebuffer */

/* objects to draw this frame (world cells on the current level) */
#define MAX_VIS 16
extern unsigned char vis_n, vis_direct;
extern unsigned char vis_x[MAX_VIS], vis_y[MAX_VIS], vis_frame[MAX_VIS], vis_type[MAX_VIS];

#endif
