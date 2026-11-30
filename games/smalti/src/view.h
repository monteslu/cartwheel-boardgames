/* Smalti: the table in 3D and the HUD over it. The view reads the match (game.h) and never changes it: tiles
 * follow the table as shown, each gliding in an arc to its new place and settling there. */
#ifndef SMALTI_VIEW_H
#define SMALTI_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t);
/* a new match (the layout and seat count change) */
void view_start(const mg_game *g);
/* once per tick, after mg_tick: tiles move, popups age, sounds play */
void view_tick(const mg_game *g);
/* before the frame draws: interpolate between ticks */
void view_frame(const mg_game *g, float alpha);
/* the 2D layer over the table: plates, popups, prompts, the how-to card, the results */
void view_hud(const mg_game *g);
/* the title's How to play page: the how-to card without its in-play prompt (bk_title) */
void view_help_page(cw_vec2 canvas);
/* the title screens' backdrop */
void view_backdrop(cw_vec2 canvas);
/* the title screens' table: the glass set out as a finished mosaic panel (call each frame while no match runs) */
void view_attract(void);
/* sounds: the shell's effects bus */
void view_sound_init(void);


/* for the tooltips (tips.c): the table as drawn */
typedef struct view_loose { int colour, src; t3_vec3 pos; } view_loose; /* a tile in a tray (src its tray) or the centre (MS_CENTRE) */
cw_vec2 view_project(t3_vec3 p);
const ly_table *view_layout(void);
cw_color view_glass(int colour);
cw_rect view_plate(int seat);   /* a seat's plate on the HUD this frame (view_hud sets it) */
t3_vec3 view_marker(void);      /* the gilded roundel */
int view_loose_tiles(view_loose *out, int cap);
#define VIEW_BOARD_TOP 0.22f
#define VIEW_TRAY_TOP 0.16f
#define VIEW_POOL_TOP 0.07f

#endif
