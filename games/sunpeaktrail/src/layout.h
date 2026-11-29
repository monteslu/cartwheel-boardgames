/* Sunpeak Trail: where things sit. The map in world units (y up, hex size 1, pointy top, the route running away
 * from the players toward -z), the HUD in canvas units (1280 x 720; the cursor's 2D targets use the same numbers). */
#ifndef SP_LAYOUT_H
#define SP_LAYOUT_H

#include "rules.h"
#include "three.h"

#define LY_CANVAS_W 1280.0f
#define LY_CANVAS_H 720.0f

/* the height of a hex's top by terrain */
static inline float ly_top(int kind) {
  switch (kind) {
  case SP_WATER: return 0.16f;
  case SP_VILLAGE: return 0.34f;
  case SP_RUBBLE: return 0.38f;
  case SP_CAMP: return 0.32f;
  case SP_MOUNTAIN: return 0.5f;
  case SP_CAVE: return 0.48f;
  case SP_GOAL: return 0.46f;
  default: return 0.36f;
  }
}
static inline t3_vec3 ly_hex(const sp_map *m, int h) { return (t3_vec3){ m->hex[h].x, ly_top(m->hex[h].kind), m->hex[h].z }; }
/* where a barrier lies: the middle of the border between its two pieces, at the hexes the step would cross */
t3_vec3 ly_barrier(const sp_map *m, int b);

/* the hand: cards along the bottom, centred under the map */
#define LY_HAND_CX 470.0f
#define LY_HAND_Y 566.0f
#define LY_CARD_W 106.0f
#define LY_CARD_H 146.0f
static inline float ly_hand_w(int n) { return n > 7 ? (LY_CARD_W + 8.0f) * 7.0f / (float)n - 8.0f : LY_CARD_W; }
static inline float ly_hand_x(int i, int n) {
  float w = ly_hand_w(n), gap = 8.0f, total = (float)n * w + (float)(n - 1) * gap;
  return LY_HAND_CX - total * 0.5f + (float)i * (w + gap);
}
/* the end-of-turn plates, right of the hand */
#define LY_PLATE_X 846.0f
#define LY_PLATE_W 140.0f
#define LY_PLATE_H 52.0f
#define LY_PLATE_Y0 574.0f
#define LY_PLATE_Y1 640.0f
/* the market: six places in two columns on the right, the reserve under it */
#define LY_MKT_X 1010.0f
#define LY_MKT_Y 92.0f
#define LY_MKT_W 124.0f
#define LY_MKT_H 118.0f
#define LY_MKT_GAP 10.0f
static inline float ly_mkt_x(int i) { return LY_MKT_X + (float)(i % 2) * (LY_MKT_W + LY_MKT_GAP); }
static inline float ly_mkt_y(int i) { return LY_MKT_Y + (float)(i / 2) * (LY_MKT_H + LY_MKT_GAP); }
#define LY_RES_Y 508.0f
#define LY_RES_H 30.0f
static inline float ly_res_x(int i) { return LY_MKT_X + (float)(i % 2) * (LY_MKT_W + LY_MKT_GAP); }
static inline float ly_res_y(int i) { return LY_RES_Y + (float)(i / 2) * (LY_RES_H + 4.0f); }

#endif
