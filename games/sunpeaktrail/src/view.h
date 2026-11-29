/* Sunpeak Trail: the map in 3D (the route's pieces, explorers, barriers, the reach of the card in hand, the ghost of a
 * move and its path) and the HUD over it (the explorers and their open hands, the market, the hand, the line that says
 * what the highlighted thing does, the how-to-play card, the end). It reads the game; it never decides anything. */
#ifndef SP_VIEW_H
#define SP_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t, tg_game *g);
void view_start(const tg_game *g);
void view_update(const tg_game *g, float dt);
void view_hud(const tg_game *g, float dt);
void view_help(const tg_game *g, cw_vec2 sz, bool close_prompt);
int view_moving(void);

#endif
