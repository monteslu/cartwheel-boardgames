/* Lampline: the map table by day in 3D (the painted board, trains that drop onto their routes, stations, the
 * market's cards, the deck and the ticket pile) and the HUD over it. It reads the game's table state and beats; it
 * never decides anything. */
#ifndef LAMPLINE_VIEW_H
#define LAMPLINE_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t);
void view_start(const tg_game *g);
void view_update(const tg_game *g, float dt);
/* in a cw_r2d pass: the HUD (companies and their open hands and tickets, the choice, the how-to-play card, the end) */
void view_hud(const tg_game *g, float dt);
/* in a cw_r2d pass: the how-to-play card on a canvas of size sz; close_prompt: the in-play "close" line */
void view_help(const tg_game *g, cw_vec2 sz, bool close_prompt);
cw_vec2 view_to_screen(t3_vec3 p);
int view_moving(void);

#endif
