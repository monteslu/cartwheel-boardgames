/* Hoardwake: where things sit. The board in world units (y up; the gate at the top left, the depths toward the
 * players, +z), the HUD in stage units (1280 x 720; the cursor's 2D targets use the same numbers). */
#ifndef HG_LAYOUT_H
#define HG_LAYOUT_H

#include "rules.h"
#include "three.h"

#define LY_CANVAS_W 1280.0f
#define LY_CANVAS_H 720.0f

/* the board: grid units to world units; the gate near the players (+z), the depths away from them (-z) */
#define LY_GRID 1.62f
#define LY_ROOM_Y 0.115f /* the top of a room's floor (the board picture) */
#define LY_PROP_S 1.6f  /* props and pieces scale */
#define LY_PAWN_S 2.1f
static inline t3_vec3 ly_room(int r) {
  if (r == HW_OUTSIDE) return (t3_vec3){ (0.2f - 6.0f) * LY_GRID, LY_ROOM_Y, (4.0f + 0.7f) * LY_GRID };
  if (r < 0 || r >= HW_ROOMS) return (t3_vec3){ 0, 0, 0 };
  return (t3_vec3){ (HW_ROOM[r].gx - 6.0f) * LY_GRID, LY_ROOM_Y, (4.0f - HW_ROOM[r].gz) * LY_GRID };
}
/* the deep line runs across between grid rows 3.3 and 4.8 */
#define LY_DEEP_Z ((4.0f - 4.05f) * LY_GRID)
/* the board picture covers grid x -1.6..13.6 and z -1.7..9.3 (tools/make-textures.mjs) */
#define LY_BOARD_W (15.2f * LY_GRID)
#define LY_BOARD_D (11.0f * LY_GRID)
#define LY_BOARD_CZ ((4.0f - 3.8f) * LY_GRID)

/* the players, down the left */
#define LY_PL_X 8.0f
#define LY_PL_W 318.0f
#define LY_PL_Y 8.0f
#define LY_PL_H 112.0f
/* the dragon's panel under them */
#define LY_DR_Y 470.0f

/* the deep row: six cards in two columns on the right, the reserve under it, the focus panel at the bottom */
#define LY_ROW_X 962.0f
#define LY_ROW_Y 40.0f
#define LY_ROW_W 151.0f
#define LY_ROW_H 120.0f
#define LY_ROW_GAP 8.0f
static inline float ly_row_x(int i) { return LY_ROW_X + (float)(i % 2) * (LY_ROW_W + LY_ROW_GAP); }
static inline float ly_row_y(int i) { return LY_ROW_Y + (float)(i / 2) * (LY_ROW_H + LY_ROW_GAP); }
#define LY_RES_Y 452.0f
#define LY_RES_H 40.0f
static inline float ly_res_x(int i) { return LY_ROW_X + (float)(i % 2) * (LY_ROW_W + LY_ROW_GAP); }
static inline float ly_res_y(int i) { return LY_RES_Y + (float)(i / 2) * (LY_RES_H + 6.0f); }
#define LY_FOCUS_Y 552.0f

/* this turn's pools and the plates, along the bottom middle */
#define LY_POOL_X 344.0f
#define LY_POOL_Y 634.0f
#define LY_PLATE_X0 646.0f
#define LY_PLATE_W 148.0f
#define LY_PLATE_H 40.0f
#define LY_PLATE_Y0 620.0f
#define LY_PLATE_Y1 666.0f
static inline float ly_plate_x(int i) { return LY_PLATE_X0 + (float)(i % 2) * (LY_PLATE_W + 8.0f); }
static inline float ly_plate_y(int i) { return i / 2 ? LY_PLATE_Y1 : LY_PLATE_Y0; }
#define LY_LINE_Y 572.0f

#endif
