// Lemonade v3 pixel kit (v53): decodes the indexed sprites of lemon_art3.h and draws them, plus cards / bars / lettering, with the SAME rules the art is made with
// (tools_lemon_v3/): ONE master palette, ONE outline rule (east/south cells ink, west/north cells ink2), ONE shading rule (west/north neighbour outside -> highlight,
// east/south outside -> shade). Everything is drawn on a logical grid where one art pixel = 2x2 screen pixels, into one 360x360 RGB565 canvas (or a 180x180 index scene).
#pragma once
#include "lemon_art3.h"
#include "lvgl.h"
#include <string.h>
#include <stdlib.h>

static uint16_t lp_p16[LP_NPAL];                 // master palette in the display's native RGB565 (swap-safe: built through lv_color_hex)
static lv_color_t *lp_cv = NULL;                 // the 360x360 canvas buffer all menu screens and the baked day scene are drawn into
static uint8_t lp_dec[18000];                    // decoded sprite (master palette indices, 0 = clear)
static uint8_t lp_g1[16384], lp_g2[16384];       // scratch grids for cards / lettering
static void lp_init() { for (int i = 0; i < LP_NPAL; i++) lp_p16[i] = lv_color_hex(LP_RGB[i]).full; }
static inline void lp_px16(int x, int y, uint16_t c) { if ((unsigned)x < 360u && (unsigned)y < 360u) lp_cv[y * 360 + x].full = c; }
static const uint8_t *lp_decode(const LpImg *im) {
  int w = im->w, h = im->h;
  if (im->bpp == 8) return im->px;
  const uint8_t *s = im->px; int st = (w + 1) / 2;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t b = s[y * st + (x >> 1)]; uint8_t v = (x & 1) ? (b & 15) : (b >> 4); lp_dec[y * w + x] = v ? im->pal[v - 1] : 0; }
  return lp_dec;
}
// ---- index scenes (180x180) ----
static void lp_blit_idx(uint8_t *dst, int dw, int dh, const LpImg *im, int X, int Y) {   // the anchor point of the sprite lands on (X, Y)
  const uint8_t *s = lp_decode(im); int x0 = X - im->ax, y0 = Y - im->ay;
  for (int j = 0; j < im->h; j++) { int y = y0 + j; if ((unsigned)y >= (unsigned)dh) continue;
    for (int i = 0; i < im->w; i++) { int x = x0 + i; uint8_t v = s[j * im->w + i]; if (v && (unsigned)x < (unsigned)dw) dst[y * dw + x] = v; } }
}
// ---- RGB canvas ----
static void lp_cell(int cx, int cy, uint16_t c) { int x = cx * 2, y = cy * 2; if ((unsigned)x > 358u || (unsigned)y > 358u) return; lv_color_t *p = &lp_cv[y * 360 + x]; p[0].full = c; p[1].full = c; p[360].full = c; p[361].full = c; }
static void lp_put_grid(const uint8_t *a, int w, int h, int x, int y, int k) {   // top-left screen px (snapped to the 2 px art grid), k = extra scale
  x = (x >> 1) << 1; y = (y >> 1) << 1; int n = 2 * k;
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { uint8_t v = a[j * w + i]; if (!v) continue; uint16_t c = lp_p16[v];
    for (int dy = 0; dy < n; dy++) for (int dx = 0; dx < n; dx++) lp_px16(x + i * n + dx, y + j * n + dy, c); }
}
enum { LPA_TL = 0, LPA_MM, LPA_TM, LPA_RM, LPA_LM };
static void lp_anchor(int *x, int *y, int w, int h, int k, int an) {
  int W = w * 2 * k, H = h * 2 * k;
  if (an == LPA_MM) { *x -= W / 2; *y -= H / 2; } else if (an == LPA_TM) *x -= W / 2; else if (an == LPA_RM) { *x -= W; *y -= H / 2; } else if (an == LPA_LM) *y -= H / 2;
}
static void lp_put(const LpImg *im, int x, int y, int k = 1, int an = LPA_TL) {   // place by the ORIGINAL (untrimmed) box, like the mock-ups
  lp_anchor(&x, &y, im->ow, im->oh, k, an); x = (x >> 1) << 1; y = (y >> 1) << 1;
  const uint8_t *s = lp_decode(im); int n = 2 * k, ox = -im->ax, oy = -im->ay;
  for (int j = 0; j < im->h; j++) for (int i = 0; i < im->w; i++) { uint8_t v = s[j * im->w + i]; if (!v) continue; uint16_t c = lp_p16[v];
    for (int dy = 0; dy < n; dy++) for (int dx = 0; dx < n; dx++) lp_px16(x + (ox + i) * n + dx, y + (oy + j) * n + dy, c); }
}
static void lp_rect(int x0, int y0, int x1, int y1, int pal) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) lp_px16(x, y, lp_p16[pal]); }   // [x0, x1) in screen px
static void lp_gingham(int a, int b, int sq = 8) {
  for (int y = 0; y < 360; y++) for (int x = 0; x < 360; x++) lp_cv[y * 360 + x].full = lp_p16[(((x / sq) + (y / sq)) & 1) == 0 ? a : b];
}
static void lp_bezel(int bx0 = 0, int by0 = 0, int bx1 = 360, int by1 = 360) {   // the round glass: a stepped pixel ring (wood / ink2 / ink) and neutral corners, on the 2 px grid
  for (int y = by0; y < by1; y++) for (int x = bx0; x < bx1; x++) {
    int cx = (x & ~1) + 1 - 180, cy = (y & ~1) + 1 - 180, d2 = cx * cx + cy * cy; uint16_t c;
    if (d2 < 168 * 168) continue; else if (d2 < 172 * 172) c = lp_p16[LPC_ink2]; else if (d2 < 176 * 176) c = lp_p16[LPC_wod]; else if (d2 < 180 * 180) c = lp_p16[LPC_ink]; else c = lv_color_hex(0xECEEF2).full;
    lp_cv[y * 360 + x].full = c; }
}
// ---- generic shaped grids ----
// inside-mask m (0/1, w x h) -> shaded grid (hi / base / sh) with the one shading rule; returns into out (w x h)
static void lp_shade(const uint8_t *m, int w, int h, LpRamp r, uint8_t *out) {
#define INN(X, Y) ((X) >= 0 && (X) < w && (Y) >= 0 && (Y) < h && m[(Y) * w + (X)])
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t v = 0;
    if (INN(x, y)) v = (!INN(x - 1, y) || !INN(x, y - 1)) ? r.hi : (!INN(x + 1, y) || !INN(x, y + 1)) ? r.sh : r.base; out[y * w + x] = v; }
#undef INN
}
// the one outline rule: g (w x h, non-zero = shape) -> o ((w+2) x (h+2))
static void lp_outline(const uint8_t *g, int w, int h, uint8_t *o) {
  int W = w + 2, H = h + 2;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int sx = x - 1, sy = y - 1; uint8_t v = (sx >= 0 && sx < w && sy >= 0 && sy < h) ? g[sy * w + sx] : 0;
    if (!v) {
#define GG(X, Y) (((X) >= 0 && (X) < w && (Y) >= 0 && (Y) < h) ? g[(Y) * w + (X)] != 0 : false)
      if (GG(sx - 1, sy) || GG(sx, sy - 1)) v = LPC_ink; else if (GG(sx + 1, sy) || GG(sx, sy + 1)) v = LPC_ink2;
#undef GG
    }
    o[y * W + x] = v; }
}
// notched, bevelled, outlined card; box in screen px (the outline sits OUTSIDE the box, like the mock-ups)
static void lp_card(int x0, int y0, int x1, int y1, LpRamp r, int notch = 2) {
  int w = (x1 - x0) / 2, h = (y1 - y0) / 2; if (w < 2 || h < 2 || (w + 2) * (h + 2) > 16000) return;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int ex = x < w - 1 - x ? x : w - 1 - x, ey = y < h - 1 - y ? y : h - 1 - y; lp_g2[y * w + x] = (ex + ey) >= notch; }
  lp_shade(lp_g2, w, h, r, lp_g1); lp_outline(lp_g1, w, h, lp_g2); lp_put_grid(lp_g2, w + 2, h + 2, x0 - 2, y0 - 2, 1);
}
static void lp_pill(int x0, int y0, int x1, int y1, LpRamp r) { lp_card(x0, y0, x1, y1, r, 3); }
static void lp_bar(int x0, int y0, int x1, int y1, float frac, LpRamp r, int back = LPC_gryH) {
  int w = (x1 - x0) / 2, h = (y1 - y0) / 2; if (w < 3 || h < 3) return; memset(lp_g1, LPC_gry, w * h);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) lp_g1[y * w + x] = LPC_gry;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) lp_g1[y * w + x] = (uint8_t)back;
  int fw = (int)((w - 2) * frac + 0.5f); if (fw > w - 2) fw = w - 2;
  if (fw > 0) for (int y = 1; y < h - 1; y++) for (int x = 1; x < 1 + fw; x++) lp_g1[y * w + x] = y == 1 ? r.hi : y == h - 2 ? r.sh : r.base;
  lp_outline(lp_g1, w, h, lp_g2); lp_put_grid(lp_g2, w + 2, h + 2, x0 - 2, y0 - 2, 1);
}
// ---- lettering ----
static const char *lp_glyph(const LpGlyph *t, int n, char c) { for (int i = 0; i < n; i++) if (t[i].c == c) return t[i].bits; return NULL; }
// 3x5 lettering (trimmed), shadow < 0 = none; ol = outline it. Writes to lp_g2 and returns its size.
static void lp_text35(const char *s, int col, int shadow, bool ol, int *ow, int *oh) {
  int n = (int)strlen(s), w = n * 4, h = 7; if (w * h > 8000) { n = 1000 / 4; w = n * 4; }
  memset(lp_g1, 0, w * h);
  for (int k = 0; k < n; k++) { char c = s[k]; if (c >= 'a' && c <= 'z') c -= 32; const char *b = lp_glyph(LP_F35, LP_NF35, c); if (!b) continue;
    for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (b[j * 3 + i] == 'X') { if (shadow >= 0) lp_g1[(j + 1) * w + k * 4 + i] = (uint8_t)shadow; lp_g1[j * w + k * 4 + i] = (uint8_t)col; } }
  int x0 = w, x1 = -1, y0 = h, y1 = -1; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (lp_g1[y * w + x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
  if (x1 < 0) { *ow = *oh = 1; lp_g2[0] = 0; return; }
  int tw = x1 - x0 + 1, th = y1 - y0 + 1; for (int y = 0; y < th; y++) memcpy(&lp_g2[y * tw], &lp_g1[(y + y0) * w + x0], tw);
  if (ol) { memcpy(lp_g1, lp_g2, tw * th); lp_outline(lp_g1, tw, th, lp_g2); tw += 2; th += 2; }
  *ow = tw; *oh = th;
}
static void lp_ptxt(const char *s, int x, int y, int col = LPC_white, int shadow = LPC_ink, int k = 1, int an = LPA_MM, bool ol = false) {
  int w, h; lp_text35(s, col, shadow, ol, &w, &h); lp_anchor(&x, &y, w, h, k, an); lp_put_grid(lp_g2, w, h, x, y, k);
}
// chunky 5x7 coin digits, 2 px strokes, shaded and outlined
static void lp_num(const char *s, int x, int y, LpRamp r, int k = 1, int an = LPA_MM) {
  int n = (int)strlen(s), w = n * 7 + 2, h = 10; if (w * h > 7000) return; memset(lp_g1, 0, w * h);
  for (int q = 0; q < n; q++) { const char *b = lp_glyph(LP_F57, LP_NF57, s[q]); if (!b) continue;
    for (int j = 0; j < 7; j++) for (int i = 0; i < 5; i++) if (b[j * 5 + i] == 'X') { lp_g1[j * w + q * 7 + i] = 1; if (q * 7 + i + 1 < w) lp_g1[j * w + q * 7 + i + 1] = 1; } }
  int x0 = w, x1 = -1, y0 = h, y1 = -1; for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) if (lp_g1[yy * w + xx]) { if (xx < x0) x0 = xx; if (xx > x1) x1 = xx; if (yy < y0) y0 = yy; if (yy > y1) y1 = yy; }
  if (x1 < 0) return; int tw = x1 - x0 + 1, th = y1 - y0 + 1; for (int yy = 0; yy < th; yy++) memcpy(&lp_g2[yy * tw], &lp_g1[(yy + y0) * w + x0], tw);
  lp_shade(lp_g2, tw, th, r, lp_g1); lp_outline(lp_g1, tw, th, lp_g2); tw += 2; th += 2; lp_anchor(&x, &y, tw, th, k, an); lp_put_grid(lp_g2, tw, th, x, y, k);
}

// sprite with n screen px per art cell (n = 2 is the normal scale, 1 for thumbnails): its anchor point lands on (X, Y)
static void lp_put_a(const LpImg *im, int X, int Y, int n = 2) {
  const uint8_t *s = lp_decode(im); int x0 = X - im->ax * n, y0 = Y - im->ay * n; if (n == 2) { x0 &= ~1; y0 &= ~1; }
  for (int j = 0; j < im->h; j++) for (int i = 0; i < im->w; i++) { uint8_t v = s[j * im->w + i]; if (!v) continue; uint16_t c = lp_p16[v];
    for (int dy = 0; dy < n; dy++) for (int dx = 0; dx < n; dx++) lp_px16(x0 + i * n + dx, y0 + j * n + dy, c); }
}
// centred in a box by its original size, n px per cell
static void lp_put_c(const LpImg *im, int cx, int cy, int n = 2) { lp_put_a(im, cx - im->ow * n / 2 + (im->ax) * n, cy - im->oh * n / 2 + im->ay * n, n); }
