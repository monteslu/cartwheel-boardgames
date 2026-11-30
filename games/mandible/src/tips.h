/* Mandible tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it. */
#ifndef MANDIBLE_TIPS_H
#define MANDIBLE_TIPS_H

#include "cartwheel/render2d.h"
#include "match.h"

/* where things are on the canvas this frame (main.c works it out with its camera and HUD layout) */
typedef struct md_tips_view {
  float pick_px[2 * MAX_PICKS];          /* each pick's point */
  cw_rect piece_rect[SW_PIECES];         /* each placed piece */
  cw_rect tray_rect[2][SW_KINDS];        /* each side's tray stack of a kind */
  cw_rect panel[2], panel_tray[2][SW_KINDS], panel_pressure[2];
} md_tips_view;

void md_tips_init(const cw_action act[A_COUNT]); /* in init, after the game's actions: adds look */
void md_tips_draw(const sw_match *m, const md_tips_view *v, float dt); /* in the HUD's 2D pass, last */
void md_tips_hide(float dt);                     /* a card over the table */

#endif
