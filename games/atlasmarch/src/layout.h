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
#define LY_CARD_W 0.92f
#define LY_CARD_H 1.3f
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
/* the hand in the open South Pacific, tipped toward the players: up to eight in two rows of four, big; more in two rows
 * of six at the cards' own size */
#define LY_CARD_BIG 1.36f /* (the scale of a card in the big rows) */
static inline float ly_card_scale(int n) { return n <= 8 ? LY_CARD_BIG : 1.0f; }
static inline t3_vec3 ly_card(int i, int n) {
  if (n <= 8) return (t3_vec3){ -11.05f + 1.42f * (float)(i % 4), LY_BOARD_Y + 0.03f, 2.6f + 1.95f * (float)(i / 4) };
  return (t3_vec3){ -11.2f + 1.0f * (float)(i % 6), LY_BOARD_Y + 0.03f, 2.95f + 1.45f * (float)(i / 6) };
}
/* the plaques: one row along the Southern Ocean, n of them centred under Africa and the Indian Ocean */
static inline t3_vec3 ly_button(int i, int n) {
  return (t3_vec3){ 2.8f + ((float)i - 0.5f * (float)(n - 1)) * (LY_BTN_W + 0.14f), LY_BOARD_Y + 0.06f, AM_BOARD_D * 0.5f - 0.52f };
}

#endif
