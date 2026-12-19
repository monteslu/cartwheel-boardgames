/* Bolt Haulers: salvage crews bolt freighters together from scrap modules and fly them along a route of rocks,
 * raiders and markets (rules.h). One shared table: every crew's hull side by side along the near edge, the yard of
 * face-up tiles (build) or the route card in play (flight) in the middle, the route strip with the haulers' tokens
 * along the far edge.
 *
 *   bolthaulers        the game
 *   bolthaulers_auto   CPU crews on every seat, match after match (cart-smoke runs it)
 *
 * The view replays the match's log one entry at a time on a copy of the state (each entry's hash checked against the
 * match's), so a roll that knocks tiles off three hulls at once still shows its rock, its impact and the pieces
 * drifting away. While the view is catching up nobody moves: the CPUs wait and a person's presses are not read, so
 * everyone sees what happened before the next decision. The pacing counts fixed ticks, never the frame clock, so a
 * recording replays the same on every host.
 *
 * Test switches (cw_test_env): BOLTHAULERS_SEATS=p,c1 (bk_lobby_test_start), BOLTHAULERS_SEED=<n>, BOLTHAULERS_FAST=1
 * (short pacing), BOLTHAULERS_ONE_MATCH=1 (the self-playing cart stops after one match), BK_NO_HUD=1 (art frames). */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "sound.h"
#include "tips.h"
#include "view.h"

static const char *const SEAT_NAMES[4] = { "Kite", "Heron", "Gecko", "Finch" };
#define DEBRIS 28
#define ROCKS 4
#define SPARKS 32

typedef struct tile_nodes {
  cw_node root, base, slab, nozzle[2], glow[2], barrel[2], turret, dome, ring, peg[2], truss[2], pip[3], crate[3], dish;
  int design;
} tile_nodes;

typedef struct debris {
  tile_nodes t;
  bool live;
  t3_vec3 p, v, spin_axis;
  float spin, angle, age, life;
  t3_quat base;
} debris;

typedef struct rock {
  bool live, spawned;
  int seat, side, line, kind, cell;
  bool big;
  t3_vec3 from, to;
  cw_node node, bubble, bolt;
  t3_vec3 cannon;
} rock;

static struct {
  bh_game g;
  cw_tree *tree;
  cw_node world, cam;
  tile_nodes cell[BK_MAX_SEATS][BH_CELLS], yard[BH_YARD], fly, ghost;
  cw_node socket[BK_MAX_SEATS][BH_CELLS], board[BK_MAX_SEATS], strip[BK_MAX_SEATS];
  cw_node token[BK_MAX_SEATS], card, plaque[3], opt[BH_MAX_OPTS], target[TG_COUNT], marker;
  bool plaque_on[3], opt_on[BH_MAX_OPTS];
  bk_pose yard_pose[BH_YARD], token_pose[BK_MAX_SEATS];
  debris deb[DEBRIS];
  struct { cw_node n; bool live; t3_vec3 p, v; float age; } spark[SPARKS];
  t3_vec3 jolt_dir[BK_MAX_SEATS];
  float jolt_t[BK_MAX_SEATS];
  rock rk[ROCKS];
  bk_counter credits[BK_MAX_SEATS];
  bk_deltas deltas;
  bk_marks accents;
  /* the view's replay of the log */
  bh_state vs, prev, undo[24];
  int undo_n, log_at, anim_t, anim_len;
  float impact;
  bool entry_live, impacted, fly_live, card_flip, payday, launch, over_shown;
  int fly_seat, fly_cell, fly_design, fly_turn;
  /* sound: what the entry plays when its change lands, the cursor and seat last heard, turns pressed */
  int land_snd, land_seat, snd_tg, snd_turn, snd_chimed, snd_turns;
  t3_vec3 fly_from;
  int last_card;
  float card_t;
  int players;
  bool playing, fresh, started_by_env, fast, one_match;
  uint64_t start_seed;
  int32_t matches_done;
  /* debug */
  int32_t d_phase, d_round, d_turn, d_busy, d_finished, d_winners, d_credits[4], d_moves, d_cpu_moves, d_pad_moves,
      d_pointer_moves, d_kinds_pad, d_kinds_pointer, d_kinds_cpu, d_undos, d_turns, d_cursor, d_knocks, d_rocks_shown,
      d_debris_shown, d_ask, d_nopts, d_hash_lo, d_hash_hi, d_matches, d_players, d_entries, d_held, d_held_kind, d_yard_fits, d_seat_kind[4],
      d_enabled[5], d_opt_kind[BH_MAX_OPTS], d_yard_kind[BH_YARD], d_hull_kinds, d_ghost_shown, d_flips, d_paydays, d_lost[4], d_tiles[4];
  int32_t target_px[2 * TG_COUNT];
} V;

static bh_tips_view TV; /* what the tooltips read this frame (tips.c) */

/* ── helpers ── */

static cw_node mesh(cw_node parent, const char *name, const char *prim, t3_vec3 at, t3_vec3 size, uint32_t rgb, float rough) {
  cw_node m = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, m);
  cw_node_set(m, "primitive", cw_val_enum(prim));
  cw_node_set(m, "size", cw_val_vec3(size.x, size.y, size.z));
  cw_color c = cw_hex(rgb);
  cw_node_set(m, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(m, "roughness", cw_val_float(rough));
  cw_node3d_set_position(m, at);
  return m;
}
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static void set_color(cw_node n, cw_color c) { cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1)); }
static void set_emissive(cw_node n, cw_color c) { cw_node_set(n, "emissive", cw_val_color(c.r, c.g, c.b, 1)); }
static t3_quat yaw(float a) { return t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, a); }
static t3_quat turn_quat(int turn) { return yaw(-(float)turn * (float)M_PI * 0.5f); }
static float ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static t3_vec3 lerp3(t3_vec3 a, t3_vec3 b, float t) { return (t3_vec3){ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t }; }

/* a tile: a thick bevelled slab with the design's face and the 3D parts it carries (a domed cockpit, thruster bells
 * with a glow, cannon turrets and barrels, a deflector dish, battery cells, crates, a girder truss) */
static void tile_make(tile_nodes *t, cw_node parent, const char *name, float scale) {
  char nm[96];
  t->root = cw_node_new("Node3D", name);
  cw_node_add_child(parent, t->root);
  cw_node3d_set_scale(t->root, (t3_vec3){ scale, scale, scale });
  snprintf(nm, sizeof nm, "%s_base", name);
  t->base = mesh(t->root, nm, "BOX", (t3_vec3){ 0, 0.035f, 0 }, (t3_vec3){ BH_TILE + 0.02f, 0.07f, BH_TILE + 0.02f }, 0x2b2724ff, 0.55f);
  cw_node_set(t->base, "metalness", cw_val_float(0.5f));
  cw_node_set(t->base, "cast_shadow", cw_val_bool(true));
  snprintf(nm, sizeof nm, "%s_slab", name);
  t->slab = bk_card_new(t->root, nm, &(bk_card_desc){ .width = BH_TILE - 0.04f, .height = BH_TILE - 0.04f, .thickness = BH_TILE_T, .corner = 0.06f,
                                                       .front = 1, .back = -1, .edge = cw_hex(0x4a423aff), .face_px = 192 });
  cw_node3d_set_position(t->slab, (t3_vec3){ 0, 0.07f + BH_TILE_T * 0.5f, 0 });
  float top = 0.07f + BH_TILE_T;
  for (int i = 0; i < 2; i++) {
    snprintf(nm, sizeof nm, "%s_noz%d", name, i);
    t->nozzle[i] = mesh(t->root, nm, "CYLINDER", (t3_vec3){ 0, top * 0.55f, 0.33f }, (t3_vec3){ 0.24f, 0.2f, 0 }, 0x3e3a37ff, 0.35f);
    cw_node_set(t->nozzle[i], "metalness", cw_val_float(0.8f));
    cw_node_set(t->nozzle[i], "cast_shadow", cw_val_bool(true));
    cw_node3d_set_quaternion(t->nozzle[i], t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (float)M_PI * 0.5f));
    snprintf(nm, sizeof nm, "%s_glow%d", name, i);
    t->glow[i] = mesh(t->root, nm, "CYLINDER", (t3_vec3){ 0, top * 0.55f, 0.435f }, (t3_vec3){ 0.17f, 0.02f, 0 }, 0xff7a20ff, 0.4f);
    cw_node_set(t->glow[i], "emissive", cw_val_color(0.95f, 0.35f, 0.06f, 1));
    cw_node_set(t->glow[i], "cast_shadow", cw_val_bool(false));
    cw_node3d_set_quaternion(t->glow[i], t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (float)M_PI * 0.5f));
    snprintf(nm, sizeof nm, "%s_bar%d", name, i);
    t->barrel[i] = mesh(t->root, nm, "CYLINDER", (t3_vec3){ 0, top + 0.09f, -0.22f }, (t3_vec3){ 0.09f, 0.4f, 0 }, 0x55514dff, 0.3f);
    cw_node_set(t->barrel[i], "metalness", cw_val_float(0.85f));
    cw_node_set(t->barrel[i], "cast_shadow", cw_val_bool(true));
    cw_node3d_set_quaternion(t->barrel[i], t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (float)M_PI * 0.5f));
  }
  snprintf(nm, sizeof nm, "%s_turret", name);
  t->turret = mesh(t->root, nm, "CYLINDER", (t3_vec3){ 0, top + 0.05f, 0.02f }, (t3_vec3){ 0.3f, 0.1f, 0 }, 0x6e3034ff, 0.45f);
  cw_node_set(t->turret, "metalness", cw_val_float(0.4f));
  cw_node_set(t->turret, "cast_shadow", cw_val_bool(true));
  snprintf(nm, sizeof nm, "%s_dome", name);
  t->dome = mesh(t->root, nm, "SPHERE", (t3_vec3){ 0, top, 0 }, (t3_vec3){ 0.4f, 0.4f, 0.4f }, 0x6fb7d8ff, 0.12f);
  cw_node3d_set_scale(t->dome, (t3_vec3){ 1, 0.62f, 1 });
  cw_node_set(t->dome, "cast_shadow", cw_val_bool(true));
  snprintf(nm, sizeof nm, "%s_ring", name);
  t->ring = mesh(t->root, nm, "CYLINDER", (t3_vec3){ 0, top + 0.01f, 0 }, (t3_vec3){ 0.46f, 0.04f, 0 }, 0x8c7a52ff, 0.35f);
  cw_node_set(t->ring, "metalness", cw_val_float(0.8f));
  for (int i = 0; i < 2; i++) {
    snprintf(nm, sizeof nm, "%s_peg%d", name, i);
    t->peg[i] = mesh(t->root, nm, "CYLINDER", (t3_vec3){ i ? 0.12f : -0.12f, top + 0.08f, 0.13f }, (t3_vec3){ 0.1f, 0.16f, 0 }, 0xf0e6d0ff, 0.6f);
    cw_node_set(t->peg[i], "cast_shadow", cw_val_bool(true));
    snprintf(nm, sizeof nm, "%s_truss%d", name, i);
    t->truss[i] = mesh(t->root, nm, "BOX", (t3_vec3){ 0, top + 0.03f, 0 }, (t3_vec3){ 0.06f, 0.06f, 0.6f }, 0x8a8f96ff, 0.4f);
    cw_node_set(t->truss[i], "metalness", cw_val_float(0.7f));
    cw_node_set(t->truss[i], "cast_shadow", cw_val_bool(true));
    cw_node3d_set_quaternion(t->truss[i], yaw(i ? (float)M_PI * 0.25f : -(float)M_PI * 0.25f));
  }
  for (int i = 0; i < 3; i++) {
    snprintf(nm, sizeof nm, "%s_pip%d", name, i);
    t->pip[i] = mesh(t->root, nm, "BOX", (t3_vec3){ -0.14f + 0.14f * (float)i, top + 0.04f, 0 }, (t3_vec3){ 0.1f, 0.08f, 0.3f }, 0x2a3a2aff, 0.4f);
    cw_node_set(t->pip[i], "cast_shadow", cw_val_bool(true));
    snprintf(nm, sizeof nm, "%s_crate%d", name, i);
    t->crate[i] = mesh(t->root, nm, "BOX", (t3_vec3){ 0, top + 0.08f, 0 }, (t3_vec3){ 0.15f, 0.15f, 0.15f }, 0xaaaaaaff, 0.8f);
    cw_node_set(t->crate[i], "cast_shadow", cw_val_bool(true));
  }
  snprintf(nm, sizeof nm, "%s_dish", name);
  t->dish = mesh(t->root, nm, "SPHERE", (t3_vec3){ 0.1f, top + 0.02f, -0.1f }, (t3_vec3){ 0.32f, 0.32f, 0.32f }, 0xb4a8e8ff, 0.25f);
  cw_node3d_set_scale(t->dish, (t3_vec3){ 1, 0.35f, 1 });
  cw_node_set(t->dish, "emissive", cw_val_color(0.18f, 0.12f, 0.4f, 1));
  cw_node_set(t->dish, "cast_shadow", cw_val_bool(true));
  t->design = -1;
}

/* the tile as this cell holds it (design BH_NONE hides it) */
static void tile_show(tile_nodes *t, const bh_cell *c, int seat) {
  bool on = c && c->design != BH_NONE;
  show(t->root, on);
  if (!on) return;
  const bh_design *d = &bh_designs[c->design];
  if (t->design != c->design) {
    bk_card_set_front(t->slab, c->design);
    t->design = c->design;
  }
  int k = d->kind;
  bool eng = k == BH_K_ENGINE || k == BH_K_ENGINE2, gun = k == BH_K_CANNON || k == BH_K_CANNON2;
  int twin = k == BH_K_ENGINE2 || k == BH_K_CANNON2;
  float top = 0.07f + BH_TILE_T;
  for (int i = 0; i < 2; i++) {
    bool n_on = eng && (i == 0 || twin);
    show(t->nozzle[i], n_on), show(t->glow[i], n_on);
    show(t->barrel[i], gun && (i == 0 || twin));
    float dx = twin ? (i ? 0.13f : -0.13f) : 0;
    cw_node3d_set_position(t->nozzle[i], (t3_vec3){ dx, top * 0.55f, 0.33f });
    cw_node_set(t->nozzle[i], "size", cw_val_vec3(twin ? 0.18f : 0.26f, 0.2f, 0));
    cw_node3d_set_position(t->glow[i], (t3_vec3){ dx, top * 0.55f, 0.435f });
    cw_node_set(t->glow[i], "size", cw_val_vec3(twin ? 0.12f : 0.19f, 0.02f, 0));
    cw_node3d_set_position(t->barrel[i], (t3_vec3){ twin ? (i ? 0.08f : -0.08f) : 0, top + 0.09f, -0.22f });
  }
  show(t->turret, gun);
  show(t->dome, k == BH_K_COCKPIT), show(t->ring, k == BH_K_COCKPIT);
  if (k == BH_K_COCKPIT && seat >= 0) {
    cw_color sc = bk_seat_color(seat);
    set_color(t->dome, (cw_color){ 0.35f + sc.r * 0.5f, 0.45f + sc.g * 0.4f, 0.55f + sc.b * 0.4f, 1 });
    set_emissive(t->dome, (cw_color){ sc.r * 0.35f, sc.g * 0.35f, sc.b * 0.35f, 1 });
  }
  bool bunk = k == BH_K_CABIN || k == BH_K_COCKPIT;
  for (int i = 0; i < 2; i++) {
    show(t->peg[i], bunk && c->crew > i);
    if (bunk && seat >= 0) set_color(t->peg[i], bk_seat_color(seat));
    show(t->truss[i], k == BH_K_GIRDER);
  }
  for (int i = 0; i < 3; i++) {
    show(t->pip[i], k == BH_K_BATTERY && i < d->cap);
    if (k == BH_K_BATTERY) {
      bool lit = c->charge > i;
      float x = ((float)i - (float)(d->cap - 1) * 0.5f) * 0.15f;
      cw_node3d_set_position(t->pip[i], (t3_vec3){ x, top + 0.04f, 0 });
      set_color(t->pip[i], lit ? cw_hex(0x7be07bff) : cw_hex(0x24301fff));
      set_emissive(t->pip[i], lit ? (cw_color){ 0.15f, 0.6f, 0.15f, 1 } : (cw_color){ 0, 0, 0, 1 });
    }
    bool cr = k == BH_K_HOLD && i < d->cap && c->cargo[i];
    show(t->crate[i], cr);
    if (cr) {
      set_color(t->crate[i], bh_good_color(c->cargo[i] - 1));
      float x = ((float)i - (float)(d->cap - 1) * 0.5f) * 0.17f;
      cw_node3d_set_position(t->crate[i], (t3_vec3){ x, top + 0.08f, 0 });
    }
  }
  show(t->dish, k == BH_K_SHIELD);
}

/* the seat-area check (tests/seat-shots.mjs): the share of the screen the hull boards cover, the smallest board scale,
 * and the share the seat panels under them cover */
static float seat_cover, seat_scale, seat_hud_cover;

/* ── shell ── */

static int count_players(void) { return V.g.players; }

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("BOLTHAULERS_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.matches_done * 7919u;
  V.fast = cw_test_env("BOLTHAULERS_FAST") != NULL; /* test switches arrive after init: read them at the start */
  V.g.fast = V.fast;
  { const char *hide = cw_test_env("BOLTHAULERS_TEST_HIDE"); V.g.hide_scrap = hide && !strcmp(hide, "scrap"); }
  V.one_match = cw_test_env("BOLTHAULERS_ONE_MATCH") != NULL;
  bh_game_start(&V.g, V.start_seed);
  V.players = count_players();
  /* four hulls side by side need the camera a little higher and further back */
  float far = V.players >= 4 ? 1.21f : 1.0f;
  cw_node3d_set_position(V.cam, (t3_vec3){ 0, 11.2f * far, 7.0f * far + (far - 1) * 0.6f });
  cw_node3d_look_at(V.cam, (t3_vec3){ 0, 0, 0.55f }, (t3_vec3){ 0, 1, 0 });
  bh_new(&V.vs, V.players);
  V.prev = V.vs;
  V.undo_n = 0;
  V.log_at = 0;
  V.entry_live = false;
  V.anim_t = V.anim_len = 0;
  V.fly_live = V.card_flip = V.payday = V.launch = V.over_shown = false;
  V.last_card = -1;
  V.land_snd = -1, V.snd_tg = -1, V.snd_turn = -1, V.snd_chimed = -1, V.snd_turns = V.g.turns_pressed;
  for (int s = 0; s < BK_MAX_SEATS; s++) bk_counter_init(&V.credits[s], 0);
  for (int i = 0; i < DEBRIS; i++) V.deb[i].live = false, show(V.deb[i].t.root, false);
  for (int i = 0; i < ROCKS; i++) V.rk[i].live = false;
  for (int i = 0; i < BH_YARD; i++) V.yard_pose[i] = (bk_pose){ bh_yard_pos(i), t3_quat_identity() };
  for (int s = 0; s < BK_MAX_SEATS; s++) V.token_pose[s] = (bk_pose){ bh_track_pos(0), t3_quat_identity() };
  V.fresh = true;
  V.playing = true;
  cw_input_record_begin();
}

static const char *const CREDIT_LINES[] = {
  "Game design after the inspiration below, rules restated for a shared screen: this repository (MIT).",
  "Tiles, route cards, the table and every piece are drawn by code in games/bolthaulers/src.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  "Logo font (launcher art only): Bungee, SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Bolt Haulers", .inspired_by = "Inspired by Galaxy Trucker (Vlaada Chvatil)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 sz, void *user) {
  (void)user;
  cw_font f = cw_ui_font_sans();
  float w = sz.x * 0.78f, h = sz.y * 0.74f, x = (sz.x - w) * 0.5f, y = sz.y * 0.1f, ts = sz.y * 0.036f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), ts * 0.5f, 8, cw_rgba(0.94f, 0.91f, 0.84f, 0.97f));
  cw_color ink = cw_rgba(0.12f, 0.1f, 0.08f, 1);
  cw_r2d_text(f, "How to play", cw_v2(x, y + ts * 0.6f), &(cw_text_style){ .size = ts * 1.4f, .color = ink, .wrap_width = w, .align = CW_ALIGN_CENTER, .own_backdrop = true });
  static const char *const LINES[] = {
    "BUILD: take a tile from the yard and bolt it to your hull.",
    "A clamp must meet a clamp; a smooth side must meet a smooth side.",
    "{ok} take or bolt on    {turn} turn the tile    {back} put it back",
    "Lock your hull to fly first. Thrusters, cannons, bunks, holds all help.",
    "FLIGHT: route cards come up one at a time. Rocks knock tiles off,",
    "raiders shoot, moons and depots fill your holds. Open clamps cost you.",
    "PAYDAY after each of 3 rounds: finish place, tidiest hull, cargo sold,",
    "minus one credit per tile lost. Most credits after round 3 wins.",
    "{look} look closer at anything the cursor is on",
  };
  for (int i = 0; i < 9; i++)
    cw_prompt_text(f, LINES[i], -1, cw_v2(sz.x * 0.5f, y + ts * (3.4f + 1.75f * (float)i)), ts * 0.78f, ink, CW_ALIGN_CENTER);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef BOLTHAULERS_AUTO
  if (screen == CW_SHELL_TITLE && !V.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 1) {
    static const int cpu[3] = { 2, 1, 0 };
    cw_shell_start_seats(3, cpu);
    V.started_by_env = true;
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = { .test_env = "BOLTHAULERS_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

/* ── the view's replay of the log ── */

static int entry_ticks(int base) { return V.fast ? (base + 3) / 4 : base; }

/* a seat's sounds come from its side of the table */
static float seat_pan(int seat) {
  if (seat < 0 || seat >= V.players) return 0;
  float x = bh_board_pos(V.players, seat).x / 14.0f;
  return x < -0.6f ? -0.6f : x > 0.6f ? 0.6f : x;
}

static void spawn_rock(int seat, int side, int line, bool big, int kind, int cell) {
  for (int i = 0; i < ROCKS; i++) {
    rock *r = &V.rk[i];
    if (r->live) continue;
    r->live = true, r->spawned = false;
    r->seat = seat, r->side = side, r->line = line, r->big = big, r->kind = kind, r->cell = cell;
    /* the line across the board: from outside the frame on the rock's side to the cell it meets (or across) */
    int rr, cc;
    float far = 3.4f;
    t3_vec3 b = bh_board_pos(V.players, seat);
    if (side == BH_N || side == BH_S) cc = line < 0 ? 3 : line, rr = side == BH_N ? -1 : BH_H;
    else rr = line < 0 ? 2 : line, cc = side == BH_E ? BH_W : -1;
    t3_vec3 edge = { b.x + (float)(cc - 3) * BH_CELL, 0.32f, b.z + (float)(rr - 2) * BH_CELL };
    static const float DX[4] = { 0, 1, 0, -1 }, DZ[4] = { -1, 0, 1, 0 };
    r->from = (t3_vec3){ edge.x + DX[side] * far, 0.9f, edge.z + DZ[side] * far };
    if (cell >= 0) r->to = bh_cell_pos(V.players, seat, cell), r->to.y = 0.3f;
    else r->to = (t3_vec3){ edge.x - DX[side] * BH_CELL * 8, 0.3f, edge.z - DZ[side] * BH_CELL * 6 };
    r->cannon = r->to;
    if (kind == BH_HIT_SHOT_DOWN && line >= 0) { /* the cannon on the line that fired */
      const bh_seat *p = &V.vs.s[seat];
      for (int k = 0; k < (side == BH_N || side == BH_S ? BH_H : BH_W); k++) {
        int c = side == BH_N || side == BH_S ? k * BH_W + line : line * BH_W + k;
        if (p->cell[c].design != BH_NONE && bh_barrel_dir(&p->cell[c]) == side) { r->cannon = bh_cell_pos(V.players, seat, c); break; }
      }
    }
    cw_node_set(r->node, "size", cw_val_vec3(big ? 0.42f : 0.24f, big ? 0.42f : 0.24f, big ? 0.42f : 0.24f));
    V.d_rocks_shown++;
    return;
  }
}

static void spawn_debris(int seat, int cell, const bh_cell *c, t3_vec3 push, float speed) {
  for (int i = 0; i < DEBRIS; i++) {
    debris *d = &V.deb[i];
    if (d->live) continue;
    d->live = true;
    d->p = bh_cell_pos(V.players, seat, cell);
    d->p.y = 0.02f;
    d->v = (t3_vec3){ push.x * speed, 1.2f + speed * 0.35f, push.z * speed };
    d->spin_axis = (t3_vec3){ push.z + 0.3f, 0.4f, -push.x + 0.2f };
    float l = sqrtf(d->spin_axis.x * d->spin_axis.x + d->spin_axis.y * d->spin_axis.y + d->spin_axis.z * d->spin_axis.z);
    d->spin_axis.x /= l, d->spin_axis.y /= l, d->spin_axis.z /= l;
    d->spin = 2.5f + speed * 2.0f;
    d->angle = 0;
    d->age = 0;
    d->life = 2.6f;
    d->base = turn_quat(c->turn);
    tile_show(&d->t, c, seat);
    bk_ghost_set(d->t.root, 1.0f);
    V.d_debris_shown++;
    return;
  }
}

/* start showing log entry e: apply it to the view's state and set up what it shows */
static void start_entry(const bk_log_entry *e) {
  /* the last entry's rocks are done: entries that follow on at once must not fly them again (or fill every slot) */
  for (int i = 0; i < ROCKS; i++) V.rk[i].live = false;
  V.prev = V.vs;
  if (e->kind == BK_LOG_UNDO) {
    if (V.undo_n <= 0) CW_FATAL("bolthaulers view: an undo with nothing to take back");
    V.vs = V.undo[--V.undo_n];
  } else {
    if (e->kind == BK_LOG_MOVE) {
      if (V.undo_n == (int)(sizeof V.undo / sizeof V.undo[0])) memmove(V.undo, V.undo + 1, sizeof V.undo[0] * (size_t)--V.undo_n);
      V.undo[V.undo_n++] = V.vs;
    } else V.undo_n = 0; /* no undo past chance */
    bh_apply(&V.vs, e->move, NULL);
  }
  if (bk_hash(&BH_RULES, &V.vs) != e->hash) CW_FATAL("bolthaulers view: the replayed state left the match at log entry %d", e->index);
  V.d_entries++;
  const bh_state *a = &V.prev, *b = &V.vs;
  int len = 0;
  V.impact = 0;
  int k = bh_mv_kind(e->move);
  if (e->kind == BK_LOG_UNDO) len = 10;
  else if (k == BH_MV_TILE) len = a->opening ? 5 : 10;
  else if (k == BH_MV_PICK) len = 12;
  else if (k == BH_MV_PASS) len = 34;
  else if (k == BH_MV_PLACE || k == BH_MV_SCRAP) {
    len = 26, V.impact = 1.0f;
    if (k == BH_MV_PLACE) {
      V.fly_live = true;
      V.fly_seat = a->seat, V.fly_cell = bk_move_field(e->move, 1), V.fly_turn = bk_move_field(e->move, 2), V.fly_design = a->held;
      V.fly_from = bh_yard_pos(a->held_slot);
      V.fly_from.y = 0.9f;
    }
  } else if (k == BH_MV_CARD) {
    len = 84, V.impact = 0.45f, V.card_flip = true, V.card_t = 0, V.d_flips++;
    /* the card shows even when it settles in the same move (a clear lane, fog): the state may hold no card by the next frame */
    V.last_card = bk_move_field(e->move, 1);
  }
  else if (k == BH_MV_LINE) len = 62, V.impact = 0.5f;
  else len = 36, V.impact = 0.45f;
  /* the sound of the move: now, or when its change lands */
  V.land_snd = -1, V.land_seat = a->seat;
  float pan = seat_pan(a->seat);
  if (e->kind == BK_LOG_UNDO) bh_sound_play(BH_SND_BACK, 0.5f, 1.0f, pan);
  else if (k == BH_MV_TILE) bh_sound_play(BH_SND_DEAL, a->opening ? 0.22f : 0.4f, 0.9f + 0.05f * (float)(V.d_entries % 5), 0);
  else if (k == BH_MV_PICK) bh_sound_play(BH_SND_PICK, 0.55f, 1.0f, pan);
  else if (k == BH_MV_PASS) bh_sound_play(BH_SND_CONFIRM, 0.55f, 0.84f, pan);
  else if (k == BH_MV_PLACE) V.land_snd = BH_SND_BOLT;
  else if (k == BH_MV_SCRAP) V.land_snd = BH_SND_SCRAP;
  else if (k == BH_MV_CARD) bh_sound_play(BH_SND_CARD, 0.5f, 1.0f, 0);
  else if (k == BH_MV_MOON) bh_sound_play(BH_SND_CONFIRM, 0.5f, 1.0f, pan), V.land_snd = BH_SND_LAND;
  else if (k == BH_MV_CHARGE || k == BH_MV_YES || k == BH_MV_NO) bh_sound_play(BH_SND_CONFIRM, 0.5f, k == BH_MV_NO ? 0.89f : 1.0f, pan);
  /* rocks and shots: every hull whose hit count moved in this entry */
  int card = a->card != BH_NONE ? a->card : b->card;
  for (int s = 0; s < V.players; s++) {
    if (a->s[s].hit_serial == b->s[s].hit_serial || card == BH_NONE) continue;
    int shot = bh_cards[card].shot[a->card != BH_NONE ? a->fl_shot : 0];
    int total = k == BH_MV_LINE ? bk_move_field(e->move, 1) : a->fl_line;
    int side = shot & 3;
    spawn_rock(s, side, bh_line_of(side, total), (shot & BH_SHOT_BIG) != 0, b->s[s].hit_kind, b->s[s].hit_cell == BH_NONE ? -1 : b->s[s].hit_cell);
    if (V.impact < 0.5f) V.impact = 0.5f;
    if (len < 62) len = 62;
  }
  if (b->phase != BH_P_PICK && b->phase != BH_P_PLACE && b->phase != BH_P_REFILL && (a->phase == BH_P_PICK || a->phase == BH_P_PLACE || a->phase == BH_P_REFILL) && b->round == a->round)
    len += 60, V.launch = true, bh_sound_play(BH_SND_LAUNCH, 0.55f, 1.0f, 0);
  if (b->round != a->round || (b->phase == BH_P_OVER && a->phase != BH_P_OVER)) len += 260, V.payday = true, V.d_paydays++;
  V.anim_len = entry_ticks(len);
  V.anim_t = 0;
  V.impacted = false;
  V.entry_live = true;
}

static void spawn_sparks(t3_vec3 at, t3_vec3 push, int n, uint32_t seed) {
  for (int i = 0; i < SPARKS && n > 0; i++) {
    if (V.spark[i].live) continue;
    seed = seed * 1664525u + 1013904223u;
    float a = (float)(seed >> 8) / 16777216.0f * 6.2831853f;
    seed = seed * 1664525u + 1013904223u;
    float s = 1.0f + (float)(seed >> 8) / 16777216.0f * 1.6f;
    V.spark[i].live = true;
    V.spark[i].age = 0;
    V.spark[i].p = (t3_vec3){ at.x, 0.25f, at.z };
    V.spark[i].v = (t3_vec3){ push.x * 1.5f + cosf(a) * s, 1.4f + s * 0.8f, push.z * 1.5f + sinf(a) * s };
    n--;
  }
}

/* the moment an entry's change lands: tiles fly off, numbers move */
static void land_entry(void) {
  if (V.fly_live) bk_mark_add(&V.accents, BK_BOLT, bh_cell_pos(V.players, V.fly_seat, V.fly_cell));
  const bh_state *a = &V.prev, *b = &V.vs;
  if (V.land_snd >= 0) bh_sound_play((bh_sound)V.land_snd, V.land_snd == BH_SND_BOLT ? 0.7f : 0.55f, 1.0f, seat_pan(V.land_seat));
  for (int i = 0; i < ROCKS; i++) { /* the rock's sound, one per hull it met */
    const rock *r = &V.rk[i];
    if (!r->live) continue;
    float pan = seat_pan(r->seat), pitch = r->big ? 0.85f : 1.0f;
    if (r->kind == BH_HIT_KNOCK) bh_sound_play(BH_SND_THUD, 0.7f, pitch, pan);
    else if (r->kind == BH_HIT_GLANCE) bh_sound_play(BH_SND_TINK, 0.5f, pitch, pan);
    else if (r->kind == BH_HIT_SHOT_DOWN) bh_sound_play(BH_SND_ZAP, 0.5f, pitch, pan);
    else if (r->kind == BH_HIT_DEFLECT) bh_sound_play(BH_SND_SHIELD, 0.5f, 1.0f, pan);
  }
  for (int i = 0; i < ROCKS; i++) { /* a rock stopped by a cannon or a deflector, or glancing off, throws sparks too */
    rock *r = &V.rk[i];
    if (!r->live || r->kind == BH_HIT_MISS || r->kind == BH_HIT_KNOCK) continue;
    spawn_sparks(r->to, (t3_vec3){ 0, 0, 0 }, r->kind == BH_HIT_GLANCE ? 3 : 6, (uint32_t)(i * 31 + V.d_entries * 977));
    if (r->kind == BH_HIT_SHOT_DOWN || r->kind == BH_HIT_DEFLECT) cw_input_rumble(r->seat, 0.25f, 0.2f, 120);
  }
  if (b->round == a->round && b->phase != BH_P_OVER)
    for (int s = 0; s < V.players; s++) {
      int hit = b->s[s].hit_serial != a->s[s].hit_serial && b->s[s].hit_kind == BH_HIT_KNOCK ? b->s[s].hit_cell : -1;
      bool any = false;
      for (int c = 0; c < BH_CELLS; c++)
        if (a->s[s].cell[c].design != BH_NONE && b->s[s].cell[c].design == BH_NONE && !(a->phase == BH_P_PLACE)) {
          t3_vec3 push;
          float speed;
          if (c == hit) {
            int side = -1;
            for (int i = 0; i < ROCKS; i++)
              if (V.rk[i].live && V.rk[i].seat == s) side = V.rk[i].side;
            static const float DX[4] = { 0, 1, 0, -1 }, DZ[4] = { -1, 0, 1, 0 };
            push = side >= 0 ? (t3_vec3){ -DX[side], 0, -DZ[side] } : (t3_vec3){ 0, 0, 1 };
            speed = 3.2f;
          } else { /* drifting away from the cockpit */
            float dx = (float)(c % BH_W - BH_COCKPIT_CELL % BH_W), dz = (float)(c / BH_W - BH_COCKPIT_CELL / BH_W);
            float l = sqrtf(dx * dx + dz * dz);
            push = l > 0 ? (t3_vec3){ dx / l, 0, dz / l } : (t3_vec3){ 0, 0, 1 };
            speed = 0.9f;
          }
          spawn_debris(s, c, &a->s[s].cell[c], push, speed);
          if (c == hit) {
            spawn_sparks(bh_cell_pos(V.players, s, c), push, 8, (uint32_t)(c * 7919 + s * 104729 + V.d_entries));
            V.jolt_dir[s] = push, V.jolt_t[s] = 0; /* the hull recoils from the blow */
          }
          any = true;
        }
      if (any) cw_input_rumble(s, 0.7f, 0.35f, 260); /* the hit, felt on that crew's pad (no screen shake) */
    }
}

static bool view_busy(void) { return V.entry_live || bk_match_log_next(V.g.match) > V.log_at; }

static void view_tick(void) {
  if (V.entry_live) {
    V.anim_t++;
    if (!V.impacted && (float)V.anim_t >= V.impact * (float)V.anim_len) V.impacted = true, land_entry();
    if (V.anim_t >= V.anim_len) V.entry_live = false, V.fly_live = false, V.launch = false, V.payday = false;
    else return;
  }
  bk_log_entry e;
  if (bk_match_log_next(V.g.match) > V.log_at) {
    if (bk_match_log(V.g.match, V.log_at, &e, 1) != 1 || e.index != V.log_at) CW_FATAL("bolthaulers view: log entry %d is gone", V.log_at);
    V.log_at = e.index + 1;
    start_entry(&e);
  }
}

/* the hull shown for a seat now: the state before the entry until its change lands */
static const bh_state *shown(void) { return V.entry_live && !V.impacted ? &V.prev : &V.vs; }

/* ── init ── */

static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"phase\":%d,\"round\":%d,\"busy\":%d}", V.d_phase, V.d_round, V.d_busy);
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Bolt Haulers", .subtitle = "bolt a freighter together, fly it through the rocks", .start = start };
  bk_lobby_desc(&d, 4, SEAT_NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  bh_sound_init();
  bh_actions act;
  static const char *const NAMES[7] = { "left", "right", "up", "down", "ok", "back", "turn" };
  static const char *const BINDS[7] = {
    "pad:left, axis:lx-@0.5", "pad:right, axis:lx+@0.5",
    "pad:up, axis:ly-@0.5", "pad:down, axis:ly+@0.5",
    "pad:south", "pad:east", "pad:west, pad:rshoulder",
  };
  cw_action *acts[7] = { &act.left, &act.right, &act.up, &act.down, &act.ok, &act.back, &act.turn };
  for (int i = 0; i < 7; i++) {
    *acts[i] = cw_action_add(NAMES[i], 0.5f);
    cw_action_bind_text(*acts[i], BINDS[i]);
  }
  tips_init(); /* the look action, after the game's own (on north: west turns the tile) */
  bh_game_init(&V.g, &act);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  cw_node3d_look_at(V.cam, (t3_vec3){ 0, 0, 0.55f }, (t3_vec3){ 0, 1, 0 });
  /* the setting: a salvage dock out in space. The deck of steel plates the hulls are bolted on, its edge, and the
   * starfield with a ringed planet beyond it */
  bk_cards_init(V.tree, bh_paint, NULL);
  bk_cards_mipmapped(true); /* faces on cards seen at a slant stay sharp */
  cw_node edge = mesh(V.world, "DeckEdge", "BOX", (t3_vec3){ 0, -0.3f, 0.35f }, (t3_vec3){ 23.2f, 0.56f, 11.4f }, 0x23262aff, 0.5f);
  cw_node_set(edge, "metalness", cw_val_float(0.6f));
  cw_node deckn = bk_card_new(V.world, "Deck", &(bk_card_desc){ .width = 22.6f, .height = 10.8f, .thickness = 0.04f, .corner = 0.2f,
                                                               .stock = BK_STEEL, .front = BH_FACE_DECK, .back = -1, .face_px = 1024 });
  cw_node3d_set_position(deckn, (t3_vec3){ 0, -0.03f, 0.35f });
  cw_node sky = bk_card_new(V.world, "Stars", &(bk_card_desc){ .width = 80.0f, .height = 26.0f, .thickness = 0.1f, .corner = 0.0f,
                                                              .stock = BK_PLAIN, .front = BH_FACE_STARS, .back = -1, .face_px = 768 });
  cw_node3d_set_position(sky, (t3_vec3){ 0, 4.0f, -14.0f });
  cw_node3d_set_quaternion(sky, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (float)M_PI * 0.5f));
  cw_node lanen = bk_card_new(V.world, "Lane", &(bk_card_desc){ .width = 20.0f, .height = 0.9f, .thickness = 0.03f, .corner = 0.1f,
                                                               .front = BH_FACE_LANE, .back = -1, .face_px = 96 });
  cw_node3d_set_position(lanen, (t3_vec3){ 0, 0.0f, bh_track_pos(0).z });
  char nm[48];
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    snprintf(nm, sizeof nm, "Board%d", s);
    V.board[s] = mesh(V.world, nm, "BOX", (t3_vec3){ 0, -0.004f, 0 }, (t3_vec3){ BH_W * BH_CELL + 0.3f, 0.03f, BH_H * BH_CELL + 0.3f }, 0x131920ff, 0.7f);
    cw_node_set(V.board[s], "receive_shadow", cw_val_bool(true));
    { /* a raised steel rim with a bolt at each corner: the hull frame plate */
      float bw = BH_W * BH_CELL + 0.3f, bd = BH_H * BH_CELL + 0.3f;
      t3_vec3 at[4] = { { 0, 0.04f, -bd * 0.5f }, { 0, 0.04f, bd * 0.5f }, { -bw * 0.5f, 0.04f, 0 }, { bw * 0.5f, 0.04f, 0 } };
      t3_vec3 sz[4] = { { bw + 0.1f, 0.07f, 0.08f }, { bw + 0.1f, 0.07f, 0.08f }, { 0.08f, 0.07f, bd }, { 0.08f, 0.07f, bd } };
      for (int e = 0; e < 4; e++) {
        snprintf(nm, sizeof nm, "Rim%d_%d", s, e);
        cw_node r = mesh(V.board[s], nm, "BOX", at[e], sz[e], 0x3b4044ff, 0.45f);
        cw_node_set(r, "metalness", cw_val_float(0.6f));
        snprintf(nm, sizeof nm, "Bolt%d_%d", s, e);
        cw_node b = mesh(V.board[s], nm, "CYLINDER", (t3_vec3){ (e & 1 ? 0.5f : -0.5f) * bw, 0.08f, (e & 2 ? 0.5f : -0.5f) * bd }, (t3_vec3){ 0.14f, 0.05f, 0 }, 0x8c7a52ff, 0.35f);
        cw_node_set(b, "metalness", cw_val_float(0.8f));
      }
    }
    snprintf(nm, sizeof nm, "Strip%d", s);
    V.strip[s] = mesh(V.world, nm, "BOX", (t3_vec3){ 0, 0.01f, 0 }, (t3_vec3){ BH_W * BH_CELL + 0.3f, 0.02f, 0.12f }, 0xffffffff, 0.6f);
    for (int c = 0; c < BH_CELLS; c++) {
      snprintf(nm, sizeof nm, "Sock%d_%d", s, c);
      V.socket[s][c] = mesh(V.world, nm, "BOX", (t3_vec3){ 0, 0.014f, 0 }, (t3_vec3){ BH_CELL - 0.05f, 0.012f, BH_CELL - 0.05f }, 0x0c1014ff, 0.9f);
      cw_node_set(V.socket[s][c], "receive_shadow", cw_val_bool(true));
      snprintf(nm, sizeof nm, "Tile%d_%d", s, c);
      tile_make(&V.cell[s][c], V.world, nm, 1.0f);
    }
  }
  for (int i = 0; i < BH_YARD; i++) {
    snprintf(nm, sizeof nm, "Yard%d", i);
    tile_make(&V.yard[i], V.world, nm, bh_yard_scale());
  }
  tile_make(&V.fly, V.world, "Fly", 1.0f);
  tile_make(&V.ghost, V.world, "Ghost", 1.0f);
  for (int i = 0; i < DEBRIS; i++) {
    snprintf(nm, sizeof nm, "Debris%d", i);
    tile_make(&V.deb[i].t, V.world, nm, 1.0f);
    show(V.deb[i].t.root, false);
  }
  for (int i = 0; i < ROCKS; i++) {
    snprintf(nm, sizeof nm, "Rock%d", i);
    V.rk[i].node = mesh(V.world, nm, "SPHERE", (t3_vec3){ 0, -5, 0 }, (t3_vec3){ 0.3f, 0.3f, 0.3f }, 0x4a3f35ff, 0.95f);
    cw_node_set(V.rk[i].node, "cast_shadow", cw_val_bool(true));
    cw_node3d_set_scale(V.rk[i].node, (t3_vec3){ 1.0f, 0.82f, 1.1f });
    snprintf(nm, sizeof nm, "Bubble%d", i);
    V.rk[i].bubble = mesh(V.world, nm, "SPHERE", (t3_vec3){ 0, -5, 0 }, (t3_vec3){ 1, 1, 1 }, 0x9f8cf0ff, 0.2f);
    cw_node_set(V.rk[i].bubble, "opacity", cw_val_float(0.3f));
    cw_node_set(V.rk[i].bubble, "cast_shadow", cw_val_bool(false));
    set_emissive(V.rk[i].bubble, (cw_color){ 0.25f, 0.2f, 0.5f, 1 });
    snprintf(nm, sizeof nm, "Bolt%d", i);
    V.rk[i].bolt = mesh(V.world, nm, "BOX", (t3_vec3){ 0, -5, 0 }, (t3_vec3){ 0.07f, 0.07f, 0.34f }, 0xffd27aff, 0.3f);
    set_emissive(V.rk[i].bolt, (cw_color){ 1.0f, 0.62f, 0.2f, 1 });
    show(V.rk[i].node, false), show(V.rk[i].bubble, false), show(V.rk[i].bolt, false);
  }
  for (int i = 0; i < SPARKS; i++) {
    snprintf(nm, sizeof nm, "Spark%d", i);
    V.spark[i].n = mesh(V.world, nm, "BOX", (t3_vec3){ 0, -5, 0 }, (t3_vec3){ 0.06f, 0.06f, 0.06f }, 0xffb45aff, 0.4f);
    set_emissive(V.spark[i].n, (cw_color){ 1.0f, 0.55f, 0.15f, 1 });
    cw_node_set(V.spark[i].n, "cast_shadow", cw_val_bool(false));
    show(V.spark[i].n, false);
  }
  for (int s = 0; s < BK_MAX_SEATS; s++) V.jolt_t[s] = 9;
  for (int s = 0; s < BK_MAX_SEATS; s++) { /* each crew's hauler on the route: a little freighter with its thruster lit */
    snprintf(nm, sizeof nm, "Token%d", s);
    V.token[s] = cw_node_new("Node3D", nm);
    cw_node_add_child(V.world, V.token[s]);
    cw_node body = mesh(V.token[s], "Body", "BOX", (t3_vec3){ 0, 0, 0 }, (t3_vec3){ 0.22f, 0.14f, 0.44f }, 0xffffffff, 0.45f);
    set_color(body, bk_seat_color(s));
    cw_node_set(body, "cast_shadow", cw_val_bool(true));
    cw_node wing = mesh(V.token[s], "Wing", "BOX", (t3_vec3){ 0, -0.02f, 0.06f }, (t3_vec3){ 0.5f, 0.04f, 0.18f }, 0x3a3e44ff, 0.4f);
    cw_node_set(wing, "metalness", cw_val_float(0.6f));
    cw_node nose = mesh(V.token[s], "Nose", "SPHERE", (t3_vec3){ 0, 0.02f, -0.2f }, (t3_vec3){ 0.18f, 0.18f, 0.18f }, 0x9fd8ffff, 0.15f);
    set_emissive(nose, (cw_color){ 0.1f, 0.25f, 0.35f, 1 });
    cw_node jet = mesh(V.token[s], "Jet", "BOX", (t3_vec3){ 0, 0, 0.24f }, (t3_vec3){ 0.14f, 0.08f, 0.04f }, 0xffb060ff, 0.4f);
    set_emissive(jet, (cw_color){ 1.4f, 0.6f, 0.15f, 1 });
  }
  V.card = bk_card_new(V.world, "Card", &(bk_card_desc){ .width = 4.2f, .height = 2.7f, .thickness = 0.04f, .corner = 0.16f,
                                                          .front = BH_FACE_CARD, .back = BK_FACE_BACK, .face_px = 360 });
  for (int i = 0; i < 3; i++) {
    snprintf(nm, sizeof nm, "Plaque%d", i);
    V.plaque[i] = bk_card_new(V.world, nm, &(bk_card_desc){ .width = 1.15f, .height = 0.42f, .thickness = 0.06f, .corner = 0.08f,
                                                             .front = BH_FACE_PLAQUE, .back = -1, .face_px = 96 });
  }
  for (int i = 0; i < BH_MAX_OPTS; i++) {
    snprintf(nm, sizeof nm, "Opt%d", i);
    V.opt[i] = bk_card_new(V.world, nm, &(bk_card_desc){ .width = 2.2f, .height = 0.55f, .thickness = 0.06f, .corner = 0.08f,
                                                          .front = BH_FACE_PLAQUE, .back = -1, .face_px = 96 });
  }
  for (int t = 0; t < TG_COUNT; t++) {
    snprintf(nm, sizeof nm, "Target%d", t);
    V.target[t] = cw_node_new("Node3D", nm);
    cw_node_add_child(V.world, V.target[t]);
  }
  cw_cursors_set_nodes(bk_select_cursors(V.g.sel), V.target, TG_COUNT);
  V.marker = mesh(V.world, "Marker", "BOX", (t3_vec3){ 0, 0.02f, 0 }, (t3_vec3){ 0.66f, 0.02f, 0.66f }, 0xffffffff, 0.4f);
  cw_node_set(V.marker, "layers", cw_val_int(2));
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  if (!bk_ghost_set(V.ghost.root, 0.5f)) CW_FATAL("bolthaulers: the ghost tile has no mesh");
  show(V.ghost.root, false);
  show(V.fly.root, false);
  V.accents.count = 0;
  bk_deltas_init(&V.deltas);
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_f32("bk.seat_scale", &seat_scale);
  cw_debug_f32("bk.seat_hud_cover", &seat_hud_cover);
  cw_debug_i32("bh.phase", &V.d_phase);
  cw_debug_i32("bh.round", &V.d_round);
  cw_debug_i32("bh.turn", &V.d_turn);
  cw_debug_i32("bh.busy", &V.d_busy);
  cw_debug_i32("bh.finished", &V.d_finished);
  cw_debug_i32("bh.winners", &V.d_winners);
  cw_debug_field("bh.credits", V.d_credits, CW_DBG_I32, 4);
  cw_debug_i32("bh.moves", &V.d_moves);
  cw_debug_i32("bh.cpu_moves", &V.d_cpu_moves);
  cw_debug_i32("bh.pad_moves", &V.d_pad_moves);
  cw_debug_i32("bh.pointer_moves", &V.d_pointer_moves);
  cw_debug_i32("bh.kinds_pad", &V.d_kinds_pad);
  cw_debug_i32("bh.kinds_pointer", &V.d_kinds_pointer);
  cw_debug_i32("bh.kinds_cpu", &V.d_kinds_cpu);
  cw_debug_i32("bh.undos", &V.d_undos);
  cw_debug_i32("bh.turns_pressed", &V.d_turns);
  cw_debug_i32("bh.cursor", &V.d_cursor);
  cw_debug_i32("bh.knocks", &V.d_knocks);
  cw_debug_i32("bh.rocks_shown", &V.d_rocks_shown);
  cw_debug_i32("bh.debris_shown", &V.d_debris_shown);
  cw_debug_i32("bh.ask", &V.d_ask);
  cw_debug_i32("bh.nopts", &V.d_nopts);
  cw_debug_i32("bh.hash_lo", &V.d_hash_lo);
  cw_debug_i32("bh.hash_hi", &V.d_hash_hi);
  cw_debug_i32("bh.matches", &V.d_matches);
  cw_debug_i32("bh.players", &V.d_players);
  cw_debug_i32("bh.entries", &V.d_entries);
  cw_debug_i32("bh.held", &V.d_held);
  cw_debug_i32("bh.held_kind", &V.d_held_kind);
  cw_debug_i32("bh.yard_fits", &V.d_yard_fits);
  cw_debug_i32("bh.ghost_shown", &V.d_ghost_shown);
  cw_debug_i32("bh.flips", &V.d_flips);
  cw_debug_i32("bh.paydays", &V.d_paydays);
  cw_debug_field("bh.seat_kind", V.d_seat_kind, CW_DBG_I32, 4);
  cw_debug_field("bh.lost", V.d_lost, CW_DBG_I32, 4);
  cw_debug_field("bh.tiles", V.d_tiles, CW_DBG_I32, 4);
  cw_debug_field("bh.enabled", V.d_enabled, CW_DBG_I32, 5);
  cw_debug_field("bh.opt_kind", V.d_opt_kind, CW_DBG_I32, BH_MAX_OPTS);
  cw_debug_field("bh.yard_kind", V.d_yard_kind, CW_DBG_I32, BH_YARD);
  cw_debug_i32("bh.hull_kinds", &V.d_hull_kinds);
  cw_debug_field("bh.target_px", V.target_px, CW_DBG_I32, 2 * TG_COUNT);
  cw_debug_command("status", "status: phase, round, busy", cmd_status);
}

/* where each target sits now (the cursors hop between these points) */
static void place_targets(void) {
  const bh_state *st = bh_game_state(&V.g);
  int seat = st->seat;
  for (int i = 0; i < BH_YARD; i++) cw_node3d_set_position(V.target[TG_YARD + i], bh_yard_pos(i));
  for (int s = 0; s < BK_MAX_SEATS; s++)
    for (int c = 0; c < BH_CELLS; c++)
      cw_node3d_set_position(V.target[TG_CELL + s * BH_CELLS + c], s < V.players ? bh_cell_pos(V.players, s, c) : (t3_vec3){ 0, -9, 0 });
  for (int i = 0; i < 3; i++) cw_node3d_set_position(V.target[TG_LOCK + i], bh_plaque_pos(V.players, seat, i));
  for (int i = 0; i < BH_MAX_OPTS; i++) cw_node3d_set_position(V.target[TG_OPT + i], bh_opt_pos(i, V.g.nopts > 0 ? V.g.nopts : 1));
}

static void publish(void) {
  const bh_state *st = bh_game_state(&V.g);
  V.d_phase = st->phase, V.d_round = st->round, V.d_turn = bh_game_turn(&V.g), V.d_busy = view_busy();
  V.d_finished = bh_game_over(&V.g) && !view_busy() ? 1 : 0;
  V.d_winners = bh_winners(st);
  for (int s = 0; s < 4; s++) {
    V.d_credits[s] = s < V.players ? st->s[s].credits : 0;
    V.d_seat_kind[s] = s < V.players ? (int)V.g.seat[s].kind * 10 + V.g.seat[s].level : -1;
    V.d_lost[s] = s < V.players ? st->s[s].lost : 0;
    bh_stats h;
    bh_hull_stats(&st->s[s], &h);
    V.d_tiles[s] = s < V.players ? h.tiles : 0;
  }
  V.d_moves = st->moves;
  V.d_cpu_moves = V.g.cpu_moves, V.d_pad_moves = V.g.pad_moves, V.d_pointer_moves = V.g.pointer_moves;
  V.d_kinds_pad = V.g.kinds_pad, V.d_kinds_pointer = V.g.kinds_pointer, V.d_kinds_cpu = V.g.kinds_cpu;
  V.d_undos = V.g.undos, V.d_turns = V.g.turns_pressed;
  V.d_cursor = bh_game_cursor(&V.g);
  V.d_knocks = st->knocks;
  V.d_ask = st->phase == BH_P_DECIDE ? st->ask : 0;
  V.d_nopts = V.g.nopts;
  uint64_t h = bk_match_hash(V.g.match);
  V.d_hash_lo = (int32_t)(uint32_t)h, V.d_hash_hi = (int32_t)(uint32_t)(h >> 32);
  V.d_matches = V.matches_done;
  V.d_players = V.players;
  V.d_held = st->held == BH_NONE ? -1 : st->held;
  V.d_held_kind = st->held == BH_NONE ? -1 : bh_designs[st->held].kind;
  for (int i = 0; i < BH_MAX_OPTS; i++) V.d_opt_kind[i] = i < V.g.nopts ? bh_mv_kind(V.g.opts[i]) : 0;
  for (int i = 0; i < BH_YARD; i++) V.d_yard_kind[i] = st->yard[i] == BH_NONE ? -1 : bh_designs[st->yard[i]].kind;
  V.d_yard_fits = 0; /* the yard tiles that fit the hull of the seat to move (the focus panel says when one does not) */
  for (int i = 0; i < BH_YARD; i++) {
    bk_move mv[BK_MAX_MOVES];
    if (st->phase == BH_P_PICK && st->yard[i] != BH_NONE && bh_place_options(st, st->seat, st->yard[i], mv, BK_MAX_MOVES)) V.d_yard_fits |= 1 << i;
  }
  V.d_hull_kinds = 0;
  for (int c = 0; c < BH_CELLS; c++)
    if (st->s[st->seat].cell[c].design != BH_NONE) V.d_hull_kinds |= 1 << bh_designs[st->s[st->seat].cell[c].design].kind;
  memset(V.d_enabled, 0, sizeof V.d_enabled);
  for (int t = 0; t < TG_COUNT; t++)
    if (bk_select_enabled(V.g.sel, t)) V.d_enabled[t / 32] |= (int32_t)(1u << (t % 32));
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  if (!V.playing) return;
  if (V.fresh) { V.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < BK_MAX_SEATS; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  place_targets();
  view_tick();
  if (view_busy()) {
    for (int s = 0; s < V.players; s++)
      if (bh_game_is_cpu(&V.g, s)) cw_input_set_actions(s, NULL, 0);
  } else bh_game_tick(&V.g);
  for (int t = 0; t < TG_COUNT; t++) {
    cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), 0, t);
    V.target_px[2 * t] = (int32_t)lroundf(q.x), V.target_px[2 * t + 1] = (int32_t)lroundf(q.y);
  }
  if (V.g.turns_pressed != V.snd_turns) V.snd_turns = V.g.turns_pressed, bh_sound_play(BH_SND_TURN, 0.5f, 1.0f, seat_pan(bh_game_turn(&V.g)));
  if (bh_game_over(&V.g) && !view_busy()) {
    if (!V.over_shown) V.over_shown = true, V.matches_done++, bh_sound_play(BH_SND_FANFARE, 0.6f, 1.0f, 0);
    if (V.g.over_ticks > 300) {
#ifdef BOLTHAULERS_AUTO
      if (!V.one_match) start(V.players, NULL);
#else
      for (int p = 0; p < BK_MAX_SEATS; p++)
        if (cw_action_just_pressed(p, V.g.act.ok)) { start(V.players, NULL); break; }
#endif
    }
  }
  publish();
}

/* ── per frame ── */

static void update_tiles(float dt) {
  const bh_state *sh = shown();
  const bh_state *real = &V.vs;
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    bool seat_on = s < V.players;
    t3_vec3 b = bh_board_pos(V.players, s);
    show(V.board[s], seat_on), show(V.strip[s], seat_on);
    float bs = seat_on ? bh_board_scale(V.players, s) : 1; /* two seats: bigger boards, tiles and all */
    if (seat_on) {
      cw_node3d_set_position(V.board[s], (t3_vec3){ b.x, -0.004f, b.z });
      cw_node3d_set_scale(V.board[s], (t3_vec3){ bs, 1, bs });
      cw_node3d_set_position(V.strip[s], (t3_vec3){ b.x, 0.078f, b.z - (BH_H * BH_CELL * 0.5f + 0.15f) * bs });
      cw_node3d_set_scale(V.strip[s], (t3_vec3){ bs, 1, bs });
      cw_color c = bk_seat_color(s);
      set_color(V.strip[s], c);
      set_emissive(V.strip[s], (cw_color){ c.r * 0.25f, c.g * 0.25f, c.b * 0.25f, 1 });
      /* the hull plate takes a wash of its seat's colour: whose hull is whose reads from across the table */
      set_color(V.board[s], (cw_color){ 0.075f + (c.r - 0.075f) * 0.5f, 0.098f + (c.g - 0.098f) * 0.5f, 0.125f + (c.b - 0.125f) * 0.5f, 1 });
    }
    for (int c = 0; c < BH_CELLS; c++) {
      bool on = seat_on && bh_in_frame(sh->round, c);
      show(V.socket[s][c], on);
      if (on) {
        t3_vec3 p = bh_cell_pos(V.players, s, c);
        cw_node3d_set_position(V.socket[s][c], (t3_vec3){ p.x, 0.014f, p.z });
        cw_node3d_set_scale(V.socket[s][c], (t3_vec3){ bs, 1, bs });
      }
      const bh_cell *x = seat_on ? &sh->s[s].cell[c] : NULL;
      tile_nodes *t = &V.cell[s][c];
      tile_show(t, x, s);
      if (x && x->design != BH_NONE) {
        t3_vec3 p = bh_cell_pos(V.players, s, c);
        if (V.jolt_t[s] < 0.8f) { /* a damped recoil of the whole hull, felt on the pad too; the camera never moves */
          float k = 0.09f * expf(-6.0f * V.jolt_t[s]) * sinf(V.jolt_t[s] * 22.0f);
          p.x += V.jolt_dir[s].x * k, p.z += V.jolt_dir[s].z * k;
        }
        cw_node3d_set_position(t->root, p);
        cw_node3d_set_quaternion(t->root, turn_quat(x->turn));
        cw_node3d_set_scale(t->root, (t3_vec3){ bs, bs, bs });
      }
    }
  }
  for (int s = 0; s < BK_MAX_SEATS; s++) V.jolt_t[s] += dt;
  for (int i = 0; i < SPARKS; i++) { /* sparks: arc out, shrink and are gone (no flash) */
    if (!V.spark[i].live) { show(V.spark[i].n, false); continue; }
    V.spark[i].age += dt;
    V.spark[i].v.y -= 7.0f * dt;
    V.spark[i].p.x += V.spark[i].v.x * dt, V.spark[i].p.y += V.spark[i].v.y * dt, V.spark[i].p.z += V.spark[i].v.z * dt;
    float life = 1 - V.spark[i].age / 0.7f;
    if (life <= 0 || V.spark[i].p.y < 0) { V.spark[i].live = false; show(V.spark[i].n, false); continue; }
    show(V.spark[i].n, true);
    cw_node3d_set_position(V.spark[i].n, V.spark[i].p);
    cw_node3d_set_scale(V.spark[i].n, (t3_vec3){ life, life, life });
  }
  /* the yard: tiles rest in their slots, the taken one hovers over its slot */
  bool building = real->phase == BH_P_PICK || real->phase == BH_P_PLACE || real->phase == BH_P_REFILL;
  for (int i = 0; i < BH_YARD; i++) {
    int d = sh->yard[i];
    bool held = sh->phase == BH_P_PLACE && sh->held_slot == i && sh->held != BH_NONE;
    if (held) d = sh->held;
    bh_cell c = { .design = (uint8_t)(building ? d : BH_NONE) };
    if (held && V.fly_live) c.design = BH_NONE;
    tile_show(&V.yard[i], &c, -1);
    bk_pose to = { bh_yard_pos(i), yaw(0) };
    if (held) to.pos.y = 0.55f, to.rot = t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -0.35f);
    V.yard_pose[i] = bk_pose_approach(V.yard_pose[i], to, 9.0f, dt);
    cw_node3d_set_position(V.yard[i].root, V.yard_pose[i].pos);
    cw_node3d_set_quaternion(V.yard[i].root, V.yard_pose[i].rot);
  }
  /* a tile flying from the yard onto a hull: an arc, then it lands with a small settle */
  show(V.fly.root, V.fly_live);
  if (V.fly_live) {
    float p = (float)V.anim_t / (float)(V.anim_len > 0 ? V.anim_len : 1);
    bh_cell c = { .design = (uint8_t)V.fly_design, .turn = (uint8_t)V.fly_turn };
    tile_show(&V.fly, &c, V.fly_seat);
    t3_vec3 to = bh_cell_pos(V.players, V.fly_seat, V.fly_cell);
    float e = ease(p / 0.85f);
    t3_vec3 at = lerp3(V.fly_from, to, e);
    at.y = (1 - e) * V.fly_from.y + sinf(e * (float)M_PI) * 1.2f;
    if (p > 0.85f) at.y = 0.06f * sinf((p - 0.85f) / 0.15f * (float)M_PI); /* the settle */
    cw_node3d_set_position(V.fly.root, at);
    float fs = 1 + (bh_board_scale(V.players, V.fly_seat) - 1) * e; /* lands at its board's size */
    cw_node3d_set_scale(V.fly.root, (t3_vec3){ fs, fs, fs });
    cw_node3d_set_quaternion(V.fly.root, t3_quat_slerp(yaw(0), turn_quat(V.fly_turn), e));
  }
  /* debris: tumbling off the hull, sliding on the mat, then sinking out of sight */
  for (int i = 0; i < DEBRIS; i++) {
    debris *d = &V.deb[i];
    if (!d->live) continue;
    d->age += dt;
    d->v.y -= 9.0f * dt;
    d->p.x += d->v.x * dt, d->p.y += d->v.y * dt, d->p.z += d->v.z * dt;
    if (d->p.y < 0.0f) {
      d->p.y = 0;
      d->v.y = -d->v.y * 0.35f;
      d->v.x *= 0.7f, d->v.z *= 0.7f;
      d->spin *= 0.6f;
    }
    d->angle += d->spin * dt;
    float fade = d->age > d->life - 0.7f ? (d->life - d->age) / 0.7f : 1;
    if (fade <= 0) { d->live = false; show(d->t.root, false); continue; }
    bk_ghost_set(d->t.root, fade);
    cw_node3d_set_position(d->t.root, (t3_vec3){ d->p.x, d->p.y - (1 - fade) * 0.15f, d->p.z });
    cw_node3d_set_quaternion(d->t.root, t3_quat_multiply(t3_quat_from_axis_angle(d->spin_axis, d->angle), d->base));
  }
}

static void update_rocks(void) {
  float p = V.entry_live ? (float)V.anim_t / (float)(V.anim_len > 0 ? V.anim_len : 1) : 1;
  float imp = V.impact > 0 ? V.impact : 0.5f;
  for (int i = 0; i < ROCKS; i++) {
    rock *r = &V.rk[i];
    if (!r->live) { show(r->node, false), show(r->bubble, false), show(r->bolt, false); continue; }
    if (!V.entry_live) { r->live = false; continue; }
    float t = p / imp; /* 0..1 the approach, past 1 what follows */
    t3_vec3 at;
    bool rock_on = true, bubble_on = false, bolt_on = false;
    if (t <= 1) at = lerp3(r->from, r->to, t), at.y = r->from.y + (r->to.y - r->from.y) * t;
    else {
      float u = (t - 1) / (1 / imp - 1);
      t3_vec3 dir = { r->to.x - r->from.x, 0, r->to.z - r->from.z };
      switch (r->kind) {
      case BH_HIT_GLANCE: /* skips off sideways */
        at = (t3_vec3){ r->to.x + dir.z * 0.25f * u, 0.3f + u * 0.8f, r->to.z - dir.x * 0.25f * u };
        break;
      case BH_HIT_DEFLECT:
        at = (t3_vec3){ r->to.x - dir.x * 0.3f * u, 0.3f + u * 1.2f, r->to.z - dir.z * 0.3f * u };
        bubble_on = u < 1;
        {
          float sw = u < 0.3f ? u / 0.3f : 1 - (u - 0.3f) / 0.7f; /* swells, then fades */
          float sc = 0.6f + 0.5f * (u < 0.3f ? u / 0.3f : 1);
          cw_node3d_set_position(r->bubble, (t3_vec3){ r->to.x, 0.25f, r->to.z });
          cw_node3d_set_scale(r->bubble, (t3_vec3){ sc, sc * 0.7f, sc });
          cw_node_set(r->bubble, "opacity", cw_val_float(0.35f * sw));
        }
        break;
      case BH_HIT_SHOT_DOWN:
        rock_on = u < 0.2f;
        at = r->to;
        break;
      default: /* a knock or a miss: the rock carries on and sinks away */
        at = (t3_vec3){ r->to.x + dir.x * 0.25f * u, 0.3f - u * 0.3f, r->to.z + dir.z * 0.25f * u };
        rock_on = r->kind == BH_HIT_MISS || u < 0.6f;
        break;
      }
    }
    if (r->kind == BH_HIT_SHOT_DOWN && t > 0.6f && t < 1.05f) { /* the cannon's bolt meets it */
      float u = (t - 0.6f) / 0.4f;
      t3_vec3 meet = lerp3(r->from, r->to, 0.95f);
      t3_vec3 b = lerp3((t3_vec3){ r->cannon.x, 0.3f, r->cannon.z }, meet, u);
      cw_node3d_set_position(r->bolt, b);
      float a = atan2f(meet.x - r->cannon.x, meet.z - r->cannon.z);
      cw_node3d_set_quaternion(r->bolt, yaw(a));
      bolt_on = true;
    }
    show(r->node, rock_on), show(r->bubble, bubble_on), show(r->bolt, bolt_on);
    cw_node3d_set_position(r->node, at);
    cw_node3d_set_quaternion(r->node, t3_quat_from_axis_angle((t3_vec3){ 0.3f, 1, 0.2f }, p * 9.0f));
  }
}

static void update_flight(float dt) {
  const bh_state *st = &V.vs;
  bool flight = st->phase == BH_P_DRAW || st->phase == BH_P_DECIDE || st->phase == BH_P_ROLL || V.payday;
  /* the route card: shown through the flight; a new one lifts, turns over and settles */
  int card = st->card != BH_NONE ? st->card : V.last_card;
  if (st->card != BH_NONE) V.last_card = st->card;
  if (!flight) V.last_card = -1, card = -1;
  show(V.card, card >= 0);
  if (card >= 0) {
    bk_card_set_front(V.card, BH_FACE_CARD + card);
    t3_vec3 at = bh_card_pos();
    bk_pose pose = { { at.x, 0.03f, at.z }, t3_quat_identity() };
    if (V.card_flip) {
      V.card_t += dt / (V.fast ? 0.2f : 0.7f);
      if (V.card_t >= 1) V.card_flip = false, V.card_t = 1;
      pose = bk_card_flip_pose(pose, V.card_t, 0.9f, true);
    }
    cw_node3d_set_position(V.card, pose.pos);
    cw_node3d_set_quaternion(V.card, pose.rot);
  }
  /* tokens on the route strip */
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    bool on = s < V.players;
    show(V.token[s], on);
    if (!on) continue;
    int same = 0;
    for (int o = 0; o < s; o++) same += st->s[o].pos == st->s[s].pos;
    t3_vec3 p = bh_track_pos(st->s[s].pos);
    bk_pose to = { { p.x, 0.16f + 0.2f * (float)same, p.z }, yaw(-(float)M_PI * 0.5f) };
    if (!st->s[s].flying && flight) to.rot = t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, 1.2f), to.rot), to.pos.z += 0.55f;
    V.token_pose[s] = bk_pose_approach(V.token_pose[s], to, 6.0f, dt);
    cw_node3d_set_position(V.token[s], V.token_pose[s].pos);
    cw_node3d_set_quaternion(V.token[s], V.token_pose[s].rot);
  }
}

static void update_controls(void) {
  const bh_state *st = bh_game_state(&V.g);
  int turn = bh_game_turn(&V.g);
  bool idle = !view_busy() && turn >= 0;
  bool person = idle && !bh_game_is_cpu(&V.g, turn);
  bool cpu = idle && bh_game_is_cpu(&V.g, turn);
  for (int i = 0; i < 3; i++) {
    bool on = (idle || cpu) && bk_select_enabled(V.g.sel, TG_LOCK + i);
    show(V.plaque[i], on);
    V.plaque_on[i] = on;
    if (on) cw_node3d_set_position(V.plaque[i], bh_plaque_pos(V.players, st->seat, i));
  }
  for (int i = 0; i < BH_MAX_OPTS; i++) {
    bool on = idle && i < V.g.nopts;
    show(V.opt[i], on);
    V.opt_on[i] = on;
    if (on) cw_node3d_set_position(V.opt[i], bh_opt_pos(i, V.g.nopts));
  }
  /* the ghost: where the held tile would go, see-through, at the chosen turn */
  bool ghost = person && st->phase == BH_P_PLACE && V.g.ui_cell >= 0;
  if (!ghost && cpu && st->phase == BH_P_PLACE) { /* a CPU's intended spot shows too, once it is walking there */
    bk_move m = bh_game_cpu_intent(&V.g);
    if (bh_mv_kind(m) == BH_MV_PLACE && V.g.ui_cell >= 0) ghost = true;
  }
  show(V.ghost.root, ghost);
  if (ghost) {
    bh_cell c = { .design = st->held, .turn = (uint8_t)V.g.ui_turn };
    tile_show(&V.ghost, &c, st->seat);
    bk_ghost_set(V.ghost.root, 0.5f);
    t3_vec3 p = bh_cell_pos(V.players, st->seat, V.g.ui_cell);
    p.y = 0.08f + 0.03f * sinf((float)cw_time() * 2.5f);
    cw_node3d_set_position(V.ghost.root, p);
    float gk = bh_board_scale(V.players, st->seat);
    cw_node3d_set_scale(V.ghost.root, (t3_vec3){ gk, gk, gk });
    cw_node3d_set_quaternion(V.ghost.root, turn_quat(V.g.ui_turn));
    V.d_ghost_shown++;
  }
  /* the cursor's mark: a slab in the seat's colour under the target */
  int tg = idle ? bk_select_target(V.g.sel, turn) : -1;
  if (tg >= 0 && V.snd_tg >= 0 && tg != V.snd_tg && turn == V.snd_turn) bh_sound_play(BH_SND_HOP, cpu ? 0.25f : 0.4f, 1.0f, seat_pan(turn));
  if (tg >= 0) V.snd_tg = tg, V.snd_turn = turn;
  if (person && V.snd_chimed != turn) bh_sound_play(BH_SND_CHIME, 0.4f, 1.0f, seat_pan(turn));
  V.snd_chimed = person ? turn : idle ? -1 : V.snd_chimed;
  show(V.marker, tg >= 0);
  if (tg >= 0) {
    t3_vec3 at = cw_node3d_position(V.target[tg]);
    float w = 0.66f, h = 0.66f;
    if (tg >= TG_CELL && tg < TG_CELL + BK_MAX_SEATS * BH_CELLS) w = h = 0.66f * bh_board_scale(V.players, (tg - TG_CELL) / BH_CELLS);
    if (tg < TG_CELL) w = h = 0.66f * bh_yard_scale();
    else if (tg >= TG_LOCK && tg < TG_OPT) w = 1.3f, h = 0.56f;
    else if (tg >= TG_OPT) w = 2.36f, h = 0.7f;
    cw_node_set(V.marker, "size", cw_val_vec3(w, 0.02f, h));
    cw_node3d_set_position(V.marker, (t3_vec3){ at.x, 0.006f, at.z });
    cw_color c = bk_seat_color(turn);
    float pulse = 0.4f + 0.15f * sinf((float)cw_time() * 2.0f); /* a slow swell, not a flash */
    set_color(V.marker, c);
    set_emissive(V.marker, (cw_color){ c.r * pulse, c.g * pulse, c.b * pulse, 1 });
  }
}

static void update(void *user, double dt) {
  (void)user;
  if (!V.playing || !V.g.match) return;
  float fdt = (float)dt;
  const bh_state *st = &V.vs;
  for (int s = 0; s < V.players; s++) {
    if (st->s[s].credits != V.credits[s].target && (!V.entry_live || V.impacted)) {
      int gain = st->s[s].credits - V.credits[s].target;
      if (gain > 0) bh_sound_play(BH_SND_COIN, 0.45f, 1.0f + 0.06f * (float)s, seat_pan(s));
      bk_counter_set(&V.credits[s], st->s[s].credits);
      cw_vec2 sz = cw_r2d_canvas_size();
      t3_vec3 b = bh_board_pos(V.players, s);
      cw_vec2 p = cw_camera3d_world_to_screen(V.cam, (cw_rect){ 0, 0, sz.x, sz.y }, (t3_vec3){ b.x, 0, b.z - 2.0f }, NULL);
      bk_deltas_add(&V.deltas, p, gain, bk_seat_color(s));
    }
    bk_counter_update(&V.credits[s], fdt);
  }
  bk_deltas_update(&V.deltas, fdt);
  bk_select_update(V.g.sel, fdt);
  int turn = bh_game_turn(&V.g);
  if (turn >= 0 && !bh_game_is_cpu(&V.g, turn) && !view_busy()) bk_select_pointer(V.g.sel, turn, V.tree);
  update_tiles(fdt);
  update_rocks();
  update_flight(fdt);
  update_controls();
}

/* ── the HUD ── */

static cw_vec2 to_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(V.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

static void text_c(cw_font f, const char *s, cw_vec2 at, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.08f, .outline_color = cw_rgba(0, 0, 0, 0.85f) };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  cw_r2d_text(f, s, cw_v2(at.x - m.width * 0.5f, at.y), &st);
}

static void panel(cw_rect r, float ts) { cw_r2d_round_rect(r, ts * 0.4f, 8, cw_rgba(0.06f, 0.07f, 0.08f, 0.86f)); }

static cw_rect side_panel(int s, float *ts);
static void seat_cover_measure(cw_vec2 sz) {
  seat_cover = seat_hud_cover = 0, seat_scale = 9;
  for (int s = 0; s < V.players; s++) {
    t3_vec3 b = bh_board_pos(V.players, s);
    float k = bh_board_scale(V.players, s), hx = (BH_W * BH_CELL + 0.3f) * 0.5f * k, hz = (BH_H * BH_CELL + 0.3f) * 0.5f * k;
    cw_vec2 q[4] = { to_screen((t3_vec3){ b.x - hx, 0, b.z - hz }), to_screen((t3_vec3){ b.x + hx, 0, b.z - hz }), to_screen((t3_vec3){ b.x + hx, 0, b.z + hz }), to_screen((t3_vec3){ b.x - hx, 0, b.z + hz }) };
    float a2 = 0;
    for (int i = 0; i < 4; i++) a2 += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
    seat_cover += fabsf(a2) * 0.5f / (sz.x * sz.y);
    float ts = sz.y * 0.034f * k;
    if (bh_seat_panel_beside(V.players)) {
      float t2 = sz.y * 0.034f;
      cw_rect r = side_panel(s, &t2);
      seat_hud_cover += r.w * r.h / (sz.x * sz.y);
    } else
      seat_hud_cover += ts * (V.players >= 4 ? 11.8f : 13.4f) * ts * 2.5f / (sz.x * sz.y);
    seat_scale = fminf(seat_scale, k);
  }
}
/* two seats: the seat's panel stands beside its board's outer edge (left of the left board, right of the right one),
 * from the board's back edge down; its words at the board's scale, held to what the room beside the board allows (the
 * board's edge leans outward toward the camera) */
static cw_rect side_panel(int s, float *ts) {
  float k = bh_board_scale(V.players, s), hx = (BH_W * BH_CELL + 0.3f) * 0.5f * k, hz = (BH_H * BH_CELL + 0.3f) * 0.5f * k;
  t3_vec3 b = bh_board_pos(V.players, s);
  float side = s == 0 ? -1.0f : 1.0f, ex = b.x + side * (hx + 0.05f);
  cw_vec2 sz = cw_r2d_canvas_size(), top = to_screen((t3_vec3){ ex, 0, b.z - hz });
  float t = *ts * k, w = 0, h = 0, x = 0;
  for (int it = 0; it < 12; it++, t *= 0.94f) {
    w = t * 5.0f, h = t * 7.9f;
    float edge = top.x; /* the board's edge at the panel's foot */
    for (float z = b.z - hz; z <= b.z + hz; z += 0.05f) {
      cw_vec2 p = to_screen((t3_vec3){ ex, 0, z });
      edge = p.x;
      if (p.y >= top.y + h) break;
    }
    x = s == 0 ? edge - 10 - w : edge + 10;
    if (x >= sz.x * 0.01f && x + w <= sz.x * 0.99f) break;
  }
  *ts = t;
  return cw_rect_make(x, top.y, w, h);
}
static void seat_hud(int s, float ts) {
  bool beside = bh_seat_panel_beside(V.players);
  cw_rect side = beside ? side_panel(s, &ts) : (cw_rect){ 0 };
  if (!beside) ts *= bh_board_scale(V.players, s); /* the panel and its words at its board's scale */
  cw_font f = cw_ui_font_sans();
  const bh_state *st = &V.vs;
  const bh_seat *p = &shown()->s[s];
  t3_vec3 b = bh_board_pos(V.players, s);
  cw_vec2 top = to_screen((t3_vec3){ b.x, 0, b.z + (BH_H * BH_CELL * 0.5f + 0.28f) * bh_board_scale(V.players, s) });
  cw_color col = bk_seat_color(s);
  char line[64];
  const bk_seat *seat = &V.g.seat[s];
  snprintf(line, sizeof line, "%s", SEAT_NAMES[s]);
  const char *level = seat->kind == BK_SEAT_CPU ? cw_shell_cpu_level_label((cw_shell_cpu_level)seat->level) : seat->kind == BK_SEAT_HOT ? "Shared pad" : "";
  float w = ts * (V.players >= 4 ? 11.8f : 13.4f);
  cw_rect r = beside ? side : cw_rect_make(top.x - w * 0.5f, top.y, w, ts * 2.5f);
  TV.panel[s] = r;
  panel(r, ts);
  if (bh_game_turn(&V.g) == s && !bh_game_over(&V.g)) cw_r2d_round_rect_lines(r, ts * 0.4f, ts * 0.12f, 8, col);
  cw_text_style nm = { .size = ts * 0.85f, .color = col, .own_backdrop = true };
  cw_text_metrics nmw = cw_r2d_text(f, line, cw_v2(r.x + ts * 0.4f, r.y + ts * 0.15f), &nm);
  cw_text_style lvs = { .size = ts * 0.62f, .color = cw_rgba(0.85f, 0.85f, 0.85f, 1), .own_backdrop = true };
  if (level[0]) cw_r2d_text(f, level, beside ? cw_v2(r.x + ts * 0.4f, r.y + ts * 1.1f) : cw_v2(r.x + ts * 0.75f + nmw.width, r.y + ts * 0.35f), &lvs);
  /* credits, big, with the coin */
  float cx = beside ? r.x + ts * 0.85f : r.x + r.w - ts * 2.9f, cy = beside ? r.y + ts * 2.45f : r.y + ts * 0.62f;
  bh_icon(BH_ICON_COIN, cw_v2(cx, cy), ts * 0.9f, cw_hex(0xe3b43cff));
  TV.credits[s] = cw_rect_make(cx - ts * 0.55f, cy - ts * 0.62f, ts * 2.7f, ts * 1.24f);
  snprintf(line, sizeof line, "%d", bk_counter_value(&V.credits[s]));
  cw_r2d_text(f, line, cw_v2(cx + ts * 0.6f, cy - ts * 0.57f), &(cw_text_style){ .size = ts * 1.05f, .color = CW_WHITE, .own_backdrop = true });
  /* the hull's figures, icon first */
  bh_stats h;
  bh_hull_stats(p, &h);
  bool flying = st->phase == BH_P_DRAW || st->phase == BH_P_DECIDE || st->phase == BH_P_ROLL;
  int crew = flying ? h.crew : h.bunks;
  int vals[5] = { h.thrust1 + 2 * h.engines2, (h.fire_half + 4 * h.cannons2) / 2, crew, h.holds, h.exposed };
  int icons[5] = { BH_ICON_THRUST, BH_ICON_FIRE, BH_ICON_CREW, BH_ICON_CARGO, BH_ICON_CLAMP };
  cw_color ic[5] = { cw_hex(0xf09a4aff), cw_hex(0xe06a6aff), cw_hex(0x8fd8dcff), cw_hex(0xd8b886ff), cw_hex(0xd8b04aff) };
  for (int i = 0; i < 5; i++) {
    float x = r.x + ts * 0.75f + (float)i * ts * (V.players >= 4 ? 2.15f : 2.45f), y = r.y + ts * 1.78f;
    if (beside) x = r.x + ts * (i % 2 ? 2.85f : 0.85f), y = r.y + ts * (3.75f + 1.3f * (float)(i / 2)); /* two to a row down the panel */
    bh_icon(icons[i], cw_v2(x, y), ts * 0.78f, ic[i]);
    TV.fig[s][i] = cw_rect_make(x - ts * 0.45f, y - ts * 0.55f, beside ? ts * 1.9f : ts * (V.players >= 4 ? 2.05f : 2.35f), ts * 1.1f);
    snprintf(line, sizeof line, "%d", vals[i]);
    cw_r2d_text(f, line, cw_v2(x + ts * 0.52f, y - ts * 0.5f), &(cw_text_style){ .size = ts * 0.88f, .color = CW_WHITE, .own_backdrop = true });
  }
  if (st->phase != BH_P_OVER) {
    const char *tag = NULL;
    if (p->locked && !flying && (st->phase == BH_P_PICK || st->phase == BH_P_PLACE || st->phase == BH_P_REFILL)) {
      static char buf[32];
      snprintf(buf, sizeof buf, "Locked  %d%s", p->lock_rank + 1, p->lock_rank == 0 ? "st" : p->lock_rank == 1 ? "nd" : p->lock_rank == 2 ? "rd" : "th");
      tag = buf;
    } else if (!p->locked && p->catchup != BH_NONE && !flying) tag = "Last builder";
    else if (flying && !p->flying) tag = p->out == BH_OUT_THRUST ? "Out: no thrust" : p->out == BH_OUT_COCKPIT ? "Out: cockpit lost" : "Out: no crew";
    if (tag) { /* a pill on the panel's top edge */
      cw_text_style ts2 = { .size = ts * 0.68f, .color = cw_hex(0x15171aff), .own_backdrop = true };
      cw_text_metrics tm = cw_font_measure(f, tag, &ts2);
      cw_rect pr = cw_rect_make(r.x + r.w - tm.width - ts * 1.1f, r.y - ts * 0.62f, tm.width + ts * 0.8f, ts * 0.95f);
      cw_r2d_round_rect(pr, ts * 0.45f, 8, col);
      cw_r2d_text(f, tag, cw_v2(pr.x + ts * 0.4f, pr.y + ts * 0.08f), &ts2);
    }
  }
}

static void focus_panel(float ts) {
  cw_font f = cw_ui_font_sans();
  cw_vec2 sz = cw_r2d_canvas_size();
  const bh_state *st = bh_game_state(&V.g);
  int turn = bh_game_turn(&V.g);
  char lines[4][96];
  int n = 0;
  const char *title = NULL;
  char tbuf[64];
  (void)st, (void)turn;
  int design = -1; /* a tile's words are its tooltip's (tips.c): this panel keeps the route card's rules in view */
  if (V.vs.card != BH_NONE || V.last_card >= 0) {
    int card = V.vs.card != BH_NONE ? V.vs.card : V.last_card;
    snprintf(tbuf, sizeof tbuf, "%s", bh_cards[card].name);
    title = tbuf;
    n = bh_card_help(card, lines);
  }
  if (!title) return;
  bool wide = design < 0; /* a route card: a wide, short panel beside the card, clear of the hulls */
  float w = wide ? sz.x * 0.375f : ts * 14.0f, inner = w - ts;
  cw_text_style body = { .size = ts * 0.68f, .color = CW_WHITE, .wrap_width = inner, .own_backdrop = true };
  float hl[4], total = 0;
  for (int i = 0; i < n; i++) hl[i] = cw_font_measure(f, lines[i], &body).height, total += hl[i] + ts * 0.15f;
  cw_rect r = cw_rect_make(wide ? sz.x * 0.612f : sz.x - w - ts * 0.4f, sz.y * 0.29f, w, ts * 1.75f + total + ts * 0.3f);
  TV.focus = r;
  panel(r, ts);
  cw_r2d_text(f, title, cw_v2(r.x + ts * 0.5f, r.y + ts * 0.3f), &(cw_text_style){ .size = ts * 0.95f, .color = cw_hex(0xf2d27aff), .own_backdrop = true });
  float y = r.y + ts * 1.6f;
  for (int i = 0; i < n; i++) cw_r2d_text(f, lines[i], cw_v2(r.x + ts * 0.5f, y), &body), y += hl[i] + ts * 0.15f;
}

static void labels(float ts) {
  cw_font f = cw_ui_font_sans();
  const bh_state *st = bh_game_state(&V.g);
  static const char *const PL[3] = { "Lock hull", "Scrap", "Turn" };
  for (int i = 0; i < 3; i++)
    if (V.plaque_on[i]) text_c(f, PL[i], cw_v2(to_screen(cw_node3d_position(V.plaque[i])).x, to_screen(cw_node3d_position(V.plaque[i])).y - ts * 0.42f), ts * 0.78f, CW_WHITE);
  for (int i = 0; i < V.g.nopts; i++) {
    if (!V.opt_on[i]) continue;
    char lab[40];
    bh_option_label(&V.g, i, lab, sizeof lab);
    cw_vec2 p = to_screen(cw_node3d_position(V.opt[i]));
    text_c(f, lab, cw_v2(p.x, p.y - ts * 0.42f), ts * 0.72f, CW_WHITE);
  }
  (void)st;
  /* the route strip's ends and the round */
  cw_vec2 a = to_screen(bh_track_pos(0)), b = to_screen(bh_track_pos(BH_TRACK - 1));
  text_c(f, "Start", cw_v2(a.x, a.y - ts * 1.7f), ts * 0.7f, cw_rgba(1, 1, 1, 0.8f));
  text_c(f, "Market", cw_v2(b.x, b.y - ts * 1.7f), ts * 0.7f, cw_rgba(1, 1, 1, 0.8f));
}

static void payday_panel(float ts) {
  cw_font f = cw_ui_font_sans();
  cw_vec2 sz = cw_r2d_canvas_size();
  const bh_state *st = &V.vs;
  float w = ts * 26, h = ts * (4.2f + 1.3f * (float)V.players);
  cw_rect r = cw_rect_make((sz.x - w) * 0.5f, sz.y * 0.16f, w, h);
  panel(r, ts);
  char line[96];
  int rd = st->phase == BH_P_OVER ? BH_ROUNDS : st->round;
  snprintf(line, sizeof line, "Payday, round %d", rd);
  text_c(f, line, cw_v2(sz.x * 0.5f, r.y + ts * 0.4f), ts * 1.1f, cw_hex(0xf2d27aff));
  static const char *const COLS[5] = { "Finish", "Tidiest", "Cargo", "Lost", "Total" };
  for (int c = 0; c < 5; c++) text_c(f, COLS[c], cw_v2(r.x + ts * (9.5f + 3.3f * (float)c), r.y + ts * 2.0f), ts * 0.7f, cw_rgba(1, 1, 1, 0.75f));
  for (int s = 0; s < V.players; s++) {
    const bh_seat *p = &st->s[s];
    float y = r.y + ts * (3.2f + 1.3f * (float)s);
    cw_r2d_text(f, SEAT_NAMES[s], cw_v2(r.x + ts * 0.8f, y), &(cw_text_style){ .size = ts * 0.85f, .color = bk_seat_color(s), .own_backdrop = true });
    int v[5] = { p->pay_place, p->pay_tidy, p->pay_cargo, p->pay_lost, p->credits };
    for (int c = 0; c < 5; c++) {
      snprintf(line, sizeof line, c < 4 && v[c] > 0 ? "+%d" : "%d", v[c]);
      text_c(f, line, cw_v2(r.x + ts * (9.5f + 3.3f * (float)c), y), ts * 0.85f, c == 4 ? cw_hex(0xf2d27aff) : CW_WHITE);
    }
  }
}

static void hud(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  float ts = sz.y * 0.034f;
  const bh_state *st = bh_game_state(&V.g);
  TV.key_on = TV.round_on = false, TV.focus = TV.prompt = (cw_rect){ 0, 0, 0, 0 };
  for (int s = 0; s < V.players; s++) seat_hud(s, ts);
  seat_cover_measure(sz);
  labels(ts);
  bk_marks_draw(&V.accents, V.cam);
  bk_deltas_draw(&V.deltas, f, ts * 1.2f);
  /* the round and phase, top left */
  char line[96];
  const bh_state *vs = &V.vs;
  bool flight = vs->phase == BH_P_DRAW || vs->phase == BH_P_DECIDE || vs->phase == BH_P_ROLL;
  if (vs->phase != BH_P_OVER) {
    if (flight) snprintf(line, sizeof line, "Round %d of 3: flight, %d card%s to come", vs->round + 1, vs->cards_left, vs->cards_left == 1 ? "" : "s");
    else snprintf(line, sizeof line, "Round %d of 3: build", vs->round + 1);
    cw_text_metrics rm = cw_r2d_text(f, line, cw_v2(ts * 0.7f, ts * 0.5f), &(cw_text_style){ .size = ts * 0.9f, .color = CW_WHITE, .outline_width = ts * 0.08f });
    TV.round = cw_rect_make(ts * 0.5f, ts * 0.4f, rm.width + ts * 0.4f, ts * 1.1f), TV.round_on = true;
    TV.key_on = true;
    /* the key to the hull figures under each crew's name */
    static const char *const KEY[5] = { "thrust", "firepower", "crew", "cargo space", "open clamps" };
    static const int KI[5] = { BH_ICON_THRUST, BH_ICON_FIRE, BH_ICON_CREW, BH_ICON_CARGO, BH_ICON_CLAMP };
    static const uint32_t KC[5] = { 0xf09a4aff, 0xe06a6aff, 0x8fd8dcff, 0xd8b886ff, 0xd8b04aff };
    float kx = ts * 0.9f, ky = ts * 2.15f;
    cw_r2d_round_rect(cw_rect_make(ts * 0.35f, ky - ts * 0.55f, ts * 26.5f, ts * 1.15f), ts * 0.4f, 8, cw_rgba(0.05f, 0.06f, 0.08f, 0.72f));
    for (int i = 0; i < 5; i++) {
      bh_icon(KI[i], cw_v2(kx, ky), ts * 0.7f, cw_hex(KC[i]));
      cw_text_metrics km = cw_r2d_text(f, KEY[i], cw_v2(kx + ts * 0.5f, ky - ts * 0.45f), &(cw_text_style){ .size = ts * 0.72f, .color = CW_WHITE, .own_backdrop = true });
      TV.key[i] = cw_rect_make(kx - ts * 0.45f, ky - ts * 0.55f, km.width + ts * 1.1f, ts * 1.1f);
      kx += km.width + ts * 1.5f;
    }
  }
  if (V.launch) text_c(f, "Launch!", cw_v2(sz.x * 0.5f, sz.y * 0.3f), ts * 2.0f, cw_hex(0xf2d27aff));
  if (V.payday && V.impacted) payday_panel(ts);
  focus_panel(ts);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  cw_vec2 at = cw_v2(sz.x * 0.5f, ts * 3.25f);
  TV.prompt = cw_rect_make(sz.x * 0.25f, at.y - ts * 0.6f, sz.x * 0.5f, ts * 1.3f);
  int turn = bh_game_turn(&V.g);
  if (bh_game_over(&V.g) && !view_busy()) {
    int w = bh_winners(st);
    char who[64] = "";
    for (int s = 0; s < V.players; s++)
      if (w >> s & 1) { if (who[0]) strncat(who, " and ", sizeof who - strlen(who) - 1); strncat(who, SEAT_NAMES[s], sizeof who - strlen(who) - 1); }
    int best = -999;
    for (int s = 0; s < V.players; s++) if (st->s[s].credits > best) best = st->s[s].credits;
    snprintf(line, sizeof line, "%s %s with %d credits", who, __builtin_popcount((unsigned)w) > 1 ? "share the win" : "wins", best);
    payday_panel(ts);
    float bw = ts * 22, by = sz.y * 0.16f + ts * (4.6f + 1.3f * (float)V.players);
    panel(cw_rect_make((sz.x - bw) * 0.5f, by, bw, ts * 3.4f), ts);
    text_c(f, line, cw_v2(sz.x * 0.5f, by + ts * 0.5f), ts * 1.3f, cw_hex(0xf2d27aff));
    if (V.g.over_ticks > 300) cw_prompt_text(f, "{ok} play again", -1, cw_v2(sz.x * 0.5f, by + ts * 2.1f), ts * 0.8f, ink, CW_ALIGN_CENTER);
    return;
  }
  if (turn < 0 || view_busy()) return;
  if (bh_game_is_cpu(&V.g, turn)) {
    snprintf(line, sizeof line, "%s is %s", SEAT_NAMES[turn], st->phase == BH_P_DECIDE ? "deciding" : "building");
    cw_prompt_text(f, line, turn, at, ts * 0.85f, ink, CW_ALIGN_CENTER);
    return;
  }
  const char *p = "";
  char buf[128];
  if (st->phase == BH_P_PICK) p = bk_select_enabled(V.g.sel, TG_LOCK) ? "%s: {ok} take a tile from the yard, or lock your hull" : "%s: {ok} take a tile from the yard";
  else if (st->phase == BH_P_PLACE) p = "%s: {ok} bolt it on    {turn} turn it    {back} put it back";
  else if (st->phase == BH_P_DECIDE) {
    static const char *const ASK[6] = { "", "%s: charge twin thrusters?    {ok} choose", "%s: charge twin cannons?    {ok} choose",
                                        "%s: {ok} choose", "%s: a rock is coming!    {ok} choose", "%s: land on a moon?    {ok} choose" };
    p = ASK[st->ask < 6 ? st->ask : 3];
  }
  snprintf(buf, sizeof buf, p, SEAT_NAMES[turn]);
  cw_prompt_text(f, buf, turn, at, ts * 0.85f, ink, CW_ALIGN_CENTER);
}

/* the tooltip: the seat to play's cursor (a person's), or the pointer */
static void tips(float dt) {
  TV.g = &V.g, TV.shown = shown(), TV.players = V.players, TV.busy = view_busy(), TV.names = SEAT_NAMES, TV.to_screen = to_screen;
  const bh_state *st = &V.vs;
  bool flight = st->phase == BH_P_DRAW || st->phase == BH_P_DECIDE || st->phase == BH_P_ROLL || V.payday;
  TV.card = flight ? (st->card != BH_NONE ? st->card : V.last_card) : -1;
  for (int s = 0; s < BK_MAX_SEATS; s++) TV.token[s] = cw_node3d_position(V.token[s]);
  for (int i = 0; i < 3; i++) TV.plaque_on[i] = V.plaque_on[i], TV.plaque[i] = cw_node3d_position(V.plaque[i]);
  for (int i = 0; i < BH_MAX_OPTS; i++) TV.opt_on[i] = V.opt_on[i], TV.opt[i] = cw_node3d_position(V.opt[i]);
  tips_frame(&TV, dt);
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 0;
  last = now;
  if (V.playing && (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE) && cw_shell_hud_shown() && !bk_hud_hidden()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
    hud();
    tips(dt);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Bolt Haulers", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
