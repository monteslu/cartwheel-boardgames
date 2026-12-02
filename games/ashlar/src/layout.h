/* Ashlar's table layout: where each seat's wonder, city and hand lie, the lifted hand of the seat choosing, the three
 * action plaques and the discard pile. One unit is about 10 cm. Every seat faces the one shared camera.
 *
 * Four seats sit in quarters of the table in turn order round it: seat 0 near left, 1 far left, 2 far right, 3 near right
 * (seat p's left neighbour is p + 1). Fewer seats take the room the missing ones used (ly_arrange, bk_seat_areas): at
 * three seats, and at two (the neutral city is the third), one seat has the whole near side in a wide tableau (its hand
 * beside its city instead of below it) and the two far seats grow into the far side, each round the discard pile. The
 * near seat is the person at the pad when one plays (the seats keep their order round the table), so the person's
 * tableau is the biggest; at two players the neutral city's is the smallest. Each seat's tableau is a frame: a centre,
 * a scale (cards, coins and the wonder on it scale with it) and which corner of the table it sits in. */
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
#define LY_STRIP 0.62f /* how much of a card shows under the next in a city column: its band (hud.c, 0.46 of its depth) */
#define LY_CARD_T 0.014f
#define LY_COL 1.02f /* city columns apart */

enum { LY_T_HAND0 = 0, LY_T_BUILD = AS_HAND_CAP, LY_T_STAGE, LY_T_SELL, LY_TARGETS };

/* a seat's tableau: its centre, its scale, its corner (far: the far side, west: the left half; a wide tableau holds
 * the whole near side) */
typedef struct ly_frame { float x, z, s; bool far, west, wide, in; } ly_frame;
extern ly_frame LY_F[AS_MAX_P]; /* view.c, set by ly_arrange */
#define LY_MAT_HW 5.95f /* a quarter's mat at scale 1: half its width and depth */
#define LY_MAT_HD 2.95f
#define LY_WIDE_HW 9.4f /* a wide tableau's mat at scale 1 */
#define LY_WIDE_HD 2.45f
/* lay the seats out for this table (call at a match's start): near_seat is the seat given the near side at three or
 * fewer seats (the person at the pad) */
void ly_arrange(const as_state *s, int near_seat);

static inline bool ly_far(int seat) { return LY_F[seat].far; }
static inline bool ly_west(int seat) { return LY_F[seat].west; }
static inline float ly_s(int seat) { return LY_F[seat].s; }
static inline t3_vec3 ly_at(int seat, float dx, float dz) { const ly_frame *f = &LY_F[seat]; return (t3_vec3){ f->x + dx * f->s, 0, f->z + dz * f->s }; }
/* a seat's centre */
static inline t3_vec3 ly_seat(int seat) { return ly_at(seat, 0, 0); }
/* its mat: centre and half size */
static inline t3_vec3 ly_mat(int seat) { return LY_F[seat].wide ? ly_at(seat, 0, 0) : ly_at(seat, 0, -0.15f); }
static inline float ly_mat_hw(int seat) { return (LY_F[seat].wide ? LY_WIDE_HW : LY_MAT_HW) * LY_F[seat].s; }
static inline float ly_mat_hd(int seat) { return (LY_F[seat].wide ? LY_WIDE_HD : LY_MAT_HD) * LY_F[seat].s; }
/* the wonder's plinth, on the outer side of the quarter (the left end of a wide tableau) */
static inline t3_vec3 ly_wonder(int seat) {
  if (LY_F[seat].wide) return ly_at(seat, -7.75f, -0.55f);
  return ly_at(seat, ly_west(seat) ? -4.15f : 4.15f, ly_far(seat) ? -0.3f : -0.6f);
}
/* a quarter's city cards are drawn LY_CITY times LY_CARD_W, so the icons on their bands read from across the room; the
 * city keeps its old edges on the mat (the side away from the wonder, the top), so it grows toward the wonder and down */
#define LY_CITY 1.2f
static inline float ly_city_scale(int seat) { return (LY_F[seat].wide ? 1.0f : LY_CITY) * LY_F[seat].s; }
/* the k-th of n cards in a kind's column in a seat's city (k 0 the oldest, at the top; each next one covers it to its
 * band; a column too long for the room above the waiting hand, or the mat's foot, closes up) */
static inline t3_vec3 ly_city(int seat, int kind, int k, int n) {
  t3_vec3 p;
  if (LY_F[seat].wide) p = ly_at(seat, -4.95f + (float)kind * LY_COL, -1.15f + (float)k * LY_STRIP);
  else {
    const float c = LY_CITY, col = LY_COL * c, hw = LY_CARD_W * 0.5f * c, hh = LY_CARD_H * 0.5f * c;
    float x0 = ly_west(seat) ? -2.68f + hw : 2.68f - hw - 6.0f * col;
    float top = ly_far(seat) ? -1.67f : -3.07f;          /* the first card's top edge */
    float room = (ly_far(seat) ? 2.8f : 1.48f) - top;   /* to the mat's foot (far), or the waiting hand (near) */
    float strip = LY_STRIP * c;
    if (n > 1 && (float)(n - 1) * strip + 2.0f * hh > room) strip = fmaxf((room - 2.0f * hh) / (float)(n - 1), 0.25f * c);
    p = ly_at(seat, x0 + (float)kind * col, top + hh + (float)k * strip);
  }
  p.y = 0.012f + 0.004f * (float)k;
  return p;
}
/* a seat's hand while it waits: a row along the quarter's outer edge (the far edge for the far seats), toward the
 * middle; in a wide tableau a row beside its city */
static inline float ly_hand_scale(int seat) { return (LY_F[seat].wide ? 1.0f : LY_HAND_SCALE) * LY_F[seat].s; }
static inline t3_vec3 ly_hand(int seat, int i, int n) {
  float step = LY_CARD_W * (LY_F[seat].wide ? 1.0f : LY_HAND_SCALE) + 0.08f, off = ((float)i - (float)(n - 1) * 0.5f) * step;
  t3_vec3 p = LY_F[seat].wide ? ly_at(seat, 5.65f + off, -1.15f)
                              : ly_at(seat, (ly_west(seat) ? 3.0f : -3.0f) + off, ly_far(seat) ? -2.75f : 2.45f);
  p.y = 0.012f;
  return p;
}
/* the hand of the seat choosing, lifted toward the camera in the middle of the table. Where the cities leave room:
 * as each choice begins the view picks the depth (LY_LIFT_Z) and, only when no depth is clear, a smaller size (LY_LIFT_S,
 * a share of LY_BIG_W) at which the lifted cards cover no built card's band (view.c, ashlar-lift-clear); the targets
 * follow. Test switch ASHLAR_TEST_LIFT_OLD=1 (the check's control): always the old spot, z 0.7 at full size. */
extern float LY_LIFT_Z, LY_LIFT_S;
static inline float ly_big_w(void) { return LY_BIG_W * LY_LIFT_S; }
static inline float ly_big_h(void) { return ly_big_w() * LY_CARD_H / LY_CARD_W; }
static inline t3_vec3 ly_lifted(int i, int n) {
  float step = ly_big_w() + 0.12f;
  return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * step, 3.0f, LY_LIFT_Z };
}
/* the card chosen, lifted higher while its action is chosen, and the three plaques under it */
/* (in a row: the card on the left, then build, raise and sell; the rest of the hand drops back behind) */
static inline t3_vec3 ly_chosen(void) { return (t3_vec3){ -3.75f, 3.0f, 0.7f }; }
static inline t3_vec3 ly_plaque(int i) { return (t3_vec3){ -1.35f + (float)i * 2.4f, 3.0f, 0.95f }; }
static inline t3_vec3 ly_backed(int i, int n) { return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * 1.25f, 1.0f, -1.9f }; }
#define LY_PLAQUE_W 2.2f
#define LY_PLAQUE_H 0.86f
/* the discard pile (face up, a little untidy) */
static inline t3_vec3 ly_discard(int k) { return (t3_vec3){ 0.03f * (float)(k % 5) - 0.06f, 0.012f + 0.004f * (float)k, -2.7f + 0.03f * (float)(k % 3) }; }
#endif
