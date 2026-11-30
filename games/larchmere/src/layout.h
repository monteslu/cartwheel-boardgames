/* Larchmere: where everything lies on the table (pure math, no engine calls).
 *
 * Table units on the x/z plane, y up; x right, z toward the bottom of the screen (the camera looks down from +z at
 * a small tilt). The middle column holds the season track, the six numbered stalls (each with its quay of crates),
 * the market and the dice tray; the estates lie left and right of it, two a side at most. An estate board: a name
 * strip along the top, the 34 hex spaces, and along the bottom the store (three hexes) and the cellar (a crate
 * place for each number). Hexes are pointy-topped, LY_HEX from the centre to a corner. */
#ifndef LARCHMERE_LAYOUT_H
#define LARCHMERE_LAYOUT_H

#include "rules.h"

#define LY_HEX 1.0f
#define LY_HEX_W 1.7320508f   /* a hex's width across its flats */
#define LY_BOARD_W 14.8f
#define LY_BOARD_H 11.8f
#define LY_PLATE_H 1.5f       /* the name strip */
#define LY_SIDE 6.6f          /* boards start this far from the middle */
#define LY_SEAT_EDGE 24.1f    /* how far out from the middle a grown board may reach and stay on screen (its near corner too) */
#define LY_TILE_R 0.9f        /* a tile's radius (a little inside its space) */

typedef struct ly_point { float x, z; } ly_point;

typedef struct ly_table {
  int players;
  ly_point board[BK_MAX_SEATS]; /* each board's top-left corner */
  float scale[BK_MAX_SEATS];    /* each board's size (and what lies on it) against four seats': fewer seats, bigger estates */
  float min_x, max_x, min_z, max_z;
} ly_table;

void ly_table_make(ly_table *t, int players);
ly_point ly_on_board(const ly_table *t, int seat, float x, float z);
ly_point ly_space(const ly_table *t, int seat, int space);
ly_point ly_store(const ly_table *t, int seat, int slot);
ly_point ly_cellar(const ly_table *t, int seat, int number0); /* number - 1 */
ly_point ly_workers(const ly_table *t, int seat);
ly_point ly_silver(const ly_table *t, int seat);
ly_point ly_plate(const ly_table *t, int seat);              /* the name strip's left end */
/* the middle column */
ly_point ly_stall(int depot);                                 /* a stall's centre */
ly_point ly_stall_slot(int depot, int slot);
ly_point ly_stall_badge(int depot);                           /* its number */
ly_point ly_quay(int depot);                                  /* its crates */
ly_point ly_market(int slot);
ly_point ly_die(int die);                                     /* the dice tray (die 2: the keep's free die) */
ly_point ly_sign(void);                                       /* end the turn, or leave an effect */
ly_point ly_track(void);                                      /* the season track's centre */

#endif
