/* Northlight Fair: the app. The shell (lobby, pause, settings), the table in 3D (a wool cloth on a walnut table, the
 * row of stalls, the season's sky board, the bag, the bell, seal stones and goods drawn once into textures), the HUD
 * (bids, what the row is worth to each trader, each trader's ledger) and the flow from the how-to-play card through
 * three seasons to the results. Rules live in rules.c and the match in game.c; this file only reads them.
 *
 *   northlightfair        the game
 *   northlightfair_auto   computer traders on every seat (Hard, Normal, Easy), match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): NF_SEATS=p,c1 (bk_lobby_test_start), NF_SEED=<n>, NF_ONE_MATCH=1 (hold the results of
 * one match), NF_SKIP_HOWTO=1 (no how-to card at the start), NF_ART_CAM=1 (the launcher art's low camera), NF_FAST=1 (computer traders think and press without pauses), BK_NO_HUD=1 (art frames). Controls:
 * NF_TEST_STALE_LEDGER=1 (a ledger that never follows the rules), NF_TEST_WORTH_ZERO=1 (a row worth shown as 0),
 * NF_TEST_HIDE=draw|call|bid|pass (the table never offers that kind of move, though the rules allow it).
 * Debug command `replay`: the match so far again from its own recording (nf.replay_match, nf.replay_hash_match). */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "boardkit/bk_view.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"

#define PI 3.14159265f
#define NFLY 16

enum { FLOW_HOWTO, FLOW_PLAY, FLOW_SEASON, FLOW_RESULTS };

static const char *const SEAT_NAMES[NF_MAX_SEATS] = { "Ylva", "Bjorn", "Saga", "Eirik" };

typedef struct flyer { bool live; int kind; t3_vec3 from, to; float t, dur; bool shrink; } flyer;

static struct {
  nf_game g;
  cw_tree *tree;
  cw_node world, cam, row_board, sky_board, mat[NF_MAX_SEATS], pass_plaque, pedestal;
  cw_node bag, bag_neck, bag_tie, bell, bell_lip, bell_handle, bell_knob;
  cw_node ring[20], track[NF_TRACK], light[NF_LIGHTS], fly_node[NFLY], stone[14], ghost_stone, ghost_tile, marker, glow[TG_COUNT], target[TG_COUNT];
  float track_t[NF_TRACK], light_t[NF_LIGHTS]; /* arrival 0..1 (1 at rest) */
  flyer fly[NFLY];
  bk_pose stone_pose[14];
  float glow_k[TG_COUNT], bell_swing, bag_bob;
  cw_font display, text;
  int flow, players, match_no, flow_ticks, results_ticks;
  bk_seat seats[NF_MAX_SEATS];
  bool in_match, fresh, built;
  uint64_t start_seed;
  int start_flow;
  nf_state prev;      /* the rules state after the last tick (the tick's changes become animations) */
  nf_state season_at; /* the state the season card shows (just after a season's scoring) */
  int season_done;    /* the season the card is for (0..2) */
  bk_counter score[NF_MAX_SEATS];
  bk_deltas deltas;
  bk_marks accents;
  cw_vec2 canvas;
  float t;
  cw_sound snd[5]; /* tock (a good lands), clack (stones change hands), bell, chime (a season scored), thump (a hazard) */
  bool sound_ok;
  int art_cam; /* 1: the art camera switch is still to be read (NF_ART_CAM, launcher art: low over the row) */
  int want_snd[5]; /* sounds the tick asked for, played in the frame */
} V;

/* debug fields (nf.*): what gates and bots read */
static struct {
  int32_t ticks, flow, in_match, players, phase, turn, season, track_n, lights, high, high_seat, bidder, caller, moves, sales, finished, winners,
      cpu_seat, cursor, ignored, match_no, bag;
  int32_t score[NF_MAX_SEATS], worth[NF_MAX_SEATS], worth_shown[NF_MAX_SEATS], up[NF_MAX_SEATS], bid[NF_MAX_SEATS];
  int32_t by_pad[NF_KIND_N], by_pointer[NF_KIND_N], by_cpu[NF_KIND_N];
  int32_t enabled[TG_COUNT], target_px[2 * TG_COUNT];
  int32_t ledger_rules[NF_MAX_SEATS * NF_KINDS], ledger_shown[NF_MAX_SEATS * NF_KINDS], ledger_mismatch, worth_mismatch;
  int32_t ghost_shown, lot_panel, season_cards, settled;
  uint32_t hash_lo, hash_hi;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
} D;

static struct {
  int32_t replaying;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t len;
} R;

static bool test_on(const char *name) {
  const char *v = cw_test_env(name);
  return v && *v && strcmp(v, "0") != 0;
}

/* ── helpers ── */

static cw_node mesh(cw_node parent, const char *name, const char *prim, t3_vec3 at, t3_vec3 size, uint32_t rgb, float rough, float metal) {
  cw_node m = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, m);
  cw_node_set(m, "primitive", cw_val_enum(prim));
  cw_node_set(m, "size", cw_val_vec3(size.x, size.y, size.z));
  cw_color c = cw_hex(rgb);
  cw_node_set(m, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(m, "roughness", cw_val_float(rough));
  cw_node_set(m, "metalness", cw_val_float(metal));
  cw_node_set(m, "cast_shadow", cw_val_bool(true));
  cw_node_set(m, "receive_shadow", cw_val_bool(true));
  cw_node3d_set_position(m, at);
  return m;
}
static void set_visible(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 lerp3(t3_vec3 a, t3_vec3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static float ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
static const t3_quat FACE_UP = { 0, 0, 0, 1 };
static t3_quat face_down(void) { return t3_quat_from_axis_angle((t3_vec3){ 0, 0, 1 }, PI); }
static const nf_state *st_now(void) { return nf_game_state(&V.g); }
static cw_vec2 screen_of(t3_vec3 p) { return cw_camera3d_world_to_screen(V.cam, cw_rect_make(0, 0, V.canvas.x, V.canvas.y), p, NULL); }
static const char *seat_name(int s) { return s >= 0 && s < NF_MAX_SEATS ? SEAT_NAMES[s] : "?"; }

#define ROW_Y 0.1f   /* the row board's top */
#define TILE_T 0.09f /* a tile's thickness */

/* ── the table ── */

static cw_node card(const char *name, float w, float h, float thick, float corner, int front, int back, int px, uint32_t edge) {
  return bk_card_new(V.world, name, &(bk_card_desc){ .width = w, .height = h, .thickness = thick, .corner = corner, .front = front, .back = back,
                                                      .face_px = px, .edge = cw_hex(edge) });
}

static void build_table(void) {
  mesh(V.world, "Table", "BOX", v3(0, -0.24f, 0.6f), v3(18.4f, 0.44f, 11.2f), 0x3a2414ff, 0.55f, 0);
  /* the wool cloth (its weave and border painted once), and the night behind the fair */
  cw_node cloth = card("Cloth", 17.4f, 10.3f, 0.03f, 0.2f, FACE_CLOTH, FACE_PLAIN_BACK, 640, 0x0f2a33ff);
  cw_node3d_set_position(cloth, v3(0, -0.015f, 0.6f));
  cw_node sky = card("Backdrop", 34.0f, 11.0f, 0.05f, 0.01f, FACE_BACKDROP, FACE_PLAIN_BACK, 512, 0x05080cff);
  cw_node3d_set_position(sky, v3(0, 3.6f, -9.0f));
  cw_node3d_set_quaternion(sky, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, PI * 0.5f));
  /* lanterns at the far corners, each with its own warm light; firewood and a tankard at the edges */
  for (int i = 0; i < 2; i++) {
    float x = i ? 7.85f : -7.85f, z = -3.85f;
    char nm[24];
    snprintf(nm, sizeof nm, "LanternBase%d", i);
    mesh(V.world, nm, "BOX", v3(x, 0.06f, z), v3(0.62f, 0.12f, 0.62f), 0x26211dff, 0.5f, 0.6f);
    snprintf(nm, sizeof nm, "LanternGlass%d", i);
    cw_node g = mesh(V.world, nm, "CYLINDER", v3(x, 0.5f, z), v3(0.46f, 0.76f, 0.46f), 0xffd9a0ff, 0.2f, 0);
    cw_node_set(g, "emissive", cw_val_color(1.6f, 1.0f, 0.45f, 1));
    cw_node_set(g, "cast_shadow", cw_val_bool(false));
    for (int k = 0; k < 4; k++) { /* iron corner bars */
      snprintf(nm, sizeof nm, "LanternBar%d%d", i, k);
      mesh(V.world, nm, "BOX", v3(x + (k & 1 ? 0.25f : -0.25f), 0.5f, z + (k & 2 ? 0.25f : -0.25f)), v3(0.06f, 0.8f, 0.06f), 0x26211dff, 0.5f, 0.6f);
    }
    snprintf(nm, sizeof nm, "LanternCap%d", i);
    mesh(V.world, nm, "CYLINDER", v3(x, 0.95f, z), v3(0.66f, 0.14f, 0.66f), 0x26211dff, 0.5f, 0.6f);
    snprintf(nm, sizeof nm, "LanternTop%d", i);
    mesh(V.world, nm, "CYLINDER", v3(x, 1.08f, z), v3(0.3f, 0.14f, 0.3f), 0x26211dff, 0.5f, 0.6f);
    snprintf(nm, sizeof nm, "LanternRing%d", i);
    cw_node handle = cw_node_new("MeshInstance3D", nm);
    cw_node_add_child(V.world, handle);
    t3_geometry *loop = t3_torus_geometry_new(0.108f, 0.019f, 10, 36, 6.2831853f);
    t3_material *bronze = t3_mesh_standard_material_new(0xa6753d);
    bronze->metalness = 0.52f;
    bronze->roughness = 0.32f;
    t3_mesh *hoop = t3_mesh_new(loop, bronze);
    hoop->base.cast_shadow = hoop->base.receive_shadow = true;
    if (!cw_mesh3d_set_procedural(handle, hoop)) CW_FATAL("northlightfair: cannot attach lantern handle");
    t3_release(hoop), t3_release(bronze), t3_release(loop);
    cw_node3d_set_position(handle, v3(x, 1.237f, z));
    for (int k = 0; k < 2; k++) {
      snprintf(nm, sizeof nm, "LanternRim%d%d", i, k);
      mesh(V.world, nm, "CYLINDER", v3(x, 0.17f + 0.66f*k, z), v3(0.52f, 0.036f, 0.52f), 0xbd8b44ff, 0.32f, 0.5f);
    }
    snprintf(nm, sizeof nm, "LanternLight%d", i);
    cw_node lt = cw_node_new("OmniLight3D", nm);
    cw_node_add_child(V.world, lt);
    cw_node3d_set_position(lt, v3(x, 0.9f, z + 0.4f));
    cw_node_set(lt, "energy", cw_val_float(9));
    cw_node_set(lt, "range", cw_val_float(7));
    cw_node_set(lt, "color", cw_val_color(1, 0.72f, 0.42f, 1));
  }
  for (int i = 0; i < 5; i++) { /* a stack of split birch logs */
    char nm[16];
    snprintf(nm, sizeof nm, "Log%d", i);
    float x = -8.0f + (i < 3 ? 0.36f * (float)(i - 1) : 0.36f * ((float)(i - 3) - 0.5f)), y = i < 3 ? 0.17f : 0.47f;
    cw_node lg = mesh(V.world, nm, "CYLINDER", v3(x, y, -2.25f), v3(0.34f, 1.3f, 0.34f), i % 2 ? 0x7a5a3aff : 0x6e4f32ff, 0.9f, 0);
    cw_node3d_set_quaternion(lg, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, PI * 0.5f));
  }
  mesh(V.world, "Tankard", "CYLINDER", v3(8.0f, 0.36f, -2.3f), v3(0.5f, 0.72f, 0.5f), 0x8a8f94ff, 0.35f, 0.85f);
  mesh(V.world, "TankardLid", "CYLINDER", v3(8.0f, 0.75f, -2.3f), v3(0.56f, 0.06f, 0.56f), 0x9aa0a6ff, 0.3f, 0.9f);
  mesh(V.world, "TankardHandle", "BOX", v3(8.32f, 0.38f, -2.3f), v3(0.1f, 0.5f, 0.1f), 0x8a8f94ff, 0.35f, 0.85f);
  V.row_board = card("RowBoard", 11.6f, 1.6f, ROW_Y, 0.12f, FACE_ROW, FACE_PLAIN_BACK, 240, 0x4a3220ff);
  cw_node3d_set_position(V.row_board, v3(0, ROW_Y * 0.5f, -0.55f));
  V.sky_board = card("SkyBoard", 6.4f, 1.6f, ROW_Y, 0.12f, FACE_SKY, FACE_PLAIN_BACK, 240, 0x1a2a3cff);
  cw_node3d_set_position(V.sky_board, v3(NF_SKY_X, ROW_Y * 0.5f, -2.35f));
  for (int s = 0; s < NF_MAX_SEATS; s++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Mat%d", s);
    V.mat[s] = card(nm, NF_MAT_W, NF_MAT_D, 0.07f, 0.14f, FACE_MAT + s, FACE_PLAIN_BACK, 300, 0x6a4f33ff);
  }
  V.pass_plaque = card("Pass", 1.0f, 0.6f, 0.08f, 0.1f, FACE_PASS, FACE_PLAIN_BACK, 128, 0x3e2816ff);
  set_visible(V.pass_plaque, false);
  V.pedestal = mesh(V.world, "Pedestal", "CYLINDER", v3(NF_CENTRE_POS.x, 0.07f, NF_CENTRE_POS.z), v3(1.05f, 0.14f, 1.05f), 0xb08a3cff, 0.35f, 0.85f);
  /* the bag: burlap, a gathered neck and a cord */
  t3_vec3 b = NF_BAG_POS;
  V.bag = mesh(V.world, "Bag", "SPHERE", v3(b.x, 0.62f, b.z), v3(1.75f, 1.3f, 1.75f), 0x5b3f22ff, 1.0f, 0);
  cw_node_set(V.bag, "sheen", cw_val_float(0.5f));
  cw_node_set(V.bag, "sheen_color", cw_val_color(0.4f, 0.3f, 0.18f, 1));
  mesh(V.world, "BagBody", "SPHERE", v3(b.x, 1.05f, b.z), v3(1.2f, 0.95f, 1.2f), 0x5b3f22ff, 1.0f, 0);
  for (int i = 0; i < 4; i++) { /* lumps of the goods inside pressing the cloth out */
    char nm[16];
    snprintf(nm, sizeof nm, "BagLump%d", i);
    float an = (float)i * 1.7f + 0.4f;
    mesh(V.world, nm, "SPHERE", v3(b.x + 0.55f * cosf(an), 0.55f + 0.12f * (float)(i & 1), b.z + 0.55f * sinf(an)), v3(0.8f, 0.7f, 0.8f), 0x5b3f22ff, 1.0f, 0);
  }
  cw_node tag = card("BagTag", 0.62f, 0.62f, 0.02f, 0.05f, FACE_TAG, FACE_PLAIN_BACK, 128, 0xd9c7a2ff);
  cw_node3d_set_position(tag, v3(b.x + 0.55f, 1.0f, b.z + 0.72f));
  cw_node3d_set_quaternion(tag, t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, 0.5f), t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, 1.05f)));
  mesh(V.world, "BagTagCord", "BOX", v3(b.x + 0.3f, 1.25f, b.z + 0.45f), v3(0.04f, 0.5f, 0.04f), 0xb8862eff, 0.6f, 0);
  V.bag_neck = mesh(V.world, "BagNeck", "CYLINDER", v3(b.x, 1.45f, b.z), v3(0.5f, 0.36f, 0.5f), 0x3e2914ff, 1.0f, 0);
  V.bag_tie = mesh(V.world, "BagTie", "CYLINDER", v3(b.x, 1.38f, b.z), v3(0.6f, 0.1f, 0.6f), 0xb8862eff, 0.6f, 0);
  for (int i = 0; i < 7; i++) { /* the gathered cloth above the cord: short flaps leaning out */
    char nm[16];
    snprintf(nm, sizeof nm, "BagFlap%d", i);
    float an = (float)i * 2 * PI / 7;
    cw_node f = mesh(V.world, nm, "BOX", v3(b.x + 0.2f * cosf(an), 1.72f, b.z + 0.2f * sinf(an)), v3(0.26f, 0.42f, 0.06f), 0x4a321cff, 1.0f, 0);
    t3_quat yaw = t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, -an + PI * 0.5f);
    t3_quat lean = t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -0.45f);
    cw_node3d_set_quaternion(f, t3_quat_multiply(yaw, lean));
  }
  /* the bell on its stand */
  t3_vec3 l = NF_BELL_POS;
  /* the bell hangs in a small oak frame on a plinth */
  mesh(V.world, "BellBase", "BOX", v3(l.x, 0.08f, l.z), v3(1.9f, 0.16f, 1.1f), 0x4a2e19ff, 0.6f, 0);
  for (int i = 0; i < 2; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "BellPost%d", i);
    mesh(V.world, nm, "BOX", v3(l.x + (i ? 0.8f : -0.8f), 1.15f, l.z), v3(0.16f, 2.0f, 0.16f), 0x5a3a20ff, 0.6f, 0);
  }
  mesh(V.world, "BellBeam", "BOX", v3(l.x, 2.18f, l.z), v3(1.9f, 0.18f, 0.22f), 0x5a3a20ff, 0.6f, 0);
  V.bell = mesh(V.world, "Bell", "SPHERE", v3(l.x, 1.28f, l.z), v3(1.0f, 1.15f, 1.0f), 0xc39a45ff, 0.32f, 0.9f);
  V.bell_lip = mesh(V.world, "BellLip", "CYLINDER", v3(l.x, 0.8f, l.z), v3(1.12f, 0.12f, 1.12f), 0xb48a3aff, 0.3f, 0.9f);
  V.bell_handle = mesh(V.world, "BellRope", "CYLINDER", v3(l.x, 1.95f, l.z), v3(0.1f, 0.35f, 0.1f), 0xb8862eff, 0.8f, 0);
  V.bell_knob = mesh(V.world, "BellClapper", "SPHERE", v3(l.x, 0.62f, l.z), v3(0.22f, 0.22f, 0.22f), 0x6a5020ff, 0.4f, 0.8f);
  /* goods: the row's eight, the sky's four, and flyers between */
  for (int i = 0; i < NF_TRACK; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Tile%d", i);
    V.track[i] = card(nm, NF_TILE, NF_TILE, TILE_T, 0.1f, FACE_TILE, FACE_TILE_BACK, 256, 0xd9c7a2ff);
    V.track_t[i] = 1;
  }
  for (int i = 0; i < NF_LIGHTS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Light%d", i);
    V.light[i] = card(nm, NF_TILE, NF_TILE, TILE_T, 0.1f, FACE_TILE + NF_LIGHT, FACE_TILE_BACK, 256, 0x9ab0b8ff);
    V.light_t[i] = 1;
  }
  for (int i = 0; i < NFLY; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Fly%d", i);
    V.fly_node[i] = card(nm, NF_TILE, NF_TILE, TILE_T, 0.1f, FACE_TILE, FACE_TILE_BACK, 256, 0xd9c7a2ff);
    set_visible(V.fly_node[i], false);
  }
  for (int v = 1; v <= 13; v++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Stone%d", v);
    V.stone[v] = card(nm, 0.64f, 0.64f, 0.13f, 0.32f, FACE_STONE + v, FACE_STONE_BACK, 160, 0xbdb5a3ff);
    set_visible(V.stone[v], false);
  }
  V.ghost_stone = card("GhostStone", 0.64f, 0.64f, 0.13f, 0.32f, FACE_STONE + 13, FACE_STONE_BACK, 160, 0xbdb5a3ff);
  if (!bk_ghost_set(V.ghost_stone, 0.45f)) CW_FATAL("northlightfair: the ghost stone has no mesh");
  set_visible(V.ghost_stone, false);
  V.ghost_tile = card("GhostTile", NF_TILE, NF_TILE, TILE_T, 0.1f, FACE_TILE_BACK, FACE_TILE_BACK, 256, 0xd9c7a2ff);
  if (!bk_ghost_set(V.ghost_tile, 0.45f)) CW_FATAL("northlightfair: the ghost tile has no mesh");
  set_visible(V.ghost_tile, false);
  /* the cursor: a ring of the seat's colour on the cloth under the target; a soft glow under every target that may be chosen */
  V.marker = cw_node_new("Node3D", "Marker");
  cw_node_add_child(V.world, V.marker);
  for (int i = 0; i < 20; i++) { /* a ring of short bars, so the cloth shows through it */
    char nm[16];
    snprintf(nm, sizeof nm, "Ring%d", i);
    float an = (float)i * 2 * PI / 20;
    cw_node seg = mesh(V.marker, nm, "BOX", v3(0.5f * cosf(an), 0, 0.5f * sinf(an)), v3(0.07f, 0.02f, 0.13f), 0xffffffff, 0.5f, 0);
    cw_node_set(seg, "cast_shadow", cw_val_bool(false));
    cw_node3d_set_quaternion(seg, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, -an));
    V.ring[i] = seg;
  }
  for (int t = 0; t < TG_COUNT; t++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Glow%d", t);
    V.glow[t] = mesh(V.world, nm, "CYLINDER", v3(0, 0.01f, 0), v3(1, 0.01f, 1), 0x000000ff, 1, 0);
    cw_node_set(V.glow[t], "cast_shadow", cw_val_bool(false));
    set_visible(V.glow[t], false);
    snprintf(nm, sizeof nm, "Target%d", t);
    V.target[t] = cw_node_new("Node3D", nm);
    cw_node_add_child(V.world, V.target[t]);
  }
  cw_cursors_set_nodes(bk_select_cursors(V.g.sel), V.target, TG_COUNT);
  V.built = true;
}

/* the mats for this many players */
static void place_seats(int players) {
  for (int s = 0; s < NF_MAX_SEATS; s++) {
    set_visible(V.mat[s], s < players);
    if (s < players) {
      float k = nf_mat_scale(players, s); /* fewer seats, bigger mats */
      cw_node3d_set_position(V.mat[s], v3(nf_mat_pos(players, s).x, 0.035f, nf_mat_pos(players, s).z));
      cw_node3d_set_scale(V.mat[s], v3(k, 1, k));
    }
  }
}
/* the targets where the state puts them (Pass sits on the mat of the seat bidding) */
static void place_targets(const nf_state *s) {
  for (int t = 0; t < TG_COUNT; t++) {
    t3_vec3 p = nf_target_pos(s, t);
    p.y = t >= TG_STONE0 ? 0.12f : t == TG_PASS ? 0.1f : 0.6f;
    cw_node3d_set_position(V.target[t], p);
  }
}

/* ── sounds (synthesised) ── */

enum { SND_TOCK, SND_CLACK, SND_BELL, SND_CHIME, SND_THUMP };
static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == SND_BELL ? 20 : kind == SND_CHIME ? 14 : 4) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  if (!pcm) CW_FATAL("northlightfair: no memory for a sound");
  uint32_t r = 4242u + (uint32_t)kind * 7919u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / (float)rate, v;
    r = r * 1664525u + 1013904223u;
    float noise = ((float)(r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case SND_TOCK: v = sinf(6.2832f * 330 * t) * expf(-t * 45) * 0.6f + noise * expf(-t * 180) * 0.25f; break;
    case SND_CLACK: v = (sinf(6.2832f * 1250 * t) * 0.35f + sinf(6.2832f * 1730 * t) * 0.25f) * expf(-t * 60) + noise * expf(-t * 260) * 0.3f; break;
    case SND_BELL: /* a hand bell: inharmonic partials, a soft strike, a long fade */
      v = (sinf(6.2832f * 660 * t) * 0.42f + sinf(6.2832f * 660 * 2.76f * t) * 0.2f * expf(-t * 3) + sinf(6.2832f * 660 * 5.4f * t) * 0.1f * expf(-t * 6)) *
          expf(-t * 1.9f) * fminf(1, t * 200);
      break;
    case SND_CHIME: v = (sinf(6.2832f * 392 * t) * 0.4f + sinf(6.2832f * 494 * t) * 0.3f + sinf(6.2832f * 588 * t) * 0.25f) * expf(-t * 2.2f) * fminf(1, t * 25); break;
    default: v = sinf(6.2832f * (110 - 50 * t) * t) * expf(-t * 14) * 0.8f + noise * expf(-t * 60) * 0.25f; break;
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound snd = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return snd;
}
static void play_wanted(void) {
  static const float VOL[5] = { 0.55f, 0.6f, 0.5f, 0.5f, 0.6f };
  for (int k = 0; k < 5; k++)
    if (V.want_snd[k]) {
      if (V.sound_ok) cw_audio_play(V.snd[k], &(cw_play_desc){ .volume = VOL[k], .pitch = 1 });
      V.want_snd[k] = 0;
    }
}

/* ── the tick's changes as animations ── */

static void fly_add(int kind, t3_vec3 from, t3_vec3 to, float delay, bool shrink) {
  for (int i = 0; i < NFLY; i++)
    if (!V.fly[i].live) {
      V.fly[i] = (flyer){ true, kind, from, to, -delay, 0.75f, shrink };
      return;
    }
}

static void tick_changes(const nf_state *a, const nf_state *b) {
  if (a->season == b->season && b->track_n > a->track_n)
    for (int i = a->track_n; i < b->track_n; i++) V.track_t[i] = 0;
  if (a->season == b->season && b->lights > a->lights)
    for (int i = a->lights; i < b->lights; i++) V.light_t[i] = 0;
  if (a->track_n > 0 && (b->track_n == 0 || b->season != a->season)) {
    bool sold = b->season == a->season && b->last_event == NF_EV_SOLD && b->last_winner >= 0;
    t3_vec3 to = sold ? nf_mat_pos(a->players, b->last_winner) : v3(0, 0, 0);
    for (int i = 0; i < a->track_n; i++) {
      t3_vec3 from = nf_slot_pos(i);
      from.y = ROW_Y + TILE_T * 0.5f;
      t3_vec3 dest = sold ? v3(to.x + 0.25f * ((float)i - 3.5f), 0.1f, to.z + 0.4f) : v3(from.x, -0.1f, from.z);
      fly_add(a->track[i], from, dest, 0.06f * (float)i, true);
    }
  }
  if (b->season != a->season || (b->phase == NF_OVER && a->phase != NF_OVER)) {
    int lit = b->season != a->season ? NF_LIGHTS : a->lights + (b->last_drawn == NF_LIGHT);
    for (int i = 0; i < lit && i < NF_LIGHTS; i++) {
      t3_vec3 p = nf_light_pos(i);
      p.y = ROW_Y + TILE_T * 0.5f;
      fly_add(NF_LIGHT, p, v3(p.x, -0.1f, p.z), 0.08f * (float)i, true);
    }
    for (int i = 0; i < NF_LIGHTS; i++) V.light_t[i] = 1;
  }
  if (a->phase != b->phase && b->phase == NF_BID && a->phase != NF_BID) V.bell_swing = 1, V.want_snd[SND_BELL] = 1; /* a sale opens: the bell rings */
  if (b->sales > a->sales) {
    V.want_snd[SND_CLACK] = 1;
    for (int i = 0; i < a->track_n; i++) V.want_snd[SND_THUMP] |= nf_is_hazard(a->track[i]);
  }
  if (b->season != a->season || (b->phase == NF_OVER && a->phase != NF_OVER)) V.want_snd[SND_CHIME] = 1;
}

/* ── per frame: poses ── */

/* a draw's path: up out of the bag, across high over the boards (never in front of another tile's label), and down
 * into its stall at the end */
static t3_vec3 high_arc(t3_vec3 from, t3_vec3 to, float t, float height) {
  float k = ease(fminf(1, t * 1.25f));
  t3_vec3 p = lerp3(from, to, k);
  float u = 2 * t - 1;
  p.y += height * (1 - u * u * u * u);
  return p;
}
static t3_vec3 arc(t3_vec3 from, t3_vec3 to, float t, float height) {
  t3_vec3 p = lerp3(from, to, ease(t));
  p.y += sinf(t * PI) * height;
  return p;
}

static void stone_target(const nf_state *s, int v, bk_pose *out, bool *shown) {
  *shown = false;
  if (s->centre == v) {
    *out = (bk_pose){ v3(NF_CENTRE_POS.x, 0.14f + 0.065f, NF_CENTRE_POS.z), FACE_UP };
    *shown = true;
    return;
  }
  for (int p = 0; p < s->players; p++)
    for (int i = 0; i < s->ntok; i++)
      if (s->tok[p][i] == v) {
        *shown = true;
        if (s->phase == NF_BID && s->bid[p] == v) {
          t3_vec3 b = nf_bid_pos(s->players, p);
          *out = (bk_pose){ v3(b.x, 0.08f, b.z), FACE_UP };
        } else {
          t3_vec3 h = nf_stone_home(s->players, p, i);
          *out = (bk_pose){ v3(h.x, 0.07f + 0.065f, h.z), s->used[p][i] ? face_down() : FACE_UP };
        }
        return;
      }
}

static void sync(float dt) {
  const nf_state *s = st_now();
  /* the row: each stall's good, arriving from the bag on an arc and settling */
  for (int i = 0; i < NF_TRACK; i++) {
    bool on = i < s->track_n;
    set_visible(V.track[i], on);
    if (!on) continue;
    bk_card_set_front(V.track[i], FACE_TILE + s->track[i]);
    float was = V.track_t[i];
    V.track_t[i] = fminf(1, V.track_t[i] + dt / 0.7f);
    if (was < 0.88f && V.track_t[i] >= 0.88f) V.want_snd[SND_TOCK] = 1;
    t3_vec3 rest = nf_slot_pos(i);
    rest.y = ROW_Y + TILE_T * 0.5f;
    float t = V.track_t[i];
    if (was < 1 && t >= 1) bk_mark_add(&V.accents, BK_SNOW, rest);
    t3_vec3 from = v3(NF_BAG_POS.x, 1.6f, NF_BAG_POS.z);
    t3_vec3 p = t < 1 ? high_arc(from, rest, t, 3.4f) : rest;
    /* the landing: a small drop and settle in the last tenth */
    if (t > 0.86f && t < 1) p.y += 0.06f * sinf((t - 0.86f) / 0.14f * PI);
    cw_node3d_set_position(V.track[i], p);
    t3_quat q = t < 1 ? t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (1 - ease(t)) * PI) : FACE_UP;
    cw_node3d_set_quaternion(V.track[i], q);
  }
  for (int i = 0; i < NF_LIGHTS; i++) {
    bool on = i < s->lights;
    set_visible(V.light[i], on);
    if (!on) continue;
    float was = V.light_t[i];
    V.light_t[i] = fminf(1, V.light_t[i] + dt / 0.8f);
    t3_vec3 rest = nf_light_pos(i);
    rest.y = ROW_Y + TILE_T * 0.5f;
    float t = V.light_t[i];
    if (was < 1 && t >= 1) bk_mark_add(&V.accents, BK_GLINT, rest);
    t3_vec3 p = t < 1 ? arc(v3(NF_BAG_POS.x, 1.6f, NF_BAG_POS.z), rest, t, 1.8f) : rest;
    cw_node3d_set_position(V.light[i], p);
    cw_node3d_set_quaternion(V.light[i], t < 1 ? t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, (1 - ease(t)) * PI) : FACE_UP);
    float glow = 0.25f + 0.1f * sinf(V.t * 1.3f + (float)i);
    cw_node_set(V.light[i], "emissive", cw_val_color(0.05f * glow, 0.35f * glow, 0.25f * glow, 1));
  }
  for (int i = 0; i < NFLY; i++) {
    flyer *f = &V.fly[i];
    if (!f->live) { set_visible(V.fly_node[i], false); continue; }
    f->t += dt / f->dur;
    if (f->t >= 1) { f->live = false; set_visible(V.fly_node[i], false); continue; }
    float t = fmaxf(0, f->t);
    set_visible(V.fly_node[i], true);
    bk_card_set_front(V.fly_node[i], FACE_TILE + f->kind);
    cw_node3d_set_position(V.fly_node[i], arc(f->from, f->to, t, f->to.y < 0 ? 0.2f : 1.0f));
    float k = f->shrink ? 1 - 0.85f * ease(t) : 1;
    cw_node3d_set_scale(V.fly_node[i], v3(k, k, k));
  }
  /* stones ease to where the rules hold them; a stone turning over lifts as it turns */
  for (int v = 1; v <= 13; v++) {
    bk_pose to;
    bool shown;
    stone_target(s, v, &to, &shown);
    set_visible(V.stone[v], shown);
    if (!shown) continue;
    bk_pose *p = &V.stone_pose[v];
    if (p->rot.w == 0 && p->rot.x == 0 && p->rot.y == 0 && p->rot.z == 0) *p = to;
    float dq = fabsf(p->rot.x * to.rot.x + p->rot.y * to.rot.y + p->rot.z * to.rot.z + p->rot.w * to.rot.w);
    float dx = p->pos.x - to.pos.x, dz = p->pos.z - to.pos.z;
    float far = sqrtf(dx * dx + dz * dz);
    if (dq < 0.98f) to.pos.y += 0.7f * (1 - dq);
    if (far > 0.4f) to.pos.y += fminf(0.9f, far * 0.18f);
    *p = bk_pose_approach(*p, to, 6.5f, dt);
    cw_node3d_set_position(V.stone[v], p->pos);
    cw_node3d_set_quaternion(V.stone[v], p->rot);
    float sk = nf_scale_at(s->players, p->pos); /* on a mat, the mat's size */
    cw_node3d_set_scale(V.stone[v], v3(sk, sk, sk));
  }
  /* the Pass plaque lies on the mat of the seat bidding */
  bool pass_on = s->phase == NF_BID && V.flow == FLOW_PLAY;
  set_visible(V.pass_plaque, pass_on);
  if (pass_on) {
    t3_vec3 pp = nf_pass_pos(s->players, s->bidder);
    cw_node3d_set_position(V.pass_plaque, v3(pp.x, 0.07f + 0.04f, pp.z));
    float pk = nf_mat_scale(s->players, s->bidder);
    cw_node3d_set_scale(V.pass_plaque, v3(pk, pk, pk));
  }
  /* the bell swings when a sale opens; the bag breathes while it may be drawn from */
  V.bell_swing = fmaxf(0, V.bell_swing - dt * 0.9f);
  float sw = V.bell_swing * 0.35f * sinf(V.t * 14.0f);
  t3_quat bq = t3_quat_from_axis_angle((t3_vec3){ 0, 0, 1 }, sw);
  cw_node3d_set_quaternion(V.bell, bq);
  cw_node3d_set_quaternion(V.bell_lip, bq);
}

/* the cursor marker, the glows, the ghost preview */
static void sync_cursor(float dt) {
  const nf_state *s = st_now();
  int turn = nf_game_turn(&V.g);
  bool person = V.flow == FLOW_PLAY && turn >= 0 && !bk_match_over(V.g.match) && !nf_game_is_cpu(&V.g, turn);
  bool live = V.flow == FLOW_PLAY && turn >= 0 && !bk_match_over(V.g.match) && !bk_hud_hidden(); /* art frames: no cursor */
  person = person && !bk_hud_hidden();
  int tgt = live ? bk_select_target(V.g.sel, turn) : -1;
  for (int t = 0; t < TG_COUNT; t++) {
    bool on = person && bk_select_enabled(V.g.sel, t);
    float want = on ? 1 : 0;
    V.glow_k[t] += (want - V.glow_k[t]) * fminf(1, dt * 5);
    bool vis = V.glow_k[t] > 0.02f;
    set_visible(V.glow[t], vis);
    if (!vis) continue;
    t3_vec3 p = nf_target_pos(s, t);
    float r = (t == TG_BAG ? 2.0f : t == TG_BELL ? 1.9f : t == TG_PASS ? 1.25f : 0.9f) * nf_scale_at(s->players, p);
    cw_node3d_set_position(V.glow[t], v3(p.x, 0.005f, p.z));
    float k = V.glow_k[t];
    cw_node3d_set_scale(V.glow[t], v3(r, 1, t == TG_PASS ? r * 0.7f : r));
    cw_node_set(V.glow[t], "emissive", cw_val_color(0.22f * k, 0.17f * k, 0.06f * k, 1));
    cw_node_set(V.glow[t], "color", cw_val_color(0.06f + 0.1f * k, 0.12f + 0.06f * k, 0.13f, 1));
  }
  bool show = live && tgt >= 0;
  set_visible(V.marker, show);
  if (show) {
    t3_vec3 p = nf_target_pos(s, tgt);
    float r = (tgt == TG_BAG ? 2.2f : tgt == TG_BELL ? 2.1f : tgt == TG_PASS ? 1.35f : 0.98f) * nf_scale_at(s->players, p);
    float pulse = 1 + 0.04f * sinf(V.t * 3.0f); /* a slow breath, never a flash */
    cw_node3d_set_position(V.marker, v3(p.x, 0.012f, p.z));
    cw_node3d_set_scale(V.marker, v3(r * pulse, 1, (tgt == TG_PASS ? r * 0.7f : r) * pulse));
    cw_color c = bk_seat_color(turn);
    for (int i = 0; i < 20; i++) {
      cw_node_set(V.ring[i], "color", cw_val_color(c.r, c.g, c.b, 1));
      cw_node_set(V.ring[i], "emissive", cw_val_color(c.r * 0.8f, c.g * 0.8f, c.b * 0.8f, 1));
    }
  }
  /* the ghost: where the move under a person's cursor would put a piece */
  bk_move m = person ? nf_target_move(&V.g, tgt) : BK_MOVE_NONE;
  bool gs = false, gt = false;
  if (m != BK_MOVE_NONE && nf_mv_is_bid(m)) {
    int slot = (int)(m - NF_MV_BID(0)), v = s->tok[turn][slot];
    bk_card_set_front(V.ghost_stone, FACE_STONE + v);
    t3_vec3 b = nf_bid_pos(s->players, turn);
    cw_node3d_set_position(V.ghost_stone, v3(b.x, 0.1f, b.z));
    cw_node3d_set_quaternion(V.ghost_stone, FACE_UP);
    gs = true;
  } else if (m == NF_MV_DRAW) {
    t3_vec3 p = nf_slot_pos(s->track_n);
    cw_node3d_set_position(V.ghost_tile, v3(p.x, ROW_Y + TILE_T * 0.5f + 0.05f, p.z));
    cw_node3d_set_quaternion(V.ghost_tile, FACE_UP);
    gt = true;
  }
  set_visible(V.ghost_stone, gs);
  set_visible(V.ghost_tile, gt);
  if (gs || gt) D.ghost_shown++;
}

/* ── the HUD ── */

static float U(void) { return V.canvas.y / 1080.0f; }

static void panel(cw_rect r, float a) {
  float u = U();
  cw_r2d_round_rect(r, 12 * u, 8, cw_rgba(0.06f, 0.07f, 0.09f, 0.78f * a));
  cw_r2d_round_rect_lines(r, 12 * u, 2 * u, 8, cw_rgba(0.82f, 0.68f, 0.4f, 0.55f * a));
}
static void paper_card(cw_rect r) {
  float u = U();
  cw_r2d_round_rect(r, 18 * u, 8, cw_rgba(0.94f, 0.9f, 0.81f, 0.98f));
  cw_r2d_round_rect_lines(cw_rect_make(r.x + 10 * u, r.y + 10 * u, r.w - 20 * u, r.h - 20 * u), 12 * u, 2.5f * u, 8, cw_rgba(0.3f, 0.42f, 0.5f, 1));
}
static const cw_color INK = { 0.13f, 0.1f, 0.07f, 1 };
static const cw_color CREAM = { 1, 0.95f, 0.86f, 1 };

static const char *move_words(bk_move m, const nf_state *s, char *b, size_t cap) {
  if (m == NF_MV_DRAW) snprintf(b, cap, "Draw a good onto the row");
  else if (m == NF_MV_CALL) snprintf(b, cap, "Ring the bell: sell the row");
  else if (m == NF_MV_PASS) snprintf(b, cap, "Pass");
  else if (nf_mv_is_bid(m)) snprintf(b, cap, "Bid %d", s->tok[nf_game_turn(&V.g)][m - NF_MV_BID(0)]);
  else b[0] = 0;
  return b;
}

/* what a good does, in a few words (the lot panel and the how-to card) */
static const char *effect_words(int k) {
  if (k == NF_AMBER) return "3 points each, this season";
  if (k == NF_BANNER) return "most +5, fewest -2, every season";
  if (k == NF_FIELD) return "1 point each in a season with rain";
  if (k == NF_RAIN) return "1 point each, and wakes your fields";
  if (nf_is_craft(k)) return "3 kinds +5, 4 +10, 5 +15, none -5";
  if (nf_is_land(k)) return "kept, scored at the end by kinds and sets";
  if (k == NF_FEUD) return "the winner loses 2 banners";
  if (k == NF_FROST) return "the winner loses 2 rain or fields";
  if (k == NF_RAID) return "the winner loses 2 crafts";
  if (k == NF_STORM) return "the winner loses 2 landmarks";
  return "";
}

/* the top bar: the season, its lights, the bag; and the line saying who does what */
static void hud_top(const nf_state *s, float u) {
  cw_vec2 cs = V.canvas;
  panel(cw_rect_make(24 * u, 20 * u, 470 * u, 74 * u), 1);
  char b[96];
  snprintf(b, sizeof b, "Season %d of 3", s->season + 1);
  nf_text(V.display, b, 46 * u, 30 * u, 40 * u, CREAM, CW_ALIGN_LEFT);
  for (int i = 0; i < NF_LIGHTS; i++) {
    cw_vec2 c = cw_v2(330 * u + 40 * u * (float)i, 57 * u);
    cw_r2d_circle(c, 17 * u, 24, i < s->lights ? cw_rgba(0.12f, 0.3f, 0.26f, 1) : cw_rgba(0.12f, 0.14f, 0.18f, 1));
    if (i < s->lights) nf_icon(NF_LIGHT, c, 15 * u, 1);
    else cw_r2d_circle_lines(c, 15 * u, 2 * u, 24, i == NF_LIGHTS - 1 ? cw_rgba(0.39f, 0.89f, 0.69f, 0.8f) : cw_rgba(0.5f, 0.55f, 0.6f, 0.8f));
  }
  panel(cw_rect_make(cs.x - 250 * u, 20 * u, 226 * u, 74 * u), 1);
  cw_r2d_circle(cw_v2(cs.x - 205 * u, 57 * u), 24 * u, 24, cw_hex(0x8c6d47ff));
  cw_r2d_rect(cw_rect_make(cs.x - 216 * u, 26 * u, 22 * u, 14 * u), cw_hex(0x7a5d3cff));
  snprintf(b, sizeof b, "Bag %d", nf_bag_total(s));
  nf_text(V.display, b, cs.x - 168 * u, 30 * u, 40 * u, CREAM, CW_ALIGN_LEFT);
  /* the line: whose move and what it does */
  int turn = nf_game_turn(&V.g);
  char line[200];
  line[0] = 0;
  if (bk_match_over(V.g.match)) snprintf(line, sizeof line, "The fair is over");
  else if (nf_game_is_cpu(&V.g, turn)) {
    bk_move m = nf_game_cpu_intent(&V.g);
    char w[64];
    if (m == BK_MOVE_NONE) snprintf(line, sizeof line, "%s is thinking", seat_name(turn));
    else snprintf(line, sizeof line, "%s: %s", seat_name(turn), move_words(m, s, w, sizeof w));
  } else if (s->phase == NF_ACT)
    snprintf(line, sizeof line, "%s: draw a good, or ring the bell to sell the row    {ui_left|ui_right} choose    {ui_accept} do it", seat_name(turn));
  else if (s->phase == NF_BID) {
    bool must = s->bidder == s->caller && !s->forced && s->high == 0;
    if (must) snprintf(line, sizeof line, "%s: nobody answered your bell, so you must bid    {ui_left|ui_right} choose a stone    {ui_accept} bid", seat_name(turn));
    else if (s->high) snprintf(line, sizeof line, "%s: beat %d or pass    {ui_left|ui_right} choose    {ui_accept} confirm", seat_name(turn), s->high);
    else snprintf(line, sizeof line, "%s: bid a stone or pass    {ui_left|ui_right} choose    {ui_accept} confirm", seat_name(turn));
  }
  if (line[0]) {
    float ts = 30 * u;
    cw_vec2 sz = cw_prompt_text_size(V.text, line, turn, ts);
    cw_rect r = cw_rect_make((cs.x - sz.x) * 0.5f - 24 * u, 106 * u, sz.x + 48 * u, sz.y + 22 * u);
    panel(r, 1);
    if (turn >= 0) cw_r2d_rect(cw_rect_make(r.x, r.y + 8 * u, 8 * u, r.h - 16 * u), bk_seat_color(turn));
    cw_prompt_text(V.text, line, nf_game_is_cpu(&V.g, turn) ? -1 : turn, cw_v2(cs.x * 0.5f, 117 * u), ts, CREAM, CW_ALIGN_CENTER);
  }
}

/* the seat-area check (tests/seat-shots.mjs): the share of the screen the mats cover, and the smallest mat scale */
static float seat_cover, seat_scale;

/* each trader's ledger on their mat: name, points, what the row is worth to them, goods held, and the bid */
static void hud_mats(const nf_state *s, float u, const int *worth) {
  static int stale = -1;
  if (stale < 0) stale = test_on("NF_TEST_STALE_LEDGER") ? 1 : 0;
  static nf_state frozen;
  static int frozen_match = -1;
  if (stale && frozen_match != V.match_no) frozen = *s, frozen_match = V.match_no;
  const nf_state *show = stale ? &frozen : s;
  int turn = nf_game_turn(&V.g);
  bool zero = test_on("NF_TEST_WORTH_ZERO");
  float u0 = u;
  seat_cover = 0, seat_scale = 9;
  for (int p = 0; p < s->players; p++) {
    t3_vec3 m = nf_mat_pos(s->players, p);
    float k = nf_mat_scale(s->players, p), hx = NF_MAT_W * 0.5f * k, hz = NF_MAT_D * 0.5f * k;
    cw_vec2 q[4] = { screen_of(v3(m.x - hx, 0.07f, m.z - hz)), screen_of(v3(m.x + hx, 0.07f, m.z - hz)), screen_of(v3(m.x + hx, 0.07f, m.z + hz)), screen_of(v3(m.x - hx, 0.07f, m.z + hz)) };
    float a2 = 0;
    for (int i = 0; i < 4; i++) a2 += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
    seat_cover += fabsf(a2) * 0.5f / (V.canvas.x * V.canvas.y);
    seat_scale = fminf(seat_scale, k);
  }
  for (int p = 0; p < s->players; p++) {
    t3_vec3 m = nf_mat_pos(s->players, p);
    float y0 = 0.07f, mk = nf_mat_scale(s->players, p), MW = NF_MAT_W * mk, MD = NF_MAT_D * mk;
    u = u0 * fminf(mk, 1.15f); /* the plate and its words grow with the mat (held short of the bid chips above it) */
    cw_vec2 tl = screen_of(v3(m.x - MW * 0.5f, y0, m.z - MD * 0.5f));
    cw_vec2 tr = screen_of(v3(m.x + MW * 0.5f, y0, m.z - MD * 0.5f));
    cw_color sc = bk_seat_color(p);
    char b[64];
    const bk_seat *seat = &V.g.seat[p];
    /* the name plate along the mat's far edge */
    float ph = 50 * u, py = tl.y - ph - 4 * u;
    cw_rect plate = cw_rect_make(tl.x, py, tr.x - tl.x, ph);
    /* solid: a bid stone on its way from the mat to the bid spot above passes behind the plate, never seen through it */
    cw_r2d_round_rect(plate, 12 * U(), 8, cw_rgba(0.06f, 0.07f, 0.09f, 1));
    panel(plate, 1);
    cw_r2d_rect(cw_rect_make(plate.x, plate.y + 6 * u, 8 * u, plate.h - 12 * u), sc);
    if (p == turn && V.flow == FLOW_PLAY && !bk_match_over(V.g.match))
      cw_r2d_round_rect_lines(cw_rect_make(plate.x - 3 * u, plate.y - 3 * u, plate.w + 6 * u, plate.h + 6 * u), 14 * u, 3 * u, 8, sc);
    nf_text(V.text, seat_name(p), plate.x + 20 * u, py + 9 * u, 28 * u, CREAM, CW_ALIGN_LEFT);
    if (seat->kind == BK_SEAT_CPU) {
      cw_text_style ns = { .size = 28 * u, .own_backdrop = true };
      float nw = cw_font_measure(V.text, seat_name(p), &ns).width;
      nf_text(V.text, seat->level == 0 ? "Easy" : seat->level == 1 ? "Normal" : "Hard", plate.x + 30 * u + nw, py + 12 * u, 22 * u,
              cw_rgba(0.75f, 0.75f, 0.72f, 1), CW_ALIGN_LEFT);
    }
    snprintf(b, sizeof b, "%d", bk_counter_value(&V.score[p]));
    nf_text(V.display, b, plate.x + plate.w - 14 * u, py, 42 * u, CREAM, CW_ALIGN_RIGHT);
    /* the row's worth to this trader: a chip left of the points */
    D.worth_shown[p] = 0;
    if (s->track_n > 0 && V.flow == FLOW_PLAY) {
      int wv = zero ? 0 : worth[p];
      D.worth_shown[p] = wv;
      snprintf(b, sizeof b, "Row %+d", wv);
      cw_text_style st = { .size = 28 * u, .own_backdrop = true };
      float tw = cw_font_measure(V.display, b, &st).width;
      float cx1 = plate.x + plate.w - 76 * u;
      cw_rect chip = cw_rect_make(cx1 - tw - 20 * u, py + 7 * u, tw + 20 * u, 36 * u);
      cw_r2d_round_rect(chip, 10 * u, 6, wv > 0 ? cw_rgba(0.16f, 0.42f, 0.24f, 1) : wv < 0 ? cw_rgba(0.55f, 0.17f, 0.14f, 1) : cw_rgba(0.3f, 0.3f, 0.32f, 1));
      nf_text(V.display, b, chip.x + 10 * u, py + 6 * u, 28 * u, CREAM, CW_ALIGN_LEFT);
    }
    /* the ledger over the mat's light panel. Top: amber, banners, fields, rain | five crafts; bottom: eight landmarks */
    u = u0 * mk; /* the ledger's counts at the mat's scale */
    cw_vec2 l0 = screen_of(v3(m.x - MW * 0.475f, y0, m.z - MD * 0.5f + MD * 0.48f));
    cw_vec2 l1 = screen_of(v3(m.x + MW * 0.475f, y0, m.z - MD * 0.5f + MD * 0.86f));
    float lx = l0.x, ly = l0.y, lw = l1.x - l0.x, lh = l1.y - l0.y;
    for (int row = 0; row < 2; row++) {
      int n = row == 0 ? 9 : 8;
      float step = lw / (float)n, cy = ly + lh * (row == 0 ? 0.26f : 0.74f), ir = fminf(step * 0.4f, lh * 0.25f);
      for (int i = 0; i < n; i++) {
        int k = row == 0 ? (i < 4 ? i : NF_CRAFT0 + i - 4) : NF_LAND0 + i;
        int have = show->have[p][k];
        D.ledger_shown[p * NF_KINDS + k] = have;
        float cx = lx + step * ((float)i + 0.5f);
        if (row == 0 && i == 4) cw_r2d_line(cw_v2(cx - step * 0.5f, cy - lh * 0.2f), cw_v2(cx - step * 0.5f, cy + lh * 0.2f), 2 * u, cw_rgba(0.35f, 0.26f, 0.16f, 0.6f));
        if (have) {
          cw_r2d_circle(cw_v2(cx, cy), ir * 1.1f, 24, cw_rgba(1, 0.98f, 0.92f, 1));
          nf_icon(k, cw_v2(cx, cy), ir, 1);
          /* the count: a dark badge on the icon's lower right */
          snprintf(b, sizeof b, "%d", have);
          cw_vec2 bc = cw_v2(cx + ir * 0.8f, cy + ir * 0.55f);
          cw_r2d_circle(bc, 15 * u, 20, cw_rgba(0.13f, 0.1f, 0.07f, 1));
          nf_text(V.display, b, bc.x, bc.y - 15 * u, 26 * u, cw_rgba(1, 0.96f, 0.86f, 1), CW_ALIGN_CENTER);
        } else { /* not held: the shape in grey on a dashed ring, so a missing kind still reads */
          cw_vec2 c = cw_v2(cx, cy);
          for (int d = 0; d < 12; d += 2) cw_r2d_arc(c, ir * 1.0f, ir * 1.1f, (float)d * PI / 6, (float)(d + 1) * PI / 6, 4, cw_rgba(0.42f, 0.36f, 0.28f, 0.8f));
          nf_icon(k, c, ir * 0.85f, 0.5f);
        }
      }
    }
    /* the bid: a chip over the bid spot */
    u = u0; /* the bid chips sit on the shared table */
    if (s->phase == NF_BID && V.flow == FLOW_PLAY) {
      t3_vec3 bw = nf_bid_pos(s->players, p);
      cw_vec2 bp = screen_of(v3(bw.x + (s->bid[p] == 0xff ? 0.55f : 1.15f), 0.1f, bw.z));
      bool asked = s->bid[p] != 0;
      const char *word = NULL;
      if (s->bid[p] == 0xff) word = "Pass";
      else if (!asked && p == s->bidder) word = "Bidding";
      else if (!asked) word = "Waiting";
      if (word) {
        cw_text_style st = { .size = 26 * u, .own_backdrop = true };
        cw_text_metrics tm = cw_font_measure(V.text, word, &st);
        cw_rect chip = cw_rect_make(bp.x - tm.width * 0.5f - 12 * u, bp.y - 20 * u, tm.width + 24 * u, 40 * u);
        panel(chip, p == s->bidder ? 1 : 0.8f);
        nf_text(V.text, word, bp.x, bp.y - 16 * u, 26 * u, p == s->bidder ? cw_rgba(1, 0.86f, 0.5f, 1) : CREAM, CW_ALIGN_CENTER);
      } else if (s->high_seat == p) {
        cw_vec2 lp = bp;
        cw_text_style st = { .size = 26 * u, .own_backdrop = true };
        cw_text_metrics tm = cw_font_measure(V.text, "Best bid", &st);
        panel(cw_rect_make(lp.x - tm.width * 0.5f - 12 * u, lp.y - 20 * u, tm.width + 24 * u, 40 * u), 1);
        nf_text(V.text, "Best bid", lp.x, lp.y - 16 * u, 26 * u, cw_rgba(1, 0.86f, 0.5f, 1), CW_ALIGN_CENTER);
      }
    }
  }
}

/* the same in a lot panel's few words */
static const char *short_words(int k) {
  if (k == NF_AMBER) return "3 points each";
  if (k == NF_BANNER) return "most +5, fewest -2";
  if (k == NF_FIELD) return "1 each with rain";
  if (k == NF_RAIN) return "1 each, wakes fields";
  if (nf_is_craft(k)) return "sets of kinds";
  if (nf_is_land(k)) return "kept to the end";
  if (k == NF_FEUD) return "you lose 2 banners";
  if (k == NF_FROST) return "you lose 2 rain/fields";
  if (k == NF_RAID) return "you lose 2 crafts";
  if (k == NF_STORM) return "you lose 2 landmarks";
  return "";
}

static cw_rect tip_lot; /* the lot panel as drawn this frame (w 0: none): the tooltip keeps off it */
#include "tips.inc" /* the tooltips */

/* the lot panel: the row's goods and what each does, for the trader deciding (on the bell, or bidding) */
static void hud_lot(const nf_state *s, float u, int seat, const int *worth) {
  if (s->track_n == 0) return;
  int count[NF_KINDS] = { 0 }, kinds[NF_KINDS], nk = 0;
  for (int i = 0; i < s->track_n; i++)
    if (!count[s->track[i]]++) kinds[nk++] = s->track[i];
  float x = V.canvas.x - 560 * u, y = 170 * u, w = 536 * u, rowh = 46 * u, h = 76 * u + rowh * (float)nk;
  tip_lot = cw_rect_make(x, y, w, h);
  panel(tip_lot, 1);
  char b[96];
  snprintf(b, sizeof b, "The row: worth %+d to %s", worth[seat], seat_name(seat));
  nf_text(V.text, b, x + 20 * u, y + 12 * u, 28 * u, cw_rgba(1, 0.86f, 0.5f, 1), CW_ALIGN_LEFT);
  for (int i = 0; i < nk; i++) {
    float cy = y + 72 * u + rowh * (float)i;
    int k = kinds[i];
    cw_r2d_circle(cw_v2(x + 40 * u, cy), 20 * u, 20, cw_rgba(0.94f, 0.9f, 0.81f, 1));
    nf_icon(k, cw_v2(x + 40 * u, cy), 16 * u, 1);
    snprintf(b, sizeof b, "%d %s", count[k], nf_kind_name(k));
    nf_text(V.text, b, x + 72 * u, cy - 15 * u, 24 * u, CREAM, CW_ALIGN_LEFT);
    nf_text(V.text, short_words(k), x + 272 * u, cy - 15 * u, 22 * u, cw_rgba(0.85f, 0.85f, 0.8f, 1), CW_ALIGN_LEFT);
  }
  D.lot_panel++;
}

static void hud_caption(const nf_state *s, float u) {
  int turn = nf_game_turn(&V.g);
  if (V.flow != FLOW_PLAY || turn < 0 || bk_match_over(V.g.match) || nf_game_is_cpu(&V.g, turn)) return;
  int tgt = bk_select_target(V.g.sel, turn);
  bk_move m = nf_target_move(&V.g, tgt);
  if (m == BK_MOVE_NONE) return;
  /* what the choice does is in the tooltip beside it (tips.inc); the lot's list stays at the side */
  if (tgt == TG_BELL || s->phase == NF_BID) {
    int worth[NF_MAX_SEATS];
    nf_lot_worth(s, worth);
    hud_lot(s, u, turn, worth);
  }
}

static void hud_howto(float u, cw_vec2 cs, bool page) {
  float w = 1300 * u, h = 820 * u, x = (cs.x - w) * 0.5f, y = (cs.y - h) * 0.5f;
  if (!page) cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.01f, 0.02f, 0.03f, 0.55f));
  paper_card(cw_rect_make(x, y, w, h));
  nf_text(V.display, "How to play Northlight Fair", cs.x * 0.5f, y + 26 * u, 50 * u, INK, CW_ALIGN_CENTER);
  static const char *const lines[] = {
    "Three seasons of a winter fair. On your turn, do one thing: draw a good from the bag onto the row, or ring the bell to sell the whole row.",
    "A sale: everyone bids once, starting on the ringer's left. Bid one of your face-up stones higher than the best bid, or pass.",
    "The best bid takes the row. Its stone goes to the middle, and the winner takes the stone from the middle face down, for next season.",
    "A ringer nobody answered must bid. A northern light starts a sale too; the fourth light, or the last stone spent, ends the season.",
    NULL,
  };
  float ly = y + 104 * u;
  for (int i = 0; lines[i]; i++) {
    cw_text_style st = { .size = 24 * u, .color = INK, .wrap_width = w - 120 * u, .own_backdrop = true };
    cw_text_metrics m = cw_r2d_text(V.text, lines[i], cw_v2(x + 60 * u, ly), &st);
    ly += m.height + 10 * u;
  }
  ly += 6 * u;
  static const int show[] = { NF_AMBER, NF_BANNER, NF_FIELD, NF_RAIN, NF_CRAFT0, NF_LAND0, NF_FEUD, NF_FROST, NF_RAID, NF_STORM };
  static const char *const names[] = { "Amber", "Banners", "Fields", "Rain", "Crafts", "Landmarks", "Feud", "Frost", "Raid", "Storm" };
  /* the right column starts where its longest line still ends inside the card (Landmarks ran past its edge) */
  float right = x + 70 * u + w * 0.5f - 20 * u;
  for (int i = 1; i < 10; i += 2) {
    char b[96];
    snprintf(b, sizeof b, "%s: %s", names[i], effect_words(show[i]));
    float tw = cw_font_measure(V.text, b, &(cw_text_style){ .size = 23 * u }).width;
    right = fminf(right, x + w - 44 * u - 34 * u - tw);
  }
  for (int i = 0; i < 10; i++) {
    float cx = i % 2 ? right : x + 70 * u, cy = ly + 22 * u + (float)(i / 2) * 50 * u;
    cw_r2d_circle(cw_v2(cx, cy), 21 * u, 20, cw_rgba(0.98f, 0.95f, 0.88f, 1));
    nf_icon(show[i], cw_v2(cx, cy), 17 * u, 1);
    char b[96];
    snprintf(b, sizeof b, "%s: %s", names[i], effect_words(show[i]));
    nf_text(V.text, b, cx + 34 * u, cy - 15 * u, 23 * u, INK, CW_ALIGN_LEFT);
  }
  nf_text(V.text, "At the end: the highest total of stone numbers +5, the lowest -5. Everyone starts on 10. Most points wins.", cs.x * 0.5f,
          y + h - 150 * u, 23 * u, INK, CW_ALIGN_CENTER);
  /* the card is paper: the words plain, as the lines above (the prompt line's dark outline reads heavy on it) */
  bk_prompt_plain(V.text, "{ui_left|ui_right} move between the bag, the bell, your stones and Pass   {ui_accept} do it   {look} look closer", -1,
                  cw_v2(cs.x * 0.5f, y + h - 105 * u), 24 * u, INK, CW_ALIGN_CENTER);
  if (!page) bk_prompt_plain(V.text, "{ui_accept} start", -1, cw_v2(cs.x * 0.5f, y + h - 62 * u), 28 * u, cw_rgba(0.2f, 0.35f, 0.45f, 1), CW_ALIGN_CENTER);
}

static const char *const LINE_NAMES[NF_SC_LINES] = { "Amber", "Banners", "Fields and rain", "Crafts", "Landmarks", "Stones" };

static void hud_season(float u, cw_vec2 cs) {
  const nf_state *s = &V.season_at;
  bool last = V.season_done == NF_SEASONS - 1;
  int lines = last ? NF_SC_LINES : 4;
  float w = 300 * u + 170 * u * (float)s->players, h = (250 + 50 * lines) * u, x = (cs.x - w) * 0.5f, y = (cs.y - h) * 0.5f;
  cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.01f, 0.02f, 0.03f, 0.4f));
  paper_card(cw_rect_make(x, y, w, h));
  char b[64];
  snprintf(b, sizeof b, "Season %d scored", V.season_done + 1);
  nf_text(V.display, b, cs.x * 0.5f, y + 24 * u, 46 * u, INK, CW_ALIGN_CENTER);
  for (int p = 0; p < s->players; p++) {
    float cx = x + 330 * u + 170 * u * (float)p;
    cw_r2d_rect(cw_rect_make(cx - 60 * u, y + 92 * u, 120 * u, 6 * u), bk_seat_color(p));
    nf_text(V.text, seat_name(p), cx, y + 102 * u, 26 * u, INK, CW_ALIGN_CENTER);
  }
  for (int l = 0; l < lines; l++) {
    float ly = y + 150 * u + 50 * u * (float)l;
    nf_text(V.text, LINE_NAMES[l], x + 50 * u, ly, 26 * u, INK, CW_ALIGN_LEFT);
    for (int p = 0; p < s->players; p++) {
      snprintf(b, sizeof b, "%+d", s->last_season_gain[p][l]);
      int g = s->last_season_gain[p][l];
      nf_text(V.display, b, x + 330 * u + 170 * u * (float)p, ly - 4 * u, 32 * u, g > 0 ? cw_rgba(0.1f, 0.4f, 0.2f, 1) : g < 0 ? cw_rgba(0.6f, 0.15f, 0.1f, 1) : INK,
              CW_ALIGN_CENTER);
    }
  }
  float ty = y + 150 * u + 50 * u * (float)lines + 8 * u;
  cw_r2d_rect(cw_rect_make(x + 40 * u, ty - 6 * u, w - 80 * u, 2 * u), INK);
  nf_text(V.text, "Points now", x + 50 * u, ty + 4 * u, 28 * u, INK, CW_ALIGN_LEFT);
  for (int p = 0; p < s->players; p++) {
    snprintf(b, sizeof b, "%d", s->score[p]);
    nf_text(V.display, b, x + 330 * u + 170 * u * (float)p, ty, 36 * u, INK, CW_ALIGN_CENTER);
  }
  bool person = false;
  for (int p = 0; p < V.players; p++) person |= V.seats[p].kind != BK_SEAT_CPU;
  if (person && V.flow_ticks > 60) cw_prompt_text(V.text, last ? "{ui_accept} see the results" : "{ui_accept} next season", -1, cw_v2(cs.x * 0.5f, y + h - 52 * u), 26 * u,
                                                  cw_rgba(0.2f, 0.35f, 0.45f, 1), CW_ALIGN_CENTER);
}

static void hud_results(const nf_state *s, float u, cw_vec2 cs) {
  float w = 820 * u, h = (240 + 56 * s->players) * u, x = (cs.x - w) * 0.5f, y = (cs.y - h) * 0.5f;
  cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.01f, 0.02f, 0.03f, 0.45f));
  paper_card(cw_rect_make(x, y, w, h));
  int win = nf_winners(s), nw = __builtin_popcount((unsigned)win), wi = __builtin_ctz((unsigned)(win ? win : 1));
  char b[96];
  if (nw == 1) snprintf(b, sizeof b, "%s wins the fair", seat_name(wi));
  else snprintf(b, sizeof b, "A shared win");
  nf_text(V.display, b, cs.x * 0.5f, y + 26 * u, 48 * u, INK, CW_ALIGN_CENTER);
  int order[NF_MAX_SEATS];
  for (int p = 0; p < s->players; p++) order[p] = p;
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0 && s->score[order[j]] > s->score[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
  for (int i = 0; i < s->players; i++) {
    int p = order[i];
    float ly = y + 110 * u + 56 * u * (float)i;
    cw_r2d_rect(cw_rect_make(x + 70 * u, ly + 4 * u, 10 * u, 30 * u), bk_seat_color(p));
    nf_text(V.text, seat_name(p), x + 96 * u, ly, 30 * u, INK, CW_ALIGN_LEFT);
    snprintf(b, sizeof b, "%d points   stones %d", s->score[p], nf_stone_total(s, p));
    nf_text(V.text, b, x + w - 70 * u, ly + 2 * u, 26 * u, INK, CW_ALIGN_RIGHT);
  }
  if (V.results_ticks > 60 || V.g.match == NULL)
    bk_prompt_plain(V.text, "{ui_accept} play again   {ui_back} back to the title", -1, cw_v2(cs.x * 0.5f, y + h - 62 * u), 26 * u,
                   cw_rgba(0.2f, 0.35f, 0.45f, 1), CW_ALIGN_CENTER);
}

static void hud(float dt) {
  const nf_state *s = st_now();
  tip_lot = (cw_rect){ 0 };
  int worth[NF_MAX_SEATS];
  nf_lot_worth(s, worth);
  cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
  V.canvas = cw_r2d_canvas_size(); /* inside the pass: outside it, the size is the last pass's (a card face's target) */
  float u = U();
  cw_vec2 cs = V.canvas;
  hud_mats(s, u, worth);
  hud_top(s, u);
  if (V.flow == FLOW_PLAY) hud_caption(s, u);
  bk_marks_draw(&V.accents, V.cam);
  bk_deltas_draw(&V.deltas, V.display, 44 * u);
  tips_draw(s, dt, V.flow != FLOW_PLAY || bk_match_over(V.g.match)); /* the tooltip (tips.inc) */
  if (bk_rules_begin(V.flow == FLOW_HOWTO)) hud_howto(u, cs, false), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  else if (V.flow == FLOW_SEASON) hud_season(u, cs);
  else if (V.flow == FLOW_RESULTS) hud_results(s, u, cs);
  cw_r2d_end();
}

/* ── flow ── */

static void begin_match(uint64_t seed) {
  V.g.fast = test_on("NF_FAST");
  {
    const char *hide = cw_test_env("NF_TEST_HIDE"); /* a control: the table never offers this kind of move */
    V.g.hide_kind = !hide ? -1 : !strcmp(hide, "draw") ? NF_KIND_DRAW : !strcmp(hide, "call") ? NF_KIND_CALL : !strcmp(hide, "bid") ? NF_KIND_BID : !strcmp(hide, "pass") ? NF_KIND_PASS : -1;
  }
  nf_game_start(&V.g, V.players, V.seats, seed);
  place_seats(V.players);
  place_targets(st_now());
  for (int s = 0; s < NF_MAX_SEATS; s++) bk_counter_init(&V.score[s], NF_START_SCORE);
  V.accents.count = 0;
  bk_deltas_init(&V.deltas);
  memset(V.fly, 0, sizeof V.fly);
  memset(V.stone_pose, 0, sizeof V.stone_pose);
  for (int i = 0; i < NF_TRACK; i++) V.track_t[i] = 1;
  for (int i = 0; i < NF_LIGHTS; i++) V.light_t[i] = 1;
  V.prev = *st_now();
  V.in_match = true;
  V.results_ticks = V.flow_ticks = 0;
}

static void start_match(void) {
  V.match_no++;
  uint64_t seed = bk_seed_mix((uint64_t)V.match_no, 0x4e4c46ull);
  const char *sv = cw_test_env("NF_SEED");
  if (sv && *sv) seed = strtoull(sv, NULL, 10) + (uint64_t)V.match_no - 1;
  V.start_seed = seed;
  V.start_flow = V.flow;
  begin_match(seed);
  V.fresh = true;
  R.replaying = 0;
  D.replay_done = 0;
  cw_input_record_begin(); /* the whole match: pad presses, CPU presses and pointer picks */
}

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active() || !V.in_match) {
    cw_reply_error(r, "replay needs a match in play");
    return;
  }
  R.want_hash = (uint32_t)bk_match_hash(V.g.match);
  cw_input_record_end();
  R.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(R.recording);
  R.recording = malloc(len ? len : 1);
  if (!R.recording) CW_FATAL("northlightfair: no memory for the recording");
  memcpy(R.recording, d, len);
  R.len = len;
  V.flow = V.start_flow;
  begin_match(V.start_seed);
  if (!cw_input_replay_begin(R.recording, R.len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  R.replaying = 1;
  D.replay_done = D.replay_match = D.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, R.want_hash, R.want_input);
}

static void on_start(int players, void *user) {
  (void)players, (void)user;
  int n = bk_lobby_seats(V.seats, NF_MAX_SEATS);
  if (n < 2) { /* playing alone: two computer traders join */
    V.seats[1] = (bk_seat){ BK_SEAT_CPU, 1 };
    V.seats[2] = (bk_seat){ BK_SEAT_CPU, 0 };
    n = 3;
  }
  V.players = n;
  bool all_cpu = true;
  for (int s = 0; s < n; s++) all_cpu &= V.seats[s].kind == BK_SEAT_CPU;
  V.flow = all_cpu || test_on("NF_SKIP_HOWTO") ? FLOW_PLAY : FLOW_HOWTO;
  start_match();
}

static void on_quit(void *user) {
  (void)user;
  nf_game_end(&V.g);
  V.in_match = false;
}

static void on_pause_item(int i, void *user) {
  (void)user;
  if (i == 0 && V.flow == FLOW_PLAY) V.flow = FLOW_HOWTO;
}

static const char *const CREDIT_LINES[] = {
  "Code, rules text and all art: this repository (MIT). The goods, stones and boards are drawn by code in games/northlightfair/src/art.c;",
  "the table, bag and bell are built in code.",
  "Font: Oswald (assets/fonts/Oswald-VF.ttf), copyright 2016 The Oswald Project Authors, SIL Open Font License 1.1.",
  "Engine: cartwheel-engine (MIT).",
  NULL,
};
static bk_credits CREDITS = { .title = "Northlight Fair", .inspired_by = "Inspired by Ra (Reiner Knizia)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  V.canvas = canvas;
  hud_howto(canvas.y / 1080.0f, canvas, true);
}

/* the menus' tick (bk_title, after the kit reads NF_SEATS): the self-playing cart seats three computer traders */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef NF_AUTO
  static bool auto_started;
  static int title_ticks;
  if (screen == CW_SHELL_TITLE) title_ticks++;
  if (!auto_started && !bk_lobby_started_by_test() && title_ticks > 2) {
    auto_started = true;
    cw_shell_start_seats(3, (int[]){ CW_SHELL_CPU_HARD, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_EASY });
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = {
  .surface = { -0.02f, 1, 1.2f, 0.03f },
  .test_env = "NF_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void debug_register(void) {
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_f32("bk.seat_scale", &seat_scale);
  cw_debug_i32("nf.ticks", &D.ticks);
  cw_debug_i32("nf.flow", &D.flow); /* 0 how-to-play, 1 play, 2 a season's scoring, 3 results */
  cw_debug_i32("nf.in_match", &D.in_match);
  cw_debug_i32("nf.players", &D.players);
  cw_debug_i32("nf.phase", &D.phase); /* 0 act, 1 draw, 2 bid, 3 over */
  cw_debug_i32("nf.turn", &D.turn);
  cw_debug_i32("nf.season", &D.season);
  cw_debug_i32("nf.track_n", &D.track_n);
  cw_debug_i32("nf.lights", &D.lights);
  cw_debug_i32("nf.high", &D.high);
  cw_debug_i32("nf.high_seat", &D.high_seat);
  cw_debug_i32("nf.bidder", &D.bidder);
  cw_debug_i32("nf.caller", &D.caller);
  cw_debug_i32("nf.moves", &D.moves);
  cw_debug_i32("nf.sales", &D.sales);
  cw_debug_i32("nf.finished", &D.finished);
  cw_debug_i32("nf.winners", &D.winners);
  cw_debug_i32("nf.cpu_seat", &D.cpu_seat);
  cw_debug_i32("nf.cursor", &D.cursor);
  cw_debug_i32("nf.ignored", &D.ignored);
  cw_debug_i32("nf.match_no", &D.match_no);
  cw_debug_i32("nf.bag", &D.bag);
  cw_debug_field("nf.score", D.score, CW_DBG_I32, NF_MAX_SEATS);
  cw_debug_field("nf.worth", D.worth, CW_DBG_I32, NF_MAX_SEATS);
  cw_debug_field("nf.worth_shown", D.worth_shown, CW_DBG_I32, NF_MAX_SEATS);
  cw_debug_field("nf.up", D.up, CW_DBG_I32, NF_MAX_SEATS);
  cw_debug_field("nf.bid", D.bid, CW_DBG_I32, NF_MAX_SEATS);
  cw_debug_field("nf.by_pad", D.by_pad, CW_DBG_I32, NF_KIND_N); /* draw, call, bid, pass */
  cw_debug_field("nf.by_pointer", D.by_pointer, CW_DBG_I32, NF_KIND_N);
  cw_debug_field("nf.by_cpu", D.by_cpu, CW_DBG_I32, NF_KIND_N);
  cw_debug_field("nf.enabled", D.enabled, CW_DBG_I32, TG_COUNT);
  cw_debug_field("nf.target_px", D.target_px, CW_DBG_I32, 2 * TG_COUNT);
  cw_debug_field("nf.ledger_rules", D.ledger_rules, CW_DBG_I32, NF_MAX_SEATS * NF_KINDS);
  cw_debug_field("nf.ledger_shown", D.ledger_shown, CW_DBG_I32, NF_MAX_SEATS * NF_KINDS);
  cw_debug_i32("nf.ledger_mismatch", &D.ledger_mismatch);
  cw_debug_i32("nf.worth_mismatch", &D.worth_mismatch);
  cw_debug_i32("nf.ghost_shown", &D.ghost_shown);
  cw_debug_i32("nf.lot_panel", &D.lot_panel);
  cw_debug_i32("nf.season_cards", &D.season_cards);
  cw_debug_i32("nf.settled", &D.settled); /* 1: no piece is moving (art frames are taken at rest) */
  cw_debug_u32("nf.hash_lo", &D.hash_lo);
  cw_debug_u32("nf.hash_hi", &D.hash_hi);
  cw_debug_i32("nf.replaying", &D.replaying);
  cw_debug_i32("nf.replay_done", &D.replay_done);
  cw_debug_i32("nf.replay_match", &D.replay_match);
  cw_debug_i32("nf.replay_hash_match", &D.replay_hash_match);
  cw_debug_command("replay", "replay: the match so far again from its own recording, then compare (nf.replay_match)", cmd_replay);
}

static void debug_update(void) {
  D.flow = V.flow, D.in_match = V.in_match, D.players = V.players, D.match_no = V.match_no;
  if (!V.g.match) return;
  const nf_state *s = st_now();
  D.phase = s->phase, D.turn = nf_game_turn(&V.g), D.season = s->season, D.track_n = s->track_n, D.lights = s->lights;
  D.high = s->high, D.high_seat = s->high_seat, D.bidder = s->bidder, D.caller = s->caller, D.moves = s->moves, D.sales = s->sales;
  D.winners = nf_winners(s), D.bag = nf_bag_total(s);
  D.cpu_seat = nf_game_is_cpu(&V.g, D.turn);
  D.cursor = D.turn >= 0 ? bk_select_target(V.g.sel, D.turn) : -1;
  D.ignored = V.g.presses_ignored;
  uint64_t h = bk_match_hash(V.g.match);
  D.hash_lo = (uint32_t)h, D.hash_hi = (uint32_t)(h >> 32);
  int worth[NF_MAX_SEATS];
  nf_lot_worth(s, worth);
  int wm = 0;
  for (int p = 0; p < NF_MAX_SEATS; p++) {
    bool in = p < s->players;
    D.score[p] = in ? s->score[p] : 0;
    D.worth[p] = in ? worth[p] : 0;
    D.up[p] = in ? nf_up_count(s, p) : 0;
    D.bid[p] = in && s->phase == NF_BID ? s->bid[p] : 0;
    if (in && s->track_n > 0 && V.flow == FLOW_PLAY && D.worth_shown[p] != worth[p]) wm++;
  }
  D.worth_mismatch = wm;
  int lm = 0;
  for (int p = 0; p < NF_MAX_SEATS; p++)
    for (int k = 0; k < NF_KINDS; k++) {
      int i = p * NF_KINDS + k;
      D.ledger_rules[i] = p < s->players ? s->have[p][k] : 0;
      if (p < s->players && k < NF_LIGHT && D.ledger_rules[i] != D.ledger_shown[i]) lm++;
    }
  D.ledger_mismatch = lm;
  for (int k = 0; k < NF_KIND_N; k++) D.by_pad[k] = V.g.moves_by[NF_BY_PAD][k], D.by_pointer[k] = V.g.moves_by[NF_BY_POINTER][k], D.by_cpu[k] = V.g.moves_by[NF_BY_CPU][k];
  for (int t = 0; t < TG_COUNT; t++) {
    D.enabled[t] = bk_select_enabled(V.g.sel, t) && V.flow == FLOW_PLAY && !D.cpu_seat;
    cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), 0, t);
    D.target_px[2 * t] = (int32_t)lroundf(q.x), D.target_px[2 * t + 1] = (int32_t)lroundf(q.y);
  }
  D.replaying = R.replaying;
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Northlight Fair", .subtitle = "a winter fair of open bids", .start = on_start, .quit = on_quit,
                      .pause_items = { "How to play" }, .pause_item = on_pause_item };
  bk_lobby_desc(&d, NF_MAX_SEATS, SEAT_NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.display = cw_font_load("fonts/Oswald-VF.ttf", NULL);
  V.text = cw_ui_font_sans();
  cw_font_preload_range(V.display, 32, 126);
  CREDITS.font = V.display;
  nf_art_fonts(V.display, V.text);
  V.canvas = cw_v2(1280, 720); /* until the first HUD pass reads it */
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  cw_node3d_set_position(V.cam, v3(0, 12.4f, 9.6f));
  cw_node_set(V.cam, "fov", cw_val_float(39.5f));
  cw_node3d_look_at(V.cam, v3(0, 0, 0.05f), (t3_vec3){ 0, 1, 0 });
  V.art_cam = 1;
  bk_cards_init(V.tree, nf_paint, NULL);
  nf_game_init(&V.g);
  tips_init();
  build_table();
  for (int k = 0; k < 5; k++) V.snd[k] = synth(k);
  V.sound_ok = true;
  debug_register();
  /* the table before a match: three traders set out, nobody to move */
  V.players = 3;
  for (int s = 0; s < 3; s++) V.seats[s] = (bk_seat){ BK_SEAT_CPU, 1 };
  nf_game_start(&V.g, 3, V.seats, 1);
  place_seats(3);
  place_targets(st_now());
  V.prev = *st_now();
}

static void fixed_update_inner(void) {
  if (!cw_shell_update()) return;
  if (!V.in_match) return;
  if (V.fresh) { V.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  if (R.replaying && !cw_input_replay_active()) {
    D.replay_match = (uint32_t)bk_match_hash(V.g.match) == R.want_hash;
    D.replay_hash_match = cw_input_replay_hash() == R.want_input;
    R.replaying = 0;
    D.replay_done = 1;
    cw_info("northlightfair replay: state %s, input hash %s", D.replay_match ? "same" : "DIFFERENT", D.replay_hash_match ? "same" : "DIFFERENT");
  }
  /* the cursors read directions and pointer points on the camera's picture */
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < NF_MAX_SEATS; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  bool person = false;
  int first_person = -1;
  for (int p = 0; p < V.players; p++)
    if (V.seats[p].kind != BK_SEAT_CPU) {
      person = true;
      if (first_person < 0) first_person = p;
    }
  /* the cards (how-to, a season, the results): a hot seat's shared pad answers for the first person */
  if (V.flow != FLOW_PLAY) cw_shell_set_turn(first_person);
  if (V.flow == FLOW_HOWTO) {
    for (int p = 0; p < V.players; p++)
      if (cw_action_just_pressed(p, V.g.ok)) V.flow = FLOW_PLAY;
    return;
  }
  if (V.flow == FLOW_SEASON) {
    V.flow_ticks++;
    bool go = V.flow_ticks >= (person ? 900 : 300);
    for (int p = 0; p < V.players && V.flow_ticks > 60; p++) go |= person && cw_action_just_pressed(p, V.g.ok);
    if (go) V.flow = bk_match_over(V.g.match) ? FLOW_RESULTS : FLOW_PLAY, V.flow_ticks = 0;
    return;
  }
  if (V.flow == FLOW_RESULTS) {
    V.results_ticks++;
    for (int p = 0; p < V.players && V.results_ticks > 60; p++) {
      if (cw_action_just_pressed(p, V.g.ok)) { V.flow = FLOW_PLAY; start_match(); return; }
      if (cw_action_just_pressed(p, V.g.back)) { on_quit(NULL); cw_shell_to_title(); return; }
    }
    bool self_playing = !person;
#ifdef NF_AUTO
    self_playing = true;
#endif
    if (test_on("NF_ONE_MATCH")) self_playing = false;
    if (self_playing && V.results_ticks >= 360) { V.flow = FLOW_PLAY; start_match(); }
    return;
  }
  int turn = nf_game_turn(&V.g);
  cw_shell_set_turn(bk_match_over(V.g.match) ? -1 : turn);
  place_targets(st_now());
  nf_game_tick(&V.g);
  place_targets(st_now());
  const nf_state *s = st_now();
  tick_changes(&V.prev, s);
  if (s->season != V.prev.season || (s->phase == NF_OVER && V.prev.phase != NF_OVER)) {
    V.season_at = *s;
    V.season_done = s->phase == NF_OVER ? NF_SEASONS - 1 : V.prev.season;
    V.flow = FLOW_SEASON;
    V.flow_ticks = 0;
    D.season_cards++;
    if (s->phase == NF_OVER) D.finished++;
  }
  V.prev = *s;
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  D.ticks++;
  fixed_update_inner();
  debug_update();
}

static void update(void *user, double dt) {
  (void)user;
  if (V.art_cam == 1 && cw_frame_index() > 2) {
    V.art_cam = 0;
    if (test_on("NF_ART_CAM")) {
      cw_node3d_set_position(V.cam, v3(-2.8f, 7.0f, 5.2f));
      cw_node_set(V.cam, "fov", cw_val_float(44));
      cw_node3d_look_at(V.cam, v3(-0.7f, 0, -1.3f), (t3_vec3){ 0, 1, 0 });
    }
  }
  if (!V.built || !V.g.match) return;
  float fdt = (float)dt;
  V.t += fdt;
  const nf_state *s = st_now();
  int turn = nf_game_turn(&V.g);
  if (V.in_match && V.flow == FLOW_PLAY && turn >= 0 && !nf_game_is_cpu(&V.g, turn)) bk_select_pointer(V.g.sel, turn, V.tree);
  bk_select_update(V.g.sel, fdt);
  for (int p = 0; p < s->players; p++) {
    if (V.score[p].target != s->score[p]) {
      int d = s->score[p] - V.score[p].target;
      bk_counter_set(&V.score[p], s->score[p]);
      t3_vec3 m = nf_mat_pos(s->players, p);
      bk_deltas_add(&V.deltas, screen_of(v3(m.x, 0.1f, m.z - NF_MAT_D * 0.5f * nf_mat_scale(s->players, p))), d, d >= 0 ? cw_rgba(0.6f, 1, 0.7f, 1) : cw_rgba(1, 0.55f, 0.45f, 1));
    }
    bk_counter_update(&V.score[p], fdt);
  }
  bk_deltas_update(&V.deltas, fdt);
  sync(fdt);
  sync_cursor(fdt);
  play_wanted();
  {
    bool still = V.bell_swing <= 0;
    for (int i = 0; i < NFLY; i++) still &= !V.fly[i].live;
    for (int i = 0; i < s->track_n; i++) still &= V.track_t[i] >= 1;
    for (int i = 0; i < s->lights; i++) still &= V.light_t[i] >= 1;
    for (int v = 1; v <= 13; v++) {
      bk_pose to;
      bool shown;
      stone_target(s, v, &to, &shown);
      if (shown) still &= fabsf(V.stone_pose[v].pos.x - to.pos.x) + fabsf(V.stone_pose[v].pos.y - to.pos.y) + fabsf(V.stone_pose[v].pos.z - to.pos.z) < 0.02f;
    }
    D.settled = still;
  }
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  bool play = cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE;
  if (V.in_match && play && cw_shell_hud_shown() && !bk_hud_hidden()) hud(1.0f / 60.0f);
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Northlight Fair", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
