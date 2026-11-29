/* Sevenfold Vale table layout: where hexes, the path board, power actions, boons and option plaques sit in the
 * world. Shared by the match (cursor targets: game.c) and the view, and a pure function of the map, so a CPU's
 * cursor walk and a person's are the same on every host. */
#ifndef SV_LAYOUT_H
#define SV_LAYOUT_H

#include "cartwheel/hex.h"
#include "rules.h"

#define SV_HEX_SIZE 0.5f   /* centre to corner, metres */
#define SV_OPTS 9          /* option plaques along the near edge */
#define SV_BOARD_X (-1.15f) /* the board's middle */
enum {
  SV_T_OPT0 = 0,
  SV_T_PATH0 = SV_OPTS,
  SV_T_POWER0 = SV_T_PATH0 + SV_PATHS,
  SV_T_BOON0 = SV_T_POWER0 + SV_POWER_ACTS,
  SV_T_HEX0 = SV_T_BOON0 + SV_BOONS,
  SV_TARGETS = SV_T_HEX0 + SV_MAX_HEX,
};

static inline cw_hex_layout sv_layout(void) {
  const sv_map_def *m = sv_map();
  cw_hex_layout l = { .orientation = CW_HEX_POINTY, .size = { SV_HEX_SIZE, SV_HEX_SIZE } };
  float minx = 1e9f, maxx = -1e9f, minz = 1e9f, maxz = -1e9f;
  for (int i = 0; i < m->nhex; i++) {
    cw_vec2 p = cw_hex_to_point(&l, cw_hex_make(m->q[i], m->r[i]));
    if (p.x < minx) minx = p.x;
    if (p.x > maxx) maxx = p.x;
    if (p.y < minz) minz = p.y;
    if (p.y > maxz) maxz = p.y;
  }
  l.origin = (cw_vec2){ SV_BOARD_X - (minx + maxx) * 0.5f, -(minz + maxz) * 0.5f };
  return l;
}

/* the board's half extents (x, z) */
static inline cw_vec2 sv_board_half(void) {
  const sv_map_def *m = sv_map();
  return (cw_vec2){ 0.866f * SV_HEX_SIZE * ((float)m->cols + 0.5f), 0.75f * SV_HEX_SIZE * (float)m->rows + 0.25f * SV_HEX_SIZE };
}

/* the land's height: a little relief by kind (crags high, fens low) */
static inline float sv_ground(int t) {
  static const float G[SV_LANDS + 1] = { 0.07f, 0.08f, 0.045f, 0.075f, 0.12f, 0.065f, 0.1f, 0.02f };
  return G[t > SV_LANDS ? SV_LANDS : t];
}

static inline t3_vec3 sv_hex_at(int hex, float lift) {
  cw_hex_layout l = sv_layout();
  const sv_map_def *m = sv_map();
  return cw_hex_to_world(&l, cw_hex_make(m->q[hex], m->r[hex]), lift);
}

/* option plaque i of n along the near edge, centred under the board */
static inline t3_vec3 sv_opt_at(int i, int n) {
  cw_vec2 h = sv_board_half();
  float gap = n > 6 ? 1.52f : 1.7f;
  return (t3_vec3){ SV_BOARD_X + ((float)i - 0.5f * (float)(n - 1)) * gap, 0.04f, h.y + 0.62f };
}

/* the path board: right of the valley; four columns, step 0 nearest the players */
#define SV_PATH_W 0.62f
#define SV_PATH_STEP 0.5f
#define SV_PATH_BOARD_W 3.3f   /* four columns and, on the left, the scale of steps with the power they pay */
#define SV_PATH_GUTTER 0.7f
static inline t3_vec3 sv_path_board_at(void) {
  cw_vec2 h = sv_board_half();
  return (t3_vec3){ SV_BOARD_X + h.x + 2.1f, 0.02f, -0.15f };
}
static inline t3_vec3 sv_path_step_at(int path, int step) {
  t3_vec3 c = sv_path_board_at();
  return (t3_vec3){ c.x + 0.5f * SV_PATH_GUTTER + ((float)path - 1.5f) * SV_PATH_W, 0.06f, c.z + 2.55f - (float)step * SV_PATH_STEP };
}
/* the path's target: its column's foot, under step 0 */
static inline t3_vec3 sv_path_at(int path) {
  t3_vec3 p = sv_path_step_at(path, 0);
  p.z += 0.55f;
  return p;
}

/* the far edge: power actions on the left, boons on the right */
#define SV_TILE 1.12f    /* power action and boon tiles: square, this wide */
#define SV_TILE_PITCH 1.2f
#define SV_TILE_ROW_X (-6.39f)
static inline float sv_tile_row_z(void) { return -sv_board_half().y - 0.98f; }
static inline t3_vec3 sv_power_at(int a) {
  return (t3_vec3){ SV_TILE_ROW_X + SV_TILE_PITCH * (float)a, 0.03f, sv_tile_row_z() };
}
/* boon b's place: the boons in this game side by side, from the left (those left out of a smaller game leave no gap) */
static inline t3_vec3 sv_boon_at(const sv_state *s, int b) {
  int slot = 0;
  for (int i = 0; i < b; i++) slot += s->boon_owner[i] != -2;
  return (t3_vec3){ SV_TILE_ROW_X + SV_TILE_PITCH * (float)(SV_POWER_ACTS + slot) + 0.3f, 0.03f, sv_tile_row_z() };
}

#endif
