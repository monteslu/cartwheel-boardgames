/* Ashlar's table layout: where each seat's wonder, city and hand lie, the lifted hand of the seat choosing, the three
 * action plaques and the discard pile. One unit is about 10 cm. Every seat faces the one shared camera.
 *
 * Seats sit in quarters of the table in turn order round it: seat 0 near left, 1 far left, 2 far right, 3 near right
 * (with three players the near right quarter holds the decks). Seat p's left neighbour is p + 1. */
#ifndef AS_LAYOUT_H
#define AS_LAYOUT_H

#include <stdbool.h>

#include "cartwheel/render3d.h"
#include "rules.h"

#define LY_CARD_W 0.96f /* a card in a city */
#define LY_CARD_H 1.34f
#define LY_HAND_SCALE 1.3f /* a waiting hand's cards, a little larger */
#define LY_BIG_W 1.62f /* a card in the lifted hand */
#define LY_BIG_H (LY_BIG_W * LY_CARD_H / LY_CARD_W)
#define LY_STRIP 0.57f /* how much of a card shows under the next in a city column: its band */
#define LY_CARD_T 0.014f
#define LY_COL 1.02f /* city columns apart */

enum { LY_T_HAND0 = 0, LY_T_BUILD = AS_HAND, LY_T_STAGE, LY_T_SELL, LY_TARGETS };

static inline bool ly_far(int seat) { return seat == 1 || seat == 2; }
static inline bool ly_west(int seat) { return seat == 0 || seat == 1; }
/* a seat's quarter: its centre */
static inline t3_vec3 ly_seat(int seat) { return (t3_vec3){ ly_west(seat) ? -6.8f : 6.8f, 0, ly_far(seat) ? -3.7f : 3.0f }; }
/* the wonder's plinth, on the outer side of the quarter */
static inline t3_vec3 ly_wonder(int seat) {
  t3_vec3 c = ly_seat(seat);
  return (t3_vec3){ c.x + (ly_west(seat) ? -4.15f : 4.15f), 0, c.z + (ly_far(seat) ? -0.3f : -0.6f) };
}
/* the k-th card of a kind's column in a seat's city (k 0 the oldest, at the top; each next one covers it to its band) */
static inline t3_vec3 ly_city(int seat, int kind, int k) {
  t3_vec3 c = ly_seat(seat);
  float x0 = c.x + (ly_west(seat) ? -2.2f : -2.2f - 6.0f * LY_COL + 4.4f);
  return (t3_vec3){ x0 + (float)kind * LY_COL, 0.012f + 0.004f * (float)k, c.z + (ly_far(seat) ? -1.0f : -2.4f) + (float)k * LY_STRIP };
}
/* a seat's hand while it waits: a row along the quarter's outer edge (the far edge for the far seats), toward the middle */
static inline t3_vec3 ly_hand(int seat, int i, int n) {
  t3_vec3 c = ly_seat(seat);
  float mid = c.x + (ly_west(seat) ? 3.0f : -3.0f), step = LY_CARD_W * LY_HAND_SCALE + 0.08f;
  return (t3_vec3){ mid + ((float)i - (float)(n - 1) * 0.5f) * step, 0.012f, c.z + (ly_far(seat) ? -2.75f : 2.45f) };
}
/* the hand of the seat choosing, lifted toward the camera in the middle of the table */
static inline t3_vec3 ly_lifted(int i, int n) {
  float step = LY_BIG_W + 0.12f;
  return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * step, 3.0f, 0.7f };
}
/* the card chosen, lifted higher while its action is chosen, and the three plaques under it */
/* (in a row: the card on the left, then build, raise and sell; the rest of the hand drops back behind) */
static inline t3_vec3 ly_chosen(void) { return (t3_vec3){ -3.75f, 3.0f, 0.7f }; }
static inline t3_vec3 ly_plaque(int i) { return (t3_vec3){ -1.35f + (float)i * 2.4f, 3.0f, 0.95f }; }
static inline t3_vec3 ly_backed(int i, int n) { return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * 1.25f, 1.1f, -1.0f }; }
#define LY_PLAQUE_W 2.2f
#define LY_PLAQUE_H 0.86f
/* the discard pile (face up, a little untidy) */
static inline t3_vec3 ly_discard(int k) { return (t3_vec3){ 0.03f * (float)(k % 5) - 0.06f, 0.012f + 0.004f * (float)k, -2.7f + 0.03f * (float)(k % 3) }; }
#endif
