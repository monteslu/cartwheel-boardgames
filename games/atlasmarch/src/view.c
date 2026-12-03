/* Atlas March view (view.h): the map, armies, cards, plaques, dice and the marks of a choice. The HUD is in hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "geom.h"
#include "sound.h"
#include "view_internal.h"

am_view_state AV;
static struct { int turn, cursor, laid_for, out_n; bool over; } SNDW;

/* the four armies and the neutral army (grey stone) */
const uint32_t AM_SEAT_RGB[AM_MAX_P + 1] = { 0xc8322a, 0x2f62d8, 0x2a9a48, 0xe8a418, 0x8c867c };
const char *const AM_SEAT_NAMES[AM_MAX_P] = { "Crimson", "Cobalt", "Moss", "Amber" };

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int owner_rgb_index(int o) { return o == AM_NEUTRAL ? AM_MAX_P : o; }

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("atlasmarch: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("atlasmarch: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("atlasmarch: %s is not a texture", path);
  t->anisotropy = 8; /* the table and board lie at a slant: filtered along it, their print stays sharp */
  return t;
}
static void flip_v(t3_geometry *g) {
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  for (int i = 0; i < uv->count; i++) f[i * 2 + 1] = 1.0f - f[i * 2 + 1];
}
static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("atlasmarch: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static void set_mesh(cw_node n, t3_geometry *geo, t3_material *mat) {
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = true;
  m->base.receive_shadow = true;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("atlasmarch: could not set a piece's mesh");
  t3_release(m);
}
static void tint(t3_material *m, int owner) {
  uint32_t c = AM_SEAT_RGB[owner_rgb_index(owner)];
  /* a deeper body than the map's pale lands and seas, so an army stands off the country under it at 3:1 */
  t3_color k = am_lin(c);
  m->color = (t3_color){ k.r * 0.45f, k.g * 0.45f, k.b * 0.45f };
  m->emissive = k;
  m->emissive_intensity = 0.0f;
}

cw_vec2 am_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(AV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

/* ── models ─────────────────────────────────────────────────────────── */
/* a foot soldier: a turned wooden pawn */
static t3_geometry *pawn_geometry(void) {
  am_gb *b = am_gb_new();
  am_gb_cyl(b, v3(0, 0, 0), v3(0, 0.03f, 0), 0.075f, 18, 0xe8e8e8);
  am_gb_cyl(b, v3(0, 0.03f, 0), v3(0, 0.05f, 0), 0.058f, 18, 0xffffff);
  am_gb_cone(b, v3(0, 0.05f, 0), 0.05f, 0.14f, 18, 0xf4f4f4);
  am_gb_cyl(b, v3(0, 0.14f, 0), v3(0, 0.155f, 0), 0.045f, 18, 0xdddddd);
  am_gb_dome(b, v3(0, 0.155f, 0), 0.045f, 0.06f, 16, 0xffffff);
  t3_geometry *g = am_gb_geometry(b);
  am_gb_free(b);
  return g;
}
/* five: a standard on a round base, its flag square to the players */
static t3_geometry *banner_geometry(void) {
  am_gb *b = am_gb_new();
  am_gb_cyl(b, v3(0, 0, 0), v3(0, 0.04f, 0), 0.095f, 20, 0xe0e0e0);
  am_gb_cyl(b, v3(0, 0.04f, 0), v3(0, 0.44f, 0), 0.014f, 8, 0x4a4a4a);
  am_gb_box(b, v3(0.075f, 0.37f, 0), v3(0.07f, 0.055f, 0.008f), 0, 0xffffff);
  am_gb_cone(b, v3(0, 0.44f, 0), 0.025f, 0.05f, 8, 0xd8c070);
  t3_geometry *g = am_gb_geometry(b);
  am_gb_free(b);
  return g;
}
/* twenty-five: a little keep with four corner towers */
static t3_geometry *keep_geometry(void) {
  am_gb *b = am_gb_new();
  am_gb_box(b, v3(0, 0.1f, 0), v3(0.1f, 0.1f, 0.1f), 0, 0xf0f0f0);
  for (int i = 0; i < 4; i++) {
    float x = i & 1 ? 0.1f : -0.1f, z = i & 2 ? 0.1f : -0.1f;
    am_gb_cyl(b, v3(x, 0, z), v3(x, 0.26f, z), 0.04f, 10, 0xffffff);
    am_gb_cone(b, v3(x, 0.26f, z), 0.05f, 0.08f, 10, 0x9a9a9a);
  }
  am_gb_box(b, v3(0, 0.06f, 0.101f), v3(0.035f, 0.06f, 0.003f), 0, 0x303030);
  t3_geometry *g = am_gb_geometry(b);
  am_gb_free(b);
  return g;
}
/* a capital: a gold ring round the army and a tall gold pennant */
static t3_geometry *capital_geometry(void) {
  am_gb *b = am_gb_new();
  am_gb_ring(b, v3(0, 0, 0), 0.3f, 0.36f, 32, 0, 0.012f, 0xf0c850);
  am_gb_cyl(b, v3(-0.33f, 0, -0.1f), v3(-0.33f, 0.62f, -0.1f), 0.016f, 8, 0xc8a040);
  am_gb_box(b, v3(-0.24f, 0.55f, -0.1f), v3(0.09f, 0.06f, 0.008f), 0, 0xf6d870);
  t3_geometry *g = am_gb_geometry(b);
  am_gb_free(b);
  return g;
}
/* an arrow along +X from 0 to 1, flat on the board */
static t3_geometry *arrow_geometry(void) {
  am_gb *b = am_gb_new();
  const float y = 0.0f, w = 0.07f, hw = 0.2f, neck = 0.78f;
  am_gb_quad(b, v3(0.12f, y, -w), v3(neck, y, -w), v3(neck, y, w), v3(0.12f, y, w), 0xffffff);
  am_gb_tri(b, v3(neck, y, -hw), v3(1, y, 0), v3(neck, y, hw), 0xffffff);
  t3_geometry *g = am_gb_geometry(b);
  am_gb_free(b);
  return g;
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  am_paint_face(face, px);
}

void am_view_init(cw_tree *tree, cw_node world, cw_node cam, am_game *g) {
  memset(&AV, 0, sizeof AV);
  AV.tree = tree, AV.world = world, AV.cam = cam, AV.g = g;
  AV.icons = cw_texture_load("textures/icons.png", &(cw_texture_desc){ .mipmaps = true });
  if (!AV.icons.id) CW_FATAL("atlasmarch: textures/icons.png did not load");
  bk_cards_init(tree, paint, NULL);
  am_sound_init();
  /* the table: walnut planks */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = t3_mesh_standard_material_new(0xffffff);
  wood->roughness = 0.7f;
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(90, 56, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 7;
  }
  cw_node table = mesh_node(world, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(wood);
  /* the board: a dark frame with the map on top */
  t3_material *edge = t3_mesh_standard_material_new(0x2a1c12);
  edge->roughness = 0.8f;
  t3_geometry *bg = t3_box_geometry_new(AM_BOARD_W + 0.36f, LY_BOARD_Y - 0.01f, AM_BOARD_D + 0.36f, 1, 1, 1);
  cw_node slab = mesh_node(world, "BoardSlab", bg, edge, true, true);
  cw_node3d_set_position(slab, v3(0, (LY_BOARD_Y - 0.01f) * 0.5f, 0));
  t3_release(bg), t3_release(edge);
  t3_material *chart = t3_mesh_standard_material_new(0xffffff);
  chart->roughness = 0.95f;
  t3_material_set_map(chart, texture("textures/board.png"));
  t3_geometry *pg = t3_plane_geometry_new(AM_BOARD_W, AM_BOARD_D, 1, 1);
  flip_v(pg);
  cw_node face = mesh_node(world, "BoardFace", pg, chart, false, true);
  cw_node3d_set_rotation(face, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(face, v3(0, LY_BOARD_Y, 0));
  t3_release(pg), t3_release(chart);
  /* armies: six places per region, each a node whose mesh is the piece it shows */
  AV.piece_geo[0] = pawn_geometry(), AV.piece_geo[1] = banner_geometry(), AV.piece_geo[2] = keep_geometry();
  for (int t = 0; t < AM_NTERR; t++)
    for (int k = 0; k < AM_PIECES; k++) {
      AV.piece_mat[t][k][0] = am_vc_material(0.62f);
      AV.piece[t][k][0] = mesh_node(world, "Piece", AV.piece_geo[0], AV.piece_mat[t][k][0], true, true);
      AV.pa[t][k] = (piece_anim){ .owner = -1, .kind = 0, .t = 1 };
      show(AV.piece[t][k][0], false);
    }
  t3_geometry *cg = capital_geometry();
  for (int p = 0; p < AM_MAX_P; p++) {
    AV.capital_mat[p] = am_vc_material(0.4f);
    AV.capital[p] = mesh_node(world, "Capital", cg, AV.capital_mat[p], true, true);
    AV.capital_mat[p]->emissive = am_lin(0xf0c850);
    AV.capital_mat[p]->emissive_intensity = 0.15f;
    show(AV.capital[p], false);
  }
  t3_release(cg);
  for (int i = 0; i < AM_FLYERS; i++) {
    AV.flyer_mat[i] = am_vc_material(0.6f);
    AV.flyer[i] = mesh_node(world, "Flyer", AV.piece_geo[0], AV.flyer_mat[i], true, true);
    AV.fly_t[i] = 1;
    show(AV.flyer[i], false);
  }
  /* ghosts: a see-through foot soldier per seat */
  for (int p = 0; p < AM_MAX_P; p++) {
    t3_material *gm = am_vc_material(0.6f);
    tint(gm, p);
    AV.ghost[p] = cw_node_new("Node3D", "Ghost");
    cw_node_add_child(world, AV.ghost[p]);
    mesh_node(AV.ghost[p], "Soldier", AV.piece_geo[0], gm, false, false);
    t3_release(gm);
    if (bk_ghost_set(AV.ghost[p], 0.5f) != 1) CW_FATAL("atlasmarch: the ghost has no mesh");
    cw_node3d_set_scale(AV.ghost[p], v3(2.4f, 2.4f, 2.4f));
    show(AV.ghost[p], false);
  }
  /* the arrow of an attack or a move */
  t3_geometry *ag = arrow_geometry();
  AV.arrow_mat = am_vc_material(0.5f);
  AV.arrow = mesh_node(world, "Arrow", ag, AV.arrow_mat, false, true);
  t3_release(ag);
  show(AV.arrow, false);
  /* hint rings round lit regions */
  {
    am_gb *hb = am_gb_new();
    am_gb_ring(hb, v3(0, 0, 0), 0.2f, 0.25f, 28, 0, 0.004f, 0xffffff);
    t3_geometry *hg = am_gb_geometry(hb);
    am_gb_free(hb);
    for (int t = 0; t < LY_T_CARD0; t++) {
      AV.hint_mat[t] = am_vc_material(0.5f);
      AV.hint[t] = mesh_node(world, "Hint", hg, AV.hint_mat[t], false, true);
      show(AV.hint[t], false);
    }
    t3_release(hg);
  }
  /* the hand and the plaques */
  for (int i = 0; i < LY_HAND; i++) {
    AV.card[i] = bk_card_new(world, "Card", &(bk_card_desc){ .width = LY_CARD_W, .height = LY_CARD_H, .thickness = 0.02f, .corner = 0.06f,
                                                            .front = AM_FACE_CARD0, .back = AM_FACE_BACK, .face_px = 320,
                                                            .edge = { 0.85f, 0.8f, 0.7f, 1 } });
    AV.card_face[i] = -1;
    show(AV.card[i], false);
  }
  for (int i = 0; i < LY_BTNS; i++) {
    AV.plaque[i] = bk_card_new(world, "Plaque", &(bk_card_desc){ .width = LY_BTN_W, .height = LY_BTN_H, .thickness = 0.05f, .corner = 0.08f,
                                                                .front = AM_FACE_BTN0 + i, .back = -1, .face_px = 400,
                                                                .edge = { 0.3f, 0.2f, 0.12f, 1 } });
    AV.plaque_role[i] = -1;
    show(AV.plaque[i], false);
  }
  /* dice: three red for the attack, two ivory for the defence */
  for (int i = 0; i < AM_DICE; i++) {
    bool att = i < 3;
    AV.die[i] = bk_die_node(world, "Die", 0.3f, att ? cw_rgba(0.72f, 0.1f, 0.08f, 1) : cw_rgba(0.93f, 0.9f, 0.82f, 1),
                            att ? cw_rgba(0.98f, 0.95f, 0.88f, 1) : cw_rgba(0.1f, 0.08f, 0.06f, 1));
    show(AV.die[i], false);
  }
  /* the cursor: a ring on the board and a bead above */
  AV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, AV.marker);
  cw_node_set(AV.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(AV.marker, "size", cw_val_vec3(0.5f, 0.012f, 0.5f));
  cw_node_set(AV.marker, "layers", cw_val_int(2));
  AV.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(world, AV.pointer);
  cw_node_set(AV.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(AV.pointer, "size", cw_val_vec3(0.12f, 0.12f, 0.12f));
  cw_node_set(AV.pointer, "layers", cw_val_int(2));
  /* the camera frames the board with room for the panels above and the prompt below */
  cw_node3d_set_position(cam, v3(0, 24.6f, 8.6f));
  cw_node3d_look_at(cam, v3(0, 0, 0.55f), v3(0, 1, 0));
  bk_deltas_init(&AV.deltas);
  AV.deltas.rise = 0.03f;
}

void am_view_start(void) {
  const am_state *s = am_game_state(AV.g);
  for (int t = 0; t < AM_NTERR; t++) {
    AV.shown_troops[t] = 0, AV.shown_owner[t] = -1, AV.take_t[t] = 1;
    for (int k = 0; k < AM_PIECES; k++) AV.pa[t][k] = (piece_anim){ .owner = -1, .kind = 0, .t = 1 }, show(AV.piece[t][k][0], false);
  }
  for (int i = 0; i < AM_FLYERS; i++) AV.fly_t[i] = 1, show(AV.flyer[i], false);
  for (int i = 0; i < AM_DICE; i++) show(AV.die[i], false);
  for (int p = 0; p < AM_MAX_P; p++) {
    bk_counter_init(&AV.regions[p], am_regions_of(s, p));
    bk_counter_init(&AV.troops[p], am_troops_of(s, p));
  }
  AV.event[0] = 0, AV.event_seat = -1, AV.event_age = 99;
  AV.last_decisions = s->decisions;
  AV.dice_serial = s->roll_serial, AV.dice_n = 0, AV.die_t = 99;
  AV.last_serial = s->roll_serial;
  SNDW.turn = bk_match_turn(AV.g->match), SNDW.cursor = -1, SNDW.laid_for = -1, SNDW.over = false, SNDW.out_n = 0;
}

const am_view_stats *am_view_stats_get(void) { return &AV.stats; }

/* ── per frame ─────────────────────────────────────────────────────── */
static float ease_out_back(float t) {
  const float c1 = 1.5f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}
/* where a region's k-th piece stands: a little cluster round the army's point */
static t3_vec3 piece_at(int t, int k) {
  static const float OX[AM_PIECES] = { 0, 0.24f, -0.24f, 0.13f, -0.13f, 0 }, OZ[AM_PIECES] = { 0.04f, 0.1f, 0.1f, -0.16f, -0.16f, 0.27f };
  t3_vec3 p = ly_region(t);
  return v3(p.x + OX[k], p.y, p.z + OZ[k]);
}
/* the pieces for n troops: keeps of 25, banners of 5, foot soldiers of 1, at most AM_PIECES (the number says all) */
static int pieces_for(int n, int8_t *kinds) {
  int c = 0;
  int k25 = n / 25 < 2 ? n / 25 : 2;
  n -= 25 * k25;
  int k5 = n / 5 < 3 ? n / 5 : 3;
  n -= 5 * k5;
  for (int i = 0; i < k25; i++) kinds[c++] = 2;
  for (int i = 0; i < k5 && c < AM_PIECES; i++) kinds[c++] = 1;
  for (int i = 0; i < n && c < AM_PIECES; i++) kinds[c++] = 0;
  if (c == 0) kinds[c++] = 0;
  return c;
}
static void fly(t3_vec3 from, t3_vec3 to, int owner, float delay) {
  for (int i = 0; i < AM_FLYERS; i++)
    if (AV.fly_t[i] >= 1) {
      AV.fly_t[i] = -delay, AV.fly_from[i] = from, AV.fly_to[i] = to;
      tint(AV.flyer_mat[i], owner);
      AV.stats.marches_shown++;
      return;
    }
}

static void sync_pieces(float dt) {
  const am_state *s = am_game_state(AV.g);
  int knocks = 0;
  for (int t = 0; t < AM_NTERR; t++) {
    int o = s->owner[t], n = s->troops[t];
    if (o < 0) {
      for (int k = 0; k < AM_PIECES; k++) show(AV.piece[t][k][0], false), AV.pa[t][k].owner = -1;
      continue;
    }
    if (AV.shown_owner[t] >= 0 && AV.shown_owner[t] != o) AV.take_t[t] = 0;
    AV.shown_owner[t] = o, AV.shown_troops[t] = n;
    int8_t kinds[AM_PIECES];
    int c = pieces_for(n < 1 ? 1 : n, kinds);
    if (n < 1) c = 0;
    for (int k = 0; k < AM_PIECES; k++) {
      piece_anim *a = &AV.pa[t][k];
      cw_node nd = AV.piece[t][k][0];
      bool on = k < c;
      if (!on) {
        if (a->owner >= 0) a->owner = -1;
        show(nd, false);
        continue;
      }
      if (a->owner != o || a->kind != kinds[k]) {
        if (a->kind != kinds[k]) set_mesh(nd, AV.piece_geo[kinds[k]], AV.piece_mat[t][k][0]);
        bool fresh = a->owner < 0 || a->kind != kinds[k];
        a->owner = (int8_t)o, a->kind = kinds[k];
        tint(AV.piece_mat[t][k][0], o);
        if (fresh) a->t = 0;
      }
      show(nd, true);
      float t0 = a->t;
      a->t = clampf(a->t + dt / 0.4f, 0, 1);
      if (t0 < 1 && a->t >= 1) {
        AV.stats.troops_landed++;
        if (!knocks++) am_sound_play(AM_SND_KNOCK, 0.5f, 0.9f + 0.2f * rnd((uint32_t)(t * 7 + k)));
      }
      t3_vec3 p = piece_at(t, k);
      float e = ease_out_back(a->t);
      p.y += 0.9f * (1 - e) * (a->t < 1 ? 1.0f : 0.0f);
      cw_node3d_set_position(nd, p);
      float sq = a->t > 0.8f && a->t < 1 ? 1 - 0.2f * sinf((a->t - 0.8f) / 0.2f * 3.14159f) : 1;
      float pop = AV.take_t[t] < 1 ? 1 + 0.25f * sinf(AV.take_t[t] * 3.14159f) : 1;
      const float S = 2.4f;
      cw_node3d_set_scale(nd, v3(S * pop * (1 + (1 - sq) * 0.5f), S * pop * sq, S * pop * (1 + (1 - sq) * 0.5f)));
      cw_node3d_set_rotation(nd, v3(0, -0.35f + 0.25f * (rnd((uint32_t)(t * 13 + k)) - 0.5f), 0));
    }
    if (AV.take_t[t] < 1) AV.take_t[t] = clampf(AV.take_t[t] + dt / 0.7f, 0, 1);
  }
  /* capitals */
  for (int p = 0; p < AM_MAX_P; p++) {
    bool on = p < s->players && s->capital[p] >= 0;
    show(AV.capital[p], on);
    if (!on) continue;
    t3_vec3 at = ly_region(s->capital[p]);
    cw_node3d_set_position(AV.capital[p], v3(at.x, at.y + 0.002f, at.z));
    AV.capital_mat[p]->color = am_lin(am_mix(0xf0c850, AM_SEAT_RGB[p], 0.3f));
  }
  /* marching troops */
  for (int i = 0; i < AM_FLYERS; i++) {
    if (AV.fly_t[i] >= 1) { show(AV.flyer[i], false); continue; }
    AV.fly_t[i] += dt / 0.55f;
    if (AV.fly_t[i] < 0) { show(AV.flyer[i], false); continue; }
    float t = clampf(AV.fly_t[i], 0, 1), u = t * t * (3 - 2 * t);
    t3_vec3 a = AV.fly_from[i], b = AV.fly_to[i];
    float d = hypotf(b.x - a.x, b.z - a.z);
    cw_node3d_set_position(AV.flyer[i], v3(a.x + (b.x - a.x) * u, a.y + sinf(t * 3.14159f) * (0.3f + 0.25f * d), a.z + (b.z - a.z) * u));
    cw_node3d_set_scale(AV.flyer[i], v3(2.4f, 2.4f, 2.4f));
    show(AV.flyer[i], t < 1);
  }
}

/* the dice tray: in the open South Atlantic */
static t3_vec3 tray(int i) {
  bool att = i < 3;
  return v3(-1.75f + 0.38f * (float)(att ? i : i - 3) + (att ? 0 : 0.19f), LY_BOARD_Y + 0.13f, att ? 4.25f : 4.75f);
}
static void sync_dice(float dt) {
  const am_state *s = am_game_state(AV.g);
  if (s->roll_serial != AV.dice_serial) {
    AV.dice_serial = s->roll_serial;
    AV.dice_cur = s->cur;
    AV.die_t = 0;
    AV.dice_n = 0;
    uint64_t h = bk_match_hash(AV.g->match);
    for (int i = 0; i < AM_DICE; i++) {
      int face = i < 3 ? s->dice_a[i] : s->dice_d[i - 3];
      if (face <= 0) { show(AV.die[i], false); continue; }
      t3_vec3 to = tray(i), from = v3(to.x - 1.1f, to.y + 0.4f, to.z - 0.9f);
      AV.throw_[i] = bk_die_throw_make(from, to, face, h + (uint64_t)i * 977u);
      AV.throw_[i].seconds = 0.8f;
      show(AV.die[i], true);
      AV.dice_n++;
    }
    if (AV.dice_n) AV.stats.dice_thrown++, am_sound_play(AM_SND_DICE, 0.55f, 1);
  }
  AV.die_t += dt;
  for (int i = 0; i < AM_DICE; i++) {
    t3_vec3 p;
    t3_quat q;
    bk_die_pose(&AV.throw_[i], AV.die_t, &p, &q);
    cw_node3d_set_position(AV.die[i], p);
    cw_node3d_set_quaternion(AV.die[i], q);
  }
  /* the dice go off the table a while after the attack ends */
  if (AV.die_t > 6.0f && s->phase != AM_PH_ATTACK)
    for (int i = 0; i < AM_DICE; i++) show(AV.die[i], false);
}

static void arrow_between(int a, int b, int owner, float lift) {
  t3_vec3 p = ly_region(a), q = ly_region(b);
  /* across the map's edge (the strait): the arrow points off the near edge */
  if (fabsf(q.x - p.x) > AM_BOARD_W * 0.5f) q = v3(p.x + (q.x > p.x ? -1.3f : 1.3f), p.y, p.z);
  float dx = q.x - p.x, dz = q.z - p.z, L = hypotf(dx, dz);
  cw_node3d_set_position(AV.arrow, v3(p.x, LY_BOARD_Y + 0.02f + lift, p.z));
  cw_node3d_set_rotation(AV.arrow, v3(0, -atan2f(dz, dx), 0));
  cw_node3d_set_scale(AV.arrow, v3(L, 1, 1.0f + 0.15f * clampf(L, 0, 3)));
  uint32_t c = AM_SEAT_RGB[owner_rgb_index(owner)];
  AV.arrow_mat->color = am_lin(c);
  AV.arrow_mat->emissive = am_lin(c);
  AV.arrow_mat->emissive_intensity = 0.35f;
  show(AV.arrow, true);
}

static void sync_table(float dt) {
  (void)dt;
  const am_state *s = am_game_state(AV.g);
  am_game *g = AV.g;
  int turn = bk_match_turn(g->match);
  bool over = bk_match_over(g->match);
  float now = am_clock();
  bool person = turn >= 0 && !am_game_is_cpu(g, turn);
  /* the hand of the player to move: face up, picked cards lifted */
  for (int i = 0; i < LY_HAND; i++) {
    int c = over ? -1 : g->hand_card[i];
    show(AV.card[i], c >= 0);
    if (c < 0) continue;
    if (c != AV.card_face[i]) bk_card_set_front(AV.card[i], AM_FACE_CARD0 + c), AV.card_face[i] = c;
    bool picked = (g->picked >> c) & 1u;
    float glow = turn >= 0 ? bk_select_glow(g->sel, turn, LY_T_CARD0 + i) : 0;
    AV.card_lift[i] += ((picked ? 1.0f : 0.0f) - AV.card_lift[i]) * clampf(dt * 10, 0, 1);
    t3_vec3 p = ly_card(i, g->hand_n);
    p.y += 0.04f * glow + 0.22f * AV.card_lift[i];
    p.z -= 0.25f * AV.card_lift[i];
    cw_node3d_set_position(AV.card[i], p);
    cw_node3d_set_rotation(AV.card[i], v3(-0.3f, 0, 0));
    float sc = ly_card_scale(g->hand_n) * (1 + 0.06f * glow);
    cw_node3d_set_scale(AV.card[i], v3(sc, sc, sc));
  }
  /* plaques */
  for (int i = 0; i < LY_BTNS; i++) {
    bool on = !over && i < g->btn_n && !bk_hud_hidden(); /* (the launcher art: the table alone) */
    show(AV.plaque[i], on);
    if (!on) continue;
    char buf[40];
    const char *txt = am_button_label(g, g->btn_role[i], buf, sizeof buf);
    if (g->btn_role[i] != AV.plaque_role[i] || strcmp(txt, AV.plaque_text[i]) != 0) {
      AV.plaque_role[i] = g->btn_role[i];
      snprintf(AV.plaque_text[i], sizeof AV.plaque_text[i], "%s", txt);
      bk_card_face_refresh(AM_FACE_BTN0 + i);
    }
    int t = LY_T_BTN0 + i;
    bool live = g->act[t].type != A_NONE;
    float glow = turn >= 0 && live ? bk_select_glow(g->sel, turn, t) : 0;
    t3_vec3 at = ly_button(i, g->btn_n);
    at.y += 0.08f * glow - (live ? 0 : 0.04f);
    cw_node3d_set_position(AV.plaque[i], at);
    float sc = 1 + 0.07f * glow;
    cw_node3d_set_scale(AV.plaque[i], v3(sc, sc, sc));
    cw_node3d_set_rotation(AV.plaque[i], v3(-0.3f, 0, 0));
  }
  /* rings round every lit region while a person chooses: a slow swell, never a flash */
  bool person_turn = person && !over && !g->help_open;
  float sw = 1.0f + 0.07f * (0.5f + 0.5f * sinf(now * 2.4f));
  for (int t = 0; t < LY_T_CARD0; t++) {
    bool lit = person_turn && g->act[t].type != A_NONE;
    show(AV.hint[t], lit);
    if (!lit) continue;
    t3_vec3 p = ly_region(t);
    cw_node3d_set_position(AV.hint[t], v3(p.x, LY_BOARD_Y + 0.003f, p.z));
    cw_node3d_set_scale(AV.hint[t], v3(1.3f * sw, 1, 1.3f * sw));
    AV.hint_mat[t]->color = am_lin(AM_SEAT_RGB[turn]);
    AV.hint_mat[t]->emissive = am_lin(AM_SEAT_RGB[turn]);
    AV.hint_mat[t]->emissive_intensity = 0.4f;
  }
  /* the arrow: the attack or move being chosen, or under way */
  show(AV.arrow, false);
  int tg = turn >= 0 && !over ? bk_select_target(g->sel, turn) : -1;
  if (!over && turn >= 0) {
    if ((g->stage == ST_AIM) && g->from >= 0 && tg >= 0 && tg < AM_NTERR && g->act[tg].type == A_TO) arrow_between(g->from, tg, turn, 0);
    else if ((g->stage == ST_ROLL || g->stage == ST_COUNT) && g->from >= 0 && g->to >= 0) arrow_between(g->from, g->to, turn, 0);
    else if (s->phase == AM_PH_BATTLE && s->bat_from >= 0) arrow_between(s->bat_from, s->bat_to, turn, 0);
  }
  /* the cursor and the ghost of troops to come */
  bool on = tg >= 0 && g->act[tg].type != A_NONE && !(g->help_open && person);
  bool board_target = on && tg < LY_T_CARD0;
  show(AV.marker, board_target);
  show(AV.pointer, on && tg < LY_T_BTN0);
  for (int p = 0; p < AM_MAX_P; p++) show(AV.ghost[p], false);
  if (on) {
    t3_vec3 at = g->tpos[tg];
    cw_color tc = cw_hex((AM_SEAT_RGB[turn] << 8) | 0xff);
    float bob = 0.05f * sinf(now * 2.2f);
    cw_node3d_set_position(AV.marker, v3(at.x, LY_BOARD_Y + 0.006f, at.z));
    cw_node_set(AV.marker, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
    cw_node_set(AV.marker, "emissive", cw_val_color(tc.r * 0.5f, tc.g * 0.5f, tc.b * 0.5f, 1));
    cw_node3d_set_position(AV.pointer, v3(at.x, at.y + (tg < LY_T_CARD0 ? 0.75f : 0.5f) + bob, at.z));
    cw_node_set(AV.pointer, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
    cw_node_set(AV.pointer, "emissive", cw_val_color(tc.r * 0.7f, tc.g * 0.7f, tc.b * 0.7f, 1));
  }
  /* a ghost soldier over the region that would get the troops (setup, placing, a move's count) */
  int gt = -1;
  if (on && tg < AM_NTERR && (s->phase == AM_PH_SETUP || s->phase == AM_PH_PLACE) && g->act[tg].type != A_NONE) gt = tg;
  if (g->stage == ST_COUNT && g->to >= 0) gt = g->to;
  if (g->stage == ST_COUNT && s->phase == AM_PH_PLACE) gt = g->from;
  if (gt >= 0 && turn >= 0 && !over) {
    t3_vec3 p = ly_region(gt);
    cw_node3d_set_position(AV.ghost[turn], v3(p.x + 0.26f, p.y + 0.05f + 0.03f * sinf(now * 2.0f), p.z - 0.2f));
    show(AV.ghost[turn], true);
    AV.stats.ghost_shown++;
  }
}

static void sync_events(float dt) {
  const am_state *s = am_game_state(AV.g);
  for (int p = 0; p < s->players; p++) {
    int r = am_regions_of(s, p), tr = am_troops_of(s, p);
    if (r != AV.regions[p].target) bk_counter_set(&AV.regions[p], r);
    if (tr != AV.troops[p].target) bk_counter_set(&AV.troops[p], tr);
    bk_counter_update(&AV.regions[p], dt);
    bk_counter_update(&AV.troops[p], dt);
  }
  if (s->decisions != AV.last_decisions || s->roll_serial != AV.last_serial) {
    bool rolled = s->roll_serial != AV.last_serial;
    AV.last_decisions = s->decisions, AV.last_serial = s->roll_serial;
    am_event_words(s, AV.event, sizeof AV.event);
    AV.event_seat = s->last_seat;
    AV.event_age = 0;
    switch (s->last_kind) {
    case AM_MV_TRADE: am_sound_play(AM_SND_CARD, 0.5f, 1); break;
    case AM_MV_OCCUPY:
    case AM_MV_FORTIFY:
      am_sound_play(AM_SND_MARCH, 0.45f, 1);
      for (int i = 0; i < 3 && i < s->last_n; i++) fly(ly_region(s->last_a), ly_region(s->last_b), s->last_seat, 0.12f * (float)i);
      break;
    case AM_EV_CARD: am_sound_play(AM_SND_CARD, 0.45f, 1.1f); break;
    case AM_MV_STOP:
    case AM_MV_END:
    case AM_MV_KEEP:
    case AM_MV_MODE:
    case AM_MV_CAPITAL: if (!rolled) am_sound_play(AM_SND_CONFIRM, 0.45f, 1); break;
    default: break;
    }
  }
  /* a region taken: the drum */
  for (int t = 0; t < AM_NTERR; t++)
    if (AV.take_t[t] == 0) { am_sound_play(AM_SND_TAKE, 0.5f, 1), AV.stats.takes_shown++; break; }
  int outs = 0;
  for (int p = 0; p < s->players; p++) outs += s->out[p];
  if (outs > SNDW.out_n) am_sound_play(AM_SND_OUT, 0.5f, 1);
  SNDW.out_n = outs;
  AV.event_age += dt;
}

static void sync_sound(void) {
  int turn = bk_match_turn(AV.g->match);
  bool over = bk_match_over(AV.g->match);
  if (over && !SNDW.over) am_sound_play(AM_SND_END, 0.55f, 1);
  else if (!over && turn >= 0 && turn != SNDW.turn) am_sound_play(AM_SND_TURN, am_game_is_cpu(AV.g, turn) ? 0.28f : 0.42f, 1);
  int cur = turn >= 0 && !over && !am_game_is_cpu(AV.g, turn) && !AV.g->help_open ? bk_select_target(AV.g->sel, turn) : -1;
  if (cur >= 0 && SNDW.cursor >= 0 && cur != SNDW.cursor && SNDW.laid_for == AV.g->targets_for) am_sound_play(AM_SND_PICK, 0.35f, 1);
  SNDW.turn = turn, SNDW.over = over, SNDW.cursor = cur, SNDW.laid_for = AV.g->targets_for;
}

void am_view_update(float dt) {
  if (!AV.g->match) return;
  sync_sound();
  sync_pieces(dt);
  sync_dice(dt);
  sync_table(dt);
  sync_events(dt);
  bk_deltas_update(&AV.deltas, dt);
  bk_select_update(AV.g->sel, dt);
}
