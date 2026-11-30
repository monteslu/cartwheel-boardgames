/* Kitamae table layout: where towns, spots, seals, cards and plaques sit in the world (x east, z south, y up). The
 * board's painting (tools/make-textures.mjs, from data/map.json) and the cursor targets (game.c) use the same numbers
 * (map_data.h), so a CPU's cursor walk and a person's are the same on every host. */
#ifndef KI_LAYOUT_H
#define KI_LAYOUT_H

#include <math.h>

#include "rules.h"
#include "three.h"

#define LY_BOARD_W 22.0f
#define LY_BOARD_D 12.4f
#define LY_BOARD_Y 0.16f /* the board's top */
#define LY_HAND_MAX (KI_START_CARDS + KI_MARKET_CARDS) /* every card one player could ever hold */
#define LY_HAND_W 0.95f
#define LY_HAND_H 1.33f

/* plaques in the open sea east of Izu: end the turn, start building, take coins */
enum { LY_BTN_DONE, LY_BTN_BUILD, LY_BTN_COINS, LY_BTNS };
/* cursor targets */
enum {
  LY_T_HAND0 = 0,                            /* the cards of the hand, in ki_hand order */
  LY_T_MARKET0 = LY_T_HAND0 + LY_HAND_MAX,   /* the market's slots */
  LY_T_PILE0 = LY_T_MARKET0 + KI_MARKET,     /* each seat's discard pile (an Envoy's copy) */
  LY_T_LINK0 = LY_T_PILE0 + KI_MAX_P,        /* each road and lane's spot */
  LY_T_TRAV0 = LY_T_LINK0 + KI_NLINK,        /* the mover's six travellers */
  LY_T_TOWN0 = LY_T_TRAV0 + KI_TRAVELLERS,   /* a town (build) */
  LY_T_HIRE0 = LY_T_TOWN0 + KI_NTOWN,        /* a town's porter (2t) and boat (2t + 1) hire spots */
  LY_T_PROV0 = LY_T_HIRE0 + 2 * KI_NTOWN,    /* a province's seal */
  LY_T_TRADE0 = LY_T_PROV0 + KI_NPROV,       /* buy (2g) and sell (2g + 1) each good */
  LY_T_BTN0 = LY_T_TRADE0 + 2 * KI_GOODS,
  LY_TARGETS = LY_T_BTN0 + LY_BTNS,
};

static inline t3_vec3 ly_town(int t) { return (t3_vec3){ KI_TOWNS[t].x, LY_BOARD_Y, KI_TOWNS[t].z }; }
static inline t3_vec3 ly_spot(int l) { return (t3_vec3){ KI_LINKS[l].spot_x, LY_BOARD_Y, KI_LINKS[l].spot_z }; }
static inline t3_vec3 ly_prov(int p) { return (t3_vec3){ KI_PROVS[p].x, LY_BOARD_Y, KI_PROVS[p].z }; }
/* a house spot: four round each town (seat order) */
static inline t3_vec3 ly_house(int t, int seat) {
  float a = 0.7853982f + 1.5707963f * (float)seat;
  return (t3_vec3){ KI_TOWNS[t].x + cosf(a) * KI_HOUSE_R, LY_BOARD_Y, KI_TOWNS[t].z + sinf(a) * KI_HOUSE_R };
}
/* where a hire would stand: west of the town for a porter, east for a boat */
static inline t3_vec3 ly_hire(int t, int sea) { return (t3_vec3){ KI_TOWNS[t].x + (sea ? 0.62f : -0.62f), LY_BOARD_Y, KI_TOWNS[t].z }; }
/* a traveller waiting in a town: a small ring round its middle, by seat and kind */
static inline t3_vec3 ly_in_town(int t, int seat, int sea) {
  float a = 0.35f + 1.5707963f * (float)seat + (sea ? 0.6f : 0.0f);
  return (t3_vec3){ KI_TOWNS[t].x + cosf(a) * 0.5f, LY_BOARD_Y, KI_TOWNS[t].z + sinf(a) * 0.5f };
}
static inline t3_vec3 ly_market(int k) { return (t3_vec3){ KI_MARKET_X[k], LY_BOARD_Y + 0.03f, KI_MARKET_Z }; }
static inline t3_vec3 ly_pile(int seat) { return (t3_vec3){ KI_PILE_X[seat], LY_BOARD_Y + 0.03f, KI_PILE_Z }; }
/* the hand: rows in the hand area, as many to a row as fit, overlapping when there are more */
static inline t3_vec3 ly_hand(int i, int n) {
  const float x0 = KI_AREA_HAND[0] + 0.15f, x1 = KI_AREA_HAND[2] - 0.15f, z0 = KI_AREA_HAND[1] + 0.12f;
  int rows = n <= 12 ? 2 : n <= 27 ? 3 : 4, per = (n + rows - 1) / rows;
  if (per < 4) per = 4;
  int r = i / per, c = i % per;
  float step = (x1 - x0 - LY_HAND_W) / (float)(per - 1);
  if (step > LY_HAND_W + 0.1f) step = LY_HAND_W + 0.1f;
  float rowz = rows == 2 ? 1.5f : rows == 3 ? 1.0f : 0.68f;
  return (t3_vec3){ x0 + LY_HAND_W * 0.5f + step * (float)c, LY_BOARD_Y + 0.03f + 0.004f * (float)c, z0 + LY_HAND_H * 0.5f + rowz * (float)r };
}
/* the trade plaques: a column a good across the hand area, buy above and sell below */
#define LY_TRADE_W 1.18f
#define LY_TRADE_H 1.3f
static inline t3_vec3 ly_trade(int g, int sell) {
  float step = (KI_AREA_HAND[2] - KI_AREA_HAND[0] - 0.2f) / (float)KI_GOODS;
  return (t3_vec3){ KI_AREA_HAND[0] + 0.1f + step * ((float)g + 0.5f), LY_BOARD_Y + 0.05f, KI_AREA_HAND[1] + 0.12f + LY_TRADE_H * 0.5f + (sell ? LY_TRADE_H + 0.2f : 0.0f) };
}
static inline t3_vec3 ly_button(int i) {
  return (t3_vec3){ (KI_AREA_PLAQUES[0] + KI_AREA_PLAQUES[2]) * 0.5f, LY_BOARD_Y + 0.08f, KI_AREA_PLAQUES[1] + 0.6f + 1.2f * (float)i };
}

#endif
