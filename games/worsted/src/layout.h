/* Worsted table layout: where the board's spaces, lines and markets, the price board, the player's industry board, the
 * plaques and the hand sit in the world (x east, z south, y up). The board's painting (tools/make-textures.mjs) and the
 * cursor targets (game.c) use the same numbers, so a CPU's cursor walk and a person's are the same on every host. */
#ifndef WO_LAYOUT_H
#define WO_LAYOUT_H

#include <math.h>

#include "rules.h"
#include "three.h"

#define LY_BOARD_W 16.4f
#define LY_BOARD_D 12.4f
#define LY_BOARD_Y 0.16f /* the board's top */
#define LY_SLOT 0.62f

/* the plaques: take a loan, scout for wild cards, pass, done (stop selling, developing or laying railways) */
enum { LY_BTN_LOAN, LY_BTN_SCOUT, LY_BTN_PASS, LY_BTN_DONE, LY_BTNS };
#define LY_HAND_SLOTS 8
/* cursor targets: a build per space and industry (two industries share a space: two halves), a sale per space, a line,
 * a market space (where a sale goes), the six industries of the player's board, a card per kind, the plaques */
enum {
  LY_T_BUILD0 = 0,
  LY_T_SELL0 = LY_T_BUILD0 + WO_NSLOT * 2,
  LY_T_LINK0 = LY_T_SELL0 + WO_NSLOT,
  LY_T_MKT0 = LY_T_LINK0 + WO_NLINE,
  LY_T_MAT0 = LY_T_MKT0 + WO_NMSLOT,
  LY_T_CARD0 = LY_T_MAT0 + WO_NIND,
  LY_T_BTN0 = LY_T_CARD0 + WO_NCARD,
  LY_TARGETS = LY_T_BTN0 + LY_BTNS,
};

/* the right-hand column: the price board, the player's industry board, the plaques */
#define LY_COL_X 11.35f
#define LY_PRICE_Z (-4.55f)
#define LY_MAT_Z (-0.85f)
#define LY_BTN_Z 1.55f
/* the hand along the front edge */
#define LY_HAND_Z 7.75f
#define LY_CARD_W 1.8f
#define LY_CARD_H 2.36f

static inline t3_vec3 ly_slot(int k) { return (t3_vec3){ WO_SLOT_X[k], LY_BOARD_Y, WO_SLOT_Z[k] }; }
static inline t3_vec3 ly_place(int p) { return (t3_vec3){ WO_PLACES[p].x, LY_BOARD_Y, WO_PLACES[p].z }; }
static inline bool ly_dual(int k) { return (WO_SLOT_MASK[k] & (WO_SLOT_MASK[k] - 1)) != 0; }
/* which half of a shared space an industry takes: the lower industry the left */
static inline int ly_half(int k, int ind) {
  if (!ly_dual(k)) return 0;
  return (WO_SLOT_MASK[k] & ((1 << ind) - 1)) ? 1 : 0;
}
static inline t3_vec3 ly_build(int k, int ind, bool occupied) {
  t3_vec3 p = ly_slot(k);
  if (ly_dual(k)) p.x += ly_half(k, ind) ? 0.155f : -0.155f;
  if (occupied) p.z += 0.2f;
  return p;
}
static inline t3_vec3 ly_line(int l) { return (t3_vec3){ WO_LINES[l].mx, LY_BOARD_Y, WO_LINES[l].mz }; }
static inline t3_vec3 ly_mslot(int m) { return (t3_vec3){ WO_MSLOT_X[m], LY_BOARD_Y, WO_MSLOT_Z[m] }; }
/* the player's industry board: two rows of three */
static inline t3_vec3 ly_mat(int i) { return (t3_vec3){ LY_COL_X - 1.5f + 1.5f * (float)(i % 3), LY_BOARD_Y, LY_MAT_Z - 0.9f + 1.8f * (float)(i / 3) }; }
static inline t3_vec3 ly_button(int i) { return (t3_vec3){ LY_COL_X - 1.15f + 2.3f * (float)(i % 2), LY_BOARD_Y + 0.1f, LY_BTN_Z + 0.5f + 1.05f * (float)(i / 2) }; }
static inline t3_vec3 ly_hand(int j) { return (t3_vec3){ -5.3f + 2.0f * (float)j, LY_BOARD_Y + 0.05f, LY_HAND_Z }; }
/* the price board's spaces, cheapest first (two a price): coal 1..7 on the top two rows, iron 1..5 below */
static inline t3_vec3 ly_coal(int j) { return (t3_vec3){ LY_COL_X - 1.8f + 0.6f * (float)(j / 2), LY_BOARD_Y + 0.05f, LY_PRICE_Z - 0.85f + 0.42f * (float)(j % 2) }; }
static inline t3_vec3 ly_iron(int j) { return (t3_vec3){ LY_COL_X - 1.8f + 0.6f * (float)(j / 2), LY_BOARD_Y + 0.05f, LY_PRICE_Z + 0.65f + 0.42f * (float)(j % 2) }; }

#endif
