/* Kitamae view: the map on the table, towns, travellers, houses, province seals, cards and plaques, and the HUD. It
 * reads the rules' state and never decides anything. */
#ifndef KI_VIEW_H
#define KI_VIEW_H

#include "game.h"

typedef struct ki_view_stats {
  int32_t travellers_landed, houses_landed, cards_landed, seals_turned, ghost_shown, labels_drawn, label_overlaps, focus_shown;
} ki_view_stats;

void ki_view_init(cw_tree *tree, cw_node world, cw_node cam, ki_game *g);
void ki_view_start(void);                 /* a new match: the board cleared */
void ki_view_update(float dt);            /* per frame, after the ticks */
void ki_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
void ki_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page, in a cw_r2d pass */
const ki_view_stats *ki_view_stats_get(void);
cw_vec2 ki_view_screen(t3_vec3 p);       /* a world point on the canvas */
/* the tooltips (tips.c, boardkit/bk_tip.h): whatever the cursor is on or the pointer rests on, in words */
void ki_tips_init(void);                  /* in init, after the game's actions */
void ki_tips_frame(float dt, bool hide);  /* last in the HUD's 2D pass; hide: a menu, the rules card or the results over the table */

#endif
