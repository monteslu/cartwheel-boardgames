/* Cupola tooltips (tips.c, boardkit/bk_tip.h): every space, builder, choice plate, seat panel and gift in words,
 * whatever the pad cursor is on or the pointer rests on, and a gift's emblem big in the close look. */
#ifndef CUPOLA_TIPS_H
#define CUPOLA_TIPS_H

#include <stdbool.h>

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

/* in init, after the game's actions (adds the look action) */
void cu_tips_init(const cg_game *g);
/* last in the HUD's 2D pass; covered: the setup card, the rules card or the result over the terrace (the box goes) */
void cu_tips_draw(const cg_game *g, float dt, bool covered);

/* main.c gives the tooltips where the HUD drew things this frame, and its pictures */
cw_rect cupola_seat_rect(int seat);
cw_rect cupola_gift_panel_rect(void);  /* w 0: not shown */
cw_rect cupola_caption_rect(void);     /* the line under the seat panels saying what happens now (w 0: not shown) */
cw_rect cupola_plate_label_rect(int t); /* t T_SKIP..T_FIRST; w 0: not shown */
void cupola_gift_icon(int gift, cw_vec2 c, float r);
cw_color cupola_side_color(int side);
cw_tree *cupola_tree(void);

#endif
