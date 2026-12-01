/* Sevenfold Vale view (view.h): the valley, its buildings, the path board, power actions, boons and option plaques.
 * The HUD is in hud.c. */
#include "view.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "geom.h"
#include "sound.h"
#include "view_internal.h"

sv_view_state SV;

const uint32_t SV_SEAT_RGB[SV_MAX_PLAYERS] = { 0xe39b2d, 0x2aa198, 0xeee6d2, 0x9b5fc0 };
const uint32_t SV_LAND_RGB[SV_LANDS + 1] = { 0xa9c45a, 0x3f7a3a, 0x5d8a78, 0x9a6a9c, 0x8d8f94, 0xe0c37e, 0xb8573a, 0x3f86bd };
const uint32_t SV_PATH_RGB[SV_PATHS] = { 0xf0b429, 0x3d8fd6, 0x8a5a2b, 0xa9d6e5 };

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

/* ── models ── */
static t3_geometry *hex_geometry(void) {
  sv_gb *b = sv_gb_new();
  sv_gb_prism(b, (t3_vec3){ 0, 0, 0 }, SV_HEX_SIZE * 0.962f, 6, (float)M_PI / 6, -0.22f, 0.0f, 0xffffff, 0x9a9a9a);
  t3_geometry *g = sv_gb_geometry(b);
  sv_gb_free(b);
  return g;
}

/* the decor of a land kind, around the hex's rim (the middle is kept for a building) */
static t3_geometry *decor_geometry(int t, int variant) {
  sv_gb *b = sv_gb_new();
  uint32_t sd = (uint32_t)(t * 977 + variant * 131);
  int n = t == SV_T_GROVE ? 6 : t == SV_T_CRAG ? 5 : 7;
  for (int k = 0; k < n; k++) {
    float a = (float)k * 2 * (float)M_PI / (float)n + 0.6f * rnd(sd + (uint32_t)k), r = 0.27f + 0.1f * rnd(sd + 50 + (uint32_t)k);
    t3_vec3 p = { r * cosf(a), 0, r * sinf(a) };
    float s = 0.75f + 0.5f * rnd(sd + 90 + (uint32_t)k);
    switch (t) {
    case SV_T_MEADOW: { /* grass tufts and flowers */
      sv_gb_cone(b, p, 0.04f * s, 0.07f * s, 5, sv_shade(0x7ea83a, 0.9f + 0.2f * rnd(sd + (uint32_t)k * 3)));
      static const uint32_t FL[3] = { 0xf6e27a, 0xf4f1e8, 0xe58a9b };
      sv_gb_box(b, (t3_vec3){ p.x + 0.05f, 0.012f, p.z - 0.03f }, (t3_vec3){ 0.014f, 0.012f, 0.014f }, a, FL[k % 3]);
      break;
    }
    case SV_T_GROVE:
      sv_gb_cyl(b, p, (t3_vec3){ p.x, 0.05f * s, p.z }, 0.016f, 5, 0x5a3c22);
      sv_gb_cone(b, (t3_vec3){ p.x, 0.04f * s, p.z }, 0.085f * s, 0.2f * s, 7, sv_shade(0x2c5a2a, 0.85f + 0.3f * rnd(sd + (uint32_t)k * 5)));
      sv_gb_cone(b, (t3_vec3){ p.x, 0.13f * s, p.z }, 0.062f * s, 0.15f * s, 7, sv_shade(0x3a6e34, 0.9f + 0.2f * rnd(sd + (uint32_t)k * 7)));
      break;
    case SV_T_FEN:
      if (k % 2 == 0) sv_gb_prism(b, (t3_vec3){ p.x, 0, p.z }, 0.07f * s, 8, 0, 0.0f, 0.006f, 0x3a6a8a, 0x3a6a8a);
      else
        for (int i = 0; i < 4; i++) {
          float ox = 0.018f * (float)(i - 1.5f);
          sv_gb_cyl(b, (t3_vec3){ p.x + ox, 0, p.z + 0.01f * (float)(i % 2) }, (t3_vec3){ p.x + ox * 1.4f, 0.09f * s, p.z }, 0.005f, 4, 0x8a9a4a);
        }
      break;
    case SV_T_HEATH:
      sv_gb_dome(b, p, 0.06f * s, 0.045f * s, 7, sv_shade(0x8c5a96, 0.85f + 0.3f * rnd(sd + (uint32_t)k * 11)));
      sv_gb_dome(b, (t3_vec3){ p.x + 0.03f, 0, p.z + 0.02f }, 0.035f * s, 0.03f * s, 6, 0x6f7a3e);
      break;
    case SV_T_CRAG:
      sv_gb_cone(b, p, 0.08f * s, 0.15f * s, 5, sv_shade(0x7f8086, 0.85f + 0.3f * rnd(sd + (uint32_t)k * 13)));
      sv_gb_box(b, (t3_vec3){ p.x + 0.04f, 0.02f, p.z }, (t3_vec3){ 0.03f, 0.02f, 0.025f }, a, 0x9a9ca0);
      break;
    case SV_T_DUNE:
      sv_gb_dome(b, p, 0.09f * s, 0.035f * s, 9, sv_shade(0xd8b56a, 0.95f + 0.1f * rnd(sd + (uint32_t)k)));
      break;
    case SV_T_RIVER: /* ripples: pale bands drifting across the water */
      if (k < 2) {
        float zz = -0.22f + 0.2f * (float)k + 0.05f * rnd(sd + (uint32_t)k), xx = 0.08f * (rnd(sd + 7 + (uint32_t)k) - 0.5f);
        sv_gb_box(b, (t3_vec3){ xx, 0.004f, zz }, (t3_vec3){ 0.13f + 0.05f * rnd(sd + 3 + (uint32_t)k), 0.002f, 0.008f }, 0.15f, 0x5d9ccc);
      }
      break;
    default: /* Redrock: small mesas */
      sv_gb_prism(b, p, 0.06f * s, 6, a, 0.0f, 0.08f * s, 0xc4643e, 0x8e3f24);
      break;
    }
  }
  t3_geometry *g = sv_gb_geometry(b);
  sv_gb_free(b);
  return g;
}

/* the buildings: modelled in Blender (models/buildings.blend), drawn from assets/models/buildings.glb. Each type is
 * one glTF mesh (named after it) with up to four primitives, one per material slot: the owner's colour (walls,
 * banners, awning stripes), a deep shade of it (roofs, spires, domes), neutral matte detail in its vertex colours
 * (stone, timber, windows, doors) and metal where metal is (finials, a bell, a portcullis). The models carry their
 * size: footprint and height grow from the cottage to the sanctum. Every instance shares the parts and the
 * materials. */
static const char *const MODEL_NAMES[SV_B_KINDS] = { NULL, "cottage", "market", "shrine", "keep", "sanctum" };
static const char *const SLOT_NAMES[SV_SLOTS] = { "sv_seat", "sv_seatdark", "sv_detail", "sv_metal" };

static int model_kind(const t3_object *o) {
  for (; o; o = o->parent)
    if (o->name)
      for (int k = 1; k < SV_B_KINDS; k++)
        if (strcmp(o->name, MODEL_NAMES[k]) == 0) return k;
  return 0;
}
static void take_part(t3_object *o, void *user) {
  (void)user;
  if (o->type != T3_MESH) return;
  t3_mesh *mesh = (t3_mesh *)o;
  int kind = model_kind(o), slot = -1;
  const char *mn = mesh->material_count == 1 && mesh->materials[0] ? mesh->materials[0]->name : NULL;
  for (int i = 0; mn && i < SV_SLOTS; i++)
    if (strcmp(mn, SLOT_NAMES[i]) == 0) slot = i;
  if (!kind || slot < 0) CW_FATAL("sevenfoldvale: buildings.glb has a part '%s' with material '%s' (not a building and slot)", o->name ? o->name : "?", mn ? mn : "?");
  if (SV.bld_part[kind][slot]) CW_FATAL("sevenfoldvale: buildings.glb: %s has two %s parts", MODEL_NAMES[kind], SLOT_NAMES[slot]);
  t3_geometry *g = mesh->geometry;
  if (!g->attributes[T3_ATTR_COLOR]) CW_FATAL("sevenfoldvale: buildings.glb: %s %s has no vertex colours", MODEL_NAMES[kind], SLOT_NAMES[slot]);
  t3_retain(g);
  SV.bld_part[kind][slot] = g;
  if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
  if (g->bounding_box.min.y < SV.bld_low[kind]) SV.bld_low[kind] = g->bounding_box.min.y;
  if (g->bounding_box.max.y > SV.bld_high[kind]) SV.bld_high[kind] = g->bounding_box.max.y;
}
static void load_buildings(void) {
  cw_res r = cw_res_load("models/buildings.glb", CW_RES_GLTF);
  const cw_gltf *gl = cw_res_gltf(r);
  if (!gl) CW_FATAL("sevenfoldvale: models/buildings.glb did not load");
  for (int k = 1; k < SV_B_KINDS; k++) SV.bld_low[k] = 1e9f, SV.bld_high[k] = -1e9f;
  t3_object_traverse(gl->gltf->scene, take_part, NULL);
  for (int k = 1; k < SV_B_KINDS; k++)
    if (!SV.bld_part[k][SV_SLOT_SEAT] || !SV.bld_part[k][SV_SLOT_SEATDARK] || !SV.bld_part[k][SV_SLOT_DETAIL])
      CW_FATAL("sevenfoldvale: buildings.glb: %s lacks a seat, roof or detail part", MODEL_NAMES[k]);
  /* (the parts are retained here; the resource stays loaded for the cart's life) */
}

/* the test switch SEVENFOLDVALE_TEST_ONE_MODEL=1 draws every type with the cottage (a control the lineup check must
 * catch); SEVENFOLDVALE_TEST_LIFT=<m> lifts every building off its hex (a control the grounding check must catch) */
static int model_of(int kind) { return SV.one_model ? SV_B_COTTAGE : kind; }

static cw_node building_node(cw_node parent, int kind, int seat, bool shadow) {
  shadow = shadow && !SV.no_shadow;
  int m = model_of(kind);
  t3_material *mats[SV_SLOTS] = { SV.seat_mat[seat][0], SV.seat_mat[seat][1], SV.detail_mat, SV.metal_mat };
  cw_node last = { 0 };
  for (int i = 0; i < SV_SLOTS; i++)
    if (SV.bld_part[m][i]) last = sv_mesh_node(parent, SV_BUILD_NAMES[kind], SV.bld_part[m][i], &mats[i], 1, shadow);
  return last;
}

/* ── the table ── */
static void build_land(void) {
  const sv_map_def *m = sv_map();
  cw_vec2 half = sv_board_half();
  sv_gb *b = sv_gb_new();
  /* the table under everything, and the board's frame */
  sv_gb_box(b, (t3_vec3){ 0, -0.5f, 0 }, (t3_vec3){ 12.0f, 0.22f, 8.0f }, 0, 0x4a2e1a);
  for (int i = 0; i < 26; i++)
    sv_gb_box(b, (t3_vec3){ 0, -0.275f, -7.8f + 0.62f * (float)i }, (t3_vec3){ 11.9f, 0.004f, 0.3f }, 0, sv_shade(0x5c3a22, 0.88f + 0.22f * rnd((uint32_t)i)));
  sv_gb_box(b, (t3_vec3){ SV_BOARD_X, -0.25f, 0 }, (t3_vec3){ half.x + 0.3f, 0.03f, half.y + 0.3f }, 0, 0x2f2a22);
  float rim = 0.08f;
  sv_gb_box(b, (t3_vec3){ SV_BOARD_X, -0.2f, -half.y - 0.33f }, (t3_vec3){ half.x + 0.41f, 0.06f, rim }, 0, 0x6d4a2a);
  sv_gb_box(b, (t3_vec3){ SV_BOARD_X, -0.2f, half.y + 0.33f }, (t3_vec3){ half.x + 0.41f, 0.06f, rim }, 0, 0x6d4a2a);
  sv_gb_box(b, (t3_vec3){ SV_BOARD_X - half.x - 0.33f, -0.2f, 0 }, (t3_vec3){ rim, 0.06f, half.y + 0.27f }, 0, 0x6d4a2a);
  sv_gb_box(b, (t3_vec3){ SV_BOARD_X + half.x + 0.33f, -0.2f, 0 }, (t3_vec3){ rim, 0.06f, half.y + 0.27f }, 0, 0x6d4a2a);
  t3_material *tm = sv_vc_material(0.75f);
  sv_mesh_node(SV.world, "Table", sv_gb_geometry(b), &tm, 1, false);
  t3_release(tm);
  sv_gb_free(b);
  SV.hex_geo = hex_geometry();
  for (int t = 0; t <= SV_LANDS; t++) {
    SV.land_mat[t] = t3_mesh_standard_material_new(SV_LAND_RGB[t]);
    SV.land_mat[t]->vertex_colors = true;
    SV.land_mat[t]->roughness = t == SV_T_RIVER ? 0.35f : 0.92f;
    SV.land_mat[t]->side = T3_DOUBLE_SIDE;
    for (int v = 0; v < 3; v++) SV.decor_geo[t][v] = decor_geometry(t, v);
  }
  sv_gb *rg = sv_gb_new();
  sv_gb_ring(rg, (t3_vec3){ 0, 0, 0 }, SV_HEX_SIZE * 0.74f, SV_HEX_SIZE * 0.88f, 6, (float)M_PI / 6, 0.006f, 0xffffff);
  t3_geometry *ring_geo = sv_gb_geometry(rg);
  sv_gb_free(rg);
  SV.ring_mat[0] = sv_flat_material(0xf3e3b0, 0.6f, 0);
  SV.ring_mat[0]->emissive = sv_lin(0xf3e3b0);
  SV.ring_mat[0]->emissive_intensity = 0.45f;
  for (int h = 0; h < m->nhex; h++) {
    SV.hex[h] = sv_mesh_node(SV.world, "Hex", SV.hex_geo, &SV.land_mat[m->terrain[h]], 1, false);
    SV.ring[h] = sv_mesh_node(SV.world, "Legal", ring_geo, &SV.ring_mat[0], 1, false);
    cw_node_set(SV.ring[h], "layers", cw_val_int(2));
    set_vis(SV.ring[h], false);
    SV.shown_land[h] = -1;
  }
}

static void build_pieces(void) {
  load_buildings();
  /* walls in the seat's colour, roofs a deeper shade of it (still clearly the seat's from the table camera, which
   * mostly sees roofs): a building reads as its owner's from across the table. Matte; the vertex colours shade the
   * roof's tile rows */
  for (int p = 0; p < SV_MAX_PLAYERS; p++) {
    SV.seat_mat[p][0] = sv_flat_material(SV_SEAT_RGB[p], 0.85f, 0);
    SV.seat_mat[p][1] = sv_flat_material(sv_mix(sv_shade(SV_SEAT_RGB[p], 0.72f), 0x3a2418, 0.18f), 0.88f, 0);
    for (int i = 0; i < 2; i++) SV.seat_mat[p][i]->vertex_colors = true;
  }
  SV.detail_mat = sv_vc_material(0.88f);
  SV.metal_mat = sv_flat_material(0xffffff, 0.42f, 0.85f);
  SV.metal_mat->vertex_colors = true;
  /* ghosts: one of each building, and the land a reshape would make */
  for (int p = 0; p < SV_MAX_PLAYERS; p++)
    for (int k = 1; k < SV_B_KINDS; k++) {
      SV.ghost_bld[p][k] = cw_node_new("Node3D", "Ghost");
      cw_node_add_child(SV.world, SV.ghost_bld[p][k]);
      building_node(SV.ghost_bld[p][k], k, p, false);
      bk_ghost_set(SV.ghost_bld[p][k], 0.55f);
      set_vis(SV.ghost_bld[p][k], false);
    }
  SV.ghost_land_mat = t3_mesh_standard_material_new(0xffffff);
  SV.ghost_land_mat->transparent = true;
  SV.ghost_land_mat->opacity = 0.7f;
  SV.ghost_land_mat->depth_write = false;
  SV.ghost_land_mat->side = T3_DOUBLE_SIDE;
  sv_gb *b = sv_gb_new();
  sv_gb_prism(b, (t3_vec3){ 0, 0, 0 }, SV_HEX_SIZE * 0.9f, 6, (float)M_PI / 6, 0.0f, 0.012f, 0xffffff, 0xffffff);
  SV.ghost_land = sv_mesh_node(SV.world, "GhostLand", sv_gb_geometry(b), &SV.ghost_land_mat, 1, false);
  sv_gb_free(b);
  set_vis(SV.ghost_land, false);
  /* the cursor: a ring on the table and a bead above */
  SV.marker = prim(SV.world, "Marker", "CYLINDER", (t3_vec3){ 0.3f, 0.014f, 0.3f }, 0xffffff, 0.5f);
  cw_node_set(SV.marker, "layers", cw_val_int(2));
  cw_node_set(SV.marker, "cast_shadow", cw_val_bool(false));
  SV.pointer = prim(SV.world, "Pointer", "SPHERE", (t3_vec3){ 0.11f, 0.11f, 0.11f }, 0xffffff, 0.4f);
  cw_node_set(SV.pointer, "layers", cw_val_int(2));
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  sv_paint_face(face, px);
}

static void build_side(void) {
  bk_cards_init(SV.tree, paint, NULL);
  sv_tips_init();
  /* the path board */
  SV.paths = bk_card_new(SV.world, "Paths", &(bk_card_desc){ .width = SV_PATH_BOARD_W, .height = 6.25f, .thickness = 0.05f, .corner = 0.08f,
                                                              .front = SV_FACE_PATHS, .back = -1, .face_px = 1100,
                                                              .edge = { 0.36f, 0.25f, 0.16f, 1 } });
  t3_vec3 pb = sv_path_board_at();
  cw_node3d_set_position(SV.paths, (t3_vec3){ pb.x, pb.y, pb.z + 0.27f });
  for (int p = 0; p < SV_MAX_PLAYERS; p++)
    for (int t = 0; t < SV_PATHS; t++) {
      SV.path_marker[p][t] = prim(SV.world, "PathMarker", "CYLINDER", (t3_vec3){ 0.17f, 0.08f, 0.17f }, SV_SEAT_RGB[p], 0.6f);
      set_vis(SV.path_marker[p][t], false);
    }
  for (int a = 0; a < SV_POWER_ACTS; a++) {
    SV.power[a] = bk_card_new(SV.world, "PowerAction", &(bk_card_desc){ .width = SV_TILE, .height = SV_TILE, .thickness = 0.03f, .corner = 0.06f,
                                                                        .front = SV_FACE_POWER0 + a, .back = -1, .face_px = 300,
                                                                        .edge = { 0.3f, 0.2f, 0.36f, 1 } });
    cw_node3d_set_position(SV.power[a], sv_power_at(a));
    SV.power_used[a] = prim(SV.world, "Taken", "CYLINDER", (t3_vec3){ 0.62f, 0.05f, 0.62f }, 0x4a4450, 0.7f);
    set_vis(SV.power_used[a], false);
  }
  for (int b = 0; b < SV_BOONS; b++) {
    SV.boon[b] = bk_card_new(SV.world, "Boon", &(bk_card_desc){ .width = SV_TILE, .height = SV_TILE, .thickness = 0.03f, .corner = 0.06f,
                                                                .front = SV_FACE_BOON0 + b, .back = -1, .face_px = 300,
                                                                .edge = { 0.55f, 0.45f, 0.25f, 1 } });
    SV.boon_owner[b] = prim(SV.world, "BoonOwner", "CYLINDER", (t3_vec3){ 0.26f, 0.06f, 0.26f }, 0xffffff, 0.6f);
    set_vis(SV.boon_owner[b], false);
    for (int c = 0; c < 9; c++) {
      SV.boon_coin[b][c] = prim(SV.world, "Coin", "CYLINDER", (t3_vec3){ 0.15f, 0.03f, 0.15f }, 0xe0b23a, 0.35f);
      cw_node_set(SV.boon_coin[b][c], "metalness", cw_val_float(0.7f));
      set_vis(SV.boon_coin[b][c], false);
    }
  }
  for (int i = 0; i < SV_OPTS; i++) {
    SV.opt[i] = bk_card_new(SV.world, "Option", &(bk_card_desc){ .width = 1.2f, .height = 0.62f, .thickness = 0.035f, .corner = 0.07f,
                                                                .front = SV_FACE_PASS, .back = -1, .face_px = 220,
                                                                .edge = { 0.36f, 0.25f, 0.16f, 1 } });
    SV.opt_face[i] = SV_FACE_PASS;
    set_vis(SV.opt[i], false);
  }
}

/* the test switches (read when a match starts: a host's env request comes after init): SEVENFOLDVALE_LINEUP=1 shows
 * the lineup of building types instead of the match's buildings (2: the same hexes bare, the baseline a measurement
 * diffs against; 3: the lineup without shadows, 4: bare without), SEVENFOLDVALE_TEST_ONE_MODEL=1 and
 * SEVENFOLDVALE_TEST_LIFT=<m> (controls, see model_of) */
static void read_switches(void) {
  SV.nlineup = 0;
  const char *e = cw_test_env("SEVENFOLDVALE_LINEUP");
  SV.lineup = e ? atoi(e) : 0;
  SV.no_shadow = SV.lineup >= 3;
  e = cw_test_env("SEVENFOLDVALE_TEST_ONE_MODEL");
  SV.one_model = e && e[0] == '1';
  e = cw_test_env("SEVENFOLDVALE_TEST_LIFT");
  SV.test_lift = e ? (float)atof(e) : 0;
  if (SV.lineup) { /* rows 2 and 5 of the valley: land hexes two or more columns apart, cottage to sanctum */
    const sv_map_def *m = sv_map();
    static const int ROW[2] = { 2, 5 }, SEAT[2] = { 0, 2 };
    for (int r = 0; r < 2; r++) {
      int last = -9, k = SV_B_COTTAGE;
      for (int h = 0; h < m->nhex && k < SV_B_KINDS; h++) {
        int col = h - ROW[r] * m->cols;
        if (m->r[h] != ROW[r] || m->terrain[h] == SV_T_RIVER || col - last < 2) continue;
        SV.lineup_hex[SV.nlineup] = h, SV.lineup_kind[SV.nlineup] = k++, SV.lineup_seat[SV.nlineup++] = SEAT[r];
        last = col;
      }
      if (k != SV_B_KINDS) CW_FATAL("sevenfoldvale: the lineup row %d has too few land hexes", ROW[r]);
    }
  }
}

void sv_view_init(cw_tree *tree, cw_node world, cw_node cam, sv_game *g) {
  memset(&SV, 0, sizeof SV);
  SV.tree = tree, SV.world = world, SV.cam = cam, SV.g = g;
  build_land();
  build_pieces();
  build_side();
  sv_sound_init();
  /* the camera frames the valley, the path board on the right and the rows on both edges */
  /* framed (a numeric fit over the table's extents) between the player panels and the focus band, clear of the round
   * tiles on the left */
  float d = 14.55f;
  t3_vec3 tgt = { -0.40f, 0, 0.24f };
  cw_node3d_set_position(SV.cam, (t3_vec3){ tgt.x, tgt.y + d * 0.86f, tgt.z + d * 0.5f });
  cw_node3d_look_at(SV.cam, tgt, (t3_vec3){ 0, 1, 0 });
}

void sv_view_start(void) {
  const sv_state *s = sv_game_state(SV.g);
  read_switches();
  for (int h = 0; h < sv_map()->nhex; h++) {
    SV.shown_land[h] = -1;
    SV.land_t[h] = 10;
    if (cw_node_valid(SV.bld[h])) cw_node_free(SV.bld[h]), SV.bld[h] = (cw_node){ 0 };
    SV.shown_bld[h] = 0, SV.shown_owner[h] = -1;
    if (cw_node_valid(SV.town_flag[h])) cw_node_free(SV.town_flag[h]), SV.town_flag[h] = (cw_node){ 0 };
  }
  for (int p = 0; p < SV_MAX_PLAYERS; p++) {
    bk_counter_init(&SV.vp[p], s->p[p].vp);
    SV.pill_value[p] = SV.pill_pending[p] = 0, SV.pill_age[p] = SV_PILL_LIFE;
    for (int b = 0; b < 3; b++) SV.shown_bowl[p][b] = SV.known_bowl[p][b] = s->p[p].bowl[b];
    for (int t = 0; t < SV_PATHS; t++) SV.marker_y[p][t] = -1;
  }
  for (int i = 0; i < SV_TOKENS; i++) SV.tok[i].live = false;
}

const sv_view_stats *sv_view_stats_get(void) { return &SV.stats; }
int sv_view_lineup(int *hex, int *kind, int *seat, int cap) {
  int n = SV.nlineup < cap ? SV.nlineup : cap;
  for (int i = 0; i < n; i++) hex[i] = SV.lineup_hex[i], kind[i] = SV.lineup_kind[i], seat[i] = SV.lineup_seat[i];
  return SV.lineup ? SV.nlineup : 0;
}

/* ── per frame ── */
static void sync_land(float dt) {
  const sv_state *s = sv_game_state(SV.g);
  const sv_map_def *m = sv_map();
  for (int h = 0; h < m->nhex; h++) {
    int t = s->terrain[h];
    if (t != SV.shown_land[h]) {
      bool first = SV.shown_land[h] < 0;
      SV.shown_land[h] = t;
      cw_node_free(SV.hex[h]);
      SV.hex[h] = sv_mesh_node(SV.world, "Hex", SV.hex_geo, &SV.land_mat[t], 1, false);
      if (cw_node_valid(SV.decor[h])) cw_node_free(SV.decor[h]), SV.decor[h] = (cw_node){ 0 };
      {
        t3_material *dm = sv_vc_material(0.9f);
        SV.decor[h] = sv_mesh_node(SV.world, "Decor", SV.decor_geo[t][hash32((uint32_t)h) % 3], &dm, 1, true);
        t3_release(dm);
      }
      SV.land_t[h] = first ? 10 : 0;
      if (!first) SV.stats.reshapes_shown++, sv_sound_play(SV_SND_RESHAPE, sv_hex_at(h, 0).x / 8.0f, 0.92f + 0.04f * (float)(h % 4));
    }
    /* a reshaped hex rises out of the board with a small overshoot, its decor growing in after it */
    SV.land_t[h] += dt;
    float u = clamp01(SV.land_t[h] / 0.55f), e = ease_out_back(u);
    t3_vec3 c = sv_hex_at(h, 0);
    float top = sv_ground(t);
    cw_node3d_set_position(SV.hex[h], (t3_vec3){ c.x, top - 0.12f * (1 - e), c.z });
    if (cw_node_valid(SV.decor[h])) {
      float g = clamp01((SV.land_t[h] - 0.2f) / 0.5f), sc = ease_out_back(g);
      float yaw = (float)(hash32((uint32_t)h * 7u) % 6) * (float)M_PI / 3;
      cw_node3d_set_position(SV.decor[h], (t3_vec3){ c.x, top - 0.12f * (1 - e), c.z });
      cw_node3d_set_scale(SV.decor[h], (t3_vec3){ sc + 0.001f, sc + 0.001f, sc + 0.001f });
      cw_node3d_set_rotation(SV.decor[h], (t3_vec3){ 0, yaw, 0 });
    }
    cw_node3d_set_position(SV.ring[h], (t3_vec3){ c.x, top + 0.002f, c.z });
  }
}

static void sync_buildings(float dt) {
  const sv_state *s = sv_game_state(SV.g);
  bool town_rang = false;
  int32_t checked = 0;
  float gap_max = 0;
  for (int h = 0; h < sv_map()->nhex; h++) {
    int b = s->bld[h], o = s->owner[h];
    if (SV.lineup) { /* the test view: the lineup's buildings only (none at all in the bare modes) */
      b = 0, o = -1;
      for (int i = 0; i < SV.nlineup && (SV.lineup == 1 || SV.lineup == 3); i++)
        if (SV.lineup_hex[i] == h) b = SV.lineup_kind[i], o = SV.lineup_seat[i];
    }
    if (b != SV.shown_bld[h] || o != SV.shown_owner[h]) {
      if (cw_node_valid(SV.bld[h])) cw_node_free(SV.bld[h]), SV.bld[h] = (cw_node){ 0 };
      SV.shown_bld[h] = b, SV.shown_owner[h] = o;
      if (b) {
        SV.bld[h] = cw_node_new("Node3D", "Building");
        cw_node_add_child(SV.world, SV.bld[h]);
        building_node(SV.bld[h], b, o, true);
        SV.bld_t[h] = SV.lineup ? 10 : 0;
      }
    }
    if (b) { /* it drops in and lands with a bounce */
      float t0 = SV.bld_t[h];
      SV.bld_t[h] += dt;
      float u = clamp01((SV.bld_t[h] - 0.15f) / 0.45f);
      if (t0 < 0.6f && SV.bld_t[h] >= 0.6f) /* it touches down: the knock, deeper for the bigger buildings */
        SV.stats.buildings_landed++, sv_sound_play(SV_SND_LAND, sv_hex_at(h, 0).x / 8.0f, b == SV_B_COTTAGE ? 1.08f : b == SV_B_MARKET ? 0.95f : 0.84f);
      t3_vec3 c = sv_hex_at(h, sv_ground(s->terrain[h]));
      float y = c.y + 0.9f * (1 - ease_out_back(u)) + SV.test_lift;
      float squash = u >= 1 ? 1 : 1 + 0.12f * sinf(u * (float)M_PI);
      cw_node3d_set_position(SV.bld[h], (t3_vec3){ c.x, y, c.z });
      cw_node3d_set_scale(SV.bld[h], (t3_vec3){ 1 / sqrtf(squash), squash, 1 / sqrtf(squash) });
      cw_node3d_set_rotation(SV.bld[h], (t3_vec3){ 0, SV.lineup ? 0 : 0.35f * (float)((h % 3) - 1), 0 });
      if (u >= 1 && cw_node_valid(SV.hex[h])) { /* grounding: the model's foot against the hex's top, as the scene has them */
        const t3_mat4 *w = cw_node3d_global_transform(SV.bld[h]);
        float foot = w->e[5] * SV.bld_low[model_of(b)] + w->e[13];
        float top = cw_node3d_global_position(SV.hex[h]).y; /* the hex prism's top is its origin */
        float gap = fabsf(foot - top);
        if (gap > gap_max) gap_max = gap;
        checked++;
      }
    }
    /* the keep and the sanctum fill their hex: the rim's decor would stand in their walls, so it goes while they do */
    if (cw_node_valid(SV.decor[h])) set_vis(SV.decor[h], !(b == SV_B_KEEP || b == SV_B_SANCTUM));
    bool town = b && s->town[h] && !SV.lineup;
    if (town && !cw_node_valid(SV.town_flag[h])) {
      if (!town_rang) sv_sound_play(SV_SND_TOWN, sv_hex_at(h, 0).x / 8.0f, 1), town_rang = true; /* once for the whole town */
      SV.town_flag[h] = prim(SV.world, "Town", "CYLINDER", (t3_vec3){ 0.72f, 0.02f, 0.72f }, 0xe8c25a, 0.35f);
      cw_node_set(SV.town_flag[h], "metalness", cw_val_float(0.6f));
      cw_node_set(SV.town_flag[h], "cast_shadow", cw_val_bool(false));
    }
    if (!town && cw_node_valid(SV.town_flag[h])) cw_node_free(SV.town_flag[h]), SV.town_flag[h] = (cw_node){ 0 };
    if (town) {
      t3_vec3 c = sv_hex_at(h, sv_ground(s->terrain[h]) + 0.008f);
      cw_node3d_set_position(SV.town_flag[h], c);
    }
  }
  SV.stats.grounded_checked = checked;
  SV.stats.ground_gap_um = (int32_t)lroundf(gap_max * 1e6f);
}

static void sync_side(float dt) {
  const sv_state *s = sv_game_state(SV.g);
  int turn = bk_match_turn(SV.g->match);
  /* path markers: one per seat per path, side by side in the column, easing up the steps */
  for (int p = 0; p < SV_MAX_PLAYERS; p++)
    for (int t = 0; t < SV_PATHS; t++) {
      bool on = p < s->players && s->p[p].folk >= 0;
      set_vis(SV.path_marker[p][t], on);
      if (!on) continue;
      float target = (float)s->p[p].path[t];
      if (SV.marker_y[p][t] < 0) SV.marker_y[p][t] = target;
      float k = 1 - expf(-dt * 5);
      SV.marker_y[p][t] += (target - SV.marker_y[p][t]) * k;
      t3_vec3 a = sv_path_step_at(t, 0);
      /* two by two in the cell, so markers on one step never hide each other */
      float ox = ((float)(p % 2) - 0.5f) * 0.2f, oz = ((float)(p / 2) - 0.5f) * 0.2f;
      float hop = fabsf(target - SV.marker_y[p][t]) > 0.02f ? 0.12f * sinf(fmodf(SV.marker_y[p][t], 1.0f) * (float)M_PI) : 0;
      cw_node3d_set_position(SV.path_marker[p][t], (t3_vec3){ a.x + ox, a.y + 0.03f + hop, a.z + oz - SV.marker_y[p][t] * SV_PATH_STEP });
    }
  for (int a = 0; a < SV_POWER_ACTS; a++) {
    bool used = (s->power_used >> a) & 1;
    set_vis(SV.power_used[a], used);
    t3_vec3 at = sv_power_at(a);
    float glow = turn >= 0 ? bk_select_glow(SV.g->sel, turn, SV_T_POWER0 + a) : 0;
    at.y += 0.08f * glow;
    cw_node3d_set_position(SV.power[a], at);
    float sc = 1 + 0.08f * glow;
    cw_node3d_set_scale(SV.power[a], (t3_vec3){ sc, sc, sc });
    if (used) cw_node3d_set_position(SV.power_used[a], (t3_vec3){ at.x, at.y + 0.05f, at.z });
  }
  for (int b = 0; b < SV_BOONS; b++) {
    bool inplay = s->boon_owner[b] != -2;
    set_vis(SV.boon[b], inplay);
    t3_vec3 at = sv_boon_at(s, b);
    float glow = turn >= 0 ? bk_select_glow(SV.g->sel, turn, SV_T_BOON0 + b) : 0;
    at.y += 0.08f * glow;
    cw_node3d_set_position(SV.boon[b], at);
    float sc = 1 + 0.08f * glow;
    cw_node3d_set_scale(SV.boon[b], (t3_vec3){ sc, sc, sc });
    int o = s->boon_owner[b];
    set_vis(SV.boon_owner[b], inplay && o >= 0);
    if (o >= 0) {
      set_col(SV.boon_owner[b], SV_SEAT_RGB[o], 0.15f);
      cw_node3d_set_position(SV.boon_owner[b], (t3_vec3){ at.x + 0.4f, at.y + 0.05f, at.z - 0.4f });
    }
    for (int c = 0; c < 9; c++) {
      bool on = inplay && o == -1 && c < s->boon_coins[b];
      set_vis(SV.boon_coin[b][c], on);
      if (on) cw_node3d_set_position(SV.boon_coin[b][c], (t3_vec3){ at.x - 0.3f + 0.17f * (float)(c / 3), at.y + 0.04f + 0.032f * (float)(c % 3), at.z + 0.7f });
    }
  }
  bool person = turn >= 0 && !sv_game_is_cpu(SV.g, turn);
  for (int i = 0; i < SV_OPTS; i++) {
    bool on = i < SV.g->nopts && SV.g->tmove[SV_T_OPT0 + i] != BK_MOVE_NONE && !bk_match_over(SV.g->match);
    set_vis(SV.opt[i], on);
    if (!on) continue;
    int face = sv_option_face(s, SV.g->tmove[SV_T_OPT0 + i]);
    if (face != SV.opt_face[i]) bk_card_set_front(SV.opt[i], face), SV.opt_face[i] = face;
    float glow = turn >= 0 ? bk_select_glow(SV.g->sel, turn, SV_T_OPT0 + i) : 0;
    t3_vec3 at = sv_opt_at(i, SV.g->nopts);
    at.y += 0.08f * glow * (person ? 1.0f : 0.7f);
    float sc = (SV.g->nopts > 6 ? 1.22f : 1.32f) * (1 + 0.08f * glow);
    cw_node3d_set_position(SV.opt[i], at);
    cw_node3d_set_scale(SV.opt[i], (t3_vec3){ sc, sc, sc });
    cw_node3d_set_rotation(SV.opt[i], (t3_vec3){ -0.3f, 0, 0 });
  }
}

static void sync_cursor(void) {
  const sv_state *s = sv_game_state(SV.g);
  int turn = bk_match_turn(SV.g->match);
  bool over = bk_match_over(SV.g->match);
  /* every hex a choice is on, ringed in the colour of the seat to move */
  for (int h = 0; h < sv_map()->nhex; h++) {
    bool on = !over && turn >= 0 && SV.g->tmove[SV_T_HEX0 + h] != BK_MOVE_NONE;
    set_vis(SV.ring[h], on);
  }
  int tg = turn >= 0 && !over ? bk_select_target(SV.g->sel, turn) : -1;
  bool show = tg >= 0 && SV.g->tmove[tg] != BK_MOVE_NONE && !(SV.g->help_open && !sv_game_is_cpu(SV.g, turn));
  set_vis(SV.marker, show && tg >= SV_T_HEX0);
  set_vis(SV.pointer, show);
  int ghost = 0;
  bool land = false;
  if (show) {
    t3_vec3 at = SV.g->tpos[tg];
    float bob = 0.04f * sinf((float)cw_time() * 2.2f);
    set_col(SV.marker, SV_SEAT_RGB[turn], 0.6f);
    set_col(SV.pointer, SV_SEAT_RGB[turn], 0.7f);
    cw_node3d_set_position(SV.marker, (t3_vec3){ at.x, at.y + 0.006f, at.z });
    float up = tg >= SV_T_HEX0 ? 1.2f : 0.42f; /* over the hex: above the tallest building's finial */
    cw_node3d_set_position(SV.pointer, (t3_vec3){ at.x, at.y + up + bob, at.z });
    bk_move m = SV.g->tmove[tg];
    int k = sv_mv_kind(m), a = sv_mv_a(m), b = sv_mv_b(m);
    int hex = -1;
    if (k == SV_MV_SETTLE || k == SV_MV_PLACE) {
      hex = a;
      ghost = s->phase == SV_PH_SPADE ? 0 : SV_B_COTTAGE;
      land = sv_steps(s, turn, s->terrain[a]) > 0;
    } else if (k == SV_MV_UPGRADE) {
      hex = a;
      ghost = b ? b : SV_B_KEEP;
    } else if ((k == SV_MV_BUILD || k == SV_MV_SHRINE || k == SV_MV_KEEP) && s->pick_hex >= 0) {
      hex = s->pick_hex;
      ghost = k == SV_MV_BUILD ? SV_B_COTTAGE : k == SV_MV_SHRINE ? SV_B_SHRINE : SV_B_KEEP;
    }
    if (hex >= 0) {
      float top = sv_ground(land ? sv_home(s, turn) : s->terrain[hex]);
      t3_vec3 c = sv_hex_at(hex, top);
      if (land) {
        SV.ghost_land_mat->color = sv_lin(SV_LAND_RGB[sv_home(s, turn)]);
        cw_node3d_set_position(SV.ghost_land, (t3_vec3){ c.x, sv_ground(s->terrain[hex]) + 0.004f, c.z });
      }
      if (ghost) {
        float sc = 1;
        cw_node gn = SV.ghost_bld[turn][ghost]; /* in the mover's colour */
        cw_node3d_set_position(gn, (t3_vec3){ c.x, c.y + (s->bld[hex] ? 0.02f : 0), c.z });
        cw_node3d_set_scale(gn, (t3_vec3){ sc * 1.04f, sc * 1.04f, sc * 1.04f });
        cw_node3d_set_rotation(gn, (t3_vec3){ 0, 0.35f * (float)((hex % 3) - 1), 0 });
      }
    }
  }
  for (int p = 0; p < SV_MAX_PLAYERS; p++)
    for (int k = 1; k < SV_B_KINDS; k++) set_vis(SV.ghost_bld[p][k], k == ghost && p == turn);
  set_vis(SV.ghost_land, land);
  if (ghost || land) SV.stats.ghost_shown++;
}

static void sync_scores(void) {
  const sv_state *s = sv_game_state(SV.g);
  bool rang = false;
  for (int p = 0; p < s->players; p++)
    if (s->p[p].vp != SV.vp[p].target) {
      int d = s->p[p].vp - SV.vp[p].target;
      if (d > 0 && !rang && !bk_match_over(SV.g->match)) /* the final count has its own sound (main.c) */
        sv_sound_play(SV_SND_POINTS, p & 1 ? 0.3f : -0.3f, d >= 6 ? 1.12f : 1), rang = true;
      SV.pill_pending[p] += d;
      bk_counter_set(&SV.vp[p], s->p[p].vp);
    }
}

/* power tokens: what moved between the bowls since the last look flies there, one token at a time */
static void launch(int seat, int from, int to, int n, float *delay) {
  for (; n > 0; n--) {
    int i = 0;
    while (i < SV_TOKENS && SV.tok[i].live) i++;
    if (i == SV_TOKENS) { /* too many at once: the rest land at once */
      if (from >= 0) SV.shown_bowl[seat][from]--;
      if (to >= 0) SV.shown_bowl[seat][to]++;
      continue;
    }
    SV.tok[i] = (sv_token){ seat, from, to, 0, *delay, true };
    *delay += 0.07f;
    SV.stats.tokens_flown++;
  }
}
static void sync_bowls(float dt) {
  const sv_state *s = sv_game_state(SV.g);
  for (int p = 0; p < s->players; p++) {
    const int16_t *nb = s->p[p].bowl;
    int *ob = SV.known_bowl[p];
    if (nb[0] == ob[0] && nb[1] == ob[1] && nb[2] == ob[2]) continue;
    int burn = (ob[0] + ob[1] + ob[2]) - (nb[0] + nb[1] + nb[2]);
    if (burn < 0) burn = 0;
    int f31 = nb[0] > ob[0] ? nb[0] - ob[0] : 0;
    int f12 = ob[0] > nb[0] ? ob[0] - nb[0] : 0;
    int f23 = nb[2] - ob[2] - burn + f31;
    if (f23 < 0) f23 = 0;
    float delay = 0;
    launch(p, 1, 2, burn, &delay); /* burning: one token on to bowl III ... */
    launch(p, 1, -1, burn, &delay); /* ... and one gone */
    launch(p, 2, 0, f31, &delay);
    launch(p, 0, 1, f12, &delay);
    launch(p, 1, 2, f23, &delay);
    for (int b = 0; b < 3; b++) ob[b] = nb[b];
  }
  bool clinked = false; /* one bead sound a frame */
  for (int i = 0; i < SV_TOKENS; i++) {
    sv_token *t = &SV.tok[i];
    if (!t->live) continue;
    if (t->delay > 0) {
      t->delay -= dt;
      if (t->delay <= 0 && t->from >= 0) SV.shown_bowl[t->seat][t->from]--;
      continue;
    }
    t->t += dt / 0.55f;
    if (t->t >= 1) {
      t->live = false;
      if (t->to >= 0) SV.shown_bowl[t->seat][t->to]++;
      if (t->to >= 0 && !clinked) sv_sound_play(SV_SND_TOKEN, t->seat & 1 ? 0.3f : -0.3f, 0.94f + 0.08f * (float)t->to), clinked = true;
    }
  }
  /* no token in flight: the shown bowls are the rules' bowls */
  for (int p = 0; p < s->players; p++) {
    bool flying = false;
    for (int i = 0; i < SV_TOKENS; i++) flying |= SV.tok[i].live && SV.tok[i].seat == p;
    if (!flying)
      for (int b = 0; b < 3; b++) SV.shown_bowl[p][b] = s->p[p].bowl[b];
  }
}

void sv_view_update(float dt) {
  if (!SV.g->match) return;
  sync_land(dt);
  sync_buildings(dt);
  sync_side(dt);
  sync_cursor();
  sync_scores();
  sync_bowls(dt);
  for (int p = 0; p < SV_MAX_PLAYERS; p++) bk_counter_update(&SV.vp[p], dt);
  for (int p = 0; p < SV_MAX_PLAYERS; p++) { /* the next pill once the last has gone */
    SV.pill_age[p] += dt;
    if (SV.pill_age[p] >= SV_PILL_LIFE && SV.pill_pending[p]) SV.pill_value[p] = SV.pill_pending[p], SV.pill_pending[p] = 0, SV.pill_age[p] = 0;
  }
  bk_select_update(SV.g->sel, dt);
}
