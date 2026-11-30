/* Atlas March view: the world map on the table, the armies, the hand of cards, the plaques, the dice and the HUD. It
 * reads the rules' state and the table's choices and never decides anything. */
#ifndef AM_VIEW_H
#define AM_VIEW_H

#include "game.h"

typedef struct am_view_stats {
  int32_t troops_landed, dice_thrown, takes_shown, ghost_shown, marches_shown, labels_drawn, label_overlaps;
  int32_t overlap_pair[2]; /* the first two regions whose name plates run into each other (-1) */
} am_view_stats;

void am_view_init(cw_tree *tree, cw_node world, cw_node cam, am_game *g);
void am_view_start(void);                 /* a new match: the board cleared */
void am_view_update(float dt);            /* per frame, after the ticks */
void am_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
void am_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page, in a cw_r2d pass */
const am_view_stats *am_view_stats_get(void);
cw_vec2 am_view_screen(t3_vec3 p);       /* a world point on the canvas */

#endif
