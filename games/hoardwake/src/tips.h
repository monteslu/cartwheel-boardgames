/* Hoardwake tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it. */
#ifndef HW_TIPS_H
#define HW_TIPS_H

#include "game.h"

void hw_tips_init(void);                       /* in init, after the game's own actions: adds look */
void hw_tips_draw(const hg_game *g, float dt); /* in the HUD's 2D pass, last, with no stage transform */

#endif
