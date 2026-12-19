/* Hoardwake: the table in 3D (burglars walking the tunnels, treasures carried, chests opened, the noise tray, the
 * dragon waking and its bag) and the HUD over it (the burglars with their wounds, gold, treasure and open hands, the
 * dragon's anger and bag, the deep row and the reserve, the focus panel for the thing under the cursor, this turn's
 * pools and the plates, the how-to-play card, the end). It reads the game; it never decides anything. */
#ifndef HG_VIEW_H
#define HG_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t, hg_game *g);
void view_start(const hg_game *g);
void view_update(const hg_game *g, float dt);
void view_accents(void);
void view_hud(const hg_game *g, float dt);
void view_help(const hg_game *g, cw_vec2 sz, bool close_prompt);
int view_moving(void);
/* for the tooltips (tips.c) */
int view_focus_words(const hg_game *g, const hg_target *t, char title[64], char sub[96], char body[220]); /* the focus panel's words; its icon */
const char *view_room_text(int room);      /* what a room is, in words */
/* seat p's panel (stage units, its reflowed shape at fewer seats), the size its words and cards are drawn at, and where
 * its open hand starts (cards 44 by 26 times k, 48 times k apart): tips.c names the same places */
void view_seat_panel(int players, int p, cw_rect *r, float *k, cw_vec2 *hand);
void view_paint_card(int card, cw_rect r); /* a card's face drawn big into r (canvas px) */

#endif
