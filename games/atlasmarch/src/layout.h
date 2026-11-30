/* Atlas March table layout: where the regions' armies, the hand of cards and the plaques sit in the world (x east,
 * z south, y up). The board's painting (tools/make-textures.mjs) and the cursor targets (game.c) use the same numbers,
 * so a CPU's cursor walk and a person's are the same on every host. */
#ifndef AM_LAYOUT_H
#define AM_LAYOUT_H

#include "rules.h"
#include "three.h"

#define LY_BOARD_Y 0.16f /* the board's top */
#define LY_HAND 12       /* card places in the hand of the player to move */
#define LY_BTNS 7        /* plaque places in the row under the map */
#define LY_CARD_W 0.84f
#define LY_CARD_H 1.2f
#define LY_BTN_W 2.1f
#define LY_BTN_H 0.66f

/* cursor targets: every region's army, the hand's cards, the plaques */
enum {
  LY_T_REG0 = 0,
  LY_T_CARD0 = LY_T_REG0 + AM_NTERR,
  LY_T_BTN0 = LY_T_CARD0 + LY_HAND,
  LY_TARGETS = LY_T_BTN0 + LY_BTNS,
};

static inline t3_vec3 ly_region(int t) { return (t3_vec3){ AM_TERRS[t].x, LY_BOARD_Y, AM_TERRS[t].z }; }
/* the hand: two rows of six in the open South Pacific, tipped toward the players */
static inline t3_vec3 ly_card(int i) {
  return (t3_vec3){ -11.25f + 0.98f * (float)(i % 6), LY_BOARD_Y + 0.03f, 3.0f + 1.42f * (float)(i / 6) };
}
/* the plaques: one row along the Southern Ocean, n of them centred under Africa and the Indian Ocean */
static inline t3_vec3 ly_button(int i, int n) {
  return (t3_vec3){ 2.8f + ((float)i - 0.5f * (float)(n - 1)) * (LY_BTN_W + 0.14f), LY_BOARD_Y + 0.06f, AM_BOARD_D * 0.5f - 0.52f };
}

#endif
