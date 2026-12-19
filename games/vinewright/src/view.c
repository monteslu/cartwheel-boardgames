/* Vinewright: the table in 3D and the HUD over it. See view.h. */
#include "boardkit/bk_accent.h"
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "boardkit/bk_view.h"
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

#define EST_TOP 0.22f   /* an estate's turf, above the table */
#define BOARD_TOP 0.2f
#define CARD_T 0.05f

/* face ids */
#define FACE_VINE 0
#define FACE_ORDER 16
#define FACE_VIS 40
#define FACE_OPT 90     /* + visitor * 2 + option */
#define FACE_RECIPE 175 /* + kind * 10 + value */
#define FACE_BOARD 220
#define FACE_DAWN 221
#define FACE_BACK_DECK BK_FACE_BACK /* + deck */
/* Face sizes in px (height). A face is sampled with no smaller copies of itself (no mip levels), so a face many times
 * larger than the card's picture on screen skips texels and its symbols break up and blur. Each is sized for about one
 * texel a pixel on a 4K screen at the table camera, about two on a 1080p one (where every texel still counts): a hand
 * card is 57 to 95 px tall at 1080p, the board about 24 to 27 px a table unit, the dawn strip 42 to 67 px. */
#define CARD_PX 176  /* hand cards, the visitor card, the ghost card */
#define TRAY_PX 128  /* the tray's options and wine recipes */
#define BOARD_PX 1280
#define DAWN_PX 120
#define DECK_PX 128

static const uint32_t WINE_HEX[VW_WINES] = { 0x7a1630ff, 0xe8d98aff, 0xe58a9aff, 0xf3e6b0ff };
static const uint32_t GRAPE_HEX[2] = { 0x4a1838ff, 0xb9c95aff };

/* ── pieces ─────────────────────────────────────────────────────────── */

typedef struct piece {
  cw_node node;
  uint32_t key;      /* 0: not on the table */
  int face;          /* cards: the face shown */
  t3_vec3 pos, prev, from, to;
  float scale, scale_prev, scale_to;
  int t, dur;
  bool moving;
} piece;
typedef struct want { uint32_t key; t3_vec3 p; int face; } want;

#define HAND_SHOWN 20
#define TRAY 36
#define POPUPS 24
typedef struct popup { t3_vec3 at; char text[24]; uint32_t colour; int age, life; } popup;

typedef struct estate {
  cw_node turf, glow, crush, cellar, coins;
  cw_node soil[VW_FIELDS], post[VW_FIELDS][2], wire[VW_FIELDS], water;
  cw_node plot[VW_STRUCTS], building[VW_STRUCTS], ghostb[VW_STRUCTS], blades;
  piece vine[VW_FIELDS][VW_FIELD_VINES];
  piece grape[2][9];
  piece wine[VW_WINES][9];
  piece worker[7]; /* five workers, the extra one, the foreman (6) */
  piece card[HAND_SHOWN];
  piece dawn;
  float built[VW_STRUCTS];
  float s; /* the estate's scale (layout.c) */
} estate;

static struct {
  cw_tree *tree;
  cw_node world, camera, root, sun, fill, env;
  t3_material *leaf, *bunch[2], *cane, *soil_mat, *pawn_mat[4], *foreman_mat[4], *bottle_mat[VW_WINES], *grape_mat[2], *coin_mat, *ghost_mat;
  t3_geometry *pawn_geo, *foreman_geo, *bottle_geo, *grape_geo, *coin_geo, *leaf_geo, *bunch_geo, *stem_geo, *trunk_geo, *arm_geo;
  cw_node board, deck[VW_DECKS], pass_sign, vis_card;
  piece tray[TRAY];
  estate e[BK_MAX_SEATS];
  cw_node ghost_pawn, ghost_vine, ghost_card;
  int players;
  ly_table lay;
  vw_state seen;
  bool have_seen;
  int ev_seen;
  float season, season_to; /* 0 spring .. 3 winter, eased */
  float seat_glow[BK_MAX_SEATS];
  popup pop[POPUPS];
  int ticks;
  cw_sound snd_knock, snd_coin, snd_chime, snd_turn, snd_pour, snd_card;
  bool attract;
  int warm;
  bk_tip *tip;
  bk_marks accents;
} V;

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 at2(ly_point p, float y) { return (t3_vec3){ p.x, y, p.z }; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static uint32_t key3(int a, int b, int c) { return 1u << 31 | (uint32_t)(a & 0xff) << 16 | (uint32_t)(b & 0xff) << 8 | (uint32_t)(c & 0xff); }

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("vinewright: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("vinewright: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("vinewright: %s is not a texture", path);
  return t;
}

static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("vinewright: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static cw_node group(cw_node parent, const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  return n;
}
static t3_material *physical(uint32_t rgb, float rough, float metal) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = rough;
  m->metalness = metal;
  return m;
}
static void set_visible(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static t3_geometry *lathe(const float *xy, int n, int seg) {
  t3_vec2 pts[32];
  for (int i = 0; i < n && i < 32; i++) pts[i] = (t3_vec2){ xy[2 * i], xy[2 * i + 1] };
  return t3_lathe_geometry_new(pts, n, seg, 0, 6.2831853f);
}
static void box_at(cw_node parent, const char *name, float w, float h, float d, t3_material *m, t3_vec3 at, bool cast) {
  t3_geometry *g = bk_bevel_box(w, h, d);
  cw_node n = mesh_node(parent, name, g, m, cast, true);
  cw_node3d_set_position(n, at);
  t3_release(g);
}
static void set_color(t3_material *m, float r, float g, float b) {
  if (fabsf(m->color.r - r) + fabsf(m->color.g - g) + fabsf(m->color.b - b) > 0.002f) { m->color = (t3_color){ r, g, b }; m->version++; }
}
static float lin(int c) { float x = (float)c / 255.0f; return x * x; } /* about sRGB to linear */

/* ── sounds (synthesised) ───────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 2 ? 10 : kind == 4 ? 8 : 4) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 2246822519u + (uint32_t)kind * 7919u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v = 0;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case 0: v = sinf(6.2832f * (190 - 70 * t) * t) * expf(-t * 32) * 0.7f + noise * expf(-t * 120) * 0.25f; break; /* a wooden piece set down */
    case 1: v = (sinf(6.2832f * 3300 * t) * 0.5f + sinf(6.2832f * 4650 * t) * 0.3f) * expf(-t * 40) + (t > 0.07f ? sinf(6.2832f * 3900 * t) * 0.4f * expf(-(t - 0.07f) * 45) : 0); break; /* coins */
    case 2: v = (sinf(6.2832f * 660 * t) * 0.5f + sinf(6.2832f * 990 * t) * 0.25f + sinf(6.2832f * 1320 * t) * 0.12f) * expf(-t * 3.0f) * fminf(1, t * 150); break; /* a glass bell: points */
    case 3: v = sinf(6.2832f * 420 * t) * expf(-t * 40) * 0.6f + sinf(6.2832f * 630 * t) * expf(-t * 60) * 0.3f; break; /* a turn's tock */
    case 4: { float f = 300 + 500 * t; v = noise * 0.25f * sinf(3.14159f * clampf(t / 0.8f, 0, 1)) + sinf(6.2832f * f * t) * 0.15f * expf(-t * 4); break; } /* wine poured */
    default: v = noise * expf(-t * 60) * 0.5f; break; /* a card */
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}
static void play(cw_sound s, float vol, float pitch) { cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch }); }

/* ── pictures (faces and HUD) ───────────────────────────────────────── */

static cw_color hexc(uint32_t h) { return cw_hex(h); }
static const cw_color INK = { 0.16f, 0.1f, 0.07f, 1 };

static void text_at(const char *s, float cx, float y, float size, cw_color c, bool centre) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true };
  float x = cx;
  if (centre) x -= cw_font_measure(cw_ui_font_sans(), s, &st).width * 0.5f;
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}
/* text fitted to a width */
static void text_fit(const char *s, float cx, float y, float size, float maxw, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true };
  float w = cw_font_measure(cw_ui_font_sans(), s, &st).width;
  if (w > maxw) st.size *= maxw / w, w = maxw;
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(cx - w * 0.5f, y + (size - st.size) * 0.5f), &st);
}

/* Every glyph is drawn with these. Between halo_begin and halo_end each shape is drawn grown by the halo's width in
 * the halo's dark ink instead of its own colour, so drawing a glyph twice (OUTLINED) gives it one dark rim around its
 * whole silhouette and none inside: a light glyph (a white grape, a coin, a star, the sun) stands off a light card at
 * 4.5:1 or more (tests/vinewright-contrast.mjs), and the rim is a few texels wide so it survives the card being drawn
 * small on the table. */
static float HALO;
static const cw_color HALO_INK = { 0.11f, 0.07f, 0.05f, 1 }; /* 0x1c120d */
static void halo_begin(float w) { HALO = w; }
static void halo_end(void) { HALO = 0; }
#define OUTLINED(w, call) do { halo_begin(w); call; halo_end(); call; } while (0)
static float halo_w(float s) { return fmaxf(s * 0.07f, 2.5f); } /* a glyph of size s: its rim, never under 2.5 px of the face */
static void d_circle(cw_vec2 c, float r, int seg, cw_color col) {
  if (HALO > 0) cw_r2d_circle(c, r + HALO, seg, HALO_INK);
  else cw_r2d_circle(c, r, seg, col);
}
static void d_line(cw_vec2 a, cw_vec2 b, float w, cw_color col) {
  if (HALO > 0) {
    cw_r2d_line(a, b, w + 2 * HALO, HALO_INK);
    cw_r2d_circle(a, w * 0.5f + HALO, 12, HALO_INK), cw_r2d_circle(b, w * 0.5f + HALO, 12, HALO_INK);
  } else cw_r2d_line(a, b, w, col);
}
static void d_rect(cw_rect r, cw_color col) {
  if (HALO > 0) cw_r2d_round_rect(cw_rect_make(r.x - HALO, r.y - HALO, r.w + 2 * HALO, r.h + 2 * HALO), HALO, 4, HALO_INK);
  else cw_r2d_rect(r, col);
}
static void d_rrect(cw_rect r, float rad, int seg, cw_color col) {
  if (HALO > 0) cw_r2d_round_rect(cw_rect_make(r.x - HALO, r.y - HALO, r.w + 2 * HALO, r.h + 2 * HALO), rad + HALO, seg, HALO_INK);
  else cw_r2d_round_rect(r, rad, seg, col);
}
static void halo_edges(const cw_vec2 *p, int n) {
  cw_r2d_polygon_lines(p, n, 2 * HALO, HALO_INK);
  for (int i = 0; i < n; i++) cw_r2d_circle(p[i], HALO, 10, HALO_INK);
}
static void d_poly(const cw_vec2 *p, int n, cw_color col) {
  if (HALO > 0) { cw_r2d_polygon(p, n, HALO_INK); halo_edges(p, n); }
  else cw_r2d_polygon(p, n, col);
}
static void d_fan(cw_vec2 c, const cw_vec2 *p, int n, bool closed, cw_color col) {
  if (HALO > 0) { cw_r2d_fan(c, p, n, closed, HALO_INK); halo_edges(p, n); }
  else cw_r2d_fan(c, p, n, closed, col);
}

/* a coin: its rim dark on a light face (the halo rims it too), light on the dark HUD plates */
static void g_coin_rim(float x, float y, float r, cw_color rim) {
  d_circle(cw_v2(x, y), r, 28, rim);
  d_circle(cw_v2(x, y), r * 0.8f, 28, hexc(0xf0c25aff));
}
static void g_coin(float x, float y, float r) { g_coin_rim(x, y, r, hexc(0x8a5a12ff)); }
static const cw_color HUD_COIN_RIM = { 0.85f, 0.6f, 0.2f, 1 }; /* a light rim: the HUD plates are dark */
static void g_star(float x, float y, float r, cw_color c) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = -1.5708f + (float)i * 0.6283f, rr = i & 1 ? r * 0.45f : r;
    p[i] = cw_v2(x + cosf(a) * rr, y + sinf(a) * rr);
  }
  d_fan(cw_v2(x, y), p, 10, true, c);
}
static void g_bunch(float x, float y, float s, cw_color c) {
  static const float B[10][2] = { { -0.3f, -0.3f }, { 0, -0.32f }, { 0.3f, -0.3f }, { -0.15f, -0.05f }, { 0.15f, -0.05f }, { -0.3f, -0.08f }, { 0.3f, -0.08f }, { 0, 0.18f }, { -0.14f, 0.36f }, { 0.12f, 0.36f } };
  d_line(cw_v2(x, y - s * 0.45f), cw_v2(x + s * 0.12f, y - s * 0.68f), s * 0.07f, hexc(0x5a3a1aff));
  d_circle(cw_v2(x + s * 0.24f, y - s * 0.58f), s * 0.14f, 14, hexc(0x5f9a3aff));
  for (int i = 0; i < 10; i++) d_circle(cw_v2(x + B[i][0] * s, y + B[i][1] * s), s * 0.17f, 14, c);
}
static void g_bottle(float x, float y, float s, cw_color c) {
  d_rrect(cw_rect_make(x - s * 0.22f, y - s * 0.15f, s * 0.44f, s * 0.62f), s * 0.12f, 6, c);
  d_rect(cw_rect_make(x - s * 0.08f, y - s * 0.48f, s * 0.16f, s * 0.36f), c);
  d_rect(cw_rect_make(x - s * 0.1f, y - s * 0.52f, s * 0.2f, s * 0.08f), hexc(0x3a2a1aff));
  d_rrect(cw_rect_make(x - s * 0.17f, y + s * 0.02f, s * 0.34f, s * 0.2f), s * 0.03f, 4, hexc(0xf6efd8ff));
}
static void g_pawn(float x, float y, float s, cw_color c) {
  d_circle(cw_v2(x, y - s * 0.3f), s * 0.18f, 18, c);
  cw_vec2 b[4] = { { x - s * 0.28f, y + s * 0.42f }, { x - s * 0.1f, y - s * 0.12f }, { x + s * 0.1f, y - s * 0.12f }, { x + s * 0.28f, y + s * 0.42f } };
  d_poly(b, 4, c);
}
static void g_house(float x, float y, float s, cw_color wall, cw_color roof) {
  d_rect(cw_rect_make(x - s * 0.42f, y - s * 0.05f, s * 0.84f, s * 0.5f), wall);
  cw_vec2 t[3] = { { x - s * 0.55f, y - s * 0.03f }, { x, y - s * 0.5f }, { x + s * 0.55f, y - s * 0.03f } };
  d_poly(t, 3, roof);
  d_rect(cw_rect_make(x - s * 0.09f, y + s * 0.18f, s * 0.18f, s * 0.27f), hexc(0x2a1c12ff));
}
static void g_card(float x, float y, float s, cw_color c) {
  d_rrect(cw_rect_make(x - s * 0.3f, y - s * 0.42f, s * 0.6f, s * 0.84f), s * 0.08f, 6, hexc(0x2a1c12ff));
  d_rrect(cw_rect_make(x - s * 0.26f, y - s * 0.38f, s * 0.52f, s * 0.76f), s * 0.06f, 6, c);
}
static void g_sprout(float x, float y, float s) {
  d_rect(cw_rect_make(x - s * 0.45f, y + s * 0.25f, s * 0.9f, s * 0.2f), hexc(0x6a4426ff));
  d_line(cw_v2(x, y + s * 0.28f), cw_v2(x, y - s * 0.2f), s * 0.08f, hexc(0x4f8a2aff));
  d_circle(cw_v2(x - s * 0.18f, y - s * 0.22f), s * 0.17f, 16, hexc(0x6fc04aff));
  d_circle(cw_v2(x + s * 0.18f, y - s * 0.32f), s * 0.17f, 16, hexc(0x6fc04aff));
}
static void g_basket(float x, float y, float s) {
  cw_vec2 b[4] = { { x - s * 0.45f, y - s * 0.05f }, { x + s * 0.45f, y - s * 0.05f }, { x + s * 0.32f, y + s * 0.4f }, { x - s * 0.32f, y + s * 0.4f } };
  g_bunch(x - s * 0.15f, y - s * 0.12f, s * 0.42f, hexc(GRAPE_HEX[0]));
  g_bunch(x + s * 0.17f, y - s * 0.1f, s * 0.42f, hexc(GRAPE_HEX[1]));
  d_poly(b, 4, hexc(0xa8783aff));
  for (int k = 0; k < 3; k++) d_line(cw_v2(x - s * 0.4f + k * 0.04f * s, y + s * (0.05f + 0.12f * k)), cw_v2(x + s * 0.4f - k * 0.04f * s, y + s * (0.05f + 0.12f * k)), s * 0.03f, hexc(0x6a4a1aff));
}
static void g_glass(float x, float y, float s, cw_color c) {
  cw_vec2 bowl[5] = { { x - s * 0.28f, y - s * 0.42f }, { x + s * 0.28f, y - s * 0.42f }, { x + s * 0.22f, y - s * 0.05f }, { x, y + s * 0.05f }, { x - s * 0.22f, y - s * 0.05f } };
  d_poly(bowl, 5, c);
  d_line(cw_v2(x, y + s * 0.02f), cw_v2(x, y + s * 0.38f), s * 0.06f, hexc(0x8a7a6aff));
  d_rect(cw_rect_make(x - s * 0.2f, y + s * 0.36f, s * 0.4f, s * 0.06f), hexc(0x8a7a6aff));
}
static void g_arrow_up(float x, float y, float s, cw_color c) {
  cw_vec2 a[7] = { { x, y - s * 0.45f }, { x + s * 0.38f, y }, { x + s * 0.14f, y }, { x + s * 0.14f, y + s * 0.42f }, { x - s * 0.14f, y + s * 0.42f }, { x - s * 0.14f, y }, { x - s * 0.38f, y } };
  d_poly(a, 7, c);
}
static void g_spade(float x, float y, float s) {
  d_line(cw_v2(x, y - s * 0.45f), cw_v2(x, y + s * 0.1f), s * 0.08f, hexc(0x7a5230ff));
  d_rrect(cw_rect_make(x - s * 0.18f, y + s * 0.05f, s * 0.36f, s * 0.38f), s * 0.1f, 6, hexc(0x8a8f96ff));
  d_rect(cw_rect_make(x - s * 0.15f, y - s * 0.48f, s * 0.3f, s * 0.07f), hexc(0x7a5230ff));
}
static void g_flag(float x, float y, float s) {
  d_line(cw_v2(x - s * 0.25f, y + s * 0.45f), cw_v2(x - s * 0.25f, y - s * 0.45f), s * 0.07f, hexc(0x5a3a1aff));
  cw_vec2 f[3] = { { x - s * 0.22f, y - s * 0.45f }, { x + s * 0.4f, y - s * 0.25f }, { x - s * 0.22f, y - s * 0.05f } };
  d_poly(f, 3, hexc(0xc0503aff));
}
static void g_sun(float x, float y, float s) {
  for (int i = 0; i < 8; i++) { float a = (float)i * 0.785f; d_line(cw_v2(x + cosf(a) * s * 0.3f, y + sinf(a) * s * 0.3f), cw_v2(x + cosf(a) * s * 0.48f, y + sinf(a) * s * 0.48f), s * 0.08f, hexc(0xe89a2aff)); }
  d_circle(cw_v2(x, y), s * 0.24f, 24, hexc(0xf6c24aff));
}
static void g_snow(float x, float y, float s) {
  for (int i = 0; i < 3; i++) { float a = (float)i * 1.047f; d_line(cw_v2(x - cosf(a) * s * 0.45f, y - sinf(a) * s * 0.45f), cw_v2(x + cosf(a) * s * 0.45f, y + sinf(a) * s * 0.45f), s * 0.08f, hexc(0x4a7ab8ff)); }
  d_circle(cw_v2(x, y), s * 0.1f, 12, hexc(0x4a7ab8ff));
}

/* an icon by id, centred, s its size */
static void icon_draw(int id, float x, float y, float s) {
  switch (id) {
  case I_COIN: g_coin(x, y, s * 0.42f); break;
  case I_STAR: g_star(x, y, s * 0.48f, hexc(0xf0b030ff)); break;
  case I_VINE: g_card(x, y, s, hexc(0x8fc06aff)); g_bunch(x, y + s * 0.05f, s * 0.38f, hexc(GRAPE_HEX[0])); break;
  case I_ORDER: g_card(x, y, s, hexc(0xf3e6c8ff)); g_glass(x, y + s * 0.02f, s * 0.42f, hexc(WINE_HEX[0])); break;
  case I_VISITOR: g_card(x, y, s, hexc(0xc8a0d8ff)); g_pawn(x, y + s * 0.04f, s * 0.42f, hexc(0x3a2a4aff)); break;
  case I_PLANT: g_sprout(x, y, s); break;
  case I_BUILD: g_house(x, y + s * 0.05f, s * 0.9f, hexc(0xd8b080ff), hexc(0x8a3a2aff)); break;
  case I_HARVEST: g_basket(x, y, s); break;
  case I_WINE: g_bottle(x, y + s * 0.05f, s, hexc(WINE_HEX[0])); break;
  case I_GRAPE: g_bunch(x, y + s * 0.05f, s * 0.8f, hexc(GRAPE_HEX[0])); break;
  case I_WORKER: g_pawn(x, y, s, hexc(0x5a4a3aff)); break;
  case I_INCOME: g_coin(x, y + s * 0.12f, s * 0.32f); g_arrow_up(x + s * 0.3f, y - s * 0.15f, s * 0.5f, hexc(0x3a8a3aff)); break;
  case I_UPROOT: g_spade(x, y, s); break;
  case I_FILL: g_glass(x, y, s * 0.9f, hexc(WINE_HEX[0])); break;
  case I_TOUR: g_flag(x, y, s); break;
  default: break;
  }
}
/* an icon with its dark rim */
static void icon(int id, float x, float y, float s) { OUTLINED(halo_w(s), icon_draw(id, x, y, s)); }

static void big_number(const char *n, float cx, float cy, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), n, &st);
  cw_r2d_text(cw_ui_font_sans(), n, cw_v2(cx - m.width * 0.5f, cy - size * 0.62f), &st);
}

static void card_base(float w, float h, uint32_t bg, uint32_t rim) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(bg));
  cw_r2d_rect_lines(cw_rect_make(h * 0.025f, h * 0.025f, w - h * 0.05f, h * 0.95f), h * 0.022f, hexc(rim));
}

/* the vine card: its grapes and the value(s) big; the structures it needs as small marks at the foot */
static void paint_vine(int k, float w, float h) {
  const vw_vine_info *v = &vw_vine[k];
  card_base(w, h, 0xf4ecd6ff, 0x5f8a3aff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.1f), hexc(0x5f8a3aff));
  char num[8];
  if (v->red && v->white) {
    OUTLINED(halo_w(w * 0.42f), g_bunch(w * 0.28f, h * 0.31f, w * 0.42f, hexc(GRAPE_HEX[0])));
    OUTLINED(halo_w(w * 0.42f), g_bunch(w * 0.72f, h * 0.31f, w * 0.42f, hexc(GRAPE_HEX[1])));
    big_number("1+1", w * 0.5f, h * 0.67f, h * 0.27f, INK);
  } else {
    OUTLINED(halo_w(w * 0.52f), g_bunch(w * 0.5f, h * 0.32f, w * 0.52f, hexc(GRAPE_HEX[v->red ? 0 : 1])));
    snprintf(num, sizeof num, "%d", v->red + v->white);
    big_number(num, w * 0.5f, h * 0.7f, h * 0.32f, INK);
  }
  /* the structures it needs, in a strip along the foot under the number: a trellis (posts and a wire) and a water
   * channel, bold enough to read small */
  float y = h * 0.95f;
  if (v->needs & (1u << S_TRELLIS)) {
    d_line(cw_v2(w * 0.12f, y), cw_v2(w * 0.12f, y - h * 0.08f), w * 0.05f, INK);
    d_line(cw_v2(w * 0.32f, y), cw_v2(w * 0.32f, y - h * 0.08f), w * 0.05f, INK);
    d_line(cw_v2(w * 0.09f, y - h * 0.06f), cw_v2(w * 0.35f, y - h * 0.06f), w * 0.04f, INK);
  }
  if (v->needs & (1u << S_CHANNEL)) OUTLINED(halo_w(w * 0.3f), d_rrect(cw_rect_make(w * 0.6f, y - h * 0.065f, w * 0.3f, h * 0.05f), h * 0.02f, 4, hexc(0x2a6ab8ff)));
}

static void paint_order(int k, float w, float h) {
  const vw_order_info *o = &vw_order[k];
  card_base(w, h, 0xfbf3e2ff, 0x7a1630ff);
  char num[8];
  for (int i = 0; i < o->nwine; i++) {
    float y = h * (o->nwine == 1 ? 0.3f : 0.2f + 0.24f * (float)i);
    float bs = h * (o->nwine == 1 ? 0.3f : 0.22f);
    OUTLINED(halo_w(bs), g_bottle(w * 0.28f, y, bs, hexc(WINE_HEX[o->kind[i]])));
    if (o->kind[i] == W_SPARKLING) OUTLINED(halo_w(h * 0.1f), (d_circle(cw_v2(w * 0.12f, y - h * 0.08f), h * 0.026f, 10, hexc(0xf6d860ff)), d_circle(cw_v2(w * 0.44f, y - h * 0.1f), h * 0.022f, 10, hexc(0xf6d860ff))));
    snprintf(num, sizeof num, "%d", o->min[i]);
    big_number(num, w * 0.7f, y, h * (o->nwine == 1 ? 0.26f : 0.2f), INK);
  }
  cw_r2d_rect(cw_rect_make(0, h * 0.66f, w, h * 0.34f), hexc(0x3a1a22ff));
  g_star(w * 0.22f, h * 0.83f, h * 0.12f, hexc(0xf6c040ff)); /* on the dark band: gold reads without a rim */
  snprintf(num, sizeof num, "%d", o->vp);
  big_number(num, w * (o->income ? 0.5f : 0.6f), h * 0.83f, h * 0.22f, hexc(0xfff3d6ff));
  if (o->income) {
    snprintf(num, sizeof num, "+%d", o->income);
    g_arrow_up(w * 0.82f, h * 0.76f, h * 0.13f, hexc(0x9ae08aff));
    text_at(num, w * 0.82f, h * 0.83f, h * 0.12f, hexc(0x9ae08aff), true);
  }
}

static void paint_visitor(int v, float w, float h) {
  bool summer = v < VW_SUMMER_VIS;
  card_base(w, h, summer ? 0xfbefd2ff : 0xe6eef8ff, summer ? 0xd08a2aff : 0x3a6aa8ff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.16f), hexc(summer ? 0xe8b04aff : 0x6a92c8ff));
  if (summer) OUTLINED(halo_w(h * 0.15f), g_sun(w * 0.5f, h * 0.08f, h * 0.15f));
  else OUTLINED(halo_w(h * 0.15f), g_snow(w * 0.5f, h * 0.08f, h * 0.15f));
  const vw_visitor_info *vi = &vw_visitor[v];
  char num[8];
  for (int o = 0; o < vi->noptions; o++) {
    const vw_option *op = &vi->opt[o];
    float y = vi->noptions == 1 ? h * 0.55f : h * (0.36f + 0.4f * (float)o);
    icon(op->icon, w * (op->pay ? 0.38f : 0.3f), y, h * (vi->noptions == 1 ? 0.32f : 0.25f)); /* clear of the cost coin */
    snprintf(num, sizeof num, op->icon == I_COIN && op->num == 9 ? "?" : "%d", op->num);
    big_number(num, w * 0.72f, y, h * (vi->noptions == 1 ? 0.32f : 0.25f), INK);
    if (op->pay) OUTLINED(halo_w(h * 0.12f), g_coin(w * 0.1f, y - h * 0.1f, h * 0.05f)); /* it costs coins */
  }
  if (vi->noptions == 2) cw_r2d_line(cw_v2(w * 0.1f, h * 0.56f), cw_v2(w * 0.9f, h * 0.56f), h * 0.014f, hexc(0x6a5a4aff));
}

/* an option on the tray: big, with its words */
static void paint_option(int v, int o, float w, float h) {
  const vw_option *op = &vw_visitor[v].opt[o];
  card_base(w, h, 0xfdf6e6ff, v < VW_SUMMER_VIS ? 0xd08a2aff : 0x3a6aa8ff);
  icon(op->icon, w * 0.2f, h * 0.3f, h * 0.38f);
  char num[8];
  snprintf(num, sizeof num, op->icon == I_COIN && op->num == 9 ? "?" : "%d", op->num);
  big_number(num, w * 0.44f, h * 0.3f, h * 0.34f, INK);
  if (op->pay) {
    OUTLINED(halo_w(h * 0.3f), g_coin(w * 0.75f, h * 0.3f, h * 0.15f));
    snprintf(num, sizeof num, "-%d", op->pay);
    big_number(num, w * 0.75f, h * 0.3f, h * 0.18f, INK);
  }
  cw_text_style st = { .size = h * 0.12f, .color = INK, .fixed_size = true, .own_backdrop = true, .wrap_width = w * 0.88f, .line_spacing = 1.0f };
  cw_r2d_text(cw_ui_font_sans(), op->text, cw_v2(w * 0.06f, h * 0.56f), &st);
}

static void paint_recipe(int kind, int value, float w, float h) {
  card_base(w, h, 0xf6efe0ff, 0x5a3a2aff);
  OUTLINED(halo_w(h * 0.7f), g_bottle(w * 0.3f, h * 0.5f, h * 0.7f, hexc(WINE_HEX[kind])));
  char num[8];
  snprintf(num, sizeof num, "%d", value);
  big_number(num, w * 0.68f, h * 0.5f, h * 0.5f, INK);
}

static void paint_dawn(float w, float h) {
  /* the dawn track as one strip: seven rows, each a number and its gift */
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(0xf1e2c0ff));
  float cw = w / VW_DAWN_ROWS;
  static const int ICON[VW_DAWN_ROWS] = { I_NONE, I_VINE, I_ORDER, I_COIN, I_VISITOR, I_STAR, I_WORKER };
  for (int r = 0; r < VW_DAWN_ROWS; r++) {
    float x = cw * (float)r;
    cw_r2d_rect(cw_rect_make(x + cw * 0.04f, h * 0.05f, cw * 0.92f, h * 0.9f), hexc(r % 2 ? 0xf9eed6ff : 0xf5e4c2ff));
    char n[4];
    snprintf(n, sizeof n, "%d", r + 1);
    big_number(n, x + cw * 0.22f, h * 0.3f, h * 0.36f, hexc(0x8a5a2aff));
    if (ICON[r] != I_NONE) icon(ICON[r], x + cw * 0.66f, h * 0.36f, h * 0.44f);
    if (r == 4) { OUTLINED(halo_w(h * 0.2f), g_sun(x + cw * 0.86f, h * 0.2f, h * 0.2f)); OUTLINED(halo_w(h * 0.2f), g_snow(x + cw * 0.86f, h * 0.45f, h * 0.2f)); }
    if (r == 6) text_at("+1", x + cw * 0.86f, h * 0.1f, h * 0.2f, INK, true);
  }
}

/* the shared board's face: the two seasons' columns with every action's plaque and its places */
static void paint_board(float w, float h) {
  float u = ly_board_px_per_unit(h); /* px per table unit */
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(0xe9d9b4ff));
  ly_point o = ly_board_px((ly_point){ 0, 0 }, w, h); /* the table's origin on the face; every place below is ly_board_px() */
  float ox = o.x, oz = o.z;
  /* the seasons' columns */
  cw_r2d_round_rect(cw_rect_make(ox + (-11.0f) * u, oz + (-10.6f) * u, 10.8f * u, 15.6f * u), 0.4f * u, 8, hexc(0xf6dfa6ff));
  cw_r2d_round_rect(cw_rect_make(ox + (0.2f) * u, oz + (-10.6f) * u, 10.8f * u, 18.1f * u), 0.4f * u, 8, hexc(0xd5e2ecff));
  OUTLINED(halo_w(1.0f * u), g_sun(ox - 9.8f * u, oz - 10.0f * u, 1.0f * u));
  text_at("Summer", ox - 5.6f * u, oz - 10.55f * u, 0.95f * u, hexc(0x8a4a1aff), true);
  OUTLINED(halo_w(1.0f * u), g_snow(ox + 1.4f * u, oz - 10.0f * u, 1.0f * u));
  text_at("Winter", ox + 5.6f * u, oz - 10.55f * u, 0.95f * u, hexc(0x2a4a7aff), true);
  for (int a = 0; a < VW_BOARD_ACTIONS; a++) {
    ly_point p = ly_board_px(ly_plaque(a), w, h);
    float px = p.x, pz = p.z;
    cw_rect r = { px - LY_PLAQUE_W * 0.5f * u, pz - 1.05f * u, LY_PLAQUE_W * u, 2.1f * u };
    cw_r2d_round_rect(r, 0.25f * u, 6, hexc(a < VW_SUMMER_ACTIONS ? 0xfff6e0ff : 0xf4f8fcff));
    cw_r2d_round_rect_lines(r, 0.25f * u, 0.07f * u, 6, hexc(a < VW_SUMMER_ACTIONS ? 0xc08a3aff : 0x5a7aa8ff));
    icon(vw_action[a].icon, r.x + 0.95f * u, pz, 1.4f * u);
    static const char *const SHORT[VW_BOARD_ACTIONS] = { "Vines", "Tours", "Build", "Visitor", "Market", "Plant", "Orders", "Harvest", "Train", "Visitor", "Wine", "Fill", "Jobs" };
    text_fit(SHORT[a], r.x + 3.4f * u, pz - 0.55f * u, 1.1f * u, 3.1f * u, INK); /* clear of the icon and its rim */
    /* places: a ring for each, the bonus with a star; odd jobs: room for everyone */
    int places = a == A_JOBS ? 1 : 2;
    for (int b = 0; b < places; b++) {
      ly_point sp = ly_board_px(ly_spot(a, b), w, h);
      cw_r2d_circle(cw_v2(sp.x, sp.z), 0.62f * u, 24, hexc(0xcbb48aff));
      cw_r2d_circle_lines(cw_v2(sp.x, sp.z), 0.62f * u, 0.07f * u, 24, hexc(0x7a5a3aff));
      if (b == 1) OUTLINED(halo_w(0.7f * u), g_star(sp.x + 0.45f * u, sp.z - 0.45f * u, 0.36f * u, hexc(0xf0b030ff)));
    }
    ly_point fb = ly_board_px(ly_spot(a, 2), w, h);
    cw_r2d_circle_lines(cw_v2(fb.x, fb.z), 0.55f * u, 0.05f * u, 24, hexc(0xa08a6aff));
  }
  /* the decks' beds and the pass sign's ring */
  for (int d = 0; d < VW_DECKS; d++) {
    ly_point p = ly_board_px(ly_deck(d), w, h);
    cw_r2d_round_rect(cw_rect_make(p.x - 1.25f * u, p.z - 1.65f * u, 2.5f * u, 3.3f * u), 0.2f * u, 6, hexc(0xd2bf98ff));
  }
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  float w = px.x, h = px.y;
  if (face >= FACE_BACK_DECK) {
    int d = face - FACE_BACK_DECK;
    static const uint32_t BG[VW_DECKS] = { 0x4f7a32ff, 0x6a1a2aff, 0xc8842aff, 0x2f5a8aff };
    cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(BG[d]));
    cw_r2d_rect_lines(cw_rect_make(w * 0.07f, w * 0.07f, w * 0.86f, h - w * 0.14f), w * 0.03f, hexc(0xf3e2b8ff));
    if (d == D_VINE) OUTLINED(halo_w(w * 0.6f), g_bunch(w * 0.5f, h * 0.5f, w * 0.6f, hexc(0xf3e2b8ff)));
    else if (d == D_ORDER) OUTLINED(halo_w(w * 0.6f), g_glass(w * 0.5f, h * 0.5f, w * 0.6f, hexc(0xf3e2b8ff)));
    else if (d == D_SUMMER) OUTLINED(halo_w(w * 0.7f), g_sun(w * 0.5f, h * 0.5f, w * 0.7f));
    else OUTLINED(halo_w(w * 0.7f), g_snow(w * 0.5f, h * 0.5f, w * 0.7f));
    return;
  }
  if (face == FACE_BOARD) { paint_board(w, h); return; }
  if (face == FACE_DAWN) { paint_dawn(w, h); return; }
  if (face >= FACE_RECIPE) { paint_recipe((face - FACE_RECIPE) / 10, (face - FACE_RECIPE) % 10, w, h); return; }
  if (face >= FACE_OPT) { paint_option((face - FACE_OPT) / 2, (face - FACE_OPT) % 2, w, h); return; }
  if (face >= FACE_VIS) { paint_visitor(face - FACE_VIS, w, h); return; }
  if (face >= FACE_ORDER) { paint_order(face - FACE_ORDER, w, h); return; }
  paint_vine(face - FACE_VINE, w, h);
}

static int hand_face(mg_card c) { return c.cls == 0 ? FACE_VINE + c.kind : c.cls == 1 ? FACE_ORDER + c.kind : FACE_VIS + c.kind; }

/* ── the scene ──────────────────────────────────────────────────────── */

static cw_node card(cw_node parent, const char *name, float w, float h, int front, int back, int px) {
  return bk_card_new(parent, name, &(bk_card_desc){ .width = w, .height = h, .thickness = CARD_T, .corner = 0.08f, .front = front, .back = back,
                                                    .edge = cw_hex(0x2a1d12ff), .face_px = px });
}

/* a vine: a gnarled trunk, two arms, leaves and a bunch or two; leaves and fruit follow the season */
static cw_node make_vine(cw_node parent, int kind) {
  cw_node v = group(parent, "Vine");
  cw_node t = mesh_node(v, "Trunk", V.trunk_geo, V.cane, true, false);
  cw_node3d_set_position(t, v3(0, 0.35f, 0));
  cw_node a = mesh_node(v, "Arms", V.arm_geo, V.cane, true, false);
  cw_node3d_set_position(a, v3(0, 0.72f, 0));
  cw_node3d_set_rotation(a, v3(0, 0, 1.5708f));
  static const float LEAF[4][3] = { { -0.42f, 0.86f, 0.05f }, { 0.4f, 0.9f, -0.05f }, { 0, 1.0f, 0.1f }, { 0.08f, 0.82f, -0.18f } };
  for (int i = 0; i < 4; i++) {
    cw_node l = mesh_node(v, "Leaf", V.leaf_geo, V.leaf, true, false);
    cw_node3d_set_position(l, v3(LEAF[i][0], LEAF[i][1], LEAF[i][2]));
    cw_node3d_set_scale(l, v3(1.0f, 0.7f, 1.0f));
  }
  const vw_vine_info *vi = &vw_vine[kind];
  int nb = 0;
  for (int c = 0; c < 2; c++) {
    if (!(c ? vi->white : vi->red)) continue;
    cw_node b = mesh_node(v, "Bunch", V.bunch_geo, V.bunch[c], true, false);
    cw_node3d_set_position(b, v3(c == 0 ? -0.25f : (nb ? 0.25f : -0.2f), 0.55f, 0.24f)); /* in front of the leaves */
    cw_node st = mesh_node(b, "Stem", V.stem_geo, V.cane, false, false); /* the stalk up to the arm, scaled with the bunch */
    cw_node3d_set_position(st, v3(0, 0.17f, 0));
    nb++;
  }
  return v;
}

/* a bunch of grapes: 28 small smooth berries in a cone that narrows downward (wide shoulders under the stem, a point at the
 * foot), one mesh so a vine draws it in one call; about the size the single ball it replaces had (0.16 across) */
static t3_geometry *bunch_geometry(void) {
  enum { BERRIES = 28, LAT = 10, LON = 14 }; /* enough segments that a berry reads round up close */
  const int nv = BERRIES * (LAT + 1) * (LON + 1), ni = BERRIES * LAT * LON * 6;
  float *p = calloc((size_t)nv * 3, sizeof(float)), *n = calloc((size_t)nv * 3, sizeof(float));
  uint16_t *ix = calloc((size_t)ni, sizeof(uint16_t));
  if (!p || !n || !ix) CW_FATAL("vinewright: out of memory building a grape bunch");
  int v = 0, k = 0;
  for (int b = 0; b < BERRIES; b++) {
    /* rows from the shoulders down: 8, 7, 6, 4, 2, 1 berries; each row a ring that shrinks */
    static const int ROW[6] = { 8, 7, 6, 4, 2, 1 };
    int row = 0, i = b;
    while (row < 5 && i >= ROW[row]) i -= ROW[row], row++;
    float t = (float)row / 5.0f, ring = 0.12f * (1.0f - 0.85f * t), y = 0.11f - 0.27f * t;
    float a = 6.2831853f * ((float)i + 0.5f * (float)(row & 1)) / (float)ROW[row];
    float cx = ROW[row] > 1 ? ring * cosf(a) : 0, cz = ROW[row] > 1 ? ring * sinf(a) : 0, r = 0.046f - 0.006f * t;
    int base = v;
    for (int la = 0; la <= LAT; la++)
      for (int lo = 0; lo <= LON; lo++) {
        float th = 3.14159265f * (float)la / LAT, ph = 6.2831853f * (float)lo / LON;
        float nx = sinf(th) * cosf(ph), ny = cosf(th), nz = sinf(th) * sinf(ph);
        p[v * 3] = cx + r * nx, p[v * 3 + 1] = y + r * ny, p[v * 3 + 2] = cz + r * nz;
        n[v * 3] = nx, n[v * 3 + 1] = ny, n[v * 3 + 2] = nz;
        v++;
      }
    for (int la = 0; la < LAT; la++)
      for (int lo = 0; lo < LON; lo++) {
        int q = base + la * (LON + 1) + lo;
        ix[k++] = (uint16_t)q, ix[k++] = (uint16_t)(q + LON + 1), ix[k++] = (uint16_t)(q + 1);
        ix[k++] = (uint16_t)(q + 1), ix[k++] = (uint16_t)(q + LON + 1), ix[k++] = (uint16_t)(q + LON + 2);
      }
  }
  t3_geometry *geo = t3_geometry_new();
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, p, v, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, at);
  t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, n, v, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, at);
  t3_release(at);
  at = t3_attribute_new(T3_UINT16, ix, k, 1);
  t3_geometry_set_index(geo, at);
  t3_release(at);
  t3_geometry_compute_bounding_box(geo);
  t3_geometry_compute_bounding_sphere(geo);
  free(p), free(n), free(ix);
  return geo;
}

/* the structures' models, each on its plot */
static cw_node make_building(cw_node parent, int st, int seat) {
  cw_node g = group(parent, "Building");
  t3_material *wood = physical(0x8a5a32, 0.7f, 0), *stone = physical(0xb8ab98, 0.9f, 0), *roof = physical(0x9a3a26, 0.75f, 0),
              *dark = physical(0x2a1d14, 0.8f, 0), *white = physical(0xefe6d4, 0.85f, 0), *water = physical(0x3a7ab8, 0.2f, 0);
  water->clearcoat = 0.8f;
  (void)seat;
  switch (st) {
  case S_TRELLIS:
    for (int k = 0; k < 3; k++) box_at(g, "Post", 0.1f, 1.1f, 0.1f, wood, v3(-0.8f + 0.8f * (float)k, 0.55f, 0), true);
    for (int k = 0; k < 3; k++) box_at(g, "Wire", 1.7f, 0.03f, 0.03f, dark, v3(0, 0.4f + 0.3f * (float)k, 0), false);
    break;
  case S_CHANNEL:
    box_at(g, "Trough", 1.9f, 0.25f, 0.7f, stone, v3(0, 0.12f, 0), true);
    box_at(g, "Water", 1.75f, 0.06f, 0.5f, water, v3(0, 0.24f, 0), false);
    break;
  case S_PLOUGH:
    box_at(g, "Beam", 1.6f, 0.12f, 0.14f, wood, v3(0, 0.45f, 0), true);
    box_at(g, "Handle", 0.1f, 0.6f, 0.1f, wood, v3(-0.7f, 0.65f, 0), true);
    box_at(g, "Blade", 0.4f, 0.3f, 0.06f, stone, v3(0.55f, 0.25f, 0), true);
    break;
  case S_WINDPUMP: {
    t3_geometry *tg = t3_cylinder_geometry_new(0.08f, 0.32f, 1.9f, 8, 1, false);
    cw_node tw = mesh_node(g, "Tower", tg, white, true, false);
    cw_node3d_set_position(tw, v3(0, 0.95f, 0));
    t3_release(tg);
    cw_node hub = group(g, "Blades");
    cw_node3d_set_position(hub, v3(0, 1.85f, 0.2f));
    for (int k = 0; k < 4; k++) {
      t3_geometry *bg = bk_bevel_box(0.14f, 0.75f, 0.02f);
      cw_node b = mesh_node(hub, "Blade", bg, white, true, false);
      cw_node3d_set_rotation(b, v3(0, 0, (float)k * 1.5708f));
      cw_node3d_set_position(b, v3(sinf((float)k * 1.5708f) * -0.36f, cosf((float)k * 1.5708f) * 0.36f, 0));
      t3_release(bg);
    }
    break;
  }
  case S_LODGE: case S_HALL: {
    float w = st == S_HALL ? 1.9f : 1.3f;
    box_at(g, "Walls", w, 0.8f, 1.0f, st == S_HALL ? white : stone, v3(0, 0.4f, 0), true);
    t3_geometry *rg = t3_cone_geometry_new(0.85f, 0.6f, 4, 1, false);
    cw_node r = mesh_node(g, "Roof", rg, roof, true, false);
    cw_node3d_set_position(r, v3(0, 1.1f, 0));
    cw_node3d_set_rotation(r, v3(0, 0.785f, 0));
    cw_node3d_set_scale(r, v3(w * 0.85f, 1, 0.85f));
    t3_release(rg);
    box_at(g, "Door", 0.3f, 0.5f, 0.02f, dark, v3(0, 0.25f, 0.51f), false);
    break;
  }
  default: { /* the cellars: an arched door into the hillside */
    bool deep = st == S_DEEP_CELLAR;
    box_at(g, "Bank", 1.9f, deep ? 0.9f : 0.7f, 0.9f, stone, v3(0, deep ? 0.45f : 0.35f, -0.1f), true);
    t3_geometry *ag = t3_cylinder_geometry_new(0.38f, 0.38f, 0.1f, 16, 1, false);
    cw_node a = mesh_node(g, "Arch", ag, dark, false, false);
    cw_node3d_set_rotation(a, v3(1.5708f, 0, 0));
    cw_node3d_set_position(a, v3(0, deep ? 0.5f : 0.4f, 0.36f));
    t3_release(ag);
    if (deep) {
      float barrel[] = { 0, 0, 0.16f, 0, 0.2f, 0.1f, 0.2f, 0.3f, 0.16f, 0.4f, 0, 0.4f };
      t3_geometry *bg = lathe(barrel, 6, 12);
      for (int k = 0; k < 2; k++) {
        cw_node b = mesh_node(g, "Barrel", bg, wood, true, false);
        cw_node3d_set_rotation(b, v3(0, 0, 1.5708f));
        cw_node3d_set_position(b, v3(-0.6f + 1.2f * (float)k, 0.2f, 0.5f));
      }
      t3_release(bg);
    }
  }
  }
  t3_release(wood); t3_release(stone); t3_release(roof); t3_release(dark); t3_release(white); t3_release(water);
  return g;
}

static void frame_camera(const ly_table *l) {
  float w = l->max_x - l->min_x + 5.0f, h = l->max_z - l->min_z + 1.0f;
  float fov = 30.0f * T3_DEG2RAD, tanv = tanf(fov * 0.5f), aspect = 16.0f / 9.0f;
  float dist = fmaxf(w * 0.5f / (tanv * aspect), h * 0.5f / tanv * 1.18f) + 1.0f;
  float tilt = 0.30f, cz = (l->min_z + l->max_z) * 0.5f + 1.2f;
  float cx = (l->min_x + l->max_x) * 0.5f;
  cw_node3d_set_position(V.camera, v3(cx, dist * cosf(tilt), cz + dist * sinf(tilt)));
  cw_node3d_look_at(V.camera, v3(cx, 0, cz), v3(0, 1, 0));
}

static void tips_init(void);

void view_init(cw_tree *t) {
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) CW_FATAL("vinewright: main.cwscene has no World");
  V.camera = cw_node_get(V.world, "Camera");
  V.sun = cw_node_get(V.world, "Sun");
  V.fill = cw_node_get(V.world, "Fill");
  V.env = cw_node_get(V.world, "Env");
  if (!cw_node_valid(V.camera) || !cw_node_valid(V.sun) || !cw_node_valid(V.env)) CW_FATAL("vinewright: main.cwscene needs Camera, Sun and Env");
  V.root = group(V.world, "Table");
  bk_cards_init(t, paint, NULL);

  /* the table: oak boards under everything */
  t3_texture *oak = texture("textures/oak.png");
  oak->wrap_s = oak->wrap_t = T3_REPEAT;
  t3_material *tm = physical(0xffffff, 0.62f, 0);
  t3_material_set_map(tm, oak);
  t3_geometry *tg = t3_box_geometry_new(150, 0.6f, 90, 1, 1, 1);
  {
    t3_attribute *uv = tg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 8, f[i + 1] *= 5;
  }
  cw_node tn = mesh_node(V.root, "TableTop", tg, tm, false, true);
  cw_node3d_set_position(tn, v3(0, -0.3f, 0));
  t3_release(tg);
  t3_release(tm);

  /* the shared board: a walnut tray with the painted board on top */
  t3_material *walnut = physical(0x3a2416, 0.55f, 0);
  box_at(V.root, "BoardRim", LY_BOARD_W + 0.5f, 0.16f, LY_BOARD_H + 0.5f, walnut, v3(0, 0.08f, 0), true);
  V.board = card(V.root, "Board", LY_BOARD_W, LY_BOARD_CARD_D, FACE_BOARD, -1, BOARD_PX);
  cw_node3d_set_position(V.board, v3(0, BOARD_TOP - 0.02f, LY_BOARD_CARD_Z));
  cw_node dawn = card(V.root, "Dawn", 21.6f, 3.2f, FACE_DAWN, -1, DAWN_PX);
  cw_node3d_set_position(dawn, v3(0, BOARD_TOP - 0.02f, -12.5f));
  t3_release(walnut);
  for (int d = 0; d < VW_DECKS; d++) {
    V.deck[d] = card(V.root, "Deck", LY_DECK_W, LY_DECK_H, FACE_BACK_DECK + d, -1, DECK_PX);
    cw_node3d_set_position(V.deck[d], at2(ly_deck(d), BOARD_TOP + 0.3f));
  }
  float sign[] = { 0, 0, 1.15f, 0, 1.2f, 0.06f, 1.12f, 0.14f, 0, 0.14f };
  t3_geometry *sg = lathe(sign, 5, 36);
  t3_material *sm = physical(0x6b4a2a, 0.5f, 0);
  sm->clearcoat = 0.4f;
  V.pass_sign = mesh_node(V.root, "PassSign", sg, sm, true, true);
  cw_node3d_set_position(V.pass_sign, at2(ly_pass(), BOARD_TOP));
  t3_release(sg);
  t3_release(sm);
  V.vis_card = card(V.root, "Visitor", 2.6f, 3.7f, FACE_VIS, -1, CARD_PX);
  set_visible(V.vis_card, false);
  for (int i = 0; i < TRAY; i++) {
    V.tray[i].node = card(V.root, "Tray", 3.6f, 2.5f, FACE_OPT, -1, TRAY_PX);
    set_visible(V.tray[i].node, false);
  }

  /* shared shapes and materials */
  float pawn[] = { 0, 0, 0.34f, 0, 0.35f, 0.1f, 0.24f, 0.24f, 0.17f, 0.59f, 0.14f, 0.7f, 0.22f, 0.84f, 0.22f, 0.99f, 0.14f, 1.1f, 0, 1.15f };
  V.pawn_geo = lathe(pawn, 10, 16);
  float fore[] = { 0, 0, 0.4f, 0, 0.42f, 0.11f, 0.27f, 0.27f, 0.19f, 0.74f, 0.16f, 0.89f, 0.26f, 1.05f, 0.26f, 1.2f, 0.42f, 1.24f, 0.42f, 1.31f, 0.19f, 1.35f, 0.16f, 1.5f, 0, 1.54f };
  V.foreman_geo = lathe(fore, 13, 18);
  for (int i = 0; i < 4; i++) {
    cw_color c = bk_seat_color(i);
    uint32_t rgb = (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255);
    V.pawn_mat[i] = physical(rgb, 0.6f, 0);
    V.foreman_mat[i] = physical(rgb, 0.4f, 0);
    V.foreman_mat[i]->clearcoat = 0.6f;
  }
  float bottle[] = { 0, 0, 0.19f, 0, 0.22f, 0.04f, 0.22f, 0.48f, 0.16f, 0.6f, 0.075f, 0.69f, 0.075f, 0.93f, 0.087f, 0.96f, 0, 0.97f };
  V.bottle_geo = lathe(bottle, 9, 16);
  for (int k = 0; k < VW_WINES; k++) {
    V.bottle_mat[k] = physical(WINE_HEX[k] >> 8, 0.18f, 0);
    V.bottle_mat[k]->clearcoat = 0.9f;
  }
  V.grape_geo = t3_icosahedron_geometry_new(0.4f, 1);
  V.grape_mat[0] = physical(GRAPE_HEX[0] >> 8, 0.35f, 0);
  V.grape_mat[1] = physical(GRAPE_HEX[1] >> 8, 0.35f, 0);
  V.coin_geo = bk_counter_disc(0.3f, 1.0f);
  V.coin_mat = physical(0xd6a640, 0.32f, 1.0f);
  V.trunk_geo = t3_cylinder_geometry_new(0.06f, 0.09f, 0.7f, 7, 1, false);
  V.arm_geo = t3_cylinder_geometry_new(0.04f, 0.04f, 0.9f, 6, 1, false);
  V.leaf_geo = t3_icosahedron_geometry_new(0.21f, 0); /* leaves a little smaller, so the bunches show in front of them */
  V.bunch_geo = bunch_geometry();
  V.stem_geo = t3_cylinder_geometry_new(0.012f, 0.016f, 0.12f, 5, 1, false);
  V.cane = physical(0x5a3a24, 0.85f, 0);
  V.leaf = physical(0x5f9a3a, 0.8f, 0);
  V.bunch[0] = physical(0x4a1a3e, 0.15f, 0); /* red grapes: deep purple; low roughness for the waxy skin that catches a highlight */
  V.bunch[1] = physical(0xa8b84a, 0.15f, 0); /* white grapes: yellow green, the same waxy skin */
  V.ghost_mat = t3_mesh_standard_material_new(0xfff0c0);
  V.ghost_mat->transparent = true;
  V.ghost_mat->opacity = 0.55f;
  V.ghost_mat->depth_write = false;
  V.ghost_mat->emissive = (t3_color){ 1.0f, 0.85f, 0.5f };
  V.ghost_mat->emissive_intensity = 0.5f;
  V.ghost_pawn = mesh_node(V.root, "GhostPawn", V.pawn_geo, V.ghost_mat, false, false);
  set_visible(V.ghost_pawn, false);
  V.ghost_vine = make_vine(V.root, V_TWIN);
  if (bk_ghost_set(V.ghost_vine, 0.5f) <= 0) CW_FATAL("vinewright: the ghost vine has no meshes");
  set_visible(V.ghost_vine, false);
  V.ghost_card = card(V.root, "GhostCard", LY_CARD_W, LY_CARD_H, FACE_VINE, -1, CARD_PX);
  if (bk_ghost_set(V.ghost_card, 0.5f) <= 0) CW_FATAL("vinewright: the ghost card has no meshes");
  set_visible(V.ghost_card, false);

  V.snd_knock = synth(0);
  V.snd_coin = synth(1);
  V.snd_chime = synth(2);
  V.snd_turn = synth(3);
  V.snd_pour = synth(4);
  V.snd_card = synth(5);
  tips_init();
}

static void piece_init(piece *p, cw_node n) {
  memset(p, 0, sizeof *p);
  p->node = n;
  p->face = -1;
  set_visible(n, false);
}

static void clear_estates(void) {
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    estate *e = &V.e[s];
    if (cw_node_valid(e->turf)) cw_node_free(e->turf);
    memset(e, 0, sizeof *e);
  }
}

/* an estate's fixed parts and its piece pools, under one node */
static void make_estate(int seat) {
  estate *e = &V.e[seat];
  ly_point o = V.lay.est[seat];
  float s = ly_est_scale(&V.lay, seat);
  e->s = s;
  cw_node g = group(V.root, "Estate");
  e->turf = g;
  t3_texture *grass = texture("textures/grass.png");
  grass->wrap_s = grass->wrap_t = T3_REPEAT;
  t3_material *gm = physical(0xffffff, 0.95f, 0);
  t3_material_set_map(gm, grass);
  t3_geometry *tg = bk_bevel_box(LY_EST_W * s, EST_TOP, LY_EST_H * s);
  {
    t3_attribute *uv = tg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 3, f[i + 1] *= 2;
  }
  cw_node turf = mesh_node(g, "Turf", tg, gm, false, true);
  cw_node3d_set_position(turf, v3(o.x + LY_EST_W * s * 0.5f, EST_TOP * 0.5f, o.z + LY_EST_H * s * 0.5f));
  t3_release(tg);
  t3_release(gm);
  /* the seat's coloured rim, glowing on its turn */
  t3_material *rim = physical(0x24160d, 0.6f, 0);
  cw_color sc = bk_seat_color(seat);
  rim->emissive = (t3_color){ sc.r, sc.g, sc.b };
  rim->emissive_intensity = 0;
  t3_geometry *rg = bk_bevel_box(LY_EST_W * s + 0.4f, 0.1f, LY_EST_H * s + 0.4f);
  e->glow = mesh_node(g, "Rim", rg, rim, false, false);
  cw_node3d_set_position(e->glow, v3(o.x + LY_EST_W * s * 0.5f, 0.05f, o.z + LY_EST_H * s * 0.5f));
  t3_release(rg);
  t3_release(rim);
  /* fields */
  for (int f = 0; f < VW_FIELDS; f++) {
    ly_point c = ly_field(&V.lay, seat, f);
    t3_geometry *sgeo = bk_bevel_box(LY_FIELD_W * s, 0.14f, LY_FIELD_H * s);
    e->soil[f] = mesh_node(g, "Soil", sgeo, V.soil_mat, false, true);
    cw_node3d_set_position(e->soil[f], v3(c.x, EST_TOP + 0.05f, c.z));
    t3_release(sgeo);
    t3_material *wood = physical(0x7a5232, 0.75f, 0);
    for (int k = 0; k < 2; k++) {
      t3_geometry *pg = bk_bevel_box(0.1f, 1.2f, 0.1f);
      e->post[f][k] = mesh_node(g, "Post", pg, wood, true, false);
      cw_node3d_set_position(e->post[f][k], v3(c.x + (k ? 1.9f : -1.9f) * s, EST_TOP + 0.6f, c.z - 2.3f * s));
      t3_release(pg);
    }
    t3_geometry *wg = t3_box_geometry_new(3.8f * s, 0.03f, 0.03f, 1, 1, 1);
    e->wire[f] = mesh_node(g, "Wire", wg, V.cane, false, false);
    cw_node3d_set_position(e->wire[f], v3(c.x, EST_TOP + 1.0f, c.z - 2.3f * s));
    t3_release(wg);
    t3_release(wood);
  }
  {
    t3_material *water = physical(0x3a78b0, 0.15f, 0);
    water->clearcoat = 1.0f;
    t3_geometry *wg = t3_box_geometry_new(14.3f * s, 0.08f, 0.32f * s, 1, 1, 1);
    e->water = mesh_node(g, "Channel", wg, water, false, true);
    cw_node3d_set_position(e->water, v3(o.x + 7.4f * s, EST_TOP + 0.02f, o.z + 5.62f * s));
    t3_release(wg);
    t3_release(water);
  }
  /* crush pad and cellar */
  t3_material *pad = physical(0x9a6a3a, 0.7f, 0), *cel = physical(0x3a3430, 0.9f, 0);
  box_at(g, "CrushPad", 5.9f * s, 0.1f, 2.1f * s, pad, v3(o.x + 17.95f * s, EST_TOP + 0.05f, o.z + 1.35f * s), false);
  box_at(g, "Cellar", 5.9f * s, 0.1f, 2.85f * s, cel, v3(o.x + 17.95f * s, EST_TOP + 0.05f, o.z + 3.95f * s), false);
  t3_release(pad);
  t3_release(cel);
  /* structure plots and buildings */
  t3_material *plot = physical(0x5a4a32, 0.95f, 0);
  for (int st = 0; st < VW_STRUCTS; st++) {
    ly_point p = ly_struct(&V.lay, seat, st);
    t3_geometry *pg = bk_bevel_box(LY_STRUCT_W * s, 0.06f, 1.7f * s);
    e->plot[st] = mesh_node(g, "Plot", pg, plot, false, true);
    cw_node3d_set_position(e->plot[st], v3(p.x, EST_TOP + 0.03f, p.z));
    t3_release(pg);
    e->building[st] = make_building(g, st, seat);
    cw_node3d_set_position(e->building[st], v3(p.x, EST_TOP, p.z));
    set_visible(e->building[st], false);
    e->ghostb[st] = make_building(g, st, seat);
    cw_node3d_set_position(e->ghostb[st], v3(p.x, EST_TOP, p.z));
    cw_node3d_set_scale(e->ghostb[st], v3(1.25f * s, 1.25f * s, 1.25f * s));
    if (bk_ghost_set(e->ghostb[st], 0.28f) <= 0) CW_FATAL("vinewright: a structure ghost has no meshes");
    if (st == S_WINDPUMP) e->blades = cw_node_get(e->building[st], "Blades");
  }
  t3_release(plot);
  e->coins = mesh_node(g, "Coins", V.coin_geo, V.coin_mat, true, true);
  /* pools */
  for (int f = 0; f < VW_FIELDS; f++)
    for (int i = 0; i < VW_FIELD_VINES; i++) piece_init(&e->vine[f][i], group(g, "VineSlot"));
  for (int c = 0; c < 2; c++)
    for (int i = 0; i < 9; i++) piece_init(&e->grape[c][i], mesh_node(g, "Grape", V.grape_geo, V.grape_mat[c], true, false));
  for (int k = 0; k < VW_WINES; k++)
    for (int i = 0; i < 9; i++) piece_init(&e->wine[k][i], mesh_node(g, "Bottle", V.bottle_geo, V.bottle_mat[k], true, false));
  for (int i = 0; i < 7; i++) piece_init(&e->worker[i], mesh_node(g, i == 6 ? "Foreman" : "Worker", i == 6 ? V.foreman_geo : V.pawn_geo, i == 6 ? V.foreman_mat[seat] : V.pawn_mat[seat], true, false));
  for (int i = 0; i < HAND_SHOWN; i++) piece_init(&e->card[i], card(g, "Card", LY_CARD_W, LY_CARD_H, FACE_VINE, -1, CARD_PX));
  float disc[] = { 0, 0, 0.5f, 0, 0.52f, 0.06f, 0.5f, 0.16f, 0, 0.16f };
  t3_geometry *dg = lathe(disc, 5, 24);
  piece_init(&e->dawn, mesh_node(g, "DawnMarker", dg, V.foreman_mat[seat], true, false));
  t3_release(dg);
}

void view_start(const mg_game *g) {
  V.attract = false;
  clear_estates();
  V.players = g->players;
  V.lay = g->lay;
  frame_camera(&V.lay);
  if (!V.soil_mat) {
    t3_texture *soil = texture("textures/soil.png");
    soil->wrap_s = soil->wrap_t = T3_REPEAT;
    V.soil_mat = physical(0xffffff, 0.97f, 0);
    t3_material_set_map(V.soil_mat, soil);
  }
  for (int i = 0; i < g->players; i++) make_estate(i);
  for (int i = 0; i < TRAY; i++) { V.tray[i].key = 0; V.tray[i].face = -1; set_visible(V.tray[i].node, false); }
  V.have_seen = false;
  V.warm = 40;
  V.ev_seen = g->ev_next;
  memset(V.pop, 0, sizeof V.pop);
  for (int i = 0; i < BK_MAX_SEATS; i++) V.seat_glow[i] = 0;
  V.season = V.season_to = (float)g->shown.season;
}

/* ── following the table ────────────────────────────────────────────── */

static float dist2d(t3_vec3 a, t3_vec3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }

static void move_to(piece *p, t3_vec3 to) {
  if (dist2d(p->to, to) < 0.01f && fabsf(p->to.y - to.y) < 0.01f) return;
  p->from = p->pos;
  p->to = to;
  p->t = 0;
  p->dur = (int)clampf(14 + dist2d(p->from, p->to) * 1.2f, 14, 48);
  p->moving = true;
}

/* pieces take the places wanted: one with the same key stays (moving if its place moved), new ones come from
 * `spawn` (or grow where they land when grow is set), pieces no longer wanted go to `gone` and hide (or shrink) */
static void follow(piece *pc, int n, const want *w, int nw, t3_vec3 spawn, t3_vec3 gone, bool grow, bool cards) {
  if (nw > n) nw = n;
  bool used[64] = { 0 }, done[64] = { 0 };
  for (int k = 0; k < nw; k++)
    for (int i = 0; i < n; i++)
      if (!used[i] && pc[i].key && pc[i].key == w[k].key) {
        used[i] = done[k] = true;
        move_to(&pc[i], w[k].p);
        pc[i].scale_to = 1;
        break;
      }
  for (int i = 0; i < n; i++)
    if (!used[i] && pc[i].key) { /* leaving */
      pc[i].key = 0;
      if (grow) pc[i].scale_to = 0;
      else move_to(&pc[i], gone), pc[i].scale_to = 0;
    }
  for (int k = 0; k < nw; k++) {
    if (done[k]) continue;
    int best = -1;
    for (int i = 0; i < n && best < 0; i++) if (!used[i] && !pc[i].key && pc[i].scale < 0.05f) best = i;
    for (int i = 0; i < n && best < 0; i++) if (!used[i] && !pc[i].key) best = i;
    if (best < 0) continue;
    piece *p = &pc[best];
    used[best] = true;
    p->key = w[k].key;
    if (cards && p->face != w[k].face) { bk_card_set_front(p->node, w[k].face); p->face = w[k].face; }
    if (grow) {
      p->pos = p->prev = p->from = p->to = w[k].p;
      p->moving = false;
      p->scale = p->scale_prev = 0;
    } else {
      p->pos = p->prev = spawn;
      p->scale = p->scale_prev = 1;
      move_to(p, w[k].p);
    }
    p->scale_to = 1;
    set_visible(p->node, true);
  }
}

static void popup_add(t3_vec3 at, const char *text, uint32_t colour) {
  for (int tries = 0; tries < 4; tries++) {
    bool taken = false;
    for (int i = 0; i < POPUPS; i++)
      if (V.pop[i].age < V.pop[i].life && fabsf(V.pop[i].at.x - at.x) < 0.8f && fabsf(V.pop[i].at.z - at.z) < 0.8f) taken = true;
    if (!taken) break;
    at.x += 1.3f;
  }
  for (int i = 0; i < POPUPS; i++)
    if (V.pop[i].age >= V.pop[i].life) {
      V.pop[i] = (popup){ at, "", colour, 0, 70 };
      snprintf(V.pop[i].text, sizeof V.pop[i].text, "%s", text);
      return;
    }
}

static void follow_estate(const vw_state *s, int seat) {
  estate *e = &V.e[seat];
  const vw_player *pl = &s->p[seat];
  want w[64];
  /* vines: a slot each, the model rebuilt for its kind */
  for (int f = 0; f < VW_FIELDS; f++) {
    int n = 0;
    for (int i = 0; i < pl->field_n[f]; i++) w[n] = (want){ key3(f, i, pl->field[f][i] + 1), at2(ly_vine(&V.lay, seat, f, i, pl->field_n[f]), EST_TOP + 0.1f), 0 }, n++;
    for (int i = 0; i < VW_FIELD_VINES; i++) { /* a slot whose kind changed: its model is made again */
      piece *p = &e->vine[f][i];
      bool keep = false;
      for (int k = 0; k < n; k++) keep |= p->key == w[k].key;
      if (!keep && p->key) { p->key = 0; p->scale_to = 0; }
    }
    for (int k = 0; k < n; k++) {
      int slot = -1;
      for (int i = 0; i < VW_FIELD_VINES; i++) if (e->vine[f][i].key == w[k].key) slot = i;
      if (slot >= 0) { move_to(&e->vine[f][slot], w[k].p); continue; }
      for (int i = 0; i < VW_FIELD_VINES && slot < 0; i++) if (!e->vine[f][i].key && e->vine[f][i].scale < 0.05f) slot = i;
      if (slot < 0) continue;
      piece *p = &e->vine[f][slot];
      cw_node old = cw_node_get(p->node, "Vine");
      if (cw_node_valid(old)) cw_node_free(old);
      make_vine(p->node, (int)(w[k].key & 0xff) - 1);
      p->key = w[k].key;
      p->pos = p->prev = p->to = p->from = w[k].p;
      p->scale = p->scale_prev = 0;
      p->scale_to = 1;
      set_visible(p->node, true);
    }
  }
  /* grapes and wines by value */
  for (int c = 0; c < 2; c++) {
    uint16_t m = c ? pl->white : pl->red;
    int n = 0;
    for (int v = 1; v <= 9; v++) if ((m >> v) & 1u) w[n] = (want){ key3(c, v, 0), at2(ly_grape(&V.lay, seat, c, n), EST_TOP + 0.4f), 0 }, n++;
    follow(e->grape[c], 9, w, n, v3(0, 0, 0), v3(0, 0, 0), true, false);
  }
  for (int k = 0; k < VW_WINES; k++) {
    int n = 0;
    for (int v = 1; v <= 9; v++) if ((pl->wine[k] >> v) & 1u) w[n] = (want){ key3(k, v, 0), at2(ly_wine(&V.lay, seat, k, n), EST_TOP + 0.1f), 0 }, n++;
    follow(e->wine[k], 9, w, n, v3(0, 0, 0), v3(0, 0, 0), true, false);
  }
  /* workers: home, or out on the board */
  {
    int n = 0, total = pl->workers + pl->temp, out = 0;
    t3_vec3 outp[8];
    for (int a = 0; a < VW_BOARD_ACTIONS; a++)
      for (int b = 0; b < 2; b++)
        if (s->spot[a][b] && (s->spot[a][b] & 0x7f) == seat + 1 && !(s->spot[a][b] & 0x80) && out < 8) outp[out++] = at2(ly_spot(a, b), BOARD_TOP + 0.02f);
    for (int k = 0; k < s->jobs[seat] && out < 8; k++) {
      ly_point p = ly_spot(A_JOBS, 0);
      outp[out++] = v3(p.x + 0.35f * (float)(k % 3) - 0.35f + (float)seat * 0.12f, BOARD_TOP + 0.02f, p.z + 0.3f * (float)(seat % 2) - 0.15f);
    }
    if ((s->plough >> seat) & 1u && out < 8) { ly_point p = ly_struct(&V.lay, seat, S_PLOUGH); outp[out++] = v3(p.x + 0.7f, EST_TOP, p.z + 0.45f); }
    for (int k = 0; k < out && n < 6; k++) w[n] = (want){ key3(1, (int)(outp[k].x * 10 + 500) & 0xff, (int)(outp[k].z * 10 + 500) & 0xff) ^ (uint32_t)k << 24, outp[k], 0 }, n++;
    for (int k = out; k < total && n < 6; k++) w[n] = (want){ key3(2, k, 0), at2(ly_worker(&V.lay, seat, k), EST_TOP), 0 }, n++;
    follow(e->worker, 6, w, n, at2(ly_worker(&V.lay, seat, 0), EST_TOP), at2(ly_worker(&V.lay, seat, 4), EST_TOP), false, false);
    /* the foreman */
    ly_point fp = ly_worker(&V.lay, seat, 5);
    t3_vec3 to = at2(fp, EST_TOP);
    for (int a = 0; a < VW_BOARD_ACTIONS; a++) {
      for (int b = 0; b < 2; b++)
        if (s->spot[a][b] == (uint8_t)((seat + 1) | 0x80)) to = at2(ly_spot(a, b), BOARD_TOP + 0.02f);
      if ((s->beside[a] >> seat) & 1u) { ly_point p = ly_spot(a, 2); to = v3(p.x + 0.25f * (float)(seat % 2), BOARD_TOP + 0.02f, p.z + 0.3f * (float)(seat / 2) - 0.15f); }
    }
    if (pl->foreman_used && s->jobs[seat] > 0 && dist2d(to, at2(fp, EST_TOP)) < 0.01f) { ly_point p = ly_spot(A_JOBS, 2); to = v3(p.x, BOARD_TOP + 0.02f, p.z + 0.3f * (float)seat - 0.45f); }
    piece *f = &e->worker[6];
    if (!f->key) { f->key = 1; f->pos = f->prev = f->to = to; f->scale = f->scale_prev = f->scale_to = 1; set_visible(f->node, true); }
    else move_to(f, to);
  }
  /* the hand, face up */
  {
    mg_card h[MG_HAND];
    int n = mg_hand(pl, h), shown = n < HAND_SHOWN ? n : HAND_SHOWN, count[3][VW_VISITORS] = { { 0 } };
    for (int i = 0; i < shown; i++) {
      int copy = count[h[i].cls][h[i].kind]++;
      ly_point p = ly_card(&V.lay, seat, i, shown);
      w[i] = (want){ key3(h[i].cls, h[i].kind, copy), v3(p.x, EST_TOP + 0.04f + 0.012f * (float)i, p.z), hand_face(h[i]) };
    }
    follow(e->card, HAND_SHOWN, w, shown, at2(ly_deck(D_VINE), BOARD_TOP + 0.5f), at2(ly_pass(), BOARD_TOP + 0.5f), false, true);
    /* new cards fly in from their own deck */
    for (int i = 0; i < HAND_SHOWN; i++) {
      piece *p = &e->card[i];
      if (p->key && p->moving && p->t == 0 && dist2d(p->from, at2(ly_deck(D_VINE), 0)) < 0.01f) {
        int cls = (int)(p->key >> 16 & 0xff), kind = (int)(p->key >> 8 & 0xff);
        int d = cls == 0 ? D_VINE : cls == 1 ? D_ORDER : kind < VW_SUMMER_VIS ? D_SUMMER : D_WINTER;
        p->from = p->pos = p->prev = at2(ly_deck(d), BOARD_TOP + 0.5f);
      }
    }
  }
  /* the dawn marker */
  {
    piece *d = &e->dawn;
    if (pl->dawn != VW_NONE) {
      ly_point p = ly_dawn(pl->dawn);
      t3_vec3 to = v3(p.x, BOARD_TOP + 0.05f, p.z + 0.95f);
      if (!d->key) { d->key = 1; d->pos = d->prev = at2(ly_worker(&V.lay, seat, 5), EST_TOP); d->scale = d->scale_prev = 1; set_visible(d->node, true); }
      d->scale_to = 1;
      move_to(d, to);
    } else if (d->key) { d->key = 0; d->scale_to = 0; }
  }
}

/* the tray: the options of the visitor being played, or the wines that can be made */
static void follow_tray(const mg_game *g) {
  const vw_state *s = &g->shown;
  want w[TRAY];
  int n = 0, op = vw_task_op(s);
  bool busy = mg_busy(g);
  if (!busy && op == O_OPTION) {
    for (int o = 0; o < vw_visitor[s->vis].noptions; o++) {
      ly_point p = ly_tray(o, vw_visitor[s->vis].noptions);
      w[n] = (want){ key3(9, s->vis, o), at2(p, BOARD_TOP + 0.9f), FACE_OPT + s->vis * 2 + o }, n++;
    }
  } else if (!busy && op == O_MAKE) {
    bk_move r[BK_MAX_MOVES];
    int k = mg_recipes(s, r, BK_MAX_MOVES);
    for (int i = 0; i < k && n < TRAY; i++) {
      ly_point p = ly_tray(i, k);
      int v = vw_wine_value(s, s->actor, vw_ma(r[i]), vw_mb(r[i]), vw_mc(r[i]), vw_md(r[i]));
      w[n] = (want){ key3(10 + vw_ma(r[i]), vw_mb(r[i]) * 10 + vw_mc(r[i]), vw_md(r[i])), at2(p, BOARD_TOP + 0.9f), FACE_RECIPE + vw_ma(r[i]) * 10 + v }, n++;
    }
  }
  follow(V.tray, TRAY, w, n, at2(ly_pass(), BOARD_TOP + 0.5f), at2(ly_pass(), BOARD_TOP), true, true);
  /* the visitor card itself, above its options */
  bool show = !busy && op == O_OPTION;
  set_visible(V.vis_card, show);
  if (show) {
    bk_card_set_front(V.vis_card, FACE_VIS + s->vis);
    cw_node3d_set_position(V.vis_card, v3(0, BOARD_TOP + 0.9f, -5.8f));
  }
}

static void diff(const vw_state *a, const vw_state *b) {
  for (int i = 0; i < b->players; i++) {
    int dv = b->p[i].vp - a->p[i].vp, dc = b->p[i].coins - a->p[i].coins;
    char buf[24];
    ly_point pp = ly_plate(&V.lay, i);
    if (dv) {
      snprintf(buf, sizeof buf, "%+d point%s", dv, dv == 1 || dv == -1 ? "" : "s");
      popup_add(v3(pp.x + 7.0f, 0.8f, pp.z - 0.6f), buf, 0xffd27aff);
      if (dv > 0) play(V.snd_chime, 0.45f, 1.0f + 0.04f * (float)(dv > 6 ? 6 : dv));
    }
    if (dc) {
      snprintf(buf, sizeof buf, "%+d", dc);
      ly_point cp = ly_coins(&V.lay, i);
      popup_add(v3(cp.x, 0.8f, cp.z - 0.4f), buf, dc > 0 ? 0xfff0b0ff : 0xffa080ff);
      play(V.snd_coin, 0.35f, dc > 0 ? 1.0f : 0.85f);
    }
    int wa = 0, wb = 0;
    for (int k = 0; k < VW_WINES; k++) wa += __builtin_popcount(a->p[i].wine[k]), wb += __builtin_popcount(b->p[i].wine[k]);
    if (wb > wa) play(V.snd_pour, 0.4f, 1.0f);
    if (vw_hand(&b->p[i]) != vw_hand(&a->p[i])) play(V.snd_card, 0.3f, 1.0f);
  }
}

static void tick_piece(piece *p) {
  p->prev = p->pos;
  p->scale_prev = p->scale;
  p->scale += (p->scale_to - p->scale) * 0.14f;
  if (fabsf(p->scale - p->scale_to) < 0.01f) p->scale = p->scale_to;
  if (p->scale <= 0.001f && p->scale_to == 0 && !p->key) set_visible(p->node, false);
  if (!p->moving) return;
  p->t++;
  float u = (float)p->t / (float)p->dur, e = ease(u);
  float d = dist2d(p->from, p->to);
  float arc = sinf(3.14159f * clampf(u, 0, 1)) * (0.25f + d * 0.06f);
  p->pos = v3(lerpf(p->from.x, p->to.x, e), lerpf(p->from.y, p->to.y, e) + arc, lerpf(p->from.z, p->to.z, e));
  if (p->t >= p->dur) {
    p->pos = p->to;
    p->moving = false;
    if (p->key && d > .5f) bk_mark_add(&V.accents, BK_LEAF, p->to);
    if (!p->key && p->scale_to == 0) { p->scale = 0; set_visible(p->node, false); }
  }
}

void view_tick(const mg_game *g) {
  V.ticks++;
  const vw_state *s = &g->shown;
  if (!V.have_seen || vw_hash(s) != vw_hash(&V.seen)) {
    if (V.have_seen) diff(&V.seen, s);
    for (int i = 0; i < s->players; i++) follow_estate(s, i);
    V.seen = *s;
    V.have_seen = true;
  }
  follow_tray(g);
  for (; V.ev_seen < g->ev_next; V.ev_seen++) {
    const mg_event *e = &g->ev[V.ev_seen % MG_EVENTS];
    if (e->kind == EV_TURN) play(V.snd_turn, 0.3f, 1.0f);
    else if (e->kind == EV_OVER) play(V.snd_chime, 0.6f, 0.75f);
    else if (e->kind == EV_MOVE && (vw_mt(e->move) == M_PLACE || vw_mt(e->move) == M_WAKE)) play(V.snd_knock, 0.5f, 0.85f);
  }
  for (int i = 0; i < POPUPS; i++) if (V.pop[i].age < V.pop[i].life) V.pop[i].age++;
  for (int i = 0; i < s->players; i++) {
    estate *e = &V.e[i];
    for (int f = 0; f < VW_FIELDS; f++) for (int k = 0; k < VW_FIELD_VINES; k++) tick_piece(&e->vine[f][k]);
    for (int c = 0; c < 2; c++) for (int k = 0; k < 9; k++) tick_piece(&e->grape[c][k]);
    for (int c = 0; c < VW_WINES; c++) for (int k = 0; k < 9; k++) tick_piece(&e->wine[c][k]);
    for (int k = 0; k < 7; k++) tick_piece(&e->worker[k]);
    for (int k = 0; k < HAND_SHOWN; k++) tick_piece(&e->card[k]);
    tick_piece(&e->dawn);
    for (int st = 0; st < VW_STRUCTS; st++) {
      float want_b = (s->p[i].structs >> st) & 1u ? 1.0f : 0.0f;
      e->built[st] += (want_b - e->built[st]) * 0.12f;
    }
    bool mine = g->turn == i && !g->over;
    V.seat_glow[i] += ((mine ? 1.0f : 0.0f) - V.seat_glow[i]) * 0.1f;
  }
  for (int k = 0; k < TRAY; k++) tick_piece(&V.tray[k]);
  V.season_to = (float)s->season;
  if (V.season_to < V.season - 1.5f) V.season -= 4; /* winter to spring: round the circle forward */
  V.season += (V.season_to - V.season) * 0.04f;
}

int view_season(void) { return (int)floorf(V.season + 0.5f) & 3; }

static void draw_piece(const piece *p, float alpha, float scale_mul) {
  if (!p->key && p->scale <= 0.001f) return;
  t3_vec3 q = v3(lerpf(p->prev.x, p->pos.x, alpha), lerpf(p->prev.y, p->pos.y, alpha), lerpf(p->prev.z, p->pos.z, alpha));
  float sc = lerpf(p->scale_prev, p->scale, alpha) * scale_mul;
  cw_node3d_set_position(p->node, q);
  cw_node3d_set_scale(p->node, v3(sc < 0.001f ? 0.001f : sc, sc < 0.001f ? 0.001f : sc, sc < 0.001f ? 0.001f : sc));
}

/* the season's look: light, leaves, fruit and soil */
static void season_look(void) {
  float s = V.season;
  while (s < 0) s += 4;
  int a = (int)floorf(s) & 3, b = (a + 1) & 3;
  float t = s - floorf(s);
  static const float SUN[4][4] = { { 1.0f, 0.95f, 0.86f, 2.3f }, { 1.0f, 0.93f, 0.76f, 2.6f }, { 1.0f, 0.74f, 0.48f, 2.1f }, { 0.78f, 0.86f, 1.0f, 1.7f } };
  static const float LEAF[4][3] = { { 0.55f, 0.8f, 0.35f }, { 0.3f, 0.56f, 0.2f }, { 0.85f, 0.55f, 0.15f }, { 0.42f, 0.24f, 0.12f } };
  static const float SOIL[4][3] = { { 0.85f, 0.8f, 0.75f }, { 0.95f, 0.88f, 0.78f }, { 0.9f, 0.78f, 0.66f }, { 0.95f, 0.98f, 1.05f } };
  static const float RED[4][3] = { { 0.4f, 0.55f, 0.2f }, { 0.56f, 0.17f, 0.44f }, { 0.52f, 0.13f, 0.4f }, { 0.52f, 0.13f, 0.4f } }; /* red grapes turn purple in summer */
  static const float WHITE[4][3] = { { 0.45f, 0.6f, 0.22f }, { 0.4f, 0.58f, 0.2f }, { 0.75f, 0.75f, 0.3f }, { 0.75f, 0.75f, 0.3f } };
  float c[4];
  for (int i = 0; i < 4; i++) c[i] = lerpf(SUN[a][i], SUN[b][i], t);
  cw_node_set(V.sun, "color", cw_val_color(c[0], c[1], c[2], 1));
  cw_node_set(V.sun, "energy", cw_val_float(c[3]));
  set_color(V.leaf, lin((int)(255 * lerpf(LEAF[a][0], LEAF[b][0], t))), lin((int)(255 * lerpf(LEAF[a][1], LEAF[b][1], t))), lin((int)(255 * lerpf(LEAF[a][2], LEAF[b][2], t))));
  if (V.soil_mat) set_color(V.soil_mat, lerpf(SOIL[a][0], SOIL[b][0], t), lerpf(SOIL[a][1], SOIL[b][1], t), lerpf(SOIL[a][2], SOIL[b][2], t));
  set_color(V.bunch[0], lin((int)(255 * lerpf(RED[a][0], RED[b][0], t))), lin((int)(255 * lerpf(RED[a][1], RED[b][1], t))), lin((int)(255 * lerpf(RED[a][2], RED[b][2], t))));
  set_color(V.bunch[1], lin((int)(255 * lerpf(WHITE[a][0], WHITE[b][0], t))), lin((int)(255 * lerpf(WHITE[a][1], WHITE[b][1], t))), lin((int)(255 * lerpf(WHITE[a][2], WHITE[b][2], t))));
}

/* leaves and fruit by season: the leaves' size (0 bare), the bunches' size (0 none) */
static void season_growth(float *leaf, float *fruit) {
  float s = V.season;
  while (s < 0) s += 4;
  static const float L[5] = { 0.6f, 1.0f, 0.95f, 0.45f, 0.6f }, F[5] = { 0.0f, 0.65f, 1.0f, 0.0f, 0.0f };
  int a = (int)floorf(s);
  float t = s - (float)a;
  if (a > 3) a = 3;
  *leaf = lerpf(L[a], L[a + 1], t);
  *fruit = lerpf(F[a], F[a + 1], t);
}

static void ghosts(const mg_game *g) {
  bk_move m = mg_preview(g);
  bool person = !mg_seat_is_cpu(g, g->turn);
  set_visible(V.ghost_pawn, false);
  set_visible(V.ghost_vine, false);
  set_visible(V.ghost_card, false);
  const vw_state *s = &g->shown;
  if (g->mode == UI_PLACE && !mg_busy(g) && person) { /* the held vine card lifts over its place */
    const mg_target *t = mg_cursor_target(g);
    if (t && t->kind == TG_MOVE) {
      cw_node old = cw_node_get(V.ghost_vine, "Vine");
      (void)old;
      cw_node3d_set_position(V.ghost_vine, at2(t->at, EST_TOP + 0.1f));
      cw_node3d_set_scale(V.ghost_vine, v3(2.1f, 2.1f, 2.1f));
      set_visible(V.ghost_vine, true);
    }
    return;
  }
  if (m == BK_MOVE_NONE || !person) return;
  switch (vw_mt(m)) {
  case M_PLACE: {
    float y;
    ly_point p = mg_move_spot(g, s, m, &y);
    if (vw_mc(m)) {
      int a = vw_ma(m), b = vw_mb(m);
      if (b < 2) p = ly_spot(a, b);
    }
    cw_node3d_set_position(V.ghost_pawn, at2(p, BOARD_TOP + 0.03f));
    set_visible(V.ghost_pawn, true);
    break;
  }
  default: break;
  }
}

void view_frame(const mg_game *g, float alpha) {
  const vw_state *s = &g->shown;
  season_look();
  float leaf, fruit;
  season_growth(&leaf, &fruit);
  for (int i = 0; i < s->players; i++) {
    estate *e = &V.e[i];
    const vw_player *pl = &s->p[i];
    for (int f = 0; f < VW_FIELDS; f++) {
      for (int k = 0; k < VW_FIELD_VINES; k++) {
        piece *p = &e->vine[f][k];
        draw_piece(p, alpha, 2.1f * e->s);
        cw_node v = cw_node_get(p->node, "Vine");
        if (!cw_node_valid(v)) continue;
        /* leaves and bunches by the season; a harvested field keeps no fruit */
        bool picked = (pl->harvested >> f) & 1u;
        for (int c = 0; c < cw_node_child_count(v); c++) {
          cw_node ch = cw_node_child(v, c);
          const char *nm = cw_node_name(ch);
          if (!strcmp(nm, "Leaf")) { float l = leaf < 0.02f ? 0.001f : leaf; cw_node3d_set_scale(ch, v3(l, 0.7f * l, l)); }
          else if (!strcmp(nm, "Bunch")) { float fr = picked || fruit < 0.02f ? 0.001f : fruit; cw_node3d_set_scale(ch, v3(fr, fr * 1.4f, fr)); }
        }
      }
      bool trellis = (pl->structs >> S_TRELLIS) & 1u;
      for (int k = 0; k < 2; k++) set_visible(e->post[f][k], trellis && pl->field_n[f] > 0);
      set_visible(e->wire[f], trellis && pl->field_n[f] > 0);
      bool sold = (pl->sold >> f) & 1u;
      set_visible(e->soil[f], !sold);
    }
    set_visible(e->water, (pl->structs >> S_CHANNEL) & 1u);
    for (int c = 0; c < 2; c++) for (int k = 0; k < 9; k++) draw_piece(&e->grape[c][k], alpha, e->s);
    for (int c = 0; c < VW_WINES; c++) for (int k = 0; k < 9; k++) draw_piece(&e->wine[c][k], alpha, e->s);
    for (int k = 0; k < 7; k++) draw_piece(&e->worker[k], alpha, 1.0f);
    {
      int hn = vw_hand(pl);
      float hs = ly_card_scale(hn < HAND_SHOWN ? hn : HAND_SHOWN);
      for (int k = 0; k < HAND_SHOWN; k++) draw_piece(&e->card[k], alpha, hs * e->s);
    }
    draw_piece(&e->dawn, alpha, 1.0f);
    for (int st = 0; st < VW_STRUCTS; st++) {
      float b = e->built[st];
      set_visible(e->building[st], b > 0.02f);
      set_visible(e->ghostb[st], b < 0.98f);
      if (b > 0.02f) cw_node3d_set_scale(e->building[st], v3(1.25f * b * e->s, 1.25f * b * e->s, 1.25f * b * e->s));
    }
    if (cw_node_valid(e->blades)) cw_node3d_set_rotation(e->blades, v3(0, 0, (float)V.ticks * 0.03f + (float)i));
    ly_point c = ly_coins(&V.lay, i);
    float hgt = 0.06f * fminf(fmaxf((float)pl->coins, 0.3f), 24.0f);
    cw_node3d_set_scale(e->coins, v3(e->s, hgt, e->s));
    cw_node3d_set_position(e->coins, v3(c.x, EST_TOP + hgt * 0.5f, c.z));
    set_visible(e->coins, pl->coins > 0);
    t3_object *o = cw_node3d_object(e->glow);
    if (o && o->child_count) {
      t3_mesh *mm = (t3_mesh *)o->children[0];
      t3_material *mt = mm->material_count ? mm->materials[0] : NULL;
      float k = 1.4f * V.seat_glow[i];
      if (mt && fabsf(mt->emissive_intensity - k) > 0.002f) { mt->emissive_intensity = k; mt->version++; }
    }
  }
  for (int k = 0; k < TRAY; k++) draw_piece(&V.tray[k], alpha, 1.0f);
  /* the decks: a stack as thick as the cards left */
  int left[VW_DECKS] = { 0 };
  for (int k = 0; k < VW_VINES; k++) left[D_VINE] += s->vine_deck[k];
  for (int k = 0; k < VW_ORDERS; k++) left[D_ORDER] += s->order_deck[k];
  for (int k = 0; k < VW_VISITORS; k++) if ((s->vis_deck >> k) & 1u) left[k < VW_SUMMER_VIS ? D_SUMMER : D_WINTER]++;
  for (int d = 0; d < VW_DECKS; d++) {
    cw_node3d_set_position(V.deck[d], at2(ly_deck(d), BOARD_TOP + 0.04f + 0.012f * (float)left[d]));
    set_visible(V.deck[d], left[d] > 0);
  }
  ghosts(g);
  if (V.warm > 0) { /* drawn once under the table so every draw state is made before play */
    V.warm--;
    set_visible(V.ghost_pawn, true);
    cw_node3d_set_position(V.ghost_pawn, v3(0, -3, 0));
    set_visible(V.ghost_vine, true);
    cw_node3d_set_position(V.ghost_vine, v3(2, -3, 0));
    set_visible(V.ghost_card, true);
    cw_node3d_set_position(V.ghost_card, v3(4, -3, 0));
    for (int c = 0; c < 2 && s->players; c++) { piece *p = &V.e[0].grape[c][8]; if (!p->key) { set_visible(p->node, true); cw_node3d_set_position(p->node, v3(6 + c, -3, 0)); } }
    for (int k = 0; k < VW_WINES && s->players; k++) { piece *p = &V.e[0].wine[k][8]; if (!p->key) { set_visible(p->node, true); cw_node3d_set_position(p->node, v3(8 + k, -3, 0)); } }
    set_visible(V.tray[TRAY - 1].node, true);
    cw_node3d_set_position(V.tray[TRAY - 1].node, v3(12, -3, 0));
    set_visible(V.vis_card, true);
    cw_node3d_set_position(V.vis_card, v3(16, -3, 0));
    for (int i = 0; i < s->players; i++)
      for (int st = 0; st < VW_STRUCTS; st++) { set_visible(V.e[i].building[st], true); if (V.e[i].built[st] < 0.02f) cw_node3d_set_scale(V.e[i].building[st], v3(0.01f, 0.01f, 0.01f)); }
  }
}

/* ── the HUD ───────────────────────────────────────────────────────── */

static cw_rect view_rect(void) { cw_vec2 sz = cw_r2d_canvas_size(); return (cw_rect){ 0, 0, sz.x, sz.y }; }
static cw_vec2 project(t3_vec3 p) { return cw_camera3d_world_to_screen(V.camera, view_rect(), p, NULL); }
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
  put_text(s, at, (cw_text_style){ .size = size, .color = c, .align = align, .outline_width = size * 0.1f, .outline_color = cw_rgba(0.04f, 0.03f, 0.05f, 0.9f) });
}
static float text_w(const char *s, float size) { cw_text_style st = { .size = floor_size(size) }; return cw_font_measure(cw_ui_font_sans(), s, &st).width; }

static void panel(cw_rect r, float u) {
  r = (cw_rect){ floorf(r.x) + 0.5f, floorf(r.y) + 0.5f, floorf(r.w), floorf(r.h) };
  cw_r2d_round_rect((cw_rect){ r.x + 5 * u, r.y + 7 * u, r.w, r.h }, 16 * u, 8, cw_rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 16 * u, 8, cw_rgba(0.98f, 0.94f, 0.86f, 0.97f));
  cw_r2d_round_rect_lines(r, 16 * u, 3 * u, 8, cw_rgba(0.48f, 0.12f, 0.2f, 1));
}

/* a number on a dark round badge over a piece */
static void badge(cw_vec2 q, const char *n, float u, cw_color bg, cw_color ink) {
  float w = text_w(n, 20 * u) + 12 * u;
  if (w < 26 * u) w = 26 * u;
  cw_r2d_round_rect((cw_rect){ q.x - w * 0.5f, q.y - 13 * u, w, 26 * u }, 13 * u, 6, bg);
  put_text(n, (cw_vec2){ q.x, q.y - 12 * u }, (cw_text_style){ .size = 20 * u, .color = ink, .align = CW_ALIGN_CENTER });
}

static const char *const HELP[] = {
  "Each year runs spring, summer, fall and winter. In spring pick a row of the dawn track: an early row plays first, a "
  "late one brings a better gift.",
  "Summer and winter: in dawn order, send one worker at a time to an action of the season, or pass. Each action has "
  "room for one (two with three or four players; the starred place adds a bonus). Your foreman fits anywhere, even a full action.",
  "Plant vine cards in your fields, harvest them into grapes, make wine in your cellar, then fill a wine order (you pick "
  "which wines go to it) for points and steady income. Visitors from your hand help along the way. In fall, draw a visitor.",
  "At the year's end grapes and wines age by one and steady income pays out. The year someone reaches 20 points is "
  "the last: most points wins. Every hand lies face up on the table.",
};

static void draw_help(cw_vec2 sz, bool prompt) {
  float u = sz.y / 720.0f;
  cw_rect r = { sz.x * 0.5f - 440 * u, sz.y * 0.5f - 310 * u, 880 * u, 620 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.5f, 0.12f, 0.2f, 1);
  put_text("How to play", (cw_vec2){ r.x + r.w * 0.5f, r.y + 22 * u }, (cw_text_style){ .size = 38 * u, .color = gold, .align = CW_ALIGN_CENTER });
  float y = r.y + 82 * u;
  for (int i = 0; i < 4; i++) {
    cw_text_style hs = { .size = 20 * u, .color = ink, .wrap_width = r.w - 80 * u, .line_spacing = 1.1f };
    put_text(HELP[i], (cw_vec2){ r.x + 40 * u, y }, hs);
    hs.size = floor_size(hs.size);
    y += cw_font_measure(cw_ui_font_sans(), HELP[i], &hs).height + 22 * u;
  }
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{choose} play    {how_to_play} this card any time    {look} look closer", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink, CW_ALIGN_CENTER);
}

static void draw_results(const mg_game *g, cw_vec2 sz) {
  float u = sz.y / 720.0f;
  const vw_state *s = mg_state(g);
  cw_rect r = { sz.x * 0.5f - 380 * u, sz.y * 0.5f - 210 * u, 760 * u, 420 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.5f, 0.12f, 0.2f, 1), soft = cw_rgba(0.42f, 0.33f, 0.25f, 1);
  unsigned w = vw_winners(s);
  int nw = 0, last = 0;
  for (int i = 0; i < s->players; i++) if (w >> i & 1) nw++, last = i;
  char line[96];
  if (nw == 1) snprintf(line, sizeof line, "%s's wine wins the year", mg_seat_name(last));
  else snprintf(line, sizeof line, "A shared win");
  put_text(line, (cw_vec2){ r.x + r.w * 0.5f, r.y + 24 * u }, (cw_text_style){ .size = 36 * u, .color = gold, .align = CW_ALIGN_CENTER });
  int order[BK_MAX_SEATS];
  for (int i = 0; i < s->players; i++) order[i] = i;
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++)
      if (s->p[order[j]].vp > s->p[order[i]].vp || (s->p[order[j]].vp == s->p[order[i]].vp && s->p[order[j]].coins > s->p[order[i]].coins)) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  static const char *const HEAD[3] = { "coins", "wine", "points" };
  const float colx[3] = { r.x + r.w - 300 * u, r.x + r.w - 190 * u, r.x + r.w - 70 * u };
  float y = r.y + 110 * u;
  for (int k = 0; k < 3; k++) put_text(HEAD[k], (cw_vec2){ colx[k], y - 32 * u }, (cw_text_style){ .size = 18 * u, .color = soft, .align = CW_ALIGN_CENTER });
  for (int k = 0; k < s->players; k++) {
    int i = order[k];
    const vw_player *pl = &s->p[i];
    cw_r2d_circle((cw_vec2){ r.x + 50 * u, y + 16 * u }, 11 * u, 20, bk_seat_color(i));
    snprintf(line, sizeof line, "%s%s", mg_seat_name(i), mg_seat_is_cpu(g, i) ? " (computer)" : "");
    put_text(line, (cw_vec2){ r.x + 72 * u, y }, (cw_text_style){ .size = 25 * u, .color = ink });
    snprintf(line, sizeof line, "%d", pl->coins);
    put_text(line, (cw_vec2){ colx[0], y + 2 * u }, (cw_text_style){ .size = 22 * u, .color = ink, .align = CW_ALIGN_CENTER });
    snprintf(line, sizeof line, "%d", vw_wine_total(pl));
    put_text(line, (cw_vec2){ colx[1], y + 2 * u }, (cw_text_style){ .size = 22 * u, .color = ink, .align = CW_ALIGN_CENTER });
    snprintf(line, sizeof line, "%d", pl->vp);
    put_text(line, (cw_vec2){ colx[2], y - 2 * u }, (cw_text_style){ .size = 30 * u, .color = gold, .align = CW_ALIGN_CENTER });
    y += 54 * u;
  }
  bk_prompt_plain(cw_ui_font_sans(), "{choose} play again    {back} title", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink, CW_ALIGN_CENTER);
}

static const char *const STEP_PROMPT[VW_OPS] = {
  [O_PICK_DECK] = "draw a visitor: choose its deck", [O_PLANT] = "plant a vine: its card, then a field", [O_PLANT_FREE] = "plant a vine: its card, then a field",
  [O_BUILD] = "build a structure", [O_HARVEST] = "harvest a field", [O_MAKE] = "make wine", [O_FILL] = "fill a wine order",
  [O_SELL] = "sell grapes, or sell or buy back a field", [O_SELL_GRAPES] = "sell grapes", [O_UPROOT] = "uproot a vine",
  [O_DISC_WINE] = "pour out a wine", [O_DISC_VINE] = "give up a vine card", [O_DISC_ORDER] = "give up a wine order", [O_SELL_WINE] = "sell a wine",
  [O_VISIT] = "play a visitor", [O_OPTION] = "choose what the visitor does", [O_PLOUGH] = "uproot a vine or harvest a field",
  [O_TRIM] = "too many cards: give one up", [O_FILL_WINE] = "choose the wine for the order",
};

static const char *phase_prompt(const vw_state *s, ui_mode mode) {
  if (mode == UI_PLACE) return "choose its field";
  switch (s->phase) {
  case PH_WAKE: return "pick a row of the dawn track";
  case PH_PLACE: return s->season == SEASON_SUMMER ? "send a worker to a summer action, or pass" : "send a worker to a winter action, or pass";
  case PH_TASK: { int op = vw_task_op(s); return op > 0 && op < VW_OPS && STEP_PROMPT[op] ? STEP_PROMPT[op] : "choose"; }
  default: return "";
  }
}

/* the focus panel: what the cursor is on, in words */
/* a choice on the table in words: its title, what it does, and a footnote (cost, bonus) */
static void target_words(const mg_game *g, const mg_target *t, char *title, char *body, char *foot) {
  const vw_state *s = &g->shown;
  const vw_player *pl = &s->p[s->actor];
  title[0] = body[0] = foot[0] = 0;
  if (t->kind == TG_VINE) {
    const vw_vine_info *v = &vw_vine[t->vine];
    snprintf(title, 80, "%s vine", v->name);
    snprintf(body, 240, "%s%s%s Choose it, then the field it goes in. A field holds vines up to its number.", v->red ? "Red grapes" : "", v->red && v->white ? " and white grapes" : v->white ? "White grapes" : "",
             v->needs == 0 ? "; needs nothing." : v->needs == (1u << S_TRELLIS) ? "; needs a trellis." : v->needs == (1u << S_CHANNEL) ? "; needs a water channel." : "; needs a trellis and a water channel.");
  } else if (t->kind == TG_PUTBACK) {
    snprintf(title, 80, "Put the vine back");
    snprintf(body, 240, "Choose another vine card.");
  } else {
    bk_move m = t->move;
    int a = vw_ma(m), b = vw_mb(m), c = vw_mc(m), d = vw_md(m);
    switch (vw_mt(m)) {
    case M_WAKE:
      snprintf(title, 80, "Dawn row %d", a + 1);
      snprintf(body, 240, "%s Rows play in order this year: row 1 first.", vw_dawn_text[a]);
      break;
    case M_PLACE:
      snprintf(title, 80, "%s%s", vw_action[a].name, c ? ": your foreman" : "");
      snprintf(body, 240, "%s", vw_action[a].text);
      if (b == 1 && a != A_JOBS) snprintf(foot, 120, "bonus place: %s", vw_action[a].bonus);
      else if (c && b == 2) snprintf(foot, 120, "the foreman stands beside the full action (no bonus)");
      else if (c && b < 2) snprintf(foot, 120, "the foreman takes the %s place", b == 1 ? "bonus" : "open");
      break;
    case M_PASS: snprintf(title, 80, "Pass"); snprintf(body, 240, "Send no more workers this %s.", s->season == SEASON_SUMMER ? "summer" : "winter"); break;
    case M_DONE: snprintf(title, 80, "Done"); snprintf(body, 240, "Stop here; the rest of this is optional."); break;
    case M_PLANT: snprintf(title, 80, "Plant in field %d", b + 1); snprintf(body, 240, "This field holds vines worth up to %d; %d used now.", vw_field_value[b], vw_field_used(pl, b)); break;
    case M_BUILD: snprintf(title, 80, "Build: %s", vw_struct[a].name); snprintf(body, 240, "%s", vw_struct[a].text);
      snprintf(foot, 120, "costs %d of your %d coins", vw_build_cost(a, s->task[0].arg), pl->coins); break;
    case M_HARVEST: snprintf(title, 80, "Harvest field %d", a + 1);
      snprintf(body, 240, "A red grape worth %d and a white grape worth %d go to your crush pad (a taken value slides down one).", vw_field_red(pl, a), vw_field_white(pl, a)); break;
    case M_MAKE: {
      int v = vw_wine_value(s, s->actor, a, b, c, d);
      snprintf(title, 80, "Make %s wine %d", vw_wine_name[a], v);
      if (a == W_RED || a == W_WHITE) snprintf(body, 240, "From your %s grape worth %d.", a == W_RED ? "red" : "white", b);
      else if (a == W_BLUSH) snprintf(body, 240, "Blush: your red %d and white %d together.", b, c);
      else snprintf(body, 240, "Sparkling: your reds %d and %d with white %d.", b, c, d);
      snprintf(foot, 120, "your cellar keeps wines up to %d", (pl->structs >> S_DEEP_CELLAR) & 1u ? 9 : (pl->structs >> S_STONE_CELLAR) & 1u ? 6 : 3);
      break;
    }
    case M_FILL: {
      const vw_order_info *o = &vw_order[a];
      snprintf(title, 80, "Fill this order: %d points", o->vp);
      int n = snprintf(body, 240, "Wants ");
      for (int i = 0; i < o->nwine; i++) n += snprintf(body + n, 240 - (size_t)n, "%s%s %d or more", i ? " and " : "", vw_wine_name[o->kind[i]], o->min[i]);
      snprintf(body + n, 240 - (size_t)n, ". Your lowest wines that are enough are used.");
      if (o->income) snprintf(foot, 120, "steady income +%d", o->income);
      break;
    }
    case M_SELLGRAPE: snprintf(title, 80, "Sell %s grape %d", a ? "white" : "red", b); snprintf(body, 240, "For %d coin%s.", vw_grape_price(b), vw_grape_price(b) == 1 ? "" : "s"); break;
    case M_FIELD:
      if ((pl->sold >> a) & 1u) { snprintf(title, 80, "Buy back field %d", a + 1); snprintf(body, 240, "Pay %d coins to plant here again.", vw_field_value[a]); }
      else { snprintf(title, 80, "Sell field %d", a + 1); snprintf(body, 240, "Gain %d coins. You can buy it back later for the same.", vw_field_value[a]); }
      break;
    case M_VISIT: case M_DISCARD: {
      int cls = vw_mt(m) == M_VISIT ? 2 : a, kind = vw_mt(m) == M_VISIT ? a : b;
      if (cls == 2) {
        const vw_visitor_info *vi = &vw_visitor[kind];
        snprintf(title, 80, "%s%s (%s visitor)", vw_mt(m) == M_DISCARD ? "Give up: " : "", vi->name, kind < VW_SUMMER_VIS ? "summer" : "winter");
        if (vi->noptions == 2) snprintf(body, 240, "Either: %s  Or: %s", vi->opt[0].text, vi->opt[1].text);
        else snprintf(body, 240, "%s", vi->opt[0].text);
      } else if (cls == 1) {
        const vw_order_info *o = &vw_order[kind];
        snprintf(title, 80, "Give up a wine order (%d points)", o->vp);
        snprintf(body, 240, "It goes to the discards.");
      } else {
        snprintf(title, 80, "Give up: %s vine", vw_vine[kind].name);
        snprintf(body, 240, "It goes to the discards.");
      }
      break;
    }
    case M_OPTION: snprintf(title, 80, "%s", vw_visitor[s->vis].name); snprintf(body, 240, "%s", vw_visitor[s->vis].opt[a].text); break;
    case M_UPROOT: snprintf(title, 80, "Uproot the %s", vw_vine[pl->field[a][b]].name); snprintf(body, 240, "The vine goes back to your hand and frees room in field %d.", a + 1); break;
    case M_WINE: snprintf(title, 80, "%s wine %d", vw_wine_name[a], b);
      if (vw_task_op(s) == O_FILL_WINE) snprintf(body, 240, "Put it to the order: it wants %s %d or more. A lower one that suits keeps this one for later.", vw_wine_name[a], vw_order[s->fill_order].min[s->fill_i]);
      else snprintf(body, 240, vw_task_op(s) == O_SELL_WINE ? "Sell it for %d coins." : "Pour it out for the visitor's reward.", b);
      break;
    case M_DECK: snprintf(title, 80, "Draw a %s visitor", a == D_SUMMER ? "summer" : "winter"); snprintf(body, 240, a == D_SUMMER ? "Played on the summer visitor action." : "Played on the winter visitor action."); break;
    default: break;
    }
  }
}


/* ── tooltips (bk_tip.h): every icon-bearing thing on the table and the HUD in words ── */

static const char *const TIP_KINDS[] = { "card", "field", "structure", "grape", "wine", "coins", "income", "points", "dawn row",
                                         "action", "deck", "place", "choice", "pass", NULL };
static const char *const TIP_FACES[] = { "card", NULL };
enum { R_CARD, R_FIELD, R_STRUCT, R_GRAPE, R_WINE, R_COINS, R_INCOME, R_POINTS, R_DAWN, R_ACTION, R_DECK };
typedef struct tip_region { uint8_t type, seat, a, b; } tip_region;
static tip_region TR[BK_TIP_REGIONS_MAX];
static int ntr;
static const mg_game *TIP_GAME;

/* a long sentence into the box's short lines */
static void tip_body(bk_tip_text *t, const char *body) {
  char buf[256];
  snprintf(buf, sizeof buf, "%s", body);
  char *p = buf;
  while (*p && t->nlines < BK_TIP_LINES) {
    size_t n = strlen(p);
    if (n <= 100) { bk_tip_line(t, "%s", p); break; }
    size_t cut = 100; /* a sentence a line where it can: the box wraps a long line itself */
    for (size_t k = 30; k < 100; k++) if (p[k] == '.' && p[k + 1] == ' ') cut = k + 1;
    while (cut > 20 && p[cut] != ' ') cut--;
    p[cut] = 0;
    bk_tip_line(t, "%s", p);
    p += cut + 1;
  }
}

static const char *target_kind(const mg_target *t) {
  if (t->kind != TG_MOVE) return "card";
  switch (vw_mt(t->move)) {
  case M_WAKE: return "dawn row";
  case M_PLACE: return vw_ma(t->move) == A_PLOUGH ? "structure" : "place";
  case M_PASS: case M_DONE: return "pass";
  case M_PLANT: case M_HARVEST: case M_FIELD: case M_UPROOT: return "field";
  case M_BUILD: return "structure";
  case M_MAKE: case M_OPTION: return "choice";
  case M_FILL: case M_VISIT: case M_DISCARD: return "card";
  case M_SELLGRAPE: return "grape";
  case M_WINE: return "wine";
  case M_DECK: return "deck";
  default: return "choice";
  }
}

static void card_words(bk_tip_text *t, int cls, int kind, int seat) {
  t->kind = "card";
  if (seat >= 0) t->accent = bk_seat_color(seat);
  if (cls == 0) bk_tip_title(t, "%s vine", vw_vine[kind].name);
  else if (cls == 1) bk_tip_title(t, "Wine order: %d points", vw_order[kind].vp);
  else bk_tip_title(t, "%s (%s visitor)", vw_visitor[kind].name, kind < VW_SUMMER_VIS ? "summer" : "winter");
  char item[24];
  snprintf(item, sizeof item, "%s %d", cls == 0 ? "vine" : cls == 1 ? "order" : "visitor", kind);
  char L[BK_TIP_LINES][112]; /* the rule in words, from the rules' own data */
  int n = vw_card_lines(cls, kind, L, BK_TIP_LINES - 1);
  if (bk_tip_rule_dropped(item)) n = 0; /* the rules-in-words check's control */
  for (int i = 0; i < n; i++) bk_tip_line(t, "%s", L[i]);
  bk_tip_card(t, cls == 0 ? FACE_VINE + kind : cls == 1 ? FACE_ORDER + kind : FACE_VIS + kind);
  if (seat >= 0) bk_tip_line(t, "In %s's hand", mg_seat_name(seat));
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  const mg_game *g = TIP_GAME;
  if (!g || !g->match) return false;
  const vw_state *s = &g->shown;
  if (thing < BK_TIP_REGION) {
    if (thing >= g->ntargets) { t->absent = true; return true; }
    const mg_target *tg = &g->target[thing];
    char title[80], body[240], foot[120];
    target_words(g, tg, title, body, foot);
    if (!title[0]) return false;
    t->kind = target_kind(tg);
    bk_tip_title(t, "%s", title);
    int ty = tg->kind == TG_MOVE ? vw_mt(tg->move) : -1;
    /* a card, a structure or a visitor's choice: its rule in words from the rules' data; else the choice's own words */
    char L[BK_TIP_LINES][112];
    int nl = -1;
    if (tg->kind != TG_MOVE) nl = vw_card_lines(0, tg->vine, L, BK_TIP_LINES - 2);
    else if (ty == M_FILL) nl = vw_card_lines(1, vw_ma(tg->move), L, BK_TIP_LINES - 2);
    else if (ty == M_VISIT) nl = vw_card_lines(2, vw_ma(tg->move), L, BK_TIP_LINES - 2);
    else if (ty == M_DISCARD) nl = vw_card_lines(vw_ma(tg->move), vw_mb(tg->move), L, BK_TIP_LINES - 2);
    else if (ty == M_BUILD) nl = vw_struct_lines(vw_ma(tg->move), L, BK_TIP_LINES - 2);
    else if (ty == M_OPTION) { char w[300]; vw_option_words(s->vis, vw_ma(tg->move), w, sizeof w); w[0] = (char)(w[0] >= 'a' && w[0] <= 'z' ? w[0] - 32 : w[0]); bk_tip_line(t, "%.110s", w); if (strlen(w) > 110) bk_tip_line(t, "%.110s", w + 110); nl = 0; }
    if (nl < 0) tip_body(t, body);
    for (int i = 0; i < nl; i++) bk_tip_line(t, "%s", L[i]);
    if (foot[0]) bk_tip_line(t, "%s", foot);
    if (tg->kind != TG_MOVE) bk_tip_card(t, FACE_VINE + tg->vine);
    else if (ty == M_FILL) bk_tip_card(t, FACE_ORDER + vw_ma(tg->move));
    else if (ty == M_VISIT) bk_tip_card(t, FACE_VIS + vw_ma(tg->move));
    else if (ty == M_DISCARD) bk_tip_card(t, vw_ma(tg->move) == 0 ? FACE_VINE + vw_mb(tg->move) : vw_ma(tg->move) == 1 ? FACE_ORDER + vw_mb(tg->move) : FACE_VIS + vw_mb(tg->move));
    return true;
  }
  int id = thing - BK_TIP_REGION;
  if (id < 0 || id >= ntr) return false;
  tip_region r = TR[id];
  const vw_player *pl = &s->p[r.seat];
  switch (r.type) {
  case R_CARD: card_words(t, r.a, r.b, r.seat); return true;
  case R_FIELD:
    t->kind = "field";
    t->accent = bk_seat_color(r.seat);
    bk_tip_title(t, "%s's field %d", mg_seat_name(r.seat), r.a + 1);
    if ((pl->sold >> r.a) & 1u) { bk_tip_line(t, "Sold: buy it back at the market for %d coins", vw_field_value[r.a]); return true; }
    bk_tip_line(t, "Holds vines worth up to %d; %d planted", vw_field_value[r.a], vw_field_used(pl, r.a));
    if (pl->field_n[r.a]) bk_tip_line(t, "A harvest gives red %d and white %d", vw_field_red(pl, r.a), vw_field_white(pl, r.a));
    if ((pl->harvested >> r.a) & 1u) bk_tip_line(t, "Picked this year");
    return true;
  case R_STRUCT:
    t->kind = "structure";
    t->accent = bk_seat_color(r.seat);
    bk_tip_title(t, "%s%s", vw_struct[r.a].name, (pl->structs >> r.a) & 1u ? "" : " (not built)");
    { char item[24]; snprintf(item, sizeof item, "structure %d", r.a); char L[BK_TIP_LINES][112]; int n = bk_tip_rule_dropped(item) ? 0 : vw_struct_lines(r.a, L, BK_TIP_LINES - 1); for (int i = 0; i < n; i++) bk_tip_line(t, "%s", L[i]); }
    if ((pl->structs >> r.a) & 1u) bk_tip_line(t, "Built by %s", mg_seat_name(r.seat));
    return true;
  case R_GRAPE:
    t->kind = "grape";
    bk_tip_title(t, "%s grape, worth %d", r.a ? "White" : "Red", r.b);
    bk_tip_line(t, "On %s's crush pad; ages by one each year", mg_seat_name(r.seat));
    bk_tip_line(t, "Make it into wine, or sell it for %d coin%s", vw_grape_price(r.b), vw_grape_price(r.b) == 1 ? "" : "s");
    return true;
  case R_WINE:
    t->kind = "wine";
    bk_tip_title(t, "%s wine, worth %d", r.a == W_RED ? "Red" : r.a == W_WHITE ? "White" : r.a == W_BLUSH ? "Blush" : "Sparkling", r.b);
    bk_tip_line(t, "In %s's cellar; ages by one each year", mg_seat_name(r.seat));
    bk_tip_line(t, "Fills a wine order that wants %s %d or less", vw_wine_name[r.a], r.b);
    return true;
  case R_COINS:
    t->kind = "coins"; t->accent = bk_seat_color(r.seat);
    bk_tip_title(t, "%s's coins: %d", mg_seat_name(r.seat), pl->coins);
    bk_tip_line(t, "Pay for structures, training and some visitors");
    return true;
  case R_INCOME:
    t->kind = "income"; t->accent = bk_seat_color(r.seat);
    bk_tip_title(t, "%s's steady income: %d", mg_seat_name(r.seat), pl->income);
    bk_tip_line(t, "Paid in coins at the end of each year (5 at most)");
    bk_tip_line(t, "Wine orders raise it");
    return true;
  case R_POINTS:
    t->kind = "points"; t->accent = bk_seat_color(r.seat);
    bk_tip_title(t, "%s: %d point%s", mg_seat_name(r.seat), pl->vp, pl->vp == 1 ? "" : "s");
    bk_tip_line(t, "%s", mg_seat_is_cpu(g, r.seat) ? (g->cpu_level[r.seat] == 0 ? "Computer, Easy" : g->cpu_level[r.seat] == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
    bk_tip_line(t, "%d workers, %d still at home, foreman %s", pl->workers + pl->temp, vw_workers_free(pl), pl->foreman_used ? "out" : "home");
    bk_tip_line(t, "The year someone reaches 20 points is the last");
    return true;
  case R_DAWN:
    t->kind = "dawn row";
    bk_tip_title(t, "Dawn row %d", r.a + 1);
    tip_body(t, vw_dawn_text[r.a]);
    if (s->dawn_seat[r.a] != VW_NONE) bk_tip_line(t, "Taken by %s this year", mg_seat_name(s->dawn_seat[r.a]));
    return true;
  case R_ACTION:
    t->kind = "action";
    bk_tip_title(t, "%s (%s)", vw_action[r.a].name, r.a < VW_SUMMER_ACTIONS ? "summer" : "winter");
    tip_body(t, vw_action[r.a].text);
    if (r.a != A_JOBS && vw_spots(s) == 2) bk_tip_line(t, "The starred place: %s", vw_action[r.a].bonus);
    return true;
  case R_DECK: {
    static const char *const NAME[VW_DECKS] = { "Vine cards", "Wine orders", "Summer visitors", "Winter visitors" };
    int left = 0;
    if (r.a == D_VINE) for (int k = 0; k < VW_VINES; k++) left += s->vine_deck[k];
    else if (r.a == D_ORDER) for (int k = 0; k < VW_ORDERS; k++) left += s->order_deck[k];
    else for (int k = r.a == D_SUMMER ? 0 : VW_SUMMER_VIS; k < (r.a == D_SUMMER ? VW_SUMMER_VIS : VW_VISITORS); k++) left += (s->vis_deck >> k) & 1u;
    t->kind = "deck";
    bk_tip_title(t, "%s deck", NAME[r.a]);
    bk_tip_line(t, "%d card%s left, drawn at random", left, left == 1 ? "" : "s");
    return true;
  }
  default: return false;
  }
}

static cw_rect screen_box(t3_vec3 c, float hx, float hz) {
  cw_vec2 a = project(v3(c.x - hx, c.y, c.z - hz)), b = project(v3(c.x + hx, c.y, c.z + hz));
  return (cw_rect){ fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y) };
}
static void add_region(int type, int seat, int a, int b, cw_rect r) {
  if (ntr >= BK_TIP_REGIONS_MAX) return;
  TR[ntr] = (tip_region){ (uint8_t)type, (uint8_t)seat, (uint8_t)a, (uint8_t)b };
  bk_tip_region(V.tip, ntr, r);
  ntr++;
}

/* this frame's HUD regions: everything with an icon the pointer may rest on */
static void tip_regions(const mg_game *g) {
  const vw_state *s = &g->shown;
  ntr = 0;
  for (int i = 0; i < g->players; i++) {
    const vw_player *pl = &s->p[i];
    float es = V.e[i].s;
    ly_point o = ly_plate(&V.lay, i);
    cw_vec2 a = project(v3(o.x, EST_TOP, o.z)), b = project(v3(o.x + 11.6f * es, EST_TOP, o.z + 1.6f));
    float u = cw_r2d_canvas_size().y / 720.0f, w = b.x - a.x;
    add_region(R_COINS, i, 0, 0, (cw_rect){ a.x + w * 0.25f, a.y, w * 0.2f, 34 * u });
    add_region(R_INCOME, i, 0, 0, (cw_rect){ a.x + w * 0.45f, a.y, w * 0.2f, 34 * u });
    add_region(R_POINTS, i, 0, 0, (cw_rect){ a.x, a.y, w * 0.25f, 34 * u });
    add_region(R_POINTS, i, 0, 0, (cw_rect){ a.x + w * 0.7f, a.y, w * 0.3f, 34 * u });
    for (int f = 0; f < VW_FIELDS; f++) add_region(R_FIELD, i, f, 0, screen_box(at2(ly_field(&V.lay, i, f), EST_TOP), LY_FIELD_W * 0.5f * es, LY_FIELD_H * 0.5f * es));
    for (int st = 0; st < VW_STRUCTS; st++) add_region(R_STRUCT, i, st, 0, screen_box(at2(ly_struct(&V.lay, i, st), EST_TOP), LY_STRUCT_W * 0.5f * es, 0.85f * es));
    for (int c = 0; c < 2; c++) {
      int n = 0;
      for (int v = 1; v <= 9; v++) if (((c ? pl->white : pl->red) >> v) & 1u) add_region(R_GRAPE, i, c, v, screen_box(at2(ly_grape(&V.lay, i, c, n++), EST_TOP + 0.3f), 0.45f * es, 0.45f * es));
    }
    for (int k = 0; k < VW_WINES; k++) {
      int n = 0;
      for (int v = 1; v <= 9; v++) if ((pl->wine[k] >> v) & 1u) add_region(R_WINE, i, k, v, screen_box(at2(ly_wine(&V.lay, i, k, n++), EST_TOP + 0.3f), 0.45f * es, 0.4f * es));
    }
    mg_card h[MG_HAND];
    int n = mg_hand(pl, h), shown = n < 20 ? n : 20;
    float hs = ly_card_scale(shown) * es;
    for (int k = 0; k < shown; k++) add_region(R_CARD, i, h[k].cls, h[k].kind, screen_box(at2(ly_card(&V.lay, i, k, shown), EST_TOP), LY_CARD_W * 0.45f * hs, LY_CARD_H * 0.5f * hs));
  }
  for (int r = 0; r < VW_DAWN_ROWS; r++) add_region(R_DAWN, 0, r, 0, screen_box(at2(ly_dawn(r), BOARD_TOP), 1.45f, 1.5f));
  for (int a = 0; a < VW_BOARD_ACTIONS; a++) add_region(R_ACTION, 0, a, 0, screen_box(at2(ly_plaque(a), BOARD_TOP), LY_PLAQUE_W * 0.5f, 1.05f));
  for (int d = 0; d < VW_DECKS; d++) add_region(R_DECK, 0, d, 0, screen_box(at2(ly_deck(d), BOARD_TOP), LY_DECK_W * 0.5f, LY_DECK_H * 0.5f));
}


/* the rules in words, checked in the cart (BK_TIP_RULES=1): every visitor option's steps, every order's wants and
 * points and every structure's cost and effect must be in the tooltip's words, item by item (kit bk_tip_rule_expect) */
static const char *step_key(int op) {
  switch (op) {
  case O_COIN: case O_OTHERS_COIN: case O_COIN_STRUCT: return "coin";
  case O_VP: case O_OTHERS_VP: case O_VP_KINDS: return "point";
  case O_RES: return "income";
  case O_DRAW_VINE: return "vine";
  case O_DRAW_ORDER: case O_FILL: case O_DISC_ORDER: return "order";
  case O_DRAW_SV: return "summer";
  case O_DRAW_WV: return "winter";
  case O_PLANT: case O_PLANT_FREE: return "plant";
  case O_BUILD: return "build";
  case O_HARVEST: return "harvest";
  case O_MAKE: return "make";
  case O_SELL_GRAPES: case O_SELL_WINE: return "sell";
  case O_TRAIN: return "train";
  case O_UPROOT: return "uproot";
  case O_DISC_WINE: return "pour";
  case O_DISC_VINE: return "vine";
  case O_GRAPE: return "grape";
  case O_AGE: return "ages";
  case O_TEMP: return "worker";
  default: return NULL;
  }
}
static void tip_rules_check(void) {
  static bool done;
  if (done || !bk_tip_rules_on()) return;
  done = true;
  bk_tip_rules_reset();
  for (int v = 0; v < VW_VISITORS; v++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    card_words(&t, 2, v, -1);
    char item[24];
    snprintf(item, sizeof item, "visitor %d", v);
    for (int o = 0; o < vw_visitor[v].noptions; o++) {
      const vw_option *op = &vw_visitor[v].opt[o];
      char need[48];
      if (op->pay) { snprintf(need, sizeof need, "pay %d", op->pay); bk_tip_rule_expect(&t, item, need); }
      for (int i = 0; i < VW_OPT_STEPS; i++) {
        const char *key = step_key(op->step[i].op);
        if (!key) continue;
        snprintf(need, sizeof need, "%s", key);
        bk_tip_rule_expect(&t, item, need);
      }
    }
  }
  for (int k = 0; k < VW_ORDERS; k++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    card_words(&t, 1, k, -1);
    char item[24], need[48];
    snprintf(item, sizeof item, "order %d", k);
    for (int i = 0; i < vw_order[k].nwine; i++) { snprintf(need, sizeof need, "%s wine %d", vw_wine_name[vw_order[k].kind[i]], vw_order[k].min[i]); bk_tip_rule_expect(&t, item, need); }
    snprintf(need, sizeof need, "%d point", vw_order[k].vp);
    bk_tip_rule_expect(&t, item, need);
  }
  for (int st = 0; st < VW_STRUCTS; st++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    char item[24], need[48];
    snprintf(item, sizeof item, "structure %d", st);
    char L[BK_TIP_LINES][112];
    int n = bk_tip_rule_dropped(item) ? 0 : vw_struct_lines(st, L, BK_TIP_LINES);
    for (int i = 0; i < n; i++) bk_tip_line(&t, "%s", L[i]);
    snprintf(need, sizeof need, "costs %d coins", vw_struct[st].cost);
    bk_tip_rule_expect(&t, item, need);
  }
}
static void tips_init(void) { V.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES }); }

/* the tooltip box, last in the HUD */
static void draw_tips(const mg_game *g) {
  TIP_GAME = g;
  tip_rules_check();
  if (g->over || g->help) { bk_tip_hide(V.tip, 1.0f / 60.0f); return; }
  tip_regions(g);
  int person = !mg_seat_is_cpu(g, g->turn) && !mg_busy(g) ? g->turn : -1;
  bk_tip_draw(V.tip, person >= 0 ? g->sel : NULL, person, 1.0f / 60.0f);
}
static const char *const SEASON_NAME[4] = { "Spring", "Summer", "Fall", "Winter" };

void view_hud(const mg_game *g) {
  bk_marks_draw(&V.accents, V.camera);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  const vw_state *s = &g->shown;
  cw_color cream = cw_rgba(1, 0.95f, 0.86f, 1);
  char line[192];
  for (int i = 0; i < g->players; i++) {
    const vw_player *pl = &s->p[i];
    /* the plate: the name and who plays it on the left, points big on the right; coins, steady income and the
     * workers still at home along the second row */
    ly_point o = ly_plate(&V.lay, i);
    cw_vec2 a = project(v3(o.x, EST_TOP, o.z));
    cw_vec2 b = project(v3(o.x + 11.6f * V.e[i].s, EST_TOP, o.z + 1.6f));
    cw_rect plate = { a.x, a.y, b.x - a.x, 34 * u };
    cw_color sc = bk_seat_color(i);
    float glow = V.seat_glow[i];
    cw_r2d_round_rect(plate, 9 * u, 6, cw_rgba(0.07f, 0.05f, 0.06f, 0.84f + 0.12f * glow));
    if (glow > 0.02f) cw_r2d_round_rect_lines(plate, 9 * u, 3 * u, 6, cw_rgba(sc.r, sc.g, sc.b, glow));
    cw_r2d_circle((cw_vec2){ plate.x + 12 * u, plate.y + 17 * u }, 7 * u, 20, sc);
    snprintf(line, sizeof line, "%s", mg_seat_name(i));
    text(line, (cw_vec2){ plate.x + 24 * u, plate.y + 5 * u }, 19 * u, cream, CW_ALIGN_LEFT);
    snprintf(line, sizeof line, "%d", pl->vp);
    float pw = text_w(line, 28 * u);
    text(line, (cw_vec2){ plate.x + plate.w - 9 * u, plate.y + 1 * u }, 28 * u, cw_rgba(1, 0.86f, 0.5f, 1), CW_ALIGN_RIGHT);
    g_star(plate.x + plate.w - 24 * u - pw, plate.y + 17 * u, 13 * u, cw_rgba(0.96f, 0.74f, 0.25f, 1));
    float x = plate.x + 34 * u + text_w(mg_seat_name(i), 19 * u), y2 = plate.y + 17 * u;
    g_coin_rim(x, y2, 10 * u, HUD_COIN_RIM);
    snprintf(line, sizeof line, "%d", pl->coins);
    text(line, (cw_vec2){ x + 13 * u, y2 - 13 * u }, 19 * u, cream, CW_ALIGN_LEFT);
    x += 30 * u + text_w(line, 19 * u);
    g_arrow_up(x, y2, 17 * u, cw_rgba(0.55f, 0.85f, 0.45f, 1));
    snprintf(line, sizeof line, "%d", pl->income);
    text(line, (cw_vec2){ x + 11 * u, y2 - 13 * u }, 19 * u, cream, CW_ALIGN_LEFT);
    /* fields: the value used of the value they hold */
    for (int f = 0; f < VW_FIELDS; f++) {
      ly_point c = ly_field(&V.lay, i, f);
      cw_vec2 q = project(v3(c.x, EST_TOP + 0.2f, c.z + (LY_FIELD_H * 0.5f - 0.35f) * V.e[i].s));
      if ((pl->sold >> f) & 1u) snprintf(line, sizeof line, "sold");
      else snprintf(line, sizeof line, "%d of %d", vw_field_used(pl, f), vw_field_value[f]);
      badge(q, line, u, cw_rgba(0.12f, 0.08f, 0.05f, 0.78f), cream);
      if ((pl->harvested >> f) & 1u) { cw_vec2 h2 = project(v3(c.x, EST_TOP + 0.2f, c.z - (LY_FIELD_H * 0.5f - 0.35f) * V.e[i].s)); badge(h2, "picked", u, cw_rgba(0.3f, 0.2f, 0.1f, 0.7f), cream); }
    }
    /* grapes and wines: their values */
    for (int c = 0; c < 2; c++) {
      int n = 0;
      for (int v = 1; v <= 9; v++)
        if (((c ? pl->white : pl->red) >> v) & 1u) {
          ly_point p = ly_grape(&V.lay, i, c, n++);
          snprintf(line, sizeof line, "%d", v);
          badge(project(v3(p.x, EST_TOP + 0.4f, p.z + 0.05f)), line, u * 0.95f, c ? cw_rgba(0.85f, 0.88f, 0.55f, 0.95f) : cw_rgba(0.35f, 0.1f, 0.25f, 0.95f), c ? cw_rgba(0.1f, 0.1f, 0.05f, 1) : cream);
        }
    }
    for (int k = 0; k < VW_WINES; k++) {
      int n = 0;
      for (int v = 1; v <= 9; v++)
        if ((pl->wine[k] >> v) & 1u) {
          ly_point p = ly_wine(&V.lay, i, k, n++);
          snprintf(line, sizeof line, "%d", v);
          cw_color bg = hexc(WINE_HEX[k]);
          bool light = k != W_RED;
          badge(project(v3(p.x, EST_TOP + 0.3f, p.z + 0.32f)), line, u * 0.95f, bg, light ? cw_rgba(0.12f, 0.06f, 0.05f, 1) : cream);
        }
    }
    /* structure plots not built yet: their cost */
    for (int st = 0; st < VW_STRUCTS; st++) {
      if ((pl->structs >> st) & 1u) continue;
      ly_point p = ly_struct(&V.lay, i, st);
      cw_vec2 q = project(v3(p.x, EST_TOP + 0.1f, p.z));
      cw_r2d_round_rect((cw_rect){ q.x - 26 * u, q.y - 13 * u, 50 * u, 26 * u }, 13 * u, 6, cw_rgba(0.12f, 0.08f, 0.05f, 0.82f)); /* a dark chip: the cost reads on any turf */
      g_coin_rim(q.x - 12 * u, q.y, 9 * u, HUD_COIN_RIM);
      snprintf(line, sizeof line, "%d", vw_struct[st].cost);
      put_text(line, (cw_vec2){ q.x + 2 * u, q.y - 11 * u }, (cw_text_style){ .size = 18 * u, .color = cw_rgba(1, 0.95f, 0.86f, 1) });
    }
  }
  /* the pass sign's word */
  {
    cw_vec2 q = project(v3(ly_pass().x, BOARD_TOP + 0.2f, ly_pass().z));
    text(s->phase == PH_TASK ? "done" : "pass", (cw_vec2){ q.x, q.y - 12 * u }, 20 * u, cream, CW_ALIGN_CENTER);
  }
  /* cursor frame */
  const mg_target *t = mg_cursor_target(g);
  if (t && !mg_busy(g) && !g->over && !g->help) {
    float rx = 0.7f, rz = 0.7f;
    if (t->kind == TG_VINE || t->kind == TG_PUTBACK) rx = LY_CARD_W * 0.6f, rz = LY_CARD_H * 0.6f;
    else {
      switch (vw_mt(t->move)) {
      case M_WAKE: rx = 1.45f, rz = 1.6f; break;
      case M_HARVEST: case M_FIELD: rx = LY_FIELD_W * 0.5f, rz = LY_FIELD_H * 0.5f; break;
      case M_BUILD: rx = LY_STRUCT_W * 0.55f, rz = 0.95f; break;
      case M_FILL: case M_VISIT: case M_DISCARD: { float hs = ly_card_scale(vw_hand(&s->p[s->actor])); rx = LY_CARD_W * 0.6f * hs, rz = LY_CARD_H * 0.6f * hs; break; }
      case M_OPTION: case M_MAKE: rx = 1.9f, rz = 1.35f; break;
      case M_DECK: rx = 1.3f, rz = 1.7f; break;
      case M_PASS: case M_DONE: rx = rz = 1.35f; break;
      default: break;
      }
    }
    {
      int ty = t->kind == TG_MOVE ? vw_mt(t->move) : M_PLANT;
      bool board = ty == M_WAKE || ty == M_PLACE || ty == M_PASS || ty == M_DONE || ty == M_OPTION || ty == M_MAKE || ty == M_DECK;
      if (!board) rx *= V.e[s->actor].s, rz *= V.e[s->actor].s; /* on an estate: its scale */
    }
    cw_vec2 a = project(v3(t->at.x - rx, t->y, t->at.z - rz));
    cw_vec2 b = project(v3(t->at.x + rx, t->y, t->at.z + rz));
    cw_color sc = bk_seat_color(g->turn);
    float al = 0.78f + 0.22f * sinf((float)V.ticks * 0.07f);
    cw_rect fr = { a.x, a.y, b.x - a.x, b.y - a.y };
    cw_r2d_round_rect_lines(fr, 8 * u, 5 * u, 8, cw_rgba(0, 0, 0, 0.45f * al));
    cw_r2d_round_rect_lines(fr, 8 * u, 3 * u, 8, cw_rgba(sc.r * 0.5f + 0.5f, sc.g * 0.5f + 0.5f, sc.b * 0.5f + 0.5f, al));
  }
  /* popups rise and fade */
  for (int i = 0; i < POPUPS; i++) {
    popup *pp = &V.pop[i];
    if (pp->age >= pp->life) continue;
    float k = (float)pp->age / pp->life;
    cw_vec2 at = project(v3(pp->at.x, pp->at.y + k * 1.2f, pp->at.z));
    cw_color c = cw_hex(pp->colour);
    c.a = k < 0.15f ? k / 0.15f : k > 0.7f ? (1 - k) / 0.3f : 1;
    float tw = text_w(pp->text, 26 * u) + 22 * u;
    cw_r2d_round_rect((cw_rect){ at.x - tw * 0.5f, at.y - 17 * u, tw, 36 * u }, 12 * u, 6, cw_rgba(0.06f, 0.05f, 0.07f, 0.8f * c.a));
    text(pp->text, (cw_vec2){ at.x, at.y - 15 * u }, 26 * u, c, CW_ALIGN_CENTER);
  }
  /* the top line: the year and the season */
  if (!g->over) {
    snprintf(line, sizeof line, "Year %d    %s    first to 20 points", s->year, SEASON_NAME[s->season & 3]);
    float w = text_w(line, 20 * u) + 34 * u;
    cw_r2d_round_rect((cw_rect){ sz.x * 0.5f - w * 0.5f, 4 * u, w, 32 * u }, 10 * u, 6, cw_rgba(0.07f, 0.05f, 0.06f, 0.75f));
    text(line, (cw_vec2){ sz.x * 0.5f, 8 * u }, 20 * u, cw_rgba(1, 0.9f, 0.74f, 1), CW_ALIGN_CENTER);
  }
  /* the prompt line */
  if (!g->over && !g->help && !mg_busy(g)) {
    int seat = g->turn;
    cw_color ink = cw_rgba(1, 0.96f, 0.88f, 1);
    float y = sz.y - 40 * u;
    const char *what = phase_prompt(s, g->mode);
    if (mg_seat_is_cpu(g, seat)) snprintf(line, sizeof line, "%s (computer, %s) is thinking: %s", mg_seat_name(seat), cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[seat]), what);
    else if (g->mode == UI_PLACE) snprintf(line, sizeof line, "%s: %s    {left|right} {up|down} move    {choose} plant    {back} another vine", mg_seat_name(seat), what);
    else snprintf(line, sizeof line, "%s: %s    {left|right} {up|down} move    {choose} choose    {how_to_play} how to play", mg_seat_name(seat), what);
    float w = text_w(line, 21 * u) + 40 * u;
    if (w > sz.x - 20 * u) w = sz.x - 20 * u;
    cw_r2d_round_rect((cw_rect){ sz.x * 0.5f - w * 0.5f, y - 6 * u, w, 36 * u }, 12 * u, 6, cw_rgba(0.07f, 0.05f, 0.06f, 0.8f));
    cw_prompt_text(cw_ui_font_sans(), line, mg_seat_is_cpu(g, seat) ? -1 : seat, (cw_vec2){ sz.x * 0.5f, y }, 21 * u, ink, CW_ALIGN_CENTER);
  }
  draw_tips(g);
  if (bk_rules_begin(g->help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  if (g->over) draw_results(g, sz);
}

/* the title screens: a four-estate table in early fall, vines heavy with fruit */
void view_attract(void) {
  if (!V.attract) {
    clear_estates();
    ly_table l;
    ly_table_make(&l, 4);
    V.lay = l;
    frame_camera(&l);
    if (!V.soil_mat) {
      t3_texture *soil = texture("textures/soil.png");
      soil->wrap_s = soil->wrap_t = T3_REPEAT;
      V.soil_mat = physical(0xffffff, 0.97f, 0);
      t3_material_set_map(V.soil_mat, soil);
    }
    V.players = 4;
    for (int i = 0; i < 4; i++) {
      make_estate(i);
      for (int f = 0; f < VW_FIELDS; f++)
        for (int k = 0; k < 3; k++) {
          piece *p = &V.e[i].vine[f][k];
          make_vine(p->node, (i + f + k) % 3 == 0 ? V_TWIN : (k & 1) ? V_R2 : V_W2);
          p->key = 1;
          p->pos = p->prev = p->to = at2(ly_vine(&l, i, f, k, 3), EST_TOP + 0.1f);
          p->scale = p->scale_prev = p->scale_to = 1;
          set_visible(p->node, true);
          draw_piece(p, 1, 2.1f);
        }
      V.e[i].built[S_TRELLIS] = V.e[i].built[(i + 3) % VW_STRUCTS] = 1;
    }
    V.season = 1.7f;
    V.attract = true;
  }
  V.ticks++;
  season_look();
  float leaf, fruit;
  season_growth(&leaf, &fruit);
  for (int i = 0; i < 4; i++) {
    estate *e = &V.e[i];
    for (int st = 0; st < VW_STRUCTS; st++) { set_visible(e->building[st], e->built[st] > 0.5f); if (e->built[st] > 0.5f) cw_node3d_set_scale(e->building[st], v3(1.25f, 1.25f, 1.25f)); }
    for (int f = 0; f < VW_FIELDS; f++) { set_visible(e->post[f][0], true); set_visible(e->post[f][1], true); set_visible(e->wire[f], true); }
    set_visible(e->water, i % 2 == 0);
    set_visible(e->coins, false);
    if (cw_node_valid(e->blades)) cw_node3d_set_rotation(e->blades, v3(0, 0, (float)V.ticks * 0.03f));
  }
  set_visible(V.ghost_pawn, false);
  set_visible(V.ghost_vine, false);
  set_visible(V.ghost_card, false);
  set_visible(V.vis_card, false);
}

void view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
