/* Hoardwake: the table and the HUD. See view.h. */
#include "boardkit/bk_accent.h"
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_contrast.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "layout.h"

/* art.png cells (tools/make-textures.mjs ICONS) */
enum { ART_SKILL, ART_SWORD, ART_BOOT, ART_NOISE, ART_HUSH, ART_GOLD, ART_DRAW, ART_HEART, ART_RUNE, ART_REMOVE, ART_STAR,
       ART_DANGER, ART_MARK, ART_GEM, ART_KEY, ART_SATCHEL, ART_CROWN, ART_CHEST, ART_CRYSTAL, ART_SHOP, ART_FANG, ART_LOCK,
       ART_DRAGON, ART_BURGLAR, ART_CUBE, ART_FOOT, ART_WOUND, ART_GATE, ART_SKULL, ART_GEAR };

#define TRAY_PER 16
#define FLY_MAX 48
#define BANNER_HOLD 1.6f /* a news line is up at least this long (s) before the next replaces it */
#define BANNER_IN 0.34f  /* its fade in */
#define BANNER_LIFE 3.2f /* and how long it stays with nothing after it */
#define BANNER_QUEUE 3

typedef struct walk {
  t3_vec3 from, to;
  float t, len;
  bool on, rune;
} walk;

typedef struct fly {
  cw_node node;
  t3_vec3 from, to;
  float t, delay, len, arc;
  bool on, hide_after;
} fly;

static struct {
  cw_tree *tree;
  cw_node world, camera, root;
  hb_board board;
  int players, beat_seen;
  cw_node pawn[HW_MAX_P], ghost, hover, active, reach[HG_MAX_TARGETS];
  t3_material *reach_mat, *hover_mat, *active_mat;
  t3_vec3 pawn_at[HW_MAX_P];
  walk walks[HW_MAX_P];
  cw_node tray[HW_MAX_P][TRAY_PER];
  cw_node spent[HW_DRAGON_CUBES];
  fly flies[FLY_MAX];
  cw_node drawn[5];
  int drawn_owner;
  float drawn_t;
  float head_lift, wake_glow, wake_hold;
  cw_texture art;
  char banner[200];
  uint32_t banner_rgba;
  float banner_t;
  /* banners wait their turn: each news line stays up at least BANNER_HOLD before the next replaces it (a fast table
   * made up to three a second, too fast to read); the queue keeps the newest BANNER_QUEUE lines */
  struct { char msg[200]; uint32_t rgba; } queued[BANNER_QUEUE];
  int nqueued, banner_rush;
  float banner_last; /* V.time of the last change */
  int32_t banner_changes, banner_min_gap_ms, banner_paced;
  int moving;
  float time;
  bk_deltas deltas;
  bk_marks accents;
  /* the grounding check (hoardwake.ground_*): props and idle burglars against the floor or table under them; the test
   * switch HOARDWAKE_TEST_LIFT=<units> lifts them all (its control) */
  float lift;
  bool lift_seen;
  int32_t ground_checked, ground_off, ground_worst_mm;
  cw_sound snd_step, snd_coin, snd_chime, snd_roar, snd_clack, snd_bell;
  bool sound_ok;
} V;

/* ── helpers ─────────────────────────────────────────────────────────── */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 lerp3(t3_vec3 a, t3_vec3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static void show(cw_node n, bool on) { if (cw_node_valid(n)) cw_node_set(n, "visible", cw_val_bool(on)); }
static cw_color with_a(cw_color c, float a) { c.a *= a; return c; }
static uint32_t colour_hex(cw_color c) {
  return (uint32_t)(clampf(c.r, 0, 1) * 255) << 16 | (uint32_t)(clampf(c.g, 0, 1) * 255) << 8 | (uint32_t)(clampf(c.b, 0, 1) * 255);
}
static cw_font font(void) { return cw_ui_font_sans(); }
static float text_w(const char *s, float size) { return cw_font_measure(font(), s, &(cw_text_style){ .size = size }).width; }
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  float w = al == CW_ALIGN_LEFT ? 0 : text_w(s, size);
  float ox = al == CW_ALIGN_CENTER ? w * 0.5f : al == CW_ALIGN_RIGHT ? w : 0;
  bool dark = c.r + c.g + c.b < 0.9f;
  /* light text sits on the dark panels and bands (and its own dark outline): a seat colour there is that seat's
   * readable ink, any other light colour made readable on the panels' dark (bk_contrast.h) */
  if (!dark) c = bk_ink_on(c, cw_hex(0x1a1412ff), NULL, 0);
  cw_r2d_text(font(), s, cw_v2(x - ox, y), &(cw_text_style){ .size = size, .color = c, .outline_width = dark ? 0 : size * 0.1f,
                                                              .outline_color = cw_rgba(0.02f, 0.02f, 0.02f, 0.85f * c.a) });
}
static void icon(int cell, float cx, float cy, float size, float a) {
  cw_sprite sp = { .texture = V.art, .src = { (float)(cell % 8) * 256.0f, (float)(cell / 8) * 256.0f, 256, 256 }, .pos = cw_v2(cx, cy),
                   .size = { size, size }, .pivot = { 0.5f, 0.5f }, .color = cw_rgba(1, 1, 1, a) };
  cw_r2d_sprite(&sp);
}
static void panel(float x, float y, float w, float h, float a) {
  x = 2 * roundf(x * 0.5f), y = 2 * roundf(y * 0.5f), w = 2 * roundf(w * 0.5f), h = 2 * roundf(h * 0.5f);
  cw_r2d_round_rect((cw_rect){ x, y, w, h }, fminf(h * 0.2f, 12), 6, cw_rgba(0.07f, 0.05f, 0.05f, 0.88f * a));
  cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, fminf(h * 0.2f, 12), 2, 6, cw_rgba(0.78f, 0.6f, 0.42f, 0.5f * a));
}
static const char *const BURGLARS[HW_MAX_P] = { "Wren", "Corvin", "Isolde", "Moth" };
static const char *who_name(int p) { return BURGLARS[p & 3]; }
/* the small word after a burglar's name: a computer's level, "you" when one person plays, nothing for a person among
 * several (each is known by the name) */
static const char *who_tag(const hg_game *g, int p, char *buf, size_t cap) {
  if (hg_cpu(g, p)) snprintf(buf, cap, "%s", hg_level_name(g->level[p]));
  else snprintf(buf, cap, "%s", g->seats == 1 ? "you" : "");
  return buf;
}
/* who plays a burglar, in words for a line of text: " (computer)", " (you)" or nothing */
static const char *who_kind(const hg_game *g, int p) { return hg_cpu(g, p) ? " (computer)" : g->seats == 1 ? " (you)" : ""; }
static float tag_pill_k(const char *t, float x, float y, float k) { /* k: the size it is drawn at */
  if (!t[0]) return 0;
  float w = text_w(t, 15 * k) + 12 * k;
  cw_r2d_round_rect((cw_rect){ x, y, w, 21 * k }, 10 * k, 6, cw_hex(0xe8dcc0ff));
  text(t, x + 6 * k, y + 1 * k, 15 * k, cw_hex(0x2a2010ff), CW_ALIGN_LEFT);
  return w;
}
static float tag_pill(const char *t, float x, float y) { return tag_pill_k(t, x, y, 1); }
static uint32_t kind_rgba(int t) {
  switch (HW_CARD[t].kind) {
  case K_START: return 0x6a6058ff;
  case K_RESERVE: return 0x5a6a7aff;
  case K_HERO: return 0x2a8a78ff;
  case K_ITEM: return 0x3a6ab8ff;
  case K_DEVICE: return 0x7a6a8aff;
  default: return 0xb03a2aff;
  }
}
static const char *kind_word(int t) {
  switch (HW_CARD[t].kind) {
  case K_START: return "starting card";
  case K_RESERVE: return "reserve card";
  case K_HERO: return "hero";
  case K_ITEM: return "item";
  case K_DEVICE: return "device";
  default: return "monster";
  }
}

/* a card's effects as icon and number pairs, the most important first */
typedef struct fx_item { int icon, n; } fx_item;
static int card_fx(int t, fx_item *out) {
  const hw_card *c = &HW_CARD[t];
  int n = 0;
#define FX(ic, v) do { if ((v) > 0 && n < 6) out[n].icon = (ic), out[n++].n = (v); } while (0)
  FX(ART_SKILL, c->skill);
  FX(ART_SWORD, c->sword);
  FX(ART_BOOT, c->boot);
  FX(ART_RUNE, c->rune);
  FX(ART_GOLD, c->gold);
  FX(ART_DRAW, c->draw);
  FX(ART_HEART, c->heal);
  FX(ART_HUSH, -c->noise);
  FX(ART_REMOVE, c->trash);
  if (c->fx == FX_GONG) FX(ART_NOISE, 2);
  if (c->fx == FX_RINGLEADER) FX(ART_BURGLAR, 1);
  FX(ART_NOISE, c->noise);
#undef FX
  return n;
}

/* ── sounds (synthesised) ────────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 3 ? 16 : kind == 2 ? 12 : 3) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 3571u + (uint32_t)kind * 7919u;
  float lp = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    lp += (noise - lp) * 0.08f;
    switch (kind) {
    case 0: v = (sinf(6.2832f * 140 * t) * 0.5f + lp * 1.2f) * expf(-t * 40) * 0.6f; break; /* a soft step on stone */
    case 1: v = (sinf(6.2832f * 1320 * t) * 0.5f + sinf(6.2832f * 1980 * t) * 0.3f) * expf(-t * 18) * fminf(1, t * 200); break; /* coins */
    case 2: v = (sinf(6.2832f * 523 * t) * 0.4f + sinf(6.2832f * 659 * t) * 0.3f + sinf(6.2832f * 784 * t) * 0.3f) * expf(-t * 2.2f) * fminf(1, t * 60); break; /* a treasure chord */
    case 3: { /* the dragon: a low growl that swells and fades */
      float env = fminf(1, t * 3) * expf(-t * 1.6f);
      v = (sinf(6.2832f * (48 + 6 * sinf(t * 23)) * t) * 0.6f + lp * 2.2f) * env;
      break;
    }
    case 4: v = (lp * 2.0f + sinf(6.2832f * 900 * t) * 0.2f) * expf(-t * 55); break; /* a cube on wood */
    default: v = (sinf(6.2832f * 880 * t) * 0.5f + sinf(6.2832f * 1320 * t) * 0.25f) * expf(-t * 6) * fminf(1, t * 300); /* a bell */
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}
static void sfx(cw_sound s, float vol, float pitch) {
  if (V.sound_ok) cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch });
}

/* ── setup ───────────────────────────────────────────────────────────── */

static t3_vec3 tray_spot(int p, int k) {
  t3_vec3 t = V.board.tray_at;
  return v3(t.x - 1.8f + (float)(k % 8) * 0.24f + (float)(p % 2) * 2.0f, t.y + 0.08f + (float)(k / 8) * 0.21f, t.z - 0.55f + (float)(p / 2) * 0.95f);
}
static t3_vec3 bag_mouth(void) { return v3(V.board.bag_at.x, V.board.bag_at.y + 1.65f, V.board.bag_at.z); }

void view_init(cw_tree *t, hg_game *g) {
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) V.world = cw_tree_root(t);
  V.camera = cw_node_get(V.world, "Camera");
  if (!cw_node_valid(V.camera)) CW_FATAL("hoardwake: main.cwscene has no Camera");
  g->camera = V.camera;
  t3_vec3 at, look;
  hg_camera_pose(&at, &look);
  cw_node3d_set_position(V.camera, at);
  cw_node3d_look_at(V.camera, look, v3(0, 1, 0));
  V.root = hb_group(V.world, "Table");
  hb_build(&V.board, V.root);
  cw_debug_i32("hoardwake.ground_checked", &V.ground_checked);
  cw_debug_i32("hoardwake.ground_off", &V.ground_off);
  cw_debug_i32("hoardwake.ground_worst_mm", &V.ground_worst_mm);
  /* banner pace: changes so far, the shortest time between two (ms), and 1 once six or more changed, none sooner
   * than BANNER_HOLD after the last. HOARDWAKE_TEST_BANNER_RUSH=1: every line shows at once (the pace check's control) */
  cw_debug_i32("hoardwake.banner_changes", &V.banner_changes);
  cw_debug_i32("hoardwake.banner_min_gap_ms", &V.banner_min_gap_ms);
  cw_debug_i32("hoardwake.banner_paced", &V.banner_paced);
  V.art = cw_texture_load("textures/art.png", &(cw_texture_desc){ .mipmaps = true });
  if (!V.art.id) CW_FATAL("hoardwake: textures/art.png did not load");
  /* rings: the rooms a move reaches, the room under the cursor, the burglar to move */
  t3_geometry *rg = t3_ring_geometry_new(0.74f, 0.92f, 40, 1);
  V.reach_mat = t3_mesh_basic_material_new(0xffe08a);
  V.reach_mat->transparent = true, V.reach_mat->opacity = 0.8f, V.reach_mat->depth_write = false;
  V.hover_mat = t3_mesh_basic_material_new(0xffffff);
  V.hover_mat->transparent = true, V.hover_mat->opacity = 1.0f, V.hover_mat->depth_write = false;
  V.active_mat = t3_mesh_basic_material_new(0xffd040);
  V.active_mat->transparent = true, V.active_mat->opacity = 0.9f, V.active_mat->depth_write = false;
  for (int i = 0; i < HG_MAX_TARGETS; i++) {
    V.reach[i] = hb_mesh_node(V.root, "Reach", rg, V.reach_mat, false, false);
    cw_node3d_set_rotation(V.reach[i], v3(-1.5708f, 0, 0));
    show(V.reach[i], false);
  }
  V.hover = hb_mesh_node(V.root, "Hover", rg, V.hover_mat, false, false);
  cw_node3d_set_rotation(V.hover, v3(-1.5708f, 0, 0));
  cw_node3d_set_scale(V.hover, v3(1.12f, 1.12f, 1));
  show(V.hover, false);
  t3_geometry *ag = t3_ring_geometry_new(0.55f, 0.75f, 32, 1);
  V.active = hb_mesh_node(V.root, "ActiveRing", ag, V.active_mat, false, false);
  cw_node3d_set_rotation(V.active, v3(-1.5708f, 0, 0));
  show(V.active, false);
  t3_release(rg), t3_release(ag);
  /* cubes: the tray (per seat), the dragon's spent black cubes, the cubes in flight, the one drawn */
  for (int p = 0; p < HW_MAX_P; p++)
    for (int k = 0; k < TRAY_PER; k++) {
      V.tray[p][k] = hb_cube(V.root, p);
      cw_node3d_set_position(V.tray[p][k], tray_spot(p, k));
      cw_node3d_set_rotation(V.tray[p][k], v3(0, (float)((k * 37 + p * 11) % 20) * 0.05f, 0));
      show(V.tray[p][k], false);
    }
  for (int k = 0; k < HW_DRAGON_CUBES; k++) {
    V.spent[k] = hb_cube(V.root, 4);
    t3_vec3 s = V.board.spent_at;
    cw_node3d_set_position(V.spent[k], v3(s.x + (float)(k % 6) * 0.23f, s.y + 0.1f + (float)(k / 12) * 0.21f, s.z + (float)((k / 6) % 2) * 0.23f));
    show(V.spent[k], false);
  }
  for (int i = 0; i < FLY_MAX; i++) show(V.flies[i].node = hb_cube(V.root, i % 4), false);
  for (int o = 0; o < 5; o++) show(V.drawn[o] = hb_cube(V.root, o), false), cw_node3d_set_scale(V.drawn[o], v3(1.6f, 1.6f, 1.6f));
  V.drawn_owner = -1;
  V.snd_step = synth(0), V.snd_coin = synth(1), V.snd_chime = synth(2), V.snd_roar = synth(3), V.snd_clack = synth(4), V.snd_bell = synth(5);
  V.sound_ok = true;
}

void view_start(const hg_game *g) {
  for (int p = 0; p < HW_MAX_P; p++)
    if (cw_node_valid(V.pawn[p])) cw_node_free(V.pawn[p]), V.pawn[p] = (cw_node){ 0 };
  if (cw_node_valid(V.ghost)) cw_node_free(V.ghost), V.ghost = (cw_node){ 0 };
  memset(V.walks, 0, sizeof V.walks);
  for (int i = 0; i < FLY_MAX; i++) V.flies[i].on = false, show(V.flies[i].node, false);
  for (int o = 0; o < 5; o++) show(V.drawn[o], false);
  V.drawn_owner = -1;
  V.players = 0;
  V.beat_seen = g->beat.serial;
  V.banner[0] = 0;
  V.nqueued = 0;
  V.head_lift = V.wake_hold = 0;
  V.accents.count = 0;
  bk_deltas_init(&V.deltas);
}

/* where burglar p stands in room r: rooms with several burglars spread them round the middle */
static t3_vec3 stand(const hw_state *s, int p, int room) {
  t3_vec3 c = ly_room(room);
  int same = 0, idx = 0;
  for (int q = 0; q < s->players; q++)
    if (s->room[q] == room && s->status[q] != ST_OUT) { if (q < p) idx++; same++; }
  if (same > 1) {
    float a = 2.4f + 6.2832f * (float)idx / (float)same;
    c.x += 0.5f * cosf(a), c.z += 0.5f * sinf(a);
  }
  return c;
}

static void ensure_pawns(const hg_game *g) {
  if (V.players == g->players || !g->match) return;
  for (int p = 0; p < g->players; p++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Burglar%d", p);
    V.pawn[p] = hb_burglar(V.root, nm, colour_hex(bk_seat_color(p)), p);
    V.pawn_at[p] = stand(&g->shown, p, g->shown.room[p]);
  }
  V.ghost = hb_burglar(V.root, "Ghost", 0xf4ecd8, 0);
  if (!bk_ghost_set(V.ghost, 0.5f)) CW_FATAL("hoardwake: the ghost burglar has no mesh");
  show(V.ghost, false);
  V.players = g->players;
}

/* ── following the table ─────────────────────────────────────────────── */

static void banner_show(const char *msg, uint32_t col, bool faded) {
  snprintf(V.banner, sizeof V.banner, "%s", msg);
  V.banner_rgba = col;
  V.banner_t = faded ? 0 : BANNER_IN; /* a line taking over a line still up keeps the box lit: only the words change */
  if (V.banner_changes > 0) {
    int gap = (int)lroundf((V.time - V.banner_last) * 1000.0f);
    if (V.banner_changes == 1 || gap < V.banner_min_gap_ms) V.banner_min_gap_ms = gap;
  }
  V.banner_last = V.time;
  V.banner_changes++;
  V.banner_paced = V.banner_changes >= 6 && V.banner_min_gap_ms >= (int)(BANNER_HOLD * 1000.0f) - 20;
}
static bool banner_up(void) { return V.banner[0] && V.banner_t < BANNER_LIFE; }
static void banner(const char *msg, uint32_t col) {
  if (!V.banner_rush) V.banner_rush = cw_test_env("HOARDWAKE_TEST_BANNER_RUSH") != NULL; /* a switch arrives after init */
  if (V.banner_rush || !banner_up()) { banner_show(msg, col, !banner_up()); return; }
  if (V.nqueued == BANNER_QUEUE) { memmove(&V.queued[0], &V.queued[1], sizeof V.queued[0] * (BANNER_QUEUE - 1)); V.nqueued--; }
  snprintf(V.queued[V.nqueued].msg, sizeof V.queued[0].msg, "%s", msg);
  V.queued[V.nqueued++].rgba = col;
}
/* the next queued line once the one up has had its time */
static void banner_tick(float dt) {
  V.banner_t += dt;
  if (V.nqueued > 0 && (!banner_up() || V.time - V.banner_last >= BANNER_HOLD)) { /* up its full hold since it changed */
    bool up = banner_up();
    banner_show(V.queued[0].msg, V.queued[0].rgba, !up);
    memmove(&V.queued[0], &V.queued[1], sizeof V.queued[0] * (BANNER_QUEUE - 1));
    V.nqueued--;
  }
}

/* The burglars' panels share the column left of the board (over the dragon's panel), which cannot widen without
 * covering the board: fewer burglars lay a panel out taller and narrower for its content (where they are and the
 * deck on a line of their own, the points beside the gold) so everything on it grows with the panel's width
 * (bk_seat_areas with the panel's reflowed shapes). Published as bk.seat_scale, bk.seat_cover (the share of the
 * screen the panels cover) and bk.seat_rects (x, y, w, h per seat, in canvas pixels). */
static float SEAT_SCALE, SEAT_COVER, SEAT_RECTS[16];
static void seat_areas(int n, bk_seat_area out[4]) {
  static bool published;
  if (!published) {
    published = true;
    cw_debug_f32("bk.seat_scale", &SEAT_SCALE);
    cw_debug_f32("bk.seat_cover", &SEAT_COVER);
    cw_debug_f32_array("bk.seat_rects", SEAT_RECTS, 16);
  }
  bk_seat_layout L = { .space = { LY_PL_X, LY_PL_Y, LY_PL_W, LY_PL_H * 4 - 6 }, .w = LY_PL_W, .h = LY_PL_H - 6, .gap = 6, .arrange = BK_SEATS_COLUMN,
                       .nshapes = 2, .shape = { { LY_PL_W / 1.3f, 128 }, { LY_PL_W / 1.15f, 128 } } };
  n = n < 1 ? 1 : n > 4 ? 4 : n;
  SEAT_SCALE = bk_seat_areas(&L, n, out);
  cw_vec2 sz = cw_r2d_canvas_size();
  float px = sz.x / LY_CANVAS_W; /* canvas pixels a layout unit */
  SEAT_COVER = 0;
  memset(SEAT_RECTS, 0, sizeof SEAT_RECTS);
  for (int i = 0; i < n; i++) {
    SEAT_COVER += out[i].r.w * out[i].r.h / (LY_CANVAS_W * LY_CANVAS_H);
    SEAT_RECTS[i * 4] = out[i].r.x * px, SEAT_RECTS[i * 4 + 1] = out[i].r.y * px, SEAT_RECTS[i * 4 + 2] = out[i].r.w * px, SEAT_RECTS[i * 4 + 3] = out[i].r.h * px;
  }
}
static int seat_count;
void view_seat_panel(int players, int p, cw_rect *r, float *k, cw_vec2 *hand) {
  bk_seat_area a[4];
  seat_areas(players, a);
  const bk_seat_area *A = &a[p >= 0 && p < 4 ? p : 0];
  *r = (cw_rect){ A->r.x, A->r.y, A->r.w, A->r.h };
  *k = A->shape ? A->scale : 1;
  *hand = A->shape ? cw_v2(A->r.x + 12 * A->scale, A->r.y + 98 * A->scale) : cw_v2(A->r.x + 12, A->r.y + 80);
}
static cw_vec2 panel_point(int p) {
  bk_seat_area a[4];
  seat_areas(seat_count, a);
  const bk_rect *r = &a[p < seat_count ? p : 0].r;
  return cw_v2(r->x + r->w - 60 * a[0].scale, r->y + 40 * a[0].scale);
}

static void launch(t3_vec3 from, t3_vec3 to, int owner, float delay, float len, float arc) {
  for (int i = 0; i < FLY_MAX; i++) {
    fly *f = &V.flies[i];
    if (f->on) continue;
    /* each fly node has a fixed colour (i % 4): find one of the owner's */
    if (i % 4 != owner) continue;
    f->from = from, f->to = to, f->t = 0, f->delay = delay, f->len = len, f->arc = arc, f->on = true;
    cw_node3d_set_position(f->node, from);
    show(f->node, false);
    return;
  }
}

static void on_beat(const hg_game *g) {
  const hg_beat *b = &g->beat;
  const hw_state *a = &b->before, *z = &b->after;
  int kind = bk_move_field(b->move, 0), x = bk_move_field(b->move, 1), y = bk_move_field(b->move, 2);
  int p = a->cur;
  char msg[180];
  /* burglars walk (or step through the runes) */
  for (int q = 0; q < g->players; q++) {
    if (a->room[q] == z->room[q]) continue;
    walk *w = &V.walks[q];
    w->from = V.pawn_at[q];
    w->to = stand(z, q, z->room[q]);
    w->t = 0, w->len = kind == M_RUNE ? 0.9f : 0.75f, w->on = true, w->rune = kind == M_RUNE;
  }
  switch (kind) {
  case M_BUY: case M_RESERVE: {
    int t = kind == M_BUY ? a->row[x] : x;
    snprintf(msg, sizeof msg, "%s bought %s", who_name(p), HW_CARD[t].name);
    banner(msg, 0xf0e0b0ff);
    sfx(V.snd_coin, 0.5f, 1.2f);
    if (HW_CARD[t].acq_noise) sfx(V.snd_bell, 0.5f, 1.0f);
    break;
  }
  case M_DEVICE:
    snprintf(msg, sizeof msg, "%s used %s", who_name(p), HW_CARD[a->row[x]].name);
    banner(msg, 0xd8c8f0ff);
    sfx(V.snd_bell, 0.4f, 1.4f);
    break;
  case M_FIGHT: case M_RAT: {
    int t = kind == M_FIGHT ? a->row[x] : C_RAT;
    snprintf(msg, sizeof msg, "%s defeated the %s", who_name(p), HW_CARD[t].name);
    banner(msg, 0xff9a80ff);
    sfx(V.snd_coin, 0.6f, 0.9f);
    cw_input_rumble(g->ctl[p], 0.35f, 0.2f, 180);
    bk_mark_add(&V.accents, z->gold[p] > a->gold[p] ? BK_COIN : BK_CLASH, V.pawn_at[p]);
    if (z->gold[p] > a->gold[p]) bk_deltas_add(&V.deltas, panel_point(p), z->gold[p] - a->gold[p], cw_hex(0xf0c040ff));
    break;
  }
  case M_GO: case M_RUNE:
    if (z->wounds[p] > a->wounds[p]) {
      snprintf(msg, sizeof msg, "%s pushed past the fangs: %d wound%s", who_name(p), z->wounds[p] - a->wounds[p], z->wounds[p] - a->wounds[p] > 1 ? "s" : "");
      banner(msg, 0xff7060ff);
      cw_input_rumble(g->ctl[p], 0.6f, 0.4f, 260);
      bk_deltas_add(&V.deltas, panel_point(p), -(z->wounds[p] - a->wounds[p]), cw_hex(0xff6050ff));
    }
    if (z->status[p] == ST_ESCAPED) {
      snprintf(msg, sizeof msg, "%s escaped through the gate with a treasure!", who_name(p));
      banner(msg, 0xffe080ff);
      sfx(V.snd_chime, 0.9f, 1.0f);
    }
    break;
  case M_TAKE:
    snprintf(msg, sizeof msg, "%s took the %d-point treasure. The dragon grows angrier.", who_name(p), HW_ROOM[x].value);
    banner(msg, 0xffe080ff);
    sfx(V.snd_chime, 0.8f, 1.0f);
    cw_input_rumble(g->ctl[p], 0.3f, 0.3f, 200);
    break;
  case M_SHOP:
    snprintf(msg, sizeof msg, "%s bought a %s for 7 gold", who_name(p), x == G_KEY ? "key" : x == G_SATCHEL ? "satchel" : "crown");
    banner(msg, 0xffd060ff);
    sfx(V.snd_coin, 0.6f, 1.0f);
    break;
  case M_TRASH:
    snprintf(msg, sizeof msg, "%s removed %s from the deck", who_name(p), HW_CARD[x].name);
    banner(msg, 0xffa070ff);
    break;
  case M_SECRET:
    snprintf(msg, sizeof msg, "%s opened a cache: %s (%s)", who_name(p), HW_SECRET[x].name, HW_SECRET[x].text);
    banner(msg, 0x9ae8ffff);
    sfx(V.snd_chime, 0.5f, 1.6f);
    break;
  case M_REVEAL:
    if (y < HW_NCARDS && HW_CARD[y].mark && a->first_turn_done) {
      snprintf(msg, sizeof msg, "%s came up with the dragon's mark!", HW_CARD[y].name);
      banner(msg, 0xff6040ff);
    }
    break;
  case M_CUBE: {
    V.drawn_owner = x < HW_MAX_P ? x : 4;
    V.drawn_t = 0;
    sfx(V.snd_clack, 0.7f, 1.0f);
    if (x < HW_MAX_P && a->status[x] == ST_IN) {
      snprintf(msg, sizeof msg, z->status[x] == ST_OUT ? "The dragon strikes %s: knocked out!" : "The dragon strikes %s: a wound", who_name(x));
      banner(msg, 0xff6050ff);
      cw_input_rumble(g->ctl[x], 0.7f, 0.5f, 320);
      bk_deltas_add(&V.deltas, panel_point(x), -1, cw_hex(0xff6050ff));
    } else if (x < HW_MAX_P) {
      snprintf(msg, sizeof msg, "%s's cube: %s is already out of reach", who_name(x), who_name(x));
      banner(msg, 0xd0c8b8ff);
    } else banner("A black cube: the dragon misses", 0xc8c0b0ff);
    break;
  }
  default: break;
  }
  /* the dragon wakes: every cube in the tray flies into its bag */
  if (a->phase != PH_WAKE && z->phase == PH_WAKE) {
    snprintf(msg, sizeof msg, z->cd_holder >= 0 && z->ev[0] == EV_WAKE && z->ev[2] > 0 ? "The countdown ticks: the dragon wakes and draws %d cubes!" : "The dragon wakes and draws %d cubes!", z->wake_left);
    banner(msg, 0xff7040ff);
    sfx(V.snd_roar, 1.0f, 1.0f);
    for (int q = 0; q < g->players; q++) cw_input_rumble(g->ctl[q], 0.5f, 0.3f, 500);
    int k = 0;
    for (int q = 0; q < a->players; q++)
      for (int i = 0; i < a->pile[q] && i < TRAY_PER; i++, k++) launch(tray_spot(q, i), bag_mouth(), q, 0.05f * (float)k, 0.55f, 1.8f);
    V.wake_hold = 2.0f;
  }
  if (z->status[p] == ST_OUT && a->status[p] == ST_IN && kind != M_CUBE) {
    snprintf(msg, sizeof msg, "%s is knocked out%s", who_name(p), z->ko_deep[p] ? " in the depths: lost" : ": the villagers drag them out");
    banner(msg, 0xff6050ff);
  }
  /* noise made: new cubes drop into the tray from above */
  for (int q = 0; q < g->players; q++)
    if (z->pile[q] > a->pile[q] && z->phase != PH_WAKE) {
      for (int i = a->pile[q]; i < z->pile[q] && i < TRAY_PER; i++) {
        t3_vec3 to = tray_spot(q, i), from = v3(to.x, to.y + 2.5f, to.z + 0.5f);
        launch(from, to, q, 0.08f * (float)(i - a->pile[q]), 0.45f, 0.2f);
      }
      sfx(V.snd_clack, 0.5f, 0.9f);
    }
  if (z->ev[0] == EV_RESHUFFLE && kind == M_DRAW) { /* nothing to show beyond the counts */ }
}

static void fly_update(float dt) {
  for (int i = 0; i < FLY_MAX; i++) {
    fly *f = &V.flies[i];
    if (!f->on) continue;
    if (f->delay > 0) { f->delay -= dt; continue; }
    f->t += dt / f->len;
    float t = clampf(f->t, 0, 1);
    t3_vec3 p = lerp3(f->from, f->to, ease(t));
    p.y += sinf(t * 3.14159f) * f->arc;
    cw_node3d_set_position(f->node, p);
    cw_node3d_set_rotation(f->node, v3(t * 4, t * 3, 0));
    show(f->node, true);
    V.moving++;
    if (f->t >= 1) f->on = false, show(f->node, false);
  }
}

static bool flying(int owner) {
  for (int i = 0; i < FLY_MAX; i++)
    if (V.flies[i].on && i % 4 == owner) return true;
  return false;
}

static void ground_check(const hg_game *g);

void view_update(const hg_game *g, float dt) {
  V.moving = 0;
  V.time += dt;
  bk_deltas_update(&V.deltas, dt);
  if (!g->match) {
    for (int i = 0; i < HG_MAX_TARGETS; i++) show(V.reach[i], false);
    show(V.hover, false), show(V.active, false);
    return;
  }
  ensure_pawns(g);
  const hw_state *s = &g->shown;
  if (g->beat.serial != V.beat_seen) {
    V.beat_seen = g->beat.serial;
    on_beat(g);
  }
  fly_update(dt);
  /* treasures on their pedestals, or carried over a burglar's head; chests until opened */
  for (int r = 0; r < HW_ROOMS; r++) {
    if (cw_node_valid(V.board.cache[r])) show(V.board.cache[r], s->cache[r] != 0);
    if (!cw_node_valid(V.board.treasure[r])) continue;
    if (s->treasure[r]) {
      { t3_vec3 rp = hb_treasure_rest(r); cw_node3d_set_position(V.board.treasure[r], v3(rp.x, rp.y + V.lift, rp.z)); }
      { float k = hb_treasure_scale(r); cw_node3d_set_scale(V.board.treasure[r], v3(k, k, k)); }
      cw_node3d_set_rotation(V.board.treasure[r], v3(0, V.time * 0.6f + (float)r, 0));
      show(V.board.treasure[r], true);
      continue;
    }
    int who = -1, slot = 0;
    for (int p = 0; p < s->players; p++)
      for (int k = 0; k < 2; k++)
        if (s->carry[p][k] == r) who = p, slot = k;
    bool vis = who >= 0 && s->status[who] == ST_IN && cw_node_valid(V.pawn[who]);
    show(V.board.treasure[r], vis);
    if (vis) {
      t3_vec3 a = V.pawn_at[who];
      cw_node3d_set_position(V.board.treasure[r], v3(a.x + (float)slot * 0.5f - 0.25f * (float)(s->carry[who][1] != HW_NO), a.y + 0.95f * LY_PAWN_S + 0.1f + 0.05f * sinf(V.time * 2), a.z));
      { float k = hb_treasure_scale(r) * 0.6f; cw_node3d_set_scale(V.board.treasure[r], v3(k, k, k)); }
      cw_node3d_set_rotation(V.board.treasure[r], v3(0, V.time * 1.2f, 0));
    }
  }
  /* burglars */
  for (int p = 0; p < g->players; p++) {
    walk *w = &V.walks[p];
    t3_vec3 to = stand(s, p, s->room[p]);
    t3_vec3 at = to;
    float lift = 0, sink = 1;
    if (w->on) {
      w->t += dt / (w->len * (g->fast ? 0.4f : 1.0f));
      float t = clampf(w->t, 0, 1);
      if (w->rune) { /* down into the stone, up at the other room */
        at = t < 0.5f ? w->from : w->to;
        sink = t < 0.5f ? 1 - t * 2 : (t - 0.5f) * 2;
      } else {
        at = lerp3(w->from, w->to, ease(t));
        lift = sinf(t * 3.14159f) * 0.5f;
      }
      V.moving++;
      if (w->t >= 1) w->on = false, sfx(V.snd_step, 0.5f, 1.0f);
    }
    V.pawn_at[p] = at;
    bool out = s->status[p] != ST_IN && !w->on;
    show(V.pawn[p], !out);
    bool active = !g->over && p == s->cur && s->status[p] == ST_IN;
    float bob = active && !w->on ? 0.03f + 0.03f * sinf(V.time * 3.0f) : 0;
    cw_node3d_set_position(V.pawn[p], v3(at.x, HB_FLOOR_Y + V.lift + lift + bob - (1 - sink) * 0.8f, at.z));
    cw_node3d_set_scale(V.pawn[p], v3(LY_PAWN_S, LY_PAWN_S * (0.2f + 0.8f * sink), LY_PAWN_S));
    if (active) {
      float sc = 1.0f + 0.06f * sinf(V.time * 2.4f);
      cw_node3d_set_position(V.active, v3(at.x, 0.14f, at.z));
      cw_node3d_set_scale(V.active, v3(sc, sc, 1));
      cw_color c = bk_seat_color(p);
      V.active_mat->color = (t3_color){ c.r * 0.5f + 0.5f, c.g * 0.5f + 0.45f, c.b * 0.5f + 0.2f };
    }
  }
  show(V.active, !g->over && s->cur >= 0 && s->cur < g->players && s->status[s->cur] == ST_IN);
  /* the tray: each burglar's noise; the dragon's spent black cubes */
  for (int p = 0; p < HW_MAX_P; p++) {
    bool busy = flying(p);
    for (int k = 0; k < TRAY_PER; k++) show(V.tray[p][k], p < s->players && k < s->pile[p] && !(busy && k >= s->pile[p] - 4));
  }
  for (int k = 0; k < HW_DRAGON_CUBES; k++) show(V.spent[k], k < HW_DRAGON_CUBES - s->bag_dragon);
  /* the cube the dragon draws: up out of the bag, a turn in the air, then gone */
  for (int o = 0; o < 5; o++) show(V.drawn[o], false);
  if (V.drawn_owner >= 0) {
    V.drawn_t += dt * (g->fast ? 2.4f : 1.0f);
    float t = V.drawn_t;
    t3_vec3 m = bag_mouth();
    float up = ease(t / 0.35f) * 1.4f;
    cw_node3d_set_position(V.drawn[V.drawn_owner], v3(m.x - 0.5f * ease((t - 0.35f) / 0.4f), m.y + up, m.z + 0.6f * ease((t - 0.35f) / 0.4f)));
    cw_node3d_set_rotation(V.drawn[V.drawn_owner], v3(t * 5, t * 3, 0));
    show(V.drawn[V.drawn_owner], t < 0.95f);
    if (t >= 0.95f) V.drawn_owner = -1;
    V.moving++;
  }
  /* the dragon lifts its head while it is awake, and settles back */
  bool awake = s->phase == PH_WAKE || V.wake_hold > 0;
  V.wake_hold = fmaxf(0, V.wake_hold - dt);
  V.head_lift += ((awake ? 1.0f : 0.0f) - V.head_lift) * fminf(1, dt * 2.5f);
  if (cw_node_valid(V.board.dragon_head)) {
    /* the head rears up about the neck's root and turns toward the warren; asleep it rises and falls with each breath */
    float breath = sinf(V.time * 1.396f); /* a breath every 4.5 s */
    cw_node3d_set_rotation(V.board.dragon_head, v3(-0.55f * V.head_lift - 0.025f * breath, 0.35f * V.head_lift, 0));
    /* the body swells a little with each breath, the wings with it */
    float sw = 1.0f + 0.018f * breath;
    cw_node3d_set_scale(V.board.dragon_body, v3(1.0f + 0.008f * breath, sw, 1.0f + 0.008f * breath));
    cw_node3d_set_scale(V.board.dragon_wings, v3(1.0f + 0.008f * breath, sw, 1.0f + 0.008f * breath));
    /* its eyes: a dim ember asleep, brightening (slowly, never a flash) while it is awake */
    float e = 0.35f + 0.65f * V.head_lift;
    V.board.eye_mat->color = (t3_color){ e, e, e };
  }
  hb_crystal_glow(V.time);
  ground_check(g);
  /* the rooms a move reaches glow; the one under the cursor rings white; the ghost stands there */
  bool live = !g->over && !hg_busy(g) && !g->dirty && g->turn >= 0;
  bool person = g->turn >= 0 && !hg_cpu(g, g->turn);
  const hg_target *cur = hg_cursor_target(g);
  int ri = 0;
  float pulse = 0.6f + 0.25f * sinf(V.time * 3.2f);
  V.reach_mat->opacity = pulse;
  for (int i = 0; i < g->ntargets && live; i++) {
    const hg_target *t = &g->target[i];
    if (t->kind != TG_ROOM || ri >= HG_MAX_TARGETS) continue;
    t3_vec3 c = ly_room(t->value);
    cw_node3d_set_position(V.reach[ri], v3(c.x, 0.14f, c.z));
    show(V.reach[ri++], true);
  }
  for (int i = ri; i < HG_MAX_TARGETS; i++) show(V.reach[i], false);
  bool hover = live && cur && cur->kind == TG_ROOM;
  show(V.hover, hover);
  show(V.ghost, hover && (person || g->fast));
  if (hover) {
    t3_vec3 c = ly_room(cur->value);
    cw_node3d_set_position(V.hover, v3(c.x, 0.15f, c.z));
    cw_node3d_set_position(V.ghost, v3(c.x, 0.12f, c.z));
    cw_node3d_set_scale(V.ghost, v3(LY_PAWN_S, LY_PAWN_S, LY_PAWN_S));
  }
  banner_tick(dt);
}

/* how far each prop's lowest point is from the ground under it, the worst of them (mm, either way) and how many are off
 * by more than 20 mm above or 40 mm into it (a prop may sink a little into rock or gold, never float) */
static void ground_check(const hg_game *g) {
  const char *lv = cw_test_env("HOARDWAKE_TEST_LIFT");
  if (lv && !V.lift_seen) {
    V.lift_seen = true, V.lift = (float)atof(lv);
    for (int i = 0; i < V.board.nprops; i++) {
      t3_vec3 p = cw_node3d_position(V.board.prop[i].node);
      cw_node3d_set_position(V.board.prop[i].node, v3(p.x, p.y + V.lift, p.z));
    }
  }
  int n = 0, off = 0;
  float worst = 0;
  #define GAP(node, model, ground) do { float d_ = hb_model_bottom(node, model) - (ground); n++; off += d_ > 0.02f || d_ < -0.04f; \
    worst = fabsf(d_) > fabsf(worst) ? d_ : worst; } while (0)
  for (int i = 0; i < V.board.nprops; i++) GAP(V.board.prop[i].node, V.board.prop[i].model, V.board.prop[i].ground);
  const hw_state *s = &g->shown;
  for (int r = 0; r < HW_ROOMS; r++)
    if (cw_node_valid(V.board.treasure[r]) && s->treasure[r]) GAP(V.board.treasure[r], V.board.treasure_model[r], hb_pedestal_top());
  for (int p = 0; p < g->players && g->match; p++) {
    bool idle = s->status[p] == ST_IN && !V.walks[p].on && !(p == s->cur && !g->over);
    if (idle && cw_node_valid(V.pawn[p])) GAP(V.pawn[p], HB_BURGLAR0 + (p & 3), HB_FLOOR_Y);
  }
  #undef GAP
  V.ground_checked = n, V.ground_off = off, V.ground_worst_mm = (int32_t)lroundf(worst * 1000);
}

int view_moving(void) { return V.moving; }

/* ── HUD: cards ──────────────────────────────────────────────────────── */

/* a card face: its kind's band with the name, the price badge, the effects as icons with big numbers, its marks */
static void card_face(int t, float x, float y, float w, float h, float a, bool hot, bool on) {
  const hw_card *c = &HW_CARD[t];
  x = roundf(x), y = roundf(y);
  cw_color band = with_a(cw_hex(kind_rgba(t)), a);
  if (hot) cw_r2d_round_rect((cw_rect){ x - 5, y - 5, w + 10, h + 10 }, 12, 6, cw_rgba(1, 0.86f, 0.45f, 0.95f * a));
  cw_r2d_round_rect((cw_rect){ x, y, w, h }, 9, 6, with_a(cw_hex(0xf4ecdcff), a));
  cw_r2d_round_rect((cw_rect){ x, y, w, 27 }, 9, 6, band);
  cw_r2d_rect((cw_rect){ x, y + 18, w, 9 }, band);
  float fs = 17;
  float tw = text_w(c->name, fs);
  float room = w - 44;
  if (tw > room) fs = fmaxf(14.5f, fs * room / tw);
  text(c->name, x + 7, y + 3, fs, with_a(cw_hex(0xffffffff), a), CW_ALIGN_LEFT);
  /* the price: skill to buy or use, swords to defeat */
  char num[16];
  bool monster = c->kind == K_MONSTER;
  if (c->kind != K_START) {
    float bx = x + w - 19, by = y + 13;
    cw_r2d_circle(cw_v2(bx, by), 17, 24, with_a(monster ? cw_hex(0x3a3a44ff) : cw_hex(0x1a3a6aff), a));
    cw_r2d_circle_lines(cw_v2(bx, by), 17, 2, 24, with_a(cw_hex(0xf4ecdcff), a));
    icon(monster ? ART_SWORD : ART_SKILL, bx - 7, by - 6, 18, a);
    snprintf(num, sizeof num, "%d", c->cost);
    text(num, bx + 6, by - 9, 19, with_a(cw_hex(0xffffffff), a), CW_ALIGN_CENTER);
  }
  fx_item fx[6];
  int n = card_fx(t, fx);
  float body_y = y + 30, body_h = h - 30 - 24;
  if (monster) { /* the monster itself, then its reward */
    icon(ART_SKULL, x + 26, body_y + body_h * 0.5f, 38, a);
  }
  float x0 = monster ? x + 50 : x + 8, avail = x + w - 8 - x0;
  int cols = n > 3 ? 3 : n;
  float cw2 = cols > 0 ? fminf(avail / (float)cols, 64) : 0;
  float rowh = n > 3 ? body_h * 0.5f : body_h;
  float isz = n > 3 ? 26 : 34;
  float gx = x0 + (avail - cw2 * (float)cols) * 0.5f;
  for (int i = 0; i < n; i++) {
    int col = i % 3, row = i / 3;
    float cx = gx + cw2 * ((float)col + 0.5f), cy = body_y + rowh * ((float)row + 0.5f);
    icon(fx[i].icon, cx - isz * 0.3f, cy, isz, a);
    snprintf(num, sizeof num, "%d", fx[i].n);
    text(num, cx + isz * 0.32f, cy - (n > 3 ? 11 : 13), n > 3 ? 20 : 24, with_a(cw_hex(0x1c1610ff), a), CW_ALIGN_LEFT);
  }
  /* the foot: points, danger, the dragon's mark, noise when bought */
  float fx0 = x + 8, fy = y + h - 22;
  if (c->pts) {
    icon(ART_STAR, fx0 + 10, fy + 9, 22, a);
    snprintf(num, sizeof num, "%d", c->pts);
    text(num, fx0 + 23, fy - 2, 18, with_a(cw_hex(0x6a4a10ff), a), CW_ALIGN_LEFT);
    fx0 += 44;
  }
  if (c->acq_noise) {
    icon(ART_NOISE, fx0 + 10, fy + 9, 22, a);
    snprintf(num, sizeof num, "+%d", c->acq_noise);
    text(num, fx0 + 22, fy - 2, 16, with_a(cw_hex(0x8a4a10ff), a), CW_ALIGN_LEFT);
    fx0 += 50;
  }
  float rx = x + w - 16;
  if (c->danger) icon(ART_DANGER, rx, fy + 9, 24, a), rx -= 28;
  if (c->mark) icon(ART_MARK, rx, fy + 9, 26, a);
  if (!on && a > 0.9f) { /* cannot be afforded now: a soft veil, still readable */
  }
}

static void mini_card_k(int t, float x, float y, float a, float k) { /* k: the size it is drawn at */
  cw_r2d_round_rect((cw_rect){ x, y, 44 * k, 26 * k }, 5 * k, 4, with_a(cw_hex(0xf4ecdcff), a));
  cw_r2d_rect((cw_rect){ x, y, 4 * k, 26 * k }, with_a(cw_hex(kind_rgba(t)), a));
  fx_item fx[6];
  int n = card_fx(t, fx);
  if (!n) return;
  icon(fx[0].icon, x + 16 * k, y + 13 * k, 20 * k, a);
  char d[8];
  snprintf(d, sizeof d, "%d", fx[0].n);
  text(d, x + 33 * k, y + 3 * k, 17 * k, with_a(cw_hex(0x1c1610ff), a), CW_ALIGN_CENTER);
  if (n > 1) cw_r2d_circle(cw_v2(x + 41 * k, y + 4 * k), 3 * k, 8, with_a(cw_hex(0x3a6ab8ff), a)); /* more on it: a dot */
}
static void mini_card(int t, float x, float y, float a) { mini_card_k(t, x, y, a, 1); }

static int target_index(const hg_game *g, int kind, int value) {
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].kind == kind && g->target[i].value == value) return i;
  return -1;
}

static void hud_row(const hg_game *g, bool choosing) {
  const hw_state *s = &g->shown;
  panel(LY_ROW_X - 8, 8, 2 * LY_ROW_W + LY_ROW_GAP + 16, LY_FOCUS_Y - 14, 1);
  text("The deep row", LY_ROW_X + 4, 12, 18, cw_hex(0xf0d8b0ff), CW_ALIGN_LEFT);
  char d[48];
  int left = 0;
  for (int t = 0; t < HW_NCARDS; t++) left += s->warren[t];
  snprintf(d, sizeof d, "%d left in the warren", left);
  text(d, LY_ROW_X + 2 * LY_ROW_W + LY_ROW_GAP - 4, 14, 15, cw_hex(0xb8a890ff), CW_ALIGN_RIGHT);
  int cur = hg_cursor(g);
  for (int i = 0; i < HW_ROW; i++) {
    int t = s->row[i];
    float x = ly_row_x(i), y = ly_row_y(i);
    if (t < 0) {
      cw_r2d_round_rect_lines((cw_rect){ x, y, LY_ROW_W, LY_ROW_H }, 9, 2, 6, cw_rgba(0.9f, 0.8f, 0.6f, 0.35f));
      text("refills at turn end", x + LY_ROW_W * 0.5f, y + LY_ROW_H * 0.5f - 10, 15, cw_hex(0xa89880ff), CW_ALIGN_CENTER);
      continue;
    }
    int idx = target_index(g, TG_ROW, i);
    bool on = idx >= 0 && g->target[idx].on;
    float a = !choosing || on ? 1.0f : 0.82f;
    card_face(t, x, y, LY_ROW_W, LY_ROW_H, a, choosing && idx >= 0 && idx == cur, on);
  }
  text("Reserve: always here", LY_ROW_X + 4, LY_RES_Y - 24, 16, cw_hex(0xd8c8a8ff), CW_ALIGN_LEFT);
  for (int c = C_SELLSWORD; c <= C_RAT; c++) {
    int r = c - C_SELLSWORD;
    float x = ly_res_x(r), y = ly_res_y(r);
    int idx = target_index(g, TG_RES, c);
    bool on = idx >= 0 && g->target[idx].on;
    bool hot = choosing && idx >= 0 && idx == cur;
    float a = !choosing || on ? 1.0f : 0.62f;
    if (hot) cw_r2d_round_rect((cw_rect){ x - 4, y - 4, LY_ROW_W + 8, LY_RES_H + 8 }, 8, 6, cw_rgba(1, 0.86f, 0.45f, 0.95f));
    cw_r2d_round_rect((cw_rect){ x, y, LY_ROW_W, LY_RES_H }, 7, 6, with_a(cw_hex(0xf4ecdcff), a));
    cw_r2d_round_rect((cw_rect){ x, y, 7, LY_RES_H }, 3, 3, with_a(cw_hex(kind_rgba(c)), a));
    fx_item fx[6];
    int n = card_fx(c, fx);
    if (c == C_RAT) icon(ART_SKULL, x + 22, y + LY_RES_H * 0.5f, 26, a);
    else if (c == C_LEDGER) icon(ART_STAR, x + 22, y + LY_RES_H * 0.5f, 26, a);
    else if (n) icon(fx[0].icon, x + 22, y + LY_RES_H * 0.5f, 26, a);
    char lab[32];
    snprintf(lab, sizeof lab, "%s", HW_CARD[c].name);
    text(lab, x + 38, y + 3, 15, with_a(cw_hex(0x1c1610ff), a), CW_ALIGN_LEFT);
    /* the short effect under the name */
    char e[24] = "";
    if (c == C_SELLSWORD) snprintf(e, sizeof e, "2 swords");
    else if (c == C_PATHFINDER) snprintf(e, sizeof e, "2 skill, 1 boot");
    else if (c == C_LEDGER) snprintf(e, sizeof e, "7 points");
    else snprintf(e, sizeof e, "1 gold");
    text(e, x + 38, y + 20, 14, with_a(cw_hex(0x5a4a3aff), a), CW_ALIGN_LEFT);
    float bx = x + LY_ROW_W - 16, by = y + LY_RES_H * 0.5f;
    cw_r2d_circle(cw_v2(bx, by), 14, 20, with_a(c == C_RAT ? cw_hex(0x3a3a44ff) : cw_hex(0x1a3a6aff), a));
    snprintf(lab, sizeof lab, "%d", HW_CARD[c].cost);
    text(lab, bx, by - 11, 18, with_a(cw_hex(0xffffffff), a), CW_ALIGN_CENTER);
  }
}

/* wrap words into lines no wider than w */
static int wrap(const char *src, float size, float w, char out[][96], int max) {
  int n = 0;
  char word[64], line[96] = "";
  const char *p = src;
  while (*p && n < max) {
    int k = 0;
    while (*p == ' ') p++;
    while (*p && *p != ' ' && k < 63) word[k++] = *p++;
    word[k] = 0;
    if (!k) break;
    char trial[160];
    snprintf(trial, sizeof trial, "%s%s%s", line, line[0] ? " " : "", word);
    if (text_w(trial, size) > w && line[0]) {
      snprintf(out[n++], 96, "%.95s", line);
      snprintf(line, sizeof line, "%s", word);
    } else snprintf(line, sizeof line, "%.95s", trial);
  }
  if (line[0] && n < max) snprintf(out[n++], 96, "%.95s", line);
  return n;
}

const char *view_room_text(int r) {
  switch (HW_ROOM[r].kind) {
  case RM_CRYSTAL: return "Crystal cave: walking stops here for the turn (a rune step still works).";
  case RM_SHOP: return "Shop: pay 7 gold for a key, a satchel or a crown.";
  case RM_TREASURE: return "Treasure room.";
  case RM_MINOR: return "A small cache: gold, healing, skill or boots, taken as you walk in.";
  case RM_MAJOR: return "A big cache: 5 gold, a 7-point chalice or great healing.";
  default: return "";
  }
}

/* a card, room or plate in full words: the focus panel and the tooltips (tips.c) say the same */
int view_focus_words(const hg_game *g, const hg_target *t, char title[64], char sub[96], char body[220]) {
  const hw_state *s = &g->shown;
  title[0] = sub[0] = body[0] = 0;
  int ic = -1;
  if (t && t->kind == TG_ROW && s->row[t->value] < 0) t = NULL;
  if (!t || g->over) {
    snprintf(title, 64, "Hoardwake");
    snprintf(body, 220, "Grab a treasure from the warren and get out through the gate before the dragon's wrath catches you.");
  } else if (t->kind == TG_ROW || t->kind == TG_RES) {
    int c = t->kind == TG_ROW ? s->row[t->value] : t->value;
    const hw_card *d = &HW_CARD[c];
    snprintf(title, 64, "%s", d->name);
    if (d->kind == K_MONSTER) snprintf(sub, 96, "%s; needs %d swords", kind_word(c), d->cost);
    else if (d->kind == K_START) snprintf(sub, 96, "starting card");
    else snprintf(sub, 96, "%s; costs %d skill", kind_word(c), d->cost);
    hw_card_words(c, body, 220);
    ic = d->kind == K_MONSTER ? ART_SKULL : d->kind == K_DEVICE ? ART_GEAR : ART_DRAW;
  } else if (t->kind == TG_ROOM) {
    int r = t->value, k = bk_move_field(t->move, 0), e = bk_move_field(t->move, 1);
    const hw_edge *d = &HW_EDGE[e];
    if (r == HW_OUTSIDE) snprintf(title, 64, "The gate");
    else snprintf(title, 64, "%s%s", HW_ROOM[r].name, HW_ROOM[r].deep ? " (depths)" : "");
    int hurt = d->fangs > s->sword ? d->fangs - s->sword : 0;
    if (k == M_RUNE) snprintf(sub, 96, "A rune step: no boots, no fangs");
    else snprintf(sub, 96, "%d boot%s%s%s", d->boots, d->boots > 1 ? "s" : "", d->fangs ? (hurt ? ", fangs: wounds you" : ", fangs: your swords pay") : "",
                  d->locked ? ", locked (your key opens it)" : "");
    if (r == HW_OUTSIDE) snprintf(body, 220, "Leave the warren with your treasure: safe, and 20 points for escaping.");
    else if (HW_ROOM[r].kind == RM_TREASURE && s->treasure[r]) snprintf(body, 220, "A treasure worth %d points lies here. %s", HW_ROOM[r].value, hurt ? "" : "");
    else snprintf(body, 220, "%s%s", view_room_text(r), hurt ? (hurt > 1 ? " Walking in costs wounds." : " Walking in costs a wound.") : "");
    ic = r == HW_OUTSIDE ? ART_GATE : HW_ROOM[r].kind == RM_CRYSTAL ? ART_CRYSTAL : HW_ROOM[r].kind == RM_SHOP ? ART_SHOP : HW_ROOM[r].kind == RM_TREASURE ? ART_GEM
         : HW_ROOM[r].kind == RM_PLAIN ? ART_FOOT : ART_CHEST;
  } else if (t->kind == TG_PLATE) {
    switch (t->value) {
    case PL_END: snprintf(title, 64, "End the turn"); snprintf(body, 220, "Your played cards go to your discards, the row fills up, then you draw your next five, face up for all to see."); break;
    case PL_TAKE: snprintf(title, 64, "Take the treasure"); snprintf(body, 220, "Worth %d points. The dragon grows angrier: it draws one more cube each time it wakes, sooner or later.", HW_ROOM[s->room[s->cur]].value); ic = ART_GEM; break;
    case PL_KEY: snprintf(title, 64, "Buy a key: 7 gold"); snprintf(body, 220, "Opens every locked tunnel for you."); ic = ART_KEY; break;
    case PL_SATCHEL: snprintf(title, 64, "Buy a satchel: 7 gold"); snprintf(body, 220, "Carry a second treasure."); ic = ART_SATCHEL; break;
    case PL_CROWN: snprintf(title, 64, "Buy a crown: 7 gold"); snprintf(body, 220, "Worth %d points at the end (the first crown 10, then 9, then 8).", 10 - (3 - s->goods[G_CROWN])); ic = ART_CROWN; break;
    case PL_DONE: snprintf(title, 64, "Remove nothing more"); snprintf(body, 220, "Keep the rest of your cards."); break;
    default: break;
    }
  } else if (t->kind == TG_TRASH) {
    snprintf(title, 64, "Remove %s", HW_CARD[t->value].name);
    char w[200];
    hw_card_words(t->value, w, sizeof w);
    snprintf(body, 220, "Gone from your deck for good. %s", w);
    ic = ART_REMOVE;
  }
  return ic;
}

/* the focus panel: the card, room or plate under the cursor, in full words (its tooltip says the same, shorter) */
static void hud_focus(const hg_game *g) {
  float x = LY_ROW_X - 8, y = LY_FOCUS_Y, w = 2 * LY_ROW_W + LY_ROW_GAP + 16, h = 712 - LY_FOCUS_Y;
  panel(x, y, w, h, 1);
  char title[64], sub[96], body[220];
  int ic = view_focus_words(g, hg_cursor_target(g), title, sub, body);
  float tx = x + 14;
  if (ic >= 0) icon(ic, x + 30, y + 26, 34, 1), tx = x + 54;
  text(title, tx, y + 10, 21, cw_hex(0xffe0a0ff), CW_ALIGN_LEFT);
  float ty = y + 40;
  if (sub[0]) text(sub, x + 14, ty, 16, cw_hex(0xb8d8f0ff), CW_ALIGN_LEFT), ty += 22;
  char lines[5][96];
  int n = wrap(body, 17, w - 28, lines, 5);
  for (int i = 0; i < n; i++) text(lines[i], x + 14, ty + (float)i * 21, 17, cw_hex(0xf0e8d8ff), CW_ALIGN_LEFT);
}

static void hud_pools(const hg_game *g) {
  const hw_state *s = &g->shown;
  static const int IC[4] = { ART_SKILL, ART_SWORD, ART_BOOT, ART_RUNE };
  int v[4] = { s->skill, s->sword, s->boot, s->rune };
  static const char *const LAB[4] = { "skill", "swords", "boots", "rune steps" };
  panel(LY_POOL_X - 10, LY_POOL_Y - 16, 300, 96, 1);
  for (int i = 0; i < 4; i++) {
    float cx = LY_POOL_X + 36 + (float)i * 72, cy = LY_POOL_Y + 20;
    float a = v[i] > 0 ? 1.0f : 0.45f;
    icon(IC[i], cx - 14, cy, 40, a);
    char d[8];
    snprintf(d, sizeof d, "%d", v[i]);
    text(d, cx + 18, cy - 17, 30, with_a(cw_hex(0xffffffff), a), CW_ALIGN_CENTER);
    text(LAB[i], cx, cy + 22, 14, with_a(cw_hex(0xd8c8b0ff), a), CW_ALIGN_CENTER);
  }
  if (s->stopped) text("crystal cave: no more walking", LY_POOL_X + 140, LY_POOL_Y + 58, 14, cw_hex(0x9ae8ffff), CW_ALIGN_CENTER);
}

static void hud_plates(const hg_game *g) {
  int cur = hg_cursor(g);
  for (int i = 0; i < g->ntargets; i++) {
    const hg_target *t = &g->target[i];
    if (t->kind != TG_PLATE) continue;
    static const char *const LAB[] = { "End turn", "Take treasure", "Key: 7 gold", "Satchel: 7 gold", "Crown: 7 gold", "Done" };
    static const int IC[] = { -1, ART_GEM, ART_KEY, ART_SATCHEL, ART_CROWN, -1 };
    cw_vec2 at = hg_unstage(g, t->at);
    float x = at.x - LY_PLATE_W * 0.5f, y = at.y - LY_PLATE_H * 0.5f;
    bool hot = i == cur && !hg_busy(g);
    cw_color fill = hot ? cw_rgba(0.98f, 0.86f, 0.5f, 0.97f) : t->on ? cw_rgba(0.14f, 0.1f, 0.08f, 0.94f) : cw_rgba(0.14f, 0.1f, 0.08f, 0.55f);
    cw_r2d_round_rect((cw_rect){ x, y, LY_PLATE_W, LY_PLATE_H }, 10, 6, fill);
    cw_r2d_round_rect_lines((cw_rect){ x, y, LY_PLATE_W, LY_PLATE_H }, 10, 2, 6, cw_rgba(0.9f, 0.72f, 0.45f, t->on ? 0.8f : 0.3f));
    float lx = at.x;
    if (IC[t->value] >= 0) icon(IC[t->value], x + 20, at.y, 26, t->on ? 1 : 0.5f), lx += 12;
    text(LAB[t->value], lx, at.y - 10, 17, hot ? cw_hex(0x1c1408ff) : t->on ? cw_hex(0xf6efdcff) : cw_hex(0x8a8070ff), CW_ALIGN_CENTER);
  }
}

static void hud_trash(const hg_game *g) {
  int cur = hg_cursor(g);
  panel(342, 452, 600, 112, 1);
  text("Remove a card from your deck for good, or choose Done", 642, 456, 17, cw_hex(0xffe0a0ff), CW_ALIGN_CENTER);
  for (int i = 0; i < g->ntargets; i++) {
    const hg_target *t = &g->target[i];
    if (t->kind != TG_TRASH) continue;
    cw_vec2 at = hg_unstage(g, t->at);
    bool hot = i == cur;
    float x = at.x - 32, y = at.y - 22 + 6;
    if (hot) cw_r2d_round_rect((cw_rect){ x - 4, y - 4, 72, 52 }, 8, 6, cw_rgba(1, 0.86f, 0.45f, 0.95f));
    cw_r2d_round_rect((cw_rect){ x, y, 64, 44 }, 6, 6, cw_hex(0xf4ecdcff));
    cw_r2d_rect((cw_rect){ x, y, 5, 44 }, cw_hex(kind_rgba(t->value)));
    fx_item fx[6];
    int n = card_fx(t->value, fx);
    if (n) {
      icon(fx[0].icon, x + 22, y + 22, 28, 1);
      char d[8];
      snprintf(d, sizeof d, "%d", fx[0].n);
      text(d, x + 46, y + 9, 21, cw_hex(0x1c1610ff), CW_ALIGN_CENTER);
    }
  }
}

/* a burglar's panel laid out taller and narrower (fewer burglars), everything at the panel's scale k: the name;
 * where they are and the deck; health and noise; gold, treasure, goods and the points; the open hand */
static void hud_player_tall(const hg_game *g, int p, const bk_seat_area *A) {
  const hw_state *s = &g->shown;
  float x = A->r.x, y = A->r.y, w = A->r.w, h = A->r.h, k = A->scale;
  bool turn = p == s->cur && !g->over && s->status[p] == ST_IN;
  panel(x, y, w, h, 1);
  if (turn) cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 12, 3, 6, with_a(bk_seat_color(p), 0.95f));
  cw_color pc = bk_seat_color(p);
  cw_r2d_circle(cw_v2(x + 22 * k, y + 20 * k), 14 * k, 24, pc);
  icon(ART_BURGLAR, x + 22 * k, y + 20 * k, 24 * k, 1);
  text(who_name(p), x + 42 * k, y + 8 * k, 19 * k, turn ? cw_hex(0xffe8a0ff) : cw_hex(0xf0ece4ff), CW_ALIGN_LEFT);
  char tg[24], d[32];
  tag_pill_k(who_tag(g, p, tg, sizeof tg), x + 48 * k + text_w(who_name(p), 19 * k), y + 9 * k, k);
  const char *where = s->status[p] == ST_ESCAPED ? "escaped" : s->status[p] == ST_OUT ? (s->ko_deep[p] ? "lost in the depths" : "rescued")
                    : s->room[p] == HW_OUTSIDE ? "at the gate" : HW_ROOM[s->room[p]].deep ? "in the depths" : "upper halls";
  text(where, x + 12 * k, y + 31 * k, 15 * k, s->status[p] == ST_OUT ? cw_hex(0xff9080ff) : s->status[p] == ST_ESCAPED ? cw_hex(0xa0f0a0ff) : cw_hex(0xc8bca8ff), CW_ALIGN_LEFT);
  snprintf(d, sizeof d, "deck %d", hw_count(s, p, Z_DECK) + hw_count(s, p, Z_DISC));
  text(d, x + w - 10 * k, y + 31 * k, 15 * k, cw_hex(0xa89880ff), CW_ALIGN_RIGHT);
  /* health: ten pips, wounds red; noise in the tray */
  float hy = y + 52 * k;
  for (int i = 0; i < HW_HEALTH; i++)
    cw_r2d_round_rect((cw_rect){ x + 12 * k + (float)i * 15 * k, hy + 3 * k, 12 * k, 14 * k }, 3 * k, 3, i < s->wounds[p] ? cw_hex(0xd8343aff) : cw_hex(0x4a4038ff));
  snprintf(d, sizeof d, "%d/%d", s->wounds[p], HW_HEALTH);
  text(d, x + 166 * k, hy, 15 * k, s->wounds[p] >= 7 ? cw_hex(0xff8070ff) : cw_hex(0xc8bca8ff), CW_ALIGN_LEFT);
  snprintf(d, sizeof d, "%d", s->pile[p]);
  float nx = x + w - 10 * k - text_w(d, 17 * k);
  text(d, nx, hy, 17 * k, cw_hex(0xffffffff), CW_ALIGN_LEFT);
  icon(ART_CUBE, nx - 13 * k, hy + 10 * k, 20 * k, 1);
  cw_r2d_circle(cw_v2(nx - 13 * k, hy + 10 * k), 5 * k, 10, pc);
  /* gold, treasure, goods; the points on the right */
  float gy = y + 74 * k, cx = x + 12 * k;
  icon(ART_GOLD, cx + 10 * k, gy + 10 * k, 22 * k, 1);
  snprintf(d, sizeof d, "%d", s->gold[p]);
  text(d, cx + 23 * k, gy, 18 * k, cw_hex(0xffe090ff), CW_ALIGN_LEFT);
  cx += 52 * k;
  for (int i = 0; i < 2; i++)
    if (s->carry[p][i] != HW_NO) {
      cw_color gc = cw_hex(hb_gem_rgb(HW_ROOM[s->carry[p][i]].value) << 8 | 0xff);
      cw_r2d_circle(cw_v2(cx + 10 * k, gy + 10 * k), 12 * k, 20, with_a(gc, 0.35f));
      icon(ART_GEM, cx + 10 * k, gy + 10 * k, 22 * k, 1);
      snprintf(d, sizeof d, "%d", HW_ROOM[s->carry[p][i]].value);
      text(d, cx + 23 * k, gy, 18 * k, cw_hex(0xffffffff), CW_ALIGN_LEFT);
      cx += 52 * k;
    }
  if (s->keys[p]) icon(ART_KEY, cx + 10 * k, gy + 10 * k, 22 * k, 1), cx += 26 * k;
  if (s->satchels[p]) icon(ART_SATCHEL, cx + 10 * k, gy + 10 * k, 22 * k, 1), cx += 26 * k;
  if (s->crown_pts[p]) icon(ART_CROWN, cx + 10 * k, gy + 10 * k, 22 * k, 1), cx += 26 * k;
  snprintf(d, sizeof d, "%d", hw_score(s, p));
  float sx = x + w - 10 * k - text_w(d, 18 * k);
  text(d, sx, gy, 18 * k, cw_hex(0xffe8a0ff), CW_ALIGN_LEFT);
  icon(ART_STAR, sx - 14 * k, gy + 10 * k, 22 * k, 1);
  /* the open hand: the next five, face up (the one playing: the cards played this turn) */
  if (s->status[p] != ST_IN) return;
  float hx = x + 12 * k, hyy = y + 98 * k;
  (void)h;
  if (turn) {
    for (int t = 0; t < HW_NCARDS; t++)
      for (int i = 0; i < s->played[t] && hx < x + w - 46 * k; i++) mini_card_k(t, hx, hyy, 0.8f, k), hx += 48 * k;
  } else
    for (int t = 0; t < HW_NCARDS; t++)
      for (int i = 0; i < s->zone[p][Z_HAND][t] && hx < x + w - 46 * k; i++) mini_card_k(t, hx, hyy, 1, k), hx += 48 * k;
}

/* the burglars: colour, name, where they are, wounds, gold, treasure, goods, points, noise, the open hand */
static void hud_players(const hg_game *g) {
  const hw_state *s = &g->shown;
  bk_seat_area A[4];
  seat_count = g->players;
  seat_areas(g->players, A);
  for (int p = 0; p < g->players; p++) {
    if (A[p].shape) { hud_player_tall(g, p, &A[p]); continue; }
    float x = A[p].r.x, y = A[p].r.y, w = A[p].r.w, h = A[p].r.h;
    bool turn = p == s->cur && !g->over && s->status[p] == ST_IN;
    panel(x, y, w, h, 1);
    if (turn) cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 12, 3, 6, with_a(bk_seat_color(p), 0.95f));
    cw_color pc = bk_seat_color(p);
    cw_r2d_circle(cw_v2(x + 22, y + 20), 14, 24, pc);
    icon(ART_BURGLAR, x + 22, y + 20, 24, 1);
    text(who_name(p), x + 42, y + 8, 19, turn ? cw_hex(0xffe8a0ff) : cw_hex(0xf0ece4ff), CW_ALIGN_LEFT);
    char tg[24];
    tag_pill(who_tag(g, p, tg, sizeof tg), x + 48 + text_w(who_name(p), 19), y + 9);
    const char *where = s->status[p] == ST_ESCAPED ? "escaped" : s->status[p] == ST_OUT ? (s->ko_deep[p] ? "lost in the depths" : "rescued")
                      : s->room[p] == HW_OUTSIDE ? "at the gate" : HW_ROOM[s->room[p]].deep ? "in the depths" : "upper halls";
    text(where, x + w - 10, y + 10, 15, s->status[p] == ST_OUT ? cw_hex(0xff9080ff) : s->status[p] == ST_ESCAPED ? cw_hex(0xa0f0a0ff) : cw_hex(0xc8bca8ff), CW_ALIGN_RIGHT);
    /* health: ten pips, wounds red */
    for (int k = 0; k < HW_HEALTH; k++) {
      float px = x + 12 + (float)k * 15, py = y + 36;
      bool hurt = k < s->wounds[p];
      cw_r2d_round_rect((cw_rect){ px, py, 12, 14 }, 3, 3, hurt ? cw_hex(0xd8343aff) : cw_hex(0x4a4038ff));
    }
    char d[32];
    snprintf(d, sizeof d, "%d/%d", s->wounds[p], HW_HEALTH);
    text(d, x + 166, y + 33, 15, s->wounds[p] >= 7 ? cw_hex(0xff8070ff) : cw_hex(0xc8bca8ff), CW_ALIGN_LEFT);
    /* noise in the tray, cubes in the bag */
    icon(ART_CUBE, x + 218, y + 43, 20, 1);
    cw_r2d_circle(cw_v2(x + 218, y + 43), 5, 10, pc);
    snprintf(d, sizeof d, "%d", s->pile[p]);
    text(d, x + 232, y + 33, 17, cw_hex(0xffffffff), CW_ALIGN_LEFT);
    icon(ART_STAR, x + 268, y + 43, 22, 1);
    snprintf(d, sizeof d, "%d", hw_score(s, p));
    text(d, x + 282, y + 33, 18, cw_hex(0xffe8a0ff), CW_ALIGN_LEFT);
    /* gold, treasure, goods */
    float cx = x + 12;
    icon(ART_GOLD, cx + 10, y + 67, 22, 1);
    snprintf(d, sizeof d, "%d", s->gold[p]);
    text(d, cx + 23, y + 57, 18, cw_hex(0xffe090ff), CW_ALIGN_LEFT);
    cx += 52;
    for (int k = 0; k < 2; k++)
      if (s->carry[p][k] != HW_NO) {
        cw_color gc = cw_hex(hb_gem_rgb(HW_ROOM[s->carry[p][k]].value) << 8 | 0xff);
        cw_r2d_circle(cw_v2(cx + 10, y + 67), 12, 20, with_a(gc, 0.35f));
        icon(ART_GEM, cx + 10, y + 67, 22, 1);
        snprintf(d, sizeof d, "%d", HW_ROOM[s->carry[p][k]].value);
        text(d, cx + 23, y + 57, 18, cw_hex(0xffffffff), CW_ALIGN_LEFT);
        cx += 52;
      }
    if (s->keys[p]) icon(ART_KEY, cx + 10, y + 67, 22, 1), cx += 26;
    if (s->satchels[p]) icon(ART_SATCHEL, cx + 10, y + 67, 22, 1), cx += 26;
    if (s->crown_pts[p]) icon(ART_CROWN, cx + 10, y + 67, 22, 1), cx += 26;
    snprintf(d, sizeof d, "deck %d", hw_count(s, p, Z_DECK) + hw_count(s, p, Z_DISC));
    text(d, x + w - 10, y + 58, 14, cw_hex(0xa89880ff), CW_ALIGN_RIGHT);
    /* the open hand: the next five, face up (the one playing: the cards played this turn) */
    float hx = x + 12, hy = y + 80;
    if (s->status[p] != ST_IN) continue;
    if (turn) {
      for (int t = 0; t < HW_NCARDS; t++)
        for (int k = 0; k < s->played[t] && hx < x + w - 46; k++) mini_card(t, hx, hy, 0.8f), hx += 48;
    } else
      for (int t = 0; t < HW_NCARDS; t++)
        for (int k = 0; k < s->zone[p][Z_HAND][t] && hx < x + w - 46; k++) mini_card(t, hx, hy, 1), hx += 48;
  }
}

static void hud_dragon(const hg_game *g) {
  const hw_state *s = &g->shown;
  float x = LY_PL_X, y = LY_DR_Y, w = LY_PL_W, h = 712 - LY_DR_Y;
  panel(x, y, w, h, 1);
  icon(ART_DRAGON, x + 26, y + 22, 34, 1);
  text("The dragon", x + 48, y + 8, 19, cw_hex(0xff9a70ff), CW_ALIGN_LEFT);
  char d[64];
  snprintf(d, sizeof d, "wakes: draws %d", hw_wake_size(s, 0));
  text(d, x + w - 10, y + 10, 16, cw_hex(0xffd0a0ff), CW_ALIGN_RIGHT);
  /* anger: seven steps */
  static const int RAGE[7] = { 2, 2, 3, 3, 4, 4, 5 };
  for (int k = 0; k < 7; k++) {
    float px = x + 14 + (float)k * 41, py = y + 44;
    bool here = k == s->rage;
    cw_r2d_round_rect((cw_rect){ px, py, 36, 26 }, 6, 4, here ? cw_hex(0xd84a2aff) : k < s->rage ? cw_hex(0x5a2a20ff) : cw_hex(0x3a3030ff));
    snprintf(d, sizeof d, "%d", RAGE[k]);
    text(d, px + 18, py + 2, 18, here ? cw_hex(0xffffffff) : cw_hex(0xb8a8a0ff), CW_ALIGN_CENTER);
  }
  text("anger", x + 14, y + 72, 14, cw_hex(0xb8a8a0ff), CW_ALIGN_LEFT);
  snprintf(d, sizeof d, "danger in the row +%d", hw_danger(s));
  if (hw_danger(s)) icon(ART_DANGER, x + w - 156, y + 81, 18, 1), text(d, x + w - 10, y + 72, 14, cw_hex(0xff9080ff), CW_ALIGN_RIGHT);
  /* the bag */
  text("In the bag:", x + 14, y + 96, 16, cw_hex(0xe0d0c0ff), CW_ALIGN_LEFT);
  float bx = x + 108;
  icon(ART_CUBE, bx + 10, y + 106, 20, 1);
  cw_r2d_circle(cw_v2(bx + 10, y + 106), 5, 10, cw_hex(0x18161aff));
  snprintf(d, sizeof d, "%d", s->bag_dragon);
  text(d, bx + 22, y + 96, 17, cw_hex(0xffffffff), CW_ALIGN_LEFT);
  bx += 50;
  for (int p = 0; p < s->players; p++) {
    icon(ART_CUBE, bx + 10, y + 106, 20, 1);
    cw_r2d_circle(cw_v2(bx + 10, y + 106), 5, 10, bk_seat_color(p));
    snprintf(d, sizeof d, "%d", s->bag[p]);
    text(d, bx + 22, y + 96, 17, cw_hex(0xffffffff), CW_ALIGN_LEFT);
    bx += 40;
  }
  /* the countdown */
  text("Countdown:", x + 14, y + 124, 16, cw_hex(0xe0d0c0ff), CW_ALIGN_LEFT);
  for (int k = 1; k <= 4; k++) {
    float px = x + 104 + (float)(k - 1) * 50, py = y + 122;
    bool done = s->cd_holder >= 0 && k <= s->cd_step;
    cw_r2d_round_rect((cw_rect){ px, py, 44, 26 }, 6, 4, done ? cw_hex(0xd84a2aff) : cw_hex(0x3a3030ff));
    snprintf(d, sizeof d, k < 4 ? "+%d" : "end", k);
    text(d, px + 22, py + 3, 16, done ? cw_hex(0xffffffff) : cw_hex(0xb8a8a0ff), CW_ALIGN_CENTER);
  }
  if (s->cd_holder >= 0) snprintf(d, sizeof d, "running: %s is out", who_name(s->cd_holder));
  else snprintf(d, sizeof d, "starts when the first burglar is out");
  text(d, x + 14, y + 152, 14, s->cd_holder >= 0 ? cw_hex(0xff9a70ff) : cw_hex(0xa89888ff), CW_ALIGN_LEFT);
  /* treasures left */
  text("Treasures left:", x + 14, y + 176, 15, cw_hex(0xe0d0c0ff), CW_ALIGN_LEFT);
  float tx = x + 128;
  for (int r = 0; r < HW_ROOMS; r++)
    if (HW_ROOM[r].kind == RM_TREASURE && s->treasure[r]) {
      snprintf(d, sizeof d, "%d", HW_ROOM[r].value);
      cw_r2d_round_rect((cw_rect){ tx, y + 174, 26, 22 }, 5, 4, with_a(cw_hex(hb_gem_rgb(HW_ROOM[r].value) << 8 | 0xff), 0.9f));
      text(d, tx + 13, y + 175, 15, cw_hex(0x101010ff), CW_ALIGN_CENTER);
      tx += 29;
    }
}

/* labels over the board: the burglar to move, the treasures' points, the costs of the ways out of the room */
static void hud_board_marks(const hg_game *g) {
  const hw_state *s = &g->shown;
  /* treasure points on the pedestals */
  for (int r = 0; r < HW_ROOMS; r++) {
    if (HW_ROOM[r].kind != RM_TREASURE || !s->treasure[r]) continue;
    t3_vec3 c = ly_room(r);
    cw_vec2 p = hg_unstage(g, hg_project(g, v3(c.x + 0.42f * LY_PROP_S, 1.5f, c.z - 0.34f * LY_PROP_S)));
    char d[8];
    snprintf(d, sizeof d, "%d", HW_ROOM[r].value);
    float w = text_w(d, 18) + 16;
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, p.y - 13, w, 24 }, 10, 6, cw_hex(0x140e0cee));
    cw_r2d_round_rect_lines((cw_rect){ p.x - w * 0.5f, p.y - 13, w, 24 }, 10, 2, 6, cw_hex(hb_gem_rgb(HW_ROOM[r].value) << 8 | 0xff));
    text(d, p.x, p.y - 12, 18, cw_hex(0xffffffff), CW_ALIGN_CENTER);
  }
  /* the burglar to move: a name tag */
  if (!g->over && s->cur >= 0 && s->cur < s->players && s->status[s->cur] == ST_IN && cw_node_valid(V.pawn[s->cur])) {
    t3_vec3 a = V.pawn_at[s->cur];
    cw_vec2 p = hg_unstage(g, hg_project(g, v3(a.x, a.y + 0.95f * LY_PAWN_S, a.z)));
    const char *nm = who_name(s->cur);
    float w = text_w(nm, 18) + 24;
    cw_rect r = { p.x - w * 0.5f, p.y - 30, w, 27 };
    cw_color pc = bk_seat_color(s->cur);
    cw_r2d_round_rect(r, 13, 6, cw_hex(0xfff6e0ff));
    cw_r2d_round_rect((cw_rect){ r.x + 2, r.y + 2, r.w - 4, r.h - 4 }, 11, 6, pc);
    cw_vec2 tri[3] = { cw_v2(p.x - 8, p.y - 4), cw_v2(p.x + 8, p.y - 4), cw_v2(p.x, p.y + 6) };
    cw_r2d_polygon(tri, 3, pc);
    text(nm, p.x, r.y + 4, 18, cw_hex(0xffffffff), CW_ALIGN_CENTER);
  }
  /* the ways out of the room: a badge on each tunnel the table offers, its cost in icons */
  bool live = !g->over && !hg_busy(g) && !g->dirty && g->turn >= 0;
  if (!live) return;
  int here = s->room[s->cur];
  const hg_target *cur = hg_cursor_target(g);
  for (int i = 0; i < g->ntargets; i++) {
    const hg_target *t = &g->target[i];
    if (t->kind != TG_ROOM) continue;
    int e = bk_move_field(t->move, 1);
    const hw_edge *d = &HW_EDGE[e];
    t3_vec3 a = ly_room(here), b = ly_room(t->value);
    cw_vec2 p = hg_unstage(g, hg_project(g, v3((a.x + b.x) * 0.5f, 0.6f, (a.z + b.z) * 0.5f)));
    bool rune = bk_move_field(t->move, 0) == M_RUNE;
    int n = rune ? 1 : d->boots + d->fangs + d->locked;
    float w = 12 + 26 * (float)n;
    bool hot = cur == t;
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, p.y - 15, w, 30 }, 10, 6, hot ? cw_hex(0xffe8a8f4) : cw_hex(0x140e0ce8));
    float ix = p.x - w * 0.5f + 19;
    if (rune) icon(ART_RUNE, ix, p.y, 24, 1);
    else {
      for (int k = 0; k < d->boots; k++, ix += 26) icon(ART_BOOT, ix, p.y, 24, 1);
      for (int k = 0; k < d->fangs; k++, ix += 26) icon(ART_FANG, ix, p.y, 24, 1);
      if (d->locked) icon(ART_KEY, ix, p.y, 24, 1);
    }
  }
  /* the room under the cursor: its name */
  if (cur && cur->kind == TG_ROOM) {
    t3_vec3 c = ly_room(cur->value);
    cw_vec2 p = hg_unstage(g, hg_project(g, v3(c.x, 0.2f, c.z - 1.0f)));
    p.y -= 26;
    const char *nm = cur->value == HW_OUTSIDE ? "The gate: out!" : HW_ROOM[cur->value].name;
    float w = text_w(nm, 17) + 20;
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, p.y - 2, w, 26 }, 10, 6, cw_hex(0xfff2d8f0));
    text(nm, p.x, p.y + 1, 17, cw_hex(0x2a1a10ff), CW_ALIGN_CENTER);
  }
}

/* what to do, and the buttons */
static void hud_line(const hg_game *g) {
  const hw_state *s = &g->shown;
  const char *pr = g->mode == UI_TRASH ? "{left|right} {up|down} pick a card    {choose} remove it    {how_to_play} how to play"
                                       : "{left|right} {up|down} the row, the board or a plate    {choose} do it    {how_to_play} how to play";
  char line[160];
  if (g->mode == UI_TRASH) snprintf(line, sizeof line, "%s: remove a card, or Done", who_name(s->cur));
  else snprintf(line, sizeof line, "%s's turn: buy, fight, walk, then end the turn", who_name(s->cur));
  float w = 604, y = LY_LINE_Y;
  cw_r2d_round_rect((cw_rect){ 642 - w * 0.5f, y - 4, w, 48 }, 10, 6, cw_rgba(0.05f, 0.04f, 0.03f, 0.82f));
  text(line, 642, y - 1, 17, cw_hex(0xfaf4e6ff), CW_ALIGN_CENTER);
  cw_prompt_text(font(), pr, hg_input_seat(g), cw_v2(642, y + 21), 15, cw_rgba(1, 1, 1, 0.92f), CW_ALIGN_CENTER);
}

static void hud_setup(const hg_game *g) {
  panel(640 - 440, 150, 880, 440, 1);
  text("Hoardwake", 640, 166, 36, cw_hex(0xffc870ff), CW_ALIGN_CENTER);
  text("You against the computer's burglars", 640, 218, 18, cw_hex(0xf0e8d8ff), CW_ALIGN_CENTER);
  text("Rivals", 640, 270, 18, cw_hex(0xd8c8a0ff), CW_ALIGN_CENTER);
  text("Their level", 640, 380, 18, cw_hex(0xd8c8a0ff), CW_ALIGN_CENTER);
  int cur = hg_cursor(g);
  for (int i = 0; i < g->ntargets; i++) {
    const hg_target *t = &g->target[i];
    char lab[48];
    bool chosen = false;
    if (t->value == PL_RIVALS) snprintf(lab, sizeof lab, "%d computer rival%s", t->extra, t->extra > 1 ? "s" : ""), chosen = t->extra == g->setup_rivals;
    else if (t->value == PL_LEVEL) snprintf(lab, sizeof lab, "%s", hg_level_name(t->extra)), chosen = t->extra == g->setup_level;
    else snprintf(lab, sizeof lab, "Begin");
    cw_vec2 at = hg_unstage(g, t->at);
    float w = 220, h = 46, x = at.x - w * 0.5f, y = at.y - h * 0.5f;
    bool hot = i == cur;
    cw_r2d_round_rect((cw_rect){ x, y, w, h }, 10, 6, hot ? cw_rgba(0.98f, 0.86f, 0.5f, 0.97f) : chosen ? cw_rgba(0.45f, 0.2f, 0.15f, 0.95f) : cw_rgba(0.14f, 0.1f, 0.08f, 0.92f));
    cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 10, 2, 6, cw_rgba(0.9f, 0.72f, 0.45f, 0.7f));
    text(lab, at.x, at.y - 12, 20, hot ? cw_hex(0x1c1408ff) : cw_hex(0xf6efdcff), CW_ALIGN_CENTER);
  }
  cw_prompt_text(font(), "{left|right} {up|down} choose    {choose} pick    {how_to_play} how to play", hg_input_seat(g), cw_v2(640, 600), 18, cw_rgba(1, 1, 1, 0.92f), CW_ALIGN_CENTER);
}

static const char *const HELP[] = {
  "Hoardwake: how to play",
  "Sneak into the dragon's warren, take a treasure and get back out through the gate. Most points wins.",
  "Your five cards are played for you at the start of your turn. Everyone's next five lie face up.",
  "Skill buys cards from the deep row and the reserve. Swords fight monsters. Boots walk tunnels.",
  "A fang on a tunnel wounds you unless a sword pays for it. A lock needs a key. Crystal caves stop you.",
  "Noise puts your cubes in the tray. When the dragon wakes, the tray goes in its bag and it draws cubes:",
  "each of yours is a wound. Ten wounds knock you out; in the depths that means no points at all.",
  "Take a treasure, then get out: escaping earns 20 more. The first one out starts a four-step countdown.",
  "Points: treasures, gold, card points, caches and crowns, plus the escape bonus.",
};

void view_help(const hg_game *g, cw_vec2 sz, bool close_prompt) {
  (void)g;
  float u = sz.y / 720.0f, pw = 1140 * u, ph = 540 * u, px = sz.x * 0.5f - pw * 0.5f, py = sz.y * 0.5f - ph * 0.5f - 20 * u;
  panel(px, py, pw, ph, 1);
  panel(px, py, pw, ph, 1);
  for (unsigned i = 0; i < sizeof HELP / sizeof HELP[0]; i++)
    text(HELP[i], px + 28 * u, py + (18 + (float)i * 40) * u, (i ? 18 : 28) * u, i ? cw_hex(0xf0ead8ff) : cw_hex(0xffc870ff), CW_ALIGN_LEFT);
  cw_prompt_text(font(), "Rest the cursor or the pointer on anything to read it;   {look} look closer", -1, cw_v2(px + 28 * u, py + (18 + 9 * 40) * u), 18 * u, cw_hex(0xf0ead8ff), CW_ALIGN_LEFT);
  static const int ICN[8] = { ART_SKILL, ART_SWORD, ART_BOOT, ART_NOISE, ART_FANG, ART_KEY, ART_CRYSTAL, ART_GEM };
  static const char *const LAB[8] = { "skill", "swords", "boots", "noise", "fangs", "key", "crystal", "treasure" };
  for (int i = 0; i < 8; i++) {
    float x = px + 70 * u + (float)i * 136 * u, y = py + ph - 92 * u;
    icon(ICN[i], x, y, 40 * u, 1);
    text(LAB[i], x + 26 * u, y - 12 * u, 18 * u, cw_hex(0xf0ead8ff), CW_ALIGN_LEFT);
  }
  if (close_prompt) cw_prompt_text(font(), "{choose} close", -1, cw_v2(sz.x * 0.5f, py + ph - 42 * u), 20 * u, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
}

/* Project into canvas pixels before the HUD switches to stage coordinates. */
void view_accents(void) { bk_marks_draw(&V.accents, V.camera); }

void view_hud(const hg_game *g, float dt) {
  (void)dt;
  cw_vec2 sz = { LY_CANVAS_W, LY_CANVAS_H };
  if (g->mode == UI_SETUP) {
    hud_setup(g);
  } else if (g->match) {
    const hw_state *s = &g->shown;
    if (!g->help) hud_board_marks(g);
    hud_players(g);
    hud_dragon(g);
    bool person = g->turn >= 0 && !hg_cpu(g, g->turn);
    bool choosing = !g->over && !hg_busy(g) && !g->dirty && g->mode == UI_ACT;
    hud_row(g, choosing);
    if (!g->over) {
      hud_focus(g);
      hud_pools(g);
      if (!hg_busy(g) && !g->dirty) {
        if (g->mode == UI_TRASH) hud_trash(g);
        hud_plates(g);
        if (person) hud_line(g);
      }
      if (!person || hg_busy(g)) {
        char who[96];
        const char *what = s->phase == PH_WAKE ? "the dragon is awake" : s->status[s->cur] == ST_IN ? "is on the prowl" : "is out";
        if (s->phase == PH_WAKE) snprintf(who, sizeof who, "%s", what);
        else snprintf(who, sizeof who, "%s %s", who_name(s->cur), what);
        float tw = text_w(who, 19) + 40, ty = LY_LINE_Y + 6;
        cw_r2d_round_rect((cw_rect){ 2 * roundf((642 - tw * 0.5f) * 0.5f), ty - 4, 2 * roundf(tw * 0.5f), 32 }, 10, 6, cw_rgba(0.05f, 0.04f, 0.03f, 0.82f));
        text(who, 642, ty, 19, s->phase == PH_WAKE ? cw_hex(0xff8a60ff) : bk_seat_color(s->cur), CW_ALIGN_CENTER);
      }
    }
    if (banner_up() && !g->over) {
      float a = clampf(V.banner_t / BANNER_IN, 0, 1) * clampf((BANNER_LIFE - V.banner_t) * 2, 0, 1);
      float fs = 20, w = text_w(V.banner, fs) + 44;
      if (w > 610) fs = fmaxf(15.0f, fs * 566 / (w - 44)), w = text_w(V.banner, fs) + 44;
      panel(642 - w * 0.5f, 10, w, 38, a);
      text(V.banner, 642, 17, fs, with_a(cw_hex(V.banner_rgba), a), CW_ALIGN_CENTER);
    }
    if (g->over) {
      float pw = 600, ph = 120 + 34 * (float)g->players, px = 642 - pw * 0.5f, py = 150;
      float a = clampf((float)g->over_ticks / 30.0f, 0, 1);
      panel(px, py, pw, ph, a);
      panel(px, py, pw, ph, a);
      char line[160];
      int w = s->winner;
      snprintf(line, sizeof line, "%s wins with %d points!", who_name(w), hw_score(s, w));
      text(line, 642, py + 16, 30, with_a(bk_seat_color(w), a), CW_ALIGN_CENTER);
      for (int p = 0; p < g->players; p++) {
        float ry = py + 62 + 34 * (float)p;
        cw_r2d_circle(cw_v2(px + 34, ry + 12), 10, 20, with_a(bk_seat_color(p), a));
        const char *st = s->status[p] == ST_ESCAPED ? "escaped" : s->ko_deep[p] ? "lost in the depths" : "rescued";
        snprintf(line, sizeof line, "%s%s: %d points, %s", who_name(p), who_kind(g, p), hw_score(s, p), st);
        text(line, px + 54, ry, 19, cw_rgba(0.95f, 0.92f, 0.85f, a), CW_ALIGN_LEFT);
      }
      cw_prompt_text(font(), "{choose} back to the title", -1, cw_v2(642, py + ph - 34), 19, cw_rgba(1, 1, 1, a), CW_ALIGN_CENTER);
    }
    bk_deltas_draw(&V.deltas, font(), 24);
  }
  if (bk_rules_begin(g->help)) view_help(g, sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}

/* a card's face drawn big into r (canvas px): the row's own painter, scaled (the tooltips' close-up) */
void view_paint_card(int t, cw_rect r) {
  cw_xform2d st = { r.w / LY_ROW_W, 0, 0, r.h / LY_ROW_H, r.x, r.y }, id = cw_xform2d_identity();
  cw_r2d_set_transform(&st);
  card_face(t, 0, 0, LY_ROW_W, LY_ROW_H, 1, false, true);
  cw_r2d_set_transform(&id);
}
