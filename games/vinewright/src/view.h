/* Vinewright: the table in 3D and the HUD over it. The view reads the match (game.h) and never changes it: pieces
 * follow the table as shown, each gliding to its new place and settling there; vines grow in the fields and turn
 * with the seasons (fresh leaves in spring, green fruit in summer, ripe bunches and gold leaves in fall, bare canes
 * on frosted soil in winter), and the light turns with them. */
#ifndef VINEWRIGHT_VIEW_H
#define VINEWRIGHT_VIEW_H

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
/* the season the light shows (0..3, tests) */
int view_season(void);

#endif
