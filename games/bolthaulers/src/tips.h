/* Bolt Haulers: the tooltips (boardkit bk_tip.h): every thing on the table and the HUD in words. See tips.c. */
#ifndef BH_TIPS_H
#define BH_TIPS_H

#include "boardkit/bk_tip.h"
#include "game.h"

/* what the view shows this frame (main.c fills it while it draws the HUD) */
typedef struct bh_tips_view {
  const bh_game *g;
  const bh_state *shown;            /* the table as shown (the view's replay of the log) */
  int players;
  bool busy;                        /* the view is catching up: nobody moves */
  int card;                         /* the route card on the table, -1 none */
  const char *const *names;         /* the seats' names */
  t3_vec3 token[BK_MAX_SEATS];      /* the haulers on the route strip */
  bool plaque_on[3], opt_on[BH_MAX_OPTS];
  t3_vec3 plaque[3], opt[BH_MAX_OPTS];
  cw_rect panel[BK_MAX_SEATS], credits[BK_MAX_SEATS], fig[BK_MAX_SEATS][5], key[5], round, focus, prompt; /* prompt: the prompt line, kept clear */
  bool key_on, round_on;
  cw_vec2 (*to_screen)(t3_vec3 p);
} bh_tips_view;

/* in init, after the game's actions: adds the look action (pad:west is the tile turn here) */
void tips_init(void);
/* each frame in the HUD's 2D pass, last: the regions, the keep-outs and the box (hidden while the results show) */
void tips_frame(const bh_tips_view *v, float dt);

#endif
