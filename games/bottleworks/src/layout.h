/* Bottleworks table layout: where every works, bay, crew spot, market tile, supply column, order tile and option
 * plate sits in the world (x east, z toward the players, y up). The cursor targets (game.c) and the view (view.c)
 * use the same numbers, so a CPU's cursor walk and a person's are the same on every host. */
#ifndef BW_LAYOUT_H
#define BW_LAYOUT_H

#include <stdbool.h>

#include "boardkit/bk_view.h"
#include "rules.h"
#include "three.h"

#define LY_TOP 0.1f       /* the table cloth's top */
#define LY_TILE 1.28f     /* a factory tile's edge */
#define LY_BAY 1.45f      /* bay pitch */
#define LY_WORKS_W 7.5f   /* one works, bays and the special column */
#define LY_WORKS_GAP 0.3f
#define LY_WORKS_Z 0.55f  /* the near edge of the floor's first row */
#define LY_MARKET_Z0 (-3.3f)
#define LY_MARKET_PITCH 1.42f
#define LY_MARKET_ROW 12
#define LY_MARKET_X (-3.2f)  /* the belt's middle */
#define LY_BELT_HALF 0.78f   /* the belt's half depth under one row of tiles */
#define LY_OPTS 10
#define LY_OPT_W 2.95f
#define LY_OPT_D 1.12f
#define LY_OPT_X0 7.2f       /* the option plates: three columns right of the market, filled row by row */
#define LY_OPT_Z0 (-4.45f)
#define LY_OPT_PITCH_X 3.05f
#define LY_OPT_PITCH_Z 1.27f
#define LY_SUPPLY_X0 (-8.4f)
#define LY_SUPPLY_PITCH 1.6f
#define LY_TOPROW_Z (-5.55f)
#define LY_ORDER_X0 1.4f
#define LY_ORDER_PITCH 1.6f
#define LY_GAUGE_X0 (-15.2f)

/* cursor targets */
enum {
  LY_T_ORDER0 = 0,                          /* drawn order tiles */
  LY_T_COL0 = LY_T_ORDER0 + BW_MAX_P,       /* supply columns */
  LY_T_MKT0 = LY_T_COL0 + BW_KINDS,         /* market tiles */
  LY_T_BAY0 = LY_T_MKT0 + BW_MARKET,        /* the bays of the seat to move */
  LY_T_KEPT0 = LY_T_BAY0 + BW_BAYS,         /* its kept tiles */
  LY_T_OPT0 = LY_T_KEPT0 + BW_KEEP,         /* option plates (bids, drop out, temps, plans, done, keep, enough) */
  LY_TARGETS = LY_T_OPT0 + LY_OPTS,
};

/* the works: a row along the near edge, LY_WORKS_D deep from LY_WORKS_Z0. At four seats the row fills the table's
 * width; with fewer seats each works (the bays, the tiles and crew on them, the canteen, the kept tiles and the order
 * tile) grows into the room the missing works used (bk_seat_areas), down to the band at the screen's foot. A works is
 * laid out in its own units (x from its left edge, z on the table) and placed by ly_in_works. */
#define LY_WORKS_Z0 (LY_WORKS_Z - 0.05f)
#define LY_WORKS_D 5.85f
#define LY_ROOM_W (4 * LY_WORKS_W + 3 * LY_WORKS_GAP)
#define LY_ROOM_D 6.9f /* to the band at the screen's foot, at the table camera */
typedef struct ly_works_t { float x0, s; } ly_works_t;
static inline ly_works_t ly_works(int players, int seat) {
  static ly_works_t cache[BW_MAX_P + 1][BW_MAX_P];
  static bool done[BW_MAX_P + 1];
  if (players < 1 || players > BW_MAX_P || seat < 0 || seat >= players) return (ly_works_t){ 0, 1 };
  if (!done[players]) {
    bk_seat_layout L = { .space = { -0.5f * LY_ROOM_W, LY_WORKS_Z0, LY_ROOM_W, LY_ROOM_D }, .w = LY_WORKS_W, .h = LY_WORKS_D, .gap = LY_WORKS_GAP,
                         .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 0 };
    bk_seat_area a[BW_MAX_P];
    bk_seat_areas(&L, players, a);
    for (int i = 0; i < players; i++) cache[players][i] = (ly_works_t){ a[i].r.x, a[i].scale };
    done[players] = true;
  }
  return cache[players][seat];
}
static inline float ly_works_s(int players, int seat) { return ly_works(players, seat).s; }
static inline float ly_works_x(int players, int seat) { return ly_works(players, seat).x0; }
/* a point of a works' own layout (x from its left edge, y up, z on the table) placed on the table */
static inline t3_vec3 ly_in_works(int players, int seat, t3_vec3 l) {
  ly_works_t w = ly_works(players, seat);
  return (t3_vec3){ w.x0 + l.x * w.s, l.y, LY_WORKS_Z0 + (l.z - LY_WORKS_Z0) * w.s };
}
static inline t3_vec3 ly_bay_l(int bay) {
  int col = bay < BW_FLOOR ? bay % 4 : 4, row = bay < BW_FLOOR ? bay / 4 : bay - BW_FLOOR;
  return (t3_vec3){ 0.78f + (float)col * LY_BAY + (col == 4 ? 0.1f : 0), LY_TOP, LY_WORKS_Z + 0.78f + (float)row * LY_BAY };
}
static inline t3_vec3 ly_bay(int players, int seat, int bay) { return ly_in_works(players, seat, ly_bay_l(bay)); }
/* the crew strip in front of the floor: free crew on the left, the canteen in the middle, kept tiles on the right */
static inline t3_vec3 ly_crew_spot(int players, int seat, int i) {
  return ly_in_works(players, seat, (t3_vec3){ 0.35f + 0.38f * (float)(i % 9), LY_TOP, LY_WORKS_Z + 5.25f + 0.05f * (float)(i / 9) });
}
static inline t3_vec3 ly_canteen_l(void) { return (t3_vec3){ 0.78f + 4 * LY_BAY + 0.1f, LY_TOP, LY_WORKS_Z + 0.78f + 2 * LY_BAY }; }
static inline t3_vec3 ly_canteen(int players, int seat) { return ly_in_works(players, seat, ly_canteen_l()); }
static inline t3_vec3 ly_kept(int players, int seat, int k) {
  return ly_in_works(players, seat, (t3_vec3){ 4.0f + 0.88f * (float)k, LY_TOP, LY_WORKS_Z + 5.35f });
}
/* the seat's order tile, at its works' back corner */
static inline t3_vec3 ly_badge(int players, int seat) { return ly_in_works(players, seat, (t3_vec3){ 6.72f, LY_TOP, LY_WORKS_Z + 5.35f }); }
static inline t3_vec3 ly_market(int slot) {
  int row = slot / LY_MARKET_ROW, col = slot % LY_MARKET_ROW;
  return (t3_vec3){ LY_MARKET_X - ((float)LY_MARKET_ROW - 1) * 0.5f * LY_MARKET_PITCH + (float)col * LY_MARKET_PITCH, LY_TOP, LY_MARKET_Z0 + (float)row * LY_MARKET_PITCH };
}
static inline t3_vec3 ly_column(int kind) { return (t3_vec3){ LY_SUPPLY_X0 + (float)kind * LY_SUPPLY_PITCH, LY_TOP, LY_TOPROW_Z }; }
static inline t3_vec3 ly_order(int slot) { return (t3_vec3){ LY_ORDER_X0 + (float)slot * LY_ORDER_PITCH, LY_TOP, LY_TOPROW_Z }; }
/* option plates fill rows of three, top down */
static inline t3_vec3 ly_option(int i, int n) {
  (void)n;
  return (t3_vec3){ LY_OPT_X0 + LY_OPT_PITCH_X * (float)(i % 3), LY_TOP + 0.05f, LY_OPT_Z0 + LY_OPT_PITCH_Z * (float)(i / 3) };
}
/* the power price track: 11 lamps */
static inline t3_vec3 ly_gauge(int price) { return (t3_vec3){ LY_GAUGE_X0 + 0.55f * (float)(price - 1), LY_TOP, LY_TOPROW_Z + 0.35f }; }

#endif
