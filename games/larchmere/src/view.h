/* Larchmere: the estates in 3D and the HUD over them. The view reads the match (game.h) and never changes it: tiles
 * follow the table as shown, each one that moves gliding in an arc to its new place and settling there; the dice
 * tumble into the tray at the start of a turn, crates stack in the cellars and at the quays. */
#ifndef LARCHMERE_VIEW_H
#define LARCHMERE_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t);
void view_start(const mg_game *g);
void view_tick(const mg_game *g);
void view_frame(const mg_game *g, float alpha);
void view_hud(const mg_game *g);
/* the title screens' table (each frame while no match runs) */
void view_attract(void);
/* the How to play title page (in the shell's 2D pass, canvas units) */
void view_help_page(cw_vec2 canvas);
/* spaces the HUD marks as reachable now (tests) */
int view_marked(void);

#endif
