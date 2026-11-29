/* Saltmark table layout: where posts, towns, office squares, claim seals and the plaques sit in the world (x east,
 * z south, y up). The board's painting (tools/make-textures.mjs) and the cursor targets (game.c) use the same numbers,
 * so a CPU's cursor walk and a person's are the same on every host. */
#ifndef SM_LAYOUT_H
#define SM_LAYOUT_H

#include <math.h>

#include "rules.h"
#include "three.h"

#define LY_BOARD_W 22.0f
#define LY_BOARD_D 12.4f
#define LY_BOARD_Y 0.16f /* the board's top */
#define LY_TRADER 0.22f  /* a trader block's edge */
#define LY_SLOT 0.3f

/* the plaques: bring traders, end the turn, stop moving, take a point; in a 2 x 2 block on the open land south-east of
 * the Baltic, where no route runs */
enum { LY_BTN_INCOME, LY_BTN_END, LY_BTN_STOP, LY_BTN_POINT, LY_BTNS };
/* cursor targets: every post, a claim seal per route, the next office square of each town, each town's ability badge,
 * and the plaques */
enum {
  LY_T_POST0 = 0,
  LY_T_CLAIM0 = LY_T_POST0 + SM_NPOST,
  LY_T_OFFICE0 = LY_T_CLAIM0 + SM_NROUTE,
  LY_T_LEARN0 = LY_T_OFFICE0 + SM_NTOWN,
  LY_T_BTN0 = LY_T_LEARN0 + SM_NTOWN,
  LY_TARGETS = LY_T_BTN0 + LY_BTNS,
};

static inline t3_vec3 ly_post(int k) { return (t3_vec3){ SM_POST_X[k], LY_BOARD_Y, SM_POST_Z[k] }; }
static inline t3_vec3 ly_slot(int k) { return (t3_vec3){ SM_SLOT_X[k], LY_BOARD_Y, SM_SLOT_Z[k] }; }
static inline t3_vec3 ly_town(int t) { return (t3_vec3){ SM_TOWNS[t].x, LY_BOARD_Y, SM_TOWNS[t].z }; }
static inline t3_vec3 ly_badge(int t) { return (t3_vec3){ SM_TOWNS[t].badge_x, LY_BOARD_Y, SM_TOWNS[t].badge_z }; }
/* a point on a route's line (the same arc gen-map.mjs draws): t 0 at town a, 1 at town b */
static inline t3_vec3 ly_route_at(int r, float t) {
  const sm_route_def *d = &SM_ROUTES[r];
  float ax = SM_TOWNS[d->a].x, az = SM_TOWNS[d->a].z, bx = SM_TOWNS[d->b].x, bz = SM_TOWNS[d->b].z;
  float L = hypotf(bx - ax, bz - az), nx = -(bz - az) / L, nz = (bx - ax) / L;
  float mx = (ax + bx) * 0.5f + nx * d->bow * 2, mz = (az + bz) * 0.5f + nz * d->bow * 2, u = 1 - t;
  return (t3_vec3){ u * u * ax + 2 * u * t * mx + t * t * bx, LY_BOARD_Y, u * u * az + 2 * u * t * mz + t * t * bz };
}
/* the claim seal: over the route's middle, set off to the side of its line so it never hides a post */
static inline t3_vec3 ly_claim(int r) {
  const sm_route_def *d = &SM_ROUTES[r];
  t3_vec3 m = ly_route_at(r, 0.5f);
  float ax = SM_TOWNS[d->a].x, az = SM_TOWNS[d->a].z, bx = SM_TOWNS[d->b].x, bz = SM_TOWNS[d->b].z;
  float L = hypotf(bx - ax, bz - az), nx = -(bz - az) / L, nz = (bx - ax) / L;
  float side = d->bow > 0 ? 1.0f : d->bow < 0 ? -1.0f : (nz < 0 ? 1.0f : -1.0f); /* the outer side of an arc, else the north */
  return (t3_vec3){ m.x + nx * 0.36f * side, LY_BOARD_Y + 0.35f, m.z + nz * 0.36f * side };
}
static inline t3_vec3 ly_button(int i) {
  return (t3_vec3){ 6.7f + 2.85f * (float)(i % 2), LY_BOARD_Y + 0.12f, 3.55f + 1.25f * (float)(i / 2) };
}

#endif
