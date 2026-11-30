/* Sevenfold Vale view: the valley on the table, buildings, the path board, power actions, boons, option plaques
 * and the HUD (player panels with their power bowls, the round tiles, the focus panel). It reads the rules' state
 * and never decides anything. */
#ifndef SV_VIEW_H
#define SV_VIEW_H

#include "game.h"

#define SV_LINEUP 10 /* the building lineup (a test view): two rows of the five types */

typedef struct sv_view_stats {
  int32_t reshapes_shown, buildings_landed, ghost_shown, tokens_flown, cost_shown;
  /* grounding, over every building standing on its hex (landed) this frame: how many, and the largest gap in
   * micrometres between the model's lowest point (read back from the scene) and its hex's top */
  int32_t grounded_checked, ground_gap_um;
} sv_view_stats;

extern const uint32_t SV_SEAT_RGB[SV_MAX_PLAYERS];
extern const uint32_t SV_LAND_RGB[SV_LANDS + 1];
extern const uint32_t SV_PATH_RGB[SV_PATHS];

void sv_view_init(cw_tree *tree, cw_node world, cw_node cam, sv_game *g);
void sv_view_start(void);                 /* a new match: the board as the map starts */
void sv_view_update(float dt);            /* per frame, after the ticks */
void sv_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
extern float sv_seat_scale, sv_seat_cover; /* hud.c: the seat panels' content scale (1 at four seats) and their share of the screen */
void sv_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page, in a cw_r2d pass */
const sv_view_stats *sv_view_stats_get(void);
/* the building lineup (SEVENFOLDVALE_LINEUP, a test view): how many, and each one's hex, type and seat */
int sv_view_lineup(int *hex, int *kind, int *seat, int cap);

#endif
