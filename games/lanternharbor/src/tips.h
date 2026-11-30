/* Lantern Harbor: the tooltips (boardkit bk_tip.h): every thing on the table and the HUD in words. See tips.c. */
#ifndef LANTERNHARBOR_TIPS_H
#define LANTERNHARBOR_TIPS_H

#include "boardkit/bk_tip.h"
#include "game.h"

/* in init, after the game's actions: adds the look action */
void tips_init(const mg_game *g);
/* each frame in the HUD's 2D pass, last: the regions, the keep-out and the box (hidden under the how-to card and the
 * results) */
void tips_frame(const mg_game *g, float dt);

#endif
