/* Smokestack view (view.h): the valley, track, goods, trains, option plaques and job cards. The HUD is in
 * hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/render3d.h"
#include "geom.h"
#include "sound.h"
#include "view_internal.h"

rl_view_state RV;

const uint32_t RL_GOODS_RGB[RL_COLORS] = { 0xc8372d, 0x2f6fd6, 0xf0c419, 0x8e4fc9, 0x2a2a2e };
const uint32_t RL_SEAT_RGB[RL_MAX_PLAYERS] = { 0xf07a1a, 0x14a8a0, 0xf2ece0, 0x4cb030 };

#define RL_TOWN_SCALE 1.58f   /* the city pieces' scale on the board */
#define RL_TOWN_SCALE_T 1.7f  /* a town's three houses a touch larger: they read at the table */
#define RL_TRAIN_SCALE 1.25f
#define WAGON_GAP 0.545f /* the wagon's middle behind the locomotive's, along the track (the tender between) */

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }

/* the edge lines round a settlement's colour ring: dark round a light colour, light round a dark one (WCAG relative
 * luminance above 0.05 counts as light: lit on the table every goods colour but the black one reads 5:1 or more against
 * the dark line, and the black one 6:1 against the light line) */
static uint32_t rl_ring_edge(uint32_t rgb) {
  t3_color l = rl_lin(rgb);
  return 0.2126f * l.r + 0.7152f * l.g + 0.0722f * l.b > 0.05f ? 0x140e0a : 0xf0e6cc;
}

/* ── track geometry ── */
static t3_vec3 edge_local(int d) {
  cw_hex_layout l = { .orientation = CW_HEX_POINTY, .size = { RL_HEX_SIZE, RL_HEX_SIZE } };
  cw_vec2 v = cw_hex_to_point(&l, cw_hex_direction(d));
  return (t3_vec3){ v.x * 0.5f, 0, v.y * 0.5f };
}
/* the rail's curve through a hex from edge e to edge d: a quadratic through the centre */
t3_vec3 rl_curve(int e, int d, float t) {
  t3_vec3 a = edge_local(e), b = edge_local(d);
  float u = 1 - t;
  return (t3_vec3){ u * u * a.x + t * t * b.x, 0, u * u * a.z + t * t * b.z };
}

#define TRACK_H 0.022f
static t3_geometry *track_geometry(int e, int d, bool bridge) {
  rl_gb *b = rl_gb_new();
  enum { N = 14 };
  t3_vec3 p[N + 1], s[N + 1];
  for (int i = 0; i <= N; i++) p[i] = rl_curve(e, d, (float)i / N);
  for (int i = 0; i <= N; i++) {
    t3_vec3 t = i < N ? (t3_vec3){ p[i + 1].x - p[i].x, 0, p[i + 1].z - p[i].z } : (t3_vec3){ p[i].x - p[i - 1].x, 0, p[i].z - p[i - 1].z };
    float l = sqrtf(t.x * t.x + t.z * t.z);
    s[i] = (t3_vec3){ -t.z / l, 0, t.x / l }; /* sideways */
  }
#define OFF(i, k, y) ((t3_vec3){ p[i].x + s[i].x * (k), (y), p[i].z + s[i].z * (k) })
  /* ballast bed (group 0: the owner's tint) */
  rl_gb_group(b, 0);
  for (int i = 0; i < N; i++) {
    rl_gb_quad(b, OFF(i, -0.14f, 0.002f), OFF(i + 1, -0.14f, 0.002f), OFF(i + 1, -0.105f, TRACK_H), OFF(i, -0.105f, TRACK_H), 0xb8b0a4);
    rl_gb_quad(b, OFF(i, -0.105f, TRACK_H), OFF(i + 1, -0.105f, TRACK_H), OFF(i + 1, 0.105f, TRACK_H), OFF(i, 0.105f, TRACK_H), 0xffffff);
    rl_gb_quad(b, OFF(i, 0.105f, TRACK_H), OFF(i + 1, 0.105f, TRACK_H), OFF(i + 1, 0.14f, 0.002f), OFF(i, 0.14f, 0.002f), 0xb8b0a4);
  }
  /* sleepers (group 1: wood) */
  rl_gb_group(b, 1);
  float len = 0;
  for (int i = 0; i < N; i++) len += hypotf(p[i + 1].x - p[i].x, p[i + 1].z - p[i].z);
  int ties = (int)(len / 0.072f);
  for (int k = 0; k <= ties; k++) {
    float t = ((float)k + 0.5f) / (float)(ties + 1);
    int i = (int)(t * N);
    if (i >= N) i = N - 1;
    float f = t * N - (float)i;
    t3_vec3 c = { p[i].x + (p[i + 1].x - p[i].x) * f, TRACK_H + 0.007f, p[i].z + (p[i + 1].z - p[i].z) * f };
    float yaw = atan2f(-(s[i].z), s[i].x);
    uint32_t wood = rl_shade(0x5a3d26, 0.85f + 0.3f * rnd((uint32_t)(k * 31 + e * 7 + d)));
    rl_gb_box(b, c, (t3_vec3){ 0.115f, 0.007f, 0.016f }, yaw, wood);
  }
  /* rails (group 2: steel) */
  rl_gb_group(b, 2);
  for (int side = -1; side <= 1; side += 2) {
    float o = 0.052f * (float)side;
    for (int i = 0; i < N; i++) {
      float y0 = TRACK_H + 0.014f, y1 = TRACK_H + 0.03f, w = 0.008f;
      t3_vec3 a0 = OFF(i, o - w, y1), a1 = OFF(i + 1, o - w, y1), b0 = OFF(i, o + w, y1), b1 = OFF(i + 1, o + w, y1);
      rl_gb_quad(b, a0, a1, b1, b0, 0xd8d8dc);
      rl_gb_quad(b, OFF(i, o - w, y0), OFF(i + 1, o - w, y0), a1, a0, 0x8a8a90);
      rl_gb_quad(b, OFF(i, o + w, y0), OFF(i + 1, o + w, y0), b1, b0, 0x8a8a90);
    }
  }
  if (bridge) { /* iron girders on both sides and a deck under the bed */
    for (int side = -1; side <= 1; side += 2) {
      float o = 0.15f * (float)side;
      for (int i = 0; i < N; i++) {
        rl_gb_quad(b, OFF(i, o, -0.01f), OFF(i + 1, o, -0.01f), OFF(i + 1, o, 0.075f), OFF(i, o, 0.075f), 0x3c3f46);
        if (i % 3 == 0) rl_gb_box(b, OFF(i, o, 0.03f), (t3_vec3){ 0.01f, 0.045f, 0.01f }, 0, 0x2d3036);
      }
    }
    for (int i = 0; i < N; i++)
      rl_gb_quad(b, OFF(i, -0.155f, 0.0f), OFF(i + 1, -0.155f, 0.0f), OFF(i + 1, 0.155f, 0.0f), OFF(i, 0.155f, 0.0f), 0x4a3a2c);
  }
#undef OFF
  t3_geometry *g = rl_gb_geometry(b);
  rl_gb_free(b);
  return g;
}

static int pair_key(int e, int d) { return e * 6 + d; }
t3_geometry *rl_track_geometry(int e, int d, bool bridge) {
  t3_geometry **slot = &RV.track_geo[bridge][pair_key(e, d)];
  if (!*slot) *slot = track_geometry(e, d, bridge);
  return *slot;
}

/* ── the valley ── */
static uint32_t ground_rgb(int t, uint32_t seed) {
  float v = 0.92f + 0.16f * rnd(seed);
  switch (t) {
  case RL_T_FOREST: return rl_shade(0x4f7a35, v);
  case RL_T_RIVER: return rl_shade(0x86a556, v);
  case RL_T_HILLS: return rl_shade(0xb4a466, v);
  case RL_T_LAKE: return 0xc9b98a;
  case RL_T_PEAK: return rl_shade(0x8a847a, v);
  default: return rl_mix(rl_shade(0x8fae55, v), 0xb5c06a, 0.35f * rnd(seed * 7u + 3u));
  }
}

/* ── a settlement's clearances (rl.town_clear_mm, tests/smokestack-models.mjs) ── */
/* a piece's footprint: the rectangle round its parts' points in the piece's own frame, turned and placed as on the board
 * (hex-local x, z), and its lowest point */
static int piece_footprint(const char *piece, float x, float z, float yaw, float scale, cw_vec2 out[4], float *base) {
  static const char *const MATS[] = { "wall", "metal", "roof", "win" };
  float lx = 1e9f, lz = 1e9f, hx = -1e9f, hz = -1e9f, ly = 1e9f;
  for (int m = 0; m < 4; m++) {
    const t3_geometry *g = rl_model(piece, MATS[m]);
    if (!g) continue;
    const t3_attribute *P = g->attributes[T3_ATTR_POSITION];
    const float *p = P->array;
    for (int i = 0; i < P->count; i++)
      lx = fminf(lx, p[3 * i]), hx = fmaxf(hx, p[3 * i]), ly = fminf(ly, p[3 * i + 1]), lz = fminf(lz, p[3 * i + 2]), hz = fmaxf(hz, p[3 * i + 2]);
  }
  if (lx > hx) CW_FATAL("smokestack: the town piece %s has no model", piece);
  float cs = cosf(yaw), sn = sinf(yaw);
  const float cx[4] = { lx, hx, hx, lx }, cz[4] = { lz, lz, hz, hz };
  for (int i = 0; i < 4; i++) {
    float px = cx[i] * scale, pz = cz[i] * scale;
    out[i] = (cw_vec2){ x + px * cs + pz * sn, z - px * sn + pz * cs };
  }
  *base = ly * scale;
  return 4;
}
static float seg_dist(cw_vec2 p, cw_vec2 a, cw_vec2 b) {
  float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
  float t = l2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return hypotf(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
static bool seg_cross(cw_vec2 a, cw_vec2 b, cw_vec2 c, cw_vec2 d) {
  float d1 = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x), d2 = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
  float d3 = (d.x - c.x) * (a.y - c.y) - (d.y - c.y) * (a.x - c.x), d4 = (d.x - c.x) * (b.y - c.y) - (d.y - c.y) * (b.x - c.x);
  return d1 * d2 < 0 && d3 * d4 < 0;
}
static bool poly_has(const cw_vec2 *a, int na, cw_vec2 p) { /* p inside convex polygon a (either winding) */
  int pos = 0, neg = 0;
  for (int i = 0; i < na; i++) {
    cw_vec2 u = a[i], v = a[(i + 1) % na];
    float c = (v.x - u.x) * (p.y - u.y) - (v.y - u.y) * (p.x - u.x);
    pos += c > 0, neg += c < 0;
  }
  return !(pos && neg);
}
/* the gap between two convex polygons (2 points: a segment), 0 when they touch or overlap */
static float poly_gap(const cw_vec2 *a, int na, const cw_vec2 *b, int nb) {
  if ((na > 2 && poly_has(a, na, b[0])) || (nb > 2 && poly_has(b, nb, a[0]))) return 0;
  float d = 1e9f;
  for (int i = 0; i < na; i++)
    for (int j = 0; j < nb; j++) {
      cw_vec2 a0 = a[i], a1 = a[(i + 1) % na], b0 = b[j], b1 = b[(j + 1) % nb];
      if (seg_cross(a0, a1, b0, b1)) return 0;
      d = fminf(d, fminf(fminf(seg_dist(a0, b0, b1), seg_dist(a1, b0, b1)), fminf(seg_dist(b0, a0, a1), seg_dist(b1, a0, a1))));
    }
  return d;
}
/* a compact town of Blender pieces, in hex-local metres (x right, z toward the near side): the station in the middle where
 * the rails arrive, the rest in the wedges between the lanes (the lines from the edges' middles, where the rails come in,
 * to the station) and clear of them, inside the colour ring, the near side left to the goods row. The places were fitted
 * to the scales at the top with the clearances town_clearance measures (tests/smokestack-models.mjs checks them). */
typedef struct { const char *piece; float x, z, yaw; } spot;
static const spot CITY[] = {
  { "station", 0.0f, 0.0f, 0.0f },
  { "hall", 0.0f, -0.188f, 0.0f },
  { "warehouse", -0.22f, -0.128f, 1.05f },
  { "water_tower", 0.164f, -0.08f, 0.0f },
  { "house_b", 0.228f, -0.164f, -0.5f },
  { "terrace", -0.172f, 0.1f, -0.7f },
  { "house_a", 0.148f, 0.112f, 0.5f },
  { "house_b", 0.252f, 0.08f, 1.92f },
};
static const spot TOWN[] = {
  { "house_a", -0.124f, -0.068f, 0.25f },
  { "house_b", 0.136f, -0.076f, -0.3f },
  { "water_tower", 0.0f, -0.176f, 0.0f },
};
enum { N_CITY = sizeof CITY / sizeof *CITY, N_TOWN = sizeof TOWN / sizeof *TOWN };

/* a settlement's clearances (m), each building a footprint rectangle: [0] from the plaza's edge (the colour ring's inner
 * edge line, so it stays on its own hex), [1] from the goods row (cubes at their hover size), [2] every building but the
 * station from the lanes, [3] the buildings from each other; *base the lowest point against the plaza (on it, not
 * floating). grow scales the buildings for the measurement only (tests/smokestack-models.mjs's control). */
static void town_clearance(int map, int k, int kind, float flip, float grow, float clear[4], float *base) {
  const spot *sp = kind == RL_CITY ? CITY : TOWN;
  int ns = kind == RL_CITY ? N_CITY : N_TOWN;
  float scale = (kind == RL_CITY ? RL_TOWN_SCALE : RL_TOWN_SCALE_T) * grow;
  t3_vec3 c = rl_hex_at(map, rl_map(map)->set_hex[k], 0), g0 = rl_good_at(map, k, 0), g1 = rl_good_at(map, k, RL_CITY_CUBES - 1);
  float hw = 0.13f * 1.25f * 0.5f;
  cw_vec2 goods[4] = { { g0.x - c.x - hw, g0.z - c.z - hw }, { g1.x - c.x + hw, g0.z - c.z - hw }, { g1.x - c.x + hw, g0.z - c.z + hw },
                       { g0.x - c.x - hw, g0.z - c.z + hw } };
  float apothem = RL_HEX_SIZE * 0.76f * 0.8660254f;
  cw_vec2 foot[N_CITY][4];
  for (int i = 0; i < 4; i++) clear[i] = 1e9f;
  *base = 1e9f;
  for (int i = 0; i < ns; i++) {
    float b;
    piece_footprint(sp[i].piece, sp[i].x * flip, sp[i].z, sp[i].yaw * flip, scale, foot[i], &b);
    *base = fminf(*base, b);
    for (int v = 0; v < 4; v++)
      for (int e = 0; e < 6; e++) {
        float a = (float)e * (float)M_PI / 3; /* toward the edges' middles: 0, 60, ... degrees */
        clear[0] = fminf(clear[0], apothem - (foot[i][v].x * cosf(a) + foot[i][v].y * sinf(a)));
      }
    clear[1] = fminf(clear[1], poly_gap(foot[i], 4, goods, 4));
    if (strcmp(sp[i].piece, "station"))
      for (int e = 0; e < 6; e++) {
        t3_vec3 el = edge_local(e);
        cw_vec2 lane[2] = { { 0, 0 }, { el.x, el.z } };
        clear[2] = fminf(clear[2], poly_gap(foot[i], 4, lane, 2));
      }
    for (int j = 0; j < i; j++) clear[3] = fminf(clear[3], poly_gap(foot[i], 4, foot[j], 4));
  }
}

static void build_board(int map) {
  board_view *bv = &RV.board[map];
  const rl_map_def *m = rl_map(map);
  bv->root = cw_node_new("Node3D", map ? "BoardLarge" : "BoardSmall");
  cw_node_add_child(RV.world, bv->root);
  cw_vec2 half = rl_board_half(map);
  rl_gb *land = rl_gb_new(), *water = rl_gb_new();
  /* the board's frame: a dark bed and a wooden rim */
  rl_gb_box(land, (t3_vec3){ -0.9f, -0.02f, 0 }, (t3_vec3){ half.x + 0.25f, 0.02f, half.y + 0.25f }, 0, 0x30291f);
  rl_gb_box(land, (t3_vec3){ -0.9f, 0.0f, -half.y - 0.32f }, (t3_vec3){ half.x + 0.4f, 0.04f, 0.07f }, 0, 0x6b4426);
  rl_gb_box(land, (t3_vec3){ -0.9f, 0.0f, half.y + 0.32f }, (t3_vec3){ half.x + 0.4f, 0.04f, 0.07f }, 0, 0x6b4426);
  rl_gb_box(land, (t3_vec3){ -0.9f - half.x - 0.33f, 0.0f, 0 }, (t3_vec3){ 0.07f, 0.04f, half.y + 0.25f }, 0, 0x6b4426);
  rl_gb_box(land, (t3_vec3){ -0.9f + half.x + 0.33f, 0.0f, 0 }, (t3_vec3){ 0.07f, 0.04f, half.y + 0.25f }, 0, 0x6b4426);
  for (int h = 0; h < m->nhex; h++) {
    int t = m->terrain[h];
    t3_vec3 c = rl_hex_at(map, h, 0);
    c.y = 0;
    float top = rl_ground(t);
    uint32_t col = m->hex_set[h] >= 0 ? rl_shade(0xb7a98a, 0.95f + 0.1f * rnd((uint32_t)h)) : ground_rgb(t, (uint32_t)(h * 13 + map));
    rl_gb_prism(land, c, RL_HEX_SIZE * 0.965f, 6, (float)M_PI / 6, 0, top, col, rl_shade(col, 0.62f));
    if (t == RL_T_LAKE) rl_gb_prism(water, (t3_vec3){ c.x, 0, c.z }, RL_HEX_SIZE * 0.8f, 6, (float)M_PI / 6, top, top + 0.012f, 0x5aa2cf, 0x3f86b2);
    if (t == RL_T_PEAK) {
      rl_gb_cone(land, (t3_vec3){ c.x, top, c.z }, 0.38f, 0.5f, 7, 0x7f7a72);
      rl_gb_cone(land, (t3_vec3){ c.x + 0.003f, top + 0.33f, c.z }, 0.13f, 0.18f, 7, 0xf1f0ea);
      rl_gb_cone(land, (t3_vec3){ c.x + 0.2f, top, c.z + 0.12f }, 0.18f, 0.24f, 6, 0x8f897f);
    }
    if (t == RL_T_RIVER) { /* the river: a ribbon from its way in to its way out */
      int ri = m->river_in[h], ro = m->river_out[h];
      enum { RN = 10 };
      for (int i = 0; i < RN; i++) {
        t3_vec3 p0 = rl_curve(ri, ro, (float)i / RN), p1 = rl_curve(ri, ro, (float)(i + 1) / RN);
        float dx = p1.x - p0.x, dz = p1.z - p0.z, l = sqrtf(dx * dx + dz * dz), sx = -dz / l * 0.085f, sz = dx / l * 0.085f;
        float y = top + 0.004f;
        rl_gb_quad(water, (t3_vec3){ c.x + p0.x - sx, y, c.z + p0.z - sz }, (t3_vec3){ c.x + p1.x - sx, y, c.z + p1.z - sz },
                   (t3_vec3){ c.x + p1.x + sx, y, c.z + p1.z + sz }, (t3_vec3){ c.x + p0.x + sx, y, c.z + p0.z + sz }, 0x4a92c6);
      }
    }
    /* decor that a tile clears: trees, hillocks */
    if (t == RL_T_FOREST || t == RL_T_HILLS) {
      rl_gb *dec = rl_gb_new();
      for (int k = 0; k < 6; k++) {
        float a = (float)M_PI / 6 + (float)k * (float)M_PI / 3 + 0.3f * (rnd((uint32_t)(h * 7 + k)) - 0.5f);
        float r = (t == RL_T_FOREST ? 0.27f : 0.24f) + 0.06f * rnd((uint32_t)(h * 11 + k));
        t3_vec3 p = { c.x + r * cosf(a), top, c.z + r * sinf(a) };
        if (t == RL_T_FOREST) {
          float s = 0.75f + 0.5f * rnd((uint32_t)(h * 17 + k));
          rl_gb_cyl(dec, p, (t3_vec3){ p.x, p.y + 0.05f * s, p.z }, 0.014f, 5, 0x5a3c22);
          rl_gb_cone(dec, (t3_vec3){ p.x, p.y + 0.04f * s, p.z }, 0.075f * s, 0.2f * s, 7, rl_shade(0x2f5a2a, 0.85f + 0.3f * rnd((uint32_t)(h * 5 + k))));
          rl_gb_cone(dec, (t3_vec3){ p.x, p.y + 0.12f * s, p.z }, 0.055f * s, 0.15f * s, 7, rl_shade(0x386a30, 0.9f + 0.2f * rnd((uint32_t)(h * 3 + k))));
        } else if (k < 3) { /* a cluster of rounded hills, grass on their shoulders */
          static const float HX[3] = { -0.12f, 0.13f, 0.02f }, HZ[3] = { -0.08f, -0.05f, 0.14f };
          float s = 0.85f + 0.3f * rnd((uint32_t)(h * 41 + k));
          t3_vec3 b0 = { c.x + HX[k], top, c.z + HZ[k] };
          rl_gb_cone(dec, b0, 0.19f * s, 0.2f * s, 9, rl_shade(0x8a8f4c, 0.95f + 0.15f * rnd((uint32_t)(h * 43 + k))));
          rl_gb_cone(dec, (t3_vec3){ b0.x, top + 0.1f * s, b0.z }, 0.095f * s, 0.1f * s, 9, rl_shade(0xb3a46a, 1.0f));
        }
      }
      t3_material *mm = rl_vc_material(0.9f);
      bv->decor[h] = rl_mesh_node(bv->root, "Decor", rl_gb_geometry(dec), &mm, 1, true);
      t3_release(mm);
      rl_gb_free(dec);
    }
  }
  t3_material *lm = rl_vc_material(0.92f);
  bv->terrain = rl_mesh_node(bv->root, "Land", rl_gb_geometry(land), &lm, 1, false);
  t3_release(lm);
  t3_material *wm = rl_vc_material(0.45f);
  wm->metalness = 0.05f;
  rl_mesh_node(bv->root, "Water", rl_gb_geometry(water), &wm, 1, false);
  t3_release(wm);
  rl_gb_free(land), rl_gb_free(water);
  /* settlements: a city model for every settlement (towns' hidden until chartered) and a town model for towns */
  for (int k = 0; k < m->nset; k++) {
    t3_vec3 c = rl_hex_at(map, m->set_hex[k], 0);
    for (int kind = 0; kind < 2; kind++) {
      if (kind == RL_TOWN && m->set_kind[k] != RL_TOWN) continue;
      rl_gb *walls = rl_gb_new(), *roofs = rl_gb_new(), *wins = rl_gb_new();
      /* a compact town of Blender pieces (CITY, TOWN); a seeded mirror per settlement keeps neighbours from matching */
      const spot *sp = kind == RL_CITY ? CITY : TOWN;
      int ns = kind == RL_CITY ? N_CITY : N_TOWN;
      float flip = (hash32((uint32_t)(k * 31 + map * 7 + 1)) & 1) ? -1.0f : 1.0f; /* mirror the layout left to right */
      float scale = kind == RL_CITY ? RL_TOWN_SCALE : RL_TOWN_SCALE_T;
      bv->set[k][kind].flip = flip;
      for (int i = 0; i < ns; i++) {
        float x = sp[i].x * flip, z = sp[i].z, yaw = sp[i].yaw * flip;
        t3_vec3 at = { c.x + x, c.y, c.z + z };
        rl_gb_append(walls, rl_model(sp[i].piece, "wall"), at, yaw, scale);
        rl_gb_append(walls, rl_model(sp[i].piece, "metal"), at, yaw, scale);
        rl_gb_append(roofs, rl_model(sp[i].piece, "roof"), at, yaw, scale);
        rl_gb_append(wins, rl_model(sp[i].piece, "win"), at, yaw, scale);
      }
      {
        settlement_view *mv = &bv->set[k][kind];
        t3_vec3 l0, h0, l1, h1;
        rl_gb_bounds(walls, &l0, &h0), rl_gb_bounds(roofs, &l1, &h1);
        mv->lo = (t3_vec3){ fminf(l0.x, l1.x) - c.x, fminf(l0.y, l1.y) - c.y, fminf(l0.z, l1.z) - c.z };
        mv->hi = (t3_vec3){ fmaxf(h0.x, h1.x) - c.x, fmaxf(h0.y, h1.y) - c.y, fmaxf(h0.z, h1.z) - c.z };
        mv->tris = rl_gb_tris(walls) + rl_gb_tris(roofs) + rl_gb_tris(wins);
      }
      /* the colour ring round the plaza (roof material) */
      rl_gb_ring(roofs, c, RL_HEX_SIZE * 0.8f, RL_HEX_SIZE * 0.93f, 6, (float)M_PI / 6, c.y + 0.004f, 0xffffff);
      /* its edges: a thin line each side in a shade that stands out from the ring's colour (light round a dark colour, dark
       * round a light one), so every goods colour, black included, has a 3:1 boundary on the plaza and the grass */
      rl_gb *edges = rl_gb_new();
      rl_gb_ring(edges, c, RL_HEX_SIZE * 0.76f, RL_HEX_SIZE * 0.8f, 6, (float)M_PI / 6, c.y + 0.0045f, 0xffffff);
      rl_gb_ring(edges, c, RL_HEX_SIZE * 0.93f, RL_HEX_SIZE * 0.97f, 6, (float)M_PI / 6, c.y + 0.0045f, 0xffffff);
      settlement_view *sv = &bv->set[k][kind];
      sv->root = cw_node_new("Node3D", kind ? "Town" : "City");
      cw_node_add_child(bv->root, sv->root);
      t3_material *wmat = rl_vc_material(0.85f);
      sv->roof = rl_vc_material(0.75f); /* its colour (the goods colour) times the roofs' shading */
      sv->win = rl_flat_material(0x3a3024, 0.6f, 0);
      sv->win->emissive = rl_lin(0xffc46a);
      sv->win->emissive_intensity = 0.5f;
      rl_mesh_node(sv->root, "Walls", rl_gb_geometry(walls), &wmat, 1, true);
      rl_mesh_node(sv->root, "Roofs", rl_gb_geometry(roofs), &sv->roof, 1, true);
      rl_mesh_node(sv->root, "Windows", rl_gb_geometry(wins), &sv->win, 1, false);
      sv->edge = rl_vc_material(0.85f);
      rl_mesh_node(sv->root, "Edges", rl_gb_geometry(edges), &sv->edge, 1, false);
      rl_gb_free(edges);
      t3_release(wmat);
      rl_gb_free(walls), rl_gb_free(roofs), rl_gb_free(wins);
    }
    for (int i = 0; i < RL_CITY_CUBES; i++) {
      cw_node q = cw_node_new("MeshInstance3D", "Good");
      cw_node_add_child(bv->root, q);
      cw_node_set(q, "primitive", cw_val_enum("BOX"));
      cw_node_set(q, "size", cw_val_vec3(0.13f, 0.13f, 0.13f));
      cw_node_set(q, "roughness", cw_val_float(0.55f));
      cw_node_set(q, "cast_shadow", cw_val_bool(true));
      cw_node_set(q, "visible", cw_val_bool(false));
      bv->cube[k][i] = q;
      bv->cube_shown[k][i] = 0;
    }
  }
  cw_node_set(bv->root, "visible", cw_val_bool(false));
  bv->built = true;
}

/* ── models: the train, ghosts, markers ── */
static void build_train(void) {
  /* the locomotive and its tender, and the wagon: Blender models (assets/models/train.glb). Matte paint, metal only on
   * the brass and steel parts, the cab and tender sides in the hauling seat's colour, a lit headlamp */
  t3_material *body = rl_vc_material(0.7f), *metal = rl_vc_material(0.35f);
  metal->metalness = 0.8f;
  RV.train_accent = rl_vc_material(0.6f);
  t3_material *glass = rl_flat_material(0x101418, 0.2f, 0), *lamp = rl_flat_material(0x3a3024, 0.5f, 0);
  lamp->emissive = rl_lin(0xffd890);
  lamp->emissive_intensity = 2.2f;
  static const char *const MAT[5] = { "body", "metal", "accent", "glass", "lamp" };
  t3_material *mats[5] = { body, metal, RV.train_accent, glass, lamp };
  RV.loco = cw_node_new("Node3D", "Train");
  cw_node_add_child(RV.world, RV.loco);
  RV.wagon = cw_node_new("Node3D", "Wagon");
  cw_node_add_child(RV.world, RV.wagon);
  for (int i = 0; i < 5; i++) {
    t3_geometry *g = rl_model("loco", MAT[i]);
    if (!g) CW_FATAL("smokestack: the locomotive has no %s part", MAT[i]);
    rl_mesh_node(RV.loco, "Loco", g, &mats[i], 1, i < 3);
    if ((g = rl_model("wagon", MAT[i]))) rl_mesh_node(RV.wagon, "Flatcar", g, &mats[i], 1, true);
  }
  RV.stats.loco_tris = rl_model_tris("loco");
  t3_release(body), t3_release(metal), t3_release(glass), t3_release(lamp);
  RV.wagon_good = cw_node_new("MeshInstance3D", "Load");
  cw_node_add_child(RV.wagon, RV.wagon_good);
  cw_node_set(RV.wagon_good, "primitive", cw_val_enum("BOX"));
  cw_node_set(RV.wagon_good, "size", cw_val_vec3(0.09f, 0.09f, 0.09f));
  cw_node_set(RV.wagon_good, "roughness", cw_val_float(0.55f));
  cw_node3d_set_position(RV.wagon_good, (t3_vec3){ 0, 0.104f, 0 });
  cw_node_set(RV.loco, "visible", cw_val_bool(false));
  cw_node_set(RV.wagon, "visible", cw_val_bool(false));
  /* smoke: soft grey puffs that rise, swell and fade */
  for (int i = 0; i < RL_PUFFS; i++) {
    rl_gb *pb = rl_gb_new();
    rl_gb_dome(pb, (t3_vec3){ 0, -0.02f, 0 }, 0.05f, 0.05f, 8, 0xffffff);
    rl_gb_dome(pb, (t3_vec3){ 0, 0.02f, 0 }, 0.05f, -0.05f, 8, 0xffffff);
    RV.puff_mat[i] = rl_flat_material(0xdcdcdc, 1.0f, 0);
    RV.puff_mat[i]->transparent = true;
    RV.puff_mat[i]->depth_write = false;
    RV.puff_mat[i]->opacity = 0;
    RV.puff[i] = rl_mesh_node(RV.world, "Puff", rl_gb_geometry(pb), &RV.puff_mat[i], 1, false);
    rl_gb_free(pb);
    cw_node_set(RV.puff[i], "visible", cw_val_bool(false));
  }
}

static void build_ghost(void) {
  RV.ghost = cw_node_new("Node3D", "GhostTile");
  cw_node_add_child(RV.world, RV.ghost);
  t3_material *bal = rl_flat_material(0xffffff, 0.9f, 0), *wood = rl_flat_material(0x6b4a2e, 0.8f, 0), *steel = rl_flat_material(0xd0d0d6, 0.4f, 0.6f);
  t3_material *mats[3] = { bal, wood, steel };
  for (int e = 0; e < 6; e++)
    for (int d = 0; d < 6; d++) {
      if (e == d) continue;
      RV.ghost_pair[pair_key(e, d)] = rl_mesh_node(RV.ghost, "GhostPair", rl_track_geometry(e, d, false), mats, 3, false);
      cw_node_set(RV.ghost_pair[pair_key(e, d)], "visible", cw_val_bool(false));
    }
  t3_release(bal), t3_release(wood), t3_release(steel);
  /* the preview tile: see-through by mesh opacity, no shadow, from the first frame */
  if (bk_ghost_set(RV.ghost, 0.5f) != 30) CW_FATAL("smokestack: the ghost tile has not its 30 track meshes");
  cw_node_set(RV.ghost, "visible", cw_val_bool(false));
  /* route preview beads */
  for (int i = 0; i < RL_BEADS; i++) {
    RV.bead[i] = cw_node_new("MeshInstance3D", "Bead");
    cw_node_add_child(RV.world, RV.bead[i]);
    cw_node_set(RV.bead[i], "primitive", cw_val_enum("SPHERE"));
    cw_node_set(RV.bead[i], "size", cw_val_vec3(0.055f, 0.055f, 0.055f));
    cw_node_set(RV.bead[i], "visible", cw_val_bool(false));
  }
  /* the cursor: a ring on the table and a pointer above */
  RV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(RV.world, RV.marker);
  cw_node_set(RV.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(RV.marker, "size", cw_val_vec3(0.2f, 0.012f, 0.2f));
  cw_node_set(RV.marker, "layers", cw_val_int(2));
  RV.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(RV.world, RV.pointer);
  cw_node_set(RV.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(RV.pointer, "size", cw_val_vec3(0.07f, 0.07f, 0.07f));
  cw_node_set(RV.pointer, "layers", cw_val_int(2));
}

/* ── cards: job cards and option plaques, faces painted once ── */
static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  rl_paint_face(face, px);
}

static void build_cards(void) {
  bk_cards_init(RV.tree, paint, NULL);
  for (int a = 0; a < RL_ACTIONS; a++) {
    RV.job[a] = bk_card_new(RV.world, "Job", &(bk_card_desc){ .width = 1.55f, .height = 1.12f, .thickness = 0.02f, .corner = 0.05f,
                                                               .front = RL_FACE_JOB0 + a, .back = BK_FACE_BACK, .face_px = 400,
                                                               .edge = { 0.85f, 0.8f, 0.7f, 1 } });
    RV.job_token[a] = cw_node_new("MeshInstance3D", "JobToken");
    cw_node_add_child(RV.world, RV.job_token[a]);
    cw_node_set(RV.job_token[a], "primitive", cw_val_enum("CYLINDER"));
    cw_node_set(RV.job_token[a], "size", cw_val_vec3(0.22f, 0.05f, 0.22f));
    cw_node_set(RV.job_token[a], "roughness", cw_val_float(0.5f));
    cw_node_set(RV.job_token[a], "cast_shadow", cw_val_bool(true));
    cw_node_set(RV.job_token[a], "visible", cw_val_bool(false));
  }
  for (int i = 0; i < RL_OPTS; i++) {
    RV.opt[i] = bk_card_new(RV.world, "Option", &(bk_card_desc){ .width = 1.2f, .height = 0.5f, .thickness = 0.03f, .corner = 0.06f,
                                                                  .front = RL_FACE_OPT0, .back = -1, .face_px = 200,
                                                                  .edge = { 0.35f, 0.25f, 0.16f, 1 } });
    RV.opt_face[i] = RL_FACE_OPT0;
    cw_node_set(RV.opt[i], "visible", cw_val_bool(false));
  }
}

void rl_view_init(cw_tree *tree, cw_node world, cw_node cam, rl_game *g) {
  memset(&RV, 0, sizeof RV);
  RV.tree = tree, RV.world = world, RV.cam = cam, RV.g = g;
  RV.map = -1;
  rl_models_load();
  /* the table under the board */
  rl_gb *b = rl_gb_new();
  rl_gb_box(b, (t3_vec3){ 0, -0.26f, 0.4f }, (t3_vec3){ 9.5f, 0.22f, 6.0f }, 0, 0x4a2d18);
  for (int i = 0; i < 18; i++) /* planks */
    rl_gb_box(b, (t3_vec3){ 0, -0.035f, -5.4f + 0.66f * (float)i }, (t3_vec3){ 9.4f, 0.003f, 0.316f }, 0, rl_shade(0x5b3820, 0.9f + 0.2f * rnd((uint32_t)i)));
  t3_material *tm = rl_vc_material(0.7f);
  rl_mesh_node(world, "Table", rl_gb_geometry(b), &tm, 1, false);
  t3_release(tm);
  rl_gb_free(b);
  for (int m = 0; m < RL_MAPS; m++) build_board(m);
  build_train();
  build_ghost();
  build_cards();
  rl_tips_init();
  bk_deltas_init(&RV.deltas);
  RV.deltas.rise = 0.03f; /* a short rise: it stays under its panel */
  rl_sound_init();
}

void rl_view_start(void) {
  const rl_state *s = rl_game_state(RV.g);
  if (RV.map != s->map) {
    for (int m = 0; m < RL_MAPS; m++) cw_node_set(RV.board[m].root, "visible", cw_val_bool(m == s->map));
    RV.map = s->map;
    /* the camera frames the board, the job cards and the option row */
    cw_vec2 h = rl_board_half(s->map);
    /* wide enough for the board and the job cards beside it (68.6 degrees across at a 42 degree field) */
    float w = 2 * h.x + 2.3f, d = w * 0.5f / 0.682f * 1.2f;
    /* and deep enough that the far edge stays under the seat panels: the two-seat map is deeper for its width and
     * ran up under them (its far edge no higher than the large map's, 42 degrees below the camera's level) */
    float d_deep = 0.9004f * (1.05f + h.y) / (0.83f - 0.9004f * 0.56f);
    if (d_deep > d) d = d_deep;
    t3_vec3 tgt = { 0.1f, 0, 1.05f };
    cw_node3d_set_position(RV.cam, (t3_vec3){ tgt.x, tgt.y + d * 0.83f, tgt.z + d * 0.56f });
    cw_node3d_look_at(RV.cam, tgt, (t3_vec3){ 0, 1, 0 });
  }
  board_view *bv = &RV.board[s->map];
  for (int h = 0; h < RL_MAX_HEX; h++) {
    if (cw_node_valid(bv->tile[h])) cw_node_set(bv->tile[h], "visible", cw_val_bool(false));
    bv->tile_key[h] = -1;
    if (cw_node_valid(bv->decor[h])) cw_node_set(bv->decor[h], "visible", cw_val_bool(true));
  }
  for (int k = 0; k < RL_MAX_SET; k++)
    for (int i = 0; i < RL_CITY_CUBES; i++) bv->cube_shown[k][i] = 0;
  RV.train_on = false;
  RV.haul_seen = 0;
  for (int p = 0; p < RL_MAX_PLAYERS; p++) {
    bk_counter_init(&RV.money[p], s->p[p].money);
    bk_counter_init(&RV.points[p], s->p[p].points);
    RV.shown_income[p] = s->p[p].income;
  }
  RV.log_at = 0;
  rl_sound_pace(RV.g->fast ? 3 : 1); /* CPUs without pauses: fewer, sparser sounds, no cursor ticks */
  RV.snd_decisions = RV.g->decisions, RV.snd_turn = bk_match_turn(RV.g->match), RV.snd_target = -1, RV.snd_over = false;
}

const rl_view_stats *rl_view_stats_get(void) { return &RV.stats; }

/* ── per frame ── */
static void sfx(rl_sound k, float pitch) {
  if (rl_sound_play(k, pitch)) RV.stats.sounds++;
}

/* the sounds of choices: the cursor hopping, a choice played (a good lifted), the turn passing, the game ending */
static void choice_sounds(void) {
  bool over = bk_match_over(RV.g->match);
  int turn = bk_match_turn(RV.g->match), tg = turn >= 0 && !over ? bk_select_target(RV.g->sel, turn) : -1;
  if (RV.g->decisions != RV.snd_decisions) sfx(rl_game_state(RV.g)->phase == RL_PH_ROUTE ? RL_SND_PICK : RL_SND_CONFIRM, 1);
  else if (!RV.g->fast && turn == RV.snd_turn && tg >= 0 && RV.snd_target >= 0 && tg != RV.snd_target) sfx(RL_SND_HOP, 1);
  if (!over && turn >= 0 && turn != RV.snd_turn && RV.snd_turn >= 0) sfx(RL_SND_TURN, 1);
  if (over && !RV.snd_over) sfx(RL_SND_END, 1);
  RV.snd_decisions = RV.g->decisions, RV.snd_turn = turn, RV.snd_target = tg, RV.snd_over = over;
}

static float ease_out_back(float t) {
  const float c1 = 1.4f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}

static void sync_tiles(float dt) {
  const rl_state *s = rl_game_state(RV.g);
  board_view *bv = &RV.board[s->map];
  const rl_map_def *m = rl_map(s->map);
  for (int h = 0; h < m->nhex; h++) {
    int link = s->tile_link[h];
    int key = link >= 0 ? (s->link[link].owner * 64 + pair_key(s->tile_in[h], s->tile_out[h])) : -1;
    if (key != bv->tile_key[h]) {
      if (cw_node_valid(bv->tile[h])) cw_node_free(bv->tile[h]), bv->tile[h] = (cw_node){ 0 };
      bv->tile_key[h] = key;
      if (key >= 0) {
        int owner = s->link[link].owner;
        if (!RV.ballast[owner]) {
          RV.ballast[owner] = rl_flat_material(rl_mix(0x8c8478, RL_SEAT_RGB[owner], 0.75f), 0.95f, 0);
          RV.wood = rl_flat_material(0x6b4a2e, 0.85f, 0);
          RV.steel = rl_flat_material(0xc9c9cf, 0.35f, 0.75f);
        }
        t3_material *mats[3] = { RV.ballast[owner], RV.wood, RV.steel };
        bv->tile[h] = rl_mesh_node(bv->root, "Tile", rl_track_geometry(s->tile_in[h], s->tile_out[h], m->terrain[h] == RL_T_RIVER), mats, 3, true);
        bv->tile_t[h] = 0;
        RV.stats.tiles_shown++;
      }
      if (cw_node_valid(bv->decor[h])) cw_node_set(bv->decor[h], "visible", cw_val_bool(key < 0));
    }
    if (key >= 0) { /* it drops in, lands with a small bounce and settles */
      float t0 = bv->tile_t[h];
      bv->tile_t[h] += dt;
      float t = bv->tile_t[h] / 0.45f;
      if (t0 / 0.45f < 1 && t >= 1) RV.stats.tiles_landed++, sfx(RL_SND_LAND, 0.94f + 0.12f * rnd((uint32_t)h * 31u));
      if (t > 1) t = 1;
      float y = rl_ground(m->terrain[h]) + 0.55f * (1 - ease_out_back(t)) + (t < 1 ? 0 : 0);
      t3_vec3 c = rl_hex_at(s->map, h, 0);
      cw_node3d_set_position(bv->tile[h], (t3_vec3){ c.x, y, c.z });
      cw_node3d_set_rotation(bv->tile[h], (t3_vec3){ 0, 0.4f * (1 - t) * (1 - t), 0 });
    }
  }
}

static void sync_settlements(float dt) {
  const rl_state *s = rl_game_state(RV.g);
  board_view *bv = &RV.board[s->map];
  const rl_map_def *m = rl_map(s->map);
  int turn = bk_match_turn(RV.g->match);
  int lift_city = s->phase == RL_PH_ROUTE ? s->good_city : -1, lift_slot = s->good_slot;
  for (int k = 0; k < m->nset; k++) {
    bool city = s->set_kind[k] == RL_CITY;
    settlement_view *cv = &bv->set[k][RL_CITY];
    cw_node_set(cv->root, "visible", cw_val_bool(city));
    if (cw_node_valid(bv->set[k][RL_TOWN].root)) cw_node_set(bv->set[k][RL_TOWN].root, "visible", cw_val_bool(!city));
    uint32_t ring = city ? RL_GOODS_RGB[s->set_color[k]] : 0x8a7d6e;
    settlement_view *rv = city ? cv : &bv->set[k][RL_TOWN];
    rv->roof->color = rl_lin(ring);
    rv->edge->color = rl_lin(rl_ring_edge(ring));
    /* windows: a warm glow that swells when a good arrives and fades back */
    for (int kind = 0; kind < 2; kind++) {
      settlement_view *sv = &bv->set[k][kind];
      if (!sv->win) continue;
      if (sv->glow > 0) sv->glow -= dt * 0.7f;
      if (sv->glow < 0) sv->glow = 0;
      float g = sv->glow > 1 ? 1 : sv->glow;
      float swell = g * g * (3 - 2 * g);
      sv->win->emissive_intensity = 0.45f + 3.2f * swell;
    }
    for (int i = 0; i < RL_CITY_CUBES; i++) {
      cw_node q = bv->cube[k][i];
      int c = s->cube[k][i];
      if (c != bv->cube_shown[k][i]) {
        if (c) {
          cw_color col = cw_hex((RL_GOODS_RGB[c - 1] << 8) | 0xff);
          cw_node_set(q, "color", cw_val_color(col.r, col.g, col.b, 1));
          if (!bv->cube_shown[k][i]) bv->cube_t[k][i] = 0, sfx(RL_SND_GOOD, 0.9f + 0.05f * (float)c);
        }
        bv->cube_shown[k][i] = (uint8_t)c;
        cw_node_set(q, "visible", cw_val_bool(c != 0));
      }
      if (!c) continue;
      bv->cube_t[k][i] += dt;
      float t = bv->cube_t[k][i] / 0.5f;
      if (t > 1) t = 1;
      t3_vec3 p = rl_good_at(s->map, k, i);
      p.y += 0.7f * (1 - t) * (1 - t);
      if (k == lift_city && i == lift_slot) p.y += 0.12f + 0.02f * sinf((float)cw_time() * 2.5f);
      cw_node3d_set_position(q, p);
      int tg = turn >= 0 ? bk_select_target(RV.g->sel, turn) : -1;
      bool hover = tg >= 0 && RV.g->tmove[tg] == rl_mv(RL_MV_GOOD, k, i);
      cw_node3d_set_scale(q, hover ? (t3_vec3){ 1.25f, 1.25f, 1.25f } : (t3_vec3){ 1, 1, 1 });
    }
  }
}

/* the route's path through the world: settlement to settlement over its links' tiles */
static int route_path(const rl_state *s, int src, const rl_route *r, t3_vec3 *out, int cap) {
  const rl_map_def *m = rl_map(s->map);
  int n = 0, at = src;
  t3_vec3 c = rl_hex_at(s->map, m->set_hex[at], TRACK_H + 0.02f);
  out[n++] = c;
  for (int i = 0; i < r->n; i++) {
    const rl_link *l = &s->link[r->link[i]];
    int8_t hx[RL_MAX_HEX];
    int nh = rl_link_hexes(s, r->link[i], hx, RL_MAX_HEX);
    bool fwd = l->from == at;
    for (int j = 0; j < nh; j++) {
      int h = hx[fwd ? j : nh - 1 - j];
      t3_vec3 hc = rl_hex_at(s->map, h, TRACK_H + 0.02f);
      for (int k = 0; k <= 6 && n < cap - 1; k++) {
        float t = (float)k / 6;
        t3_vec3 p = rl_curve(s->tile_in[h], s->tile_out[h], fwd ? t : 1 - t);
        out[n++] = (t3_vec3){ hc.x + p.x, hc.y, hc.z + p.z };
      }
    }
    at = fwd ? l->to : l->from;
    if (n < cap) out[n++] = rl_hex_at(s->map, m->set_hex[at], TRACK_H + 0.02f);
  }
  return n;
}

static t3_vec3 path_at(const t3_vec3 *p, const float *acc, int n, float d, t3_vec3 *dir) {
  int i = 1;
  while (i < n - 1 && acc[i] < d) i++;
  float seg = acc[i] - acc[i - 1], f = seg > 1e-6f ? (d - acc[i - 1]) / seg : 0;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  *dir = (t3_vec3){ p[i].x - p[i - 1].x, 0, p[i].z - p[i - 1].z };
  return (t3_vec3){ p[i - 1].x + (p[i].x - p[i - 1].x) * f, p[i - 1].y + (p[i].y - p[i - 1].y) * f, p[i - 1].z + (p[i].z - p[i - 1].z) * f };
}

static void place_car(cw_node n, t3_vec3 p, t3_vec3 dir) {
  cw_node3d_set_position(n, p);
  cw_node3d_set_scale(n, (t3_vec3){ RL_TRAIN_SCALE, RL_TRAIN_SCALE, RL_TRAIN_SCALE });
  cw_node3d_set_rotation(n, (t3_vec3){ 0, atan2f(-dir.z, dir.x), 0 });
}

static void run_trains(float dt) {
  const rl_state *s = rl_game_state(RV.g);
  if (!RV.train_on && RV.haul_seen < RV.g->haul_n) { /* the next haul: a train along its route */
    const rl_haul_event *e = &RV.g->haul[RV.haul_seen++];
    RV.train_n = route_path(s, e->src, &e->route, RV.train_path, RL_PATH_MAX);
    RV.train_acc[0] = 0;
    for (int i = 1; i < RV.train_n; i++)
      RV.train_acc[i] = RV.train_acc[i - 1] + hypotf(RV.train_path[i].x - RV.train_path[i - 1].x, RV.train_path[i].z - RV.train_path[i - 1].z);
    float len = RV.train_acc[RV.train_n - 1];
    RV.train_time = len / 1.6f;
    if (RV.train_time < 1.8f) RV.train_time = 1.8f;
    if (RV.train_time > 4.5f) RV.train_time = 4.5f;
    RV.train_t = 0;
    RV.train_on = true;
    RV.train_dest = e->route.dest;
    RV.train_seat = e->seat;
    RV.train_arrived = false;
    RV.train_accent->color = rl_lin(RL_SEAT_RGB[e->seat]);
    cw_color col = cw_hex((RL_GOODS_RGB[e->color] << 8) | 0xff);
    cw_node_set(RV.wagon_good, "color", cw_val_color(col.r, col.g, col.b, 1));
    RV.stats.trains_run++;
  }
  if (RV.train_on) {
    RV.train_t += dt;
    float len = RV.train_acc[RV.train_n - 1];
    float u = RV.train_t / RV.train_time;
    if (u > 1) u = 1;
    float e = u * u * (3 - 2 * u); /* pull away, run, ease into the station */
    /* it leaves from the source's station and stops at the destination's, its nose at the platform: the ends of the
     * path (the settlements' middles) trimmed by STOP */
    const float STOP = 0.4f;
    float d = len > 2 * STOP + 0.1f ? STOP + e * (len - 2 * STOP) : e * len;
    t3_vec3 dir, dir2;
    t3_vec3 p = path_at(RV.train_path, RV.train_acc, RV.train_n, d, &dir);
    t3_vec3 q = path_at(RV.train_path, RV.train_acc, RV.train_n, d - WAGON_GAP < 0 ? 0 : d - WAGON_GAP, &dir2);
    place_car(RV.loco, p, dir);
    RV.train_last = p, RV.train_last_dir = dir;
    place_car(RV.wagon, q, dir2);
    cw_node_set(RV.loco, "visible", cw_val_bool(true));
    cw_node_set(RV.wagon, "visible", cw_val_bool(true));
    /* smoke from the chimney while running */
    RV.puff_clock += dt;
    if (u < 1 && RV.puff_clock > 0.16f) {
      RV.puff_clock = 0;
      int i = RV.puff_next++ % RL_PUFFS;
      float yaw = atan2f(-dir.z, dir.x);
      RV.puff_at[i] = (t3_vec3){ p.x + 0.18f * cosf(yaw), p.y + 0.26f, p.z - 0.18f * sinf(yaw) };
      RV.puff_age[i] = 0.001f;
      if (RV.puff_next % 2) sfx(RL_SND_CHUFF, 0.9f + 0.2f * rnd((uint32_t)RV.puff_next));
    }
    if (u >= 1 && !RV.train_arrived) {
      RV.train_arrived = true;
      board_view *bv = &RV.board[s->map];
      bv->set[RV.train_dest][RL_CITY].glow = 1.6f;
      if (cw_node_valid(bv->set[RV.train_dest][RL_TOWN].root)) bv->set[RV.train_dest][RL_TOWN].glow = 1.6f;
      RV.stats.trains_arrived++;
      RV.stats.glow_peaks++;
      sfx(RL_SND_WHISTLE, 1);
    }
    if (RV.train_t > RV.train_time + 0.7f) {
      RV.train_on = false;
      cw_node_set(RV.loco, "visible", cw_val_bool(false));
      cw_node_set(RV.wagon, "visible", cw_val_bool(false));
    }
  }
  for (int i = 0; i < RL_PUFFS; i++) {
    if (RV.puff_age[i] <= 0) { cw_node_set(RV.puff[i], "visible", cw_val_bool(false)); continue; }
    RV.puff_age[i] += dt;
    float a = RV.puff_age[i] / 1.4f;
    if (a >= 1) { RV.puff_age[i] = 0; continue; }
    float sc = 0.5f + 1.6f * a;
    cw_node3d_set_position(RV.puff[i], (t3_vec3){ RV.puff_at[i].x + 0.08f * a, RV.puff_at[i].y + 0.35f * a, RV.puff_at[i].z });
    cw_node3d_set_scale(RV.puff[i], (t3_vec3){ sc, sc, sc });
    RV.puff_mat[i]->opacity = 0.55f * (1 - a) * (a < 0.15f ? a / 0.15f : 1);
    cw_node_set(RV.puff[i], "visible", cw_val_bool(true));
  }
}

static void sync_cards(float dt) {
  (void)dt;
  const rl_state *s = rl_game_state(RV.g);
  int turn = bk_match_turn(RV.g->match);
  bool person = turn >= 0 && !rl_game_is_cpu(RV.g, turn);
  for (int a = 0; a < RL_ACTIONS; a++) {
    t3_vec3 at = rl_act_at(s->map, a);
    float glow = turn >= 0 ? bk_select_glow(RV.g->sel, turn, RL_T_ACT0 + a) : 0;
    bool free_ = s->action_owner[a] < 0;
    at.y += free_ && s->phase == RL_PH_ACTION ? 0.1f * glow : 0;
    float sc = free_ && s->phase == RL_PH_ACTION ? 1 + 0.1f * glow : 1;
    cw_node3d_set_position(RV.job[a], at);
    cw_node3d_set_scale(RV.job[a], (t3_vec3){ sc, sc, sc });
    cw_node3d_set_rotation(RV.job[a], (t3_vec3){ 0, 0, 0 });
    bool owned = !free_;
    cw_node_set(RV.job_token[a], "visible", cw_val_bool(owned));
    if (owned) {
      cw_color c = cw_hex((RL_SEAT_RGB[s->action_owner[a]] << 8) | 0xff);
      cw_node_set(RV.job_token[a], "color", cw_val_color(c.r, c.g, c.b, 1));
      cw_node3d_set_position(RV.job_token[a], (t3_vec3){ at.x - 0.89f, at.y + 0.04f, at.z }); /* beside the card, its words clear */
    }
  }
  for (int i = 0; i < RL_OPTS; i++) {
    bool on = RV.g->tmove[RL_T_OPT0 + i] != BK_MOVE_NONE && !bk_match_over(RV.g->match);
    cw_node_set(RV.opt[i], "visible", cw_val_bool(on));
    if (!on) continue;
    int face = rl_option_face(s, RV.g->tmove[RL_T_OPT0 + i]);
    if (face != RV.opt_face[i]) bk_card_set_front(RV.opt[i], face), RV.opt_face[i] = face;
    float glow = turn >= 0 ? bk_select_glow(RV.g->sel, turn, RL_T_OPT0 + i) : 0;
    t3_vec3 at = rl_opt_at(s->map, i, rl_opt_count(s->phase));
    at.y += 0.08f * glow * (person ? 1.0f : 0.7f);
    float sc = 1 + 0.12f * glow;
    cw_node3d_set_position(RV.opt[i], at);
    cw_node3d_set_scale(RV.opt[i], (t3_vec3){ sc, sc, sc });
    cw_node3d_set_rotation(RV.opt[i], (t3_vec3){ -0.35f, 0, 0 });
  }
}

static void sync_cursor(float dt) {
  (void)dt;
  const rl_state *s = rl_game_state(RV.g);
  int turn = bk_match_turn(RV.g->match);
  int tg = turn >= 0 && !bk_match_over(RV.g->match) ? bk_select_target(RV.g->sel, turn) : -1;
  bool show = tg >= 0 && RV.g->tmove[tg] != BK_MOVE_NONE && !(RV.g->help_open && !rl_game_is_cpu(RV.g, turn));
  cw_node_set(RV.marker, "visible", cw_val_bool(show));
  cw_node_set(RV.pointer, "visible", cw_val_bool(show));
  bool ghost = false, beads = false;
  if (show) {
    t3_vec3 at = RV.g->tpos[tg];
    float bob = 0.03f * sinf((float)cw_time() * 2.2f);
    cw_color c = cw_hex((RL_SEAT_RGB[turn] << 8) | 0xff);
    float ring = tg < RL_T_SITE0 ? 0.0f : 0.2f;
    cw_node3d_set_position(RV.marker, (t3_vec3){ at.x, at.y + 0.005f, at.z });
    cw_node_set(RV.marker, "visible", cw_val_bool(ring > 0));
    cw_node_set(RV.marker, "color", cw_val_color(c.r, c.g, c.b, 1));
    cw_node_set(RV.marker, "emissive", cw_val_color(c.r * 0.6f, c.g * 0.6f, c.b * 0.6f, 1));
    cw_node3d_set_position(RV.pointer, (t3_vec3){ at.x, at.y + (tg < RL_T_SITE0 ? 0.42f : 0.32f) + bob, at.z });
    cw_node3d_set_scale(RV.pointer, tg < RL_T_SITE0 ? (t3_vec3){ 1.6f, 1.6f, 1.6f } : (t3_vec3){ 1, 1, 1 });
    cw_node_set(RV.pointer, "color", cw_val_color(c.r, c.g, c.b, 1));
    cw_node_set(RV.pointer, "emissive", cw_val_color(c.r * 0.7f, c.g * 0.7f, c.b * 0.7f, 1));
    bk_move m = RV.g->tmove[tg];
    int k = rl_mv_kind(m);
    /* previews: the tile a build would lay, the route a haul would take */
    if (k == RL_MV_START || k == RL_MV_EXIT) {
      int h, e, d;
      if (k == RL_MV_START) h = rl_mv_a(m), e = rl_mv_b(m), d = (e + 3) % 6;
      else h = rl_next_tile(s, turn, &e, NULL), d = rl_mv_a(m);
      if (h >= 0 && e >= 0) {
        for (int i = 0; i < 36; i++)
          if (cw_node_valid(RV.ghost_pair[i])) cw_node_set(RV.ghost_pair[i], "visible", cw_val_bool(i == pair_key(e, d)));
        t3_vec3 c3 = rl_hex_at(s->map, h, 0.005f);
        cw_node3d_set_position(RV.ghost, c3);
        ghost = true;
      }
    }
    if (k == RL_MV_DEST) {
      rl_route r[RL_MAX_ROUTES];
      int nr = rl_routes(s, s->good_city, s->good_slot, turn, r, RL_MAX_ROUTES);
      for (int i = 0; i < nr; i++)
        if (r[i].dest == rl_mv_a(m)) {
          t3_vec3 path[RL_PATH_MAX];
          float acc[RL_PATH_MAX];
          int n = route_path(s, s->good_city, &r[i], path, RL_PATH_MAX);
          acc[0] = 0;
          for (int j = 1; j < n; j++) acc[j] = acc[j - 1] + hypotf(path[j].x - path[j - 1].x, path[j].z - path[j - 1].z);
          float len = acc[n - 1], step = 0.16f, drift = fmodf((float)cw_time() * 0.25f, step);
          int nb = 0;
          for (float d = drift; d < len && nb < RL_BEADS; d += step, nb++) {
            t3_vec3 dir, p = path_at(path, acc, n, d, &dir);
            int owner = -1;
            (void)owner;
            cw_node3d_set_position(RV.bead[nb], (t3_vec3){ p.x, p.y + 0.06f, p.z });
            cw_node_set(RV.bead[nb], "color", cw_val_color(c.r, c.g, c.b, 1));
            cw_node_set(RV.bead[nb], "emissive", cw_val_color(c.r * 0.8f, c.g * 0.8f, c.b * 0.8f, 1));
            cw_node_set(RV.bead[nb], "visible", cw_val_bool(true));
          }
          for (int j = nb; j < RL_BEADS; j++) cw_node_set(RV.bead[j], "visible", cw_val_bool(false));
          beads = nb > 0;
          RV.stats.route_shown++;
        }
    }
  }
  if (!beads)
    for (int j = 0; j < RL_BEADS; j++) cw_node_set(RV.bead[j], "visible", cw_val_bool(false));
  cw_node_set(RV.ghost, "visible", cw_val_bool(ghost));
  if (ghost) RV.stats.ghost_shown++;
}

/* queue a score change at a panel spot (0 money, 1 points); a full queue folds into its last entry */
static void queue_delta(int p, int which, int d) {
  int *n = &RV.dq_n[p][which];
  if (*n < 8) RV.dq[p][which][(*n)++] = d;
  else RV.dq[p][which][7] += d;
}
#define RL_DELTA_GAP 1.45f /* seconds between two changes at one spot: the first is gone before the next shows */
static void show_deltas(float dt) {
  for (int p = 0; p < RL_MAX_PLAYERS; p++)
    for (int w = 0; w < 2; w++) {
      RV.dq_wait[p][w] += dt;
      if (!RV.dq_n[p][w] || RV.dq_wait[p][w] < RL_DELTA_GAP) continue;
      int d = RV.dq[p][w][0];
      memmove(&RV.dq[p][w][0], &RV.dq[p][w][1], sizeof(int) * 7);
      RV.dq_n[p][w]--;
      RV.dq_wait[p][w] = 0;
      if (d) bk_deltas_add(&RV.deltas, rl_hud_panel_point(p, w), d, w ? cw_hex((RL_SEAT_RGB[p] << 8) | 0xff) : cw_hex(0xf2d27aff));
    }
}
static void sync_scores(void) {
  const rl_state *s = rl_game_state(RV.g);
  for (int p = 0; p < s->players; p++) {
    if (s->p[p].points != RV.points[p].target) {
      if (s->p[p].points > RV.points[p].target) sfx(RL_SND_POINT, 1);
      queue_delta(p, 1, s->p[p].points - RV.points[p].target);
      bk_counter_set(&RV.points[p], s->p[p].points);
    }
    if (s->p[p].money != RV.money[p].target) {
      if (s->p[p].money > RV.money[p].target) sfx(RL_SND_COIN, 1);
      queue_delta(p, 0, s->p[p].money - RV.money[p].target);
      bk_counter_set(&RV.money[p], s->p[p].money);
    }
  }
}

/* the models' numbers (rl.town_*): the current map's cities, their screen boxes at the table camera */
static void model_stats(void) {
  const rl_state *s = rl_game_state(RV.g);
  /* the clearances, over the map's cities and towns; SMOKESTACK_TOWN_GROW=<f> (a test switch) measures buildings f times
   * the size, the control that must fail */
  const char *gs = cw_test_env("SMOKESTACK_TOWN_GROW");
  float grow = gs && *gs ? strtof(gs, NULL) : 1.0f;
  static int clear_map = -1;
  static float clear_grow = 0;
  if (clear_map != s->map || clear_grow != grow) {
    clear_map = s->map, clear_grow = grow;
    const rl_map_def *cm = rl_map(s->map);
    float clear[4] = { 1e9f, 1e9f, 1e9f, 1e9f }, base = 1e9f;
    for (int k = 0; k < cm->nset; k++)
      for (int kind = 0; kind < 2; kind++) {
        const settlement_view *sv = &RV.board[s->map].set[k][kind];
        if (!cw_node_valid(sv->root)) continue;
        float c4[4], b;
        town_clearance(s->map, k, kind, sv->flip, grow, c4, &b);
        for (int i = 0; i < 4; i++) clear[i] = fminf(clear[i], c4[i]);
        base = fminf(base, b);
      }
    for (int i = 0; i < 4; i++) RV.stats.town_clear_mm[i] = (int32_t)lroundf(clear[i] * 1e3f);
    RV.stats.town_base_mm = (int32_t)lroundf(base * 1e3f);
  }
  if (RV.town_px_map == s->map + 1) return;
  RV.town_px_map = s->map + 1;
  const rl_map_def *m = rl_map(s->map);
  board_view *bv = &RV.board[s->map];
  double tris = 0, cm2 = 0, mm = 0, px = 0;
  int n = 0;
  cw_rect vp = { 0, 0, 1920, 1080 };
  for (int k = 0; k < m->nset; k++) {
    const settlement_view *sv = &bv->set[k][RL_CITY];
    if (!cw_node_valid(sv->root)) continue;
    t3_vec3 c = rl_hex_at(s->map, m->set_hex[k], 0), lo = sv->lo, hi = sv->hi;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 8; i++) {
      t3_vec3 p = { c.x + (i & 1 ? hi.x : lo.x), c.y + (i & 2 ? hi.y : lo.y), c.z + (i & 4 ? hi.z : lo.z) };
      cw_vec2 q = cw_camera3d_world_to_screen(RV.cam, vp, p, NULL);
      x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
    }
    tris += sv->tris, cm2 += (hi.x - lo.x) * (hi.z - lo.z) * 1e4, mm += hi.y * 1e3, px += (x1 - x0) * (y1 - y0);
    n++;
  }
  if (!n) return;
  RV.stats.town_tris = (int32_t)lround(tris / n), RV.stats.town_cm2 = (int32_t)lround(cm2 / n);
  RV.stats.town_mm = (int32_t)lround(mm / n), RV.stats.town_px = (int32_t)lround(px / n);
}

/* rl.ring_px: per city, for each of the ring's three far corners (far left, far, far right: the neighbouring hexes, some
 * raised, lie behind them), four screen points along a line out from the centre through the corner (the plaza, the inner
 * edge line, the ring, the outer edge line) for tests/smokestack-models.mjs to read the colours at. A building can stand
 * in front of a corner's points (the bigger buildings cover the far left corner's plaza in some cities): the test takes,
 * city by city, a corner it sees clear */
static void ring_points(void) {
  const rl_state *s = rl_game_state(RV.g);
  const rl_map_def *m = rl_map(s->map);
  static const float R[4] = { 0.72f, 0.78f, 0.865f, 0.95f }, CORNERS[3] = { 210, 270, 330 };
  cw_rect vp = { 0, 0, 1920, 1080 };
  for (int k = 0; k < 16; k++)
    for (int ci = 0; ci < 3; ci++) {
      float a = CORNERS[ci] * (float)M_PI / 180.0f;
      for (int i = 0; i < 4; i++) {
        int32_t *o = &RV.stats.ring_px[(k * 3 + ci) * 8 + i * 2];
        o[0] = o[1] = -1;
        if (k >= m->nset || s->set_kind[k] != RL_CITY) continue;
        t3_vec3 c = rl_hex_at(s->map, m->set_hex[k], 0.0045f);
        t3_vec3 p = { c.x + cosf(a) * R[i] * RL_HEX_SIZE, c.y, c.z + sinf(a) * R[i] * RL_HEX_SIZE };
        cw_vec2 q = cw_camera3d_world_to_screen(RV.cam, vp, p, NULL);
        o[0] = (int32_t)lroundf(q.x), o[1] = (int32_t)lroundf(q.y);
      }
    }
}

/* SMOKESTACK_CAM (a test switch for close-ups): "city" frames the map's first city, "train" the locomotive (which then
 * stays where its last haul ended) */
static void test_camera(void) {
  const char *cam = cw_test_env("SMOKESTACK_CAM");
  if (!cam || !cam[0]) return;
  const rl_state *s = rl_game_state(RV.g);
  const rl_map_def *m = rl_map(s->map);
  t3_vec3 tgt, off;
  if (!strcmp(cam, "city")) {
    int k = 0;
    while (k < m->nset - 1 && s->set_kind[k] != RL_CITY) k++;
    tgt = rl_hex_at(s->map, m->set_hex[k], 0.1f), off = (t3_vec3){ 0.45f, 0.95f, 1.05f };
  } else if (!strcmp(cam, "train")) {
    if (RV.stats.trains_run == 0) return;
    float dl = hypotf(RV.train_last_dir.x, RV.train_last_dir.z);
    float fx = dl > 1e-6f ? RV.train_last_dir.x / dl : 1, fz = dl > 1e-6f ? RV.train_last_dir.z / dl : 0;
    float sx = -fz, sz = fx; /* the side toward the table camera: a three-quarter view from ahead */
    if (sz < 0) sx = -sx, sz = -sz;
    tgt = (t3_vec3){ RV.train_last.x - 0.1f * fx, RV.train_last.y + 0.1f, RV.train_last.z - 0.1f * fz };
    off = (t3_vec3){ 0.5f * fx + 0.55f * sx, 0.32f, 0.5f * fz + 0.55f * sz };
    cw_node_set(RV.loco, "visible", cw_val_bool(true));
    cw_node_set(RV.wagon, "visible", cw_val_bool(true));
  } else CW_FATAL("smokestack: SMOKESTACK_CAM=%s: city or train", cam);
  cw_node3d_set_position(RV.cam, (t3_vec3){ tgt.x + off.x, tgt.y + off.y, tgt.z + off.z });
  cw_node3d_look_at(RV.cam, tgt, (t3_vec3){ 0, 1, 0 });
}

void rl_view_update(float dt) {
  if (!RV.g->match) return;
  model_stats();
  ring_points();
  sync_tiles(dt);
  sync_settlements(dt);
  run_trains(dt);
  sync_cards(dt);
  sync_cursor(dt);
  sync_scores();
  choice_sounds();
  for (int p = 0; p < RL_MAX_PLAYERS; p++) bk_counter_update(&RV.money[p], dt), bk_counter_update(&RV.points[p], dt);
  show_deltas(dt);
  bk_deltas_update(&RV.deltas, dt);
  bk_select_update(RV.g->sel, dt);
  test_camera();
}
