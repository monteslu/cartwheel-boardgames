/* Cinder Run tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it. */
#ifndef CR_TIPS_H
#define CR_TIPS_H

#include "cartwheel/render2d.h"
#include "game.h"

void cr_tips_init(void);                    /* in init, after the game's own actions: adds look */
void cr_tips_draw(const cr_game *g, float dt); /* in the HUD's 2D pass, last */
void cr_tips_hide(float dt);                /* a card or the results over the table */
/* main.c: shared with the tooltips */
cw_rect cr_panel_rect(int team, int teams, cw_vec2 canvas);
void cr_car_icon(int kind, float x, float y, float w, cw_color body, cw_color dark);

#endif
