/* Fever Line: tooltips (boardkit/bk_tip.h). The view records where it drew the HUD's things this frame
 * (FV_TIPGEO); tips.c says what each city, agent, track, deck, card and panel is, and draws the box last in the HUD
 * pass. */
#ifndef FEVERLINE_TIPS_H
#define FEVERLINE_TIPS_H

#include "cartwheel/render2d.h"
#include "game.h"

#define FV_TIP_HAND 10
typedef struct fv_tipgeo {
  cw_rect outbreaks, rate, fever[FV_NCOL], deck; /* the top bar's panels */
  cw_rect agent[FV_MAX_R];                       /* each agent's panel along the bottom */
  cw_rect hand[FV_MAX_R][FV_TIP_HAND];           /* the city cards' tags in each hand */
  int hand_city[FV_MAX_R][FV_TIP_HAND], nhand[FV_MAX_R];
  cw_rect choice;                                /* the line under the map: whose move, the target's words, the buttons */
  cw_rect stack[FV_NCITY * FV_NCOL];              /* each stack of cubes on the map with its count badge (the tooltip keeps off) */
  int nstack;
} fv_tipgeo;
extern fv_tipgeo FV_TIPGEO;

/* the discard piles' top cards as card faces (view.c): which 0 the city cards, 1 the fever cards; -1 empty */
int view_discard_face(int which);
/* a city card's face (view.c) */
int view_card_face(int city);

void fv_tips_init(void);
/* last in the HUD pass; covered: a card over the table (the box goes) */
void fv_tips_draw(const tg_game *g, float dt, bool covered);

#endif
