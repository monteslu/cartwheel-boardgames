/* Lampline: tooltips (boardkit/bk_tip.h). The view records where it drew the HUD's things this frame (LL_TIPGEO);
 * tips.c says what each thing on the map, in the wing and on the HUD is, and draws the box last in the HUD pass. */
#ifndef LAMPLINE_TIPS_H
#define LAMPLINE_TIPS_H

#include "cartwheel/render2d.h"
#include "game.h"

#define LL_TIP_TICKETS 12
typedef struct ll_tipgeo {
  cw_rect top;                                   /* the map and the turn */
  cw_rect choice;                                /* the turn's words at the top: the person's key information */
  cw_rect city[LL_MAX_CITY];                    /* city dots and their labels */
  cw_rect seat[LL_MAX_P], pieces[LL_MAX_P];      /* each company's panel, its trains and stations line */
  cw_rect hand[LL_MAX_P][LL_NCOL];               /* the open hand: one small card per colour */
  cw_rect ticket[LL_MAX_P][LL_TIP_TICKETS];      /* the open tickets' lines (and "+n more") */
  int ticket_id[LL_MAX_P][LL_TIP_TICKETS];       /* the ticket on each line, -1 the "+n more" line */
  int nticket[LL_MAX_P];
  cw_rect tunnel[3];                             /* the tunnel's turned cards */
  int ntunnel;
} ll_tipgeo;
extern ll_tipgeo LL_TIPGEO;

/* plain words for what choosing a target does (the view's turn line) */
void view_target_words(const tg_game *g, const tg_target *t, char *buf, size_t cap);

void ll_tips_init(void);
/* last in the HUD pass; covered: a card over the table (the box goes) */
void ll_tips_draw(const tg_game *g, float dt, bool covered);

#endif
