/* Ashlar view (view.h): the table, the cards, the wonders rising stage by stage, coins and plaques. The HUD is hud.c. */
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
#include "icons.h"
#include "sound.h"
#include "view_internal.h"
#include "monument.h"

as_view_state AV;
ly_frame LY_F[AS_MAX_P];
static t3_vec3 v3(float x, float y, float z);

/* ── the seats' tableaus ── */
static void frame_set(int seat, bk_rect r, float sc, bool far, bool west, bool wide, float dz) {
  LY_F[seat] = (ly_frame){ r.x + r.w * 0.5f, r.y + r.h * 0.5f + dz * sc, sc, far, west, wide, true };
}

void ly_arrange(const as_state *s, int near_seat) {
  memset(LY_F, 0, sizeof LY_F);
  int n = s->players;
  if (n >= 4) { /* the quarters, as they always were */
    for (int p = 0; p < AS_MAX_P; p++) {
      bool far = p == 1 || p == 2, west = p == 0 || p == 1;
      LY_F[p] = (ly_frame){ west ? -6.8f : 6.8f, far ? -3.7f : 3.0f, 1.0f, far, west, false, true };
    }
    return;
  }
  /* three cities: the near side is one wide tableau (the person's, when one plays), the far side two quarters that
   * grow into the room left over, either side of the discard pile; the seats keep their order round the table */
  int a = near_seat >= 0 && near_seat < n ? near_seat : 0, fl = (a + 1) % n, fr = (a + 2) % n;
  bk_seat_area ar[1];
  bk_seat_layout nearL = { .space = { -13.0f, -0.6f, 26.0f, 6.85f }, .w = 2 * LY_WIDE_HW + 0.2f, .h = 2 * LY_WIDE_HD + 0.1f,
                           .max_scale = 1.3f, .align_x = 0.5f, .align_y = 1.0f };
  float sn = bk_seat_areas(&nearL, 1, ar);
  frame_set(a, ar[0].r, sn, false, true, true, 0);
  float top = ar[0].r.y - 0.45f; /* the far side ends where the near tableau begins */
  for (int side = 0; side < 2; side++) {
    int p = side == 0 ? fl : fr;
    /* a far quarter: its mat and the waiting hand that overhangs it at the far edge (12.1 by 6.3 at scale 1) */
    bk_seat_layout farL = { .space = { side == 0 ? -15.2f : 0.85f, -7.35f, 14.35f, top + 7.35f }, .w = 2 * LY_MAT_HW + 0.2f,
                            .h = 6.3f, .max_scale = p == s->neutral ? 0.95f : 0, .align_x = side == 0 ? 1.0f : 0.0f, .align_y = 1.0f };
    float sf = bk_seat_areas(&farL, 1, ar);
    frame_set(p, ar[0].r, sf, true, side == 0, false, 0.41f);
  }
}

/* the share of the screen the seats' mats cover (0..1), from their corners on screen */
static float seat_cover(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float sum = 0;
  for (int p = 0; p < AS_MAX_P; p++) {
    if (!LY_F[p].in) continue;
    t3_vec3 c = ly_mat(p);
    float hw = ly_mat_hw(p), hd = ly_mat_hd(p);
    cw_vec2 q[4] = { as_view_screen(v3(c.x - hw, 0, c.z - hd)), as_view_screen(v3(c.x + hw, 0, c.z - hd)),
                     as_view_screen(v3(c.x + hw, 0, c.z + hd)), as_view_screen(v3(c.x - hw, 0, c.z + hd)) };
    float a = 0;
    for (int i = 0; i < 4; i++) a += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
    sum += fabsf(a) * 0.5f;
  }
  return sz.x > 0 && sz.y > 0 ? sum / (sz.x * sz.y) : 0;
}

const uint32_t AS_SEAT_RGB[AS_MAX_P] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
const char *const AS_SEAT_NAMES[AS_MAX_P] = { "Crimson", "Cobalt", "Moss", "Amber" };
uint32_t as_city_rgb(int p) {
  const as_state *s = AV.g && AV.g->match ? as_game_state(AV.g) : NULL;
  return s && p == s->neutral ? AS_NEUTRAL_RGB : AS_SEAT_RGB[p];
}

static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

/* the plan of the stages still to raise: a faint blueprint haze in one pale blue (no stone, brick or bronze is that
 * colour, so the plan shows over a stage of its own stone too, and never reads as built), faint (blending is in linear
 * light, so a few percent already shows over the dark plinth), and drawn as one layer (it writes depth, so the model's
 * many faces behind one another do not pile up into a solid-looking ghost) */
#define PLAN_OPACITY 0.08f
static t3_material *plan_material(void) { /* its own material: the ghost's see-through copy is made from it */
  t3_material *m = as_flat_material(0x8cc4ff, 0.9f, 0);
  m->side = T3_FRONT_SIDE;
  m->depth_write = true;
  return m;
}

/* the wonder checks (tests/ashlar-wonders.mjs): where each seat's stages are on the canvas, and whether they stand on
 * what is under them. Test switches: ASHLAR_SHOW_STAGES=<0..3> every seat's wonder drawn with that many stages raised,
 * ASHLAR_SHOW_CIVS=<a><b><c><d> each seat's wonder drawn as those city-states (digits), ASHLAR_TEST_NO_PLAN=1 no faint
 * plan of the stages to come, ASHLAR_TEST_PLAN_ONLY=<0..2> only that stage's plan, and the controls ASHLAR_TEST_PLAN_SOLID=1 (the stages to come drawn as if raised) and
 * ASHLAR_TEST_LIFT=<units> (every stage lifted off what it stands on) */
static struct {
  int32_t stage_box[AS_MAX_P * 3 * 4], civ_shown[AS_MAX_P], canvas[2];
  int32_t checked, floating, worst_gap_um;
} WD;
static struct { int32_t checked, over_px, clear, min_px_w; } HC;
static struct { int32_t checked, over_px, clear; } LC; /* the lifted hand against the cities (lift_check) */
float LY_LIFT_Z = 0.7f, LY_LIFT_S = 1.0f;
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float k, float dt) { return 1.0f - expf(-k * dt); }

cw_vec2 as_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(AV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

static cw_node box_node(cw_node parent, const char *name, t3_vec3 at, t3_vec3 half, uint32_t rgb, float rough, bool cast) {
  as_gb *b = as_gb_new();
  as_gb_box(b, v3(0, 0, 0), half, 0, 0xffffff);
  t3_geometry *g = as_gb_geometry(b);
  as_gb_free(b);
  t3_material *m = as_flat_material(rgb, rough, 0);
  cw_node n = as_mesh_node(parent, name, g, &m, 1, cast);
  t3_release(g), t3_release(m);
  cw_node3d_set_position(n, at);
  return n;
}

static const t3_quat FLAT = { 0, 0, 0, 1 };
static t3_quat tilt(float a) { return t3_quat_from_axis_angle(v3(1, 0, 0), a); }
static t3_quat face_down(void) { return t3_quat_from_axis_angle(v3(0, 0, 1), 3.14159265f); }

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  as_paint_face(face, px);
}

/* coins stand in stacks of six beside the wonder, on its inner side (in front of it in a quarter) */
static t3_vec3 coin_at(int seat, int i) {
  t3_vec3 w = ly_wonder(seat);
  int stack = i / 6, h = i % 6;
  float side = ly_west(seat) ? 1.0f : -1.0f, k = ly_s(seat);
  if (LY_F[seat].wide) /* beside the plinth, between it and the city (the seat's panel covers the corner below) */
    return v3(w.x + (1.62f + 0.34f * (float)(stack % 2)) * k, (0.03f + 0.05f * (float)h) * k, w.z + (-0.25f + 0.36f * (float)(stack / 2)) * k);
  return v3(w.x + side * (0.2f + 0.36f * (float)(stack % 2)) * k, (0.03f + 0.05f * (float)h) * k, w.z + (1.75f + 0.36f * (float)(stack / 2)) * k);
}

void as_view_init(cw_tree *tree, cw_node world, cw_node cam, as_game *g) {
  memset(&AV, 0, sizeof AV);
  AV.tree = tree, AV.world = world, AV.cam = cam, AV.g = g;
  bk_cards_init(tree, paint, NULL);
  as_tips_init();
  as_sound_init();
  /* the table: dark walnut, a deep blue cloth on it, and each seat's quarter a cloth of its own */
  box_node(world, "Table", v3(0, -0.32f, 0.2f), v3(17, 0.3f, 10.5f), 0x512f20, 0.45f, false);
  box_node(world, "Cloth", v3(0, -0.012f, 0.0f), v3(13.6f, 0.01f, 7.7f), 0x405580, 0.97f, false);
  for (int p = 0; p < AS_MAX_P; p++) {
    uint32_t tint = as_mix(0x7889a5, as_city_rgb(p), 0.31f); /* mid-light mats: the table reads lit, the cream cards still stand off them */
    AV.seat_mat[p] = box_node(world, "SeatCloth", v3(0, -0.004f, 0), v3(LY_MAT_HW, 0.004f, LY_MAT_HD), tint, 0.97f, false);
  }
  AV.neutral_mat = box_node(world, "SeatCloth", v3(0, -0.004f, 0), v3(LY_MAT_HW, 0.004f, LY_MAT_HD), as_mix(0x7286a2, AS_NEUTRAL_RGB, 0.2f), 0.97f, false);
  show(AV.neutral_mat, false);
  /* cards: one node per card instance, worn faces painted once */
  for (int i = 0; i < AS_INSTANCES; i++) {
    AV.card[i] = bk_card_new(world, "Card", &(bk_card_desc){ .width = LY_CARD_W, .height = LY_CARD_H, .thickness = LY_CARD_T, .corner = 0.06f,
                                                            .front = as_type(i), .back = AS_FACE_BACK + (i < AS_DECK_N ? AS_DECK[i].age : 3),
                                                            .face_px = 300 });
    show(AV.card[i], false);
    AV.scale[i] = 1;
  }
  AV.ghost_card = bk_card_new(world, "GhostCard", &(bk_card_desc){ .width = LY_CARD_W, .height = LY_CARD_H, .thickness = LY_CARD_T,
                                                                   .corner = 0.06f, .front = 1, .back = AS_FACE_BACK + 1, .face_px = 300 });
  if (!bk_ghost_set(AV.ghost_card, 0.5f)) CW_FATAL("ashlar: the ghost card has no mesh");
  show(AV.ghost_card, false);
  for (int k = 0; k < 3; k++) {
    AV.plaque[k] = bk_card_new(world, "Plaque", &(bk_card_desc){ .width = LY_PLAQUE_W, .height = LY_PLAQUE_H, .thickness = 0.05f,
                                                                .corner = 0.1f, .front = AS_FACE_PLAQUE + k, .back = -1,
                                                                .edge = cw_hex(0x6a4a2aff), .face_px = 180 });
    AV.plaque_face[k] = AS_FACE_PLAQUE + k;
    AV.plaque_pose[k] = (bk_pose){ v3(ly_plaque(k).x, -1.0f, ly_plaque(k).z), tilt(0.55f) };
    show(AV.plaque[k], false);
  }
  /* wonders: a plinth per seat, and every city-state's three stages ready under it (shown by the seat's city-state) */
  t3_geometry *pg = as_plinth();
  t3_material *vc = as_vc_material(0.82f);
  /* the wonders' two materials: matte stone in its vertex colours, and bronze and gold where metal is */
  t3_material *wm[2] = { as_vc_material(0.86f), as_vc_material(0.5f) };
  wm[1]->metalness = 0.55f; /* bronze and gold: enough metal to read as metal, enough diffuse to stay lit with no sky to reflect */
  /* the models' faces wind outward (Blender): one-sided, so each face casts from its back and lit faces keep clear of
   * the striped self-shadowing a two-sided cast leaves on them */
  for (int i = 0; i < 2; i++) wm[i]->side = T3_FRONT_SIDE;
  t3_material *plan_m = plan_material(), *pm[2] = { plan_m, plan_m };
  cw_debug_field("ashlar.stage_box", WD.stage_box, CW_DBG_I32, AS_MAX_P * 3 * 4);
  cw_debug_field("ashlar.civ_shown", WD.civ_shown, CW_DBG_I32, AS_MAX_P);
  cw_debug_field("ashlar.canvas", WD.canvas, CW_DBG_I32, 2);
  cw_debug_i32("ashlar.stages_checked", &WD.checked);
  cw_debug_i32("ashlar.stages_floating", &WD.floating);
  cw_debug_i32("ashlar.stage_gap_um", &WD.worst_gap_um);
  cw_debug_i32("ashlar.hand_checked", &HC.checked);   /* frames the waiting hands were checked against the seat panels */
  cw_debug_i32("ashlar.hand_over_px", &HC.over_px);   /* the most any waiting card ran under a panel, canvas px */
  cw_debug_i32("ashlar.hand_clear", &HC.clear);       /* checked, and never under a panel */
  cw_debug_i32("ashlar.hand_px_w", &HC.min_px_w);     /* the narrowest waiting card on screen now, canvas px */
  cw_debug_i32("ashlar.lift_checked", &LC.checked);   /* frames of a choice the lifted hand was checked against the cities */
  cw_debug_i32("ashlar.lift_over_px", &LC.over_px);   /* the deepest a lifted card (or plaque) ran over a city card's band, canvas px */
  cw_debug_i32("ashlar.lift_clear", &LC.clear);       /* never over a band */
  for (int p = 0; p < AS_MAX_P; p++) {
    AV.plinth[p] = as_mesh_node(world, "Plinth", pg, &vc, 1, true);
    show(AV.plinth[p], false);
  }
  for (int c = 0; c < AS_CIVS; c++)
    for (int k = 0; k < 3; k++) {
      t3_geometry *sg = as_wonder_stage(c, k);
      for (int p = 0; p < AS_MAX_P; p++) {
        AV.stage[p][c][k] = as_mesh_node(world, "Stage", sg, wm, 2, true);
        show(AV.stage[p][c][k], false);
        /* the plan: the stages still to raise, faint, so the wonder's whole shape is there from the start */
        AV.plan[p][c][k] = as_mesh_node(world, "Plan", sg, pm, 2, false);
        if (!bk_ghost_set(AV.plan[p][c][k], PLAN_OPACITY)) CW_FATAL("ashlar: the wonder plan has no mesh");
        show(AV.plan[p][c][k], false);
      }
      AV.ghost_stage[c][k] = as_mesh_node(world, "GhostStage", sg, wm, 2, false);
      if (!bk_ghost_set(AV.ghost_stage[c][k], 0.42f)) CW_FATAL("ashlar: the ghost stage has no mesh");
      show(AV.ghost_stage[c][k], false);
      t3_release(sg);
    }
  t3_release(pg), t3_release(vc), t3_release(wm[0]), t3_release(wm[1]), t3_release(plan_m);
  /* coins: gold discs */
  as_gb *cb = as_gb_new();
  as_gb_cyl(cb, v3(0, -0.022f, 0), v3(0, 0.022f, 0), 0.15f, 20, 0xffffff);
  t3_geometry *cg = as_gb_geometry(cb);
  as_gb_free(cb);
  t3_material *gold = as_flat_material(0xf2c450, 0.4f, 0.25f);
  for (int p = 0; p < AS_MAX_P; p++)
    for (int i = 0; i < AS_COINS_SHOWN; i++) {
      AV.coin[p][i] = as_mesh_node(world, "Coin", cg, &gold, 1, true);
      show(AV.coin[p][i], false);
    }
  for (int i = 0; i < AS_FLYERS; i++) {
    AV.flyer[i] = as_mesh_node(world, "CoinFlyer", cg, &gold, 1, true);
    show(AV.flyer[i], false);
  }
  t3_release(cg), t3_release(gold);
  /* the cursor's mark: a bar under the choice, in the seat's colour */
  AV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, AV.marker);
  cw_node_set(AV.marker, "primitive", cw_val_enum("BOX"));
  cw_node_set(AV.marker, "size", cw_val_vec3(1.3f, 0.05f, 0.1f));
  cw_node_set(AV.marker, "roughness", cw_val_float(0.4f));
  cw_node_set(AV.marker, "cast_shadow", cw_val_bool(false));
  cw_node3d_set_position(AV.marker, v3(0, -5, 0));
  bk_deltas_init(&AV.deltas);
}

void as_view_start(void) {
  const as_state *s = as_game_state(AV.g);
  ly_arrange(s, as_game_near_seat(AV.g));
  for (int i = 0; i < AS_INSTANCES; i++) AV.vis[i] = 0, AV.place[i] = -1, AV.travel[i] = 0, show(AV.card[i], false);
  show(AV.neutral_mat, false);
  for (int p = 0; p < AS_MAX_P; p++) {
    bool in = p < s->players;
    float k = in ? ly_s(p) : 1;
    show(AV.plinth[p], in);
    if (in) {
      t3_vec3 w = ly_wonder(p), m = ly_mat(p);
      cw_node3d_set_position(AV.plinth[p], v3(w.x, 0.18f * k, w.z));
      cw_node3d_set_scale(AV.plinth[p], v3(k, k, k));
      for (int c = 0; c < AS_CIVS; c++)
        for (int j = 0; j < 3; j++) {
          cw_node3d_set_position(AV.plan[p][c][j], v3(w.x, 0.18f * k, w.z));
          cw_node3d_set_scale(AV.plan[p][c][j], v3(k, k, k));
        }
      for (int i = 0; i < AS_COINS_SHOWN; i++) cw_node3d_set_position(AV.coin[p][i], coin_at(p, i)), cw_node3d_set_scale(AV.coin[p][i], v3(k, k, k));
      bool nm = p == s->neutral;
      cw_node mat = nm ? AV.neutral_mat : AV.seat_mat[p];
      cw_node3d_set_position(mat, v3(m.x, -0.004f, m.z));
      cw_node3d_set_scale(mat, v3(ly_mat_hw(p) / LY_MAT_HW, 1, ly_mat_hd(p) / LY_MAT_HD));
      show(mat, true);
      if (nm) show(AV.seat_mat[p], false);
    } else show(AV.seat_mat[p], false);
    AV.stats.seat_scale[p] = in ? (int32_t)lroundf(k * 1000) : 0;
    for (int c = 0; c < AS_CIVS; c++)
      for (int k = 0; k < 3; k++) show(AV.stage[p][c][k], false), show(AV.plan[p][c][k], false);
    AV.stages_shown[p] = 0;
    for (int k = 0; k < 3; k++) AV.stage_t[p][k] = 0;
    bk_counter_init(&AV.coins[p], in ? s->p[p].coins : 0);
    bk_counter_init(&AV.points[p], in ? as_score(s, p).total : 0);
    AV.coin_shown[p] = in ? s->p[p].coins : 0;
  }
  for (int i = 0; i < AS_FLYERS; i++) AV.flyer_t[i] = -1, show(AV.flyer[i], false);
  AV.event[0] = 0;
  AV.event_seat = -1;
  AV.last_decisions = 0;
  AV.last_age = s->age;
  AV.last_hand_pick = s->pick;
  AV.banner_t = 0;
  AV.pass_t = 0;
  AV.snd_hover = AV.snd_turn = -1;
  AV.snd_over = false;
  AV.stats.seat_cover = 0;
}

/* ── where each card belongs now ── */
typedef struct card_place { bool shown; t3_vec3 pos; t3_quat rot; float scale; int code; bool up; } card_place;

/* A waiting hand's row keeps clear of the seat panels (tests/ashlar-gates.json, ashlar-hand-clear*): at four seats the
 * near seats' rows lie along the foot of the table, where the near panels stand, so each row fits between the panel on
 * its side and the middle of the table, smaller if it must be. The row's ends are found on screen (the panels are
 * canvas rectangles), at its near and far edges. Test switch ASHLAR_TEST_HAND_OLD=1 (the control): the old rows. */
typedef struct hand_row { float cx, step, scale; } hand_row;

static float screen_x(const cw_view3d *v, float x, float z) { return cw_camera3d_world_to_screen(v->camera, v->rect, v3(x, 0, z), NULL).x; }
/* the world x on depth z that shows at canvas x px (screen x grows with world x) */
static float world_x(const cw_view3d *v, float px, float z) {
  float lo = -30, hi = 30;
  for (int k = 0; k < 40; k++) {
    float m = (lo + hi) * 0.5f;
    if (screen_x(v, m, z) < px) lo = m;
    else hi = m;
  }
  return (lo + hi) * 0.5f;
}

static hand_row fit_hand(const as_state *s, int p, int n, const cw_view3d *v) {
  t3_vec3 a = ly_hand(p, 0, n), b = ly_hand(p, n - 1, n);
  hand_row r = { (a.x + b.x) * 0.5f, n > 1 ? (b.x - a.x) / (float)(n - 1) : 0, ly_hand_scale(p) };
  const char *old = cw_test_env("ASHLAR_TEST_HAND_OLD");
  if (!v || n < 1 || (old && *old == '1')) return r;
  float hw = LY_CARD_W * 0.5f * r.scale, hd = LY_CARD_H * 0.5f * r.scale, z = a.z;
  cw_vec2 sz = { v->rect.w, v->rect.h };
  float y0 = cw_camera3d_world_to_screen(v->camera, v->rect, v3(r.cx, 0, z - hd), NULL).y;
  float y1 = cw_camera3d_world_to_screen(v->camera, v->rect, v3(r.cx, 0, z + hd), NULL).y;
  float lpx = -1e9f, rpx = 1e9f, margin = sz.y * 0.008f;
  for (int q = 0; q < s->players; q++) {
    cw_rect pr = as_hud_panel_rect(q, sz);
    pr.x += v->rect.x, pr.y += v->rect.y;
    if (pr.y > fmaxf(y0, y1) + margin || pr.y + pr.h < fminf(y0, y1) - margin) continue;
    if (pr.x + pr.w * 0.5f < v->rect.x + sz.x * 0.5f) lpx = fmaxf(lpx, pr.x + pr.w + margin);
    else rpx = fminf(rpx, pr.x - margin);
  }
  float lo = -1e9f, hi = 1e9f;
  if (lpx > -1e8f) lo = fmaxf(world_x(v, lpx, z - hd), world_x(v, lpx, z + hd));
  if (rpx < 1e8f) hi = fminf(world_x(v, rpx, z - hd), world_x(v, rpx, z + hd));
  /* and on its own side of the table's middle (the other near seat's row is across it) */
  if (!LY_F[p].wide && lpx > -1e8f && rpx < 1e8f) {
    if (ly_west(p)) hi = fminf(hi, -0.06f);
    else lo = fmaxf(lo, 0.06f);
  }
  float width = r.step * (float)(n - 1) + 2 * hw;
  if (lo > -1e8f && hi < 1e8f && width > hi - lo) {
    float f = (hi - lo) / width;
    r.step *= f, r.scale *= f, width = hi - lo;
  }
  if (lo > -1e8f && r.cx - width * 0.5f < lo) r.cx = lo + width * 0.5f;
  if (hi < 1e8f && r.cx + width * 0.5f > hi) r.cx = hi - width * 0.5f;
  return r;
}

/* how far a waiting card at (pos, scale) runs under any seat panel, canvas px (the most of its corners' depth inside) */
static float under_panels(const as_state *s, const cw_view3d *v, t3_vec3 pos, float scale) {
  float hw = LY_CARD_W * 0.5f * scale, hd = LY_CARD_H * 0.5f * scale, worst = 0;
  cw_vec2 sz = { v->rect.w, v->rect.h };
  float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
  for (int k = 0; k < 4; k++) {
    cw_vec2 c = cw_camera3d_world_to_screen(v->camera, v->rect, v3(pos.x + (k & 1 ? hw : -hw), 0, pos.z + (k & 2 ? hd : -hd)), NULL);
    minx = fminf(minx, c.x), maxx = fmaxf(maxx, c.x), miny = fminf(miny, c.y), maxy = fmaxf(maxy, c.y);
  }
  HC.min_px_w = HC.min_px_w ? (int32_t)fminf((float)HC.min_px_w, maxx - minx) : (int32_t)(maxx - minx);
  for (int q = 0; q < s->players; q++) {
    cw_rect pr = as_hud_panel_rect(q, sz);
    pr.x += v->rect.x, pr.y += v->rect.y;
    float ox = fminf(maxx, pr.x + pr.w) - fmaxf(minx, pr.x), oy = fminf(maxy, pr.y + pr.h) - fmaxf(miny, pr.y);
    if (ox > 0 && oy > 0) worst = fmaxf(worst, ox);
  }
  return worst;
}

/* The lifted hand keeps clear of the built cards' bands, the part of a city card that shows its icon
 * (tests/ashlar-gates.json, ashlar-lift-clear): each frame of a pick the lifted cards' screen boxes (where they come to
 * rest) are measured against every city card's band, and the deepest overlap (canvas px) is kept. Test switch
 * ASHLAR_TEST_LIFT_OLD=1 (the control): the hand lifted where it always was. */
static void box_of(const cw_view3d *v, t3_vec3 c, t3_quat q, float hw, float hd, float *b) {
  b[0] = b[1] = 1e9f, b[2] = b[3] = -1e9f;
  for (int k = 0; k < 4; k++) {
    t3_vec3 l = v3(k & 1 ? hw : -hw, 0, k & 2 ? hd : -hd);
    /* the local corner turned by q (q v q*) */
    t3_vec3 u = v3(q.x, q.y, q.z), t = v3(2 * (u.y * l.z - u.z * l.y), 2 * (u.z * l.x - u.x * l.z), 2 * (u.x * l.y - u.y * l.x));
    t3_vec3 w = v3(c.x + l.x + q.w * t.x + (u.y * t.z - u.z * t.y), c.y + l.y + q.w * t.y + (u.z * t.x - u.x * t.z),
                   c.z + l.z + q.w * t.z + (u.x * t.y - u.y * t.x));
    cw_vec2 p = cw_camera3d_world_to_screen(v->camera, v->rect, w, NULL);
    b[0] = fminf(b[0], p.x), b[1] = fminf(b[1], p.y), b[2] = fmaxf(b[2], p.x), b[3] = fmaxf(b[3], p.y);
  }
}
static void lift_check(const as_state *s, const card_place *out, const cw_view3d *v) {
  if (bk_match_over(AV.g->match) || s->phase != AS_PH_PICK) return;
  float up[AS_INSTANCES][4];
  int n = 0;
  for (int i = 0; i < AS_INSTANCES; i++)
    if (out[i].shown && out[i].code >= 4000 && out[i].code < 5000)
      box_of(v, out[i].pos, out[i].rot, LY_CARD_W * 0.5f * out[i].scale, LY_CARD_H * 0.5f * out[i].scale, up[n++]);
  if (!n) return;
  float worst = 0;
  for (int i = 0; i < AS_INSTANCES; i++) {
    if (!out[i].shown || out[i].code < 1000 || out[i].code >= 2000) continue;
    float sc = out[i].scale, b[4];
    /* the band: the card's top LY_STRIP of its depth, the part a city column shows */
    box_of(v, v3(out[i].pos.x, out[i].pos.y, out[i].pos.z - LY_CARD_H * 0.5f * sc + LY_STRIP * 0.5f * sc), FLAT, LY_CARD_W * 0.5f * sc,
           LY_STRIP * 0.5f * sc, b);
    for (int k = 0; k < n; k++) {
      float ox = fminf(b[2], up[k][2]) - fmaxf(b[0], up[k][0]), oy = fminf(b[3], up[k][3]) - fmaxf(b[1], up[k][1]);
      if (ox > 2 && oy > 0) worst = fmaxf(worst, oy);
    }
  }
  LC.checked++;
  LC.over_px = (int32_t)fmaxf((float)LC.over_px, ceilf(worst));
  LC.clear = LC.over_px == 0;
}

/* where the lifted hand goes for this choice: the depth (and, if it must, the smaller size) at which its cards cover the
 * least of the built cards' bands, none where it can; chosen once as each choice begins, so the hand never wanders */
static void choose_lift(const as_state *s) {
  static int key = -1;
  const char *e = cw_test_env("ASHLAR_TEST_LIFT_OLD");
  if (e && *e == '1') {
    LY_LIFT_Z = 0.7f, LY_LIFT_S = 1.0f;
    return;
  }
  int turn = bk_match_over(AV.g->match) ? -1 : bk_match_turn(AV.g->match);
  if (turn < 0 || s->phase != AS_PH_PICK) return;
  int k = ((s->age * 16 + s->pick) * 8 + turn) * 8 + s->players;
  cw_view3d v;
  if (k == key || cw_canvas_views3d(AV.tree, &v, 1) != 1 || v.rect.w <= 0) return;
  key = k;
  /* every built card's band on screen */
  static float band[AS_INSTANCES][4];
  int nb = 0;
  for (int p = 0; p < s->players; p++) {
    const as_player *pl = &s->p[p];
    int per[AS_KINDS] = { 0 }, of[AS_KINDS] = { 0 };
    for (int i = 0; i < pl->city_n; i++) of[AS_CARDS[as_type(pl->city[i])].kind]++;
    for (int i = 0; i < pl->city_n && nb < AS_INSTANCES; i++) {
      int kd = AS_CARDS[as_type(pl->city[i])].kind;
      t3_vec3 c = ly_city(p, kd, per[kd], of[kd]);
      per[kd]++;
      float sc = ly_city_scale(p);
      box_of(&v, v3(c.x, c.y, c.z - LY_CARD_H * 0.5f * sc + LY_STRIP * 0.5f * sc), FLAT, LY_CARD_W * 0.5f * sc, LY_STRIP * 0.5f * sc, band[nb++]);
    }
  }
  int n = s->p[as_decider(s)].hand_n;
  static const float SIZES[] = { 1.0f, 0.92f, 0.84f, 0.76f, 0.68f };
  float best = 1e30f, bz = 0.45f, bs = 1.0f;
  for (int si = 0; si < 5 && best > 0; si++)
    for (int zi = 0; zi <= 16; zi++) {
      /* depths from the middle out: 0.45 first, then a step nearer and a step farther in turn */
      float z = 0.45f + (zi % 2 ? 1.0f : -1.0f) * 0.15f * (float)((zi + 1) / 2);
      float w = LY_BIG_W * SIZES[si], step = w + 0.12f, area = 0;
      for (int i = 0; i < n; i++) {
        float b[4], h[4], x = ((float)i - (float)(n - 1) * 0.5f) * step;
        box_of(&v, v3(x, 3.0f, z), tilt(0.58f), w * 0.5f, w * LY_CARD_H / LY_CARD_W * 0.5f, b);
        /* and raised under the cursor (place_cards) */
        box_of(&v, v3(x, 3.3f, z - 0.25f), tilt(0.58f), w * 0.53f, w * 1.06f * LY_CARD_H / LY_CARD_W * 0.5f, h);
        b[0] = fminf(b[0], h[0]), b[1] = fminf(b[1], h[1]), b[2] = fmaxf(b[2], h[2]), b[3] = fmaxf(b[3], h[3]);
        for (int j = 0; j < nb; j++) {
          float ox = fminf(b[2], band[j][2]) - fmaxf(b[0], band[j][0]), oy = fminf(b[3], band[j][3]) - fmaxf(b[1], band[j][1]);
          if (ox > -1 && oy > -3) area += (ox + 2) * (oy + 4); /* a few px of margin: the cards ease in, and a raised one leans */
        }
      }
      if (area < best - 0.5f) best = area, bz = z, bs = SIZES[si];
      if (best <= 0) break;
    }
  if (bz != LY_LIFT_Z || bs != LY_LIFT_S) {
    LY_LIFT_Z = bz, LY_LIFT_S = bs;
    as_game_move_targets(AV.g);
  }
}

static void place_cards(const as_state *s, card_place *out) {
  memset(out, 0, sizeof(card_place) * AS_INSTANCES);
  choose_lift(s);
  int turn = bk_match_over(AV.g->match) ? -1 : bk_match_turn(AV.g->match);
  int hover = turn >= 0 ? bk_select_target(AV.g->sel, turn) : -1;
  cw_view3d v3d;
  const cw_view3d *view = cw_canvas_views3d(AV.tree, &v3d, 1) == 1 && v3d.rect.w > 0 ? &v3d : NULL;
  HC.min_px_w = 0;
  float over = 0;
  for (int p = 0; p < s->players; p++) {
    const as_player *pl = &s->p[p];
    hand_row row = fit_hand(s, p, pl->hand_n, view);
    /* the city: a column per kind, oldest at the top */
    int per_kind[AS_KINDS] = { 0 }, of_kind[AS_KINDS] = { 0 };
    for (int i = 0; i < pl->city_n; i++) of_kind[AS_CARDS[as_type(pl->city[i])].kind]++;
    for (int i = 0; i < pl->city_n; i++) {
      int inst = pl->city[i], k = AS_CARDS[as_type(inst)].kind;
      out[inst] = (card_place){ true, ly_city(p, k, per_kind[k], of_kind[k]), FLAT, ly_city_scale(p), 1000 + p * 100 + k * 10 + per_kind[k], true };
      per_kind[k]++;
    }
    /* cards set under the wonder: their tops peek out from under the plinth's front */
    for (int k = 0; k < pl->stages; k++) {
      t3_vec3 w = ly_wonder(p);
      float sk = ly_s(p);
      out[pl->stage_card[k]] = (card_place){ true, v3(w.x + (-0.9f + 0.9f * (float)k) * sk, 0.02f, w.z + (ly_far(p) ? 1.0f : -1.0f) * sk), face_down(), 0.85f * sk, 2000 + p * 10 + k, false };
    }
    /* the hand: lifted toward the camera for the seat choosing, else a row in its quarter */
    for (int i = 0; i < pl->hand_n; i++) {
      int inst = pl->hand[i];
      if (p == turn && (s->phase == AS_PH_PICK || s->phase == AS_PH_ACT)) {
        if (s->phase == AS_PH_ACT && i == s->slot) {
          out[inst] = (card_place){ true, ly_chosen(), tilt(0.58f), ly_big_w() / LY_CARD_W * 1.08f, 3000 + p, true };
          continue;
        }
        float sc = ly_big_w() / LY_CARD_W;
        t3_vec3 at = ly_lifted(i, pl->hand_n);
        if (s->phase == AS_PH_ACT) at = ly_backed(i - (i > s->slot), pl->hand_n - 1), sc *= 0.72f; /* the rest of the hand drops back */
        else if (hover == LY_T_HAND0 + i) at.y += 0.3f, at.z -= 0.25f, sc *= 1.06f;
        out[inst] = (card_place){ true, at, tilt(0.58f), sc, 4000 + p * 10 + i, true };
      } else {
        t3_vec3 at = ly_hand(p, i, pl->hand_n);
        at.x = row.cx + ((float)i - (float)(pl->hand_n - 1) * 0.5f) * row.step;
        out[inst] = (card_place){ true, at, FLAT, row.scale, 5000 + p * 10 + i, true };
        if (view) over = fmaxf(over, under_panels(s, view, at, row.scale));
      }
    }
  }
  if (view) {
    HC.checked++;
    HC.over_px = (int32_t)fmaxf((float)HC.over_px, ceilf(over));
    HC.clear = HC.checked > 0 && HC.over_px == 0;
    lift_check(s, out, view);
  }
  for (int k = 0; k < s->discard_n; k++) out[s->discard[k]] = (card_place){ true, ly_discard(k), FLAT, 1.0f, 6000 + k, true };
}

/* coins in flight: from one seat's stack to another's (or from the bank in the middle) */
static void fly_coins(t3_vec3 from, int to_seat, int n) {
  for (int k = 0; k < n; k++)
    for (int i = 0; i < AS_FLYERS; i++)
      if (AV.flyer_t[i] < 0) {
        AV.flyer_from[i] = from;
        AV.flyer_to_seat[i] = (int8_t)to_seat;
        AV.flyer_t[i] = -0.12f * (float)k - 0.001f; /* staggered: each waits its turn (below zero; -1 and less is idle) */
        show(AV.flyer[i], false);
        AV.stats.coins_flown++;
        break;
      }
}

static t3_vec3 stack_top(int seat) {
  int n = AV.coin_shown[seat];
  if (n > AS_COINS_SHOWN) n = AS_COINS_SHOWN;
  return coin_at(seat, n > 0 ? n - 1 : 0);
}

/* what happened since the last frame: words, sounds, coins, banners */
static void follow_events(const as_state *s) {
  if (s->decisions != AV.last_decisions) {
    if (s->decisions > AV.last_decisions && s->last_seat >= 0) {
      as_event_words(s, AV.event, sizeof AV.event);
      AV.event_seat = s->last_seat;
      AV.event_age = 0;
      int p = s->last_seat;
      if (s->last_kind == AS_MV_SELL) as_sound_play(AS_SND_SELL, 0.6f, 1), fly_coins(v3(0, 0.3f, -3.0f), p, 3);
      else if (s->last_kind == AS_MV_STAGE) as_sound_play(AS_SND_CONFIRM, 0.4f, 0.9f);
      else as_sound_play(AS_SND_LIFT, 0.4f, 1);
      if (s->last_pay_l > 0) fly_coins(stack_top(p), as_left(s, p), s->last_pay_l);
      if (s->last_pay_r > 0) fly_coins(stack_top(p), as_right(s, p), s->last_pay_r);
      if (s->last_pay_l + s->last_pay_r > 0) as_sound_play(AS_SND_COIN, 0.45f, 1);
      if (s->last_kind == AS_MV_BUILD && s->last_gain > 0) fly_coins(v3(0, 0.3f, -3.0f), p, s->last_gain > 6 ? 6 : s->last_gain);
      if (s->last_kind == AS_MV_STAGE && s->last_gain > 0) fly_coins(v3(0, 0.3f, -3.0f), p, s->last_gain > 6 ? 6 : s->last_gain);
    }
    AV.last_decisions = s->decisions;
  }
  if (s->age != AV.last_age || s->phase == AS_PH_OVER) {
    if (AV.last_age >= 1 && (s->age > AV.last_age || (s->phase == AS_PH_OVER && AV.banner_age != AV.last_age))) {
      AV.banner_age = AV.last_age;
      AV.banner_t = 5.0f;
      AV.stats.battles_shown++;
      as_sound_play(AS_SND_BATTLE, 0.6f, 1);
      for (int p = 0; p < s->players; p++) {
        int got = s->p[p].battle[AV.banner_age - 1][0] + s->p[p].battle[AV.banner_age - 1][1];
        if (got) bk_deltas_add(&AV.deltas, as_hud_panel_point(p), got, as_rgb(as_city_rgb(p), 1));
        if (s->p[p].battle[AV.banner_age - 1][0] < 0 || s->p[p].battle[AV.banner_age - 1][1] < 0) cw_input_rumble(p, 0.35f, 0.1f, 180);
      }
      if (s->phase != AS_PH_OVER) as_sound_play(AS_SND_AGE, 0.5f, 1), AV.stats.age_banners++;
    }
    AV.last_age = s->age;
  }
  if (s->pick != AV.last_hand_pick) {
    if (s->pick > AV.last_hand_pick && s->phase == AS_PH_PICK) as_sound_play(AS_SND_PASS, 0.35f, 1), AV.pass_t = 1.0f;
    AV.last_hand_pick = s->pick;
  }
}

void as_view_update(float dt) {
  const as_state *s = as_game_state(AV.g);
  follow_events(s);
  AV.event_age += dt;
  if (AV.banner_t > 0) AV.banner_t -= dt;
  if (AV.pass_t > 0) AV.pass_t -= dt;
  int turn = bk_match_over(AV.g->match) ? -1 : bk_match_turn(AV.g->match);
  bool person = turn >= 0 && !as_game_is_cpu(AV.g, turn) && !AV.g->help_open;
  int hover = turn >= 0 ? bk_select_target(AV.g->sel, turn) : -1;
  /* sounds that follow the cursor, the turn and the end */
  if (turn != AV.snd_turn) {
    if (person) as_sound_play(AS_SND_TURN, 0.35f, 1);
    AV.snd_turn = turn, AV.snd_hover = hover;
  } else if (hover != AV.snd_hover) {
    if (hover >= 0 && AV.snd_hover >= 0) as_sound_play(AS_SND_PICK, 0.3f, hover >= LY_T_BUILD ? 1.15f : 1.0f);
    AV.snd_hover = hover;
  }
  if (bk_match_over(AV.g->match) && !AV.snd_over) as_sound_play(AS_SND_END, 0.55f, 1), AV.snd_over = true;
  /* cards */
  card_place pl[AS_INSTANCES];
  place_cards(s, pl);
  int age_back = s->age < 1 ? 1 : s->age;
  for (int i = 0; i < AS_INSTANCES; i++) {
    if (!pl[i].shown) {
      if (AV.vis[i]) show(AV.card[i], false), AV.vis[i] = 0;
      continue;
    }
    if (!AV.vis[i]) { /* dealt: it comes off the deck in the middle */
      AV.pose[i] = (bk_pose){ v3(0, 0.4f + 0.01f * (float)(i % 30), -3.0f), face_down() };
      AV.scale[i] = 1;
      AV.vis[i] = 1;
      show(AV.card[i], true);
      cw_node_set(AV.card[i], "visible", cw_val_bool(true));
      (void)age_back;
    }
    bk_pose to = { pl[i].pos, pl[i].rot };
    float dx = to.pos.x - AV.pose[i].pos.x, dz = to.pos.z - AV.pose[i].pos.z, dist = sqrtf(dx * dx + dz * dz);
    if (dist > 0.6f) to.pos.y += clampf(dist * 0.18f, 0, 1.4f); /* an arc over the table: a card in flight */
    if (pl[i].code != AV.place[i]) {
      if (AV.place[i] >= 0 && (pl[i].code / 1000 == 1 || pl[i].code / 1000 == 6)) AV.travel[i] = 1.0f; /* a card on its way to a city or the pile */
      AV.place[i] = (int16_t)pl[i].code;
    }
    AV.pose[i] = bk_pose_approach(AV.pose[i], to, 7.0f, dt);
    AV.scale[i] += (pl[i].scale - AV.scale[i]) * ease(9.0f, dt);
    if (AV.travel[i] > 0) {
      float ex = pl[i].pos.x - AV.pose[i].pos.x, ez = pl[i].pos.z - AV.pose[i].pos.z, ey = pl[i].pos.y - AV.pose[i].pos.y;
      if (ex * ex + ez * ez + ey * ey < 0.02f) {
        AV.travel[i] = 0;
        AV.stats.cards_landed++;
        as_sound_play(AS_SND_CARD, 0.5f, 0.95f + 0.1f * (float)(i % 3) / 3.0f);
      }
    }
    cw_node3d_set_position(AV.card[i], AV.pose[i].pos);
    cw_node3d_set_quaternion(AV.card[i], AV.pose[i].rot);
    cw_node3d_set_scale(AV.card[i], v3(AV.scale[i], AV.scale[i], AV.scale[i]));
  }
  /* the plaques: up while the seat to move chooses what to do with its card */
  bool acting = turn >= 0 && s->phase == AS_PH_ACT;
  for (int k = 0; k < 3; k++) {
    bool on = acting && AV.g->tmove[LY_T_BUILD + k] != BK_MOVE_NONE;
    int face = (on ? AS_FACE_PLAQUE : AS_FACE_PLAQUE_DIM) + k;
    if (face != AV.plaque_face[k]) bk_card_set_front(AV.plaque[k], face), AV.plaque_face[k] = face;
    t3_vec3 at = ly_plaque(k);
    if (!acting) at.y = -1.0f;
    else if (hover == LY_T_BUILD + k) at.y += 0.22f, at.z -= 0.12f;
    AV.plaque_pose[k] = bk_pose_approach(AV.plaque_pose[k], (bk_pose){ at, tilt(0.55f) }, 9.0f, dt);
    show(AV.plaque[k], AV.plaque_pose[k].pos.y > -0.2f);
    cw_node3d_set_position(AV.plaque[k], AV.plaque_pose[k].pos);
    cw_node3d_set_quaternion(AV.plaque[k], AV.plaque_pose[k].rot);
  }
  /* wonders: a stage drops onto the one under it and settles */
  const char *e_stages = cw_test_env("ASHLAR_SHOW_STAGES"), *e_civs = cw_test_env("ASHLAR_SHOW_CIVS"), *e_lift = cw_test_env("ASHLAR_TEST_LIFT");
  const char *e_solid = cw_test_env("ASHLAR_TEST_PLAN_SOLID"), *e_noplan = cw_test_env("ASHLAR_TEST_NO_PLAN");
  const char *e_only = cw_test_env("ASHLAR_TEST_PLAN_ONLY");
  int plan_only = e_only && *e_only ? atoi(e_only) : -1;
  int force_stages = e_stages && *e_stages ? atoi(e_stages) : -1;
  bool solid = e_solid && *e_solid == '1', noplan = e_noplan && *e_noplan == '1';
  float lift = e_lift && *e_lift ? (float)atof(e_lift) : 0;
  WD.checked = WD.floating = WD.worst_gap_um = 0;
  /* the picture's camera and rectangle as the pipeline draws them (outside a 2D pass there is no canvas size) */
  cw_view3d v3d;
  bool have_view = cw_canvas_views3d(AV.tree, &v3d, 1) == 1;
  for (int p = 0; p < AS_MAX_P; p++) WD.civ_shown[p] = -1;
  for (int p = 0; p < s->players; p++) {
    const as_player *pp = &s->p[p];
    if (pp->civ < 0) continue;
    int civ = e_civs && (int)strlen(e_civs) > p && e_civs[p] >= '0' && e_civs[p] <= '6' ? e_civs[p] - '0' : pp->civ;
    int built = force_stages >= 0 ? (force_stages > 3 ? 3 : force_stages) : pp->stages;
    WD.civ_shown[p] = civ;
    if (e_civs && *e_civs) /* a test's view: only the city-state asked for shows on this plinth */
      for (int c2 = 0; c2 < 7; c2++)
        for (int k = 0; k < 3 && c2 != civ; k++) show(AV.stage[p][c2][k], false), show(AV.plan[p][c2][k], false);
    if (force_stages >= 0) AV.stages_shown[p] = (int8_t)built;
    for (int k = 0; k < built && force_stages >= 0; k++) AV.stage_t[p][k] = 1;
    while (AV.stages_shown[p] < built) AV.stage_t[p][AV.stages_shown[p]++] = 0.0001f;
    bool hover_stage = person && s->cur == p && s->phase == AS_PH_ACT && hover == LY_T_STAGE;
    float under = 0; /* the top of what the next stage stands on: the plinth, then each stage raised */
    float under_y = 0;
    for (int k = 0; k < 3; k++) {
      cw_node n = AV.stage[p][civ][k];
      bool on = k < AV.stages_shown[p] || solid;
      show(AV.plan[p][civ][k], !on && !noplan && (plan_only < 0 || k == plan_only) && !(hover_stage && k == pp->stages));
      show(n, on);
      { /* the stage's box on the canvas (raised or planned) */
        float ws = ly_s(p); /* the seat's table scale */
        t3_vec3 base = v3(ly_wonder(p).x, 0.18f * ws, ly_wonder(p).z);
        float lo = as_wonder_stage_low(civ, k) * ws, hi = as_wonder_stage_top(civ, k) * ws;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        t3_geometry *sg = as_wonder_stage(civ, k);
        t3_box3 bb = sg->bounding_box;
        t3_release(sg);
        for (int q = 0; q < 8; q++) {
          t3_vec3 w = v3(base.x + (q & 1 ? bb.max.x : bb.min.x) * ws, base.y + (q & 2 ? hi : lo), base.z + (q & 4 ? bb.max.z : bb.min.z) * ws);
          cw_vec2 sp = have_view ? cw_camera3d_world_to_screen(v3d.camera, v3d.rect, w, NULL) : (cw_vec2){ 0, 0 };
          x0 = fminf(x0, sp.x), y0 = fminf(y0, sp.y), x1 = fmaxf(x1, sp.x), y1 = fmaxf(y1, sp.y);
        }
        int32_t *bx = WD.stage_box + (p * 3 + k) * 4;
        bx[0] = (int32_t)floorf(x0), bx[1] = (int32_t)floorf(y0), bx[2] = (int32_t)ceilf(x1), bx[3] = (int32_t)ceilf(y1);
      }
      if (!on) continue;
      float t = AV.stage_t[p][k];
      float wk = ly_s(p);
      t3_vec3 base = v3(ly_wonder(p).x, 0.18f * wk, ly_wonder(p).z);
      float y = 0, sq = 1;
      if (t > 0 && t < 1) {
        float fall = 0.42f; /* seconds falling, then a settle */
        float tt = t * 1.0f;
        if (tt < fall) { float u = tt / fall; y = 1.8f * (1 - u * u); }
        else { float u = (tt - fall) / (1 - fall); sq = 1 - 0.07f * sinf(u * 3.14159f) * (1 - u); }
        bool was_falling = tt < fall;
        AV.stage_t[p][k] += dt;
        if (was_falling && AV.stage_t[p][k] >= fall) {
          as_sound_play(AS_SND_STONE, 0.7f, 1.0f - 0.06f * (float)k);
          cw_input_rumble(p, 0.6f, 0.2f, 220); /* a stage lands: the pad rumbles, the camera stays still */
          AV.stats.stages_landed++;
        }
        if (AV.stage_t[p][k] >= 1) AV.stage_t[p][k] = 1;
      }
      cw_node3d_set_position(n, v3(base.x, base.y + (y + lift) * wk, base.z));
      cw_node3d_set_scale(n, v3(wk * (1 + (1 - sq) * 0.5f), wk * sq, wk * (1 + (1 - sq) * 0.5f)));
      if (AV.stage_t[p][k] >= 1 && !solid) { /* settled: its lowest point against the top of what it stands on */
        float low = base.y + lift * wk + as_wonder_stage_low(civ, k) * wk, support = k == 0 ? base.y : under_y + under * wk;
        int32_t gap = (int32_t)lroundf((low - support) * 1e6f);
        WD.checked++;
        WD.floating += gap > 5000; /* above a two-hundredth of a unit: floating */
        if (gap > WD.worst_gap_um) WD.worst_gap_um = gap;
        under = as_wonder_stage_top(civ, k), under_y = base.y + lift * wk;
      }
    }
  }
  if (have_view) WD.canvas[0] = (int32_t)lroundf(v3d.rect.w), WD.canvas[1] = (int32_t)lroundf(v3d.rect.h);
  /* coins on the table follow the counted number */
  for (int p = 0; p < s->players; p++) {
    int want = s->p[p].coins;
    /* coins still flying to this seat are not on its stack yet */
    for (int i = 0; i < AS_FLYERS; i++)
      if (AV.flyer_t[i] > -1 && AV.flyer_to_seat[i] == p) want--;
    if (want < 0) want = 0;
    AV.coin_shown[p] = want;
    for (int i = 0; i < AS_COINS_SHOWN; i++) show(AV.coin[p][i], i < want);
    bk_counter_set(&AV.coins[p], s->p[p].coins);
    int pts = as_score(s, p).total;
    if (pts != AV.points[p].target) {
      int d = pts - AV.points[p].target;
      bk_counter_set(&AV.points[p], pts);
      if (d != 0 && AV.banner_t <= 0) bk_deltas_add(&AV.deltas, as_hud_panel_point(p), d, as_rgb(as_city_rgb(p), 1));
    }
    bk_counter_update(&AV.coins[p], dt);
    bk_counter_update(&AV.points[p], dt);
  }
  for (int i = 0; i < AS_FLYERS; i++) {
    if (AV.flyer_t[i] <= -1) continue;
    AV.flyer_t[i] += dt * 1.8f;
    if (AV.flyer_t[i] < 0) { show(AV.flyer[i], false); continue; }
    int to = AV.flyer_to_seat[i];
    t3_vec3 a = AV.flyer_from[i], b = stack_top(to);
    float u = clampf(AV.flyer_t[i], 0, 1);
    t3_vec3 p = v3(a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u + 1.2f * sinf(u * 3.14159f), a.z + (b.z - a.z) * u);
    show(AV.flyer[i], true);
    cw_node3d_set_position(AV.flyer[i], p);
    if (AV.flyer_t[i] >= 1) {
      AV.flyer_t[i] = -1;
      show(AV.flyer[i], false);
      as_sound_play(AS_SND_COIN, 0.25f, 1.1f);
    }
  }
  /* the ghost of what the choice under a person's cursor would do */
  bool ghost_card = false;
  for (int c = 0; c < AS_CIVS; c++)
    for (int k = 0; k < 3; k++) show(AV.ghost_stage[c][k], false);
  if (person && s->phase == AS_PH_ACT && hover >= LY_T_BUILD && AV.g->tmove[hover] != BK_MOVE_NONE) {
    int city = s->cur; /* the city acting (the neutral city's, on its pick), the card from the decider's hand */
    const as_player *pp = &s->p[city];
    int card = as_type(s->p[turn].hand[s->slot]);
    cw_node3d_set_scale(AV.ghost_card, v3(1, 1, 1));
    if (hover == LY_T_BUILD) {
      int kind = AS_CARDS[card].kind, k = 0;
      for (int i = 0; i < pp->city_n; i++) k += AS_CARDS[as_type(pp->city[i])].kind == kind;
      bk_card_set_front(AV.ghost_card, card);
      cw_node3d_set_position(AV.ghost_card, ly_city(city, kind, k, k + 1));
      float gs = ly_city_scale(city);
      cw_node3d_set_scale(AV.ghost_card, v3(gs, gs, gs));
      cw_node3d_set_quaternion(AV.ghost_card, FLAT);
      ghost_card = true;
    } else if (hover == LY_T_STAGE && pp->stages < 3) {
      cw_node gs = AV.ghost_stage[pp->civ][pp->stages];
      float k = ly_s(city);
      cw_node3d_set_position(gs, v3(ly_wonder(city).x, 0.18f * k, ly_wonder(city).z));
      cw_node3d_set_scale(gs, v3(k, k, k));
      show(gs, true);
      AV.stats.ghost_shown++;
    } else if (hover == LY_T_SELL) {
      bk_card_set_front(AV.ghost_card, card);
      cw_node3d_set_position(AV.ghost_card, v3(ly_discard(s->discard_n).x, ly_discard(s->discard_n).y + 0.02f, ly_discard(s->discard_n).z));
      cw_node3d_set_quaternion(AV.ghost_card, FLAT);
      ghost_card = true;
    }
  }
  { /* the programs survey: every see-through piece on the table at once (ASHLAR_SHOW_ALL=1) */
    const char *all = cw_test_env("ASHLAR_SHOW_ALL");
    if (all && all[0] == '1') {
      bk_card_set_front(AV.ghost_card, C_PALACE);
      cw_node3d_set_position(AV.ghost_card, v3(0, 1.0f, -1.5f));
      ghost_card = true;
      show(AV.ghost_stage[0][0], true);
      cw_node3d_set_position(AV.ghost_stage[0][0], v3(0, 0.2f, 1.5f));
      for (int k = 0; k < 3; k++) show(AV.plaque[k], true), cw_node3d_set_position(AV.plaque[k], ly_plaque(k));
    }
  }
  if (ghost_card) AV.stats.ghost_shown++;
  show(AV.ghost_card, ghost_card);
  /* the cursor's mark */
  bool mark = turn >= 0 && hover >= 0 && !AV.g->help_open;
  show(AV.marker, mark);
  if (mark) {
    t3_vec3 at = as_target_pos(AV.g, hover);
    float bob = 0.04f * sinf((float)cw_time() * 2.2f);
    if (hover < AS_HAND) at.z += ly_big_h() * 0.5f * cosf(0.58f) * 1.06f + 0.05f, at.y += 0.3f - ly_big_h() * 0.5f * sinf(0.58f) - 0.12f;
    else at.z += LY_PLAQUE_H * 0.55f + 0.1f, at.y += 0.05f;
    cw_node3d_set_position(AV.marker, v3(at.x, at.y + bob, at.z));
    cw_color c = as_rgb(as_city_rgb(turn), 1);
    cw_node_set(AV.marker, "color", cw_val_color(c.r, c.g, c.b, 1));
    cw_node_set(AV.marker, "emissive", cw_val_color(c.r * 0.6f, c.g * 0.6f, c.b * 0.6f, 1));
  }
  /* sizes on screen (the legibility check reads them) */
  {
    cw_vec2 a = as_view_screen(ly_city(0, 0, 0, 1)), b = as_view_screen(ly_city(0, 1, 0, 1));
    AV.stats.small_px_w = (int32_t)lroundf(fabsf(b.x - a.x) * LY_CARD_W / LY_COL);
    AV.stats.seat_cover = (int32_t)lroundf(seat_cover() * 1000);
    cw_vec2 c = as_view_screen(ly_lifted(0, 7)), d = as_view_screen(ly_lifted(1, 7));
    AV.stats.lifted_px_w = (int32_t)lroundf(fabsf(d.x - c.x) * ly_big_w() / (ly_big_w() + 0.12f));
  }
  bk_deltas_update(&AV.deltas, dt);
  bk_select_update(AV.g->sel, dt);
}

const as_view_stats *as_view_stats_get(void) { return &AV.stats; }
