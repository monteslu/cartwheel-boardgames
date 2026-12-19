/* Kitamae view (view.h): the map, towns' goods tokens, travellers, houses, province seals, cards and plaques. The HUD
 * is in hud.c. */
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

ki_view_state KV;
/* what the sounds follow: the seat to move, the end, the cursor (and the targets it was laid out for) */
static struct { int turn, cursor, laid_for; bool over; } SNDW;

const uint32_t KI_SEAT_RGB[KI_MAX_P] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
/* the seats' colours for words on the dark panels and band: lighter, at least 4.5:1 against them (WCAG AA) */
const uint32_t KI_SEAT_TEXT_RGB[KI_MAX_P] = { 0xff8a70, 0x9ab8ff, 0x72d890, 0xf5c450 };
const char *const KI_SEAT_NAMES[KI_MAX_P] = { "Vermilion", "Indigo", "Pine", "Gold" };
const uint32_t KI_GOOD_RGB[KI_GOODS] = { 0x9a6a3a, 0xe0c068, 0x7f8c98, 0xc8d8e0, 0xc0507a };
const uint32_t KI_PATRON_RGB[KI_PATRONS] = { 0xd9a520, 0xb8402e, 0x4f8a3c, 0x2f6fa8, 0x8a5a2b, 0x7a4a9a };

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("kitamae: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("kitamae: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("kitamae: %s is not a texture", path);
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
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("kitamae: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static cw_node piece_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mat_out) {
  t3_material *m = ki_vc_material(0.7f);
  cw_node n = mesh_node(parent, name, g, m, true, true);
  *mat_out = m;
  return n;
}
static void tint(t3_material *m, int owner) {
  m->color = ki_lin(KI_SEAT_RGB[owner]);
  m->emissive = ki_lin(KI_SEAT_RGB[owner]);
  m->emissive_intensity = 0.12f;
}

cw_vec2 ki_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(KV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

/* ── models (white where the seat's colour goes: the material tints them) ── */
/* a porter: a round base, a cloak, a head and a wide hat, all in the seat's colour (the hat's band darker) so the
 * piece reads from straight above */
static t3_geometry *porter_geometry(void) {
  ki_gb *b = ki_gb_new();
  ki_gb_prism(b, v3(0, 0, 0), 0.11f, 16, 0, 0.0f, 0.025f, 0xffffff, 0x9a9a9a);
  ki_gb_prism(b, v3(0, 0.025f, 0), 0.075f, 10, 0, 0.0f, 0.2f, 0xe0e0e0, 0xc8c8c8);
  ki_gb_dome(b, v3(0, 0.21f, 0), 0.045f, 0.045f, 10, 0xf0e0d0);
  ki_gb_cone(b, v3(0, 0.235f, 0), 0.14f, 0.1f, 16, 0xffffff);
  ki_gb_prism(b, v3(0, 0.235f, 0), 0.141f, 16, 0, 0.0f, 0.012f, 0x5a5a5a, 0x5a5a5a);
  t3_geometry *g = ki_gb_geometry(b);
  ki_gb_free(b);
  return g;
}
/* a boat: a hull in the seat's colour, a dark gunwale and a pale square sail */
static t3_geometry *boat_geometry(void) {
  ki_gb *b = ki_gb_new();
  ki_gb_box(b, v3(0, 0.04f, 0), v3(0.17f, 0.04f, 0.075f), 0, 0xffffff);
  ki_gb_prism(b, v3(0.17f, 0, 0), 0.075f, 3, 0, 0.0f, 0.08f, 0xffffff, 0xd0d0d0);
  ki_gb_box(b, v3(0, 0.082f, 0), v3(0.17f, 0.006f, 0.08f), 0, 0x4a4a4a);
  ki_gb_box(b, v3(-0.01f, 0.2f, 0), v3(0.012f, 0.13f, 0.012f), 0, 0x3a3a3a);
  ki_gb_box(b, v3(-0.01f, 0.21f, 0), v3(0.11f, 0.1f, 0.01f), 0, 0xf4f4f4);
  ki_gb_box(b, v3(-0.01f, 0.31f, 0), v3(0.12f, 0.008f, 0.014f), 0, 0x3a3a3a);
  t3_geometry *g = ki_gb_geometry(b);
  ki_gb_free(b);
  return g;
}
/* a house: white walls in the seat's colour, a dark tiled gable roof */
static t3_geometry *house_geometry(void) {
  ki_gb *b = ki_gb_new();
  ki_gb_box(b, v3(0, 0.055f, 0), v3(0.085f, 0.055f, 0.07f), 0, 0xffffff);
  ki_gb_gable(b, v3(0, 0, 0), 0.105f, 0.095f, 0.11f, 0.19f, 0, 0x3a3434);
  t3_geometry *g = ki_gb_geometry(b);
  ki_gb_free(b);
  return g;
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  ki_paint_face(face, px);
}

static cw_node disc(cw_node parent, const char *name, float r, int front, int back) {
  return bk_card_new(parent, name, &(bk_card_desc){ .width = 2 * r, .height = 2 * r, .thickness = 0.05f, .corner = r * 0.999f,
                                                    .front = front, .back = back, .face_px = 128, .edge = { 0.55f, 0.42f, 0.3f, 1 } });
}

void ki_view_init(cw_tree *tree, cw_node world, cw_node cam, ki_game *g) {
  memset(&KV, 0, sizeof KV);
  KV.tree = tree, KV.world = world, KV.cam = cam, KV.g = g;
  KV.icons = cw_texture_load("textures/icons.png", &(cw_texture_desc){ .mipmaps = true });
  if (!KV.icons.id) CW_FATAL("kitamae: textures/icons.png did not load");
  bk_cards_init(tree, paint, NULL);
  ki_sound_init();
  /* the table: cedar planks */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = t3_mesh_standard_material_new(0xffffff);
  wood->roughness = 0.75f;
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(80, 50, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 7;
  }
  cw_node table = mesh_node(world, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(wood);
  /* the board: a dark lacquer slab with the map on top */
  t3_material *edge = t3_mesh_standard_material_new(0x1a1210);
  edge->roughness = 0.6f;
  t3_geometry *bg = bk_bevel_box(LY_BOARD_W + 0.3f, LY_BOARD_Y - 0.01f, LY_BOARD_D + 0.3f);
  mesh_node(world, "BoardSlab", bg, edge, true, true);
  cw_node3d_set_position(cw_node_get(world, "BoardSlab"), v3(0, (LY_BOARD_Y - 0.01f) * 0.5f, 0));
  t3_release(bg), t3_release(edge);
  t3_material *mapm = t3_mesh_standard_material_new(0xffffff);
  mapm->roughness = 0.95f;
  t3_material_set_map(mapm, texture("textures/board.png"));
  t3_geometry *pg = t3_plane_geometry_new(LY_BOARD_W, LY_BOARD_D, 1, 1);
  flip_v(pg);
  cw_node face = mesh_node(world, "BoardFace", pg, mapm, false, true);
  cw_node3d_set_rotation(face, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(face, v3(0, LY_BOARD_Y, 0));
  t3_release(pg), t3_release(mapm);
  /* the capital: a castle keep of three roofs in the middle of Osaka */
  {
    ki_gb *b = ki_gb_new();
    t3_vec3 c = ly_town(KI_CAPITAL);
    float y = LY_BOARD_Y;
    ki_gb_box(b, v3(c.x, y + 0.05f, c.z), v3(0.2f, 0.05f, 0.17f), 0, 0x8a8478);
    float w[3] = { 0.16f, 0.12f, 0.085f }, hgt = y + 0.1f;
    for (int i = 0; i < 3; i++) {
      ki_gb_box(b, v3(c.x, hgt + 0.045f, c.z), v3(w[i], 0.045f, w[i] * 0.85f), 0, 0xf2ece0);
      ki_gb_gable(b, v3(c.x, 0, c.z), w[i] + 0.035f, w[i] * 0.85f + 0.035f, hgt + 0.09f, hgt + 0.15f, 0, 0x2c3438);
      hgt += 0.12f;
    }
    t3_material *vc = ki_vc_material(0.8f);
    t3_geometry *gg = ki_gb_geometry(b);
    ki_gb_free(b);
    mesh_node(world, "Keep", gg, vc, true, true);
    t3_release(gg), t3_release(vc);
  }
  /* the pieces */
  KV.porter_geo = porter_geometry(), KV.boat_geo = boat_geometry(), KV.house_geo = house_geometry();
  for (int p = 0; p < KI_MAX_P; p++)
    for (int i = 0; i < KI_TRAVELLERS; i++) {
      KV.trav[p][i] = piece_node(world, "Traveller", i >= 3 ? KV.boat_geo : KV.porter_geo, &KV.trav_mat[p][i]);
      tint(KV.trav_mat[p][i], p);
      show(KV.trav[p][i], false);
    }
  for (int t = 0; t < KI_NTOWN; t++)
    for (int p = 0; p < KI_MAX_P; p++) {
      KV.house[t][p] = piece_node(world, "House", KV.house_geo, &KV.house_mat[t][p]);
      tint(KV.house_mat[t][p], p);
      show(KV.house[t][p], false);
    }
  /* goods tokens on the towns, seals on the provinces */
  for (int t = 0; t < KI_NTOWN; t++) {
    KV.token[t] = disc(world, "Goods", 0.15f, KI_FACE_GOOD0, -1);
    show(KV.token[t], false);
  }
  for (int p = 0; p < KI_NPROV; p++) {
    for (int k = 0; k < 2; k++) {
      KV.seal[p][k] = disc(world, "Seal", 0.27f, KI_FACE_SEAL_UP0, KI_FACE_SEAL_DOWN0 + 1 + k);
      show(KV.seal[p][k], false);
    }
  }
  /* cards: one node per card */
  for (int c = 0; c < KI_NCARD; c++) {
    KV.card[c] = bk_card_new(world, "Card", &(bk_card_desc){ .width = KI_CARD_W, .height = KI_CARD_H, .thickness = 0.03f, .corner = 0.08f,
                                                             .front = KI_FACE_CARD0 + c, .back = KI_FACE_CARD_BACK, .face_px = 320,
                                                             .edge = { 0.92f, 0.88f, 0.8f, 1 } });
    show(KV.card[c], false);
  }
  /* ghosts: a see-through porter, boat and house per seat */
  for (int p = 0; p < KI_MAX_P; p++) {
    t3_material *gm;
    cw_node *ghosts[3] = { &KV.ghost_porter[p], &KV.ghost_boat[p], &KV.ghost_house[p] };
    t3_geometry *geos[3] = { KV.porter_geo, KV.boat_geo, KV.house_geo };
    for (int k = 0; k < 3; k++) {
      *ghosts[k] = cw_node_new("Node3D", "Ghost");
      cw_node_add_child(world, *ghosts[k]);
      piece_node(*ghosts[k], "Piece", geos[k], &gm);
      tint(gm, p);
      if (bk_ghost_set(*ghosts[k], 0.5f) != 1) CW_FATAL("kitamae: a ghost has no mesh");
      show(*ghosts[k], false);
    }
  }
  /* hint rings round the lit targets on the map */
  {
    ki_gb *hb = ki_gb_new();
    ki_gb_ring(hb, v3(0, 0, 0), 0.2f, 0.25f, 28, 0, 0.004f, 0xffffff);
    t3_geometry *hg = ki_gb_geometry(hb);
    ki_gb_free(hb);
    for (int t = LY_T_LINK0; t < LY_T_TRADE0; t++) {
      KV.hint[t] = piece_node(world, "Hint", hg, &KV.hint_mat[t]);
      show(KV.hint[t], false);
    }
    t3_release(hg);
  }
  /* the plaques */
  for (int i = 0; i < LY_BTNS; i++) {
    KV.plaque[i] = bk_card_new(world, "Plaque", &(bk_card_desc){ .width = 2.6f, .height = 1.05f, .thickness = 0.05f, .corner = 0.1f,
                                                                .front = KI_FACE_BTN0 + i, .back = -1, .face_px = 300,
                                                                .edge = { 0.25f, 0.16f, 0.1f, 1 } });
    show(KV.plaque[i], false);
  }
  for (int i = 0; i < 2 * KI_GOODS; i++) {
    KV.trade[i] = bk_card_new(world, "Trade", &(bk_card_desc){ .width = LY_TRADE_W, .height = LY_TRADE_H, .thickness = 0.04f, .corner = 0.08f,
                                                              .front = KI_FACE_TRADE0 + i, .back = -1, .face_px = 240,
                                                              .edge = { 0.25f, 0.16f, 0.1f, 1 } });
    show(KV.trade[i], false);
  }
  /* the chief's seal: a stamp standing by its holder's discard pile */
  {
    ki_gb *b = ki_gb_new();
    ki_gb_box(b, v3(0, 0.03f, 0), v3(0.16f, 0.03f, 0.16f), 0, 0x7a1a14);
    ki_gb_cyl(b, v3(0, 0.06f, 0), v3(0, 0.32f, 0), 0.07f, 14, 0x5a3a24);
    ki_gb_dome(b, v3(0, 0.32f, 0), 0.075f, 0.06f, 14, 0x5a3a24);
    t3_geometry *sg = ki_gb_geometry(b);
    ki_gb_free(b);
    t3_material *vc = ki_vc_material(0.6f);
    KV.chief = mesh_node(world, "Chief", sg, vc, true, true);
    t3_release(sg), t3_release(vc);
  }
  /* the cursor: a ring on the board and a bead above */
  KV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, KV.marker);
  cw_node_set(KV.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(KV.marker, "size", cw_val_vec3(0.42f, 0.012f, 0.42f));
  cw_node_set(KV.marker, "layers", cw_val_int(2));
  KV.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(world, KV.pointer);
  cw_node_set(KV.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(KV.pointer, "size", cw_val_vec3(0.13f, 0.13f, 0.13f));
  cw_node_set(KV.pointer, "layers", cw_val_int(2));
  /* the camera: high over the table, a little from the south, the board between the side columns and above the band */
  cw_node3d_set_position(cam, v3(0, 27.0f, 6.0f));
  cw_node3d_look_at(cam, v3(0, 0, 1.15f), v3(0, 1, 0));
  KV.accents.count = 0;
  bk_deltas_init(&KV.deltas);
  KV.deltas.rise = 0.03f;
}

void ki_view_start(void) {
  const ki_state *s = ki_game_state(KV.g);
  for (int p = 0; p < KI_MAX_P; p++)
    for (int i = 0; i < KI_TRAVELLERS; i++) KV.tanim[p][i] = (piece_anim){ .owner = -1, .t = 1 }, KV.tloc[p][i] = -2, show(KV.trav[p][i], false);
  for (int t = 0; t < KI_NTOWN; t++) {
    KV.token_good[t] = -1, KV.token_t[t] = 1, show(KV.token[t], false);
    for (int p = 0; p < KI_MAX_P; p++) KV.hanim[t][p] = (piece_anim){ .owner = -1, .t = 1 }, show(KV.house[t][p], false);
  }
  for (int p = 0; p < KI_NPROV; p++) KV.seal_up[p] = -1, KV.seal_t[p] = 1, show(KV.seal[p][0], false), show(KV.seal[p][1], false);
  for (int c = 0; c < KI_NCARD; c++) KV.card_shown[c] = 0, KV.card_where[c] = -9, KV.card_settle[c] = 1, show(KV.card[c], false);
  for (int p = 0; p < KI_MAX_P; p++) {
    bk_counter_init(&KV.points[p], p < s->players ? ki_final_score(s, p) : 0);
    bk_counter_init(&KV.money[p], p < s->players ? s->p[p].money : 0);
  }
  KV.chief_at = v3(0, -5, 0);
  KV.event[0] = 0, KV.event_seat = -1, KV.event_age = 99;
  KV.log_head = KV.log_n = 0;
  KV.last_decisions = s->decisions;
  SNDW.turn = bk_match_turn(KV.g->match), SNDW.cursor = -1, SNDW.laid_for = -1, SNDW.over = false;
}

const ki_view_stats *ki_view_stats_get(void) { return &KV.stats; }

/* ── per frame ─────────────────────────────────────────────────────── */
static float ease_out_back(float t) {
  const float c1 = 1.5f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}
static float smooth(float t) { return t * t * (3 - 2 * t); }
static t3_quat quat_y(float a) { return (t3_quat){ 0, sinf(a * 0.5f), 0, cosf(a * 0.5f) }; }
static t3_quat quat_x(float a) { return (t3_quat){ sinf(a * 0.5f), 0, 0, cosf(a * 0.5f) }; }

static void sync_board(float dt) {
  const ki_state *s = ki_game_state(KV.g);
  /* goods tokens drop onto their towns as setup deals them */
  for (int t = 1; t < KI_NTOWN; t++) {
    if (s->good[t] != KV.token_good[t]) {
      KV.token_good[t] = s->good[t];
      if (s->good[t] >= 0) bk_card_set_front(KV.token[t], KI_FACE_GOOD0 + s->good[t]), KV.token_t[t] = -0.04f * (float)t;
      show(KV.token[t], s->good[t] >= 0);
    }
    if (s->good[t] < 0) continue;
    float t0 = KV.token_t[t];
    KV.token_t[t] = fminf(1, KV.token_t[t] + dt / 0.45f);
    float u = clampf(KV.token_t[t], 0, 1);
    if (t0 < 1 && KV.token_t[t] >= 1) ki_sound_play(KI_SND_KNOCK, 0.25f, 1.3f);
    t3_vec3 at = ly_town(t);
    at.y += 0.03f + 1.2f * (1 - ease_out_back(u));
    cw_node3d_set_position(KV.token[t], at);
  }
  /* seals: flip when they turn (the node whose back shows this province's coins) */
  for (int p = 0; p < KI_NPROV; p++) {
    bool live = s->phase != KI_PH_SETUP;
    int k = s->prov_bonus[p] >= KI_IRON ? 1 : 0;
    cw_node n = KV.seal[p][k];
    show(KV.seal[p][1 - k], false);
    show(n, live);
    if (!live) continue;
    int up = s->prov_up[p];
    if (KV.seal_up[p] < 0) KV.seal_up[p] = (int8_t)up, KV.seal_t[p] = 1;
    else if (up != KV.seal_up[p]) {
      KV.seal_up[p] = (int8_t)up, KV.seal_t[p] = 0;
      KV.stats.seals_turned++;
      ki_sound_play(KI_SND_SEAL, 0.4f, 1);
    }
    KV.seal_t[p] = fminf(1, KV.seal_t[p] + dt / 0.6f);
    bk_card_set_front(n, KI_FACE_SEAL_UP0 + s->prov_bonus[p]);
    bk_pose rest = { ly_prov(p), (t3_quat){ 0, 0, 0, 1 } };
    rest.pos.y += 0.03f;
    bk_pose ps = bk_card_flip_pose(rest, KV.seal_t[p], 0.5f, up != 0);
    cw_node3d_set_position(n, ps.pos);
    cw_node3d_set_quaternion(n, ps.rot);
  }
}

static void sync_pieces(float dt) {
  const ki_state *s = ki_game_state(KV.g);
  int knocks = 0;
  for (int p = 0; p < KI_MAX_P; p++)
    for (int i = 0; i < KI_TRAVELLERS; i++) {
      piece_anim *a = &KV.tanim[p][i];
      int loc = p < s->players ? s->p[p].loc[i] : KI_LOC_STORE;
      bool held = s->phase == KI_PH_DROP && p == s->cur && i == s->lifted;
      if (loc != KV.tloc[p][i]) {
        t3_vec3 to = ki_traveller_pos(s, p, i);
        a->from = KV.tloc[p][i] == -2 || KV.tloc[p][i] == KI_LOC_STORE ? v3(to.x, to.y + 1.6f, to.z + 0.4f) : a->to;
        a->to = to, a->t = 0;
        if (KV.tloc[p][i] == KI_LOC_STORE && loc != KI_LOC_STORE) ki_sound_play(KI_SND_HIRE, 0.5f, 1);
        KV.tloc[p][i] = (int8_t)loc;
      }
      bool on = loc != KI_LOC_STORE;
      show(KV.trav[p][i], on);
      if (!on) continue;
      float t0 = a->t;
      float dist = hypotf(a->to.x - a->from.x, a->to.z - a->from.z);
      a->t = clampf(a->t + dt / (0.35f + 0.08f * fminf(dist, 6)), 0, 1);
      if (t0 < 1 && a->t >= 1) {
        KV.stats.travellers_landed++;
        if (dist > 0.5f) bk_mark_add(&KV.accents, i >= 3 ? BK_SAIL : BK_STONE, a->to);
        if (!knocks++) ki_sound_play(KI_SND_KNOCK, 0.5f, 0.92f + 0.16f * rnd((uint32_t)(p * 7 + i)));
      }
      float u = smooth(a->t);
      t3_vec3 pos = v3(a->from.x + (a->to.x - a->from.x) * u, 0, a->from.z + (a->to.z - a->from.z) * u);
      float hop = 0.35f * sinf(a->t * 3.14159f) * clampf(dist, 0.3f, 1.5f);
      pos.y = a->to.y + (a->from.y - a->to.y) * (1 - u) + hop;
      if (held) pos.y += 0.35f + 0.04f * sinf((float)cw_time() * 3.0f);
      cw_node3d_set_position(KV.trav[p][i], pos);
      /* a boat lies along its lane; a porter faces the way it walks */
      float yaw = 0;
      if (i >= 3 && loc >= 0 && loc < KI_NLINK) {
        const ki_link_def *L = &KI_LINKS[loc];
        yaw = -atan2f(KI_TOWNS[L->b].z - KI_TOWNS[L->a].z, KI_TOWNS[L->b].x - KI_TOWNS[L->a].x);
      }
      cw_node3d_set_rotation(KV.trav[p][i], v3(0, yaw, 0));
      float sq = !held && a->t > 0.85f && a->t < 1 ? 1 - 0.15f * sinf((a->t - 0.85f) / 0.15f * 3.14159f) : 1;
      const float S = 1.45f; /* (the models are drawn small; this is their size on the map) */
      cw_node3d_set_scale(KV.trav[p][i], v3(S * (1 + (1 - sq) * 0.5f), S * sq, S * (1 + (1 - sq) * 0.5f)));
    }
  /* houses */
  for (int t = 1; t < KI_NTOWN; t++)
    for (int p = 0; p < KI_MAX_P; p++) {
      piece_anim *a = &KV.hanim[t][p];
      int own = p < s->players && ki_has_house(s, t, p) ? p : -1;
      if (own != a->owner) {
        a->owner = (int8_t)own;
        a->to = ly_house(t, p);
        a->from = v3(a->to.x, a->to.y + 1.8f, a->to.z + 0.5f);
        a->t = 0;
        show(KV.house[t][p], own >= 0);
      }
      if (own < 0) continue;
      float t0 = a->t;
      a->t = clampf(a->t + dt / 0.55f, 0, 1);
      if (t0 < 1 && a->t >= 1) KV.stats.houses_landed++, ki_sound_play(KI_SND_HOUSE, 0.55f, 1);
      float e = ease_out_back(a->t), u = smooth(a->t);
      t3_vec3 pos = v3(a->from.x + (a->to.x - a->from.x) * u, a->to.y + (a->from.y - a->to.y) * (1 - e), a->from.z + (a->to.z - a->from.z) * u);
      cw_node3d_set_position(KV.house[t][p], pos);
      cw_node3d_set_rotation(KV.house[t][p], v3(0, 0.785f + 1.5708f * (float)p, 0));
      cw_node3d_set_scale(KV.house[t][p], v3(1.3f, 1.3f, 1.3f));
    }
  /* the chief's seal by its holder's pile */
  if (s->phase != KI_PH_SETUP) {
    t3_vec3 to = ly_pile(s->chief);
    to.x += KI_CARD_W * 0.5f + 0.22f, to.z -= KI_CARD_H * 0.25f;
    if (KV.chief_at.y < -1) KV.chief_at = to;
    float k = 1 - expf(-dt * 4);
    KV.chief_at.x += (to.x - KV.chief_at.x) * k, KV.chief_at.z += (to.z - KV.chief_at.z) * k;
    KV.chief_at.y = LY_BOARD_Y + 0.25f * clampf(hypotf(to.x - KV.chief_at.x, to.z - KV.chief_at.z), 0, 1);
    cw_node3d_set_position(KV.chief, KV.chief_at);
  }
  show(KV.chief, s->phase != KI_PH_SETUP);
}

/* where each card rests now: the market, the hand shown, a pile (stacked by order) or off the table */
static bool card_rest(const ki_state *s, int c, bk_pose *out, bool *face_up) {
  int w = s->where[c];
  *face_up = true;
  out->rot = (t3_quat){ 0, 0, 0, 1 };
  if (w >= KI_W_MARKET && w < KI_W_MARKET + KI_MARKET) { out->pos = ly_market(w - KI_W_MARKET); return true; }
  if (w >= KI_W_DISCARD && w < KI_W_DISCARD + KI_MAX_P) {
    int q = w - KI_W_DISCARD, below = 0;
    for (int o = 0; o < KI_NCARD; o++) below += s->where[o] == w && s->order[o] < s->order[c];
    out->pos = ly_pile(q);
    out->pos.y += 0.032f * (float)below;
    out->rot = quat_y(0.05f * (rnd((uint32_t)c * 31u) - 0.5f));
    return true;
  }
  if (w >= KI_W_HAND && w < KI_W_HAND + KI_MAX_P && w - KI_W_HAND == KV.g->hand_seat) {
    for (int i = 0; i < KV.g->hand_n; i++)
      if (KV.g->hand_card[i] == c) { out->pos = ly_hand(i, KV.g->hand_n); return true; }
  }
  return false;
}
static void sync_cards(float dt) {
  const ki_state *s = ki_game_state(KV.g);
  bool trading = s->phase == KI_PH_TRADE && !bk_match_over(KV.g->match);
  int turn = bk_match_turn(KV.g->match);
  for (int c = 0; c < KI_NCARD; c++) {
    bk_pose rest;
    bool up;
    bool on = card_rest(s, c, &rest, &up);
    bool in_hand = s->where[c] >= KI_W_HAND && s->where[c] < KI_W_HAND + KI_MAX_P;
    if (in_hand && trading) on = false; /* the trade plaques take the hand's place */
    int was = KV.card_where[c];
    if (on && !KV.card_shown[c]) {
      /* coming into view: a market card from the right end of the row, a hand card rising into place */
      bk_pose from = rest;
      if (s->where[c] >= KI_W_MARKET && s->where[c] < KI_W_MARKET + KI_MARKET && was == KI_W_DECK) from.pos = v3(KI_AREA_MARKET[2] + 0.8f, LY_BOARD_Y + 1.2f, KI_MARKET_Z);
      else from.pos.y += 0.9f, from.pos.z += 0.6f;
      KV.card_pose[c] = from;
      KV.card_settle[c] = 0;
      show(KV.card[c], true);
    } else if (!on && KV.card_shown[c]) show(KV.card[c], false);
    if (on && was != s->where[c] && KV.card_shown[c]) {
      KV.card_settle[c] = 0;
      ki_sound_play(KI_SND_CARD, 0.45f, 1);
    }
    KV.card_shown[c] = (int8_t)on;
    KV.card_where[c] = (int8_t)s->where[c];
    if (!on) continue;
    /* the card under the cursor of a person rises a little */
    int tg = turn >= 0 ? bk_select_target(KV.g->sel, turn) : -1;
    bool focus = tg >= 0 && KV.g->tmove[tg] != BK_MOVE_NONE &&
                 ((tg >= LY_T_HAND0 && tg < LY_T_MARKET0 && KV.g->hand_card[tg - LY_T_HAND0] == c) ||
                  (tg >= LY_T_MARKET0 && tg < LY_T_PILE0 && s->market[tg - LY_T_MARKET0] == c) ||
                  (tg >= LY_T_PILE0 && tg < LY_T_LINK0 && ki_discard_top(s, tg - LY_T_PILE0) == c));
    if (focus) rest.pos.y += 0.3f, rest.pos.z -= 0.12f;
    float lift = 0.5f * sinf(clampf(KV.card_settle[c], 0, 1) * 3.14159f);
    bk_pose aim = rest;
    aim.pos.y += lift;
    KV.card_pose[c] = bk_pose_approach(KV.card_pose[c], aim, 9.0f, dt);
    float s0 = KV.card_settle[c];
    KV.card_settle[c] = fminf(1, KV.card_settle[c] + dt / 0.5f);
    if (s0 < 1 && KV.card_settle[c] >= 1) KV.stats.cards_landed++;
    cw_node3d_set_position(KV.card[c], KV.card_pose[c].pos);
    cw_node3d_set_quaternion(KV.card[c], KV.card_pose[c].rot);
    float sc = (s->where[c] >= KI_W_HAND && s->where[c] < KI_W_HAND + KI_MAX_P ? LY_HAND_W / KI_CARD_W : 1.0f) * (focus ? 1.12f : 1.0f);
    cw_node3d_set_scale(KV.card[c], v3(sc, 1, sc));
  }
  (void)quat_x;
}

static void sync_targets(float dt) {
  (void)dt;
  const ki_state *s = ki_game_state(KV.g);
  int turn = bk_match_turn(KV.g->match);
  bool over = bk_match_over(KV.g->match);
  float now = (float)cw_time();
  cw_color tc = turn >= 0 ? cw_hex((KI_SEAT_RGB[turn] << 8) | 0xff) : cw_hex(0xffffffff);
  /* plaques and trade plaques */
  for (int i = 0; i < LY_BTNS; i++) {
    int t = LY_T_BTN0 + i;
    bool on = !over && KV.g->tmove[t] != BK_MOVE_NONE;
    show(KV.plaque[i], on);
    if (!on) continue;
    float glow = turn >= 0 ? bk_select_glow(KV.g->sel, turn, t) : 0;
    t3_vec3 at = ly_button(i);
    at.y += 0.1f * glow;
    float sc = 1 + 0.08f * glow;
    cw_node3d_set_position(KV.plaque[i], at);
    cw_node3d_set_scale(KV.plaque[i], v3(sc, sc, sc));
  }
  bool trading = s->phase == KI_PH_TRADE && !over;
  for (int i = 0; i < 2 * KI_GOODS; i++) {
    int t = LY_T_TRADE0 + i;
    show(KV.trade[i], trading);
    if (!trading) continue;
    bool on = KV.g->tmove[t] != BK_MOVE_NONE;
    float glow = turn >= 0 && on ? bk_select_glow(KV.g->sel, turn, t) : 0;
    t3_vec3 at = ly_trade(i / 2, i % 2);
    at.y += 0.08f * glow - (on ? 0 : 0.04f);
    cw_node3d_set_position(KV.trade[i], at);
    float sc = on ? 1 + 0.06f * glow : 0.92f;
    cw_node3d_set_scale(KV.trade[i], v3(sc, sc, sc));
  }
  /* rings round every lit map target while a person chooses: a slow swell, never a flash */
  bool person_turn = turn >= 0 && !over && !ki_game_is_cpu(KV.g, turn) && !KV.g->help_open;
  float sw = 1.0f + 0.07f * (0.5f + 0.5f * sinf(now * 2.4f));
  for (int t = LY_T_LINK0; t < LY_T_TRADE0; t++) {
    bool lit = person_turn && KV.g->tmove[t] != BK_MOVE_NONE;
    show(KV.hint[t], lit);
    if (!lit) continue;
    t3_vec3 p = KV.g->tpos[t];
    cw_node3d_set_position(KV.hint[t], v3(p.x, LY_BOARD_Y + 0.003f, p.z));
    float sc = (t >= LY_T_TOWN0 && t < LY_T_HIRE0 ? 2.0f : t >= LY_T_PROV0 ? 1.5f : 1.0f) * sw;
    cw_node3d_set_scale(KV.hint[t], v3(sc, 1, sc));
    KV.hint_mat[t]->color = ki_lin(KI_SEAT_RGB[turn]);
    KV.hint_mat[t]->emissive = ki_lin(KI_SEAT_RGB[turn]);
    KV.hint_mat[t]->emissive_intensity = 0.4f;
  }
  /* the cursor and the ghost of what a confirm would do */
  int tg = turn >= 0 && !over ? bk_select_target(KV.g->sel, turn) : -1;
  bool person = turn >= 0 && !ki_game_is_cpu(KV.g, turn);
  bool on = tg >= 0 && KV.g->tmove[tg] != BK_MOVE_NONE && !(KV.g->help_open && person);
  bool board_target = on && tg >= LY_T_LINK0 && tg < LY_T_TRADE0;
  show(KV.marker, board_target);
  show(KV.pointer, on);
  for (int p = 0; p < KI_MAX_P; p++) show(KV.ghost_porter[p], false), show(KV.ghost_boat[p], false), show(KV.ghost_house[p], false);
  if (!on) return;
  t3_vec3 at = KV.g->tpos[tg];
  float bob = 0.04f * sinf(now * 2.2f);
  cw_node3d_set_position(KV.marker, v3(at.x, LY_BOARD_Y + 0.006f, at.z));
  cw_node_set(KV.marker, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(KV.marker, "emissive", cw_val_color(tc.r * 0.5f, tc.g * 0.5f, tc.b * 0.5f, 1));
  float above = tg < LY_T_LINK0 ? 0.55f : 0.6f;
  cw_node3d_set_position(KV.pointer, v3(at.x, at.y + above + bob, at.z - (tg < LY_T_LINK0 ? KI_CARD_H * 0.3f : 0)));
  cw_node_set(KV.pointer, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(KV.pointer, "emissive", cw_val_color(tc.r * 0.7f, tc.g * 0.7f, tc.b * 0.7f, 1));
  bk_move m = KV.g->tmove[tg];
  int k = ki_mv_kind(m), a = ki_mv_a(m), b = ki_mv_b(m);
  if (k == KI_MV_DROP) {
    cw_node gh = s->lifted >= 3 ? KV.ghost_boat[turn] : KV.ghost_porter[turn];
    cw_node3d_set_position(gh, ly_spot(a));
    cw_node3d_set_scale(gh, v3(1.45f, 1.45f, 1.45f));
    show(gh, true);
    KV.stats.ghost_shown++;
  } else if (k == KI_MV_BUILD) {
    t3_vec3 hp = ly_house(a, turn);
    hp.y += 0.05f;
    cw_node3d_set_position(KV.ghost_house[turn], hp);
    cw_node3d_set_rotation(KV.ghost_house[turn], v3(0, 0.785f + 1.5708f * (float)turn, 0));
    cw_node3d_set_scale(KV.ghost_house[turn], v3(1.3f, 1.3f, 1.3f));
    show(KV.ghost_house[turn], true);
    KV.stats.ghost_shown++;
  } else if (k == KI_MV_HIRE) {
    cw_node gh = b ? KV.ghost_boat[turn] : KV.ghost_porter[turn];
    cw_node3d_set_position(gh, ly_hire(a, b));
    cw_node3d_set_scale(gh, v3(1.45f, 1.45f, 1.45f));
    show(gh, true);
    KV.stats.ghost_shown++;
  }
}

static void sync_scores(float dt) {
  const ki_state *s = ki_game_state(KV.g);
  for (int p = 0; p < s->players; p++) {
    int sc = ki_final_score(s, p);
    if (sc != KV.points[p].target) {
      int d = sc - KV.points[p].target;
      bk_counter_set(&KV.points[p], sc);
      /* One number per seat. A quick second change replaces the first before their labels can overlap. */
      KV.deltas.d[p] = (bk_delta){ .at = ki_hud_panel_point(p), .value = d, .live = true,
                                    .color = cw_hex((KI_SEAT_TEXT_RGB[p] << 8) | 0xff) };
    }
    if (s->p[p].money != KV.money[p].target) {
      if (s->p[p].money > KV.money[p].target) ki_sound_play(KI_SND_COIN, 0.4f, 1);
      bk_counter_set(&KV.money[p], s->p[p].money);
    }
    bk_counter_update(&KV.points[p], dt);
    bk_counter_update(&KV.money[p], dt);
  }
  if (s->decisions != KV.last_decisions) {
    KV.last_decisions = s->decisions;
    ki_event_words(s, KV.event, sizeof KV.event);
    KV.event_seat = s->last_seat;
    KV.event_age = 0;
    if (KV.event[0] && s->last_seat >= 0) {
      snprintf(KV.log[KV.log_head], sizeof KV.log[0], "%s", KV.event);
      KV.log_seat[KV.log_head] = (int8_t)s->last_seat;
      KV.log_head = (KV.log_head + 1) % KI_LOG;
      if (KV.log_n < KI_LOG) KV.log_n++;
    }
    switch (s->last_kind) { /* (pieces landing and coins have their own sounds) */
    case KI_MV_PLAY: ki_sound_play(KI_SND_CARD, 0.5f, 1); break;
    case KI_MV_LIFT: ki_sound_play(KI_SND_LIFT, 0.5f, 1); break;
    case KI_MV_PROD: ki_sound_play(KI_SND_GOODS, 0.5f, 1); break;
    case KI_MV_BUY:
    case KI_MV_SELL: ki_sound_play(KI_SND_COIN, 0.35f, s->last_kind == KI_MV_BUY ? 0.9f : 1.1f); break;
    case KI_MV_DONE:
    case KI_MV_BUILDNOW:
    case KI_MV_COPY: ki_sound_play(KI_SND_CONFIRM, 0.5f, 1); break;
    default: break;
    }
  }
  KV.event_age += dt;
}

static void sync_sound(void) {
  int turn = bk_match_turn(KV.g->match);
  bool over = bk_match_over(KV.g->match);
  if (over && !SNDW.over) ki_sound_play(KI_SND_END, 0.55f, 1);
  else if (!over && turn >= 0 && turn != SNDW.turn) ki_sound_play(KI_SND_TURN, ki_game_is_cpu(KV.g, turn) ? 0.3f : 0.45f, 1);
  int cur = turn >= 0 && !over && !ki_game_is_cpu(KV.g, turn) && !KV.g->help_open ? bk_select_target(KV.g->sel, turn) : -1;
  if (cur >= 0 && SNDW.cursor >= 0 && cur != SNDW.cursor && SNDW.laid_for == KV.g->targets_for) ki_sound_play(KI_SND_PICK, 0.35f, 1);
  SNDW.turn = turn, SNDW.over = over, SNDW.cursor = cur, SNDW.laid_for = KV.g->targets_for;
}

void ki_view_update(float dt) {
  if (!KV.g->match) return;
  sync_sound();
  sync_board(dt);
  sync_pieces(dt);
  sync_cards(dt);
  sync_targets(dt);
  sync_scores(dt);
  bk_deltas_update(&KV.deltas, dt);
  bk_select_update(KV.g->sel, dt);
}
