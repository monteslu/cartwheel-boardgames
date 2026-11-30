/* Tideholm view (view.h): the round sea board on its table, the island dealt each match, its number tokens and
 * harbours, the corsair's ship, paths, hamlets and towns, two dice, the cursor and its ghosts, the plaques. The HUD is
 * in hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/render3d.h"
#include "geom.h"
#include "sound.h"
#include "view_internal.h"

th_view_state TV;

const uint32_t TH_SEAT_RGB[TH_MAX_PLAYERS] = { 0xd5523f, 0x3f7fd6, 0x4fa65a, 0xe2b13c };
const uint32_t TH_RES_RGB[TH_RES] = { 0x3f7a3c, 0xb8633a, 0x2f8f86, 0xe9e4d6, 0x4a4d57 };
/* land colours by terrain (sea, pinewood, clay pits, kelp shallows, salt flats, basalt cliffs, dunes) */
static const uint32_t LAND_RGB[7] = { 0x2b6f8f, 0x55803f, 0xbd7448, 0x3e9e8e, 0xf6f1e4, 0x575b66, 0xdcc08a };
/* salt flats are near white: their tiles are drawn lighter than the rest */
static const float LAND_TOP[7] = { 0, 0.15f, 0.13f, 0.06f, 0.09f, 0.21f, 0.11f };

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static float ease_out_back(float t) {
  const float c1 = 1.5f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}
static float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static void set_vis(cw_node n, bool v) { cw_node_set(n, "visible", cw_val_bool(v)); }
static void set_col(cw_node n, uint32_t rgb, float emit) {
  cw_color c = cw_hex((rgb << 8) | 0xff);
  cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(n, "emissive", cw_val_color(c.r * emit, c.g * emit, c.b * emit, 1));
}
static cw_node prim(cw_node parent, const char *name, const char *kind, t3_vec3 size, uint32_t rgb, float rough) {
  cw_node q = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, q);
  cw_node_set(q, "primitive", cw_val_enum(kind));
  cw_node_set(q, "size", cw_val_vec3(size.x, size.y, size.z));
  cw_node_set(q, "roughness", cw_val_float(rough));
  cw_node_set(q, "cast_shadow", cw_val_bool(true));
  set_col(q, rgb, 0);
  return q;
}

static float cell_top(const th_state *s, int c) { return c >= 0 ? LAND_TOP[s->terrain[c]] : 0; }
static float vert_top(const th_state *s, int v) {
  const th_geo *G = th_geometry();
  float t = 0;
  for (int i = 0; i < 3; i++) {
    int c = G->v_cell[v][i];
    if (c >= 0 && cell_top(s, c) > t) t = cell_top(s, c);
  }
  return t;
}
static float edge_top(const th_state *s, int e) {
  const th_geo *G = th_geometry();
  float a = cell_top(s, G->e_cell[e][0]), b = cell_top(s, G->e_cell[e][1]);
  return a > b ? a : b;
}

/* ── models ── */
static t3_geometry *hex_geometry(int t) {
  th_gb *b = th_gb_new();
  float top = LAND_TOP[t];
  uint32_t side = t == 5 ? 0x3c3f47 : t == 3 ? 0x2f7d70 : th_shade(LAND_RGB[t], 0.62f);
  th_gb_prism(b, (t3_vec3){ 0, 0, 0 }, 0.985f, 6, (float)M_PI / 6, -0.04f, top, 0xffffff, side);
  /* a darker lip round the top edge so neighbouring lands of one kind still read as hexes */
  th_gb_ring(b, (t3_vec3){ 0, 0, 0 }, 0.9f, 0.985f, 6, (float)M_PI / 6, top + 0.002f, th_shade(0xffffff, 0.8f));
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}

/* the decor of a land kind: between the corners and the token in the middle */
static t3_geometry *decor_geometry(int t, int variant) {
  th_gb *b = th_gb_new();
  uint32_t sd = (uint32_t)(t * 977 + variant * 131);
  float top = LAND_TOP[t];
  int n = t == 5 ? 9 : t == 1 ? 10 : 7;
  for (int k = 0; k < n; k++) {
    float a = (float)k * 2 * (float)M_PI / (float)n + 0.5f * rnd(sd + (uint32_t)k), r = 0.42f + 0.2f * rnd(sd + 50 + (uint32_t)k);
    t3_vec3 p = { r * cosf(a), top, r * sinf(a) };
    float s = 0.8f + 0.45f * rnd(sd + 90 + (uint32_t)k);
    switch (t) {
    case 1: /* pinewood: tall dark pines */
      th_gb_cyl(b, p, (t3_vec3){ p.x, top + 0.06f * s, p.z }, 0.018f, 5, 0x5a3c22);
      th_gb_cone(b, (t3_vec3){ p.x, top + 0.05f * s, p.z }, 0.1f * s, 0.2f * s, 7, th_shade(0x2d5a2c, 0.85f + 0.3f * rnd(sd + (uint32_t)k * 5)));
      th_gb_cone(b, (t3_vec3){ p.x, top + 0.15f * s, p.z }, 0.075f * s, 0.17f * s, 7, th_shade(0x3a6c35, 0.9f + 0.2f * rnd(sd + (uint32_t)k * 7)));
      break;
    case 2: /* clay pits: dug hollows and stacks of drying blocks */
      if (k % 3 == 0) th_gb_prism(b, (t3_vec3){ p.x, 0, p.z }, 0.1f * s, 8, 0, top - 0.005f, top + 0.004f, 0x8a4524, 0x8a4524);
      else {
        th_gb_box(b, (t3_vec3){ p.x, top + 0.025f, p.z }, (t3_vec3){ 0.05f, 0.025f, 0.03f }, a, th_shade(0xa4502e, 0.9f + 0.2f * rnd(sd + (uint32_t)k)));
        th_gb_box(b, (t3_vec3){ p.x, top + 0.07f, p.z }, (t3_vec3){ 0.04f, 0.02f, 0.025f }, a + 0.4f, 0xb9643c);
      }
      break;
    case 3: /* kelp shallows: fronds rising from the water, a few rocks */
      if (k % 3 == 2) th_gb_dome(b, p, 0.05f * s, 0.035f * s, 6, 0x6f7a72);
      else
        for (int i = 0; i < 3; i++) {
          float ox = 0.025f * (float)(i - 1);
          t3_vec3 a0 = { p.x + ox, top, p.z + 0.01f * (float)i }, a1 = { p.x + ox * 1.8f + 0.02f, top + 0.08f * s, p.z + 0.015f },
                  a2 = { p.x + ox * 1.2f - 0.01f, top + 0.15f * s, p.z };
          th_gb_cyl(b, a0, a1, 0.009f, 4, 0x5b7a2c);
          th_gb_cyl(b, a1, a2, 0.007f, 4, 0x748a34);
        }
      break;
    case 4: /* salt flats: white heaps and shallow pans */
      if (k % 2 == 0) th_gb_cone(b, p, 0.07f * s, 0.08f * s, 9, th_shade(0xf6f3ea, 0.95f + 0.05f * rnd(sd + (uint32_t)k)));
      else th_gb_box(b, (t3_vec3){ p.x, top + 0.003f, p.z }, (t3_vec3){ 0.09f, 0.003f, 0.07f }, a, 0xbcd6de);
      break;
    case 5: /* basalt cliffs: clusters of hexagonal columns */
      for (int i = 0; i < 3; i++) {
        float ox = 0.05f * cosf((float)i * 2.1f + a), oz = 0.05f * sinf((float)i * 2.1f + a);
        float h = (0.06f + 0.14f * rnd(sd + (uint32_t)(k * 3 + i))) * s;
        th_gb_prism(b, (t3_vec3){ p.x + ox, 0, p.z + oz }, 0.035f, 6, 0, top, top + h, 0x6a6e78, th_shade(0x40434b, 0.9f + 0.2f * rnd(sd + (uint32_t)i)));
      }
      break;
    default: /* dunes: soft sand */
      th_gb_dome(b, p, 0.12f * s, 0.05f * s, 9, th_shade(0xd8b672, 0.95f + 0.1f * rnd(sd + (uint32_t)k)));
      break;
    }
  }
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}

/* group 0 walls (the owner's colour), 1 roof, 2 trim */
static t3_geometry *hamlet_geometry(void) {
  th_gb *b = th_gb_new();
  th_gb_group(b, 0);
  th_gb_box(b, (t3_vec3){ 0, 0.07f, 0 }, (t3_vec3){ 0.1f, 0.07f, 0.075f }, 0, 0xffffff);
  th_gb_group(b, 1);
  th_gb_gable(b, (t3_vec3){ 0, 0, 0 }, 0.12f, 0.095f, 0.14f, 0.25f, 0, 0xffffff);
  th_gb_group(b, 2);
  th_gb_box(b, (t3_vec3){ 0, 0.04f, 0.077f }, (t3_vec3){ 0.022f, 0.04f, 0.004f }, 0, 0xffffff);
  th_gb_box(b, (t3_vec3){ 0.06f, 0.26f, -0.03f }, (t3_vec3){ 0.016f, 0.04f, 0.016f }, 0, 0xffffff);
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}
static t3_geometry *town_geometry(void) {
  th_gb *b = th_gb_new();
  th_gb_group(b, 0);
  th_gb_box(b, (t3_vec3){ -0.05f, 0.09f, 0 }, (t3_vec3){ 0.12f, 0.09f, 0.1f }, 0, 0xffffff);
  th_gb_box(b, (t3_vec3){ 0.11f, 0.17f, -0.02f }, (t3_vec3){ 0.06f, 0.17f, 0.06f }, 0, 0xffffff);
  th_gb_group(b, 1);
  th_gb_gable(b, (t3_vec3){ -0.05f, 0, 0 }, 0.14f, 0.12f, 0.18f, 0.31f, 0, 0xffffff);
  th_gb_cone(b, (t3_vec3){ 0.11f, 0.34f, -0.02f }, 0.085f, 0.16f, 4, 0xffffff);
  th_gb_group(b, 2);
  th_gb_box(b, (t3_vec3){ -0.05f, 0.05f, 0.102f }, (t3_vec3){ 0.028f, 0.05f, 0.004f }, 0, 0xffffff);
  th_gb_box(b, (t3_vec3){ 0.11f, 0.25f, 0.042f }, (t3_vec3){ 0.02f, 0.03f, 0.004f }, 0, 0xffffff);
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}
static t3_geometry *path_geometry(void) {
  th_gb *b = th_gb_new();
  th_gb_group(b, 0);
  th_gb_box(b, (t3_vec3){ 0, 0.045f, 0 }, (t3_vec3){ 0.31f, 0.045f, 0.075f }, 0, 0xffffff);
  th_gb_group(b, 1);
  th_gb_box(b, (t3_vec3){ 0, 0.092f, 0 }, (t3_vec3){ 0.29f, 0.003f, 0.02f }, 0, 0xffffff);
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}
/* the corsair's ship: a black hull, a mast, a dark red sail (vertex colours) */
static t3_geometry *ship_geometry(void) {
  th_gb *b = th_gb_new();
  th_gb_box(b, (t3_vec3){ 0, 0.06f, 0 }, (t3_vec3){ 0.2f, 0.05f, 0.08f }, 0, 0x1d1a1c);
  th_gb_quad(b, (t3_vec3){ 0.2f, 0.11f, -0.08f }, (t3_vec3){ 0.31f, 0.13f, 0 }, (t3_vec3){ 0.2f, 0.11f, 0.08f }, (t3_vec3){ 0.2f, 0.01f, 0 }, 0x1d1a1c);
  th_gb_box(b, (t3_vec3){ -0.15f, 0.14f, 0 }, (t3_vec3){ 0.06f, 0.03f, 0.075f }, 0, 0x2a2426);
  th_gb_box(b, (t3_vec3){ 0, 0.112f, 0 }, (t3_vec3){ 0.19f, 0.004f, 0.075f }, 0, 0x5a4232);
  th_gb_cyl(b, (t3_vec3){ 0.02f, 0.1f, 0 }, (t3_vec3){ 0.02f, 0.52f, 0 }, 0.012f, 6, 0x3a2a1e);
  th_gb_quad(b, (t3_vec3){ 0.03f, 0.48f, -0.005f }, (t3_vec3){ 0.03f, 0.18f, -0.005f }, (t3_vec3){ 0.03f, 0.2f, 0.17f }, (t3_vec3){ 0.03f, 0.46f, 0.15f }, 0x7a2222);
  th_gb_quad(b, (t3_vec3){ 0.03f, 0.48f, 0.005f }, (t3_vec3){ 0.03f, 0.18f, 0.005f }, (t3_vec3){ 0.03f, 0.2f, -0.17f }, (t3_vec3){ 0.03f, 0.46f, -0.15f }, 0x7a2222);
  th_gb_box(b, (t3_vec3){ 0.02f, 0.54f, 0.03f }, (t3_vec3){ 0.002f, 0.025f, 0.035f }, 0, 0x111111);
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}

static cw_node building_node(cw_node parent, t3_geometry *geo, int seat) {
  t3_material *mats[3] = { TV.wall[seat], TV.roof[seat], TV.trim };
  return th_mesh_node(parent, "Building", geo, mats, 3, true);
}

/* ── the table: wood, the round sea board and its rim ── */
static void build_table(void) {
  th_gb *b = th_gb_new();
  th_gb_box(b, (t3_vec3){ 0, -0.5f, 0 }, (t3_vec3){ 16.0f, 0.22f, 11.0f }, 0, 0x4a2e1a);
  for (int i = 0; i < 36; i++)
    th_gb_box(b, (t3_vec3){ 0, -0.275f, -10.8f + 0.62f * (float)i }, (t3_vec3){ 15.9f, 0.004f, 0.3f }, 0, th_shade(0x5c3a22, 0.88f + 0.22f * rnd((uint32_t)i)));
  /* the sea: concentric bands, pale near the island, deep at the rim */
  const float R = 7.1f;
  for (int i = 0; i < 14; i++) {
    float r0 = R * (float)i / 14.0f, r1 = R * (float)(i + 1) / 14.0f, t = (float)i / 13.0f;
    th_gb_ring(b, (t3_vec3){ 0, 0, 0 }, r0, r1, 48, 0, -0.03f, th_mix(0x3a8fa6, 0x1d4f6b, t * t));
  }
  th_gb_prism(b, (t3_vec3){ 0, 0, 0 }, R, 48, 0, -0.28f, -0.035f, 0x1d4f6b, 0x2a1a10);
  /* the rim: a raised wooden ring */
  for (int i = 0; i < 48; i++) {
    float a0 = 2 * (float)M_PI * (float)i / 48, a1 = 2 * (float)M_PI * (float)(i + 1) / 48;
    t3_vec3 p0 = { R * cosf(a0), 0.04f, R * sinf(a0) }, p1 = { R * cosf(a1), 0.04f, R * sinf(a1) };
    t3_vec3 q0 = { (R + 0.32f) * cosf(a0), 0.04f, (R + 0.32f) * sinf(a0) }, q1 = { (R + 0.32f) * cosf(a1), 0.04f, (R + 0.32f) * sinf(a1) };
    th_gb_quad(b, p0, p1, q1, q0, th_shade(0x7a5230, 0.92f + 0.12f * rnd((uint32_t)i * 3)));
    th_gb_quad(b, (t3_vec3){ p0.x, -0.28f, p0.z }, (t3_vec3){ p1.x, -0.28f, p1.z }, p1, p0, 0x5a3a20);
    th_gb_quad(b, (t3_vec3){ q0.x, -0.28f, q0.z }, (t3_vec3){ q1.x, -0.28f, q1.z }, q1, q0, 0x5a3a20);
  }
  t3_material *tm = th_vc_material(0.8f);
  th_mesh_node(TV.world, "Table", th_gb_geometry(b), &tm, 1, false);
  t3_release(tm);
  th_gb_free(b);
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  th_paint_face(face, px);
}

static void build_static(void) {
  build_table();
  for (int t = 1; t <= 6; t++) {
    TV.hex_geo[t] = hex_geometry(t);
    TV.land_mat[t] = t3_mesh_standard_material_new(LAND_RGB[t]);
    TV.land_mat[t]->vertex_colors = true;
    TV.land_mat[t]->roughness = t == 3 ? 0.45f : 0.92f;
    TV.land_mat[t]->side = T3_DOUBLE_SIDE;
    if (t == 4) TV.land_mat[t]->emissive = th_lin(0x6a665c), TV.land_mat[t]->emissive_intensity = 1.0f; /* salt glares a little */
    for (int v = 0; v < 3; v++) TV.decor_geo[t][v] = decor_geometry(t, v);
  }
  th_gb *rg = th_gb_new();
  th_gb_ring(rg, (t3_vec3){ 0, 0, 0 }, 0.72f, 0.88f, 6, (float)M_PI / 6, 0.006f, 0xffffff);
  TV.ring_geo = th_gb_geometry(rg);
  th_gb_free(rg);
  TV.ring_mat = th_flat_material(0xfff1c0, 0.6f, 0);
  TV.ring_mat->emissive = th_lin(0xfff1c0);
  TV.ring_mat->emissive_intensity = 0.6f;
  TV.hamlet_geo = hamlet_geometry();
  TV.town_geo = town_geometry();
  TV.path_geo = path_geometry();
  TV.ship_geo = ship_geometry();
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    TV.wall[p] = th_flat_material(TH_SEAT_RGB[p], 0.82f, 0);
    TV.roof[p] = th_flat_material(th_mix(th_shade(TH_SEAT_RGB[p], 0.45f), 0x3a2418, 0.35f), 0.85f, 0);
  }
  TV.trim = th_flat_material(0x2f251d, 0.8f, 0);
  t3_material *sm = th_vc_material(0.7f);
  TV.corsair = th_mesh_node(TV.world, "Corsair", TV.ship_geo, &sm, 1, true);
  /* ghosts: a hamlet, a town and a path in each seat's colour, and the ship */
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    TV.ghost_hamlet[p] = cw_node_new("Node3D", "GhostHamlet");
    cw_node_add_child(TV.world, TV.ghost_hamlet[p]);
    building_node(TV.ghost_hamlet[p], TV.hamlet_geo, p);
    TV.ghost_town[p] = cw_node_new("Node3D", "GhostTown");
    cw_node_add_child(TV.world, TV.ghost_town[p]);
    building_node(TV.ghost_town[p], TV.town_geo, p);
    TV.ghost_path[p] = cw_node_new("Node3D", "GhostPath");
    cw_node_add_child(TV.world, TV.ghost_path[p]);
    building_node(TV.ghost_path[p], TV.path_geo, p);
    bk_ghost_set(TV.ghost_hamlet[p], 0.55f);
    bk_ghost_set(TV.ghost_town[p], 0.55f);
    bk_ghost_set(TV.ghost_path[p], 0.55f);
    set_vis(TV.ghost_hamlet[p], false), set_vis(TV.ghost_town[p], false), set_vis(TV.ghost_path[p], false);
  }
  TV.ghost_ship = cw_node_new("Node3D", "GhostShip");
  cw_node_add_child(TV.world, TV.ghost_ship);
  th_mesh_node(TV.ghost_ship, "Ship", TV.ship_geo, &sm, 1, false);
  bk_ghost_set(TV.ghost_ship, 0.5f);
  set_vis(TV.ghost_ship, false);
  t3_release(sm);
  /* the cursor: a ring on the table and a bead above */
  TV.marker = prim(TV.world, "Marker", "CYLINDER", (t3_vec3){ 0.3f, 0.014f, 0.3f }, 0xffffff, 0.5f);
  cw_node_set(TV.marker, "layers", cw_val_int(2));
  cw_node_set(TV.marker, "cast_shadow", cw_val_bool(false));
  TV.pointer = prim(TV.world, "Pointer", "SPHERE", (t3_vec3){ 0.12f, 0.12f, 0.12f }, 0xffffff, 0.4f);
  /* beads on every corner and side a move may go to now, in the mover's colour */
  {
    th_gb *b = th_gb_new();
    th_gb_prism(b, (t3_vec3){ 0, 0, 0 }, 0.085f, 12, 0, 0.0f, 0.03f, 0xffffff, 0xd0d0d0);
    th_gb_ring(b, (t3_vec3){ 0, 0, 0 }, 0.085f, 0.115f, 12, 0, 0.004f, 0x202020);
    t3_geometry *dg = th_gb_geometry(b);
    th_gb_free(b);
    TV.dot_mat[0] = th_flat_material(0xfff4c8, 0.5f, 0);
    TV.dot_mat[0]->vertex_colors = true;
    TV.dot_mat[0]->emissive = th_lin(0xffe9a0);
    TV.dot_mat[0]->emissive_intensity = 0.55f;
    for (int v = 0; v < 96; v++) TV.vdot[v] = th_mesh_node(TV.world, "Lit", dg, &TV.dot_mat[0], 1, false), set_vis(TV.vdot[v], false);
    for (int e = 0; e < 132; e++) TV.edot[e] = th_mesh_node(TV.world, "Lit", dg, &TV.dot_mat[0], 1, false), set_vis(TV.edot[e], false);
  }
  cw_node_set(TV.pointer, "layers", cw_val_int(2));
  for (int i = 0; i < 2; i++) {
    TV.die[i] = bk_die_node(TV.world, "Die", 0.36f, cw_hex(0xf2ead8ff), cw_hex(0x2a1d14ff));
    cw_node3d_set_position(TV.die[i], (t3_vec3){ 7.5f + 0.6f * (float)i, 0.18f - 0.26f, 4.6f });
  }
  bk_cards_init(TV.tree, paint, NULL);
  for (int i = 0; i < TH_OPTS; i++) {
    TV.opt[i] = bk_card_new(TV.world, "Plaque", &(bk_card_desc){ .width = 1.62f, .height = 0.7f, .thickness = 0.035f, .corner = 0.07f,
                                                                 .front = TH_FACE_END, .back = -1, .face_px = 220,
                                                                 .edge = { 0.36f, 0.25f, 0.16f, 1 } });
    TV.opt_face[i] = TH_FACE_END;
    set_vis(TV.opt[i], false);
  }
}

void th_view_init(cw_tree *tree, cw_node world, cw_node cam, th_game *g) {
  memset(&TV, 0, sizeof TV);
  TV.tree = tree, TV.world = world, TV.cam = cam, TV.g = g;
  build_static();
  th_sound_init();
  bk_deltas_init(&TV.deltas);
  /* the camera: the sea board in the middle, the plaques on the right, the players' hands on the left (the HUD) */
  float d = 15.9f;
  t3_vec3 tgt = { 0.35f, 0, 0.95f };
  cw_node3d_set_position(TV.cam, (t3_vec3){ tgt.x, tgt.y + d * 0.88f, tgt.z + d * 0.47f });
  cw_node3d_look_at(TV.cam, tgt, (t3_vec3){ 0, 1, 0 });
}

/* the island of this match: land, decor, tokens, harbours and the surf on its coast */
static void build_island(const th_state *s) {
  const th_geo *G = th_geometry();
  if (cw_node_valid(TV.island)) cw_node_free(TV.island);
  TV.island = cw_node_new("Node3D", "Island");
  cw_node_add_child(TV.world, TV.island);
  t3_material *dm = th_vc_material(0.9f);
  for (int c = 0; c < TH_CELLS; c++) {
    TV.hex[c] = TV.token[c] = TV.ring[c] = (cw_node){ 0 };
    TV.glow[c] = 10;
    int t = s->terrain[c];
    if (!t) continue;
    float x, z;
    th_cell_xz(c, &x, &z);
    TV.hex[c] = th_mesh_node(TV.island, "Land", TV.hex_geo[t], &TV.land_mat[t], 1, false);
    cw_node3d_set_position(TV.hex[c], (t3_vec3){ x, 0, z });
    cw_node dn = th_mesh_node(TV.island, "Decor", TV.decor_geo[t][hash32((uint32_t)c * 7u + (uint32_t)s->number[c]) % 3], &dm, 1, true);
    cw_node3d_set_position(dn, (t3_vec3){ x, 0, z });
    cw_node3d_set_rotation(dn, (t3_vec3){ 0, (float)(hash32((uint32_t)c) % 6) * (float)M_PI / 3, 0 });
    TV.ring[c] = th_mesh_node(TV.island, "Legal", TV.ring_geo, &TV.ring_mat, 1, false);
    cw_node_set(TV.ring[c], "layers", cw_val_int(2));
    cw_node3d_set_position(TV.ring[c], (t3_vec3){ x, LAND_TOP[t] + 0.002f, z });
    set_vis(TV.ring[c], false);
    if (s->number[c]) {
      TV.token[c] = bk_card_new(TV.island, "Token", &(bk_card_desc){ .width = 0.58f, .height = 0.58f, .thickness = 0.03f, .corner = 0.29f,
                                                                    .front = TH_FACE_NUM0 + s->number[c], .back = -1, .face_px = 160,
                                                                    .edge = { 0.86f, 0.8f, 0.66f, 1 } });
      cw_node3d_set_position(TV.token[c], (t3_vec3){ x, LAND_TOP[t] + 0.016f, z });
    }
  }
  /* surf along the coast and the harbours' piers and tokens */
  th_gb *b = th_gb_new();
  for (int e = 0; e < G->ne; e++) {
    int c0 = G->e_cell[e][0], c1 = G->e_cell[e][1];
    bool l0 = th_land(s, c0), l1 = th_land(s, c1);
    if (l0 == l1) continue;
    int land = l0 ? c0 : c1;
    float cx, cz, ax, az, bx, bz;
    th_cell_xz(land, &cx, &cz);
    th_vert_xz(G->e_v[e][0], &ax, &az);
    th_vert_xz(G->e_v[e][1], &bx, &bz);
    float mx = (ax + bx) * 0.5f - cx, mz = (az + bz) * 0.5f - cz, ml = sqrtf(mx * mx + mz * mz);
    float ox = mx / ml * 0.16f, oz = mz / ml * 0.16f;
    th_gb_quad(b, (t3_vec3){ ax, -0.012f, az }, (t3_vec3){ bx, -0.012f, bz }, (t3_vec3){ bx + ox * 1.4f, -0.012f, bz + oz * 1.4f },
               (t3_vec3){ ax + ox * 1.4f, -0.012f, az + oz * 1.4f }, 0x8fc6cf);
    th_gb_quad(b, (t3_vec3){ ax + ox * 1.4f, -0.013f, az + oz * 1.4f }, (t3_vec3){ bx + ox * 1.4f, -0.013f, bz + oz * 1.4f },
               (t3_vec3){ bx + ox * 2.6f, -0.013f, bz + oz * 2.6f }, (t3_vec3){ ax + ox * 2.6f, -0.013f, az + oz * 2.6f }, 0x5aa6b8);
  }
  for (int h = 0; h < TH_HARBOURS; h++) {
    int e = s->harbour_edge[h], c0 = G->e_cell[e][0], land = th_land(s, c0) ? c0 : G->e_cell[e][1];
    float cx, cz, mx, mz, yaw;
    th_cell_xz(land, &cx, &cz);
    th_edge_xz(e, &mx, &mz, &yaw);
    float dx = mx - cx, dz = mz - cz, l = sqrtf(dx * dx + dz * dz);
    dx /= l, dz /= l;
    /* two piers from the coast's corners toward the token, planks across */
    for (int k = 0; k < 2; k++) {
      float vx, vz;
      th_vert_xz(G->e_v[e][k], &vx, &vz);
      float tx = mx + dx * 0.62f, tz = mz + dz * 0.62f;
      float px = vx + (tx - vx) * 0.5f, pz = vz + (tz - vz) * 0.5f, ang = atan2f(tz - vz, tx - vx);
      th_gb_box(b, (t3_vec3){ px, 0.02f, pz }, (t3_vec3){ 0.5f * sqrtf((tx - vx) * (tx - vx) + (tz - vz) * (tz - vz)), 0.018f, 0.045f }, -ang, 0x8a6040);
    }
    cw_node tok = bk_card_new(TV.island, "Harbour", &(bk_card_desc){ .width = 0.74f, .height = 0.74f, .thickness = 0.035f, .corner = 0.37f,
                                                                    .front = TH_FACE_HARBOUR0 + s->harbour_kind[h], .back = -1, .face_px = 180,
                                                                    .edge = { 0.42f, 0.3f, 0.2f, 1 } });
    cw_node3d_set_position(tok, (t3_vec3){ mx + dx * 0.7f, 0.05f, mz + dz * 0.7f });
  }
  t3_material *vm = th_vc_material(0.7f);
  th_mesh_node(TV.island, "Coast", th_gb_geometry(b), &vm, 1, false);
  t3_release(vm);
  th_gb_free(b);
  t3_release(dm);
}

void th_view_start(void) {
  const th_state *s = th_game_state(TV.g);
  build_island(s);
  for (int i = 0; i < 132; i++) {
    if (cw_node_valid(TV.path[i])) cw_node_free(TV.path[i]);
    TV.path[i] = (cw_node){ 0 }, TV.shown_path[i] = -1;
  }
  for (int i = 0; i < 96; i++) {
    if (cw_node_valid(TV.bld[i])) cw_node_free(TV.bld[i]);
    TV.bld[i] = (cw_node){ 0 }, TV.shown_bld[i] = 0;
  }
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    bk_counter_init(&TV.vp[p], p < s->players ? th_points(s, p) : 0);
    for (int r = 0; r < TH_RES; r++) {
      TV.known_res[p][r] = p < s->players ? s->p[p].res[r] : 0;
      bk_counter_init(&TV.res[p][r], TV.known_res[p][r]);
    }
  }
  for (int i = 0; i < TH_FLIERS; i++) TV.fly[i].live = false;
  bk_deltas_init(&TV.deltas);
  TV.corsair_cell = s->corsair;
  float x, z;
  th_cell_xz(s->corsair, &x, &z);
  TV.corsair_at = (t3_vec3){ x + 0.42f, cell_top(s, s->corsair), z - 0.05f };
  TV.corsair_t = 10;
  TV.log_seen = bk_match_log_next(TV.g->match);
  TV.dice_log = -1;
  TV.throw_t = 10;
  TV.event[0] = 0;
  TV.event_t = 10;
}

const th_view_stats *th_view_stats_get(void) { return &TV.stats; }

/* ── per frame ── */
static void sync_pieces(float dt) {
  const th_state *s = th_game_state(TV.g);
  const th_geo *G = th_geometry();
  for (int e = 0; e < G->ne; e++) {
    int o = s->eowner[e];
    if (o != TV.shown_path[e]) {
      if (cw_node_valid(TV.path[e])) cw_node_free(TV.path[e]), TV.path[e] = (cw_node){ 0 };
      TV.shown_path[e] = o;
      if (o >= 0) {
        TV.path[e] = cw_node_new("Node3D", "Path");
        cw_node_add_child(TV.world, TV.path[e]);
        building_node(TV.path[e], TV.path_geo, o);
        TV.path_t[e] = 0;
      }
    }
    if (o < 0) continue;
    float t0 = TV.path_t[e];
    TV.path_t[e] += dt;
    float u = clamp01(TV.path_t[e] / 0.4f);
    if (t0 < 0.4f && TV.path_t[e] >= 0.4f) th_sound_play(TH_SND_LAND, 0, 1.25f);
    float x, z, yaw;
    th_edge_xz(e, &x, &z, &yaw);
    cw_node3d_set_position(TV.path[e], (t3_vec3){ x, edge_top(s, e) + 0.5f * (1 - ease_out_back(u)), z });
    cw_node3d_set_rotation(TV.path[e], (t3_vec3){ 0, yaw, 0 });
  }
  for (int v = 0; v < G->nv; v++) {
    int b = s->vbuild[v], key = b ? b * 8 + s->vowner[v] : 0;
    if (key != TV.shown_bld[v]) {
      if (cw_node_valid(TV.bld[v])) cw_node_free(TV.bld[v]), TV.bld[v] = (cw_node){ 0 };
      TV.shown_bld[v] = key;
      if (b) {
        TV.bld[v] = cw_node_new("Node3D", "Building");
        cw_node_add_child(TV.world, TV.bld[v]);
        building_node(TV.bld[v], b == TH_B_TOWN ? TV.town_geo : TV.hamlet_geo, s->vowner[v]);
        TV.bld_t[v] = 0;
      }
    }
    if (!b) continue;
    float t0 = TV.bld_t[v];
    TV.bld_t[v] += dt;
    float u = clamp01((TV.bld_t[v] - 0.1f) / 0.45f);
    float x, z;
    th_vert_xz(v, &x, &z);
    if (t0 < 0.55f && TV.bld_t[v] >= 0.55f) TV.stats.buildings_landed++, th_sound_play(TH_SND_LAND, x / 9.0f, b == TH_B_TOWN ? 0.85f : 1.0f);
    float squash = u >= 1 ? 1 : 1 + 0.12f * sinf(u * (float)M_PI);
    float sc = b == TH_B_TOWN ? 1.6f : 1.8f;
    cw_node3d_set_position(TV.bld[v], (t3_vec3){ x, vert_top(s, v) + 0.9f * (1 - ease_out_back(u)), z });
    cw_node3d_set_scale(TV.bld[v], (t3_vec3){ sc / sqrtf(squash), sc * squash, sc / sqrtf(squash) });
    cw_node3d_set_rotation(TV.bld[v], (t3_vec3){ 0, 0.3f * (float)((v % 3) - 1), 0 });
  }
  /* the corsair sails to its new land in an arc */
  if (s->corsair != TV.corsair_cell) {
    TV.corsair_cell = s->corsair, TV.corsair_t = 0;
    th_sound_play(TH_SND_HORN, 0, 1);
  }
  float x, z;
  th_cell_xz(s->corsair, &x, &z);
  t3_vec3 to = { x + 0.42f, cell_top(s, s->corsair), z - 0.05f };
  TV.corsair_t += dt;
  float u = clamp01(TV.corsair_t / 0.9f), e = u * u * (3 - 2 * u);
  t3_vec3 p = { TV.corsair_at.x + (to.x - TV.corsair_at.x) * e, TV.corsair_at.y + (to.y - TV.corsair_at.y) * e + 0.8f * sinf(u * (float)M_PI),
                TV.corsair_at.z + (to.z - TV.corsair_at.z) * e };
  if (u >= 1) TV.corsair_at = to, p = to;
  cw_node3d_set_position(TV.corsair, p);
  cw_node3d_set_scale(TV.corsair, (t3_vec3){ 1.5f, 1.5f, 1.5f });
  cw_node3d_set_rotation(TV.corsair, (t3_vec3){ 0, 0.5f + 0.05f * sinf((float)cw_time() * 1.3f), 0.04f * sinf((float)cw_time() * 1.7f) });
}

static void sync_plaques(void) {
  const th_state *s = th_game_state(TV.g);
  int turn = bk_match_turn(TV.g->match);
  bool person = turn >= 0 && !th_game_is_cpu(TV.g, turn);
  for (int i = 0; i < TH_OPTS; i++) {
    int t = TH_T_OPT0 + i;
    bool on = i < TV.g->nopts && TV.g->tmove[t] != BK_MOVE_NONE && !bk_match_over(TV.g->match);
    set_vis(TV.opt[i], on);
    if (!on) continue;
    int face = th_option_face(s, TV.g->tmove[t]);
    if (face != TV.opt_face[i]) bk_card_set_front(TV.opt[i], face), TV.opt_face[i] = face;
    bk_ghost_set(TV.opt[i], TV.g->ton[t] ? 1.0f : 0.32f);
    float glow = turn >= 0 ? bk_select_glow(TV.g->sel, turn, t) : 0;
    t3_vec3 at = TV.g->tpos[t];
    at.y += 0.1f * glow * (person ? 1.0f : 0.7f);
    float sc = (TV.g->opt_cols == 2 ? 1.0f : 1.15f) * (1 + 0.07f * glow);
    cw_node3d_set_position(TV.opt[i], at);
    cw_node3d_set_scale(TV.opt[i], (t3_vec3){ sc, sc, sc });
    cw_node3d_set_rotation(TV.opt[i], (t3_vec3){ 0.5f, 0, 0 });
  }
}

static void sync_cursor(void) {
  const th_state *s = th_game_state(TV.g);
  int turn = bk_match_turn(TV.g->match);
  bool over = bk_match_over(TV.g->match);
  /* the lit corners and sides: a bead each (smaller on sides) */
  for (int v = 0; v < 96; v++) {
    int t = TH_T_VERT0 + v;
    bool on = !over && turn >= 0 && TV.g->tmove[t] != BK_MOVE_NONE && TV.g->ton[t];
    set_vis(TV.vdot[v], on);
    if (on) cw_node3d_set_position(TV.vdot[v], (t3_vec3){ TV.g->tpos[t].x, vert_top(s, v) + 0.005f, TV.g->tpos[t].z });
  }
  for (int e = 0; e < 132; e++) {
    int t = TH_T_EDGE0 + e;
    bool on = !over && turn >= 0 && TV.g->tmove[t] != BK_MOVE_NONE && TV.g->ton[t];
    set_vis(TV.edot[e], on);
    if (on) {
      cw_node3d_set_position(TV.edot[e], (t3_vec3){ TV.g->tpos[t].x, edge_top(s, e) + 0.005f, TV.g->tpos[t].z });
      cw_node3d_set_scale(TV.edot[e], (t3_vec3){ 0.75f, 1, 0.75f });
    }
  }

  for (int c = 0; c < TH_CELLS; c++) {
    if (!cw_node_valid(TV.ring[c])) continue;
    bool on = !over && turn >= 0 && TV.g->tmove[TH_T_CELL0 + c] != BK_MOVE_NONE;
    bool glow = TV.glow[c] < 1.6f;
    set_vis(TV.ring[c], on || glow);
    float u = glow ? TV.glow[c] / 1.6f : 1, sw = on ? 1.0f : 0.86f + 0.2f * sinf(fminf(u * 1.6f, 1.0f) * (float)M_PI * 0.5f) * (1 - u * 0.3f);
    cw_node3d_set_scale(TV.ring[c], (t3_vec3){ sw, 1, sw });
  }
  int tg = turn >= 0 && !over ? bk_select_target(TV.g->sel, turn) : -1;
  bool show = tg >= 0 && TV.g->tmove[tg] != BK_MOVE_NONE && !(TV.g->help_open && !th_game_is_cpu(TV.g, turn));
  set_vis(TV.marker, show && tg < TH_T_OPT0);
  set_vis(TV.pointer, show);
  int ghost = 0; /* 1 hamlet, 2 town, 3 path, 4 ship */
  if (show) {
    t3_vec3 at = TV.g->tpos[tg];
    float bob = 0.04f * sinf((float)cw_time() * 2.2f);
    set_col(TV.marker, TH_SEAT_RGB[turn], 0.6f);
    set_col(TV.pointer, TH_SEAT_RGB[turn], 0.7f);
    float base = tg >= TH_T_VERT0 && tg < TH_T_EDGE0 ? vert_top(s, tg - TH_T_VERT0) : tg >= TH_T_EDGE0 && tg < TH_T_OPT0 ? edge_top(s, tg - TH_T_EDGE0)
                                                                                     : tg < TH_T_VERT0 ? cell_top(s, tg) : at.y;
    cw_node3d_set_position(TV.marker, (t3_vec3){ at.x, base + 0.008f, at.z });
    float up = tg < TH_T_OPT0 ? 0.75f : 0.45f;
    cw_node3d_set_position(TV.pointer, (t3_vec3){ at.x, base + up + bob, at.z });
    bk_move m = TV.g->tmove[tg];
    int k = th_mv_kind(m), a = th_mv_a(m);
    if (k == TH_MV_HAMLET && !s->vbuild[a]) {
      ghost = 1;
      float x, z;
      th_vert_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_hamlet[turn], (t3_vec3){ x, vert_top(s, a), z });
      cw_node3d_set_scale(TV.ghost_hamlet[turn], (t3_vec3){ 1.85f, 1.85f, 1.85f });
    } else if (k == TH_MV_TOWN) {
      ghost = 2;
      float x, z;
      th_vert_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_town[turn], (t3_vec3){ x, vert_top(s, a) + 0.01f, z });
      cw_node3d_set_scale(TV.ghost_town[turn], (t3_vec3){ 1.65f, 1.65f, 1.65f });
    } else if (k == TH_MV_PATH) {
      ghost = 3;
      float x, z, yaw;
      th_edge_xz(a, &x, &z, &yaw);
      cw_node3d_set_position(TV.ghost_path[turn], (t3_vec3){ x, edge_top(s, a), z });
      cw_node3d_set_rotation(TV.ghost_path[turn], (t3_vec3){ 0, yaw, 0 });
    } else if (k == TH_MV_CORSAIR) {
      ghost = 4;
      float x, z;
      th_cell_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_ship, (t3_vec3){ x + 0.42f, cell_top(s, a), z - 0.05f });
      cw_node3d_set_scale(TV.ghost_ship, (t3_vec3){ 1.5f, 1.5f, 1.5f });
      cw_node3d_set_rotation(TV.ghost_ship, (t3_vec3){ 0, 0.5f, 0 });
    }
  }
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    set_vis(TV.ghost_hamlet[p], ghost == 1 && p == turn);
    set_vis(TV.ghost_town[p], ghost == 2 && p == turn);
    set_vis(TV.ghost_path[p], ghost == 3 && p == turn);
  }
  set_vis(TV.ghost_ship, ghost == 4);
  if (ghost) TV.stats.ghost_shown++;
}

/* what the log says happened since the last frame: dice thrown, lands yielding, cards taken, words for the HUD */
static cw_vec2 world_px(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float depth = 0;
  return cw_camera3d_world_to_screen(TV.cam, cw_rect_make(0, 0, sz.x, sz.y), p, &depth);
}
static void launch(int seat, int res, cw_vec2 from, float delay) {
  for (int i = 0; i < TH_FLIERS; i++)
    if (!TV.fly[i].live) {
      TV.fly[i] = (th_flier){ seat, res, from, 0, delay, true };
      TV.stats.cards_flown++;
      return;
    }
}
static void sync_log(float dt) {
  const th_state *s = th_game_state(TV.g);
  const th_geo *G = th_geometry();
  bk_log_entry ent[32];
  int n = bk_match_log(TV.g->match, TV.log_seen, ent, 32);
  for (int i = 0; i < n; i++) {
    const bk_log_entry *e = &ent[i];
    TV.log_seen = e->index + 1;
    int k = th_mv_kind(e->move), a = th_mv_a(e->move);
    if (e->kind == BK_LOG_CHANCE && k == TH_MV_DICE && e->index != TV.dice_log) {
      TV.dice_log = e->index;
      /* two faces that make the sum, chosen from the entry's hash (a replay throws alike) */
      int lo = a - 6 < 1 ? 1 : a - 6, hi = a - 1 > 6 ? 6 : a - 1;
      int d1 = lo + (int)(e->hash % (uint64_t)(hi - lo + 1)), d2 = a - d1;
      for (int dd = 0; dd < 2; dd++) {
        t3_vec3 from = { 10.2f, 1.4f, 6.0f }, to = { 7.4f + 0.62f * (float)dd, 0.18f - 0.26f, 4.55f + 0.1f * (float)dd };
        TV.throw_[dd] = bk_die_throw_make(from, to, dd ? d2 : d1, e->hash ^ (uint64_t)(dd * 77 + 1));
      }
      TV.throw_t = 0;
      TV.stats.dice_thrown++;
      th_sound_play(TH_SND_DICE, 0.5f, 1);
      /* the lands that yield: rings swell, cards fly to each building's owner */
      if (a != 7) {
        float delay = 0.75f;
        for (int c = 0; c < TH_CELLS; c++) {
          if (s->number[c] != a || !s->terrain[c] || s->terrain[c] == TH_T_DUNES) continue;
          TV.glow[c] = c == s->corsair ? 10 : 0;
          if (c == s->corsair) continue;
          float x, z;
          th_cell_xz(c, &x, &z);
          cw_vec2 from = world_px((t3_vec3){ x, cell_top(s, c) + 0.1f, z });
          for (int j = 0; j < 6; j++) {
            int v = G->cell_v[c][j];
            if (s->vowner[v] < 0) continue;
            for (int q = 0; q < (s->vbuild[v] == TH_B_TOWN ? 2 : 1); q++) launch(s->vowner[v], s->terrain[c] - 1, from, delay), delay += 0.06f;
          }
        }
      }
    }
  }
  if (TV.throw_t < 5) {
    TV.throw_t += dt;
    for (int dd = 0; dd < 2; dd++) {
      t3_vec3 p;
      t3_quat q;
      bk_die_pose(&TV.throw_[dd], TV.throw_t, &p, &q);
      cw_node3d_set_position(TV.die[dd], p);
      cw_node3d_set_quaternion(TV.die[dd], q);
    }
  }
  for (int c = 0; c < TH_CELLS; c++) TV.glow[c] += dt;
  /* cards in flight: when one lands the hand's counter moves */
  for (int i = 0; i < TH_FLIERS; i++) {
    th_flier *f = &TV.fly[i];
    if (!f->live) continue;
    if (f->delay > 0) { f->delay -= dt; continue; }
    f->t += dt / 0.7f;
    if (f->t >= 1) f->live = false, th_sound_play(TH_SND_CARD, -0.6f, 0.95f + 0.05f * (float)f->res);
  }
}

static void sync_numbers(void) {
  const th_state *s = th_game_state(TV.g);
  bool rang = false;
  for (int p = 0; p < s->players; p++) {
    int pts = th_points(s, p);
    if (pts != TV.vp[p].target) {
      int d = pts - TV.vp[p].target;
      bk_deltas_add(&TV.deltas, th_hud_vp_point(p), d, cw_hex(0xf2d27aff));
      if (d > 0 && !rang && !bk_match_over(TV.g->match)) th_sound_play(TH_SND_POINTS, 0, 1), rang = true;
      bk_counter_set(&TV.vp[p], pts);
    }
    for (int r = 0; r < TH_RES; r++) {
      int now = s->p[p].res[r];
      if (now == TV.known_res[p][r]) continue;
      /* a gain still in flight lands later: the counter waits for its card */
      int flying = 0;
      for (int i = 0; i < TH_FLIERS; i++) flying += TV.fly[i].live && TV.fly[i].seat == p && TV.fly[i].res == r;
      int d = now - TV.known_res[p][r];
      if (d > 0 && flying) {
        int show = d - flying;
        if (show <= 0) continue;
        bk_deltas_add(&TV.deltas, th_hud_res_point(p, r), show, cw_hex(0xb8f0a0ff));
        TV.known_res[p][r] += show;
      } else {
        bk_deltas_add(&TV.deltas, th_hud_res_point(p, r), d, d > 0 ? cw_hex(0xb8f0a0ff) : cw_hex(0xffa08cff));
        TV.known_res[p][r] = now;
      }
      bk_counter_set(&TV.res[p][r], TV.known_res[p][r]);
    }
  }
  /* a landed card adds itself to the shown count */
  for (int i = 0; i < TH_FLIERS; i++) {
    th_flier *f = &TV.fly[i];
    (void)f;
  }
}

void th_view_update(float dt) {
  if (!TV.g->match) return;
  sync_log(dt);
  sync_pieces(dt);
  sync_plaques();
  sync_cursor();
  sync_numbers();
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    bk_counter_update(&TV.vp[p], dt);
    for (int r = 0; r < TH_RES; r++) bk_counter_update(&TV.res[p][r], dt);
  }
  bk_deltas_update(&TV.deltas, dt);
  bk_select_update(TV.g->sel, dt);
}
