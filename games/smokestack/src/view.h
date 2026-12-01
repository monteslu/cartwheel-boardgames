/* Smokestack view: the 3D valley on the table, track tiles, goods, trains, option plaques and job cards, the
 * HUD. It reads the rules' state and the match's haul events, and never decides anything. */
#ifndef RL_VIEW_H
#define RL_VIEW_H

#include "game.h"

typedef struct rl_view_stats {
  int32_t tiles_shown, tiles_landed, trains_run, trains_arrived, ghost_shown, route_shown, glow_peaks, sounds;
  /* the models: a city's buildings (mean over the map's cities: triangles, footprint in cm2, height in mm, screen
   * box in px2 at the table camera on a 1920x1080 view) and the locomotive's triangles */
  int32_t town_tris, town_cm2, town_mm, town_px, loco_tris;
  /* the smallest gap (mm, over the map's cities and towns) from a building to the plaza's edge, the goods row, the lanes
   * (not the station) and another building, a footprint's rectangle each; and the lowest building point against the
   * plaza (view.c town_clearance) */
  int32_t town_clear_mm[4], town_base_mm;
  /* per settlement that is a city (else -1s), for each of the ring's far left, far and far right corners: screen points
   * (1920x1080) of its plaza, the ring's inner edge line, the ring and its outer edge line, out from the centre through
   * that corner (ring_points; tests/smokestack-models.mjs reads the colours there) */
  int32_t ring_px[16 * 3 * 8];
} rl_view_stats;

void rl_view_init(cw_tree *tree, cw_node world, cw_node cam, rl_game *g);
void rl_view_start(void);                 /* a new match: the map, the board cleared */
void rl_view_update(float dt);            /* per frame, after the ticks */
void rl_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
extern float rl_seat_scale, rl_seat_cover; /* hud.c: the seat panels' content scale (1 at four seats) and their share of the screen */
void rl_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page (no close prompt), in a cw_r2d pass */
const rl_view_stats *rl_view_stats_get(void);

#endif
