/* Lampline: where things sit on the table (world units, y up, the players sit toward +z). The board's painting in
 * tools/make-textures.mjs uses the same numbers (the board x -13..13, z -7..7; the route slots by ly_slot's rule). */
#ifndef LAMPLINE_LAYOUT_H
#define LAMPLINE_LAYOUT_H

#include <math.h>

#include "rules.h"
#include "three.h"

#define LY_BOARD_W 26.0f
#define LY_BOARD_D 14.0f
#define LY_BOARD_Y 0.16f /* the board's top */
#define LY_CITY_CLEAR 0.36f /* a route's slots start this far from a city's centre */
#define LY_SLOT_GAP 0.08f
#define LY_SLOT_W 0.3f
#define LY_TWIN_OFF 0.19f /* a double's two tracks: this far either side of the line between the cities */

/* the right wing: the market's five cards, the deck, the ticket pile and the station stand, top to bottom */
#define LY_WING_X 15.6f
#define LY_OFFER_WIDTH 220.0f /* ticket width in 720p HUD units */
#define LY_CARD_W 2.3f
#define LY_CARD_H 1.5f
static inline t3_vec3 ly_market(int k) { return (t3_vec3){ LY_WING_X, 0.07f, -6.0f + (float)k * 1.64f }; } /* 0.14 apart, the fifth clear of the deck */
static inline t3_vec3 ly_deck(void) { return (t3_vec3){ LY_WING_X, 0.0f, 2.55f }; }
static inline t3_vec3 ly_tickets(void) { return (t3_vec3){ LY_WING_X, 0.0f, 4.45f }; }
static inline t3_vec3 ly_station_stand(void) { return (t3_vec3){ LY_WING_X, 0.0f, 6.25f }; }

static inline t3_vec3 ly_city(int c) { return (t3_vec3){ LL_MAP->city[c].x, LY_BOARD_Y, LL_MAP->city[c].z }; }

/* a route's line: from its first slot's start to its last slot's end, shifted aside for a double's track */
static inline void ly_route_line(int r, t3_vec3 *from, t3_vec3 *to) {
  const ll_route *x = &LL_MAP->route[r];
  t3_vec3 a = ly_city(x->a), b = ly_city(x->b);
  float dx = b.x - a.x, dz = b.z - a.z, d = sqrtf(dx * dx + dz * dz);
  float ux = dx / d, uz = dz / d, off = 0;
  if (x->twin >= 0) off = x->twin > r ? -LY_TWIN_OFF : LY_TWIN_OFF;
  float px = -uz * off, pz = ux * off;
  *from = (t3_vec3){ a.x + ux * LY_CITY_CLEAR + px, LY_BOARD_Y, a.z + uz * LY_CITY_CLEAR + pz };
  *to = (t3_vec3){ b.x - ux * LY_CITY_CLEAR + px, LY_BOARD_Y, b.z - uz * LY_CITY_CLEAR + pz };
}
/* slot k of a route: its centre, its length along the line and the line's heading (radians about y) */
static inline t3_vec3 ly_slot(int r, int k, float *len, float *yaw) {
  t3_vec3 a, b;
  ly_route_line(r, &a, &b);
  int n = LL_MAP->route[r].len;
  float dx = b.x - a.x, dz = b.z - a.z, d = sqrtf(dx * dx + dz * dz), step = d / (float)n;
  if (len) *len = step - LY_SLOT_GAP;
  if (yaw) *yaw = atan2f(-dz, dx);
  float t = ((float)k + 0.5f) / (float)n;
  return (t3_vec3){ a.x + dx * t, LY_BOARD_Y, a.z + dz * t };
}
static inline t3_vec3 ly_route_mid(int r) {
  t3_vec3 a, b;
  ly_route_line(r, &a, &b);
  return (t3_vec3){ (a.x + b.x) * 0.5f, LY_BOARD_Y, (a.z + b.z) * 0.5f };
}

#endif
