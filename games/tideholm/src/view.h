/* Tideholm view: the island on the table (land hexes, number tokens, harbours, the corsair), the pieces, the dice,
 * the plaques on the right and the HUD (each player's open hand, the focus band, the offer panel). It reads the rules'
 * state and never decides anything. */
#ifndef TH_VIEW_H
#define TH_VIEW_H

#include "game.h"

typedef struct th_view_stats {
  int32_t buildings_landed, ghost_shown, dice_thrown, cards_flown, cost_shown, offer_shown;
} th_view_stats;

extern const uint32_t TH_SEAT_RGB[TH_MAX_PLAYERS];
extern const uint32_t TH_RES_RGB[TH_RES];
extern const char *const *TH_SEAT_NAMES;

void th_view_init(cw_tree *tree, cw_node world, cw_node cam, th_game *g);
void th_view_start(void);                 /* a new match: the island as dealt */
void th_view_update(float dt);            /* per frame, after the ticks */
void th_view_hud(float dt, bool help);    /* inside a cw_r2d pass */
void th_view_help_page(cw_vec2 canvas);   /* the how-to-play card as the title page, in a cw_r2d pass */
const th_view_stats *th_view_stats_get(void);
void th_view_piece_check(float nudge, int32_t out[7]);
void th_view_ship_check(float nudge, int32_t out[4]);  /* ships at their places, riding the water (out: ships, place, float, pirate float) */ /* paths on their sides, buildings clear of tokens and paths */
int th_view_roof_points(int32_t *out, int cap);          /* roofs on the canvas: x, y, seat */

#endif
