/* Bolt Haulers: the table's layout and the faces the painter draws (view.c), shared by main.c. */
#ifndef BH_VIEW_H
#define BH_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "rules.h"

#define BH_CELL 0.6f      /* a frame cell, world units */
#define BH_TILE 0.56f     /* a tile's side */
#define BH_TILE_T 0.1f    /* a tile's thickness */
#define BH_TRACK 40       /* spaces on the route strip */
#define BH_FACE_CARD 100  /* + card id */
#define BH_FACE_PLAQUE 200 /* + plaque kind */
#define BH_FACE_DECK 300   /* the dock deck the table is */
#define BH_FACE_LANE 301   /* the route strip */
#define BH_FACE_STARS 302  /* the starfield beyond the dock */

t3_vec3 bh_board_pos(int players, int seat);
/* a hull board's scale: 1 at three and four seats; two seats' boards (the tiles on them, and the panel under each)
 * grow into the room the missing board used (bk_seat_areas), down to the screen's foot */
float bh_board_scale(int players, int seat);
/* two seats: each seat's panel stands beside its board's outer edge rather than under it */
bool bh_seat_panel_beside(int players);
t3_vec3 bh_cell_pos(int players, int seat, int cell);
t3_vec3 bh_yard_pos(int slot);
t3_vec3 bh_track_pos(int space);
t3_vec3 bh_card_pos(void);
t3_vec3 bh_opt_pos(int i, int n);
/* plaques above the board of the seat to move: 0 lock, 1 scrap, 2 turn */
t3_vec3 bh_plaque_pos(int players, int seat, int which);
float bh_yard_scale(void);

/* the painter: tile designs (0..BH_DESIGNS-1), route cards (BH_FACE_CARD + id), the card back (BK_FACE_BACK) */
void bh_paint(int face, cw_vec2 px, void *user);
cw_color bh_kind_color(int kind);
cw_color bh_good_color(int good);
const char *bh_kind_name(int kind);
/* a short line for a tile (the focus panel) */
void bh_tile_help(int design, char *buf, int cap);
/* the card's lines in plain words (the focus panel): up to 4 lines, returns the count */
int bh_card_help(int card, char lines[4][96]);
/* icons for the HUD (canvas units) */
void bh_icon(int which, cw_vec2 at, float size, cw_color c);
enum { BH_ICON_THRUST, BH_ICON_FIRE, BH_ICON_CREW, BH_ICON_CARGO, BH_ICON_CLAMP, BH_ICON_COIN, BH_ICON_DAYS, BH_ICON_CHARGE };

#endif
