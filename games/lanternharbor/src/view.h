/* Lantern Harbor: the harbour in 3D and the HUD over it. The view reads the match (game.h) and never changes it:
 * pieces follow the table as shown, each gliding in an arc to its new place and settling there; boats sail out
 * full and come back empty, the ferry brings the townsfolk, and the quay's lanterns light up as goods ship. */
#ifndef LANTERNHARBOR_VIEW_H
#define LANTERNHARBOR_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t);
void view_start(const mg_game *g);
void view_tick(const mg_game *g);
void view_frame(const mg_game *g, float alpha);
void view_hud(const mg_game *g);
/* the title screens' harbour (each frame while no match runs) */
void view_attract(void);
/* the How to play title page (in the shell's 2D pass, canvas units) */
void view_help_page(cw_vec2 canvas);
/* where things are on screen this frame, in canvas pixels (tests/lanternharbor-look.mjs measures contrast there):
 * LOOK_* rows of four ints each, -1 where the thing is not on the table */
enum { LOOK_BOARD, LOOK_PLATE, LOOK_BOAT, LOOK_BARREL, LOOK_PLOT, LOOK_FOLK, LOOK_PROMPT, LOOK_FERRY, LOOK_DECK, LOOK_HOLD, LOOK_CANVAS, LOOK_ROWS };
extern int view_look_px[LOOK_ROWS * 4];
/* each seat's board on screen (x, y, w, h in canvas pixels, a row a seat; zero for a missing seat), then the canvas's
 * width and height: the change badges keep off the boards (tests/look-overlaps.mjs) */
extern int view_board_px[BK_MAX_SEATS * 4 + 2];
/* how many quay lanterns are lit (tests) */
int view_lanterns_lit(void);

/* for the tooltips (tips.c): the table as drawn */
cw_vec2 view_project(t3_vec3 p);
const ly_table *view_layout(void);
int view_role_face(int role);   /* the bk_card faces (the close-ups) */
int view_plot_face(int kind);
int view_building_face(int b);
float view_boat_x(int boat);    /* a boat's sailing offset along x (0 moored) */
cw_rect view_plate(int seat);   /* a seat's plate on the HUD this frame */
cw_rect view_top_line(void);    /* the round's line at the top (w 0: not shown) */
#define VIEW_BOARD_TOP 0.16f
#define VIEW_SMALL_W 1.34f
#define VIEW_GRAND_W 2.84f
#define VIEW_ROLE_W 2.5f
#define VIEW_ROLE_H 1.7f
#define VIEW_MARKET_W 2.0f
#define VIEW_MARKET_GW 2.9f

#endif
