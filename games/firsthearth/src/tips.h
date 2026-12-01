/* First Hearth: tooltips (boardkit/bk_tip.h). The view records where it drew the HUD's things this frame
 * (FH_TIPGEO); tips.c says what each place, card, building, piece and panel is, and draws the box last in the HUD
 * pass. */
#ifndef FIRSTHEARTH_TIPS_H
#define FIRSTHEARTH_TIPS_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

typedef struct fh_tipgeo {
  cw_rect seat[TR_MAX_P];            /* each village's panel along the top */
  cw_rect goods[TR_MAX_P][TR_NRES];  /* each mat's goods chips */
  cw_rect round;                     /* the round and cards-left line */
  cw_rect info;                      /* the turn's words in the middle (the person's key information) */
  cw_rect prompt;                    /* the prompt line at the foot */
} fh_tipgeo;
extern fh_tipgeo FH_TIPGEO;

/* the table's pieces as drawn now (view.c): a lore card's and a building's node */
cw_node view_card_node(int card);
cw_node view_hut_node(int building);
/* an option plate's words (view.c) */
void view_option_words(const tr_state *s, bk_move m, char *buf, size_t cap);

void fh_tips_init(void);
/* last in the HUD pass; covered: a card over the table (the box goes) */
void fh_tips_draw(const tg_game *g, float dt, bool covered);

#endif
