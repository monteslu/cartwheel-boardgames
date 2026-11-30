/* Wealdmark: the landscape in 3D and the HUD over it. The view reads the match (never changes it): tiles drop into
 * place as they are laid, wardens step onto them and go home when their lane, town, chapel or meadow scores, the
 * HUD shows the choices, the prompts and the scores. */
#ifndef WEALDMARK_VIEW_H
#define WEALDMARK_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t);
/* a seat's colour (the HUD's and the wardens'; Wealdmark's own palette, see view.c) */
cw_color wm_seat_color(int seat);
/* the lineup (test switch WEALDMARK_LINEUP=<seat 1..4>, read by main.c): every tile kind in a block, that seat's warden
 * on each segment, at the table camera, in place of the match's view. Its debug fields (wealdmark.lineup_*) say where
 * each warden is on the canvas. Returns false when the switch is off */
bool view_lineup(float dt);
/* a new match on the table */
void view_start(const mg_game *g);
/* per rendered frame: follow the match, animate (dt seconds) */
void view_frame(const mg_game *g, float dt);
/* the HUD, inside a cw_r2d pass */
void view_hud(const mg_game *g, float dt);
extern float view_seat_scale, view_seat_cover; /* the seat plates' content scale (1 at four seats) and their share of the screen */
/* the title screens' table: a landscape half grown, the camera drifting over it */
void view_attract(float dt);
/* debug: tiles still dropping, a ghost shown, wardens standing in 3D */
int view_tiles_moving(void);
int view_ghosts_shown(void);
int view_wardens_shown(void);
/* the canvas point of a table point (tests tap there) */
cw_vec2 view_project(t3_vec3 p);
/* the How to play card as the title's page (no prompt line), inside the shell's 2D pass */
void view_help_page(cw_vec2 canvas);
/* the logic camera (game.c sets its pose each tick; the shown camera eases toward it) */
cw_node view_logic_camera(void);

/* for the tooltips (tips.c) */
const char *view_seg_name(int type);                       /* "Lane", "Town", "Meadow", "Chapel" */
void view_feature_words(const wm_feature *f, char *a, int na, char *b, int nb); /* what a feature is and is worth */
cw_rect view_plate_rect(int seat);                         /* a seat's plate across the top (canvas px) */
cw_rect view_next_rect(bool tile);                         /* the next-tile card, top right (with the tile or not) */
void view_tile_face(int kind, int rot, cw_rect r);          /* a tile's top drawn big (the close-up) */

/* tips.c: the tooltips (boardkit/bk_tip.h) */
void tips_init(void);                                       /* in init, after the game's actions */
void tips_draw(const mg_game *g, float dt);                 /* last in the HUD pass */

#endif
