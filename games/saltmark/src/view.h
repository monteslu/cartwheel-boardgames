/* Saltmark view: the sea chart on the table, the towns, traders, offices, claim seals and plaques, and the HUD. It
 * reads the rules' state and never decides anything. */
#ifndef SM_VIEW_H
#define SM_VIEW_H

#include "game.h"

typedef struct sm_view_stats {
  int32_t traders_landed, offices_landed, claims_shown, ghost_shown, pushes_shown, labels_drawn, label_overlaps;
} sm_view_stats;

void sm_view_init(cw_tree *tree, cw_node world, cw_node cam, sm_game *g);
void sm_view_start(void);                 /* a new match: the board cleared */
void sm_view_update(float dt);            /* per frame, after the ticks */
void sm_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
extern float sm_seat_scale, sm_seat_cover; /* hud.c: the seat panels' content scale (1 at four seats) and their share of the screen */
void sm_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page, in a cw_r2d pass */
const sm_view_stats *sm_view_stats_get(void);
cw_vec2 sm_view_screen(t3_vec3 p);       /* a world point on the canvas */

#endif
