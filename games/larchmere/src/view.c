/* Larchmere: the estates in 3D and the HUD over them. See view.h. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/audio.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "three.h"

#define BOARD_TOP 0.14f
#define TILE_H 0.16f
#define FACE_TILE 0
#define FACE_BOARD 100
#define FACE_CENTRE 101
#define BOARD_PX_W 1536
#define BOARD_PX_H 1224
#define CENTRE_W 12.4f
#define CENTRE_H 24.6f
#define CENTRE_PX_W 900
#define CENTRE_PX_H 1786
#define MAX_STACK 5
#define DIE_SIZE 0.95f

/* the land kinds' colours: a tile's body and its space on the board */
static const uint32_t KIND_HEX[LM_KINDS] = { 0x9a4a3aff, 0xc7963eff, 0x3f7fb4ff, 0x6a9e44ff, 0x8b8782ff, 0x7a5aa6ff };
static const uint32_t KIND_DARK[LM_KINDS] = { 0x5a2318ff, 0x7a5418ff, 0x1b4468ff, 0x34581cff, 0x4a4744ff, 0x3e2a5eff };
/* crates by number */
static const uint32_t CRATE_HEX[6] = { 0xc9503cff, 0xd9853aff, 0xd9c04aff, 0x5f9e4aff, 0x4a82c0ff, 0x8a5ab0ff };

typedef struct tnode { cw_node root, body, face; int tile; } tnode;

typedef struct flyer {
  bool on;
  int tile;
  t3_vec3 from, to;
  int t, dur, delay;
  int dest_kind, dest_seat, dest_index; /* what it lands on: shown once it arrives */
} flyer;
enum { D_NONE, D_ESTATE, D_STORE, D_DEPOT, D_MARKET };
#define FLYERS 8

typedef struct banner { t3_vec3 at; char text[48]; cw_color colour; int age, life, seat; } banner; /* seat -1: the middle */
#define BANNERS 8

static struct {
  cw_tree *tree;
  cw_node world, camera, root;
  t3_material *body_mat[LM_KINDS], *face_mat[LM_TILES], *crate_mat[6], *pawn_mat, *coin_mat;
  t3_geometry *prism, *hexface, *crate_geo, *pawn_geo, *coin_geo;
  tnode estate[BK_MAX_SEATS][LM_SPACES], store[BK_MAX_SEATS][LM_STORE], depot[LM_DEPOTS][LM_DEPOT_SLOTS], market[LM_MARKET];
  tnode fly_node[FLYERS], ghost;
  flyer fly[FLYERS];
  int settle[BK_MAX_SEATS][LM_SPACES];
  int rise_depot[LM_DEPOTS][LM_DEPOT_SLOTS], rise_market[LM_MARKET];
  cw_node boards[BK_MAX_SEATS], rim[BK_MAX_SEATS], centre, table;
  cw_node cellar[BK_MAX_SEATS][6][MAX_STACK], quay[LM_DEPOTS][MAX_STACK];
  cw_node pawns[BK_MAX_SEATS][8], coins[BK_MAX_SEATS][8];
  cw_node dice[2];
  tnode free_die; /* the keep's free die: a keep token on the tray, any number */
  bk_die_throw throw_[3];
  float throw_t[3];
  bool throwing[3];
  int die_face[3];
  bool built;
  int players;
  ly_table lay;
  lm_state seen;
  bool have_seen;
  int ev_seen;
  float seat_glow[BK_MAX_SEATS];
  bk_counter points[BK_MAX_SEATS];
  bk_deltas deltas;
  banner ban[BANNERS];
  int ticks;
  int marked;
  cw_sound snd_knock, snd_chime, snd_coin, snd_roll, snd_turn;
  bool attract;
  lm_state attract_state;
  int warm;
} V;

/* debug fields: the share of the screen the seats' estates cover, and each estate's scale (tests/seat-shots.mjs) */
static float seat_cover, seat_scale[BK_MAX_SEATS];

/* ── helpers ────────────────────────────────────────────────────────── */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 at2(ly_point p, float y) { return (t3_vec3){ p.x, y, p.z }; }
static cw_color hexc(uint32_t h) { return cw_hex(h); }

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("larchmere: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("larchmere: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("larchmere: %s is not a texture", path);
  return t;
}

static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("larchmere: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}

static t3_material *physical(uint32_t rgb, float rough, float metal) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = rough;
  m->metalness = metal;
  return m;
}

static void set_visible(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }

static void swap_material(cw_node n, t3_material *mat) {
  t3_object *o = cw_node3d_object(n);
  if (!o || !o->child_count) return;
  t3_mesh *m = (t3_mesh *)o->children[0];
  if (m->material_count && m->materials[0] != mat) {
    t3_retain(mat);
    t3_release(m->materials[0]);
    m->materials[0] = mat;
  }
}

static t3_geometry *lathe(const float *xy, int n, int seg) {
  t3_vec2 pts[32];
  for (int i = 0; i < n && i < 32; i++) pts[i] = (t3_vec2){ xy[2 * i], xy[2 * i + 1] };
  return t3_lathe_geometry_new(pts, n, seg, 0, 6.2831853f);
}

/* a flat pointy-topped hexagon facing up, its picture's top toward -z */
static t3_geometry *hex_face_geometry(float r) {
  static float pos[7 * 3], nrm[7 * 3], uv[7 * 2];
  static uint16_t idx[18];
  pos[0] = pos[1] = pos[2] = 0;
  uv[0] = uv[1] = 0.5f;
  for (int k = 0; k < 6; k++) {
    float a = (-90.0f + 60.0f * (float)k) * 3.14159265f / 180.0f;
    float x = r * cosf(a), z = r * sinf(a);
    pos[(k + 1) * 3] = x, pos[(k + 1) * 3 + 1] = 0, pos[(k + 1) * 3 + 2] = z;
    uv[(k + 1) * 2] = 0.5f + x / (2 * r), uv[(k + 1) * 2 + 1] = 0.5f - z / (2 * r);
  }
  for (int k = 0; k < 7; k++) nrm[k * 3] = 0, nrm[k * 3 + 1] = 1, nrm[k * 3 + 2] = 0;
  for (int k = 0; k < 6; k++) idx[k * 3] = 0, idx[k * 3 + 1] = (uint16_t)(1 + (k + 1) % 6), idx[k * 3 + 2] = (uint16_t)(1 + k);
  t3_geometry *g = t3_geometry_new();
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, pos, 7, 3);
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, at);
  t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, nrm, 7, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, at);
  t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv, 7, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, at);
  t3_release(at);
  at = t3_attribute_new(T3_UINT16, idx, 18, 1);
  t3_geometry_set_index(g, at);
  t3_release(at);
  t3_geometry_compute_bounding_box(g);
  t3_geometry_compute_bounding_sphere(g);
  return g;
}

/* ── sounds (synthesised) ───────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 1 ? 12 : kind == 3 ? 6 : 4) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 2246822519u + (uint32_t)kind * 7919u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v = 0;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case 0: /* knock: a wooden tile set down */
      v = sinf(6.2832f * (190 - 70 * t) * t) * expf(-t * 28) * 0.7f + noise * expf(-t * 110) * 0.3f;
      break;
    case 1: /* chime: a region filled */
      v = (sinf(6.2832f * 659 * t) * 0.45f + sinf(6.2832f * 988 * t) * 0.3f + sinf(6.2832f * 1319 * t) * 0.12f) * expf(-t * 3.0f) * fminf(1, t * 150);
      break;
    case 2: /* coin */
      v = (sinf(6.2832f * 3300 * t) * 0.5f + sinf(6.2832f * 4650 * t) * 0.3f) * expf(-t * 40) +
          (t > 0.07f ? sinf(6.2832f * 3900 * t) * 0.4f * expf(-(t - 0.07f) * 45) : 0);
      break;
    case 3: /* dice rattling onto the tray */
      for (int k = 0; k < 4; k++) {
        float t0 = 0.08f + 0.11f * (float)k;
        if (t > t0) v += (sinf(6.2832f * (900 + 170 * k) * (t - t0)) * 0.4f + noise * 0.4f) * expf(-(t - t0) * 70) * (1 - 0.15f * k);
      }
      break;
    default: /* turn: a low tock */
      v = sinf(6.2832f * 400 * t) * expf(-t * 40) * 0.6f + sinf(6.2832f * 600 * t) * expf(-t * 60) * 0.3f;
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

static void play(cw_sound s, float vol, float pitch) { cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch }); }

/* ── pictures (the tiles' faces, the boards) ────────────────────────── */

static void fill_hex(float cx, float cy, float r, cw_color c) {
  cw_vec2 p[6];
  for (int k = 0; k < 6; k++) {
    float a = (-90.0f + 60.0f * (float)k) * 3.14159265f / 180.0f;
    p[k] = cw_v2(cx + r * cosf(a), cy + r * sinf(a));
  }
  cw_r2d_polygon(p, 6, c);
}

static void hex_lines(float cx, float cy, float r, float w, cw_color c) {
  for (int k = 0; k < 6; k++) {
    float a0 = (-90.0f + 60.0f * (float)k) * 3.14159265f / 180.0f, a1 = a0 + 1.0471976f;
    cw_r2d_line(cw_v2(cx + r * cosf(a0), cy + r * sinf(a0)), cw_v2(cx + r * cosf(a1), cy + r * sinf(a1)), w, c);
  }
}

static void big_text(const char *s, float cx, float cy, float size, cw_color c, cw_color outline) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true, .outline_width = outline.a > 0 ? size * 0.09f : 0, .outline_color = outline };
  cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), s, &st);
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(cx - m.width * 0.5f, cy - size * 0.62f), &st);
}

static void glyph_tower(float cx, float cy, float s, cw_color c) {
  cw_r2d_rect(cw_rect_make(cx - s * 0.32f, cy - s * 0.3f, s * 0.64f, s * 0.72f), c);
  for (int k = 0; k < 3; k++) cw_r2d_rect(cw_rect_make(cx - s * 0.32f + k * s * 0.24f, cy - s * 0.46f, s * 0.16f, s * 0.18f), c);
  cw_r2d_round_rect(cw_rect_make(cx - s * 0.1f, cy + s * 0.12f, s * 0.2f, s * 0.3f), s * 0.1f, 6, hexc(0x2a140cff));
  cw_r2d_rect(cw_rect_make(cx - s * 0.05f, cy - s * 0.16f, s * 0.1f, s * 0.14f), hexc(0x2a140cff));
}

static void glyph_coin(float cx, float cy, float r) {
  cw_r2d_circle(cw_v2(cx, cy), r, 28, hexc(0x7d7f86ff));
  cw_r2d_circle(cw_v2(cx, cy), r * 0.8f, 28, hexc(0xd9dde4ff));
}

static void glyph_crate(float cx, float cy, float s, cw_color c) {
  cw_r2d_rect(cw_rect_make(cx - s * 0.5f, cy - s * 0.5f, s, s), c);
  cw_r2d_rect_lines(cw_rect_make(cx - s * 0.5f, cy - s * 0.5f, s, s), s * 0.1f, hexc(0x3a2412ff));
  cw_r2d_line(cw_v2(cx - s * 0.42f, cy - s * 0.42f), cw_v2(cx + s * 0.42f, cy + s * 0.42f), s * 0.09f, hexc(0x3a2412ff));
}

static void glyph_pawn(float cx, float cy, float s, cw_color c) {
  cw_r2d_circle(cw_v2(cx, cy - s * 0.3f), s * 0.19f, 18, c);
  cw_vec2 body[4] = { { cx - s * 0.3f, cy + s * 0.42f }, { cx - s * 0.1f, cy - s * 0.12f }, { cx + s * 0.1f, cy - s * 0.12f }, { cx + s * 0.3f, cy + s * 0.42f } };
  cw_r2d_polygon(body, 4, c);
}

static void glyph_boat(float cx, float cy, float s, cw_color hull, cw_color sail) {
  cw_vec2 h[4] = { { cx - s * 0.62f, cy + s * 0.05f }, { cx + s * 0.62f, cy + s * 0.05f }, { cx + s * 0.42f, cy + s * 0.32f }, { cx - s * 0.42f, cy + s * 0.32f } };
  cw_r2d_polygon(h, 4, hull);
  cw_r2d_line(cw_v2(cx, cy + s * 0.05f), cw_v2(cx, cy - s * 0.6f), s * 0.06f, hexc(0x3a2412ff));
  cw_vec2 sl[3] = { { cx + s * 0.05f, cy - s * 0.58f }, { cx + s * 0.48f, cy - s * 0.02f }, { cx + s * 0.05f, cy - s * 0.02f } };
  cw_r2d_polygon(sl, 3, sail);
}

static void glyph_rocks(float cx, float cy, float s) {
  cw_r2d_circle(cw_v2(cx - s * 0.24f, cy + s * 0.12f), s * 0.24f, 18, hexc(0x6f6b66ff));
  cw_r2d_circle(cw_v2(cx + s * 0.22f, cy + s * 0.14f), s * 0.22f, 18, hexc(0x5d5954ff));
  cw_r2d_circle(cw_v2(cx, cy - s * 0.12f), s * 0.26f, 18, hexc(0xb3aea6ff));
}

static void glyph_hammer(float cx, float cy, float s, cw_color c) {
  cw_r2d_line(cw_v2(cx - s * 0.3f, cy + s * 0.4f), cw_v2(cx + s * 0.15f, cy - s * 0.15f), s * 0.12f, hexc(0x6a4422ff));
  cw_vec2 head[4] = { { cx - s * 0.05f, cy - s * 0.42f }, { cx + s * 0.42f, cy + s * 0.05f }, { cx + s * 0.3f, cy + s * 0.17f }, { cx - s * 0.17f, cy - s * 0.3f } };
  cw_r2d_polygon(head, 4, c);
}

static void glyph_house(float cx, float cy, float s, cw_color wall, cw_color roof) {
  cw_r2d_rect(cw_rect_make(cx - s * 0.42f, cy - s * 0.05f, s * 0.84f, s * 0.5f), wall);
  cw_vec2 tri[3] = { { cx - s * 0.56f, cy - s * 0.02f }, { cx, cy - s * 0.52f }, { cx + s * 0.56f, cy - s * 0.02f } };
  cw_r2d_polygon(tri, 3, roof);
  cw_r2d_rect(cw_rect_make(cx - s * 0.09f, cy + s * 0.18f, s * 0.18f, s * 0.27f), hexc(0x2a140cff));
}

static void glyph_bell(float cx, float cy, float s, cw_color c) {
  cw_vec2 b[4] = { { cx - s * 0.14f, cy - s * 0.38f }, { cx + s * 0.14f, cy - s * 0.38f }, { cx + s * 0.36f, cy + s * 0.26f }, { cx - s * 0.36f, cy + s * 0.26f } };
  cw_r2d_polygon(b, 4, c);
  cw_r2d_circle(cw_v2(cx, cy - s * 0.38f), s * 0.14f, 16, c);
  cw_r2d_circle(cw_v2(cx, cy + s * 0.36f), s * 0.1f, 14, c);
}

static void glyph_columns(float cx, float cy, float s, cw_color c) {
  cw_vec2 tri[3] = { { cx - s * 0.5f, cy - s * 0.22f }, { cx, cy - s * 0.5f }, { cx + s * 0.5f, cy - s * 0.22f } };
  cw_r2d_polygon(tri, 3, c);
  for (int k = 0; k < 4; k++) cw_r2d_rect(cw_rect_make(cx - s * 0.4f + k * s * 0.24f, cy - s * 0.17f, s * 0.1f, s * 0.5f), c);
  cw_r2d_rect(cw_rect_make(cx - s * 0.48f, cy + s * 0.34f, s * 0.96f, s * 0.1f), c);
}

static void glyph_horseshoe(float cx, float cy, float s, cw_color c) {
  for (int k = 0; k <= 12; k++) {
    float a0 = 3.14159f * (0.1f + 0.8f * (float)k / 12), a1 = 3.14159f * (0.1f + 0.8f * (float)(k + 1) / 12);
    if (k == 12) break;
    cw_r2d_line(cw_v2(cx + cosf(a0) * s * 0.36f, cy - sinf(a0) * s * 0.36f), cw_v2(cx + cosf(a1) * s * 0.36f, cy - sinf(a1) * s * 0.36f), s * 0.16f, c);
  }
  cw_r2d_line(cw_v2(cx - s * 0.34f, cy - s * 0.1f), cw_v2(cx - s * 0.3f, cy + s * 0.36f), s * 0.16f, c);
  cw_r2d_line(cw_v2(cx + s * 0.34f, cy - s * 0.1f), cw_v2(cx + s * 0.3f, cy + s * 0.36f), s * 0.16f, c);
}

/* an animal's head, small: sheep, goats, cattle, geese */
static void glyph_animal(int a, float cx, float cy, float s) {
  switch (a) {
  case A_SHEEP:
    for (int k = 0; k < 6; k++) cw_r2d_circle(cw_v2(cx + cosf(k * 1.047f) * s * 0.26f, cy + sinf(k * 1.047f) * s * 0.22f), s * 0.2f, 14, hexc(0xf4efe4ff));
    cw_r2d_circle(cw_v2(cx, cy + s * 0.05f), s * 0.2f, 16, hexc(0x2e2622ff));
    break;
  case A_GOATS:
    cw_r2d_line(cw_v2(cx - s * 0.12f, cy - s * 0.2f), cw_v2(cx - s * 0.32f, cy - s * 0.5f), s * 0.09f, hexc(0x5a4632ff));
    cw_r2d_line(cw_v2(cx + s * 0.12f, cy - s * 0.2f), cw_v2(cx + s * 0.32f, cy - s * 0.5f), s * 0.09f, hexc(0x5a4632ff));
    cw_r2d_round_rect(cw_rect_make(cx - s * 0.2f, cy - s * 0.25f, s * 0.4f, s * 0.6f), s * 0.18f, 10, hexc(0xd8c09aff));
    cw_r2d_line(cw_v2(cx, cy + s * 0.32f), cw_v2(cx, cy + s * 0.48f), s * 0.08f, hexc(0xa08868ff));
    break;
  case A_CATTLE:
    cw_r2d_line(cw_v2(cx - s * 0.2f, cy - s * 0.2f), cw_v2(cx - s * 0.46f, cy - s * 0.34f), s * 0.1f, hexc(0xeee4d0ff));
    cw_r2d_line(cw_v2(cx + s * 0.2f, cy - s * 0.2f), cw_v2(cx + s * 0.46f, cy - s * 0.34f), s * 0.1f, hexc(0xeee4d0ff));
    cw_r2d_round_rect(cw_rect_make(cx - s * 0.26f, cy - s * 0.28f, s * 0.52f, s * 0.6f), s * 0.2f, 10, hexc(0x8a4e2cff));
    cw_r2d_round_rect(cw_rect_make(cx - s * 0.18f, cy + s * 0.12f, s * 0.36f, s * 0.22f), s * 0.1f, 8, hexc(0xd7a88aff));
    break;
  default:
    cw_r2d_circle(cw_v2(cx - s * 0.05f, cy + s * 0.12f), s * 0.3f, 18, hexc(0xf6f4eeff));
    cw_r2d_line(cw_v2(cx + s * 0.05f, cy - s * 0.05f), cw_v2(cx + s * 0.12f, cy - s * 0.42f), s * 0.12f, hexc(0xf6f4eeff));
    cw_vec2 beak[3] = { { cx + s * 0.16f, cy - s * 0.46f }, { cx + s * 0.38f, cy - s * 0.4f }, { cx + s * 0.16f, cy - s * 0.34f } };
    cw_r2d_polygon(beak, 3, hexc(0xe58a2aff));
    break;
  }
}

static void glyph_scroll(float cx, float cy, float s) {
  cw_r2d_round_rect(cw_rect_make(cx - s * 0.42f, cy - s * 0.34f, s * 0.84f, s * 0.68f), s * 0.06f, 6, hexc(0xf1e4c4ff));
  cw_r2d_round_rect(cw_rect_make(cx - s * 0.5f, cy - s * 0.42f, s * 0.14f, s * 0.84f), s * 0.07f, 6, hexc(0xc8b088ff));
  cw_r2d_round_rect(cw_rect_make(cx + s * 0.36f, cy - s * 0.42f, s * 0.14f, s * 0.84f), s * 0.07f, 6, hexc(0xc8b088ff));
}

/* a tile's picture, centred at (cx, cy), s its size; one big icon and at most one big number */
static void draw_tile_art(int t, float cx, float cy, float s) {
  cw_color cream = hexc(0xfff4dcff), ink = hexc(0x23170eff);
  int kind = lm_tile_kind(t);
  int w = lm_tile_workshop(t);
  if (kind == K_KEEP) { glyph_tower(cx, cy, s * 0.8f, cream); return; }
  if (w >= 0) {
    switch (w) {
    case W_WHARF: glyph_crate(cx - s * 0.16f, cy + s * 0.04f, s * 0.42f, hexc(0xb88a50ff)); glyph_coin(cx + s * 0.24f, cy - s * 0.08f, s * 0.2f); break;
    case W_JOINERY: glyph_hammer(cx, cy, s * 0.8f, cream); break;
    case W_CHAPEL: glyph_house(cx, cy + s * 0.05f, s * 0.74f, cream, hexc(0x6a2f22ff)); cw_r2d_circle(cw_v2(cx, cy - s * 0.12f), s * 0.07f, 12, hexc(0xffd36aff)); break;
    case W_DROVERS: glyph_horseshoe(cx, cy, s * 0.8f, cream); break;
    case W_INN: glyph_house(cx - s * 0.12f, cy + s * 0.05f, s * 0.6f, cream, hexc(0x6a2f22ff)); glyph_pawn(cx + s * 0.28f, cy + s * 0.05f, s * 0.42f, hexc(0x2e2416ff)); big_text("+3", cx + s * 0.2f, cy - s * 0.28f, s * 0.36f, cream, ink); break;
    case W_MINT: glyph_coin(cx - s * 0.2f, cy + s * 0.08f, s * 0.22f); glyph_coin(cx + s * 0.06f, cy + s * 0.14f, s * 0.22f); big_text("+2", cx + s * 0.16f, cy - s * 0.22f, s * 0.38f, cream, ink); break;
    case W_BELLTOWER: glyph_bell(cx - s * 0.14f, cy + s * 0.04f, s * 0.6f, hexc(0xffd36aff)); big_text("4", cx + s * 0.26f, cy - s * 0.02f, s * 0.5f, cream, ink); break;
    default: glyph_columns(cx, cy, s * 0.78f, cream); break;
    }
    return;
  }
  int a = lm_tile_animal(t);
  if (a >= 0) {
    int n = lm_tile_animals(t);
    for (int k = 0; k < n; k++) {
      float ang = (float)k / (float)n * 6.2832f - 1.5708f;
      float r = n == 2 ? 0.22f : 0.26f;
      glyph_animal(a, cx + cosf(ang) * s * r, cy + sinf(ang) * s * r * 0.9f - s * 0.04f, s * 0.36f);
    }
    return;
  }
  if (kind == K_LAKE) { glyph_boat(cx, cy, s * 0.82f, hexc(0x7a4a26ff), cream); return; }
  if (kind == K_QUARRY) { glyph_rocks(cx, cy + s * 0.06f, s * 0.7f); return; }
  int sc = lm_tile_scroll(t);
  glyph_scroll(cx, cy, s * 0.9f);
  float ix = cx - s * 0.15f, iy = cy;
  static const char *const MULT[LM_SCROLLS] = { "3", "2", "2", "2", "3", "1", "2" };
  switch (sc) {
  case S_KEEPS: glyph_tower(ix, iy, s * 0.42f, hexc(0x9a4a3aff)); break;
  case S_CRAFTS: glyph_hammer(ix, iy, s * 0.42f, hexc(0x7a5418ff)); break;
  case S_FLOCKS: glyph_animal(A_SHEEP, ix, iy, s * 0.38f); break;
  case S_BARGES: glyph_boat(ix, iy, s * 0.4f, hexc(0x3f7fb4ff), hexc(0x3a2412ff)); break;
  case S_QUARRIES: glyph_rocks(ix, iy, s * 0.38f); break;
  case S_TRADE: glyph_crate(ix, iy, s * 0.3f, hexc(0xb88a50ff)); break;
  default: glyph_scroll(ix, iy, s * 0.34f); break;
  }
  big_text(MULT[sc], cx + s * 0.22f, cy + s * 0.02f, s * 0.48f, ink, cw_rgba(0, 0, 0, 0));
}

static void paint_tile(int t, float w, float h) {
  int kind = lm_tile_kind(t);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(KIND_DARK[kind]));
  fill_hex(w * 0.5f, h * 0.5f, w * 0.5f, hexc(KIND_HEX[kind]));
  fill_hex(w * 0.5f, h * 0.5f, w * 0.43f, cw_rgba(1, 1, 1, 0.08f));
  hex_lines(w * 0.5f, h * 0.5f, w * 0.46f, w * 0.018f, cw_rgba(1, 0.95f, 0.8f, 0.35f));
  draw_tile_art(t, w * 0.5f, h * 0.52f, w * 0.78f);
}

static float board_px(void) { return (float)BOARD_PX_W / LY_BOARD_W; }

/* the estate board: the spaces in their kinds' colours, a die face with each space's number, thick lines between
 * regions; the store and the cellar along the bottom */
static void paint_board(float w, float h) {
  float k = w / LY_BOARD_W;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(0xe6d8b8ff));
  cw_r2d_rect(cw_rect_make(0, 0, w, LY_PLATE_H * k), hexc(0x3a2a1cff));
  cw_r2d_rect(cw_rect_make(0, LY_BOARD_H * k - 2.25f * k, w, 2.25f * k), hexc(0xcbb994ff));
  /* soft grain */
  uint32_t r = 77;
  for (int i = 0; i < 900; i++) {
    r = r * 1664525u + 1013904223u;
    float x = (float)(r >> 8) / 16777216.0f * w;
    r = r * 1664525u + 1013904223u;
    float y = LY_PLATE_H * k + (float)(r >> 8) / 16777216.0f * (h - LY_PLATE_H * k);
    cw_r2d_circle(cw_v2(x, y), k * 0.05f, 6, cw_rgba(0.45f, 0.35f, 0.2f, 0.06f));
  }
  ly_table t;
  ly_table_make(&t, 4); /* a board at scale 1: the picture is drawn in four seats' units */
  float ox = t.board[0].x, oz = t.board[0].z;
  for (int i = 0; i < LM_SPACES; i++) {
    ly_point p = ly_space(&t, 0, i);
    float cx = (p.x - ox) * k, cy = (p.z - oz) * k;
    const lm_space *sp = &lm_map[i];
    fill_hex(cx, cy, LY_HEX * k, hexc(KIND_DARK[sp->kind]));
    fill_hex(cx, cy, LY_HEX * k * 0.9f, hexc(KIND_HEX[sp->kind]));
  }
  /* region lines: thick and dark where a region ends, thin inside it */
  for (int i = 0; i < LM_SPACES; i++) {
    ly_point p = ly_space(&t, 0, i);
    float cx = (p.x - ox) * k, cy = (p.z - oz) * k;
    const lm_space *sp = &lm_map[i];
    static const int DX[6] = { 1, 2, 1, -1, -2, -1 }, DR[6] = { -1, 0, 1, 1, 0, -1 };
    for (int e = 0; e < 6; e++) {
      int other = -1;
      for (int j = 0; j < LM_SPACES; j++)
        if (lm_map[j].row == sp->row + DR[e] && lm_map[j].x == sp->x + DX[e]) other = j;
      bool edge = other < 0 || lm_map[other].region != sp->region;
      float a0 = (-90.0f + 60.0f * (float)e) * 3.14159265f / 180.0f, a1 = a0 + 1.0471976f;
      float rr = LY_HEX * k * 0.97f;
      cw_r2d_line(cw_v2(cx + rr * cosf(a0), cy + rr * sinf(a0)), cw_v2(cx + rr * cosf(a1), cy + rr * sinf(a1)), edge ? k * 0.12f : k * 0.03f,
                  edge ? hexc(0x24170cff) : cw_rgba(0.1f, 0.06f, 0.03f, 0.4f));
    }
  }
  for (int i = 0; i < LM_SPACES; i++) {
    ly_point p = ly_space(&t, 0, i);
    float cx = (p.x - ox) * k, cy = (p.z - oz) * k;
    const lm_space *sp = &lm_map[i];
    /* the number: dark on a light die face, big */
    float d = 0.78f * k;
    cw_r2d_round_rect(cw_rect_make(cx - d * 0.5f, cy - d * 0.5f - 0.08f * k, d, d), d * 0.2f, 8, hexc(0xfaf5e8ff));
    cw_r2d_round_rect_lines(cw_rect_make(cx - d * 0.5f, cy - d * 0.5f - 0.08f * k, d, d), d * 0.2f, k * 0.03f, 8, hexc(KIND_DARK[sp->kind]));
    char n[4];
    snprintf(n, sizeof n, "%d", sp->number);
    big_text(n, cx, cy - 0.08f * k, d * 0.82f, hexc(0x1a120bff), cw_rgba(0, 0, 0, 0));
  }
  /* the store's three places and the cellar's six (a die number on each) */
  for (int s = 0; s < LM_STORE; s++) {
    ly_point p = ly_store(&t, 0, s);
    float cx = (p.x - ox) * k, cy = (p.z - oz) * k;
    fill_hex(cx, cy, LY_HEX * k * 0.98f, hexc(0x8a7454ff));
    fill_hex(cx, cy, LY_HEX * k * 0.86f, hexc(0xb59d76ff));
  }
  for (int g = 0; g < 6; g++) {
    ly_point p = ly_cellar(&t, 0, g);
    float cx = (p.x - ox) * k, cy = (p.z - oz) * k;
    cw_r2d_round_rect(cw_rect_make(cx - 0.58f * k, cy - 0.85f * k, 1.16f * k, 1.7f * k), 0.12f * k, 8, hexc(0xa8916cff));
    cw_color c = hexc(CRATE_HEX[g]);
    cw_r2d_round_rect(cw_rect_make(cx - 0.5f * k, cy + 0.12f * k, 1.0f * k, 0.66f * k), 0.12f * k, 8, c);
    char n[4];
    snprintf(n, sizeof n, "%d", g + 1);
    big_text(n, cx, cy + 0.46f * k, 0.6f * k, hexc(0xffffffff), hexc(0x1a120bff));
  }
}

/* the middle of the table: the season track, the six stalls with their numbers and quays, the market, the tray */
static void paint_centre(float w, float h) {
  float k = w / CENTRE_W;
  float ox = -CENTRE_W * 0.5f, oz = -CENTRE_H * 0.5f;
#define CX(x) (((x) - ox) * k)
#define CY(z) (((z) - oz) * k)
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(0x2f4a3aff));
  cw_r2d_rect_lines(cw_rect_make(k * 0.15f, k * 0.15f, w - k * 0.3f, h - k * 0.3f), k * 0.08f, hexc(0xc9a862ff));
  /* the season track: five seasons, each its region bonus */
  static const char *const BONUS[LM_SEASONS] = { "10", "8", "6", "4", "2" };
  for (int s = 0; s < LM_SEASONS; s++) {
    float x = CX(-4.8f + 2.4f * (float)s), y = CY(ly_track().z + 0.2f);
    cw_r2d_round_rect(cw_rect_make(x - 1.05f * k, y - 0.9f * k, 2.1f * k, 1.8f * k), 0.25f * k, 10, hexc(0xe8dcc0ff));
    big_text(BONUS[s], x, y - 0.05f * k, 0.95f * k, hexc(0x3a2a1cff), cw_rgba(0, 0, 0, 0));
  }
  for (int d = 0; d < LM_DEPOTS; d++) {
    ly_point c = ly_stall(d);
    cw_r2d_round_rect(cw_rect_make(CX(c.x - 2.75f), CY(c.z - 2.05f), 5.6f * k, 4.1f * k), 0.35f * k, 10, hexc(0x3d5e4aff));
    cw_r2d_round_rect_lines(cw_rect_make(CX(c.x - 2.75f), CY(c.z - 2.05f), 5.6f * k, 4.1f * k), 0.35f * k, 0.05f * k, 10, hexc(0x8fb08aff));
    for (int sl = 0; sl < LM_DEPOT_SLOTS; sl++) {
      ly_point p = ly_stall_slot(d, sl);
      fill_hex(CX(p.x), CY(p.z), 0.95f * k, hexc(0x2a4134ff));
    }
    /* the stall's number: a big die face */
    ly_point b = ly_stall_badge(d);
    float s = 1.2f * k;
    cw_r2d_round_rect(cw_rect_make(CX(b.x) - s * 0.5f, CY(b.z) - s * 0.5f, s, s), s * 0.2f, 10, hexc(0xfaf5e8ff));
    char n[4];
    snprintf(n, sizeof n, "%d", d + 1);
    big_text(n, CX(b.x), CY(b.z), s * 0.85f, hexc(0x1a120bff), cw_rgba(0, 0, 0, 0));
    ly_point q = ly_quay(d);
    cw_r2d_round_rect(cw_rect_make(CX(q.x) - 0.6f * k, CY(q.z) - 0.55f * k, 1.2f * k, 1.1f * k), 0.15f * k, 8, hexc(0x6b5236ff));
  }
  /* the market */
  cw_r2d_round_rect(cw_rect_make(CX(-5.6f), CY(5.1f), 11.2f * k, 3.2f * k), 0.35f * k, 10, hexc(0x4a3a2aff));
  for (int m = 0; m < LM_MARKET; m++) {
    ly_point p = ly_market(m);
    fill_hex(CX(p.x), CY(p.z), 0.95f * k, hexc(0x33281dff));
  }
  /* the dice tray */
  cw_r2d_round_rect(cw_rect_make(CX(-5.6f), CY(8.75f), 11.2f * k, 2.6f * k), 0.35f * k, 10, hexc(0x5a3a22ff));
  cw_r2d_round_rect(cw_rect_make(CX(-5.35f), CY(8.95f), 10.7f * k, 2.2f * k), 0.3f * k, 10, hexc(0x2f5a42ff)); /* green felt */
  cw_r2d_round_rect_lines(cw_rect_make(CX(-5.2f), CY(9.1f), 10.4f * k, 1.9f * k), 0.24f * k, 0.04f * k, 10, hexc(0x9cc49aff));
  for (int d = 0; d < 3; d++) { /* each die's place */
    ly_point p = ly_die(d);
    cw_r2d_round_rect(cw_rect_make(CX(p.x - 0.7f), CY(p.z - 0.7f), 1.4f * k, 1.4f * k), 0.2f * k, 8, hexc(0x244a35ff));
  }
#undef CX
#undef CY
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  if (face == FACE_BOARD) { paint_board(px.x, px.y); return; }
  if (face == FACE_CENTRE) { paint_centre(px.x, px.y); return; }
  paint_tile(face - FACE_TILE, px.x, px.y);
}

/* ── the scene ──────────────────────────────────────────────────────── */

static tnode tile_node(const char *name) {
  tnode t;
  t.root = cw_node_new("Node3D", name);
  cw_node_add_child(V.root, t.root);
  t.body = mesh_node(t.root, "Body", V.prism, V.body_mat[0], true, true);
  cw_node3d_set_position(t.body, v3(0, TILE_H * 0.5f, 0));
  t.face = mesh_node(t.root, "Face", V.hexface, V.face_mat[0], false, true);
  cw_node3d_set_position(t.face, v3(0, TILE_H + 0.003f, 0));
  t.tile = -1;
  set_visible(t.root, false);
  return t;
}

static void tile_set(tnode *t, int tile) {
  if (tile == LM_NONE || tile < 0) { set_visible(t->root, false); return; }
  if (t->tile != tile) {
    swap_material(t->body, V.body_mat[lm_tile_kind(tile)]);
    swap_material(t->face, V.face_mat[tile]);
    t->tile = tile;
  }
}

static t3_material *face_material(int face, int pw, int ph, float rough) {
  t3_material *m = physical(0xffffff, rough, 0);
  t3_material_set_map(m, cw_target_texture3d(bk_card_face(face, pw, ph)));
  return m;
}

static cw_node plane(cw_node parent, const char *name, float w, float h, t3_material *m) {
  t3_geometry *g = t3_plane_geometry_new(w, h, 1, 1);
  cw_node n = mesh_node(parent, name, g, m, false, true);
  cw_node3d_set_rotation(n, v3(-1.5707963f, 0, 0));
  t3_release(g);
  return n;
}

void view_init(cw_tree *t) {
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_f32_array("bk.seat_scale", seat_scale, BK_MAX_SEATS);
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) CW_FATAL("larchmere: main.cwscene has no World");
  V.camera = cw_node_get(V.world, "Camera");
  if (!cw_node_valid(V.camera)) CW_FATAL("larchmere: main.cwscene needs a Camera");
  V.root = cw_node_new("Node3D", "Table");
  cw_node_add_child(V.world, V.root);
  bk_cards_init(t, paint, NULL);

  /* the table: an oak top under a wool cloth */
  t3_texture *oak = texture("textures/oak.png");
  oak->wrap_s = oak->wrap_t = T3_REPEAT;
  t3_material *wood = physical(0xffffff, 0.62f, 0);
  t3_material_set_map(wood, oak);
  t3_geometry *tg = t3_box_geometry_new(120, 1.0f, 80, 1, 1, 1);
  {
    t3_attribute *uv = tg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 6, f[i + 1] *= 4;
  }
  V.table = mesh_node(V.root, "Oak", tg, wood, false, true);
  cw_node3d_set_position(V.table, v3(0, -0.55f, 0));
  t3_release(tg);
  t3_release(wood);
  t3_texture *wool = texture("textures/wool.png");
  wool->wrap_s = wool->wrap_t = T3_REPEAT;
  t3_material *cloth = physical(0xffffff, 0.95f, 0);
  t3_material_set_map(cloth, wool);
  t3_geometry *cg = t3_box_geometry_new(48, 0.04f, 28.4f, 1, 1, 1);
  {
    t3_attribute *uv = cg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 8, f[i + 1] *= 5;
  }
  cw_node cn = mesh_node(V.root, "Cloth", cg, cloth, false, true);
  cw_node3d_set_position(cn, v3(0, -0.03f, 0));
  t3_release(cg);
  t3_release(cloth);

  /* shapes and materials */
  V.prism = t3_cylinder_geometry_new(LY_TILE_R, LY_TILE_R, TILE_H, 6, 1, false);
  V.hexface = hex_face_geometry(LY_TILE_R * 0.985f);
  for (int k = 0; k < LM_KINDS; k++) V.body_mat[k] = physical(KIND_DARK[k] >> 8, 0.75f, 0);
  for (int tl = 0; tl < LM_TILES; tl++) V.face_mat[tl] = face_material(FACE_TILE + tl, 256, 256, 0.82f);
  V.crate_geo = t3_box_geometry_new(0.62f, 0.34f, 0.62f, 1, 1, 1);
  for (int g = 0; g < 6; g++) V.crate_mat[g] = physical(CRATE_HEX[g] >> 8, 0.78f, 0);
  float pawn[] = { 0, 0, 0.2f, 0, 0.21f, 0.05f, 0.14f, 0.13f, 0.1f, 0.34f, 0.08f, 0.4f, 0.13f, 0.47f, 0.13f, 0.56f, 0.08f, 0.62f, 0, 0.65f };
  V.pawn_geo = lathe(pawn, 10, 14);
  V.pawn_mat = physical(0xd8b47a, 0.8f, 0);
  V.coin_geo = t3_cylinder_geometry_new(0.28f, 0.28f, 0.07f, 24, 1, false);
  V.coin_mat = physical(0xc8ccd4, 0.32f, 1.0f);

  /* the centre board */
  t3_material *cm = face_material(FACE_CENTRE, CENTRE_PX_W, CENTRE_PX_H, 0.9f);
  t3_geometry *cb = t3_box_geometry_new(CENTRE_W + 0.3f, BOARD_TOP, CENTRE_H + 0.3f, 1, 1, 1);
  t3_material *edge = physical(0x3a2614, 0.6f, 0);
  cw_node cbn = mesh_node(V.root, "CentreBoard", cb, edge, true, true);
  cw_node3d_set_position(cbn, v3(0, BOARD_TOP * 0.5f, 0));
  t3_release(cb);
  V.centre = plane(V.root, "Centre", CENTRE_W, CENTRE_H, cm);
  cw_node3d_set_position(V.centre, v3(0, BOARD_TOP + 0.002f, 0));
  t3_release(cm);
  t3_release(edge);

  /* the stalls' and the market's tiles, the flyers, the ghost */
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int s = 0; s < LM_DEPOT_SLOTS; s++) V.depot[d][s] = tile_node("Stall");
  for (int m = 0; m < LM_MARKET; m++) V.market[m] = tile_node("Market");
  for (int f = 0; f < FLYERS; f++) V.fly_node[f] = tile_node("Flyer");
  V.ghost = tile_node("Ghost");
  if (bk_ghost_set(V.ghost.root, 0.5f) <= 0) CW_FATAL("larchmere: the ghost tile has no meshes");
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int s = 0; s < MAX_STACK; s++) {
      V.quay[d][s] = mesh_node(V.root, "Crate", V.crate_geo, V.crate_mat[d], true, true);
      set_visible(V.quay[d][s], false);
    }
  for (int i = 0; i < 2; i++) V.dice[i] = bk_die_node(V.root, "Die", DIE_SIZE, cw_hex(0xf3ecdcff), cw_hex(0x23190fff)), set_visible(V.dice[i], false);
  V.free_die = tile_node("FreeDie");
  bk_deltas_init(&V.deltas);
  V.snd_knock = synth(0);
  V.snd_chime = synth(1);
  V.snd_coin = synth(2);
  V.snd_roll = synth(3);
  V.snd_turn = synth(4);
}

static void clear_match_nodes(void) {
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    if (!V.built) break;
    if (cw_node_valid(V.boards[s])) cw_node_free(V.boards[s]);
    if (cw_node_valid(V.rim[s])) cw_node_free(V.rim[s]);
    V.boards[s] = V.rim[s] = (cw_node){ 0 };
    for (int i = 0; i < LM_SPACES; i++) if (cw_node_valid(V.estate[s][i].root)) cw_node_free(V.estate[s][i].root);
    for (int i = 0; i < LM_STORE; i++) if (cw_node_valid(V.store[s][i].root)) cw_node_free(V.store[s][i].root);
    for (int g = 0; g < 6; g++)
      for (int k = 0; k < MAX_STACK; k++) if (cw_node_valid(V.cellar[s][g][k])) cw_node_free(V.cellar[s][g][k]);
    for (int k = 0; k < 8; k++) {
      if (cw_node_valid(V.pawns[s][k])) cw_node_free(V.pawns[s][k]);
      if (cw_node_valid(V.coins[s][k])) cw_node_free(V.coins[s][k]);
    }
  }
  memset(V.estate, 0, sizeof V.estate);
  memset(V.store, 0, sizeof V.store);
  memset(V.cellar, 0, sizeof V.cellar);
  memset(V.pawns, 0, sizeof V.pawns);
  memset(V.coins, 0, sizeof V.coins);
  V.built = false;
}

/* the camera frames the whole table, strips left at the top and bottom for the HUD */
static void frame_camera(const ly_table *l) {
  float w = l->max_x - l->min_x, h = l->max_z - l->min_z + 3.2f;
  float fov = 30.0f * T3_DEG2RAD, tanv = tanf(fov * 0.5f), aspect = 16.0f / 9.0f;
  float dist = fmaxf(w * 0.5f / (tanv * aspect), h * 0.5f / tanv) * 1.0f + 1.0f;
  float tilt = 0.17f, cz = (l->min_z + l->max_z) * 0.5f + 0.75f;
  cw_node3d_set_position(V.camera, v3(0, dist * cosf(tilt), cz + dist * sinf(tilt)));
  cw_node3d_look_at(V.camera, v3(0, 0, cz), v3(0, 1, 0));
}

static void build_table(int players) {
  clear_match_nodes();
  V.players = players;
  ly_table_make(&V.lay, players);
  frame_camera(&V.lay);
  t3_material *bm = face_material(FACE_BOARD, BOARD_PX_W, BOARD_PX_H, 0.88f);
  t3_geometry *bg = t3_box_geometry_new(LY_BOARD_W, BOARD_TOP, LY_BOARD_H, 1, 1, 1);
  t3_material *rim = physical(0x2a1a0e, 0.6f, 0);
  for (int i = 0; i < players; i++) {
    ly_point o = V.lay.board[i];
    float bs = V.lay.scale[i];
    V.boards[i] = mesh_node(V.root, "Board", bg, rim, true, true);
    cw_node3d_set_position(V.boards[i], v3(o.x + LY_BOARD_W * bs * 0.5f, BOARD_TOP * 0.5f, o.z + LY_BOARD_H * bs * 0.5f));
    cw_node3d_set_scale(V.boards[i], v3(bs, 1, bs));
    cw_node top = plane(V.boards[i], "Estate", LY_BOARD_W, LY_BOARD_H, bm);
    cw_node3d_set_position(top, v3(0, BOARD_TOP * 0.5f + 0.002f, 0));
    t3_geometry *fg = t3_box_geometry_new(LY_BOARD_W + 0.4f, 0.05f, LY_BOARD_H + 0.4f, 1, 1, 1);
    t3_material *own = t3_material_clone(rim);
    cw_color sc = bk_seat_color(i);
    own->color = (t3_color){ sc.r * 0.5f, sc.g * 0.5f, sc.b * 0.5f };
    own->emissive = (t3_color){ sc.r, sc.g, sc.b };
    own->emissive_intensity = 0;
    V.rim[i] = mesh_node(V.root, "Rim", fg, own, false, false);
    cw_node3d_set_position(V.rim[i], v3(o.x + LY_BOARD_W * bs * 0.5f, 0.02f, o.z + LY_BOARD_H * bs * 0.5f));
    cw_node3d_set_scale(V.rim[i], v3((LY_BOARD_W * bs + 0.4f) / (LY_BOARD_W + 0.4f), 1, (LY_BOARD_H * bs + 0.4f) / (LY_BOARD_H + 0.4f)));
    t3_release(own);
    t3_release(fg);
    for (int sp = 0; sp < LM_SPACES; sp++) V.estate[i][sp] = tile_node("Tile");
    for (int k = 0; k < LM_STORE; k++) V.store[i][k] = tile_node("Stored");
    for (int g = 0; g < 6; g++)
      for (int k = 0; k < MAX_STACK; k++) {
        V.cellar[i][g][k] = mesh_node(V.root, "Crate", V.crate_geo, V.crate_mat[g], true, true);
        set_visible(V.cellar[i][g][k], false);
      }
  }
  t3_release(bg);
  t3_release(bm);
  t3_release(rim);
  V.built = true;
}

static void reset_follow(const lm_state *s) {
  V.seen = *s;
  V.have_seen = true;
  memset(V.fly, 0, sizeof V.fly);
  memset(V.settle, 0, sizeof V.settle);
  memset(V.ban, 0, sizeof V.ban);
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int k = 0; k < LM_DEPOT_SLOTS; k++) V.rise_depot[d][k] = 6 + 2 * (d * LM_DEPOT_SLOTS + k);
  for (int k = 0; k < LM_MARKET; k++) V.rise_market[k] = 50 + 3 * k;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    bk_counter_init(&V.points[i], i < s->players ? s->p[i].points : 0);
    V.seat_glow[i] = 0;
  }
  for (int i = 0; i < 3; i++) V.throwing[i] = false, V.die_face[i] = s->dice[i] ? (s->dice[i] > 6 ? 6 : s->dice[i]) : 0;
  bk_deltas_init(&V.deltas);
}

void view_start(const mg_game *g) {
  V.attract = false;
  build_table(g->players);
  reset_follow(&g->shown);
  V.seen.phase = ST_ROLL; /* the first dice are thrown too */
  V.ev_seen = g->ev_next;
  V.warm = 40;
}

/* ── following the table ────────────────────────────────────────────── */

static t3_vec3 space_pos(int seat, int space) { return at2(ly_space(&V.lay, seat, space), BOARD_TOP); }
static t3_vec3 store_pos(int seat, int k) { return at2(ly_store(&V.lay, seat, k), BOARD_TOP); }
static t3_vec3 depot_pos(int d, int k) { return at2(ly_stall_slot(d, k), BOARD_TOP); }
static t3_vec3 market_pos(int k) { return at2(ly_market(k), BOARD_TOP); }

static void launch(int tile, t3_vec3 from, t3_vec3 to, int dest_kind, int seat, int index, int delay) {
  for (int f = 0; f < FLYERS; f++)
    if (!V.fly[f].on) {
      V.fly[f] = (flyer){ true, tile, from, to, 0, 26, delay, dest_kind, seat, index };
      tile_set(&V.fly_node[f], tile);
      return;
    }
}

static bool landing_at(int kind, int seat, int index) {
  for (int f = 0; f < FLYERS; f++)
    if (V.fly[f].on && V.fly[f].dest_kind == kind && V.fly[f].dest_seat == seat && V.fly[f].dest_index == index) return true;
  return false;
}

static cw_rect view_rect(void) { cw_vec2 sz = cw_r2d_canvas_size(); return (cw_rect){ 0, 0, sz.x, sz.y }; }
static cw_vec2 project(t3_vec3 p) { return cw_camera3d_world_to_screen(V.camera, view_rect(), p, NULL); }

static void add_banner(t3_vec3 at, const char *text, cw_color c, int seat) {
  for (int i = 0; i < BANNERS; i++)
    if (V.ban[i].life == 0) {
      V.ban[i] = (banner){ at, "", c, 0, 150, seat };
      snprintf(V.ban[i].text, sizeof V.ban[i].text, "%s", text);
      return;
    }
}

static int first_free_store(const lm_player *pl) {
  for (int k = 0; k < LM_STORE; k++)
    if (pl->store[k] == LM_NONE) return k;
  return -1;
}

/* a move landed: animate what it moved */
static void show_move(const mg_event *e, const lm_state *after) {
  const lm_state *b = &e->before;
  int seat = e->seat, a0 = lm_move_b(e->move), c0 = lm_move_c(e->move);
  const lm_player *pb = &b->p[seat];
  switch (lm_move_type(e->move)) {
  case M_TAKE: {
    int k = first_free_store(pb);
    if (k < 0) k = LM_STORE - 1; /* the oldest went back to the bag */
    launch(b->depot[a0][c0], depot_pos(a0, c0), store_pos(seat, k), D_STORE, seat, k, 0);
    play(V.snd_knock, 0.5f, 1.1f);
    break;
  }
  case M_BUY: {
    int k = first_free_store(pb);
    if (k < 0) k = LM_STORE - 1;
    launch(b->market[a0], market_pos(a0), store_pos(seat, k), D_STORE, seat, k, 0);
    play(V.snd_coin, 0.5f, 1.0f);
    break;
  }
  case M_BUILD: {
    launch(pb->store[a0], store_pos(seat, a0), space_pos(seat, c0), D_ESTATE, seat, c0, 0);
    int region = lm_map[c0].region;
    if (lm_region_full(&after->p[seat], region)) { /* the banner carries the move's whole gain (no separate +N) */
      char line[48];
      snprintf(line, sizeof line, "%s filled  +%d", lm_kind_name[lm_region_kind[region]], (int)after->p[seat].points - (int)pb->points);
      add_banner(v3(space_pos(seat, c0).x, 1.0f, space_pos(seat, c0).z), line, hexc(0xffe08aff), seat);
    }
    break;
  }
  case M_SELL: play(V.snd_coin, 0.6f, 0.9f); break;
  case M_QUAY: play(V.snd_knock, 0.5f, 0.8f); break;
  case M_HIRE: play(V.snd_turn, 0.5f, 1.3f); break;
  default: break;
  }
  if (after->season != b->season && after->season < LM_SEASONS) {
    for (int d = 0; d < LM_DEPOTS; d++)
      for (int k = 0; k < LM_DEPOT_SLOTS; k++) V.rise_depot[d][k] = 30 + 2 * (d * LM_DEPOT_SLOTS + k);
    for (int k = 0; k < LM_MARKET; k++) V.rise_market[k] = 80 + 3 * k;
    char line[48];
    snprintf(line, sizeof line, "Season %d begins", after->season + 1);
    add_banner(v3(0, 1.0f, -2.0f), line, hexc(0xfff4dcff), -1);
  }
  /* points: a rising +N where they were won */
  for (int i = 0; i < after->players; i++) {
    int gain = (int)after->p[i].points - (int)b->p[i].points;
    if (!gain) continue;
    bk_counter_set(&V.points[i], after->p[i].points);
    play(V.snd_chime, 0.45f, 1.0f + 0.02f * (float)(gain > 20 ? 20 : gain));
    if (lm_move_type(e->move) == M_BUILD && i == seat && lm_region_full(&after->p[seat], lm_map[c0].region)) continue;
    t3_vec3 at = lm_move_type(e->move) == M_BUILD && i == seat ? space_pos(seat, c0) : at2(ly_plate(&V.lay, i), BOARD_TOP);
    if (lm_move_type(e->move) == M_SELL && i == seat) at = at2(ly_cellar(&V.lay, seat, a0), BOARD_TOP);
    bk_deltas_add(&V.deltas, project(at), gain, hexc(0xffe08aff));
  }
}

static void throw_dice(const lm_state *s, int seat) {
  (void)seat;
  for (int i = 0; i < 2; i++) {
    if (!s->dice[i]) continue;
    t3_vec3 to = at2(ly_die(i), BOARD_TOP + DIE_SIZE * 0.5f);
    /* dropped into the tray from just above it (they never cross the market) */
    V.throw_[i] = bk_die_throw_make(v3(to.x + (i ? 0.9f : -0.9f), 2.2f, to.z + 0.35f), to, s->dice[i], lm_hash(s) + (uint64_t)i * 31);
    V.throw_[i].height = 0.6f;
    V.throw_[i].seconds = 0.9f;
    V.throw_t[i] = 0;
    V.throwing[i] = true;
    V.die_face[i] = s->dice[i];
  }
  play(V.snd_roll, 0.7f, 1.0f);
}

void view_tick(const mg_game *g) {
  V.ticks++;
  const lm_state *s = &g->shown;
  for (int i = g->ev_next > MG_EVENTS ? g->ev_next - MG_EVENTS : 0; i < g->ev_next; i++) {
    if (i < V.ev_seen) continue;
    const mg_event *e = &g->ev[i % MG_EVENTS];
    if (e->kind == EV_MOVE) show_move(e, s);
    if (e->kind == EV_TURN || e->kind == EV_START) play(V.snd_turn, 0.35f, 1.0f);
  }
  V.ev_seen = g->ev_next;
  /* new dice on the tray: thrown from the seat's side */
  bool new_roll = s->phase == ST_ACT && (V.seen.seat != s->seat || V.seen.phase == ST_ROLL || V.seen.turns != s->turns || V.seen.round != s->round || V.seen.season != s->season) &&
                  s->dice[0] && s->dice[1];
  if (new_roll || (s->phase == ST_ACT && V.ticks < 3 && s->dice[0])) throw_dice(s, s->seat);
  if (s->dice[2] && !V.seen.dice[2]) { /* the free die drops onto the tray */
    V.throw_t[2] = 0;
    V.throwing[2] = true;
    V.throw_[2].seconds = 0.5f;
  }
  V.seen = *s;
  for (int f = 0; f < FLYERS; f++) {
    flyer *fl = &V.fly[f];
    if (!fl->on) continue;
    if (fl->delay > 0) { fl->delay--; continue; }
    if (++fl->t >= fl->dur) {
      fl->on = false;
      set_visible(V.fly_node[f].root, false);
      if (fl->dest_kind == D_ESTATE) V.settle[fl->dest_seat][fl->dest_index] = 14;
      play(V.snd_knock, 0.7f, 0.95f);
    }
  }
  for (int i = 0; i < BK_MAX_SEATS; i++)
    for (int k = 0; k < LM_SPACES; k++)
      if (V.settle[i][k] > 0) V.settle[i][k]--;
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int k = 0; k < LM_DEPOT_SLOTS; k++)
      if (V.rise_depot[d][k] > 0) V.rise_depot[d][k]--;
  for (int k = 0; k < LM_MARKET; k++)
    if (V.rise_market[k] > 0) V.rise_market[k]--;
  for (int i = 0; i < BANNERS; i++)
    if (V.ban[i].life && ++V.ban[i].age >= V.ban[i].life) V.ban[i].life = 0;
  for (int i = 0; i < V.players; i++) {
    float want = (!g->over && i == g->turn) ? 1.0f : 0.0f;
    V.seat_glow[i] += (want - V.seat_glow[i]) * 0.06f;
    bk_counter_update(&V.points[i], 1.0f / 60.0f);
  }
  bk_deltas_update(&V.deltas, 1.0f / 60.0f);
  for (int i = 0; i < 3; i++)
    if (V.throwing[i]) {
      V.throw_t[i] += 1.0f / 60.0f;
      if (V.throw_t[i] > V.throw_[i].seconds + 0.3f) V.throwing[i] = false;
    }
}

/* ── the frame ─────────────────────────────────────────────────────── */

static void place_tile(tnode *t, int tile, t3_vec3 p, int settle, float yaw, float size) {
  if (tile == LM_NONE) { set_visible(t->root, false); return; }
  tile_set(t, tile);
  set_visible(t->root, true);
  cw_node3d_set_position(t->root, p);
  float sq = 0;
  if (settle > 0) {
    float k = (14 - (float)settle) / 14.0f;
    sq = sinf(k * 6.2832f) * 0.08f * (1 - k);
  }
  cw_node3d_set_scale(t->root, v3(size * (1 + sq * 0.4f), size * (1 - sq * 2.0f), size * (1 + sq * 0.4f)));
  cw_node3d_set_rotation(t->root, v3(0, yaw, 0));
}

static void place_stack(cw_node *nodes, int count, ly_point at, float y0, float size) {
  for (int k = 0; k < MAX_STACK; k++) {
    bool on = k < count;
    set_visible(nodes[k], on);
    if (on) {
      cw_node3d_set_position(nodes[k], v3(at.x + ((k % 2) ? 0.06f : -0.04f) * size, y0 + (0.17f + 0.35f * (float)k) * size, at.z + ((k % 3) - 1) * 0.04f * size));
      cw_node3d_set_scale(nodes[k], v3(size, size, size));
      cw_node3d_set_rotation(nodes[k], v3(0, 0.25f * (float)((k * 7) % 5 - 2), 0));
    }
  }
}

static void draw_table(const lm_state *s, const mg_game *g, float alpha) {
  for (int i = 0; i < s->players; i++) {
    const lm_player *pl = &s->p[i];
    for (int sp = 0; sp < LM_SPACES; sp++) {
      bool hide = landing_at(D_ESTATE, i, sp);
      place_tile(&V.estate[i][sp], hide ? LM_NONE : pl->estate[sp], space_pos(i, sp), V.settle[i][sp], 0, V.lay.scale[i]);
    }
    for (int k = 0; k < LM_STORE; k++) place_tile(&V.store[i][k], landing_at(D_STORE, i, k) ? LM_NONE : pl->store[k], store_pos(i, k), 0, 0, V.lay.scale[i]);
    for (int gd = 0; gd < 6; gd++) {
      ly_point c = ly_cellar(&V.lay, i, gd);
      place_stack(V.cellar[i][gd], pl->goods[gd] > MAX_STACK ? MAX_STACK : pl->goods[gd], (ly_point){ c.x, c.z - 0.42f * V.lay.scale[i] }, BOARD_TOP, V.lay.scale[i]);
    }
    t3_object *o = cw_node3d_object(V.rim[i]);
    if (o && o->child_count) {
      t3_mesh *m = (t3_mesh *)o->children[0];
      float want = 1.4f * V.seat_glow[i];
      if (m->material_count && fabsf(m->materials[0]->emissive_intensity - want) > 0.002f) { m->materials[0]->emissive_intensity = want; m->materials[0]->version++; }
    }
  }
  for (int d = 0; d < LM_DEPOTS; d++) {
    for (int k = 0; k < LM_DEPOT_SLOTS; k++) {
      int r = V.rise_depot[d][k];
      t3_vec3 p = depot_pos(d, k);
      if (r > 0) p.y += r > 24 ? 100.0f : 2.6f * ease((float)r / 24.0f);
      place_tile(&V.depot[d][k], s->depot[d][k], p, 0, 0, 1);
    }
    place_stack(V.quay[d], s->quay[d] > MAX_STACK ? MAX_STACK : s->quay[d], ly_quay(d), BOARD_TOP, 1);
  }
  for (int k = 0; k < LM_MARKET; k++) {
    int r = V.rise_market[k];
    t3_vec3 p = market_pos(k);
    if (r > 0) p.y += r > 24 ? 100.0f : 2.6f * ease((float)r / 24.0f);
    place_tile(&V.market[k], s->market[k], p, 0, 0, 1);
  }
  for (int f = 0; f < FLYERS; f++) {
    flyer *fl = &V.fly[f];
    if (!fl->on || fl->delay > 0) { set_visible(V.fly_node[f].root, false); continue; }
    float t = clampf(((float)fl->t + alpha) / (float)fl->dur, 0, 1), e = ease(t);
    t3_vec3 p = v3(fl->from.x + (fl->to.x - fl->from.x) * e, fl->from.y + (fl->to.y - fl->from.y) * e + 2.2f * sinf(3.14159f * t), fl->from.z + (fl->to.z - fl->from.z) * e);
    /* toward an estate it grows to the estate's size on the way */
    float to_size = fl->dest_kind == D_ESTATE || fl->dest_kind == D_STORE ? V.lay.scale[fl->dest_seat] : 1.0f;
    place_tile(&V.fly_node[f], fl->tile, p, 0, 0.6f * sinf(3.14159f * t), 1 + (to_size - 1) * e);
  }
  /* the dice: tumbling, or at rest on the tray (gone once spent) */
  {
    bool on = s->dice[2] && s->phase != ST_OVER;
    t3_vec3 p = at2(ly_die(2), BOARD_TOP);
    if (V.throwing[2]) p.y += 2.4f * (1 - ease((V.throw_t[2] + alpha / 60.0f) / V.throw_[2].seconds));
    if (on) place_tile(&V.free_die, T_KEEP, p, 0, 0, 1);
    else set_visible(V.free_die.root, false);
  }
  for (int i = 0; i < 2; i++) {
    bool live = g ? s->phase == ST_ACT || s->phase >= ST_BARGE : false;
    int face = s->dice[i] ? s->dice[i] : V.die_face[i];
    bool on = face > 0 && (live || V.throwing[i]) && s->phase != ST_OVER;
    set_visible(V.dice[i], on);
    if (!on) continue;
    t3_vec3 p;
    t3_quat q;
    if (V.throwing[i]) bk_die_pose(&V.throw_[i], V.throw_t[i] + alpha / 60.0f, &p, &q);
    else {
      bk_die_throw rest = V.throw_[i];
      if (rest.face != face) rest = bk_die_throw_make(at2(ly_die(i), 2), at2(ly_die(i), BOARD_TOP + DIE_SIZE * 0.5f), face, (uint64_t)i * 77 + 5);
      bk_die_pose(&rest, 99.0f, &p, &q);
    }
    cw_node3d_set_position(V.dice[i], p);
    cw_node3d_set_quaternion(V.dice[i], q);
  }
}

static void ghosts(const mg_game *g) {
  set_visible(V.ghost.root, false);
  bk_move m = mg_preview(g);
  if (m == BK_MOVE_NONE || mg_busy(g) || g->help) return;
  const lm_state *s = &g->shown;
  if (lm_move_type(m) != M_BUILD) return;
  int tile = s->p[s->seat].store[lm_move_b(m)];
  tile_set(&V.ghost, tile);
  set_visible(V.ghost.root, true);
  t3_vec3 p = space_pos(s->seat, lm_move_c(m));
  p.y += 0.25f + 0.06f * sinf((float)V.ticks * 0.06f);
  cw_node3d_set_position(V.ghost.root, p);
  cw_node3d_set_scale(V.ghost.root, v3(V.lay.scale[s->seat], V.lay.scale[s->seat], V.lay.scale[s->seat]));
}

void view_frame(const mg_game *g, float alpha) {
  draw_table(&g->shown, g, alpha);
  ghosts(g);
  if (V.warm > 0) { /* under the table: one of everything drawn once so each draw state is made before play */
    V.warm--;
    set_visible(V.ghost.root, true);
    cw_node3d_set_position(V.ghost.root, v3(0, -3.0f, 0));
    for (int f = 0; f < FLYERS; f++) {
      tile_set(&V.fly_node[f], f);
      set_visible(V.fly_node[f].root, true);
      cw_node3d_set_position(V.fly_node[f].root, v3((float)f * 2, -3.0f, 3));
    }
  }
}

/* the title screens: a table mid-game behind the menus */
void view_attract(void) {
  if (!V.attract) {
    V.attract = true;
    lm_state *s = &V.attract_state;
    lm_init(s, 4, 11);
    bk_game gm;
    lm_game(&gm, 4);
    bk_settle(&gm, s, &s->rng, NULL);
    cw_rng r;
    cw_rng_seed(&r, 5);
    for (int i = 0; i < 4; i++) /* each estate grown outward from its keep, a dozen tiles or so */
      for (int pass = 0; pass < 3; pass++)
        for (int sp = 0; sp < LM_SPACES; sp++) {
          if (s->p[i].estate[sp] != LM_NONE || cw_rng_int(&r, 0, 2)) continue;
          int t;
          do t = cw_rng_int(&r, 0, LM_TILES - 1);
          while (lm_tile_kind(t) != lm_map[sp].kind);
          if (lm_can_place(s, i, t, sp, true, 0)) s->p[i].estate[sp] = (uint8_t)t;
        }
    for (int q = 0; q < 6; q++) s->quay[q] = (uint8_t)cw_rng_int(&r, 0, 2);
    s->phase = ST_OVER; /* no dice */
    build_table(4);
    reset_follow(s);
  }
  draw_table(&V.attract_state, NULL, 0);
  set_visible(V.ghost.root, false);
  V.ticks++;
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int k = 0; k < LM_DEPOT_SLOTS; k++)
      if (V.rise_depot[d][k] > 0) V.rise_depot[d][k]--;
  for (int k = 0; k < LM_MARKET; k++)
    if (V.rise_market[k] > 0) V.rise_market[k]--;
}

int view_marked(void) { return V.marked; }

/* ── the HUD ───────────────────────────────────────────────────────── */

static float floor_size(float size) { float m = cw_r2d_canvas_size().y * 0.0206f; return size < m ? m : size; }

static void put_text(const char *s, cw_vec2 at, cw_text_style st) {
  if (!st.fixed_size) st.size = floor_size(st.size);
  if (st.wrap_width <= 0 && st.align != CW_ALIGN_LEFT) {
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), s, &st);
    at.x -= st.align == CW_ALIGN_RIGHT ? m.width : m.width * 0.5f;
    st.align = CW_ALIGN_LEFT;
  }
  cw_r2d_text(cw_ui_font_sans(), s, at, &st);
}

static void text(const char *s, cw_vec2 at, float size, cw_color c, cw_text_align align) {
  put_text(s, at, (cw_text_style){ .size = size, .color = c, .align = align, .outline_width = size * 0.1f, .outline_color = cw_rgba(0.04f, 0.03f, 0.02f, 0.9f) });
}

static void panel(cw_rect r, float u) {
  r = (cw_rect){ floorf(r.x) + 0.5f, floorf(r.y) + 0.5f, floorf(r.w), floorf(r.h) };
  cw_r2d_round_rect((cw_rect){ r.x + 5 * u, r.y + 7 * u, r.w, r.h }, 16 * u, 8, cw_rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 16 * u, 8, cw_rgba(0.98f, 0.94f, 0.85f, 0.97f));
  cw_r2d_round_rect_lines(r, 16 * u, 3 * u, 8, cw_rgba(0.55f, 0.4f, 0.18f, 1));
}

/* a space's outline on screen (its six corners projected) */
static void mark_hex(t3_vec3 c, float r, float w, cw_color col) {
  cw_vec2 p[6];
  for (int k = 0; k < 6; k++) {
    float a = (-90.0f + 60.0f * (float)k) * 3.14159265f / 180.0f;
    p[k] = project(v3(c.x + r * cosf(a), c.y, c.z + r * sinf(a)));
  }
  for (int k = 0; k < 6; k++) cw_r2d_line(p[k], p[(k + 1) % 6], w, col);
  for (int k = 0; k < 6; k++) cw_r2d_circle(p[k], w * 0.5f, 8, col);
}

static void cost_badge(cw_vec2 at, int cost, float u) {
  if (cost <= 0) return;
  cw_rect r = { at.x - 2 * u, at.y - 12 * u, 34 * u, 22 * u };
  cw_r2d_round_rect(r, 8 * u, 6, cw_rgba(0.15f, 0.1f, 0.06f, 0.92f));
  glyph_pawn(r.x + 10 * u, r.y + 11 * u, 16 * u, hexc(0xe8c890ff));
  char n[12];
  snprintf(n, sizeof n, "%d", cost);
  put_text(n, (cw_vec2){ r.x + 24 * u, r.y - 2 * u }, (cw_text_style){ .size = 16 * u, .color = hexc(0xfff4dcff), .align = CW_ALIGN_CENTER });
}

static const char *const HELP[] = {
  "Five seasons of five rounds. On your turn you roll two dice and use each one for an action: take a tile from the "
  "stall with that number into your store (it holds three; a fourth sends the oldest back), build a stored tile on an empty space of its colour that shows that "
  "number and touches your estate, sell every crate of that number, or hire two farmhands.",
  "A farmhand turns a die up or down by one (six turns to one). Once a turn, two silver buy a tile from the market. "
  "Highlighted spaces show where a die can build; the number beside a space is the farmhands it costs.",
  "Tiles act when built. A keep gives a free die of any number. A barge brings the crates at one quay. A flock scores "
  "its animals and those of its kind already in that pasture. A quarry pays silver each season. Each workshop has "
  "its own effect, and scrolls score at the end.",
  "Filling a region scores its size (1, 3, 6, 10, 15 points) plus the season's bonus, which shrinks from 10 to 2. At "
  "the end each silver is a point, and so is every two farmhands or two unsold crates. Most points wins.",
};

static void draw_help(cw_vec2 sz, bool prompt) {
  float u = sz.y / 720.0f;
  cw_rect r = { sz.x * 0.5f - 450 * u, sz.y * 0.5f - 315 * u, 900 * u, 630 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.52f, 0.32f, 0.08f, 1);
  put_text("How to play", (cw_vec2){ r.x + r.w * 0.5f, r.y + 20 * u }, (cw_text_style){ .size = 38 * u, .color = gold, .align = CW_ALIGN_CENTER });
  float y = r.y + 80 * u;
  for (int i = 0; i < 4; i++) {
    cw_text_style hs = { .size = 19 * u, .color = ink, .wrap_width = r.w - 70 * u, .line_spacing = 1.1f };
    put_text(HELP[i], (cw_vec2){ r.x + 35 * u, y }, hs);
    hs.size = floor_size(hs.size);
    y += cw_font_measure(cw_ui_font_sans(), HELP[i], &hs).height + 18 * u;
  }
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{choose} play    {how_to_play} this card any time", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 42 * u }, 22 * u, ink, CW_ALIGN_CENTER);
}

void view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }

static int scroll_total(const lm_player *pl) {
  int n = 0;
  for (int i = 0; i < LM_SPACES; i++)
    if (pl->estate[i] != LM_NONE && lm_tile_scroll(pl->estate[i]) >= 0) n += lm_scroll_points(pl, lm_tile_scroll(pl->estate[i]));
  return n;
}

static void draw_results(const mg_game *g, cw_vec2 sz) {
  float u = sz.y / 720.0f;
  const lm_state *s = mg_state(g);
  cw_rect r = { sz.x * 0.5f - 400 * u, sz.y * 0.5f - 215 * u, 800 * u, 430 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.52f, 0.32f, 0.08f, 1), soft = cw_rgba(0.4f, 0.32f, 0.24f, 1);
  unsigned w = lm_winners(s);
  int nw = 0, last = 0;
  for (int i = 0; i < s->players; i++)
    if (w >> i & 1) nw++, last = i;
  char line[96];
  if (nw == 1) snprintf(line, sizeof line, "%s keeps the finest estate", mg_seat_name(last));
  else snprintf(line, sizeof line, "A shared win");
  put_text(line, (cw_vec2){ r.x + r.w * 0.5f, r.y + 22 * u }, (cw_text_style){ .size = 36 * u, .color = gold, .align = CW_ALIGN_CENTER });
  int order[BK_MAX_SEATS];
  for (int i = 0; i < s->players; i++) order[i] = i;
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++)
      if (lm_score(&s->p[order[j]]) > lm_score(&s->p[order[i]])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  static const char *const HEAD[4] = { "in play", "scrolls", "leftovers", "total" };
  const float colx[4] = { r.x + r.w - 420 * u, r.x + r.w - 300 * u, r.x + r.w - 180 * u, r.x + r.w - 64 * u };
  float y = r.y + 112 * u;
  for (int k = 0; k < 4; k++) put_text(HEAD[k], (cw_vec2){ colx[k], y - 34 * u }, (cw_text_style){ .size = 16 * u, .color = soft, .align = CW_ALIGN_CENTER });
  for (int k = 0; k < s->players; k++) {
    int i = order[k];
    const lm_player *pl = &s->p[i];
    cw_r2d_circle((cw_vec2){ r.x + 46 * u, y + 16 * u }, 11 * u, 20, bk_seat_color(i));
    snprintf(line, sizeof line, "%s%s", mg_seat_name(i), mg_seat_is_cpu(g, i) ? " (computer)" : "");
    put_text(line, (cw_vec2){ r.x + 68 * u, y }, (cw_text_style){ .size = 24 * u, .color = ink });
    int sc = scroll_total(pl);
    const int cell[3] = { pl->points, sc, lm_end_points(pl) - sc };
    for (int c = 0; c < 3; c++) {
      snprintf(line, sizeof line, "%d", cell[c]);
      put_text(line, (cw_vec2){ colx[c], y + 2 * u }, (cw_text_style){ .size = 22 * u, .color = ink, .align = CW_ALIGN_CENTER });
    }
    snprintf(line, sizeof line, "%d", lm_score(pl));
    put_text(line, (cw_vec2){ colx[3], y - 2 * u }, (cw_text_style){ .size = 30 * u, .color = gold, .align = CW_ALIGN_CENTER });
    y += 54 * u;
  }
  cw_prompt_text(cw_ui_font_sans(), "{choose} play again    {back} title", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink, CW_ALIGN_CENTER);
}

/* the panel about what the cursor is on: what it is, what it does, what choosing it would score */
static void draw_info(const mg_game *g, cw_vec2 sz) {
  const mg_target *t = mg_cursor_target(g);
  if (!t || mg_busy(g) || g->over || mg_seat_is_cpu(g, g->turn)) return;
  const lm_state *s = &g->shown;
  const lm_player *pl = &s->p[s->seat];
  float u = sz.y / 720.0f;
  char title[64] = "", body[200] = "", foot[120] = "";
  int tile = -1;
  if (t->kind == TG_DIE) {
    if (t->die == LM_DIE_FREE) {
      snprintf(title, sizeof title, "The keep's free die");
      snprintf(body, sizeof body, "Any number you like, at no cost: take, build, sell or hire with it.");
    } else {
      int v = s->dice[t->die];
      snprintf(title, sizeof title, "Use the %d", v);
      snprintf(body, sizeof body, "Take a tile from stall %d, build on a space showing %d, sell your crates of %d, or hire two farmhands.", v, v, v);
      snprintf(foot, sizeof foot, "you have %d farmhand%s: each turns the die up or down by one", pl->workers, pl->workers == 1 ? "" : "s");
    }
  } else if (t->kind == TG_BACK) {
    snprintf(title, sizeof title, "Put it back");
    snprintf(body, sizeof body, "Choose something else.");
  } else if (t->kind == TG_STORE) {
    tile = pl->store[t->slot];
    snprintf(title, sizeof title, "Build the %s", lm_tile_name(tile));
    snprintf(body, sizeof body, "%s", lm_tile_effect(tile));
    snprintf(foot, sizeof foot, "then choose one of the highlighted spaces");
  } else {
    bk_move m = t->move;
    int a = lm_move_a(m), b = lm_move_b(m), c = lm_move_c(m), region = -1;
    int cost = a < 2 ? lm_die_cost(s, a, lm_move_type(m) == M_BUILD ? lm_map[c].number : b + 1) : 0;
    char costs[48] = "";
    if (cost > 0 && lm_move_type(m) != M_HIRE) snprintf(costs, sizeof costs, "    costs %d farmhand%s", cost, cost == 1 ? "" : "s");
    switch (lm_move_type(m)) {
    case M_TAKE:
      tile = s->depot[b][c];
      snprintf(title, sizeof title, "Take the %s", lm_tile_name(tile));
      snprintf(body, sizeof body, "%s", lm_tile_effect(tile));
      if (pl->store[LM_STORE - 1] != LM_NONE && pl->store[0] != LM_NONE && pl->store[1] != LM_NONE)
        snprintf(foot, sizeof foot, "your store is full: the %s goes back%s", lm_tile_name(pl->store[0]), costs);
      else snprintf(foot, sizeof foot, "into your store%s", costs);
      break;
    case M_BUY:
      tile = s->market[b];
      snprintf(title, sizeof title, "Buy the %s", lm_tile_name(tile));
      snprintf(body, sizeof body, "%s", lm_tile_effect(tile));
      snprintf(foot, sizeof foot, "2 silver, into your store (you have %d)", pl->silver);
      break;
    case M_BUILD: {
      tile = pl->store[b];
      int pts = lm_move_points(s, m, &region);
      snprintf(title, sizeof title, "Build the %s here", lm_tile_name(tile));
      snprintf(body, sizeof body, "%s", lm_tile_effect(tile));
      if (region >= 0)
        snprintf(foot, sizeof foot, "fills the %s: +%d now%s", lm_kind_name[lm_region_kind[region]], pts, costs);
      else if (pts) snprintf(foot, sizeof foot, "+%d points now%s", pts, costs);
      else {
        int filled = 0, r = lm_map[c].region;
        for (int i = 0; i < LM_SPACES; i++) filled += lm_map[i].region == r && pl->estate[i] != LM_NONE;
        snprintf(foot, sizeof foot, "%d of %d spaces of this region after it%s", filled + 1, lm_region_size[r], costs);
      }
      break;
    }
    case M_SELL:
      snprintf(title, sizeof title, "Sell %d crate%s of %d", pl->goods[b], pl->goods[b] == 1 ? "" : "s", b + 1);
      snprintf(body, sizeof body, "%d points each, and one silver.", lm_crate_points(s->players));
      snprintf(foot, sizeof foot, "+%d points%s", pl->goods[b] * lm_crate_points(s->players), costs);
      break;
    case M_HIRE:
      snprintf(title, sizeof title, "Hire two farmhands");
      snprintf(body, sizeof body, "Farmhands turn later dice up or down by one, and every two left at the end are a point.");
      break;
    case M_QUAY:
      snprintf(title, sizeof title, "Bring the crates of quay %d", b + 1);
      snprintf(body, sizeof body, "%d crate%s of %d into your cellar, to sell with a %d later.", s->quay[b], s->quay[b] == 1 ? "" : "s", b + 1, b + 1);
      break;
    case M_SKIP:
      snprintf(title, sizeof title, "Leave it");
      snprintf(body, sizeof body, "Do not use this effect.");
      break;
    case M_DONE:
      snprintf(title, sizeof title, "End your turn");
      snprintf(body, sizeof body, "Keep your silver and pass the dice on.");
      break;
    default: break;
    }
  }
  if (!title[0]) return;
  float w = 640 * u, h = 140 * u;
  cw_vec2 at = project(v3(t->at.x, t->y, t->at.z));
  float left = at.x < sz.x * 0.5f ? sz.x * 0.5f - w * 0.5f + 300 * u : sz.x * 0.5f - w * 0.5f - 300 * u;
  float top = at.y > sz.y * 0.5f ? 70 * u : sz.y - h - 62 * u;
  cw_rect r = { left, top, w, h };
  cw_r2d_round_rect(r, 12 * u, 8, cw_rgba(0.07f, 0.06f, 0.05f, 0.92f));
  cw_r2d_round_rect_lines(r, 12 * u, 2 * u, 8, cw_rgba(0.95f, 0.78f, 0.42f, 0.9f));
  float tx = r.x + 18 * u;
  if (tile == LM_NONE) CW_FATAL("larchmere: the panel names no tile (target kind %d, code %llx, phase %d, mode %d)", t->kind, (unsigned long long)t->move, s->phase, g->mode);
  if (tile >= 0) { /* the tile itself, large */
    cw_texture face = bk_card_face(FACE_TILE + tile, 256, 256);
    float x0 = r.x + 12 * u, y0 = r.y + 12 * u, e = 116 * u;
    cw_vec2 pos[4] = { { x0, y0 }, { x0 + e, y0 }, { x0 + e, y0 + e }, { x0, y0 + e } };
    cw_vec2 uv[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    cw_r2d_quad(face, pos, uv, cw_rgba(1, 1, 1, 1));
    tx = r.x + 140 * u;
  }
  float tw = r.x + w - tx - 16 * u;
  put_text(title, (cw_vec2){ tx, r.y + 8 * u }, (cw_text_style){ .size = 27 * u, .color = cw_rgba(1, 0.87f, 0.58f, 1) });
  put_text(body, (cw_vec2){ tx, r.y + 46 * u }, (cw_text_style){ .size = 19 * u, .color = cw_rgba(0.98f, 0.95f, 0.9f, 1), .wrap_width = tw, .line_spacing = 1.0f });
  if (foot[0]) put_text(foot, (cw_vec2){ tx, r.y + h - 32 * u }, (cw_text_style){ .size = 18 * u, .color = cw_rgba(1, 0.8f, 0.45f, 1) });
}

static const char *prompt_line(const mg_game *g, char *buf, int cap) {
  const lm_state *s = &g->shown;
  const char *who = mg_seat_name(g->turn);
  if (mg_seat_is_cpu(g, g->turn)) { snprintf(buf, (size_t)cap, "%s is playing", who); return buf; }
  const char *what = "";
  char tmp[96];
  switch (s->phase) {
  case ST_ACT:
    if (g->die < 0) what = s->dice[0] || s->dice[1] || s->dice[2] ? "choose a die" : "buy from the market, or end your turn";
    else if (g->mode == UI_ACTION) {
      if (g->die == LM_DIE_FREE) what = "choose what the free die does";
      else { snprintf(tmp, sizeof tmp, "choose what the %d does", s->dice[g->die]); what = tmp; }
    } else { snprintf(tmp, sizeof tmp, "choose a space for the %s", lm_tile_name(s->p[s->seat].store[g->slot])); what = tmp; }
    break;
  case ST_BARGE: what = "choose a quay: the barge brings its crates"; break;
  case ST_FREE_TAKE: what = "take a tile from any stall, or leave it"; break;
  case ST_FREE_SELL: what = "sell crates of any number, or leave it"; break;
  case ST_FREE_BUILD: what = g->mode == UI_SPACE ? "choose a space, any number" : "choose a stored tile to build, or leave it"; break;
  default: break;
  }
  bool back = (s->phase == ST_ACT && g->die >= 0) || g->mode == UI_SPACE;
  snprintf(buf, (size_t)cap, "%s: %s    {choose} choose%s    {how_to_play} how to play", who, what, back ? "    {back} back" : "");
  return buf;
}

/* what the cursor's die or stored tile reaches: those spaces and stalls outlined, a farmhand badge on those that cost */
static void draw_reach(const mg_game *g, float u) {
  V.marked = 0;
  const mg_target *t = mg_cursor_target(g);
  if (!t || mg_busy(g) || g->over || g->help) return;
  const lm_state *s = &g->shown;
  bk_move mv[BK_MAX_MOVES];
  int n = 0;
  if (t->kind == TG_DIE) n = mg_moves_with(g, t->die, -1, mv, BK_MAX_MOVES);
  else if (t->kind == TG_STORE) n = mg_moves_with(g, t->die, t->slot, mv, BK_MAX_MOVES);
  /* and every tile or space on offer now (the stalls' tiles a die takes, the spaces a stored tile goes to) */
  for (int i = 0; i < g->ntargets && n < BK_MAX_MOVES; i++) {
    const mg_target *o = &g->target[i];
    if (o->kind != TG_MOVE || (lm_move_type(o->move) != M_TAKE && lm_move_type(o->move) != M_BUILD && lm_move_type(o->move) != M_BUY)) continue;
    bool dup = false;
    for (int k = 0; k < n; k++) dup |= mv[k] == o->move;
    if (!dup) mv[n++] = o->move;
  }
  cw_color sc = bk_seat_color(s->seat);
  float pulse = 0.78f + 0.22f * sinf((float)V.ticks * 0.06f);
  for (int i = 0; i < g->ntargets; i++) /* stored tiles that can be built: outlined in their store place */
    if (g->target[i].kind == TG_STORE) {
      t3_vec3 at = store_pos(s->seat, g->target[i].slot);
      at.y += TILE_H + 0.01f;
      mark_hex(at, 0.92f * V.lay.scale[s->seat], 2.4f * u, cw_rgba(1, 0.92f, 0.6f, 0.8f * pulse));
    }
  cw_color col = cw_rgba(sc.r * 0.4f + 0.6f, sc.g * 0.4f + 0.6f, sc.b * 0.4f + 0.6f, 0.95f * pulse);
  for (int i = 0; i < n; i++) {
    int type = lm_move_type(mv[i]), a = lm_move_a(mv[i]), b = lm_move_b(mv[i]), c = lm_move_c(mv[i]);
    t3_vec3 at;
    int number;
    if (type == M_BUILD) at = space_pos(s->seat, c), number = lm_map[c].number;
    else if (type == M_TAKE) at = depot_pos(b, c), number = b + 1;
    else if (type == M_BUY) at = market_pos(b), number = 0;
    else continue;
    at.y += TILE_H + 0.01f;
    float mr = type == M_BUILD ? 0.97f * V.lay.scale[s->seat] : 0.92f;
    mark_hex(at, mr, 4.0f * u, cw_rgba(0, 0, 0, 0.45f * pulse));
    mark_hex(at, mr, 2.4f * u, col);
    V.marked++;
    int cost = a < 2 && type != M_BUY ? lm_die_cost(s, a, number) : 0;
    cost_badge(project(v3(at.x + 0.45f, at.y, at.z - 0.55f)), cost, u);
  }
}

void view_hud(const mg_game *g) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  const lm_state *s = &g->shown;
  cw_color cream = cw_rgba(1, 0.95f, 0.86f, 1);
  char line[200];
  /* the season */
  {
    int season = s->season < LM_SEASONS ? s->season : LM_SEASONS - 1;
    cw_vec2 q = project(v3(-4.8f + 2.4f * (float)season, BOARD_TOP, ly_track().z + 1.25f));
    cw_r2d_round_rect((cw_rect){ q.x - 30 * u, q.y - 6 * u, 60 * u, 8 * u }, 4 * u, 4, cw_rgba(1, 0.85f, 0.4f, 0.95f));
    cw_vec2 tq = project(v3(0, BOARD_TOP, ly_track().z - 1.25f));
    snprintf(line, sizeof line, "Season %d of 5, round %d of 5: filling a region adds %d", season + 1, (s->round < LM_ROUNDS ? s->round : LM_ROUNDS - 1) + 1,
             lm_region_points(0, season) - lm_region_size[0] * (lm_region_size[0] + 1) / 2);
    text(line, (cw_vec2){ tq.x, tq.y - 26 * u }, 16 * u, cream, CW_ALIGN_CENTER);
  }
  seat_cover = 0;
  for (int i = 0; i < BK_MAX_SEATS; i++) seat_scale[i] = i < s->players ? V.lay.scale[i] : 0;
  for (int i = 0; i < s->players; i++) { /* each estate on screen, by its projected corners (shoelace) */
    ly_point o = V.lay.board[i];
    float bw = LY_BOARD_W * V.lay.scale[i], bh = LY_BOARD_H * V.lay.scale[i];
    cw_vec2 q[4] = { project(v3(o.x, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z + bh)),
                     project(v3(o.x, BOARD_TOP, o.z + bh)) };
    float ar = 0;
    for (int k = 0; k < 4; k++) ar += q[k].x * q[(k + 1) % 4].y - q[(k + 1) % 4].x * q[k].y;
    seat_cover += fabsf(ar) * 0.5f / (sz.x * sz.y);
  }
  /* plates: name, who plays, points; farmhands and silver as big numbers by their piles */
  for (int i = 0; i < s->players; i++) {
    const lm_player *pl = &s->p[i];
    ly_point o = ly_plate(&V.lay, i);
    float bs = V.lay.scale[i], uu = u * bs; /* a grown estate's words grow with it */
    cw_vec2 a = project(v3(o.x, BOARD_TOP, o.z));
    cw_color sc = bk_seat_color(i);
    float glow = V.seat_glow[i];
    cw_r2d_circle((cw_vec2){ a.x + 10 * uu, a.y }, 8 * uu, 20, sc);
    if (glow > 0.02f) cw_r2d_circle_lines((cw_vec2){ a.x + 10 * uu, a.y }, 12 * uu, 2.5f * uu, 20, cw_rgba(1, 0.9f, 0.6f, glow));
    snprintf(line, sizeof line, "%s  %s", mg_seat_name(i), mg_seat_is_cpu(g, i) ? cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[i]) : "");
    text(line, (cw_vec2){ a.x + 24 * uu, a.y - 13 * uu }, 18 * uu, cream, CW_ALIGN_LEFT);
    cw_vec2 pq = project(v3(o.x + 7.7f * bs, BOARD_TOP, o.z));
    snprintf(line, sizeof line, "%d", bk_counter_value(&V.points[i]));
    text(line, (cw_vec2){ pq.x, pq.y - 17 * uu }, 27 * uu, cw_rgba(1, 0.86f, 0.5f, 1), CW_ALIGN_RIGHT);
    text("points", (cw_vec2){ pq.x + 5 * uu, pq.y - 9 * uu }, 15 * uu, cw_rgba(0.95f, 0.85f, 0.65f, 1), CW_ALIGN_LEFT);
    /* farmhands and silver: an icon and a big number each */
    ly_point wp = ly_workers(&V.lay, i), sp = ly_silver(&V.lay, i);
    cw_vec2 wq = project(v3(wp.x - 0.4f * bs, BOARD_TOP, wp.z));
    glyph_pawn(wq.x, wq.y + 1 * uu, 26 * uu, hexc(0xe8c890ff));
    snprintf(line, sizeof line, "%d", pl->workers);
    text(line, (cw_vec2){ wq.x + 14 * uu, wq.y - 15 * uu }, 24 * uu, cream, CW_ALIGN_LEFT);
    cw_vec2 sq = project(v3(sp.x - 0.7f * bs, BOARD_TOP, sp.z));
    glyph_coin(sq.x, sq.y + 1 * uu, 11 * uu);
    snprintf(line, sizeof line, "%d", pl->silver);
    text(line, (cw_vec2){ sq.x + 15 * uu, sq.y - 15 * uu }, 24 * uu, cw_rgba(0.9f, 0.94f, 1, 1), CW_ALIGN_LEFT);
    for (int gd = 0; gd < 6; gd++) {
      if (!pl->goods[gd]) continue;
      ly_point c = ly_cellar(&V.lay, i, gd);
      cw_vec2 q = project(v3(c.x + 0.42f * bs, BOARD_TOP + 0.4f * bs, c.z - 0.7f * bs));
      snprintf(line, sizeof line, "%d", pl->goods[gd]);
      text(line, (cw_vec2){ q.x, q.y - 12 * uu }, 18 * uu, cream, CW_ALIGN_LEFT);
    }
  }
  for (int d = 0; d < LM_DEPOTS; d++)
    if (s->quay[d] > 1) {
      ly_point q0 = ly_quay(d);
      cw_vec2 q = project(v3(q0.x + 0.45f, BOARD_TOP + 0.4f, q0.z - 0.3f));
      snprintf(line, sizeof line, "%d", s->quay[d]);
      text(line, (cw_vec2){ q.x, q.y - 12 * u }, 18 * u, cream, CW_ALIGN_LEFT);
    }
  {
    cw_vec2 q = project(v3(-5.3f, BOARD_TOP, 5.5f));
    text("Market: 2 silver a tile, once a turn", (cw_vec2){ q.x, q.y - 14 * u }, 15 * u, cream, CW_ALIGN_LEFT);
  }
  /* the dice's numbers under them; the sign's word */
  if (s->phase == ST_ACT || s->phase >= ST_BARGE)
    for (int i = 0; i < 3; i++) {
      if (V.throwing[i] || (!s->dice[i] && (i == 2 || !V.die_face[i]))) continue;
      cw_vec2 q = project(v3(ly_die(i).x, BOARD_TOP, ly_die(i).z + 0.9f));
      if (i == 2) snprintf(line, sizeof line, "any");
      else if (!s->dice[i]) snprintf(line, sizeof line, "used");
      else snprintf(line, sizeof line, "%d", s->dice[i]);
      text(line, (cw_vec2){ q.x, q.y - 4 * u }, 20 * u, s->dice[i] ? cream : cw_rgba(0.7f, 0.68f, 0.62f, 1), CW_ALIGN_CENTER);
    }
  bool sign = false;
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].kind == TG_MOVE && (lm_move_type(g->target[i].move) == M_DONE || lm_move_type(g->target[i].move) == M_SKIP)) sign = true;
  if (sign && !mg_busy(g)) {
    cw_vec2 q = project(v3(ly_sign().x, BOARD_TOP, ly_sign().z));
    cw_rect r = { q.x - 46 * u, q.y - 18 * u, 92 * u, 36 * u };
    cw_r2d_round_rect(r, 10 * u, 6, cw_rgba(0.3f, 0.2f, 0.1f, 0.95f));
    cw_r2d_round_rect_lines(r, 10 * u, 2 * u, 6, cw_rgba(0.95f, 0.78f, 0.42f, 1));
    put_text(s->phase == ST_ACT ? "end turn" : "leave it", (cw_vec2){ q.x, q.y - 13 * u }, (cw_text_style){ .size = 17 * u, .color = cream, .align = CW_ALIGN_CENTER });
  }
  /* every choice on the table glows a little; what the cursor's die or tile reaches is outlined */
  if (!mg_busy(g) && !g->over && !g->help) {
    if (!mg_seat_is_cpu(g, g->turn))
      for (int i = 0; i < g->ntargets; i++) { /* the choices that are not hexes (outlined below): a soft ring */
        const mg_target *o = &g->target[i];
        if (o->kind == TG_STORE || (o->kind == TG_MOVE && (lm_move_type(o->move) == M_TAKE || lm_move_type(o->move) == M_BUILD || lm_move_type(o->move) == M_BUY)))
          continue;
        cw_vec2 q = project(v3(o->at.x, o->y, o->at.z));
        cw_r2d_circle_lines(q, 22 * u, 2.5f * u, 28, cw_rgba(1, 0.92f, 0.6f, 0.6f));
      }
    if (!mg_seat_is_cpu(g, g->turn)) draw_reach(g, u);
    /* the points a build would score, over its ghost; a region it would fill outlined in gold */
    bk_move pm = mg_preview(g);
    if (pm != BK_MOVE_NONE && lm_move_type(pm) == M_BUILD) {
      int region = -1, pts = lm_move_points(s, pm, &region);
      t3_vec3 at = space_pos(s->seat, lm_move_c(pm));
      if (region >= 0)
        for (int i = 0; i < LM_SPACES; i++)
          if (lm_map[i].region == region) {
            t3_vec3 c = space_pos(s->seat, i);
            c.y += TILE_H + 0.01f;
            mark_hex(c, V.lay.scale[s->seat], 4.5f * u, cw_rgba(1, 0.84f, 0.3f, 0.95f));
          }
      if (pts > 0) {
        cw_vec2 q = project(v3(at.x, at.y + 0.6f, at.z - 0.9f));
        snprintf(line, sizeof line, "+%d", pts);
        put_text(line, (cw_vec2){ q.x, q.y - 30 * u }, (cw_text_style){ .size = 30 * u, .color = cw_rgba(1, 0.88f, 0.42f, 1), .align = CW_ALIGN_CENTER,
                                                              .outline_width = 2.2f * u, .outline_color = cw_rgba(0.08f, 0.05f, 0.02f, 1) });
      }
    }
  }
  /* the cursor: a ring round what it is on, in the seat's colour, breathing slowly */
  const mg_target *t = mg_cursor_target(g);
  if (t && !mg_busy(g) && !g->over && !g->help) {
    cw_vec2 q = project(v3(t->at.x, t->y, t->at.z));
    cw_vec2 e = project(v3(t->at.x + 0.95f, t->y, t->at.z));
    float rad = fmaxf(e.x - q.x, 14 * u);
    cw_color sc = bk_seat_color(g->turn);
    float al = 0.75f + 0.25f * sinf((float)V.ticks * 0.07f);
    cw_r2d_circle_lines(q, rad, 6 * u, 32, cw_rgba(0, 0, 0, 0.4f * al));
    cw_r2d_circle_lines(q, rad, 3.5f * u, 32, cw_rgba(sc.r * 0.5f + 0.5f, sc.g * 0.5f + 0.5f, sc.b * 0.5f + 0.5f, al));
  }
  /* banners rise and fade */
  for (int i = 0; i < BANNERS; i++) {
    banner *b = &V.ban[i];
    if (!b->life) continue;
    float k = (float)b->age / (float)b->life;
    float al = k < 0.15f ? k / 0.15f : k > 0.7f ? (1 - k) / 0.3f : 1;
    cw_vec2 q = project(b->at);
    int stack = 0, live = 1; /* newer banners of the same board sit below, older ones above */
    for (int j = 0; j < BANNERS; j++)
      if (j != i && V.ban[j].life && V.ban[j].seat == b->seat) {
        live++;
        if (V.ban[j].age < b->age || (V.ban[j].age == b->age && j > i)) stack++;
      }
    cw_color c = b->colour;
    c.a = al;
    cw_text_style ts = { .size = floor_size(24 * u), .color = c };
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), b->text, &ts);
    float pw = m.width + 28 * u, ph = ts.size + 16 * u;
    float lo = 8 * u, hi = sz.x - 8 * u, top = 8 * u;
    if (b->seat >= 0) { /* inside the board's rectangle on screen */
      ly_point o = V.lay.board[b->seat];
      cw_vec2 a0 = project(v3(o.x, BOARD_TOP, o.z)), a1 = project(v3(o.x + LY_BOARD_W, BOARD_TOP, o.z + LY_BOARD_H));
      lo = a0.x + 8 * u, hi = a1.x - 8 * u, top = a0.y + 40 * u;
    }
    float cx = clampf(q.x, lo + pw * 0.5f, hi - pw * 0.5f);
    float bottom = fmaxf(q.y - 46 * u, top + ph * 0.5f + (float)(live - 1) * (ph + 6 * u));
    float cy = bottom - (float)stack * (ph + 6 * u);
    cw_rect pr = { cx - pw * 0.5f, cy - ph * 0.5f, pw, ph };
    cw_r2d_round_rect(pr, ph * 0.5f, 10, cw_rgba(0.08f, 0.06f, 0.04f, 0.88f * al));
    cw_r2d_round_rect_lines(pr, ph * 0.5f, 2 * u, 10, cw_rgba(0.95f, 0.78f, 0.42f, 0.9f * al));
    put_text(b->text, (cw_vec2){ cx, cy - ts.size * 0.62f }, (cw_text_style){ .size = ts.size, .color = c, .align = CW_ALIGN_CENTER, .fixed_size = true });
  }
  bk_deltas_draw(&V.deltas, cw_ui_font_sans(), floor_size(24 * u));
  draw_info(g, sz);
  /* the prompt line */
  if (!g->over && !g->help) {
    prompt_line(g, line, sizeof line);
    cw_rect r = { sz.x * 0.5f - 470 * u, sz.y - 46 * u, 940 * u, 38 * u };
    cw_r2d_round_rect(r, 12 * u, 8, cw_rgba(0.06f, 0.05f, 0.04f, 0.85f));
    cw_prompt_text(cw_ui_font_sans(), line, g->turn, (cw_vec2){ sz.x * 0.5f, sz.y - 40 * u }, floor_size(20 * u), cream, CW_ALIGN_CENTER);
  }
  if (g->help) draw_help(sz, true);
  else if (g->over) draw_results(g, sz);
}
