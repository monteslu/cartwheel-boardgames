/* Tideholm view (view.h): the round sea board on its table, the island dealt each match, its number tokens and
 * harbours, the corsair's ship, paths, hamlets and towns, two dice, the cursor and its ghosts, the plaques. The HUD is
 * in hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/render3d.h"
#include "cartwheel/water.h"
#include "cartwheel/waterline.h"
#include "geom.h"
#include "shore.h"
#include "sound.h"
#include "view_internal.h"

th_view_state TV;

/* told apart under the three common colour blindnesses (smallest CIELAB difference 27 between any two, simulated) */
const uint32_t TH_SEAT_RGB[TH_MAX_PLAYERS] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
const uint32_t TH_RES_RGB[TH_RES] = { 0x3f7a3c, 0xb8633a, 0x2f8f86, 0xe9e4d6, 0x4a4d57 };
/* land colours by terrain (sea, pinewood, clay pits, kelp shallows, salt flats, basalt cliffs, dunes, off the board) */
static const uint32_t LAND_RGB[8] = { 0x2b6f8f, 0x55803f, 0xbd7448, 0x3e9e8e, 0xf6f1e4, 0x575b66, 0xdcc08a, 0x2b6f8f };
/* salt flats are near white: their tiles are drawn lighter than the rest */
static const float LAND_TOP[8] = { 0, 0.15f, 0.13f, 0.06f, 0.09f, 0.21f, 0.11f, 0 };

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

/* the pieces' sizes: a hamlet's footprint (half 0.12 m before scale), a town's (0.17 m: its tower), a path's half length */
#define HAMLET_SCALE 1.6f
#define TOWN_SCALE 1.25f
#define HAMLET_HALF 0.12f
#define TOWN_HALF 0.17f
#define PATH_HALF 0.2f
#define TOKEN_R 0.29f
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
  /* A milled bevel catches the sun along the high side of each island. */
  th_gb_prism(b, (t3_vec3){ 0, 0, 0 }, 0.985f, 6, (float)M_PI / 6, -0.04f, top - 0.033f, side, side);
  for (int i = 0; i < 6; i++) {
    float a = (i + 0.5f) * (float)M_PI / 3, b1 = (i + 1.5f) * (float)M_PI / 3;
    t3_vec3 p = {0.946f*cosf(a), top, 0.946f*sinf(a)}, q = {0.946f*cosf(b1), top, 0.946f*sinf(b1)};
    th_gb_tri(b, (t3_vec3){0, top, 0}, q, p, 0xffffff);
    th_gb_quad(b, p, q, (t3_vec3){0.985f*cosf(b1), top-0.033f, 0.985f*sinf(b1)},
               (t3_vec3){0.985f*cosf(a), top-0.033f, 0.985f*sinf(a)}, 0xe4e4e4);
  }
  th_gb_ring(b, (t3_vec3){ 0, 0, 0 }, 0.91f, 0.946f, 6, (float)M_PI / 6, top + 0.002f, 0xd4d4d4);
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
  th_gb_box(b, (t3_vec3){ 0, 0.045f, 0 }, (t3_vec3){ PATH_HALF, 0.045f, 0.075f }, 0, 0xffffff);
  th_gb_group(b, 1);
  th_gb_box(b, (t3_vec3){ 0, 0.092f, 0 }, (t3_vec3){ PATH_HALF - 0.02f, 0.003f, 0.02f }, 0, 0xffffff);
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

/* ── the ships: Blender models (assets/models/ships.glb, source games/tideholm/models/tideholm-ships.blend), meshes
 * named "<piece>__<part>" (hull, sail, trim) ── */
static t3_gltf *SHIPS_GLTF;
static t3_geometry *model_part(t3_object *o, const char *want) {
  if (o->type == T3_MESH && o->name && !strcmp(o->name, want)) return ((t3_mesh *)o)->geometry;
  for (int i = 0; i < o->child_count; i++) {
    t3_geometry *g = model_part(o->children[i], want);
    if (g) return g;
  }
  return NULL;
}
static void load_ships(void) {
  size_t len = 0;
  void *data = cw_asset_load("models/ships.glb", &len);
  if (!data) CW_FATAL("tideholm: models/ships.glb missing");
  SHIPS_GLTF = t3_gltf_parse(data, len, NULL, NULL);
  free(data);
  if (!SHIPS_GLTF) CW_FATAL("tideholm: models/ships.glb does not parse");
  static const char *const PART[3] = { "hull", "sail", "trim" };
  for (int i = 0; i < 3; i++) {
    char n[32];
    snprintf(n, sizeof n, "ship__%s", PART[i]);
    if (!(TV.sloop_geo[i] = model_part(SHIPS_GLTF->scene, n))) CW_FATAL("tideholm: ships.glb has no %s", n);
    snprintf(n, sizeof n, "pirate__%s", PART[i]);
    if (!(TV.pirate_geo[i] = model_part(SHIPS_GLTF->scene, n))) CW_FATAL("tideholm: ships.glb has no %s", n);
  }
}
/* a ship's node: hull, sails and rigging, each with its own material (a waterline is per material). seat < 0: the
 * pirate (its sails keep their own black and red); else the sails take the seat's colour (matte cloth) */
static cw_node ship_node(cw_node parent, int seat, bool shadow) {
  cw_node root = cw_node_new("Node3D", seat < 0 ? "Pirate" : "Ship");
  cw_node_add_child(parent, root);
  t3_geometry **g = seat < 0 ? TV.pirate_geo : TV.sloop_geo;
  t3_material *hull = th_vc_material(0.82f), *trim = th_vc_material(0.8f), *sail;
  if (seat < 0) sail = th_vc_material(0.95f);
  else {
    sail = th_flat_material(th_mix(TH_SEAT_RGB[seat], 0xffffff, 0.12f), 0.95f, 0);
    sail->vertex_colors = true;
    sail->emissive = th_lin(TH_SEAT_RGB[seat]), sail->emissive_intensity = 0.16f; /* the seat reads on the water from the couch */
  }
  th_mesh_node(root, "Hull", g[0], &hull, 1, shadow);
  th_mesh_node(root, "Sail", g[1], &sail, 1, shadow);
  th_mesh_node(root, "Trim", g[2], &trim, 1, shadow);
  t3_release(hull), t3_release(sail), t3_release(trim);
  return root;
}
static struct cw_waterline *ship_waterline(cw_node n) {
  struct cw_waterline *wl = cw_waterline_new(NULL);
  cw_waterline_apply_tree(wl, cw_node3d_object(n), &(cw_waterline_look){ .porosity = 0.3f, .shine = 0.35f });
  return wl;
}
#define SHIP_SCALE 1.6f
#define PIRATE_SCALE 1.45f

static cw_node building_node(cw_node parent, t3_geometry *geo, int seat) {
  t3_material *mats[3] = { TV.wall[seat], TV.roof[seat], TV.trim };
  return th_mesh_node(parent, "Building", geo, mats, 3, true);
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  th_paint_face(face, px);
}

static void build_static(void) {
  th_shore_init(TV.world, cw_node_get(TV.world, "Water"));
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
  load_ships();
  TV.pirate = ship_node(TV.world, -1, true);
  TV.pirate_wl = ship_waterline(TV.pirate);
  set_vis(TV.pirate, false);
  TV.ghost_pirate = ship_node(TV.world, -1, false);
  bk_ghost_set(TV.ghost_pirate, 0.5f);
  set_vis(TV.ghost_pirate, false);
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    TV.ghost_sloop[p] = ship_node(TV.world, p, false);
    bk_ghost_set(TV.ghost_sloop[p], 0.55f);
    set_vis(TV.ghost_sloop[p], false);
  }
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    /* the roof in the seat's own colour, bright (whose house it is, at a glance on any land); walls a light tint of it.
     * TIDEHOLM_DARK_ROOFS=1 brings back the old dark roofs (the roof check's control) */
    TV.wall[p] = th_flat_material(th_mix(TH_SEAT_RGB[p], 0xf4efe2, 0.55f), 0.85f, 0);
    TV.roof[p] = th_flat_material(TH_SEAT_RGB[p], 0.7f, 0);
    TV.roof[p]->emissive = th_lin(TH_SEAT_RGB[p]), TV.roof[p]->emissive_intensity = 0.22f;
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
    for (int v = 0; v < TH_MAXV; v++) TV.vdot[v] = th_mesh_node(TV.world, "Lit", dg, &TV.dot_mat[0], 1, false), set_vis(TV.vdot[v], false);
    for (int e = 0; e < TH_MAXE; e++) TV.edot[e] = th_mesh_node(TV.world, "Lit", dg, &TV.dot_mat[0], 1, false), set_vis(TV.edot[e], false);
    for (int e = 0; e < TH_MAXE; e++) TV.sdot[e] = th_mesh_node(TV.world, "Lit", dg, &TV.dot_mat[0], 1, false), set_vis(TV.sdot[e], false);
  }
  cw_node_set(TV.pointer, "layers", cw_val_int(2));
  for (int i = 0; i < 2; i++) {
    TV.die[i] = bk_die_node(TV.world, "Die", 0.36f, cw_hex(0xf2ead8ff), cw_hex(0x2a1d14ff));
    cw_node3d_set_position(TV.die[i], (t3_vec3){ 8.0f + 0.6f * (float)i, TH_DOCK_TOP + 0.18f, 4.55f });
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
  th_tips_init();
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
  th_shore_build(s, TV.island);
  t3_material *dm = th_vc_material(0.9f);
  for (int c = 0; c < TH_CELLS; c++) {
    TV.hex[c] = TV.token[c] = TV.ring[c] = (cw_node){ 0 };
    TV.glow[c] = 10;
    int t = s->terrain[c];
    float x, z;
    th_cell_xz(c, &x, &z);
    if (th_sea(s, c) && th_sea_map(s)) { /* a sea cell: a ring on the water when the pirate may sail there */
      TV.ring[c] = th_mesh_node(TV.island, "Legal", TV.ring_geo, &TV.ring_mat, 1, false);
      cw_node_set(TV.ring[c], "layers", cw_val_int(2));
      cw_node3d_set_position(TV.ring[c], (t3_vec3){ x, 0.035f, z });
      set_vis(TV.ring[c], false);
      continue;
    }
    if (!th_land(s, c)) continue;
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
  /* the harbours' tokens, on their landings (shore.c builds the piers, piles and goods) */
  for (int h = 0; h < TH_HARBOURS; h++) {
    int e = s->harbour_edge[h], c0 = G->e_cell[e][0], land = th_land(s, c0) ? c0 : G->e_cell[e][1];
    float cx, cz, mx, mz, yaw;
    th_cell_xz(land, &cx, &cz);
    th_edge_xz(e, &mx, &mz, &yaw);
    float dx = mx - cx, dz = mz - cz, l = sqrtf(dx * dx + dz * dz);
    dx /= l, dz /= l;
    cw_node tok = bk_card_new(TV.island, "Harbour", &(bk_card_desc){ .width = 0.74f, .height = 0.74f, .thickness = 0.035f, .corner = 0.37f,
                                                                    .front = TH_FACE_HARBOUR0 + s->harbour_kind[h], .back = -1, .face_px = 180,
                                                                    .edge = { 0.42f, 0.3f, 0.2f, 1 } });
    cw_node3d_set_position(tok, (t3_vec3){ mx + dx * 0.72f, 0.153f, mz + dz * 0.72f });
  }
  t3_release(dm);
}

void th_view_start(void) {
  const th_state *s = th_game_state(TV.g);
  /* the test switch TIDEHOLM_DARK_ROOFS=1 brings back the old dark roofs and full-colour walls (the roof check's control) */
  const char *dr = cw_test_env("TIDEHOLM_DARK_ROOFS");
  bool dark = dr && dr[0] == '1';
  for (int p = 0; p < TH_MAX_PLAYERS; p++) {
    TV.wall[p]->color = th_lin(dark ? TH_SEAT_RGB[p] : th_mix(TH_SEAT_RGB[p], 0xf4efe2, 0.55f));
    TV.roof[p]->color = th_lin(dark ? th_mix(th_shade(TH_SEAT_RGB[p], 0.45f), 0x3a2418, 0.35f) : TH_SEAT_RGB[p]);
    TV.roof[p]->emissive_intensity = dark ? 0 : 0.22f;
  }
  build_island(s);
  th_tips_map(th_sea_map(s));
  for (int i = 0; i < TH_MAXE; i++) {
    if (cw_node_valid(TV.path[i])) cw_node_free(TV.path[i]);
    TV.path[i] = (cw_node){ 0 }, TV.shown_path[i] = -1;
    if (TV.ship_wl[i]) cw_waterline_free(TV.ship_wl[i]), TV.ship_wl[i] = NULL;
    if (cw_node_valid(TV.shipn[i])) cw_node_free(TV.shipn[i]);
    TV.shipn[i] = (cw_node){ 0 }, TV.shown_ship[i] = -1, TV.ship_gliding[i] = false;
  }
  for (int i = 0; i < TH_MAXV; i++) {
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
  /* the pirate (a sea map) on its cell */
  set_vis(TV.pirate, s->pirate >= 0);
  TV.pirate_cell = s->pirate;
  if (s->pirate >= 0) {
    th_cell_xz(s->pirate, &x, &z);
    TV.pirate_at = (t3_vec3){ x, 0, z };
  }
  TV.pirate_t = 10;
  /* the camera: the sea board in the middle, the plaques on the right, the players' hands on the left (the HUD); a
   * sea map's seven rows of islands from further back */
  {
    bool sea = th_sea_map(s);
    float d = sea ? 20.8f : 15.9f;
    t3_vec3 tgt = sea ? (t3_vec3){ 0.85f, 0, 0.3f } : (t3_vec3){ 0.35f, 0, 0.95f };
    cw_node3d_set_position(TV.cam, (t3_vec3){ tgt.x, tgt.y + d * 0.88f, tgt.z + d * 0.47f });
    cw_node3d_look_at(TV.cam, tgt, (t3_vec3){ 0, 1, 0 });
  }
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
    float sc = b == TH_B_TOWN ? TOWN_SCALE : HAMLET_SCALE; /* footprints clear of the paths' ends and the number tokens (th_view_piece_check) */
    cw_node3d_set_position(TV.bld[v], (t3_vec3){ x, vert_top(s, v) + 0.9f * (1 - ease_out_back(u)), z });
    cw_node3d_set_scale(TV.bld[v], (t3_vec3){ sc / sqrtf(squash), sc * squash, sc / sqrtf(squash) });
    cw_node3d_set_rotation(TV.bld[v], (t3_vec3){ 0, 0.3f * (float)((v % 3) - 1), 0 });
  }
  /* ships: a new one is launched (it settles onto the water with a splash); one that sailed glides from its old place */
  cw_node water = cw_node_get(TV.world, "Water");
  double wt = cw_water_time(water);
  for (int e = 0; e < G->ne; e++) {
    int o = s->eowner[e] >= 0 && s->ship[e] ? s->eowner[e] : -1;
    if (o == TV.shown_ship[e]) continue;
    if (TV.ship_wl[e]) cw_waterline_free(TV.ship_wl[e]), TV.ship_wl[e] = NULL;
    if (cw_node_valid(TV.shipn[e])) cw_node_free(TV.shipn[e]), TV.shipn[e] = (cw_node){ 0 };
    TV.shown_ship[e] = o;
    TV.ship_gliding[e] = false;
    if (o < 0) continue;
    TV.shipn[e] = ship_node(TV.world, o, true);
    TV.ship_wl[e] = ship_waterline(TV.shipn[e]);
    TV.ship_t[e] = 0;
    for (int f = 0; f < G->ne; f++) /* a ship of the same seat gone this frame: this one sailed from there */
      if (f != e && TV.shown_ship[f] == o && !(s->eowner[f] == o && s->ship[f])) {
        float fx, fz, fy;
        th_ship_xz(s, f, &fx, &fz, &fy);
        TV.ship_from[e] = (t3_vec3){ fx, 0, fz }, TV.ship_gliding[e] = true;
        if (TV.ship_wl[f]) cw_waterline_free(TV.ship_wl[f]), TV.ship_wl[f] = NULL;
        if (cw_node_valid(TV.shipn[f])) cw_node_free(TV.shipn[f]), TV.shipn[f] = (cw_node){ 0 };
        TV.shown_ship[f] = -1;
        break;
      }
  }
  for (int e = 0; e < G->ne; e++) {
    if (!cw_node_valid(TV.shipn[e])) continue;
    float x, z, yaw;
    th_ship_xz(s, e, &x, &z, &yaw);
    if (hash32((uint32_t)e * 2654435761u) & 1) yaw += (float)M_PI; /* bows either way along the line */
    float t0 = TV.ship_t[e];
    TV.ship_t[e] += dt;
    float dur = TV.ship_gliding[e] ? 1.1f : 0.55f, u = clamp01(TV.ship_t[e] / dur), ee = u * u * (3 - 2 * u);
    t3_vec3 at = { x, 0, z };
    float lift = 0;
    if (TV.ship_gliding[e]) at = (t3_vec3){ TV.ship_from[e].x + (x - TV.ship_from[e].x) * ee, 0, TV.ship_from[e].z + (z - TV.ship_from[e].z) * ee };
    else lift = 0.6f * (1 - ease_out_back(u));
    cw_water_sample ws;
    cw_water_sample_at(water, at.x, at.z, wt, &ws);
    at.y = ws.height + lift; /* the hull's waterline (the model's z = 0) on the surface */
    if (t0 < dur && TV.ship_t[e] >= dur) {
      cw_water_splash(water, at.x, at.z, 0.22f, 0.006f, 0.35f);
      th_sound_play(TH_SND_LAND, at.x / 9.0f, 0.8f);
      if (!TV.ship_gliding[e]) TV.stats.buildings_landed++;
    }
    if (TV.ship_gliding[e] && u < 1) cw_water_wake(water, at.x, at.z, (x - TV.ship_from[e].x) / dur, (z - TV.ship_from[e].z) / dur, 0.12f, 0.003f, 0.25f);
    /* ride the waves: pitch and roll with the surface's normal, a slow sway of its own */
    float rx = atan2f(ws.normal.z, ws.normal.y) * 0.8f, rz = -atan2f(ws.normal.x, ws.normal.y) * 0.8f;
    cw_node3d_set_position(TV.shipn[e], at);
    cw_node3d_set_rotation(TV.shipn[e], (t3_vec3){ rx + 0.015f * sinf((float)cw_time() * 1.1f + (float)e), yaw, rz });
    cw_node3d_set_scale(TV.shipn[e], (t3_vec3){ SHIP_SCALE, SHIP_SCALE, SHIP_SCALE });
    cw_waterline_update(TV.ship_wl[e], water, at, 0.3f, dt);
  }
  /* the pirate sails to its new sea cell */
  if (s->pirate >= 0) {
    if (s->pirate != TV.pirate_cell) {
      TV.pirate_cell = s->pirate, TV.pirate_t = 0;
      th_sound_play(TH_SND_HORN, 0, 0.8f);
    }
    float px, pz;
    th_cell_xz(s->pirate, &px, &pz);
    TV.pirate_t += dt;
    float u = clamp01(TV.pirate_t / 1.4f), ee = u * u * (3 - 2 * u);
    t3_vec3 p = { TV.pirate_at.x + (px - TV.pirate_at.x) * ee, 0, TV.pirate_at.z + (pz - TV.pirate_at.z) * ee };
    if (u >= 1) TV.pirate_at = (t3_vec3){ px, 0, pz };
    else cw_water_wake(water, p.x, p.z, (px - TV.pirate_at.x) / 1.4f, (pz - TV.pirate_at.z) / 1.4f, 0.18f, 0.004f, 0.3f);
    cw_water_sample ws;
    cw_water_sample_at(water, p.x, p.z, wt, &ws);
    p.y = ws.height;
    float heading = u < 1 ? atan2f(-(pz - TV.pirate_at.z), px - TV.pirate_at.x) : 0.6f;
    cw_node3d_set_position(TV.pirate, p);
    cw_node3d_set_rotation(TV.pirate, (t3_vec3){ atan2f(ws.normal.z, ws.normal.y) * 0.8f, heading, -atan2f(ws.normal.x, ws.normal.y) * 0.8f });
    cw_node3d_set_scale(TV.pirate, (t3_vec3){ PIRATE_SCALE, PIRATE_SCALE, PIRATE_SCALE });
    cw_waterline_update(TV.pirate_wl, water, p, 0.4f, dt);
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
    float sc = (TV.g->opt_cols == 2 ? 0.94f : 1.15f) * (1 + 0.07f * glow);
    cw_node3d_set_position(TV.opt[i], at);
    cw_node3d_set_scale(TV.opt[i], (t3_vec3){ sc, sc, sc });
    cw_node3d_set_rotation(TV.opt[i], (t3_vec3){ 0.32f, 0, 0 });
  }
}

static void sync_cursor(void) {
  const th_state *s = th_game_state(TV.g);
  int turn = bk_match_turn(TV.g->match);
  bool over = bk_match_over(TV.g->match);
  /* the lit corners and sides: a bead each (smaller on sides) */
  for (int v = 0; v < TH_MAXV; v++) {
    int t = TH_T_VERT0 + v;
    bool on = !over && turn >= 0 && TV.g->tmove[t] != BK_MOVE_NONE && TV.g->ton[t];
    set_vis(TV.vdot[v], on);
    if (on) cw_node3d_set_position(TV.vdot[v], (t3_vec3){ TV.g->tpos[t].x, vert_top(s, v) + 0.005f, TV.g->tpos[t].z });
  }
  for (int e = 0; e < TH_MAXE; e++) { /* a ship's place: a bead floating on the water */
    int t = TH_T_SHIP0 + e;
    bool on = !over && turn >= 0 && TV.g->tmove[t] != BK_MOVE_NONE && TV.g->ton[t];
    set_vis(TV.sdot[e], on);
    if (on) { /* a ship that may sail: a wide lit ring round its hull; a place for a ship: a bead */
      float k = th_mv_kind(TV.g->tmove[t]) == TH_UI_SAIL ? 2.6f : 0.9f;
      cw_node3d_set_position(TV.sdot[e], (t3_vec3){ TV.g->tpos[t].x, 0.03f, TV.g->tpos[t].z });
      cw_node3d_set_scale(TV.sdot[e], (t3_vec3){ k, 1, k });
    }
  }
  for (int e = 0; e < TH_MAXE; e++) {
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
    float base = tg >= TH_T_VERT0 && tg < TH_T_EDGE0 ? vert_top(s, tg - TH_T_VERT0) : tg >= TH_T_EDGE0 && tg < TH_T_SHIP0 ? edge_top(s, tg - TH_T_EDGE0)
                 : tg >= TH_T_SHIP0 && tg < TH_T_OPT0 ? 0.03f : tg < TH_T_VERT0 ? cell_top(s, tg) + (th_sea(s, tg) ? 0.03f : 0) : at.y;
    cw_node3d_set_position(TV.marker, (t3_vec3){ at.x, base + 0.008f, at.z });
    /* over a place on the island the bead floats above it; for a plaque it waits at the plaque's left, clear of its words */
    if (tg < TH_T_OPT0) cw_node3d_set_position(TV.pointer, (t3_vec3){ at.x, base + 0.75f + bob, at.z });
    else cw_node3d_set_position(TV.pointer, (t3_vec3){ at.x - (TV.g->opt_cols == 2 ? 0.86f : 0.98f) - 0.04f * bob, base + 0.12f, at.z });
    bk_move m = TV.g->tmove[tg];
    int k = th_mv_kind(m), a = th_mv_a(m);
    if (k == TH_MV_HAMLET && !s->vbuild[a]) {
      ghost = 1;
      float x, z;
      th_vert_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_hamlet[turn], (t3_vec3){ x, vert_top(s, a), z });
      cw_node3d_set_scale(TV.ghost_hamlet[turn], (t3_vec3){ HAMLET_SCALE * 1.03f, HAMLET_SCALE * 1.03f, HAMLET_SCALE * 1.03f });
    } else if (k == TH_MV_TOWN) {
      ghost = 2;
      float x, z;
      th_vert_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_town[turn], (t3_vec3){ x, vert_top(s, a) + 0.01f, z });
      cw_node3d_set_scale(TV.ghost_town[turn], (t3_vec3){ TOWN_SCALE * 1.03f, TOWN_SCALE * 1.03f, TOWN_SCALE * 1.03f });
    } else if (k == TH_MV_PATH) {
      ghost = 3;
      float x, z, yaw;
      th_edge_xz(a, &x, &z, &yaw);
      cw_node3d_set_position(TV.ghost_path[turn], (t3_vec3){ x, edge_top(s, a), z });
      cw_node3d_set_rotation(TV.ghost_path[turn], (t3_vec3){ 0, yaw, 0 });
    } else if (k == TH_MV_SHIP || k == TH_MV_SAIL) {
      ghost = 5;
      float x, z, yaw;
      th_ship_xz(s, k == TH_MV_SAIL ? th_mv_b(m) : a, &x, &z, &yaw);
      cw_node3d_set_position(TV.ghost_sloop[turn], (t3_vec3){ x, 0.0f, z });
      cw_node3d_set_rotation(TV.ghost_sloop[turn], (t3_vec3){ 0, yaw, 0 });
      cw_node3d_set_scale(TV.ghost_sloop[turn], (t3_vec3){ SHIP_SCALE, SHIP_SCALE, SHIP_SCALE });
    } else if (k == TH_MV_PIRATE) {
      ghost = 6;
      float x, z;
      th_cell_xz(a, &x, &z);
      cw_node3d_set_position(TV.ghost_pirate, (t3_vec3){ x, 0.0f, z });
      cw_node3d_set_rotation(TV.ghost_pirate, (t3_vec3){ 0, 0.6f, 0 });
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
    set_vis(TV.ghost_sloop[p], ghost == 5 && p == turn);
  }
  set_vis(TV.ghost_ship, ghost == 4);
  set_vis(TV.ghost_pirate, ghost == 6);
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
        t3_vec3 from = { 10.4f, 1.5f, 6.4f }, to = { 7.95f + 0.62f * (float)dd, TH_DOCK_TOP + 0.18f, 4.5f + 0.1f * (float)dd };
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

static void pill_add(int seat, int res, int value) {
  for (int i = 0; i < TH_PILLS; i++) /* the same change a moment ago: one pill with the sum */
    if (TV.pill[i].live && TV.pill[i].seat == seat && TV.pill[i].res == res && TV.pill[i].age < 0.4f) {
      TV.pill[i].value += value;
      return;
    }
  int oldest = 0;
  for (int i = 0; i < TH_PILLS; i++) {
    if (!TV.pill[i].live) { oldest = i; break; }
    if (TV.pill[i].age > TV.pill[oldest].age) oldest = i;
  }
  TV.pill[oldest] = (th_pill){ seat, res, value, 0, true };
}
static void sync_numbers(void) {
  const th_state *s = th_game_state(TV.g);
  bool rang = false;
  for (int p = 0; p < s->players; p++) {
    int pts = th_points(s, p);
    if (pts != TV.vp[p].target) {
      int d = pts - TV.vp[p].target;
      pill_add(p, -1, d);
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
        pill_add(p, r, show);
        TV.known_res[p][r] += show;
      } else {
        pill_add(p, r, d);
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

/* the pieces against the rules' geometry, measured from the nodes' world transforms: every built path centred on its
 * side's midpoint (worst miss, mm), turned along it (worst yaw, hundredths of a degree) and flat (worst tilt); every
 * building's footprint clear of the number tokens and of the paths' ends at its corner (smallest gap, mm; negative is an
 * overlap). nudge > 0 moves the first path by that many metres first (the check's control). out: paths, buildings,
 * pos_mm, yaw_cdeg, tilt_cdeg, token_gap_mm, path_gap_mm */
void th_view_piece_check(float nudge, int32_t out[7]) {
  const th_state *s = th_game_state(TV.g);
  const th_geo *G = th_geometry();
  float wpos = 0, wyaw = 0, wtilt = 0, tgap = 1e9f, pgap = 1e9f;
  int np = 0, nb = 0;
  for (int e = 0; e < G->ne; e++) {
    if (!cw_node_valid(TV.path[e])) continue;
    if (nudge > 0 && np == 0) {
      t3_vec3 p = cw_node3d_position(TV.path[e]);
      cw_node3d_set_position(TV.path[e], (t3_vec3){ p.x + nudge, p.y, p.z });
    }
    t3_object *o = cw_node3d_object(TV.path[e]);
    t3_object_set_matrix_world(o, cw_node3d_global_transform(TV.path[e]));
    const float *m = (const float *)&o->matrix_world;
    float ax, az, bx, bz;
    th_vert_xz(G->e_v[e][0], &ax, &az);
    th_vert_xz(G->e_v[e][1], &bx, &bz);
    float mx = (ax + bx) * 0.5f, mz = (az + bz) * 0.5f, dx = bx - ax, dz = bz - az, dl = sqrtf(dx * dx + dz * dz);
    float pos = sqrtf((m[12] - mx) * (m[12] - mx) + (m[14] - mz) * (m[14] - mz)) + fabsf(m[13] - edge_top(s, e));
    float xl = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    float c = fabsf((m[0] * dx + m[2] * dz) / (dl * sqrtf(m[0] * m[0] + m[2] * m[2]))), yaw = acosf(c > 1 ? 1 : c) * 57.29578f;
    float tilt = asinf(fminf(1, fabsf(m[1]) / xl)) * 57.29578f;
    if (pos > wpos) wpos = pos;
    if (yaw > wyaw) wyaw = yaw;
    if (tilt > wtilt) wtilt = tilt;
    np++;
  }
  for (int v = 0; v < G->nv; v++) {
    if (!cw_node_valid(TV.bld[v]) || !s->vbuild[v]) continue;
    t3_vec3 sc = { 0 };
    t3_object *o = cw_node3d_object(TV.bld[v]);
    t3_object_set_matrix_world(o, cw_node3d_global_transform(TV.bld[v]));
    const float *m = (const float *)&o->matrix_world;
    sc.x = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    float half = (s->vbuild[v] == TH_B_TOWN ? TOWN_HALF : HAMLET_HALF) * sc.x * 1.4142f; /* the footprint's corner, any turn */
    float vx, vz;
    th_vert_xz(v, &vx, &vz);
    for (int i = 0; i < 3; i++) {
      int cc = G->v_cell[v][i];
      if (cc < 0 || !s->number[cc]) continue;
      float cx, cz;
      th_cell_xz(cc, &cx, &cz);
      float g = sqrtf((cx - m[12]) * (cx - m[12]) + (cz - m[14]) * (cz - m[14])) - TOKEN_R - half;
      if (g < tgap) tgap = g;
    }
    for (int i = 0; i < 3; i++) {
      int e = G->v_edge[v][i];
      if (e < 0 || s->eowner[e] < 0) continue;
      /* the path's end toward this corner, and how far the footprint (a square turned with the building) reaches along
       * the side: their gap along it */
      int o2 = G->e_v[e][0] == v ? G->e_v[e][1] : G->e_v[e][0];
      float ox, oz;
      th_vert_xz(o2, &ox, &oz);
      float ddx = ox - vx, ddz = oz - vz, dd = sqrtf(ddx * ddx + ddz * ddz);
      ddx /= dd, ddz /= dd;
      float ex = vx + ddx * (dd * 0.5f - PATH_HALF), ez = vz + ddz * (dd * 0.5f - PATH_HALF);
      float hl = (s->vbuild[v] == TH_B_TOWN ? TOWN_HALF : HAMLET_HALF);
      float reach = hl * (fabsf(m[0] * ddx + m[2] * ddz) + fabsf(m[8] * ddx + m[10] * ddz));
      float g = (ex - m[12]) * ddx + (ez - m[14]) * ddz - reach;
      if (g < pgap) pgap = g;
    }
    (void)vx, (void)vz;
    nb++;
  }
  out[0] = np, out[1] = nb, out[2] = (int32_t)lroundf(wpos * 1000), out[3] = (int32_t)lroundf(wyaw * 100), out[4] = (int32_t)lroundf(wtilt * 100);
  out[5] = nb ? (int32_t)lroundf(tgap * 1000) : 0, out[6] = nb ? (int32_t)lroundf(pgap * 1000) : 0;
}

/* the ships on the water: every ship's node at its place (worst miss from th_ship_xz, mm) with its hull's waterline (the
 * model's z = 0) on the water's surface there now (worst gap, mm), and the pirate's likewise. nudge > 0 lifts the first
 * ship by that many metres first (the check's control). out: ships, place_mm, float_mm, pirate_float_mm (-1 no pirate) */
void th_view_ship_check(float nudge, int32_t out[4]) {
  const th_state *s = th_game_state(TV.g);
  const th_geo *G = th_geometry();
  cw_node water = cw_node_get(TV.world, "Water");
  double wt = cw_water_time(water);
  float wplace = 0, wfloat = 0;
  int n = 0;
  for (int e = 0; e < G->ne; e++) {
    if (!cw_node_valid(TV.shipn[e])) continue;
    t3_vec3 p = cw_node3d_position(TV.shipn[e]);
    if (nudge > 0 && n == 0) p.y += nudge, cw_node3d_set_position(TV.shipn[e], p);
    float x, z, yaw;
    th_ship_xz(s, e, &x, &z, &yaw);
    float place = sqrtf((p.x - x) * (p.x - x) + (p.z - z) * (p.z - z)), fl = fabsf(p.y - cw_water_height_at(water, p.x, p.z, wt));
    if (place > wplace) wplace = place;
    if (fl > wfloat) wfloat = fl;
    n++;
  }
  out[0] = n, out[1] = (int32_t)lroundf(wplace * 1000), out[2] = (int32_t)lroundf(wfloat * 1000), out[3] = -1;
  if (s->pirate >= 0) {
    t3_vec3 p = cw_node3d_position(TV.pirate);
    out[3] = (int32_t)lroundf(fabsf(p.y - cw_water_height_at(water, p.x, p.z, wt)) * 1000);
  }
}

/* where each building's roof is on the canvas, and its seat: x, y, seat for up to 16 (the roof colour check) */
int th_view_roof_points(int32_t *out, int cap) {
  const th_state *s = th_game_state(TV.g);
  const th_geo *G = th_geometry();
  int n = 0;
  for (int v = 0; v < G->nv && n < cap; v++) {
    if (!s->vbuild[v] || !cw_node_valid(TV.bld[v]) || TV.bld_t[v] < 1) continue;
    float x, z;
    th_vert_xz(v, &x, &z);
    bool town = s->vbuild[v] == TH_B_TOWN;
    /* the roof's near slope: the gable's front half (local +z), a little below the ridge */
    float scl = town ? TOWN_SCALE : HAMLET_SCALE, yaw = 0.3f * (float)((v % 3) - 1);
    float lx = town ? -0.05f : 0, lz = town ? 0.07f : 0.055f, ly = town ? 0.24f : 0.2f;
    t3_vec3 p = { x + scl * (lx * cosf(yaw) + lz * sinf(yaw)), vert_top(s, v) + scl * ly, z + scl * (-lx * sinf(yaw) + lz * cosf(yaw)) };
    cw_vec2 q = world_px(p);
    out[3 * n] = (int32_t)lroundf(q.x), out[3 * n + 1] = (int32_t)lroundf(q.y), out[3 * n + 2] = s->vowner[v];
    n++;
  }
  return n;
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
  for (int i = 0; i < TH_PILLS; i++)
    if (TV.pill[i].live && (TV.pill[i].age += dt) > TH_PILL_LIFE) TV.pill[i].live = false;
  bk_select_update(TV.g->sel, dt);
}
