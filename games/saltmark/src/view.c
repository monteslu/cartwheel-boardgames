/* Saltmark view (view.h): the sea chart, towns, traders, offices, claim seals and plaques. The HUD is in hud.c. */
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

sm_view_state SV;
/* pieces that just left a post (a move, a push, a claim), for the next piece of that owner to come from */
#define SM_VACATED 16
static struct { t3_vec3 at; int owner; float age; bool live; } VAC[SM_VACATED];
/* what the sounds follow: the seat to move, the end, the cursor (and the targets it was laid out for) */
static struct { int turn, cursor, laid_for; bool over; } SNDW;

const uint32_t SM_SEAT_RGB[SM_MAX_P] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
const char *const SM_SEAT_NAMES[SM_MAX_P] = { "Crimson", "Cobalt", "Moss", "Amber" };

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* a picture is colour (sRGB), said before its first load */
static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("saltmark: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("saltmark: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("saltmark: %s is not a texture", path);
  t->anisotropy = 8; /* the table and board lie at a slant: filtered along it, their print stays sharp */
  return t;
}
/* a flat plane's uv v runs from the near edge up; the art draws its top as the far side */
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
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("saltmark: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
/* a piece: its own mesh and material over a shared geometry (a mesh hangs under one node only); the owner sets its colour */
static cw_node piece_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mat_out) {
  t3_material *m = sm_vc_material(0.6f);
  cw_node n = mesh_node(parent, name, g, m, true, true);
  *mat_out = m; /* (the mesh holds a reference; ours lives as long as the node) */
  return n;
}
static void tint(t3_material *m, int owner) {
  m->color = sm_lin(SM_SEAT_RGB[owner]);
  m->emissive = sm_lin(SM_SEAT_RGB[owner]);
  m->emissive_intensity = 0.18f;
}

cw_vec2 sm_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(SV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

/* ── models ─────────────────────────────────────────────────────────── */
/* a trader: a wooden block with softened edges, lit faces a little lighter on top (tinted by the seat's material) */
static t3_geometry *trader_geometry(void) {
  sm_gb *b = sm_gb_new();
  float h = LY_TRADER * 0.5f, e = 0.018f;
  sm_gb_box(b, v3(0, h, 0), v3(h - e, h, h - e), 0, 0xffffff);
  sm_gb_box(b, v3(0, h, 0), v3(h, h - e, h - e), 0, 0xf0f0f0);
  sm_gb_box(b, v3(0, h, 0), v3(h - e, h - e, h), 0, 0xf0f0f0);
  sm_gb_box(b, v3(0, LY_TRADER - 0.004f, 0), v3(h - e, 0.004f, h - e), 0, 0xffffff);
  t3_geometry *g = sm_gb_geometry(b);
  sm_gb_free(b);
  return g;
}
/* an office: a little gabled trading house */
static t3_geometry *office_geometry(void) {
  sm_gb *b = sm_gb_new();
  sm_gb_box(b, v3(0, 0.1f, 0), v3(0.15f, 0.1f, 0.14f), 0, 0xffffff);
  sm_gb_gable(b, v3(0, 0, 0), 0.165f, 0.16f, 0.2f, 0.33f, 0, 0xb0b0b0);
  sm_gb_box(b, v3(0, 0.065f, 0.141f), v3(0.038f, 0.065f, 0.002f), 0, 0x2a2a2a); /* the door */
  t3_geometry *g = sm_gb_geometry(b);
  sm_gb_free(b);
  return g;
}

/* a town: brick warehouses with stepped gables round a quay, a church tower for the bigger ones */
static void build_town(cw_node parent, int t, t3_material *vc) {
  const sm_town_def *d = &SM_TOWNS[t];
  sm_gb *b = sm_gb_new();
  float cx = d->x, cz = d->z, y = LY_BOARD_Y;
  int nh = 2 + (d->nslot >= 3) + (d->nslot >= 4);
  static const float HX[4] = { -0.1f, 0.09f, -0.01f, 0.15f }, HZ[4] = { -0.06f, -0.09f, 0.1f, 0.06f };
  static const uint32_t WALL[4] = { 0x9a4a32, 0xb8763e, 0x7e3b2a, 0xc9a070 };
  for (int i = 0; i < nh; i++) {
    uint32_t sd = (uint32_t)(t * 31 + i * 7);
    float w = 0.05f + 0.015f * rnd(sd), dpt = 0.045f + 0.01f * rnd(sd + 1), hg = 0.08f + 0.05f * rnd(sd + 2);
    float yaw = 0.3f * (rnd(sd + 3) - 0.5f);
    sm_gb_box(b, v3(cx + HX[i], y + hg * 0.5f, cz + HZ[i]), v3(w, hg * 0.5f, dpt), yaw, WALL[hash32(sd) % 4]);
    sm_gb_gable(b, v3(cx + HX[i], 0, cz + HZ[i]), w + 0.008f, dpt + 0.008f, y + hg, y + hg + 0.06f, yaw, 0x5a3a2a);
  }
  if (d->nslot >= 3 || d->ability >= 0) { /* a tower with a green copper spire */
    float tx = cx + 0.02f, tz = cz - 0.02f;
    sm_gb_box(b, v3(tx, y + 0.13f, tz), v3(0.032f, 0.13f, 0.032f), 0, 0x8a4430);
    sm_gb_cone(b, v3(tx, y + 0.26f, tz), 0.045f, 0.14f, 4, 0x5f9a86);
  }
  t3_geometry *g = sm_gb_geometry(b);
  sm_gb_free(b);
  cw_node n = mesh_node(parent, "Town", g, vc, true, true);
  t3_release(g);
  (void)n;
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  sm_paint_face(face, px);
}

void sm_view_init(cw_tree *tree, cw_node world, cw_node cam, sm_game *g) {
  memset(&SV, 0, sizeof SV);
  SV.tree = tree, SV.world = world, SV.cam = cam, SV.g = g;
  SV.icons = cw_texture_load("textures/icons.png", &(cw_texture_desc){ .mipmaps = true });
  if (!SV.icons.id) CW_FATAL("saltmark: textures/icons.png did not load");
  bk_cards_init(tree, paint, NULL);
  sm_tips_init();
  sm_sound_init();
  /* the table: oak planks */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = t3_mesh_standard_material_new(0xffffff);
  wood->roughness = 0.7f;
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(80, 50, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 7;
  }
  cw_node table = mesh_node(world, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(wood);
  /* the board: a dark slab with the chart on top */
  t3_material *edge = t3_mesh_standard_material_new(0x2a1c12);
  edge->roughness = 0.8f;
  t3_geometry *bg = t3_box_geometry_new(LY_BOARD_W + 0.3f, LY_BOARD_Y - 0.01f, LY_BOARD_D + 0.3f, 1, 1, 1);
  mesh_node(world, "BoardSlab", bg, edge, true, true);
  cw_node3d_set_position(cw_node_get(world, "BoardSlab"), v3(0, (LY_BOARD_Y - 0.01f) * 0.5f, 0));
  t3_release(bg), t3_release(edge);
  t3_material *chart = t3_mesh_standard_material_new(0xffffff);
  chart->roughness = 0.92f;
  t3_material_set_map(chart, texture("textures/board.png"));
  t3_geometry *pg = t3_plane_geometry_new(LY_BOARD_W, LY_BOARD_D, 1, 1);
  flip_v(pg);
  cw_node face = mesh_node(world, "BoardFace", pg, chart, false, true);
  cw_node3d_set_rotation(face, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(face, v3(0, LY_BOARD_Y, 0));
  t3_release(pg), t3_release(chart);
  /* towns */
  t3_material *vc = sm_vc_material(0.85f);
  for (int t = 0; t < SM_NTOWN; t++) build_town(world, t, vc);
  t3_release(vc);
  /* the pieces */
  SV.trader_geo = trader_geometry(), SV.office_geo = office_geometry();
  for (int k = 0; k < SM_NPOST; k++) SV.post_node[k] = piece_node(world, "Trader", SV.trader_geo, &SV.post_mat[k]), show(SV.post_node[k], false);
  for (int k = 0; k < SM_NSLOT; k++) SV.slot_node[k] = piece_node(world, "Office", SV.office_geo, &SV.slot_mat[k]), show(SV.slot_node[k], false);
  for (int i = 0; i < SM_FLYERS; i++) SV.flyer[i] = piece_node(world, "Flyer", SV.trader_geo, &SV.flyer_mat[i]), show(SV.flyer[i], false);
  /* ghosts: a see-through trader and office per seat */
  for (int p = 0; p < SM_MAX_P; p++) {
    t3_material *gm;
    SV.ghost_trader[p] = cw_node_new("Node3D", "GhostTrader");
    cw_node_add_child(world, SV.ghost_trader[p]);
    piece_node(SV.ghost_trader[p], "Block", SV.trader_geo, &gm);
    tint(gm, p);
    if (bk_ghost_set(SV.ghost_trader[p], 0.5f) != 1) CW_FATAL("saltmark: the ghost trader has no mesh");
    show(SV.ghost_trader[p], false);
    SV.ghost_office[p] = cw_node_new("Node3D", "GhostOffice");
    cw_node_add_child(world, SV.ghost_office[p]);
    piece_node(SV.ghost_office[p], "House", SV.office_geo, &gm);
    tint(gm, p);
    if (bk_ghost_set(SV.ghost_office[p], 0.5f) != 1) CW_FATAL("saltmark: the ghost office has no mesh");
    show(SV.ghost_office[p], false);
  }
  /* claim seals: a wax seal standing over a route held whole */
  /* (its own vertex-coloured material per seal, as the pieces: the same program as every piece, never instanced) */
  sm_gb *sb = sm_gb_new();
  sm_gb_cyl(sb, v3(0, -0.03f, 0), v3(0, 0.03f, 0), 0.2f, 28, 0xffffff);
  sm_gb_cyl(sb, v3(0, 0.03f, 0), v3(0, 0.04f, 0), 0.12f, 20, 0xd8c070);
  t3_geometry *sg = sm_gb_geometry(sb);
  sm_gb_free(sb);
  for (int r = 0; r < SM_NROUTE; r++) {
    SV.seal[r] = piece_node(world, "Seal", sg, &SV.seal_mat[r]);
    show(SV.seal[r], false);
  }
  /* hint rings round the lit targets */
  {
    sm_gb *hb = sm_gb_new();
    sm_gb_ring(hb, v3(0, 0, 0), 0.165f, 0.215f, 24, 0, 0.004f, 0xffffff);
    t3_geometry *hg = sm_gb_geometry(hb);
    sm_gb_free(hb);
    for (int t = 0; t < LY_T_BTN0; t++) {
      if (t >= LY_T_CLAIM0 && t < LY_T_OFFICE0) continue; /* (claims have their seals) */
      SV.hint[t] = piece_node(world, "Hint", hg, &SV.hint_mat[t]);
      show(SV.hint[t], false);
    }
  }
  /* the plaques under the board */
  for (int i = 0; i < LY_BTNS; i++) {
    SV.plaque[i] = bk_card_new(world, "Plaque", &(bk_card_desc){ .width = 2.75f, .height = 1.0f, .thickness = 0.05f, .corner = 0.1f,
                                                                .front = SM_FACE_BTN0 + i, .back = -1, .face_px = 320,
                                                                .edge = { 0.3f, 0.2f, 0.12f, 1 } });
    show(SV.plaque[i], false);
  }
  /* the cursor: a ring on the board and a bead above */
  SV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, SV.marker);
  cw_node_set(SV.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(SV.marker, "size", cw_val_vec3(0.4f, 0.012f, 0.4f));
  cw_node_set(SV.marker, "layers", cw_val_int(2));
  SV.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(world, SV.pointer);
  cw_node_set(SV.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(SV.pointer, "size", cw_val_vec3(0.12f, 0.12f, 0.12f));
  cw_node_set(SV.pointer, "layers", cw_val_int(2));
  /* the camera frames the board with room for the HUD above and the plaques and prompt below */
  cw_node3d_set_position(cam, v3(0, 22.3f, 11.5f));
  cw_node3d_look_at(cam, v3(0, 0, 0.2f), v3(0, 1, 0));
  bk_deltas_init(&SV.deltas);
  SV.deltas.rise = 0.03f;
}

void sm_view_start(void) {
  const sm_state *s = sm_game_state(SV.g);
  for (int k = 0; k < SM_NPOST; k++) SV.post[k] = (piece_anim){ .owner = -1, .t = 1 }, show(SV.post_node[k], false);
  for (int k = 0; k < SM_NSLOT; k++) SV.slot[k] = (piece_anim){ .owner = -1, .t = 1 }, show(SV.slot_node[k], false);
  memset(VAC, 0, sizeof VAC);
  for (int i = 0; i < SM_FLYERS; i++) SV.flyer_t[i] = 1, show(SV.flyer[i], false);
  for (int p = 0; p < SM_MAX_P; p++) bk_counter_init(&SV.points[p], s->p[p].points), SV.dq_n[p] = 0;
  SV.event[0] = 0, SV.event_seat = -1, SV.event_age = 99;
  SV.last_decisions = s->decisions;
  SNDW.turn = bk_match_turn(SV.g->match), SNDW.cursor = -1, SNDW.laid_for = -1, SNDW.over = false;
}

const sm_view_stats *sm_view_stats_get(void) { return &SV.stats; }

/* ── per frame ─────────────────────────────────────────────────────── */
static float ease_out_back(float t) {
  const float c1 = 1.5f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}
static void fly(t3_vec3 from, int owner) {
  for (int i = 0; i < SM_FLYERS; i++)
    if (SV.flyer_t[i] >= 1) {
      SV.flyer_t[i] = 0, SV.flyer_from[i] = from, SV.flyer_owner[i] = (int8_t)owner;
      tint(SV.flyer_mat[i], owner);
      return;
    }
}

/* pieces that just left a post (a move, a push, a claim), for the next piece of that owner to come from */
static void vacate(t3_vec3 at, int owner) {
  int best = 0;
  for (int i = 0; i < SM_VACATED; i++) {
    if (!VAC[i].live) { best = i; break; }
    if (VAC[i].age > VAC[best].age) best = i;
  }
  VAC[best].at = at, VAC[best].owner = owner, VAC[best].age = 0, VAC[best].live = true;
}
static t3_vec3 origin_for(int owner, t3_vec3 to) {
  int best = -1;
  for (int i = 0; i < SM_VACATED; i++)
    if (VAC[i].live && VAC[i].owner == owner && (best < 0 || VAC[i].age > VAC[best].age)) best = i;
  if (best >= 0) { VAC[best].live = false; return VAC[best].at; }
  return v3(to.x, to.y + 1.4f, to.z + 0.3f);
}
/* the owner a post shows: a trader picked up to move hovers over its post until set down */
static int shown_owner(const sm_state *s, int k, bool *held) {
  *held = s->phase == SM_PH_DROP && k == s->lifted;
  return *held ? s->cur : s->post[k];
}

static void sync_pieces(float dt) {
  const sm_state *s = sm_game_state(SV.g);
  bool held[SM_NPOST];
  int eff[SM_NPOST];
  for (int i = 0; i < SM_VACATED; i++) VAC[i].age += dt, VAC[i].live = VAC[i].live && VAC[i].age < 4.0f;
  for (int k = 0; k < SM_NPOST; k++) {
    eff[k] = shown_owner(s, k, &held[k]);
    if (eff[k] != SV.post[k].owner && SV.post[k].owner >= 0) vacate(ly_post(k), SV.post[k].owner);
  }
  /* offices first: a claim that opens one sends a trader from the route into the square */
  for (int k = 0; k < SM_NSLOT; k++) {
    piece_anim *a = &SV.slot[k];
    if (s->slot[k] != a->owner) {
      a->owner = s->slot[k];
      if (a->owner >= 0) {
        tint(SV.slot_mat[k], a->owner);
        a->from = origin_for(a->owner, ly_slot(k));
        a->from.y += 0.6f;
        a->t = 0;
      }
      show(SV.slot_node[k], a->owner >= 0);
    }
    if (a->owner < 0) continue;
    float t0 = a->t;
    a->t = clampf(a->t + dt / 0.55f, 0, 1);
    if (t0 < 1 && a->t >= 1) SV.stats.offices_landed++, sm_sound_play(SM_SND_OFFICE, 0.6f, 1);
    t3_vec3 to = ly_slot(k), p;
    float e = ease_out_back(a->t), u = a->t * a->t * (3 - 2 * a->t);
    p.x = a->from.x + (to.x - a->from.x) * u, p.z = a->from.z + (to.z - a->from.z) * u;
    p.y = to.y + (a->from.y - to.y) * (1 - e);
    cw_node3d_set_position(SV.slot_node[k], p);
  }
  for (int k = 0; k < SM_NPOST; k++) {
    piece_anim *a = &SV.post[k];
    if (eff[k] != a->owner) {
      int was = a->owner;
      a->owner = (int8_t)eff[k];
      if (a->owner >= 0) {
        tint(SV.post_mat[k], a->owner);
        a->from = origin_for(a->owner, ly_post(k));
        a->t = 0;
        if (was >= 0 && was != a->owner) SV.stats.pushes_shown++;
      }
      show(SV.post_node[k], a->owner >= 0);
    }
  }
  /* what left a post that stayed empty went home (a claimed route): it rises and fades */
  for (int i = 0; i < SM_VACATED; i++)
    if (VAC[i].live && VAC[i].age == 0) {
      int k = -1;
      for (int q = 0; q < SM_NPOST; q++)
        if (SM_POST_X[q] == VAC[i].at.x && SM_POST_Z[q] == VAC[i].at.z) k = q;
      if (k >= 0 && eff[k] < 0 && s->phase != SM_PH_DROP && s->phase != SM_PH_MOVEON) fly(VAC[i].at, VAC[i].owner), VAC[i].live = false;
    }
  int knocks = 0;
  for (int k = 0; k < SM_NPOST; k++) {
    piece_anim *a = &SV.post[k];
    if (a->owner < 0) continue;
    float t0 = a->t;
    a->t = clampf(a->t + dt / 0.42f, 0, 1);
    if (t0 < 1 && a->t >= 1) {
      SV.stats.traders_landed++;
      /* one knock a frame (blocks landing together sound as one), its pitch a little different post to post */
      if (!knocks++) sm_sound_play(SM_SND_KNOCK, 0.55f, 0.92f + 0.16f * rnd((uint32_t)k * 13u + 5u));
    }
    t3_vec3 to = ly_post(k), p;
    if (held[k]) to.y += 0.4f + 0.04f * sinf((float)cw_time() * 3.0f);
    float u = a->t * a->t * (3 - 2 * a->t);
    p.x = a->from.x + (to.x - a->from.x) * u, p.z = a->from.z + (to.z - a->from.z) * u;
    float hop = 0.5f * sinf(a->t * 3.14159f) * clampf(hypotf(to.x - a->from.x, to.z - a->from.z), 0, 1.2f);
    p.y = to.y + (a->from.y - to.y) * (1 - u) + hop;
    if (held[k] && a->t >= 1) p.y = to.y;
    cw_node3d_set_position(SV.post_node[k], p);
    float sq = !held[k] && a->t > 0.85f && a->t < 1 ? 1 - 0.18f * sinf((a->t - 0.85f) / 0.15f * 3.14159f) : 1;
    cw_node3d_set_scale(SV.post_node[k], v3(1 + (1 - sq) * 0.5f, sq, 1 + (1 - sq) * 0.5f));
  }
  for (int i = 0; i < SM_FLYERS; i++) {
    if (SV.flyer_t[i] >= 1) { show(SV.flyer[i], false); continue; }
    SV.flyer_t[i] = clampf(SV.flyer_t[i] + dt / 0.6f, 0, 1);
    float t = SV.flyer_t[i], sc = 1 - t;
    t3_vec3 f = SV.flyer_from[i];
    cw_node3d_set_position(SV.flyer[i], v3(f.x, f.y + 0.9f * t * (2 - t), f.z - 0.4f * t));
    cw_node3d_set_scale(SV.flyer[i], v3(sc, sc, sc));
    show(SV.flyer[i], t < 1);
  }
}

static void sync_targets(float dt) {
  (void)dt;
  const sm_state *s = sm_game_state(SV.g);
  int turn = bk_match_turn(SV.g->match);
  bool over = bk_match_over(SV.g->match);
  float now = (float)cw_time();
  cw_color tc = turn >= 0 ? cw_hex((SM_SEAT_RGB[turn] << 8) | 0xff) : cw_hex(0xffffffff);
  /* seals over routes held whole by the seat to move */
  int shown = 0;
  for (int r = 0; r < SM_NROUTE; r++) {
    bool on = !over && SV.g->tmove[LY_T_CLAIM0 + r] != BK_MOVE_NONE;
    show(SV.seal[r], on);
    if (!on) continue;
    shown++;
    float glow = turn >= 0 ? bk_select_glow(SV.g->sel, turn, LY_T_CLAIM0 + r) : 0;
    t3_vec3 at = ly_claim(r);
    at.y += 0.04f * sinf(now * 2.4f + (float)r);
    cw_node3d_set_position(SV.seal[r], at);
    float sc = 1 + 0.25f * glow;
    cw_node3d_set_scale(SV.seal[r], v3(sc, sc, sc));
    cw_node3d_set_rotation(SV.seal[r], v3(1.15f, 0, 0)); /* tipped toward the players, its face readable */
    /* the wax in the colour of the seat that may claim it, a slow warm swell (never a flash) */
    SV.seal_mat[r]->color = sm_lin(turn >= 0 ? SM_SEAT_RGB[turn] : 0xb02a22);
    SV.seal_mat[r]->emissive = sm_lin(turn >= 0 ? SM_SEAT_RGB[turn] : 0xb02a22);
    SV.seal_mat[r]->emissive_intensity = 0.12f + 0.12f * (0.5f + 0.5f * sinf(now * 2.0f));
  }
  if (shown) SV.stats.claims_shown++;

  /* plaques */
  for (int i = 0; i < LY_BTNS; i++) {
    int t = LY_T_BTN0 + i;
    bool on = !over && SV.g->tmove[t] != BK_MOVE_NONE;
    show(SV.plaque[i], on);
    if (!on) continue;
    float glow = turn >= 0 ? bk_select_glow(SV.g->sel, turn, t) : 0;
    t3_vec3 at = ly_button(i);
    at.y += 0.1f * glow;
    float sc = 1 + 0.08f * glow;
    cw_node3d_set_position(SV.plaque[i], at);
    cw_node3d_set_scale(SV.plaque[i], v3(sc, sc, sc));
    cw_node3d_set_rotation(SV.plaque[i], v3(-0.35f, 0, 0));
  }
  /* rings round every lit board target while a person chooses: a slow swell, never a flash */
  {
    bool person_turn = turn >= 0 && !over && !sm_game_is_cpu(SV.g, turn) && !SV.g->help_open;
    float sw = 1.0f + 0.07f * (0.5f + 0.5f * sinf(now * 2.4f));
    for (int t = 0; t < LY_T_BTN0; t++) {
      if (!cw_node_valid(SV.hint[t])) continue;
      bool lit = person_turn && SV.g->tmove[t] != BK_MOVE_NONE;
      show(SV.hint[t], lit);
      if (!lit) continue;
      t3_vec3 p = SV.g->tpos[t];
      cw_node3d_set_position(SV.hint[t], v3(p.x, LY_BOARD_Y + 0.002f, p.z));
      float sc = (t >= LY_T_OFFICE0 ? 1.35f : t < LY_T_CLAIM0 ? 1.12f : 1.0f) * sw;
      cw_node3d_set_scale(SV.hint[t], v3(sc, 1, sc));
      SV.hint_mat[t]->color = sm_lin(SM_SEAT_RGB[turn]);
      SV.hint_mat[t]->emissive = sm_lin(SM_SEAT_RGB[turn]);
      SV.hint_mat[t]->emissive_intensity = 0.35f;
    }
  }
  /* the cursor and the ghost of what a confirm would do */
  int tg = turn >= 0 && !over ? bk_select_target(SV.g->sel, turn) : -1;
  bool person = turn >= 0 && !sm_game_is_cpu(SV.g, turn);
  bool on = tg >= 0 && SV.g->tmove[tg] != BK_MOVE_NONE && !(SV.g->help_open && person);
  bool board_target = on && tg < LY_T_BTN0;
  show(SV.marker, board_target);
  show(SV.pointer, on && tg < LY_T_BTN0);
  for (int p = 0; p < SM_MAX_P; p++) show(SV.ghost_trader[p], false), show(SV.ghost_office[p], false);
  if (!on) return;
  t3_vec3 at = SV.g->tpos[tg];
  float bob = 0.04f * sinf(now * 2.2f);
  cw_node3d_set_position(SV.marker, v3(at.x, LY_BOARD_Y + 0.006f, at.z));
  cw_node_set(SV.marker, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(SV.marker, "emissive", cw_val_color(tc.r * 0.5f, tc.g * 0.5f, tc.b * 0.5f, 1));
  cw_node3d_set_position(SV.pointer, v3(at.x, at.y + 0.55f + bob, at.z));
  cw_node_set(SV.pointer, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(SV.pointer, "emissive", cw_val_color(tc.r * 0.7f, tc.g * 0.7f, tc.b * 0.7f, 1));
  bk_move m = SV.g->tmove[tg];
  int k = sm_mv_kind(m), a = sm_mv_a(m);
  if (k == SM_MV_PLACE || k == SM_MV_PUSH || k == SM_MV_DROP || k == SM_MV_BUMP) {
    t3_vec3 p = ly_post(a);
    p.y += k == SM_MV_PUSH ? 0.22f : 0.0f; /* a push hovers over the rival it would move */
    cw_node3d_set_position(SV.ghost_trader[turn], p);
    show(SV.ghost_trader[turn], true);
    SV.stats.ghost_shown++;
  } else if (k == SM_MV_OFFICE) {
    int sl = sm_town_next_slot(s, a);
    if (sl >= 0) {
      cw_node3d_set_position(SV.ghost_office[turn], ly_slot(sl));
      show(SV.ghost_office[turn], true);
      SV.stats.ghost_shown++;
    }
  }
}

/* queue a points change for a seat's panel; a full queue folds into its last entry */
static void queue_delta(int p, int d) {
  int *n = &SV.dq_n[p];
  if (*n < 8) SV.dq[p][(*n)++] = d;
  else SV.dq[p][7] += d;
}
static void sync_scores(float dt) {
  const sm_state *s = sm_game_state(SV.g);
  for (int p = 0; p < s->players; p++) {
    if (s->p[p].points != SV.points[p].target) {
      queue_delta(p, s->p[p].points - SV.points[p].target);
      bk_counter_set(&SV.points[p], s->p[p].points);
    }
    bk_counter_update(&SV.points[p], dt);
    SV.dq_wait[p] += dt;
    if (SV.dq_n[p] && SV.dq_wait[p] > 1.2f) {
      int d = SV.dq[p][0];
      memmove(&SV.dq[p][0], &SV.dq[p][1], sizeof(int) * 7);
      SV.dq_n[p]--;
      SV.dq_wait[p] = 0;
      if (d) bk_deltas_add(&SV.deltas, sm_hud_panel_point(p), d, cw_hex((SM_SEAT_RGB[p] << 8) | 0xff));
      if (d > 0) sm_sound_play(SM_SND_COIN, 0.4f, 1);
    }
  }
  if (s->decisions != SV.last_decisions) {
    SV.last_decisions = s->decisions;
    sm_event_words(NULL, s, SV.event, sizeof SV.event);
    SV.event_seat = s->last_seat;
    SV.event_age = 0;
    switch (s->last_kind) { /* (a trader or an office landing has its own knock when it lands) */
    case SM_MV_PUSH: sm_sound_play(SM_SND_PUSH, 0.55f, 1); break;
    case SM_MV_LIFT: sm_sound_play(SM_SND_LIFT, 0.5f, 1); break;
    case SM_MV_CLAIM: sm_sound_play(SM_SND_SEAL, 0.6f, 1); break;
    case SM_MV_LEARN: sm_sound_play(SM_SND_LEARN, 0.5f, 1); break;
    case SM_MV_INCOME: sm_sound_play(SM_SND_HOME, 0.5f, 1); break;
    case SM_MV_END:
    case SM_MV_STOP:
    case SM_MV_POINT: sm_sound_play(SM_SND_CONFIRM, 0.5f, 1); break;
    default: break;
    }
  }
  SV.event_age += dt;
}

/* the turn passing, the end of the game, and a person's cursor stepping to another choice */
static void sync_sound(void) {
  int turn = bk_match_turn(SV.g->match);
  bool over = bk_match_over(SV.g->match);
  if (over && !SNDW.over) sm_sound_play(SM_SND_END, 0.55f, 1);
  else if (!over && turn >= 0 && turn != SNDW.turn) sm_sound_play(SM_SND_TURN, sm_game_is_cpu(SV.g, turn) ? 0.28f : 0.42f, 1);
  int cur = turn >= 0 && !over && !sm_game_is_cpu(SV.g, turn) && !SV.g->help_open ? bk_select_target(SV.g->sel, turn) : -1;
  /* (only a step within one layout: a new layout places the cursor itself) */
  if (cur >= 0 && SNDW.cursor >= 0 && cur != SNDW.cursor && SNDW.laid_for == SV.g->targets_for) sm_sound_play(SM_SND_PICK, 0.35f, 1);
  SNDW.turn = turn, SNDW.over = over, SNDW.cursor = cur, SNDW.laid_for = SV.g->targets_for;
}

void sm_view_update(float dt) {
  if (!SV.g->match) return;
  sync_sound();
  sync_pieces(dt);
  sync_targets(dt);
  sync_scores(dt);
  bk_deltas_update(&SV.deltas, dt);
  bk_select_update(SV.g->sel, dt);
}
