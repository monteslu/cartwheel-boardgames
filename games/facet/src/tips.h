/* Facet: tooltips (boardkit/bk_tip.h). tips.c says what every thing on the table and the HUD is; main.c hands it the
 * view's state each frame (where things are drawn now) and calls it last in the HUD pass. */
#ifndef FACET_TIPS_H
#define FACET_TIPS_H

#include <stdbool.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/render2d.h"
#include "game.h"

typedef struct fc_tipview {
  gm_game *g;
  const bk_seat *seats;             /* the lobby's seats (person or CPU, level) */
  cw_vec2 (*screen)(t3_vec3 p);     /* the table to canvas px */
  const char *(*seat_name)(int s);  /* "Player 1", "Guild 2 (Normal)" */
  const t3_vec3 *card_pos;          /* each card where it is drawn now, and its scale */
  const float *card_scale;
  const t3_vec3 *patron_pos;
  const float *patron_scale;
  const float *plaque_k;            /* the plaques' glow 0..1 (lit from 0.3) */
  cw_rect info;                     /* the card panel at the top (w 0: not up): the person's key information */
  cw_rect seat_bar[BK_MAX_SEATS];   /* each mat's name bar */
  cw_rect row[BK_MAX_SEATS][3];     /* each mat's row labels, by what the row counts: 0 cards, 1 stones, 2 buys */
  cw_rect prompt;                   /* the prompt line at the foot */
} fc_tipview;

void fc_tips_init(cw_font font);
/* in the HUD's 2D pass, last; covered: the table is under a card or the results (the box goes) */
void fc_tips_draw(const fc_tipview *v, float dt, bool covered);

#endif
