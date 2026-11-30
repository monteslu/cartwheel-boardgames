/* Worsted view: the map on the table, the buildings, boats and trains, the markets, the price board, the player's
 * industry board, the hand, the plaques and the HUD. It reads the rules' state and never decides anything. */
#ifndef WO_VIEW_H
#define WO_VIEW_H

#include "game.h"

typedef struct wo_view_stats {
  int32_t buildings_landed, links_landed, ghost_shown, smoke_puffs, labels_drawn, label_overlaps, focus_shown, cards_shown;
} wo_view_stats;

void wo_view_init(cw_tree *tree, cw_node world, cw_node cam, wo_game *g);
void wo_view_start(void);                 /* a new match: the board cleared */
void wo_view_update(float dt);            /* per frame, after the ticks */
void wo_view_hud(float dt, bool help);    /* inside a cw_r2d pass */
void wo_view_help_page(cw_vec2 canvas);   /* the how-to-play card as the title page, in a cw_r2d pass */
const wo_view_stats *wo_view_stats_get(void);
cw_vec2 wo_view_screen(t3_vec3 p);        /* a world point on the canvas */

#endif
