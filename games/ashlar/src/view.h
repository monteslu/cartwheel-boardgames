/* Ashlar view: the table, the cards, the wonders, coins and plaques, and the HUD. It reads the rules' state and never
 * decides anything. */
#ifndef AS_VIEW_H
#define AS_VIEW_H

#include "game.h"

typedef struct as_view_stats {
  int32_t cards_landed, stages_landed, ghost_shown, coins_flown, battles_shown, age_banners;
  int32_t lifted_px_w, small_px_w; /* the width on screen of a card in the lifted hand and in seat 0's city, canvas px */
  int32_t seat_scale[AS_MAX_P];     /* each seat's tableau scale (x1000; 0: no seat) */
  int32_t seat_cover;               /* the share of the screen the seats' mats cover (per mille) */
} as_view_stats;

void as_view_init(cw_tree *tree, cw_node world, cw_node cam, as_game *g);
void as_view_start(void);
void as_view_update(float dt);
void as_view_hud(float dt, bool help);
void as_view_help_page(cw_vec2 canvas);
const as_view_stats *as_view_stats_get(void);
cw_vec2 as_view_screen(t3_vec3 p);

#endif
