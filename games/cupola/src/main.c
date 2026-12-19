/* Cupola: the game. Two to four players build limewashed towers on a stone terrace high on a sunny island; step a
 * builder up onto a third level to win, and cap the towers your rivals could climb with blue cupolas.
 *
 * The shell (cartwheel/shell.h) runs the title, join, settings and pause screens; seats are people on pads, people
 * passing one pad (hot seats) or CPUs at Easy, Normal or Hard (one person alone gets a Normal CPU). game.c holds
 * the match and reads every seat through actions; this file draws the island, the towers and builders and their
 * motion, the highlights and ghosts, the HUD, the setup card and the how-to-play card.
 *
 * Test switches (cw_test_env):
 *   CUPOLA_SEATS=p,c1,...   skip the menus (bk_lobby_test_start: p a person on a pad, h a hot seat, c0..c2 a CPU)
 *   CUPOLA_SEED=<n>         the match seed (default 2026, then the next for each rematch)
 *   CUPOLA_GIFTS=0|1        gifts off or on, skipping the setup card (unset: people choose on the setup card)
 *   CUPOLA_HELP=0           no how-to card when a match begins (tooltip pictures)
 *   CUPOLA_NEWCOMER=1|lost  a test player on seat 0's pad who knows only what the screen shows (see newcomer_tick);
 *                           lost only walks the cursor (a control)
 *   BK_NO_HUD=1             the island alone (the launcher art's key frames)
 * Debug commands: `setup plain|reef|gull|tide|rigger|mason|place` (a test position, seat 0 to choose), `replay`.
 * Debug fields: cu.* (see init). */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_contrast.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "game.h"
#include "rules.h"

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "sound.h"
#include "tips.h"

#ifndef CUPOLA_AUTO
#define CUPOLA_AUTO 0
#endif

#define DUSTS 10
static const float SIDE_RGB[CU_MAX_SIDES][3] = { { 0.94f, 0.30f, 0.22f }, { 0.10f, 0.24f, 0.80f }, { 0.98f, 0.76f, 0.12f } };
static const float PLATE_X[2] = { -0.95f, 0.95f };
#define PLATE_Z 3.35f
#define PLATE_Y (-0.21f)
#define FALL 0.36f   /* seconds a level takes to fall into place */
#define SETTLE 0.16f /* then it settles: a short squash, the weight of stone */

static int help_page;
/* where the HUD drew the gift panel and each plate's name this frame (the tooltips' pointer regions, tips.c) */
static cw_rect GIFT_PANEL_R, CAPTION_R, PLATE_LABEL_R[T_TARGETS - T_SKIP];

static struct {
  cg_game g;
  cw_tree *tree;
  cw_node world, cam;
  cw_node target[T_TARGETS];
  cw_node level[CU_CELLS][3], dome[CU_CELLS];
  cw_node builder[CU_MAX_SIDES][2];
  cw_node ghost_b[CU_MAX_SIDES], ghost_level[3], ghost_dome;
  cw_node lit[T_TARGETS], glow[T_TARGETS], cursor, arrow, plate[2];
  cw_node dust[DUSTS];
  t3_material *dust_mat[DUSTS], *lit_mat, *glow_mat, *cursor_mat, *arrow_mat;
  float dust_t[DUSTS], dust_size[DUSTS];
  /* what the island shows (it follows the rules' state, animated) */
  int shown_h[CU_CELLS], shown_under[CU_CELLS];
  float drop_t[CU_CELLS]; /* < 0: nothing falling there */
  int bcell[CU_MAX_SIDES][2];
  int bh[CU_MAX_SIDES][2];
  t3_vec3 bpos[CU_MAX_SIDES][2], hop_from[CU_MAX_SIDES][2];
  float hop_t[CU_MAX_SIDES][2]; /* < 0: standing */
  float land_t[CU_MAX_SIDES][2]; /* since the last landing (the squash) */
  bool playing, fresh, started_by_env;
  int players, lv[CU_MAX_SEATS], gifts_env;
  uint64_t seed;
  float time, banner_t;
  int seen_serial;
  /* the replay check */
  uint8_t *recording;
  size_t recording_len;
  uint32_t want_hash, want_input;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  /* debug */
  int32_t phase, seat, ply, winner, win_how, matches, wins[3], cpu_moves, person_moves, pointer_picks, undos, stray, help, setup,
      cursor_t, setup_cursor, gifts, nplayers, ghost_shown, drops, hops, kinds_used, lit_n;
  int32_t target_px[2 * (T_TARGETS + S_TARGETS)], target_op[T_TARGETS], target_kind[T_TARGETS], pad_kinds[MT_COUNT], pointer_kinds[MT_COUNT], heights[CU_CELLS];
  uint32_t hash;
  int32_t snd_kinds, snd_plays; /* the sounds played since load: a bit per kind (cs_sound), and how many */
  int begun;                    /* matches begun (the sounds start over on a new one) */
  /* what the sounds last heard (listen) */
  struct { bool have; int begun, serial, undos, depth, cursor, scursor, gifts, seat, over, setup; } heard;
  bk_marks accents;
} V;

/* ── nodes ───────────────────────────────────────────────────────────── */

static cw_node mesh_node(const char *name, t3_geometry *geo, t3_material *mat, bool cast) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(V.world, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = true;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("cupola: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static void visible(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static t3_material *standard(float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = true;
  m->roughness = rough;
  m->metalness = 0;
  return m;
}
static t3_material *flat(float r, float g, float b, float opacity) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  if (opacity < 1) {
    m->transparent = true;
    m->opacity = opacity;
    m->depth_write = false;
  }
  return m;
}

static t3_vec3 cell_pos(int c, float y) { return (t3_vec3){ (float)(c % CU_N) - 2.0f, y, (float)(c / CU_N) - 2.0f }; }
static float level_top(int h) { return ART_LEVEL_Y[h > 3 ? 3 : h]; }
/* the height a builder stands at on a space, or a highlight lies */
static float cell_top(const cu_state *s, int c) { return s->h[c] == CU_DOME ? ART_LEVEL_Y[s->under[c]] + 0.36f : level_top(s->h[c]); }

static void build_scene(void) {
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  t3_material *stone = standard(0.86f), *grass = standard(0.95f), *wash = standard(0.78f), *glaze = standard(0.21f);
  t3_geometry *g;
  g = art_island_geometry(); mesh_node("Island", g, grass, false); t3_release(g);
  g = art_terrace_geometry(); mesh_node("Terrace", g, stone, true); t3_release(g);
  g = art_village_geometry(); mesh_node("Village", g, wash, true); t3_release(g);
  g = art_scatter_geometry(); mesh_node("Scatter", g, grass, false); t3_release(g);
  /* the plants, rocks and props: one geometry a kind (a lighter one far from the camera), placed many times (same
   * geometry and material: the renderer draws each kind instanced), each foot sunk to the lowest ground under it */
  {
    t3_geometry *kg[ART_KINDS][2] = { { NULL } };
    t3_material *clay = standard(0.70f);
    const art_prop *pp;
    int np = art_props(&pp);
    for (int i = 0; i < np; i++) {
      int k = pp[i].kind;
      bool far = art_prop_far(&pp[i]);
      if (!kg[k][far]) kg[k][far] = art_prop_geometry(k, far);
      char nm[24];
      snprintf(nm, sizeof nm, "Prop%d", i);
      t3_material *m = k == ART_ROCK || k == ART_SLAB || k == ART_BLOCKS ? stone : k == ART_JARS ? clay : grass;
      cw_node n = mesh_node(nm, kg[k][far], m, true);
      cw_node3d_set_position(n, (t3_vec3){ pp[i].x, art_prop_y(&pp[i]), pp[i].z });
      cw_node3d_set_rotation(n, (t3_vec3){ 0, pp[i].yaw, 0 });
      cw_node3d_set_scale(n, (t3_vec3){ pp[i].scale, pp[i].scale, pp[i].scale });
    }
    for (int k = 0; k < ART_KINDS; k++)
      for (int fr = 0; fr < 2; fr++)
        if (kg[k][fr]) t3_release(kg[k][fr]);
    t3_release(clay);
  }
  /* the towers: every level and cupola of every space made once, shown as the state says */
  t3_geometry *lg[3] = { art_level_geometry(1), art_level_geometry(2), art_level_geometry(3) }, *dg = art_dome_geometry();
  for (int c = 0; c < CU_CELLS; c++) {
    char nm[24];
    for (int l = 0; l < 3; l++) {
      snprintf(nm, sizeof nm, "Level%d_%d", c, l + 1);
      V.level[c][l] = mesh_node(nm, lg[l], wash, true);
      cw_node3d_set_position(V.level[c][l], cell_pos(c, ART_LEVEL_Y[l]));
      visible(V.level[c][l], false);
    }
    snprintf(nm, sizeof nm, "Dome%d", c);
    V.dome[c] = mesh_node(nm, dg, glaze, true);
    visible(V.dome[c], false);
    V.drop_t[c] = -1;
  }
  for (int l = 0; l < 3; l++) {
    char nm[24];
    snprintf(nm, sizeof nm, "GhostLevel%d", l + 1);
    V.ghost_level[l] = mesh_node(nm, lg[l], wash, false);
    bk_ghost_set(V.ghost_level[l], 0.5f);
    visible(V.ghost_level[l], false);
  }
  V.ghost_dome = mesh_node("GhostDome", dg, glaze, false);
  bk_ghost_set(V.ghost_dome, 0.5f);
  visible(V.ghost_dome, false);
  for (int l = 0; l < 3; l++) t3_release(lg[l]);
  t3_release(dg);
  /* builders */
  t3_material *paint = standard(0.55f);
  for (int sd = 0; sd < CU_MAX_SIDES; sd++) {
    t3_geometry *bg = art_builder_geometry(SIDE_RGB[sd]);
    for (int b = 0; b < 2; b++) {
      char nm[24];
      snprintf(nm, sizeof nm, "Builder%d_%d", sd, b);
      V.builder[sd][b] = mesh_node(nm, bg, paint, true);
      visible(V.builder[sd][b], false);
      V.bcell[sd][b] = -1;
      V.hop_t[sd][b] = -1;
    }
    char nm[24];
    snprintf(nm, sizeof nm, "GhostBuilder%d", sd);
    V.ghost_b[sd] = mesh_node(nm, bg, paint, false);
    bk_ghost_set(V.ghost_b[sd], 0.5f);
    visible(V.ghost_b[sd], false);
    t3_release(bg);
  }
  /* the choice plates: round stones in front of the terrace */
  t3_geometry *pg = art_plaque_geometry(0.42f);
  for (int i = 0; i < 2; i++) {
    V.plate[i] = mesh_node(i ? "PlateB" : "PlateA", pg, stone, true);
    cw_node3d_set_position(V.plate[i], (t3_vec3){ PLATE_X[i], PLATE_Y, PLATE_Z });
    visible(V.plate[i], false);
  }
  t3_release(pg);
  /* highlights: a warm frame on every space that may be chosen, a bright one under the cursor */
  V.lit_mat = flat(1.0f, 0.55f, 0.08f, 1);
  V.glow_mat = flat(1.0f, 0.62f, 0.15f, 0.30f);
  V.cursor_mat = flat(1.0f, 0.86f, 0.25f, 1);
  V.arrow_mat = standard(0.4f);
  t3_geometry *fg = art_frame_geometry(0.46f, 0.39f), *cg = art_frame_geometry(0.52f, 0.36f), *ring = art_disc_geometry(0.5f, 40);
  t3_geometry *sq = art_square_geometry(0.39f), *ar = art_arrow_geometry();
  for (int t = 0; t < T_TARGETS; t++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Lit%d", t);
    V.lit[t] = mesh_node(nm, fg, V.lit_mat, false);
    visible(V.lit[t], false);
    snprintf(nm, sizeof nm, "Glow%d", t);
    V.glow[t] = mesh_node(nm, sq, V.glow_mat, false);
    visible(V.glow[t], false);
  }
  V.cursor = mesh_node("Cursor", cg, V.cursor_mat, false);
  visible(V.cursor, false);
  V.arrow = mesh_node("Arrow", ar, V.arrow_mat, true);
  visible(V.arrow, false);
  t3_release(sq), t3_release(ar);
  for (int i = 0; i < DUSTS; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Dust%d", i);
    V.dust_mat[i] = flat(0.95f, 0.90f, 0.80f, 0.5f);
    V.dust[i] = mesh_node(nm, ring, V.dust_mat[i], false);
    visible(V.dust[i], false);
    V.dust_t[i] = -1;
  }
  t3_release(fg), t3_release(cg), t3_release(ring);
  t3_release(stone), t3_release(grass), t3_release(wash), t3_release(glaze), t3_release(paint);
  /* the cursor targets: a point on top of every space, and the two plates */
  for (int t = 0; t < T_TARGETS; t++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Target%d", t);
    V.target[t] = cw_node_new("Node3D", nm);
    cw_node_add_child(V.world, V.target[t]);
    if (t < CU_CELLS) cw_node3d_set_position(V.target[t], cell_pos(t, 0));
    else cw_node3d_set_position(V.target[t], (t3_vec3){ PLATE_X[t == T_SKIP || t == T_BLOCK ? 0 : 1], PLATE_Y, PLATE_Z });
  }
  cw_cursors_set_nodes(bk_select_cursors(V.g.sel), V.target, T_TARGETS);
  /* the camera: from the south, high enough to read every level */
  cw_node3d_set_position(V.cam, (t3_vec3){ 0, 6.2f, 7.7f });
  cw_node3d_look_at(V.cam, (t3_vec3){ 0, 0.2f, 0.35f }, (t3_vec3){ 0, 1, 0 });
}

/* ── the view follows the state ───────────────────────────────────────── */

static void dust_at(t3_vec3 p, float size) {
  int best = 0;
  for (int i = 0; i < DUSTS; i++)
    if (V.dust_t[i] < 0) { best = i; break; }
  V.dust_t[best] = 0;
  cw_node3d_set_position(V.dust[best], (t3_vec3){ p.x, p.y + 0.01f, p.z });
  V.dust_size[best] = size;
}

static void rumble(int seat, float strength) {
  if (seat >= 0 && seat < V.g.players && V.g.level[seat] < 0) cw_input_rumble(seat, strength, strength * 0.4f, 120);
}

/* put the view straight onto the state (a new match, a test position, a replay) */
static void snap_view(void) {
  const cu_state *s = cg_state(&V.g);
  for (int c = 0; c < CU_CELLS; c++) {
    V.shown_h[c] = s ? s->h[c] : 0;
    V.shown_under[c] = s ? s->under[c] : 0;
    V.drop_t[c] = -1;
  }
  for (int sd = 0; sd < CU_MAX_SIDES; sd++)
    for (int b = 0; b < 2; b++) {
      int c = s && sd < s->nsides ? s->at[sd][b] : -1;
      V.bcell[sd][b] = c;
      V.bh[sd][b] = c >= 0 ? s->h[c] : 0;
      V.hop_t[sd][b] = -1;
      if (c >= 0) V.bpos[sd][b] = cell_pos(c, cell_top(s, c));
    }
  V.seen_serial = V.g.last_serial;
}

static float ease_in(float t) { return t * t; }

static void update_pieces(float dt) {
  const cu_state *s = cg_state(&V.g);
  if (!s) return;
  /* levels and cupolas: a new one falls into place; one taken back goes at once */
  for (int c = 0; c < CU_CELLS; c++) {
    if (V.drop_t[c] >= 0) {
      float was = V.drop_t[c];
      V.drop_t[c] += dt;
      if (V.drop_t[c] >= FALL + SETTLE) V.drop_t[c] = -1;
      if (was < FALL && (V.drop_t[c] >= FALL || V.drop_t[c] < 0)) {
        int lv = V.shown_h[c] == CU_DOME ? V.shown_under[c] : V.shown_h[c];
        dust_at(cell_pos(c, ART_LEVEL_Y[lv > 0 ? lv - 1 : 0]), 1);
        bk_mark_add(&V.accents, V.shown_h[c] == CU_DOME ? BK_GLINT : BK_STONE, cell_pos(c, level_top(lv)));
        if (V.shown_h[c] == CU_DOME) cs_sound_play(CS_DOME, 0.8f, 1);
        else cs_sound_play(CS_LEVEL, 0.75f, 1 + 0.07f * (float)(lv > 0 ? lv - 1 : 0)); /* a little higher up the tower */
        rumble(V.g.last_seat, V.shown_h[c] == CU_DOME ? 0.55f : 0.4f);
      }
    }
    int want = s->h[c];
    if (V.drop_t[c] < 0 && want != V.shown_h[c]) {
      bool grew = want == CU_DOME ? V.shown_h[c] != CU_DOME : want > V.shown_h[c] && V.shown_h[c] != CU_DOME;
      if (grew) {
        if (want == CU_DOME) V.shown_under[c] = s->under[c], V.shown_h[c] = CU_DOME;
        else V.shown_h[c]++;
        V.drop_t[c] = 0;
        V.drops++;
      } else {
        V.shown_h[c] = want, V.shown_under[c] = s->under[c];
      }
    }
  }
  /* builders: a hop from where they stood to where they stand, a thump as they land */
  for (int sd = 0; sd < CU_MAX_SIDES; sd++)
    for (int b = 0; b < 2; b++) {
      int c = sd < s->nsides ? s->at[sd][b] : -1;
      if (c < 0) {
        V.bcell[sd][b] = -1;
        continue;
      }
      if (c != V.bcell[sd][b] || s->h[c] != V.bh[sd][b]) {
        bool placed = V.bcell[sd][b] < 0, rising = c == V.bcell[sd][b];
        V.hop_from[sd][b] = placed ? cell_pos(c, 2.2f) : V.bpos[sd][b];
        V.hop_t[sd][b] = rising ? 0.18f : 0;
        V.bcell[sd][b] = c;
        V.bh[sd][b] = s->h[c];
        V.hops++;
      }
      t3_vec3 to = cell_pos(c, cell_top(s, c));
      if (V.hop_t[sd][b] >= 0) {
        V.hop_t[sd][b] += dt;
        const float DUR = 0.46f;
        float u = fminf(V.hop_t[sd][b] / DUR, 1);
        t3_vec3 f = V.hop_from[sd][b];
        bool fall = f.y > 2.0f; /* set down from above */
        float e = fall ? ease_in(u) : 1 - (1 - u) * (1 - u);
        float arc = fall ? 0 : (0.45f + 0.5f * fabsf(to.y - f.y)) * 4 * u * (1 - u);
        V.bpos[sd][b] = (t3_vec3){ f.x + (to.x - f.x) * e, f.y + (to.y - f.y) * (fall ? e : u) + arc, f.z + (to.z - f.z) * e };
        if (u >= 1) {
          V.hop_t[sd][b] = -1;
          V.land_t[sd][b] = 0;
          V.bpos[sd][b] = to;
          dust_at(to, 0.7f);
          cs_sound_play(CS_STEP, 0.7f, 1);
          if (to.y > V.hop_from[sd][b].y + 0.1f && V.hop_from[sd][b].y <= 2.0f) cs_sound_later(CS_CLIMB, 0.8f, 1, 0.08f); /* up a level */
          rumble(V.g.last_seat, 0.35f);
        }
      } else {
        V.bpos[sd][b] = to;
      }
    }
}

static void draw_pieces(void) {
  const cu_state *s = cg_state(&V.g);
  for (int c = 0; c < CU_CELLS; c++) {
    int h = V.shown_h[c], lv = h == CU_DOME ? V.shown_under[c] : h;
    float fall = 0, squash = 1;
    if (V.drop_t[c] >= 0) {
      float u = fminf(V.drop_t[c] / FALL, 1);
      fall = 1.6f * (1 - ease_in(u));
      if (V.drop_t[c] > FALL) squash = 1 - 0.07f * sinf(3.14159f * (V.drop_t[c] - FALL) / SETTLE);
    }
    bool occupied = s && cu_builder_at(s, c, NULL) >= 0;
    for (int l = 0; l < 3; l++) {
      bool on = l < lv;
      visible(V.level[c][l], on);
      if (!on) continue;
      bool top = l == lv - 1 && h != CU_DOME && V.drop_t[c] >= 0;
      t3_vec3 p = cell_pos(c, ART_LEVEL_Y[l]);
      if (top) {
        if (occupied) { /* rising under its builder (Keeper): it grows out of the level below */
          float u = fminf(V.drop_t[c] / FALL, 1);
          cw_node3d_set_scale(V.level[c][l], (t3_vec3){ 1, fmaxf(u, 0.02f), 1 });
        } else {
          p.y += fall;
          float w = 1 + (1 - squash) * 0.5f;
          cw_node3d_set_scale(V.level[c][l], (t3_vec3){ w, squash, w });
        }
      } else {
        cw_node3d_set_scale(V.level[c][l], (t3_vec3){ 1, 1, 1 });
      }
      cw_node3d_set_position(V.level[c][l], p);
    }
    visible(V.dome[c], h == CU_DOME);
    if (h == CU_DOME) {
      cw_node3d_set_position(V.dome[c], cell_pos(c, ART_LEVEL_Y[lv] + (V.drop_t[c] >= 0 ? fall : 0)));
      float w = 1 + (1 - squash) * 0.5f;
      cw_node3d_set_scale(V.dome[c], (t3_vec3){ w, squash, w });
    }
  }
  for (int sd = 0; sd < CU_MAX_SIDES; sd++)
    for (int b = 0; b < 2; b++) {
      bool on = V.bcell[sd][b] >= 0;
      visible(V.builder[sd][b], on);
      if (!on) continue;
      cw_node3d_set_position(V.builder[sd][b], V.bpos[sd][b]);
      float lt = V.land_t[sd][b], sq = lt >= 0 && lt < 0.14f ? 1 - 0.10f * sinf(3.14159f * lt / 0.14f) : 1;
      cw_node3d_set_scale(V.builder[sd][b], (t3_vec3){ 1 + (1 - sq) * 0.6f, sq, 1 + (1 - sq) * 0.6f });
    }
  for (int i = 0; i < DUSTS; i++) {
    if (V.dust_t[i] < 0) { visible(V.dust[i], false); continue; }
    float u = V.dust_t[i] / 0.55f;
    if (u >= 1) { V.dust_t[i] = -1; visible(V.dust[i], false); continue; }
    float r = 0.45f + 0.55f * (1 - (1 - u) * (1 - u));
    r *= 1.6f * V.dust_size[i];
    cw_node3d_set_scale(V.dust[i], (t3_vec3){ r, 1, r });
    V.dust_mat[i]->opacity = 0.42f * (1 - u) * (1 - u);
    V.dust_mat[i]->version++;
    visible(V.dust[i], true);
  }
}

/* the highlights, the cursor and the ghost of the decision under it */
static void draw_choice(void) {
  const cu_state *s = cg_state(&V.g);
  int turn = cg_turn(&V.g);
  bool live = s && turn >= 0 && !V.g.setup && cw_shell_hud_shown() && !bk_hud_hidden();
  bool person = live && !cg_seat_cpu(&V.g, turn);
  bool show = live; /* a CPU's choice shows too, so people can follow it */
  int lit_n = 0;
  float bob = 0.5f + 0.5f * sinf(V.time * 3.0f);
  for (int t = 0; t < T_TARGETS; t++) {
    bool on = show && V.g.op[t] != OP_NONE;
    if (on && t < CU_CELLS) {
      t3_vec3 p = cell_pos(t, cell_top(s, t) + 0.012f);
      cw_node3d_set_position(V.lit[t], p);
      p.y -= 0.004f;
      cw_node3d_set_position(V.glow[t], p);
      lit_n++;
    } else if (on) {
      t3_vec3 p = cw_node3d_position(V.target[t]);
      p.y += 0.012f;
      cw_node3d_set_position(V.lit[t], p);
      cw_node3d_set_scale(V.lit[t], (t3_vec3){ 0.85f, 1, 0.85f });
      p.y -= 0.004f;
      cw_node3d_set_position(V.glow[t], p);
      cw_node3d_set_scale(V.glow[t], (t3_vec3){ 0.85f, 1, 0.85f });
      lit_n++;
    }
    visible(V.lit[t], on);
    visible(V.glow[t], on);
  }
  V.lit_n = lit_n;
  for (int i = 0; i < 2; i++) {
    int a = i ? T_FIRST : T_SKIP, b = i ? T_DOME : T_BLOCK;
    visible(V.plate[i], live && (V.g.op[a] != OP_NONE || V.g.op[b] != OP_NONE));
  }
  for (int sd = 0; sd < CU_MAX_SIDES; sd++) visible(V.ghost_b[sd], false);
  for (int l = 0; l < 3; l++) visible(V.ghost_level[l], false);
  visible(V.ghost_dome, false);
  int t = cg_cursor(&V.g);
  if (!show || t < 0 || t >= T_TARGETS || V.g.op[t] == OP_NONE) {
    visible(V.cursor, false);
    visible(V.arrow, false);
    return;
  }
  t3_vec3 at = t < CU_CELLS ? cell_pos(t, cell_top(s, t) + 0.016f) : cw_node3d_position(V.target[t]);
  if (t >= CU_CELLS) at.y += 0.016f;
  cw_node3d_set_position(V.cursor, at);
  float k = (t < CU_CELLS ? 1.0f : 0.9f) * (1.0f + 0.035f * bob);
  cw_node3d_set_scale(V.cursor, (t3_vec3){ k, 1, k });
  visible(V.cursor, true);
  /* a gold arrow above it, bobbing slowly: where the cursor is, at a glance from the couch */
  int stand = t < CU_CELLS ? cu_builder_at(s, t, NULL) : -1;
  cw_node3d_set_position(V.arrow, (t3_vec3){ at.x, at.y + (stand >= 0 ? 1.05f : 0.55f) + 0.10f * bob, at.z });
  visible(V.arrow, true);
  /* the ghost: what the decision would put where */
  int side = cu_side_of(s, s->seat);
  bk_move m = V.g.opmove[t];
  if (V.g.op[t] != OP_PLAY && V.g.op[t] != OP_CAP) return;
  int kind = V.g.op[t] == OP_CAP ? CU_MK_BUILD : cu_mk(m), cell = V.g.op[t] == OP_CAP ? t : cu_mto(m);
  if (t == T_BLOCK || t == T_DOME) cell = V.g.cap_cell;
  if (kind == CU_MK_PLACE || kind == CU_MK_MOVE) {
    cw_node3d_set_position(V.ghost_b[side], cell_pos(cell, cell_top(s, cell)));
    visible(V.ghost_b[side], true);
    V.ghost_shown++;
  } else if (kind == CU_MK_BUILD || kind == CU_MK_DOME || kind == CU_MK_PREBUILD) {
    int h = s->h[cell];
    if (kind == CU_MK_DOME || h == 3) {
      cw_node3d_set_position(V.ghost_dome, cell_pos(cell, ART_LEVEL_Y[h] + 0.05f * bob));
      visible(V.ghost_dome, true);
    } else {
      cw_node3d_set_position(V.ghost_level[h], cell_pos(cell, ART_LEVEL_Y[h] + 0.08f + 0.05f * bob));
      visible(V.ghost_level[h], true);
    }
    V.ghost_shown++;
  }
}

/* ── the shell ────────────────────────────────────────────────────────── */

static uint64_t env_seed(void) {
  const char *s = cw_test_env("CUPOLA_SEED");
  return s && *s ? (uint64_t)strtoull(s, NULL, 10) : 2026u;
}

static void begin(void) {
  cg_start(&V.g, V.players, V.lv, V.seed, V.gifts_env, CUPOLA_AUTO != 0, true);
  V.begun++;
  snap_view();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  V.banner_t = 0;
  if (!V.g.setup) cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included (after the setup card: when Begin is taken) */
}

static void start(int players, void *user) {
  (void)user;
  bk_seat seats[CU_MAX_SEATS];
  int n = bk_lobby_seats(seats, CU_MAX_SEATS);
  if (n != players) CW_FATAL("cupola: the shell started %d players, the lobby lists %d", players, n);
  for (int i = 0; i < CU_MAX_SEATS; i++) V.lv[i] = i < n && seats[i].kind == BK_SEAT_CPU ? seats[i].level : -1;
  if (n < 2) { /* alone at the terrace: a Normal CPU takes the other side */
    n = 2;
    V.lv[1] = 1;
  }
  V.players = n;
  V.seed = env_seed();
  const char *gf = cw_test_env("CUPOLA_GIFTS");
  V.gifts_env = gf && *gf ? atoi(gf) : (CUPOLA_AUTO ? 0 : -1);
  begin();
}

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active() || !V.g.match) {
    cw_reply_error(r, "replay needs a match in play");
    return;
  }
  V.want_hash = (uint32_t)bk_match_hash(V.g.match);
  cw_input_record_end();
  V.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(V.recording);
  V.recording = malloc(len ? len : 1);
  memcpy(V.recording, d, len);
  V.recording_len = len;
  cg_restart(&V.g); /* the match from its start, as it began */
  snap_view();
  if (!cw_input_replay_begin(V.recording, V.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  V.replaying = 1;
  V.replay_done = V.replay_match = V.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, V.want_hash, V.want_input);
}

static void cmd_setup(int argc, const char **argv, cw_reply *r) {
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !V.g.match) {
    cw_reply_error(r, "setup needs a match in play");
    return;
  }
  if (argc < 2 || !cg_setup_position(&V.g, argv[1])) {
    cw_reply_error(r, "setup plain|reef|gull|tide|rigger|mason|place");
    return;
  }
  snap_view();
  cw_reply_printf(r, "{\"setup\":\"%s\"}", argv[1]);
}

/* ── the newcomer (a test player who reads only the screen) ──────────── */

/* CUPOLA_NEWCOMER=1: seat 0's pad, pressed by a player who knows only what the screen shows: it closes the card
 * (the card says how), begins on the setup card (the cursor starts on Begin), and on its turn walks the cursor to a
 * lit space and takes it, through the same hops a pad makes. Which lit space: a builder it has not tried this turn
 * first, the highest lit space to step to (the caption says to climb), and for building the lit space that keeps
 * its own step up open, else the first. =lost walks the cursor but never takes anything (the control). */
static struct { int mode, wait; int32_t moves; } NB;

static bool nb_allow(int player, int target, void *user) {
  (void)player, (void)user;
  return bk_select_enabled(V.g.sel, target);
}

static void newcomer_tick(void) {
  if (!NB.mode) {
    const char *e = cw_test_env("CUPOLA_NEWCOMER");
    if (!e || !*e) return;
    NB.mode = strcmp(e, "lost") == 0 ? 2 : 1;
  }
  if (cw_shell_screen_now() != CW_SHELL_PLAY || V.g.level[0] >= 0) return;
  cw_action_value v[2];
  int nv = 0;
  if (NB.wait > 0) {
    NB.wait--;
  } else if (V.g.setup) {
    v[nv++] = (cw_action_value){ V.g.act[A_OK], 1 };
    NB.wait = 12;
  } else if (V.g.help) {
    v[nv++] = (cw_action_value){ V.g.act[A_OK], 1 };
    NB.wait = 12;
  } else if (cg_turn(&V.g) == 0) {
    const cu_state *s = cg_state(&V.g);
    int goal = -1, best = -1000;
    for (int t = 0; t < T_TARGETS; t++) {
      if (V.g.op[t] == OP_NONE) continue;
      int sc = 0;
      if (t < CU_CELLS) {
        if (s->phase == CU_PH_MOVE && V.g.picked >= 0) sc = s->h[t] * 10;           /* climb */
        else if (s->phase == CU_PH_BUILD) sc = s->h[t] < 3 ? 5 - s->h[t] : -5;        /* low, no cupola */
        else sc = -(abs(t % 5 - 2) + abs(t / 5 - 2));                                 /* near the middle */
      }
      sc = sc * 100 - t;
      if (sc > best) best = sc, goal = t;
    }
    if (goal >= 0) {
      if (NB.mode == 2) {
        cw_action a[4] = { V.g.act[A_RIGHT], V.g.act[A_DOWN], V.g.act[A_LEFT], V.g.act[A_UP] };
        v[nv++] = (cw_action_value){ a[(V.g.ticks / 9) % 4], 1 };
      } else {
        bk_press p;
        if (!bk_cpu_press_toward_allow(bk_select_cursors(V.g.sel), NULL, nb_allow, NULL, 0, goal, V.g.act[A_LEFT], V.g.act[A_RIGHT],
                                       V.g.act[A_UP], V.g.act[A_DOWN], V.g.act[A_OK], &p))
          CW_FATAL("cupola newcomer: no way to a lit space");
        for (int i = 0; i < p.count; i++) v[nv++] = p.v[i];
        if (p.count == 1 && p.v[0].action == V.g.act[A_OK]) NB.moves++;
      }
    }
    NB.wait = 7;
  }
  cw_input_set_actions(0, v, nv);
}

/* ── the tick ─────────────────────────────────────────────────────────── */

static void fixed_update(void *user, double dt) {
  (void)user;
  newcomer_tick();
  bool play = cw_shell_update();
  V.time += (float)dt;
  if (!play) return;
  if (V.fresh) { V.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  if (V.replaying && !cw_input_replay_active()) {
    V.replay_match = (uint32_t)bk_match_hash(V.g.match) == V.want_hash;
    V.replay_hash_match = cw_input_replay_hash() == V.want_input;
    V.replaying = 0;
    V.replay_done = 1;
    cw_info("cupola replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  /* the cursor targets sit on top of each space as it now stands; views for every seat's cursor */
  const cu_state *s = cg_state(&V.g);
  if (s)
    for (int c = 0; c < CU_CELLS; c++) cw_node3d_set_position(V.target[c], cell_pos(c, cell_top(s, c)));
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < CU_MAX_SEATS; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  if (V.g.help && !V.g.setup) /* the card's pages turn with left and right (drawing only) */
    for (int i = 0; i < V.g.players; i++) {
      if (cw_action_just_pressed(i, V.g.act[A_RIGHT])) help_page = 1;
      if (cw_action_just_pressed(i, V.g.act[A_LEFT])) help_page = 0;
    }
  cg_tick(&V.g);
  if (V.g.just_began) { /* Begin on the setup card: the match, and its recording, start here */
    V.g.just_began = false;
    snap_view();
    cw_input_record_begin();
  }
  for (int t = 0; t < T_TARGETS; t++) {
    cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), 0, t);
    V.target_px[2 * t] = (int32_t)lroundf(q.x), V.target_px[2 * t + 1] = (int32_t)lroundf(q.y);
    V.target_op[t] = V.g.op[t];
    /* what a confirm there does: a kind of move (MT_*), or 100 picks a builder, 101 opens Build first, 102 asks Level or Cupola */
    const cu_state *ks = cg_state(&V.g);
    V.target_kind[t] = V.g.op[t] == OP_PLAY && ks ? cg_move_type(ks, V.g.opmove[t]) : V.g.op[t] == OP_PICK ? 100 : V.g.op[t] == OP_FIRST ? 101 : V.g.op[t] == OP_CAP ? 102 : -1;
  }
  for (int i = 0; i < S_TARGETS; i++) {
    float x, y, w, h;
    cg_setup_rect(i, &x, &y, &w, &h);
    V.target_px[2 * (T_TARGETS + i)] = (int32_t)lroundf(x + w * 0.5f), V.target_px[2 * (T_TARGETS + i) + 1] = (int32_t)lroundf(y + h * 0.5f);
  }
  s = cg_state(&V.g);
  if (s && cu_terminal(s)) {
    bool again = false;
    if (CUPOLA_AUTO && V.g.over_ticks >= 300) again = true;
    for (int i = 0; i < V.g.players && V.g.over_ticks >= 90; i++)
      if (V.g.level[i] < 0 && cw_action_just_pressed(i, V.g.act[A_OK])) again = true;
    if (again) {
      V.seed++;
      if (CUPOLA_AUTO) V.gifts_env = V.g.matches % 2; /* the self-playing cart: plain, then with gifts, in turn */
      else V.gifts_env = V.g.gifts ? 1 : 0;
      begin();
    }
  }
  /* debug */
  s = cg_state(&V.g);
  V.phase = s ? s->phase : 0, V.seat = s ? s->seat : -1, V.ply = s ? s->ply : 0, V.winner = s ? s->winner : 0, V.win_how = s ? s->win_how : 0;
  V.matches = V.g.matches, V.cpu_moves = V.g.cpu_moves, V.person_moves = V.g.person_moves, V.pointer_picks = V.g.pointer_picks;
  V.undos = V.g.undos, V.stray = V.g.stray, V.help = V.g.help, V.setup = V.g.setup, V.cursor_t = cg_cursor(&V.g);
  V.setup_cursor = V.g.setup ? cg_setup_cursor(&V.g) : -1, V.gifts = V.g.gifts, V.nplayers = V.g.players;
  for (int i = 0; i < 3; i++) V.wins[i] = V.g.wins[i];
  V.kinds_used = 0;
  for (int k = 0; k < MT_COUNT; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  for (int c = 0; c < CU_CELLS; c++) V.heights[c] = s ? s->h[c] : 0;
  V.hash = V.g.match ? (uint32_t)bk_match_hash(V.g.match) : 0;
  V.playing = true;
}

/* the sounds: what changed since the last frame (sound.c makes them) */
static void listen(float dt) {
  cs_sound_update(dt);
  const cu_state *s = cg_state(&V.g);
  cg_game *g = &V.g;
  bool over = s && cu_terminal(s);
  int seat = s ? s->seat : -1, cur = cg_cursor(g), sc = g->setup ? cg_setup_cursor(g) : -1;
  int depth = (g->picked >= 0) + g->first_mode + (g->cap_cell >= 0);
  bool person = seat >= 0 && seat < g->players && g->level[seat] < 0;
  float v = person || g->setup ? 0.9f : 0.55f;
  if (V.heard.have && V.heard.begun == V.begun) {
    if (V.heard.setup && !g->setup) cs_sound_play(CS_CONFIRM, 0.9f, 1); /* Begin */
    else if (g->undos > V.heard.undos) cs_sound_play(CS_BACK, v, 1);
    else if (g->last_serial != V.heard.serial) cs_sound_play(CS_CONFIRM, v, 1);
    else if (g->setup && (int)g->gifts != V.heard.gifts) cs_sound_play(CS_PICK, v, 1);
    else if (depth > V.heard.depth) cs_sound_play(CS_PICK, v, 1);
    else if (depth < V.heard.depth) cs_sound_play(CS_BACK, v, 1);
    else if ((cur != V.heard.cursor && cur >= 0 && V.heard.cursor >= 0) || (sc != V.heard.scursor && sc >= 0 && V.heard.scursor >= 0))
      cs_sound_play(CS_MOVE, person || g->setup ? 0.8f : 0.45f, 1);
    if (over && !V.heard.over) cs_sound_later(CS_END, 0.9f, 1, 0.7f);
    else if (!over && s && !g->setup && seat != V.heard.seat) cs_sound_later(CS_TURN, person ? 0.85f : 0.4f, 1, 0.55f);
  }
  V.heard = (typeof(V.heard)){true, V.begun, g->last_serial, g->undos, depth, cur, sc, g->gifts, seat, over, g->setup};
  V.snd_kinds = cs_sound_kinds(), V.snd_plays = cs_sound_plays();
}

/* per frame: the pointer's hover, the motion */
static void update(void *user, double dt) {
  (void)user;
  if (!V.playing) return;
  int turn = cg_turn(&V.g);
  if (turn >= 0 && !cg_seat_cpu(&V.g, turn)) bk_select_pointer(V.g.sel, turn, V.tree);
  if (V.g.last_serial != V.seen_serial && V.g.last_seat < 0) snap_view(); /* a test position */
  V.seen_serial = V.g.last_serial;
  float d = fminf((float)dt, 0.1f);
  update_pieces(d);
  listen(d);
  for (int i = 0; i < DUSTS; i++)
    if (V.dust_t[i] >= 0) V.dust_t[i] += d;
  for (int sd = 0; sd < CU_MAX_SIDES; sd++)
    for (int b = 0; b < 2; b++)
      if (V.land_t[sd][b] >= 0) V.land_t[sd][b] += d;
  draw_pieces();
  draw_choice();
  bk_select_update(V.g.sel, d);
  V.banner_t += d;
}

/* ── HUD ─────────────────────────────────────────────────────────────── */

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static cw_color side_col(int side, float a) { return rgba(SIDE_RGB[side][0], SIDE_RGB[side][1], SIDE_RGB[side][2], a); }
static cw_color side_ink(int side) { return side == 1 ? rgba(0.62f, 0.72f, 0.95f, 1) : side_col(side, 1); }

static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .own_backdrop = true };
  if (al != CW_ALIGN_LEFT) {
    cw_text_metrics tm = cw_font_measure(cw_ui_font_sans(), s, &(cw_text_style){ .size = size });
    x -= al == CW_ALIGN_CENTER ? tm.width * 0.5f : tm.width;
  }
  cw_r2d_text(cw_ui_font_sans(), s, ((cw_vec2){ x, y }), &st);
}

/* a small gift emblem: a disc in the gift's own colour with a simple mark */
static void gift_icon(int g, cw_vec2 c, float r) {
  static const float COL[CU_GIFTS][3] = { { 0.6f, 0.6f, 0.6f }, { 0.55f, 0.75f, 0.95f }, { 0.80f, 0.72f, 0.58f }, { 0.80f, 0.45f, 0.28f }, { 0.20f, 0.55f, 0.75f },
                                          { 0.25f, 0.70f, 0.70f }, { 0.35f, 0.62f, 0.90f }, { 0.95f, 0.50f, 0.55f }, { 0.65f, 0.50f, 0.35f }, { 0.95f, 0.82f, 0.40f }, { 0.92f, 0.62f, 0.30f } };
  const float *k = COL[g < 0 || g >= CU_GIFTS ? 0 : g];
  cw_r2d_circle(c, r, 24, rgba(k[0], k[1], k[2], 1));
  cw_r2d_circle(c, r * 0.80f, 24, rgba(k[0] * 0.55f, k[1] * 0.55f, k[2] * 0.55f, 1));
  cw_color w = rgba(1, 0.98f, 0.92f, 1);
  float s = r * 0.5f;
  switch (g) {
  case CU_GULL: /* two wing strokes */
    cw_r2d_line((cw_vec2){ c.x - s, c.y }, (cw_vec2){ c.x, c.y + s * 0.4f }, r * 0.16f, w);
    cw_r2d_line((cw_vec2){ c.x, c.y + s * 0.4f }, (cw_vec2){ c.x + s, c.y }, r * 0.16f, w);
    break;
  case CU_MASON: /* two stacked blocks */
    cw_r2d_rect((cw_rect){ c.x - s * 0.6f, c.y, s * 1.2f, s * 0.6f }, w);
    cw_r2d_rect((cw_rect){ c.x - s * 0.45f, c.y - s * 0.7f, s * 0.9f, s * 0.6f }, w);
    break;
  case CU_POTTER: /* two blocks side by side */
    cw_r2d_rect((cw_rect){ c.x - s * 0.95f, c.y - s * 0.3f, s * 0.8f, s * 0.8f }, w);
    cw_r2d_rect((cw_rect){ c.x + s * 0.15f, c.y - s * 0.3f, s * 0.8f, s * 0.8f }, w);
    break;
  case CU_DIVER: /* a downward arrow */
    cw_r2d_line((cw_vec2){ c.x, c.y - s }, (cw_vec2){ c.x, c.y + s * 0.6f }, r * 0.16f, w);
    cw_r2d_polygon((cw_vec2[3]){ { c.x - s * 0.5f, c.y + s * 0.2f }, { c.x + s * 0.5f, c.y + s * 0.2f }, { c.x, c.y + s } }, 3, w);
    break;
  case CU_TIDE: /* two arrows round */
    cw_r2d_line((cw_vec2){ c.x - s, c.y - s * 0.3f }, (cw_vec2){ c.x + s, c.y - s * 0.3f }, r * 0.14f, w);
    cw_r2d_line((cw_vec2){ c.x - s, c.y + s * 0.4f }, (cw_vec2){ c.x + s, c.y + s * 0.4f }, r * 0.14f, w);
    break;
  case CU_SURF: /* a wave */
    for (int i = 0; i < 3; i++)
      cw_r2d_line((cw_vec2){ c.x - s + (float)i * s * 0.66f, c.y + s * 0.3f }, (cw_vec2){ c.x - s * 0.66f + (float)i * s * 0.66f, c.y - s * 0.3f }, r * 0.14f, w);
    break;
  case CU_REEF: /* a dome */
    cw_r2d_circle((cw_vec2){ c.x, c.y + s * 0.2f }, s * 0.7f, 20, w);
    cw_r2d_rect((cw_rect){ c.x - s * 0.8f, c.y + s * 0.2f, s * 1.6f, s * 0.5f }, rgba(k[0] * 0.55f, k[1] * 0.55f, k[2] * 0.55f, 1));
    break;
  case CU_RIGGER: /* a ladder */
    cw_r2d_line((cw_vec2){ c.x - s * 0.4f, c.y - s }, (cw_vec2){ c.x - s * 0.4f, c.y + s }, r * 0.12f, w);
    cw_r2d_line((cw_vec2){ c.x + s * 0.4f, c.y - s }, (cw_vec2){ c.x + s * 0.4f, c.y + s }, r * 0.12f, w);
    for (int i = 0; i < 3; i++) cw_r2d_line((cw_vec2){ c.x - s * 0.4f, c.y - s * 0.6f + (float)i * s * 0.6f }, (cw_vec2){ c.x + s * 0.4f, c.y - s * 0.6f + (float)i * s * 0.6f }, r * 0.10f, w);
    break;
  case CU_KEEPER: /* an upward arrow on a block */
    cw_r2d_rect((cw_rect){ c.x - s * 0.7f, c.y + s * 0.2f, s * 1.4f, s * 0.6f }, w);
    cw_r2d_polygon((cw_vec2[3]){ { c.x - s * 0.5f, c.y }, { c.x + s * 0.5f, c.y }, { c.x, c.y - s * 0.9f } }, 3, w);
    break;
  case CU_SIROCCO: /* wind lines */
    for (int i = 0; i < 3; i++) cw_r2d_line((cw_vec2){ c.x - s, c.y - s * 0.5f + (float)i * s * 0.5f }, (cw_vec2){ c.x + s * (i == 1 ? 1.0f : 0.6f), c.y - s * 0.5f + (float)i * s * 0.5f }, r * 0.12f, w);
    break;
  default: break;
  }
}

/* The seat panels share the strip above the caption: four side by side at the size they always had; fewer seats
 * grow into the strip's height (bk_seat_areas), and the caption under them moves down with them. */
static bk_seat_area SEAT_AREA[CU_MAX_SEATS];
static float seat_scale, seat_cover;
static void layout_seats(int players, cw_vec2 sz) {
  float u = sz.y / 720.0f, w = 272 * u, h = 70 * u, gap = 12 * u, room = 4 * w + 3 * gap;
  bk_seat_layout L = { .space = { sz.x * 0.5f - room * 0.5f, 12 * u, room, 98 * u }, .w = w, .h = h, .gap = gap, .arrange = BK_SEATS_ROW,
                       .align_x = 0.5f };
  seat_scale = bk_seat_areas(&L, players, SEAT_AREA);
  seat_cover = 0;
  for (int i = 0; i < players; i++) seat_cover += SEAT_AREA[i].r.w * SEAT_AREA[i].r.h / (sz.x * sz.y);
}
static cw_rect seat_panel(int seat) {
  const bk_rect *b = &SEAT_AREA[seat].r;
  return (cw_rect){ b->x, b->y, b->w, b->h };
}

static void draw_seats(const cu_state *s, cw_vec2 sz, float u0) {
  int n = V.g.players;
  layout_seats(n, sz);
  for (int i = 0; i < n; i++) {
    cw_rect r = seat_panel(i);
    float u = u0 * SEAT_AREA[i].scale;
    int side = cu_side_of(s, i);
    bool turn = !cu_terminal(s) && s->seat == i, out = !(s->alive >> side & 1);
    cw_r2d_round_rect(r, 10 * u, 8, rgba(0.06f, 0.08f, 0.11f, turn ? 0.86f : 0.66f));
    if (turn) cw_r2d_round_rect_lines(r, 10 * u, 2.5f * u, 8, rgba(1.0f, 0.82f, 0.42f, 1));
    /* the side's colour as a builder's silhouette: a disc on a base */
    cw_vec2 c = { r.x + 30 * u, r.y + r.h * 0.5f };
    cw_r2d_circle((cw_vec2){ c.x, c.y - 12 * u }, 8 * u, 16, side_col(side, out ? 0.35f : 1));
    cw_r2d_round_rect((cw_rect){ c.x - 12 * u, c.y - 4 * u, 24 * u, 26 * u }, 6 * u, 6, side_col(side, out ? 0.35f : 1));
    if (side == 1) cw_r2d_round_rect_lines((cw_rect){ c.x - 12 * u, c.y - 4 * u, 24 * u, 26 * u }, 6 * u, 1.5f * u, 6, rgba(0.7f, 0.78f, 0.95f, 0.9f));
    char line[64];
    if (n == 4) snprintf(line, sizeof line, "%s %d", cg_side_name(side), i / 2 + 1);
    else snprintf(line, sizeof line, "%s", cg_side_name(side));
    text(line, r.x + 54 * u, r.y + 8 * u, 22 * u, side_ink(side), CW_ALIGN_LEFT);
    text(out ? "out" : cg_seat_label(&V.g, i), r.x + r.w - 12 * u, r.y + 11 * u, 17 * u, rgba(0.88f, 0.90f, 0.93f, 0.95f), CW_ALIGN_RIGHT);
    if (V.g.gifts && s->gift[i]) {
      gift_icon(s->gift[i], (cw_vec2){ r.x + 66 * u, r.y + 48 * u }, 11 * u);
      text(cu_gift_name(s->gift[i]), r.x + 84 * u, r.y + 37 * u, 20 * u, rgba(0.97f, 0.95f, 0.88f, 1), CW_ALIGN_LEFT);
    } else if (turn) {
      text("to play", r.x + 54 * u, r.y + 38 * u, 19 * u, rgba(1.0f, 0.86f, 0.55f, 1), CW_ALIGN_LEFT);
    }
  }
}

static void caption(const cu_state *s, char *buf, size_t cap) {
  int seat = s->seat, side = cu_side_of(s, seat);
  const char *who = cg_side_name(side);
  if (cg_seat_cpu(&V.g, seat)) { snprintf(buf, cap, "%s is thinking", who); return; }
  switch (s->phase) {
  case CU_PH_PLACE: snprintf(buf, cap, "%s: set a builder on any open space", who); break;
  case CU_PH_MOVE:
    if (V.g.first_mode) snprintf(buf, cap, "%s: build first, next to the builder", who);
    else if (V.g.picked >= 0) snprintf(buf, cap, "%s: choose where the builder steps (up one level at most)", who);
    else snprintf(buf, cap, "%s: choose a builder to step", who);
    break;
  case CU_PH_MOVE2: snprintf(buf, cap, "%s: a second step, or skip it", who); break;
  case CU_PH_BUILD: snprintf(buf, cap, V.g.cap_cell >= 0 ? "%s: a level or a cupola?" : "%s: build next to the builder", who); break;
  case CU_PH_BUILD2: snprintf(buf, cap, "%s: build again, or skip it", who); break;
  default: buf[0] = 0;
  }
}

/* a word for the decision under the cursor: "up to level 2", "a cupola" */
static void cursor_hint(const cu_state *s, char *buf, size_t cap) {
  buf[0] = 0;
  int t = cg_cursor(&V.g);
  if (t < 0 || t >= T_TARGETS || V.g.op[t] == OP_NONE || cg_seat_cpu(&V.g, s->seat)) return;
  bk_move m = V.g.opmove[t];
  if (V.g.op[t] == OP_PLAY && cu_mk(m) == CU_MK_MOVE) {
    int from = cu_mfrom(m), to = cu_mto(m), d = s->h[to] - s->h[from];
    if (s->h[from] == 2 && s->h[to] == 3) snprintf(buf, cap, "onto level 3: wins");
    else if (cu_builder_at(s, to, NULL) >= 0) snprintf(buf, cap, cu_turn_gift(s) == CU_TIDE ? "swap places" : "push them on");
    else if (d > 0) snprintf(buf, cap, "up to level %d", s->h[to]);
    else if (d < 0 && cu_turn_gift(s) == CU_DIVER && d <= -2) snprintf(buf, cap, "dive down: wins");
    else if (d < 0) snprintf(buf, cap, s->h[to] ? "down to level %d" : "down to the ground", s->h[to]);
    else if (s->h[to]) snprintf(buf, cap, "across, on level %d", s->h[to]);
    else snprintf(buf, cap, "across, on the ground");
  } else if (V.g.op[t] == OP_PLAY && (cu_mk(m) == CU_MK_BUILD || cu_mk(m) == CU_MK_PREBUILD)) {
    int to = cu_mto(m);
    if (s->h[to] == 3) snprintf(buf, cap, "a cupola caps it");
    else snprintf(buf, cap, "build to level %d", s->h[to] + 1);
  } else if (V.g.op[t] == OP_PLAY && cu_mk(m) == CU_MK_DOME) snprintf(buf, cap, "a cupola on level %d", s->h[cu_mto(m)]);
  else if (V.g.op[t] == OP_CAP) snprintf(buf, cap, "a level or a cupola");
  else if (V.g.op[t] == OP_PICK) snprintf(buf, cap, "this builder");
}

static void draw_plate_labels(const cu_state *s, cw_vec2 sz, float u) {
  (void)s;
  static const char *const NAME[4] = { "Skip", "Level", "Cupola", "Build first" };
  cw_view3d views[1];
  if (cw_canvas_views3d(V.tree, views, 1) < 1) return;
  for (int t = T_SKIP; t < T_TARGETS; t++) {
    if (V.g.op[t] == OP_NONE) continue;
    t3_vec3 at = cw_node3d_position(V.target[t]);
    cw_vec2 p = cw_camera3d_world_to_screen(views[0].camera, views[0].rect, (t3_vec3){ at.x, at.y, at.z + 0.45f }, NULL);
    const char *nm = NAME[t - T_SKIP];
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), nm, &(cw_text_style){ .size = 22 * u });
    PLATE_LABEL_R[t - T_SKIP] = (cw_rect){ p.x - m.width * 0.5f - 10 * u, p.y - 2 * u, m.width + 20 * u, 32 * u };
    cw_r2d_round_rect((cw_rect){ p.x - m.width * 0.5f - 10 * u, p.y - 2 * u, m.width + 20 * u, 32 * u }, 8 * u, 6, rgba(0.06f, 0.08f, 0.11f, 0.82f));
    text(nm, p.x, p.y + 2 * u, 22 * u, rgba(1, 0.97f, 0.88f, 1), CW_ALIGN_CENTER);
  }
  (void)sz;
}

static const char *const HOW[2][9] = {
  { "Be the first to step a builder up onto level 3.",
    "Each turn: choose one of your builders and step it to a space next to it,",
    "up one level at most (down as far as you like).",
    "Then build one level on a space next to where it stands.",
    "A cupola caps a level-3 tower: nobody may stand there.",
    "Cap the towers your rivals could climb. Lit spaces are your choices;",
    "a ghost shows what happens before you take it.",
    "A side that cannot step and build when its turn comes is out.",
    "Four players play in two teams that share their builders." },
  { "Gifts (an optional rule set): each seat holds one.",
    "Gull: a second step.   Mason: a second level on the same space.",
    "Potter: a second build elsewhere.   Diver: dropping two levels wins.",
    "Tide: swap places with a rival.   Surf: push a rival one space on.",
    "Reef: a cupola on any level.   Rigger: build before stepping (no climb).",
    "Keeper: build under your own builder.",
    "Sirocco: after you step up, rivals cannot step up until your next turn.",
    "Gifts that can be skipped show a Skip stone in front of the terrace.",
    "Point at anything, or move the cursor onto it, to read what it is." },
};


static void draw_help(cw_vec2 sz, bool in_play) {
  float u = sz.y / 720.0f;
  cw_rect r = { sz.x * 0.5f - 470 * u, sz.y * 0.15f, 940 * u, 470 * u };
  cw_r2d_round_rect(r, 16 * u, 10, rgba(0.97f, 0.95f, 0.90f, 0.97f));
  cw_r2d_round_rect_lines(r, 16 * u, 3 * u, 10, rgba(0.12f, 0.30f, 0.66f, 1));
  cw_color ink = rgba(0.12f, 0.12f, 0.16f, 1);
  text(help_page == 0 ? "How to play (1 of 2)" : "Gifts (2 of 2)", r.x + 34 * u, r.y + 22 * u, 34 * u, rgba(0.10f, 0.26f, 0.60f, 1), CW_ALIGN_LEFT);
  for (int i = 0; i < 9; i++) text(HOW[help_page][i], r.x + 34 * u, r.y + 82 * u + (float)i * 38 * u, 23 * u, ink, CW_ALIGN_LEFT);
  cw_prompt_text(cw_ui_font_sans(), in_play ? "{left|right} page    {ok} play    {look} look closer" : "{ui_left|ui_right} page    {look} look closer", -1, (cw_vec2){ sz.x * 0.5f, r.y + r.h - 46 * u },
                 23 * u, ink, CW_ALIGN_CENTER);
}

static void draw_setup(cw_vec2 sz, float u) {
  cw_rect r = { sz.x * 0.5f - 400 * u, sz.y * 0.16f, 800 * u, 480 * u };
  cw_r2d_round_rect(r, 16 * u, 10, rgba(0.97f, 0.95f, 0.90f, 0.97f));
  cw_r2d_round_rect_lines(r, 16 * u, 3 * u, 10, rgba(0.12f, 0.30f, 0.66f, 1));
  cw_color ink = rgba(0.12f, 0.12f, 0.16f, 1);
  text("Before you begin", sz.x * 0.5f, r.y + 22 * u, 34 * u, rgba(0.10f, 0.26f, 0.60f, 1), CW_ALIGN_CENTER);
  text("Plain rules are best for a first game. Gifts give each seat one rule to bend.", sz.x * 0.5f, r.y + 78 * u, 22 * u, ink, CW_ALIGN_CENTER);
  int cur = cg_setup_cursor(&V.g);
  static const char *const NAME[S_TARGETS] = { "Plain rules", "With gifts", "Begin" };
  for (int i = 0; i < S_TARGETS; i++) {
    float x, y, w, h;
    cg_setup_rect(i, &x, &y, &w, &h);
    bool chosen = (i == S_PLAIN && !V.g.gifts) || (i == S_GIFTS && V.g.gifts) || i == S_BEGIN;
    cw_r2d_round_rect((cw_rect){ x, y, w, h }, 12 * u, 8, chosen ? rgba(0.12f, 0.30f, 0.66f, 1) : rgba(0.82f, 0.80f, 0.74f, 1));
    if (i == cur) cw_r2d_round_rect_lines((cw_rect){ x - 5 * u, y - 5 * u, w + 10 * u, h + 10 * u }, 15 * u, 4 * u, 8, rgba(0.95f, 0.62f, 0.12f, 1));
    text(NAME[i], x + w * 0.5f, y + h * 0.5f - 15 * u, 28 * u, chosen ? rgba(1, 1, 1, 1) : ink, CW_ALIGN_CENTER);
  }
  /* with gifts: who holds what */
  if (V.g.gifts) {
    for (int i = 0; i < V.g.players; i++) {
      float y = r.y + 150 * u + 0 * u;
      float x = sz.x * 0.5f - 360 * u + (float)i * (720 * u / (float)V.g.players);
      (void)y;
      int side = V.g.players == 4 ? (i & 1) : i;
      gift_icon(V.g.gift[i], (cw_vec2){ x + 18 * u, r.y + 292 * u }, 15 * u);
      text(cg_side_name(side), x + 40 * u, r.y + 268 * u, 20 * u, side == 1 ? rgba(0.15f, 0.2f, 0.4f, 1) : rgba(0.70f, 0.24f, 0.16f, 1), CW_ALIGN_LEFT);
      text(cu_gift_name(V.g.gift[i]), x + 40 * u, r.y + 292 * u, 20 * u, ink, CW_ALIGN_LEFT);
    }
  } else {
    text("Everyone plays by the same rules.", sz.x * 0.5f, r.y + 276 * u, 22 * u, rgba(0.3f, 0.3f, 0.34f, 1), CW_ALIGN_CENTER);
  }
  bk_prompt_plain(cw_ui_font_sans(), "{left|right} {up|down} choose    {ok} take it", cg_setup_seat(&V.g), (cw_vec2){ sz.x * 0.5f, r.y + r.h - 40 * u }, 22 * u, ink,
                 CW_ALIGN_CENTER);
}

static void draw_hud(void) {
  bk_marks_draw(&V.accents, V.cam);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  if (V.g.setup) { draw_setup(sz, u); return; }
  const cu_state *s = cg_state(&V.g);
  if (!s) return;
  draw_seats(s, sz, u);
  char line[160];
  if (cu_terminal(s)) {
    int w = s->winner - 1;
    const char *how = s->win_how == CU_WIN_CLIMB ? "stepped up onto level 3" : s->win_how == CU_WIN_DIVE ? "dived down two levels (Diver)"
                    : s->win_how == CU_WIN_BLOCKED ? "the rival side could not move" : "the last side on the terrace";
    if (V.g.players == 4) snprintf(line, sizeof line, "Team %s wins: %s", cg_side_name(w), how);
    else snprintf(line, sizeof line, "%s wins: %s", cg_side_name(w), how);
    float a = fminf(V.banner_t / 0.6f, 1); /* swells in, never flashes */
    cw_rect b = { sz.x * 0.5f - 380 * u, 92 * u, 760 * u, 110 * u }; /* under the seats: the terrace stays in view */
    cw_r2d_round_rect(b, 14 * u, 8, rgba(0.06f, 0.08f, 0.11f, 0.86f * a));
    text(line, sz.x * 0.5f, b.y + 18 * u, 30 * u, rgba(1.0f, 0.86f, 0.50f, a), CW_ALIGN_CENTER);
    bool any = false;
    for (int i = 0; i < V.g.players; i++) any = any || V.g.level[i] < 0;
    if (any && V.g.over_ticks >= 90) cw_prompt_text(cw_ui_font_sans(), "{ok} play again", -1, (cw_vec2){ sz.x * 0.5f, b.y + 66 * u }, 24 * u, rgba(1, 1, 1, a), CW_ALIGN_CENTER);
    return;
  }
  if (V.g.help) return; /* the card covers the table: nothing else to read */
  GIFT_PANEL_R = (cw_rect){ 0 };
  for (int t = 0; t < T_TARGETS - T_SKIP; t++) PLATE_LABEL_R[t] = (cw_rect){ 0 };
  caption(s, line, sizeof line);
  float cy = SEAT_AREA[0].r.y + SEAT_AREA[0].r.h + 14 * u; /* under the seat panels: 96 at four seats */
  cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), line, &(cw_text_style){ .size = 25 * u });
  CAPTION_R = (cw_rect){ sz.x * 0.5f - m.width * 0.5f - 16 * u, cy - 4 * u, m.width + 32 * u, 38 * u };
  cw_r2d_round_rect(CAPTION_R, 10 * u, 8, rgba(0.06f, 0.08f, 0.11f, 0.72f));
  text(line, sz.x * 0.5f, cy, 25 * u, rgba(1, 0.98f, 0.93f, 1), CW_ALIGN_CENTER);
  if (V.g.last[0]) {
    cw_text_metrics lm = cw_font_measure(cw_ui_font_sans(), V.g.last, &(cw_text_style){ .size = 21 * u });
    cw_r2d_round_rect((cw_rect){ 14 * u, sz.y - 96 * u, lm.width + 28 * u, 34 * u }, 9 * u, 8, rgba(0.06f, 0.08f, 0.11f, 0.62f));
    text(V.g.last, 28 * u, sz.y - 92 * u, 21 * u, rgba(0.95f, 0.95f, 0.92f, 1), CW_ALIGN_LEFT);
  }
  /* the gift of the seat to move, in full, while it is a person's turn */
  bool person = !cg_seat_cpu(&V.g, s->seat);
  if (V.g.gifts && s->gift[s->seat] && s->phase != CU_PH_PLACE) {
    int gg = s->gift[s->seat];
    const char *tx = cu_gift_text(gg);
    cw_text_metrics gm = cw_font_measure(cw_ui_font_sans(), tx, &(cw_text_style){ .size = 21 * u });
    float w = fmaxf(gm.width + 90 * u, 300 * u), x = sz.x - w - 14 * u, y = sz.y - 140 * u;
    GIFT_PANEL_R = (cw_rect){ x, y, w, 76 * u };
    cw_r2d_round_rect((cw_rect){ x, y, w, 76 * u }, 10 * u, 8, rgba(0.06f, 0.08f, 0.11f, 0.78f));
    gift_icon(gg, (cw_vec2){ x + 36 * u, y + 38 * u }, 22 * u);
    text(cu_gift_name(gg), x + 70 * u, y + 8 * u, 25 * u, rgba(1, 0.86f, 0.55f, 1), CW_ALIGN_LEFT);
    text(tx, x + 70 * u, y + 40 * u, 21 * u, rgba(0.95f, 0.95f, 0.92f, 1), CW_ALIGN_LEFT);
  }
  draw_plate_labels(s, sz, u);
  if (person && !V.g.help) {
    char hint[64], prompt[200];
    cursor_hint(s, hint, sizeof hint);
    bool can_back = V.g.cap_cell >= 0 || V.g.first_mode || (s->phase == CU_PH_MOVE && V.g.picked >= 0 && s->mover < 0) || bk_match_can_undo(V.g.match);
    snprintf(prompt, sizeof prompt, "{left|right} {up|down} {prev|next} choose    {ok} %s%s    {help} rules", hint[0] ? hint : "take it", can_back ? "    {back} back" : "");
    cw_text_metrics pm = cw_font_measure(cw_ui_font_sans(), "{left|right} {up|down} {prev|next} choose    {ok} up to level 2    {back} back    {help} rules", &(cw_text_style){ .size = 23 * u });
    cw_r2d_round_rect((cw_rect){ sz.x * 0.5f - pm.width * 0.5f - 30 * u, sz.y - 50 * u, pm.width + 60 * u, 40 * u }, 10 * u, 8, rgba(0.06f, 0.08f, 0.11f, 0.72f));
    cw_prompt_text(cw_ui_font_sans(), prompt, s->seat, (cw_vec2){ sz.x * 0.5f, sz.y - 44 * u }, 23 * u, rgba(1, 1, 1, 0.96f), CW_ALIGN_CENTER);
  }
}

static const char *const CREDIT_LINES[] = {
  "Rules restated in our own words; the island, towers, builders, gifts and text were made for this game, in code.",
  "Built with cartwheel-engine and three.c (MIT). Font: the engine's built-in sans.",
  "Code: MIT",
  NULL,
};
static const bk_credits CREDITS = { .title = "Cupola", .inspired_by = "Inspired by Santorini", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  draw_help(canvas, false);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (screen == CW_SHELL_TITLE && CUPOLA_AUTO && !V.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 1) {
    const char *seats = cw_test_env("CUPOLA_SEATS");
    if (!seats || !*seats) {
      static const int cpu[2] = { 2, 1 };
      cw_shell_start_seats(2, cpu);
      V.started_by_env = true;
    }
  }
  if (screen == CW_SHELL_TITLE) help_page = 0;
  if (screen == CW_SHELL_PAGE && cw_shell_page() == 0) {
    static cw_action left = -1, right = -1;
    if (left < 0) left = cw_action_find("ui_left"), right = cw_action_find("ui_right");
    if (left < 0 || right < 0) CW_FATAL("cupola: the shell's ui_left / ui_right actions are missing");
    for (int p = 0; p < CW_INPUT_MAX_PLAYERS; p++) {
      if (cw_action_just_pressed(p, right)) help_page = 1;
      if (cw_action_just_pressed(p, left)) help_page = 0;
    }
  }
}

static const bk_title TITLE = { .test_env = "CUPOLA_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help = true, help_page = 0;
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  bool play = cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE;
  if (V.playing && play && cw_shell_hud_shown() && !bk_hud_hidden()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
    bk_hud_ground(cw_hex(0x8fb4c4ff), NULL, 0); /* the panels lie on the bright sea and hill: their words lifted for it (bk_contrast.h) */
    draw_hud();
    if (bk_rules_begin(V.g.help && !V.g.setup)) draw_help(cw_r2d_canvas_size(), true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
    cu_tips_draw(&V.g, 1.0f / 60.0f, V.g.setup || V.g.help || !cg_state(&V.g) || cu_terminal(cg_state(&V.g)));
    cw_r2d_end();
  }
  cw_shell_draw();
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Cupola", .subtitle = "climb the towers of the island", .start = start, .pause_items = { "How to play" }, .pause_item = pause_item };
  bk_lobby_desc(&d, 4, NULL, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  cg_init(&V.g);
  cu_tips_init(&V.g); /* after the game's actions: adds look */
  build_scene();
  cs_sound_init();
  cw_debug_i32("cu.phase", &V.phase);
  cw_debug_i32("cu.seat", &V.seat);
  cw_debug_i32("cu.ply", &V.ply);
  cw_debug_i32("cu.winner", &V.winner);
  cw_debug_i32("cu.win_how", &V.win_how);
  cw_debug_i32("cu.matches", &V.matches);
  cw_debug_field("cu.wins", V.wins, CW_DBG_I32, 3);
  cw_debug_i32("cu.cpu_moves", &V.cpu_moves);
  cw_debug_i32("cu.person_moves", &V.person_moves);
  cw_debug_i32("cu.pointer_picks", &V.pointer_picks);
  cw_debug_i32("cu.undos", &V.undos);
  cw_debug_i32("cu.stray", &V.stray);
  cw_debug_i32("cu.help", &V.help);
  cw_debug_i32("cu.setup", &V.setup);
  cw_debug_i32("cu.cursor", &V.cursor_t);
  cw_debug_i32("cu.setup_cursor", &V.setup_cursor);
  cw_debug_i32("cu.gifts", &V.gifts);
  cw_debug_i32("cu.players", &V.nplayers);
  cw_debug_f32("bk.seat_scale", &seat_scale);
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_i32("cu.ghost_shown", &V.ghost_shown);
  cw_debug_i32("cu.drops", &V.drops);
  cw_debug_i32("cu.hops", &V.hops);
  cw_debug_i32("cu.lit", &V.lit_n);
  cw_debug_i32("cu.kinds_used", &V.kinds_used);
  cw_debug_i32("cu.newcomer_moves", &NB.moves);
  cw_debug_field("cu.target_px", V.target_px, CW_DBG_I32, 2 * (T_TARGETS + S_TARGETS));
  cw_debug_field("cu.target_op", V.target_op, CW_DBG_I32, T_TARGETS);
  cw_debug_field("cu.target_kind", V.target_kind, CW_DBG_I32, T_TARGETS);
  cw_debug_field("cu.pad_kinds", V.pad_kinds, CW_DBG_I32, MT_COUNT);
  cw_debug_field("cu.pointer_kinds", V.pointer_kinds, CW_DBG_I32, MT_COUNT);
  cw_debug_field("cu.heights", V.heights, CW_DBG_I32, CU_CELLS);
  cw_debug_u32("cu.hash", &V.hash);
  cw_debug_i32("cu.snd_kinds", &V.snd_kinds);
  cw_debug_i32("cu.snd_plays", &V.snd_plays);
  cw_debug_i32("cu.replaying", &V.replaying);
  cw_debug_i32("cu.replay_done", &V.replay_done);
  cw_debug_i32("cu.replay_match", &V.replay_match);
  cw_debug_i32("cu.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("setup", "setup plain|reef|gull|tide|rigger|mason|place: go on from a test position, seat 0 to choose", cmd_setup);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (cu.replay_match)", cmd_replay);
}

/* ── for the tooltips (tips.c) ──────────────────────────────────────── */
cw_rect cupola_seat_rect(int seat) {
  layout_seats(V.g.players, cw_r2d_canvas_size()); /* fewer seats: grown panels (bk_seat_areas) */
  return seat_panel(seat);
}
cw_rect cupola_gift_panel_rect(void) { return GIFT_PANEL_R; }
cw_rect cupola_caption_rect(void) { return CAPTION_R; }
cw_rect cupola_plate_label_rect(int t) { return PLATE_LABEL_R[t - T_SKIP]; }
void cupola_gift_icon(int gift, cw_vec2 c, float r) { gift_icon(gift, c, r); }
cw_color cupola_side_color(int side) { return side_col(side, 1); }
cw_tree *cupola_tree(void) { return V.tree; }

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Cupola", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update, .update = update,
                              .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
