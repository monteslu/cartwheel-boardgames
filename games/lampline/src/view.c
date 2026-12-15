/* Lampline: the map table by day and the HUD over it. See view.h. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "tips.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "layout.h"
#include "boardkit/bk_milling.h"
#include "three.h"

/* the cards' colours (tools/make-textures.mjs paints the routes with the same): 0 the engine, 1..8 the colours */
static const uint32_t CARD_HEX[LL_NCOL] = { 0x1e2a44, 0xd0392b, 0xee8a1c, 0xf1cc2b, 0x3c9a46, 0x2f6cc6, 0x8a4ab4, 0x2b2b30, 0xf3efe4 };
#define GREY_HEX 0x9b9a94
#define FACE_CARD0 1          /* + colour */
#define FACE_DECK BK_FACE_BACK
#define FACE_TICKETS (BK_FACE_BACK + 1)
#define MAX_CARS 8
#define GHOSTS 8

typedef struct glide {
  t3_vec3 pos, from, to;
  float t, dur, arc;
  bool moving, placed;
} glide;

static struct {
  cw_tree *tree;
  cw_node world, camera, root;
  t3_material *board_mat;
  int map_shown;
  /* routes */
  cw_node ribbon[LL_MAX_ROUTE];
  t3_material *ribbon_mat[LL_MAX_ROUTE];
  float ribbon_a[LL_MAX_ROUTE];
  cw_node car[LL_MAX_ROUTE][MAX_CARS];
  float car_t[LL_MAX_ROUTE]; /* < 0 none; 0..1 the cars dropping in */
  t3_geometry *hardware, *box, *lamp_geo, *ring_geo, *roof_geo;
  t3_material *seat_mat[LL_MAX_P], *roof_mat, *lamp_mat, *stone_mat, *tile_mat, *cream_mat;
  char last[120];
  cw_node ghost_car[LL_MAX_P][GHOSTS];
  cw_node ghost_station[LL_MAX_P];
  /* stations */
  cw_node station[LL_MAX_P][LL_STATIONS];
  float station_t[LL_MAX_P][LL_STATIONS];
  cw_node stand;
  /* ticket rings */
  cw_node ring[LL_MAX_CITY];
  t3_material *ring_mat[LL_MAX_CITY];
  float ring_a[LL_MAX_CITY];
  /* the wing */
  cw_node market[LL_MARKET], deck, deck_top, tickets, tickets_top;
  glide market_g[LL_MARKET];
  int market_face[LL_MARKET];
  int players, beat_seen;
  char banner[160];
  uint32_t banner_rgba;
  float banner_t;
  /* cards flying to a company's panel (2D) */
  struct { int colour, seat; float t; t3_vec3 from; } fly[6];
  bk_deltas deltas;
  bk_counter score[LL_MAX_P];
  int moving;
  float time;
  cw_sound snd_card, snd_clack, snd_chime, snd_thunk;
  bool sound_ok;
} V;

/* ── helpers ─────────────────────────────────────────────────────────── */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 lerp3(t3_vec3 a, t3_vec3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static cw_color hexc(uint32_t rgb, float a) { return cw_rgba(((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, a); }
static cw_color with_a(cw_color c, float a) { c.a *= a; return c; }
static uint32_t seat_hex(int p) {
  cw_color c = bk_seat_color(p);
  return (uint32_t)(clampf(c.r, 0, 1) * 255) << 16 | (uint32_t)(clampf(c.g, 0, 1) * 255) << 8 | (uint32_t)(clampf(c.b, 0, 1) * 255);
}
static bool light_colour(int c) { return c == 3 || c == 8; }

static void flip_v(t3_geometry *g) {
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  for (int i = 0; i < uv->count; i++) f[i * 2 + 1] = 1.0f - f[i * 2 + 1];
}
static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("lampline: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("lampline: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("lampline: %s is not a texture", path);
  t->anisotropy = 8;
  return t;
}
static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("lampline: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static cw_node group(cw_node parent, const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  return n;
}
static t3_material *matte(uint32_t rgb, float rough) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = rough;
  m->metalness = 0;
  return m;
}
static t3_material *painted(uint32_t rgb) { /* enamelled metal: the one shiny thing on the table */
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = 0.3f;
  m->metalness = 0.15f;
  return m;
}
static t3_material *glow(uint32_t rgb, float base, float energy) {
  t3_material *m = t3_mesh_standard_material_new(rgb);
  m->roughness = 0.5f;
  m->color = (t3_color){ ((rgb >> 16) & 255) / 255.0f * base, ((rgb >> 8) & 255) / 255.0f * base, (rgb & 255) / 255.0f * base };
  m->emissive = (t3_color){ ((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f };
  m->emissive_intensity = energy;
  return m;
}
static t3_material *additive(uint32_t rgb) {
  t3_material *m = t3_mesh_basic_material_new(rgb);
  m->transparent = true, m->opacity = 0, m->depth_write = false, m->blending = 2;
  return m;
}
static void glide_to(glide *g, t3_vec3 to, float dur, float arc, float delay) {
  if (!g->placed) {
    g->pos = g->from = g->to = to;
    g->placed = true;
    g->moving = false;
    return;
  }
  float d = fabsf(to.x - g->to.x) + fabsf(to.y - g->to.y) + fabsf(to.z - g->to.z);
  if (d < 1e-4f) return;
  g->from = g->pos, g->to = to, g->t = -delay, g->dur = dur, g->arc = arc, g->moving = true;
}
static bool glide_step(glide *g, float dt) {
  if (!g->moving) return false;
  g->t += dt;
  float u = clampf(g->t / g->dur, 0, 1), e = ease(u);
  g->pos = lerp3(g->from, g->to, e);
  g->pos.y += g->arc * sinf(u * 3.14159f);
  if (u >= 1) {
    g->moving = false;
    g->pos = g->to;
    return true;
  }
  V.moving++;
  return false;
}

cw_vec2 view_to_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(V.camera, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

/* ── sounds (made in code) ───────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 2 ? 12 : 3) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 7919u + (uint32_t)kind * 104729u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case 0: v = noise * expf(-t * 70) * 0.5f + sinf(6.2832f * 1800 * t) * expf(-t * 90) * 0.1f; break;        /* a card slides */
    case 1: v = (sinf(6.2832f * 210 * t) * 0.6f + noise * 0.4f) * expf(-t * 38) * 0.7f; break;              /* a car sets down */
    case 2: v = (sinf(6.2832f * 587 * t) * 0.4f + sinf(6.2832f * 880 * t) * 0.3f + sinf(6.2832f * 1175 * t) * 0.2f) * expf(-t * 2.6f) * fminf(1, t * 60); break; /* a ticket joined */
    default: v = (sinf(6.2832f * 130 * t) * 0.7f + noise * 0.2f) * expf(-t * 18) * fminf(1, t * 200); /* a station */
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 8, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}
static void sfx(cw_sound s, float vol, float pitch) {
  if (V.sound_ok) cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch });
}

/* ── glyphs: each colour has its own shape, so a colour can be told apart without its hue ─── */

static void glyph(int c, cw_vec2 o, float s, cw_color ink) {
  cw_vec2 p[12];
  switch (c) {
  case 0: /* the engine: a lamp with rays */
    cw_r2d_circle(o, s * 0.34f, 24, ink);
    for (int k = 0; k < 8; k++) {
      float a = (float)k * 0.7854f;
      cw_r2d_line(cw_v2(o.x + cosf(a) * s * 0.5f, o.y + sinf(a) * s * 0.5f), cw_v2(o.x + cosf(a) * s * 0.8f, o.y + sinf(a) * s * 0.8f), s * 0.11f, ink);
    }
    break;
  case 1: cw_r2d_circle(o, s * 0.62f, 28, ink); break; /* a disc */
  case 2: /* a triangle */
    p[0] = cw_v2(o.x, o.y - s * 0.7f), p[1] = cw_v2(o.x + s * 0.68f, o.y + s * 0.5f), p[2] = cw_v2(o.x - s * 0.68f, o.y + s * 0.5f);
    cw_r2d_polygon(p, 3, ink);
    break;
  case 3: /* a star */
    for (int k = 0; k < 10; k++) {
      float a = -1.5708f + (float)k * 0.6283f, rr = k & 1 ? s * 0.32f : s * 0.75f;
      p[k] = cw_v2(o.x + cosf(a) * rr, o.y + sinf(a) * rr);
    }
    cw_r2d_fan(o, p, 10, true, ink);
    break;
  case 4: /* a diamond */
    p[0] = cw_v2(o.x, o.y - s * 0.72f), p[1] = cw_v2(o.x + s * 0.55f, o.y), p[2] = cw_v2(o.x, o.y + s * 0.72f), p[3] = cw_v2(o.x - s * 0.55f, o.y);
    cw_r2d_polygon(p, 4, ink);
    break;
  case 5: cw_r2d_rect(cw_rect_make(o.x - s * 0.52f, o.y - s * 0.52f, s * 1.04f, s * 1.04f), ink); break; /* a square */
  case 6: /* a cross */
    cw_r2d_rect(cw_rect_make(o.x - s * 0.2f, o.y - s * 0.68f, s * 0.4f, s * 1.36f), ink);
    cw_r2d_rect(cw_rect_make(o.x - s * 0.68f, o.y - s * 0.2f, s * 1.36f, s * 0.4f), ink);
    break;
  case 7: /* a hexagon */
    for (int k = 0; k < 6; k++) p[k] = cw_v2(o.x + cosf((float)k * 1.0472f) * s * 0.66f, o.y + sinf((float)k * 1.0472f) * s * 0.66f);
    cw_r2d_polygon(p, 6, ink);
    break;
  default: cw_r2d_circle_lines(o, s * 0.6f, s * 0.22f, 28, ink); break; /* a ring */
  }
}
static cw_color glyph_ink(int c) { return light_colour(c) ? hexc(0x2a2622, 1) : hexc(0xfbf7ee, 1); }

static cw_font font(void) { return cw_ui_font_sans(); }
static float text_w(const char *s, float size) { return cw_font_measure(font(), s, &(cw_text_style){ .size = size }).width; }
/* text with a halo: dark ink gets a pale halo (it lies on the light map), light text a dark one */
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  float w = text_w(s, size), ox = al == CW_ALIGN_CENTER ? w * 0.5f : al == CW_ALIGN_RIGHT ? w : 0;
  bool dark = c.r + c.g + c.b < 1.2f;
  cw_r2d_text(font(), s, cw_v2(x - ox, y), &(cw_text_style){ .size = size, .color = c, .outline_width = size * 0.12f,
                                                              .outline_color = dark ? cw_rgba(0.98f, 0.96f, 0.9f, 0.85f * c.a) : cw_rgba(0.05f, 0.04f, 0.03f, 0.85f * c.a) });
}
static void text_plain(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  float w = text_w(s, size), ox = al == CW_ALIGN_CENTER ? w * 0.5f : al == CW_ALIGN_RIGHT ? w : 0;
  cw_r2d_text(font(), s, cw_v2(x - ox, y), &(cw_text_style){ .size = size, .color = c });
}

/* ── card faces ──────────────────────────────────────────────────────── */

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  float w = px.x, h = px.y;
  if (face == FACE_DECK || face == FACE_TICKETS) {
    bool tk = face == FACE_TICKETS;
    cw_r2d_rect(cw_rect_make(0, 0, w, h), tk ? hexc(0xe9dcc0, 1) : hexc(0x1e2a44, 1));
    cw_color ln = tk ? hexc(0xcbb68c, 1) : hexc(0x2c3d60, 1);
    for (int i = 0; i < 14; i++) cw_r2d_line(cw_v2(0, (float)i * h / 13), cw_v2(w, (float)i * h / 13), 2, ln);
    cw_r2d_round_rect_lines(cw_rect_make(w * 0.04f, h * 0.06f, w * 0.92f, h * 0.88f), h * 0.06f, h * 0.025f, 8, hexc(tk ? 0x8a5a2a : 0xf2b84b, 1));
    if (tk) {
      cw_text_style st = { .size = h * 0.24f, .color = hexc(0x5a3a1a, 1) };
      cw_text_metrics m = cw_font_measure(font(), "TICKETS", &st);
      cw_r2d_text(font(), "TICKETS", cw_v2((w - m.width) * 0.5f, h * 0.36f), &st);
    } else {
      glyph(0, cw_v2(w * 0.5f, h * 0.5f), h * 0.36f, hexc(0xf2b84b, 1));
    }
    return;
  }
  int c = face - FACE_CARD0;
  if (c < 0 || c >= LL_NCOL) CW_FATAL("lampline: no card face %d", face);
  cw_color bg = hexc(CARD_HEX[c], 1), ink = glyph_ink(c);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hexc(0xf6f1e4, 1));
  cw_r2d_round_rect(cw_rect_make(w * 0.04f, h * 0.06f, w * 0.92f, h * 0.88f), h * 0.07f, 8, bg);
  if (c == LL_ENGINE) { /* the engine: a band of every colour under the lamp */
    for (int k = 1; k < LL_NCOL; k++) cw_r2d_rect(cw_rect_make(w * 0.04f + (float)(k - 1) * w * 0.115f, h * 0.76f, w * 0.115f, h * 0.12f), hexc(CARD_HEX[k], 1));
    glyph(0, cw_v2(w * 0.5f, h * 0.42f), h * 0.3f, hexc(0xf2b84b, 1));
  } else {
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.46f), h * 0.3f, 40, with_a(ink, 0.18f));
    glyph(c, cw_v2(w * 0.5f, h * 0.46f), h * 0.24f, ink);
  }
  const char *nm = c == LL_ENGINE ? "ENGINE" : ll_colour_name(c);
  char up[16];
  int i = 0;
  for (; nm[i] && i < 15; i++) up[i] = (char)(nm[i] >= 'a' && nm[i] <= 'z' ? nm[i] - 32 : nm[i]);
  up[i] = 0;
  cw_text_style st = { .size = h * 0.15f, .color = c == LL_ENGINE ? hexc(0xf6f1e4, 1) : ink };
  cw_text_metrics m = cw_font_measure(font(), up, &st);
  cw_r2d_text(font(), up, cw_v2((w - m.width) * 0.5f, c == LL_ENGINE ? h * 0.6f : h * 0.74f), &st);
}

/* ── pieces ──────────────────────────────────────────────────────────── */

/* Four recessed window lights, a running board and paired wheelsets.
 * Draw all the dark hardware in the existing window pass. The same mesh
 * serves every carriage, scaled along X to fit the painted route slot. */
static t3_geometry *coach_hardware(void) {
  enum { PANES = 4, BOXES = PANES + 1, SEG = 20, RINGS = 6,
         NV = BOXES * BK_BODY_VERTS + 4 * RINGS * SEG,
         NI = BOXES * BK_BODY_INDICES + 4 * (2*RINGS-3) * SEG * 3 };
  float pos[3*NV], nor[3*NV], scratch[3*BK_BODY_VERTS];
  uint32_t idx[NI];
  for (int i = 0; i < BOXES; i++) {
    int start = i * BK_BODY_VERTS;
    bool sill = i == PANES;
    t3_vec3 centre = sill ? v3(0,.089f,0) : v3(.198f*(i-1.5f),.194f,0);
    t3_vec3 half = sill ? v3(.487f,.012f,.179f) : v3(.077f,.034f,.164f);
    bk_mill_box(pos + 3*start, nor + 3*start, scratch, idx + i*BK_BODY_INDICES, start,
                centre, half, 0, (t3_color){1,1,1});
  }
  int n = BOXES*BK_BODY_VERTS, k = BOXES*BK_BODY_INDICES;
  const float radii[RINGS] = {.047f,.047f,.039f,.022f,.014f,0};
  const float depth[RINGS] = {.155f,.18f,.186f,.182f,.191f,.191f};
  for (int i = 0; i < 4; i++) {
    float side = i & 1 ? 1 : -1;
    for (int j = 0; j < RINGS; j++) {
      for (int s = 0; s < SEG; s++, n++) {
        float a = side*6.2831853f*s/SEG, x = cosf(a), y = sinf(a);
        pos[n*3] = (i & 2 ? .295f : -.295f) + 1.5f*x*radii[j];
        pos[n*3+1] = .103f + y*radii[j];
        pos[n*3+2] = side*depth[j];
        float axial = j == 0 ? 0 : j == 1 ? .6f : 1;
        float radial = j == 0 ? 1 : j == 1 ? .8f : 0;
        nor[n*3] = x*radial;
        nor[n*3+1] = y*radial;
        nor[n*3+2] = side*axial;
        if (j == RINGS-1) continue;
        int next = s+1 == SEG ? n+1-SEG : n+1;
        idx[k++] = n, idx[k++] = next, idx[k++] = n+SEG;
        if (j < RINGS-2) { idx[k++] = next, idx[k++] = next+SEG, idx[k++] = n+SEG; }
      }
    }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, n, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nor, n, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, k, 1));
  t3_geometry_compute_bounding_sphere(g);
  return g;
}
/* A rail car carries its company colour across the roof and sides. */
static cw_node make_car(cw_node parent, t3_material *body, bool lamp, float len) {
  cw_node g = group(parent, "Car");
  cw_node base = mesh_node(g, "Base", V.box, V.cream_mat, true, true);
  cw_node3d_set_scale(base, v3(len, 0.07f, 0.44f));
  cw_node3d_set_position(base, v3(0, 0.035f, 0));
  cw_node b = mesh_node(g, "Body", V.box, body, true, true);
  cw_node3d_set_scale(b, v3(len * 0.94f, 0.2f, 0.32f));
  cw_node3d_set_position(b, v3(0, 0.15f, 0));
  cw_node r = mesh_node(g, "Roof", V.box, body, true, true); /* the roof in the company's paint: the colour reads from above */
  cw_node3d_set_scale(r, v3(len * 0.86f, 0.05f, 0.26f));
  cw_node3d_set_position(r, v3(0, 0.275f, 0));
  cw_node band = mesh_node(g, "Windows", V.hardware, V.roof_mat, false, true);
  cw_node3d_set_scale(band, v3(len, 1, 1));
  if (lamp) {
    cw_node l = mesh_node(g, "Lamp", V.lamp_geo, V.lamp_mat, false, false);
    cw_node3d_set_position(l, v3(len * 0.47f + 0.02f, 0.17f, 0));
  }
  return g;
}
static cw_node make_station(cw_node parent, t3_material *walls) {
  cw_node g = group(parent, "Station");
  cw_node w = mesh_node(g, "Walls", V.box, walls, true, true);
  cw_node3d_set_scale(w, v3(0.42f, 0.24f, 0.3f));
  cw_node3d_set_position(w, v3(0, 0.12f, 0));
  cw_node r = mesh_node(g, "Roof", V.roof_geo, V.tile_mat, true, true);
  cw_node3d_set_rotation(r, v3(0, 0, 1.5708f));
  cw_node3d_set_position(r, v3(0, 0.3f, 0));
  cw_node3d_set_scale(r, v3(0.55f, 0.5f, 0.5f));
  cw_node post = mesh_node(g, "Post", V.box, V.roof_mat, true, true);
  cw_node3d_set_scale(post, v3(0.035f, 0.42f, 0.035f));
  cw_node3d_set_position(post, v3(0.3f, 0.21f, 0.14f));
  cw_node l = mesh_node(g, "Lamp", V.lamp_geo, V.lamp_mat, false, false);
  cw_node3d_set_position(l, v3(0.3f, 0.45f, 0.14f));
  cw_node3d_set_scale(l, v3(1.5f, 1.5f, 1.5f));
  return g;
}

/* a pile of cards: a block with a card on top */
static cw_node make_pile(cw_node parent, const char *name, int face, t3_vec3 at, cw_node *top) {
  cw_node g = group(parent, name);
  t3_material *edge = matte(0xe8e0cc, 0.9f);
  cw_node b = mesh_node(g, "Block", V.box, edge, true, true);
  cw_node3d_set_scale(b, v3(LY_CARD_W * 0.98f, 1.0f, LY_CARD_H * 0.98f));
  cw_node3d_set_position(b, v3(0, 0.5f, 0));
  t3_release(edge);
  cw_node3d_set_position(g, at);
  bk_card_desc cd = { .width = LY_CARD_W, .height = LY_CARD_H, .thickness = 0.02f, .corner = 0.1f, .front = face, .back = -1, .face_px = 240 };
  *top = bk_card_new(parent, name, &cd);
  return g;
}
static void pile_height(cw_node pile, cw_node top, t3_vec3 at, int cards) {
  float h = 0.02f + 0.006f * (float)cards; /* a full deck stays low: a tall one stood over the market's fifth card */
  cw_node3d_set_scale(pile, v3(1, h, 1));
  cw_node3d_set_position(top, v3(at.x, h + 0.012f, at.z));
  show(pile, cards > 0), show(top, cards > 0);
}

/* ── the scene ───────────────────────────────────────────────────────── */

void view_init(cw_tree *t) {
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) V.world = cw_tree_root(t);
  V.camera = cw_node_get(V.world, "Camera");
  if (!cw_node_valid(V.camera)) CW_FATAL("lampline: main.cwscene has no Camera");
  V.root = group(V.world, "Table");
  bk_cards_init(t, paint, NULL);
  V.hardware = coach_hardware();
  V.box = bk_bevel_box(1, 1, 1);
  V.lamp_geo = t3_sphere_geometry_new(0.045f, 12, 8);
  V.ring_geo = t3_ring_geometry_new(0.36f, 0.48f, 40, 1);
  V.roof_geo = t3_cylinder_geometry_new(0.5f, 0.5f, 1.0f, 3, 1, false);
  V.roof_mat = matte(0x252836, 0.32f);
  V.lamp_mat = glow(0xffd889, 0.5f, 3.0f);
  V.stone_mat = matte(0xcfc6b0, 0.9f);
  V.tile_mat = matte(0x9a4a2a, 0.8f); /* clay roof tiles */
  V.cream_mat = matte(0xf4ecd8, 0.7f);  /* the cream base a company's cars stand on */
  for (int p = 0; p < LL_MAX_P; p++) V.seat_mat[p] = painted(seat_hex(p));
  /* the table: pale oak */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = matte(0x8c7c6c, 0.7f); /* a darker oak than the pale map, so the board stands off the table */
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(90, 60, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 6;
  }
  cw_node table = mesh_node(V.root, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(wood);
  /* the board: a slab with a painted face */
  t3_material *edge = matte(0x6b4a2e, 0.75f);
  t3_geometry *bg = bk_bevel_box(LY_BOARD_W + 0.4f, LY_BOARD_Y - 0.01f, LY_BOARD_D + 0.4f);
  cw_node slab = mesh_node(V.root, "BoardSlab", bg, edge, true, true);
  cw_node3d_set_position(slab, v3(0, (LY_BOARD_Y - 0.01f) * 0.5f, 0));
  t3_release(bg);
  V.board_mat = matte(0xffffff, 0.9f);
  t3_material_set_map(V.board_mat, texture("textures/board_europe.png"));
  t3_geometry *pg = t3_plane_geometry_new(LY_BOARD_W, LY_BOARD_D, 1, 1);
  flip_v(pg);
  cw_node face = mesh_node(V.root, "BoardFace", pg, V.board_mat, false, true);
  cw_node3d_set_rotation(face, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(face, v3(0, LY_BOARD_Y, 0));
  t3_release(pg);
  /* the wing: a felt tray under the market, the deck, the tickets and the station stand */
  t3_material *felt = matte(0x2f4a3a, 0.95f);
  t3_geometry *tray = bk_bevel_box(3.0f, 0.04f, 14.4f);
  cw_node tr = mesh_node(V.root, "Tray", tray, felt, false, true);
  cw_node3d_set_position(tr, v3(LY_WING_X, 0.02f, 0.05f));
  t3_release(tray), t3_release(felt), t3_release(edge);
  bk_card_desc cd = { .width = LY_CARD_W, .height = LY_CARD_H, .thickness = 0.02f, .corner = 0.1f, .front = FACE_CARD0, .back = -1, .face_px = 240 };
  for (int k = 0; k < LL_MARKET; k++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Market%d", k);
    V.market[k] = bk_card_new(V.root, nm, &cd);
    V.market_face[k] = -1;
    show(V.market[k], false);
  }
  V.deck = make_pile(V.root, "Deck", FACE_DECK, ly_deck(), &V.deck_top);
  V.tickets = make_pile(V.root, "TicketPile", FACE_TICKETS, ly_tickets(), &V.tickets_top);
  t3_material *grey = painted(0xe8dfc8);
  V.stand = make_station(V.root, grey);
  t3_release(grey);
  cw_node3d_set_position(V.stand, v3(LY_WING_X, 0.04f, ly_station_stand().z));
  cw_node3d_set_scale(V.stand, v3(1.6f, 1.6f, 1.6f));
  /* ghosts: a company's cars and station, see-through, for the move under the cursor */
  for (int p = 0; p < LL_MAX_P; p++) {
    for (int k = 0; k < GHOSTS; k++) {
      V.ghost_car[p][k] = make_car(V.root, V.seat_mat[p], k == 0, 1.0f);
      show(V.ghost_car[p][k], false);
    }
    V.ghost_station[p] = make_station(V.root, V.seat_mat[p]);
    show(V.ghost_station[p], false);
  }
  /* rings under the cities of the tickets of the company to move */
  for (int c = 0; c < LL_MAX_CITY; c++) {
    V.ring_mat[c] = additive(0xffffff);
    V.ring[c] = mesh_node(V.root, "TicketRing", V.ring_geo, V.ring_mat[c], false, false);
    cw_node3d_set_rotation(V.ring[c], v3(-1.5708f, 0, 0));
    show(V.ring[c], false);
  }
  V.map_shown = -1;
  bk_deltas_init(&V.deltas);
  V.snd_card = synth(0);
  V.snd_clack = synth(1);
  V.snd_chime = synth(2);
  V.snd_thunk = synth(3);
  V.sound_ok = true;
  ll_tips_init();
}

static void free_pieces(void) {
  for (int r = 0; r < LL_MAX_ROUTE; r++) {
    for (int k = 0; k < MAX_CARS; k++)
      if (cw_node_valid(V.car[r][k])) cw_node_free(V.car[r][k]), V.car[r][k] = (cw_node){ 0 };
    V.car_t[r] = -1;
  }
  for (int p = 0; p < LL_MAX_P; p++)
    for (int k = 0; k < LL_STATIONS; k++)
      if (cw_node_valid(V.station[p][k])) cw_node_free(V.station[p][k]), V.station[p][k] = (cw_node){ 0 };
}

/* lay the table out for a map: its picture on the board, a ribbon over every route for the highlight */
static void apply_map(int map) {
  ll_use_map(map);
  const ll_map *m = &LL_MAPS[map];
  char path[64];
  snprintf(path, sizeof path, "textures/board_%s.png", m->key);
  t3_material_set_map(V.board_mat, texture(path));
  free_pieces();
  for (int r = 0; r < LL_MAX_ROUTE; r++) {
    if (cw_node_valid(V.ribbon[r])) cw_node_free(V.ribbon[r]), V.ribbon[r] = (cw_node){ 0 };
    V.ribbon_a[r] = 0;
    if (r >= m->nroute) continue;
    t3_vec3 a, b;
    ly_route_line(r, &a, &b);
    float len = sqrtf((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
    t3_geometry *g = t3_plane_geometry_new(len + 0.1f, LY_SLOT_W + 0.22f, 1, 1);
    if (!V.ribbon_mat[r]) V.ribbon_mat[r] = additive(0xfff1b0);
    V.ribbon[r] = mesh_node(V.root, "Ribbon", g, V.ribbon_mat[r], false, false);
    t3_release(g);
    cw_node3d_set_rotation(V.ribbon[r], v3(-1.5708f, 0, atan2f(-(b.z - a.z), b.x - a.x)));
    cw_node3d_set_position(V.ribbon[r], v3((a.x + b.x) * 0.5f, LY_BOARD_Y + 0.006f, (a.z + b.z) * 0.5f));
    show(V.ribbon[r], false);
  }
  for (int c = 0; c < LL_MAX_CITY; c++) {
    V.ring_a[c] = 0;
    show(V.ring[c], false);
    if (c < m->ncity) cw_node3d_set_position(V.ring[c], v3(m->city[c].x, LY_BOARD_Y + 0.01f, m->city[c].z));
  }
  V.map_shown = map;
}

void view_start(const tg_game *g) {
  free_pieces();
  V.players = 0;
  V.beat_seen = g->beat.serial;
  V.banner[0] = 0;
  V.last[0] = 0;
  for (int i = 0; i < 6; i++) V.fly[i].t = -1;
  for (int k = 0; k < LL_MARKET; k++) V.market_g[k] = (glide){ 0 }, V.market_face[k] = -1, show(V.market[k], false);
  bk_deltas_init(&V.deltas);
  for (int p = 0; p < LL_MAX_P; p++) bk_counter_init(&V.score[p], 0);
  /* the camera: the whole board and the wing, from the players' side */
  cw_node3d_set_position(V.camera, v3(1.25f, 31.6f, 13.9f));
  cw_node3d_look_at(V.camera, v3(1.25f, 0, 1.95f), v3(0, 1, 0));
}

/* ── following the table ─────────────────────────────────────────────── */

static void banner(const char *msg, uint32_t col) {
  snprintf(V.banner, sizeof V.banner, "%s", msg);
  V.banner_rgba = col;
  V.banner_t = 0;
}
static const char *seat_name(const tg_game *g, int p, char *buf, size_t cap) {
  (void)g;
  snprintf(buf, cap, "%s", tg_seat_name(p));
  return buf;
}
static void add_fly(int colour, int seat, t3_vec3 from) {
  for (int i = 0; i < 6; i++)
    if (V.fly[i].t < 0) {
      V.fly[i].colour = colour, V.fly[i].seat = seat, V.fly[i].t = 0, V.fly[i].from = from;
      return;
    }
}

static void place_cars(int r, int p, float t0) {
  const ll_route *x = &LL_MAP->route[r];
  for (int k = 0; k < x->len && k < MAX_CARS; k++) {
    if (cw_node_valid(V.car[r][k])) cw_node_free(V.car[r][k]);
    float len, yaw;
    t3_vec3 at = ly_slot(r, k, &len, &yaw);
    V.car[r][k] = make_car(V.root, V.seat_mat[p], k == x->len - 1, len + LY_SLOT_GAP * 0.5f);
    cw_node3d_set_rotation(V.car[r][k], v3(0, yaw, 0));
    cw_node3d_set_position(V.car[r][k], at);
  }
  V.car_t[r] = t0;
}

static void on_beat(const tg_game *g) {
  const tg_beat *b = &g->beat;
  const ll_state *a = &b->before, *z = &b->after;
  int kind = bk_move_field(b->move, 0), x = bk_move_field(b->move, 1);
  char msg[160], nm[48];
  int p = a->cur;
  if (kind < LL_M_CARD && b->seat >= 0) {
    const char *who = seat_name(g, p, nm, sizeof nm);
    switch (kind) {
    case LL_M_TAKE: snprintf(V.last, sizeof V.last, "%s took the %s card", who, a->market[x] == LL_ENGINE ? "engine" : ll_colour_name(a->market[x])); break;
    case LL_M_DECK: snprintf(V.last, sizeof V.last, "%s drew from the deck", who); break;
    case LL_M_TICKETS: snprintf(V.last, sizeof V.last, "%s draws tickets", who); break;
    case LL_M_KEEP: snprintf(V.last, sizeof V.last, "%s kept %s to %s", who, LL_MAP->city[LL_MAP->ticket[x].a].name, LL_MAP->city[LL_MAP->ticket[x].b].name); break;
    case LL_M_RETURN: snprintf(V.last, sizeof V.last, "%s sent a ticket back", who); break;
    case LL_M_PASS: snprintf(V.last, sizeof V.last, "%s passed", who); break;
    default: break;
    }
  }
  switch (kind) {
  case LL_M_TAKE:
    add_fly(a->market[x], p, ly_market(x));
    sfx(V.snd_card, 0.6f, 1.0f);
    break;
  case LL_M_CARD:
    if (a->ch == LL_CH_DRAW) add_fly(x, p, ly_deck()), sfx(V.snd_card, 0.5f, 0.9f);
    else if (a->ch == LL_CH_TUNNEL) sfx(V.snd_card, 0.6f, 0.8f);
    if (z->ev[0] == LL_EV_WIPE && a->ch != LL_CH_MARKET) banner("Three engines face up: the market is laid out again", 0xf2b84bff);
    break;
  default: break;
  }
  /* a claim landed (a plain claim, or a tunnel paid or with nothing to add) */
  for (int r = 0; r < LL_MAP->nroute; r++)
    if (a->owner[r] < 0 && z->owner[r] >= 0) {
      place_cars(r, z->owner[r], 0);
      snprintf(V.last, sizeof V.last, "%s claimed %s to %s", seat_name(g, z->owner[r], nm, sizeof nm), LL_MAP->city[LL_MAP->route[r].a].name, LL_MAP->city[LL_MAP->route[r].b].name);
      int pts = ll_route_points(LL_MAP->route[r].len);
      bk_deltas_add(&V.deltas, view_to_screen(ly_route_mid(r)), pts, bk_seat_color(z->owner[r]));
      sfx(V.snd_clack, 0.7f, 1.0f);
      cw_input_rumble(g->ctl[z->owner[r]], 0.25f, 0.15f, 120);
      for (int t = 0; t < LL_MAP->nticket; t++)
        if (z->tk[t] == LL_TK_HELD + z->owner[r] && !ll_ticket_joined(a, z->owner[r], t) && ll_ticket_joined(z, z->owner[r], t)) {
          snprintf(msg, sizeof msg, "%s joins %s to %s: +%d at the end", seat_name(g, z->owner[r], nm, sizeof nm),
                   LL_MAP->city[LL_MAP->ticket[t].a].name, LL_MAP->city[LL_MAP->ticket[t].b].name, LL_MAP->ticket[t].value);
          banner(msg, 0xfff0c0ff);
          sfx(V.snd_chime, 0.6f, 1.0f);
        }
    }
  if (z->ev[0] == LL_EV_TUNNEL_FAIL && kind == LL_M_TUNNEL_DROP) {
    snprintf(msg, sizeof msg, "%s gives the tunnel up and takes the cards back", seat_name(g, p, nm, sizeof nm));
    banner(msg, 0xe0c8a8ff);
  }
  if (a->phase != LL_PH_TUNNEL && z->phase == LL_PH_TUNNEL) {
    snprintf(msg, sizeof msg, "The tunnel asks %d more card%s", z->tun_extra, z->tun_extra == 1 ? "" : "s");
    banner(msg, 0xf0b070ff);
  }
  for (int q = 0; q < z->players; q++)
    for (int k = 0; k < LL_STATIONS; k++)
      if (a->station[q][k] < 0 && z->station[q][k] >= 0) {
        V.station_t[q][k] = 0.0001f;
        snprintf(V.last, sizeof V.last, "%s built a station in %s", seat_name(g, q, nm, sizeof nm), LL_MAP->city[z->station[q][k]].name);
        sfx(V.snd_thunk, 0.7f, 1.0f);
        snprintf(msg, sizeof msg, "%s builds a station in %s", seat_name(g, q, nm, sizeof nm), LL_MAP->city[z->station[q][k]].name);
        banner(msg, seat_hex(q) << 8 | 0xff);
      }
  if (!a->last_round && z->last_round) {
    snprintf(msg, sizeof msg, "%s is down to %d trains: one last turn each", seat_name(g, a->cur, nm, sizeof nm), z->trains[a->cur]);
    banner(msg, 0xffd080ff);
  }
  if (a->phase != LL_PH_OVER && z->phase == LL_PH_OVER) sfx(V.snd_chime, 0.8f, 0.8f);
}

static void update_wing(const ll_state *s, float dt) {
  for (int k = 0; k < LL_MARKET; k++) {
    int c = s->market[k];
    bool on = c != LL_SLOT_EMPTY;
    show(V.market[k], on || V.market_g[k].moving);
    t3_vec3 home = ly_market(k);
    if (on && V.market_face[k] != c) {
      if (V.market_face[k] >= 0 || V.market_g[k].placed) { /* a new card slides out of the deck */
        V.market_g[k].placed = true;
        V.market_g[k].pos = V.market_g[k].to = v3(ly_deck().x, 0.4f, ly_deck().z);
        glide_to(&V.market_g[k], home, 0.45f, 0.5f, 0);
      } else {
        glide_to(&V.market_g[k], home, 0, 0, 0);
      }
      bk_card_set_front(V.market[k], FACE_CARD0 + c);
      V.market_face[k] = c;
    }
    if (!on) V.market_face[k] = -1;
    if (!V.market_g[k].placed) glide_to(&V.market_g[k], home, 0, 0, 0);
    glide_step(&V.market_g[k], dt);
    cw_node3d_set_position(V.market[k], V.market_g[k].pos);
  }
  pile_height(V.deck, V.deck_top, ly_deck(), ll_deck_count(s));
  pile_height(V.tickets, V.tickets_top, ly_tickets(), ll_tickets_left(s));
}

void view_update(const tg_game *g, float dt) {
  V.moving = 0;
  V.time += dt;
  int want = g->match ? g->map : g->setup_map;
  if (want != V.map_shown) apply_map(want);
  if (!g->match) {
    for (int r = 0; r < LL_MAX_ROUTE; r++)
      if (cw_node_valid(V.ribbon[r])) show(V.ribbon[r], false);
    for (int k = 0; k < LL_MARKET; k++) show(V.market[k], false);
    return;
  }
  const ll_state *s = &g->shown;
  if (g->beat.serial != V.beat_seen) {
    V.beat_seen = g->beat.serial;
    on_beat(g);
  }
  /* cars: those on the table at the start of a view (a replay) appear at once; new ones drop in, one after another */
  for (int r = 0; r < LL_MAP->nroute; r++) {
    if (s->owner[r] >= 0 && !cw_node_valid(V.car[r][0])) place_cars(r, s->owner[r], 1);
    if (!cw_node_valid(V.car[r][0])) continue;
    int n = LL_MAP->route[r].len;
    if (V.car_t[r] < 1) {
      V.car_t[r] += dt * 1.3f;
      V.moving++;
    }
    for (int k = 0; k < n && k < MAX_CARS; k++) {
      float u = clampf((V.car_t[r] * (1.0f + 0.5f) - (float)k * 0.5f / (float)n) * 1.6f, 0, 1);
      float yaw;
      t3_vec3 at = ly_slot(r, k, NULL, &yaw);
      float bounce = u < 1 ? (1 - u * u) * 1.3f : 0;
      cw_node3d_set_position(V.car[r][k], v3(at.x, at.y + bounce, at.z));
      show(V.car[r][k], u > 0);
    }
  }
  /* stations rise out of the board */
  for (int p = 0; p < s->players; p++)
    for (int k = 0; k < LL_STATIONS; k++) {
      int c = s->station[p][k];
      if (c < 0) continue;
      if (!cw_node_valid(V.station[p][k])) {
        V.station[p][k] = make_station(V.root, V.seat_mat[p]);
        if (V.station_t[p][k] <= 0) V.station_t[p][k] = 1;
      }
      if (V.station_t[p][k] < 1) V.station_t[p][k] = fminf(1, V.station_t[p][k] + dt * 1.8f), V.moving++;
      float e = ease(V.station_t[p][k]);
      t3_vec3 at = ly_city(c);
      cw_node3d_set_position(V.station[p][k], v3(at.x + 0.34f, at.y + (1 - e) * 1.2f, at.z - 0.3f));
      cw_node3d_set_scale(V.station[p][k], v3(1.3f, 1.3f, 1.3f));
    }
  update_wing(s, dt);
  /* the highlight: every route the company may claim glows a little, the one under the cursor more */
  int t = tg_cursor(g);
  bool live = !g->over && !tg_busy(g) && !g->dirty && g->mode != UI_SETUP;
  bool person = g->turn >= 0 && !tg_cpu(g, g->turn);
  int cur_route = -1, cur_city = -1;
  if (live && t >= 0 && t < g->ntargets) {
    if (g->target[t].kind == TG_ROUTE) cur_route = g->target[t].value;
    if (g->target[t].kind == TG_CITY) cur_city = g->target[t].value;
  }
  if (s->phase == LL_PH_PAY && s->pay_kind == LL_PAY_CLAIM) cur_route = s->pay_target;
  if (s->phase == LL_PH_PAY && s->pay_kind == LL_PAY_STATION) cur_city = s->pay_target;
  if ((s->phase == LL_PH_TUNNEL || s->ch == LL_CH_TUNNEL) && s->tun_route >= 0) cur_route = s->tun_route;
  for (int r = 0; r < LL_MAP->nroute; r++) {
    float want_a = 0;
    if (live && (person || g->fast)) {
      for (int i = 0; i < g->ntargets; i++)
        if (g->target[i].kind == TG_ROUTE && g->target[i].value == r) want_a = 0.22f;
    }
    if (r == cur_route) want_a = 0.55f + 0.08f * sinf(V.time * 2.4f);
    V.ribbon_a[r] += (want_a - V.ribbon_a[r]) * clampf(dt * 6, 0, 1);
    show(V.ribbon[r], V.ribbon_a[r] > 0.01f);
    V.ribbon_mat[r]->opacity = V.ribbon_a[r];
  }
  /* the ghost cars and station of the company to move */
  for (int p = 0; p < LL_MAX_P; p++) {
    for (int k = 0; k < GHOSTS; k++) show(V.ghost_car[p][k], false);
    show(V.ghost_station[p], false);
  }
  int mover = s->cur;
  if (cur_route >= 0 && s->owner[cur_route] < 0 && mover >= 0 && mover < s->players) {
    int n = LL_MAP->route[cur_route].len;
    for (int k = 0; k < n && k < GHOSTS; k++) {
      float len, yaw;
      t3_vec3 at = ly_slot(cur_route, k, &len, &yaw);
      cw_node gc = V.ghost_car[mover][k];
      cw_node3d_set_position(gc, v3(at.x, at.y + 0.02f + 0.04f * sinf(V.time * 3 + (float)k * 0.5f), at.z));
      cw_node3d_set_rotation(gc, v3(0, yaw, 0));
      cw_node3d_set_scale(gc, v3(len + LY_SLOT_GAP * 0.5f, 1, 1));
      show(gc, true);
    }
  }
  if (cur_city >= 0 && mover >= 0 && mover < s->players) {
    t3_vec3 at = ly_city(cur_city);
    cw_node3d_set_position(V.ghost_station[mover], v3(at.x + 0.34f, at.y + 0.03f, at.z - 0.3f));
    cw_node3d_set_scale(V.ghost_station[mover], v3(1.3f, 1.3f, 1.3f));
    show(V.ghost_station[mover], true);
  }
  static bool ghosted = false;
  if (!ghosted) {
    ghosted = true;
    for (int p = 0; p < LL_MAX_P; p++) {
      for (int k = 0; k < GHOSTS; k++)
        if (!bk_ghost_set(V.ghost_car[p][k], 0.55f)) CW_FATAL("lampline: a ghost car has no mesh");
      if (!bk_ghost_set(V.ghost_station[p], 0.55f)) CW_FATAL("lampline: the ghost station has no mesh");
    }
  }
  /* rings under the cities of the mover's tickets not yet joined (or the ticket under the cursor on offer) */
  bool want_ring[LL_MAX_CITY] = { false };
  if (!g->over && mover >= 0 && mover < s->players) {
    for (int k = 0; k < LL_MAP->nticket; k++)
      if (s->tk[k] == LL_TK_HELD + mover && !ll_ticket_joined(s, mover, k)) want_ring[LL_MAP->ticket[k].a] = want_ring[LL_MAP->ticket[k].b] = true;
    if (live && t >= 0 && t < g->ntargets && (g->target[t].kind == TG_KEEP || g->target[t].kind == TG_RETURN)) {
      int k = g->target[t].value;
      want_ring[LL_MAP->ticket[k].a] = want_ring[LL_MAP->ticket[k].b] = true;
    }
  }
  uint32_t rc = mover >= 0 && mover < LL_MAX_P ? seat_hex(mover) : 0xffffff;
  for (int c = 0; c < LL_MAP->ncity; c++) {
    float wa = want_ring[c] ? 0.8f : 0;
    V.ring_a[c] += (wa - V.ring_a[c]) * clampf(dt * 4, 0, 1);
    show(V.ring[c], V.ring_a[c] > 0.01f);
    V.ring_mat[c]->opacity = V.ring_a[c];
    V.ring_mat[c]->color = (t3_color){ ((rc >> 16) & 255) / 255.0f * 1.3f, ((rc >> 8) & 255) / 255.0f * 1.3f, (rc & 255) / 255.0f * 1.3f };
  }
  for (int i = 0; i < 6; i++)
    if (V.fly[i].t >= 0) {
      V.fly[i].t += dt * 1.7f;
      V.moving++;
      if (V.fly[i].t >= 1) V.fly[i].t = -1;
    }
  for (int p = 0; p < s->players; p++) {
    bk_counter_set(&V.score[p], s->score[p]);
    bk_counter_update(&V.score[p], dt);
  }
  bk_deltas_update(&V.deltas, dt);
  V.banner_t += dt;
  V.players = s->players;
}

int view_moving(void) { return V.moving; }

/* ── HUD ─────────────────────────────────────────────────────────────── */

static float snap(float v) { return 2 * roundf(v * 0.5f); }
static void panel(float x, float y, float w, float h, float a) {
  cw_rect r = { snap(x), snap(y), snap(w), snap(h) };
  cw_r2d_round_rect(r, fminf(h * 0.16f, 12), 6, cw_rgba(0.97f, 0.94f, 0.87f, 0.94f * a));
  cw_r2d_round_rect_lines(r, fminf(h * 0.16f, 12), 2, 6, cw_rgba(0.35f, 0.25f, 0.15f, 0.55f * a));
}
static void dark_panel(float x, float y, float w, float h, float a) {
  cw_rect r = { snap(x), snap(y), snap(w), snap(h) };
  cw_r2d_round_rect(r, fminf(h * 0.2f, 12), 6, cw_rgba(0.12f, 0.1f, 0.08f, 0.86f * a));
}
static const cw_color INK = { 0.16f, 0.12f, 0.09f, 1 };
static const cw_color INK_SOFT = { 0.38f, 0.32f, 0.26f, 1 };

/* a small card: the colour, its shape and a count */
static void mini_card(float x, float y, float w, float h, int c, int count, float a) {
  cw_rect r = { snap(x), snap(y), snap(w), snap(h) };
  cw_r2d_round_rect(r, 4, 4, with_a(hexc(CARD_HEX[c], 1), count ? a : 0.25f * a));
  if (c == 8 || c == 3) cw_r2d_round_rect_lines(r, 4, 1.5f, 4, with_a(hexc(0x8a8070, 1), a));
  glyph(c, cw_v2(x + w * 0.3f, y + h * 0.5f), h * 0.3f, with_a(c == LL_ENGINE ? hexc(0xf2b84b, 1) : glyph_ink(c), count ? a : 0.3f * a));
  char n[8];
  snprintf(n, sizeof n, "%d", count);
  text_plain(n, x + w * 0.72f, y + h * 0.5f - h * 0.36f, h * 0.68f, with_a(c == LL_ENGINE ? hexc(0xf6f1e4, 1) : glyph_ink(c), count ? a : 0.3f * a), CW_ALIGN_CENTER);
}

/* the companies' panels share the strip under the map (166u tall, it cannot grow without covering the map):
 * fewer companies lay a panel out wider and everything on it grows with it (bk_seat_areas with the panel's
 * reflowed shapes): at two the tickets stand beside the hand, at three a panel keeps three ticket rows. Published
 * as bk.seat_scale, bk.seat_cover (the share of the screen the panels cover) and bk.seat_rects (x, y, w, h). */
static float SEAT_SCALE, SEAT_COVER, SEAT_RECTS[16];
enum { SHAPE_FOUR, SHAPE_BESIDE, SHAPE_THREE_ROWS };
#define BESIDE_W 250.0f /* the hand's part of a panel whose tickets stand beside it (u at the panel's scale) */
static void seat_areas(int n, float u, bk_seat_area out[4]) {
  static bool published;
  if (!published) {
    published = true;
    cw_debug_f32("bk.seat_scale", &SEAT_SCALE);
    cw_debug_f32("bk.seat_cover", &SEAT_COVER);
    cw_debug_f32_array("bk.seat_rects", SEAT_RECTS, 16);
  }
  cw_vec2 sz = cw_r2d_canvas_size();
  bk_seat_layout L = { .space = { 10 * u, sz.y - 172 * u, sz.x - 20 * u, 166 * u }, .w = (sz.x - 20 * u - 24 * u) / 4, .h = 166 * u, .gap = 8 * u,
                       .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 1, .nshapes = 2, .shape = { { 480 * u, 126 * u }, { 360 * u, 144 * u } } };
  SEAT_SCALE = bk_seat_areas(&L, n, out);
  SEAT_COVER = 0;
  memset(SEAT_RECTS, 0, sizeof SEAT_RECTS);
  for (int i = 0; i < n; i++) {
    SEAT_COVER += out[i].r.w * out[i].r.h / (sz.x * sz.y);
    SEAT_RECTS[i * 4] = out[i].r.x, SEAT_RECTS[i * 4 + 1] = out[i].r.y, SEAT_RECTS[i * 4 + 2] = out[i].r.w, SEAT_RECTS[i * 4 + 3] = out[i].r.h;
  }
}

/* the companies along the bottom: name, score, trains, stations, the open hand and the open tickets */
static void hud_seats(const tg_game *g, float u0) {
  const ll_state *s = &g->shown;
  int n = s->players;
  bk_seat_area A[4];
  seat_areas(n, u0, A);
  for (int p = 0; p < n; p++) {
    float x = A[p].r.x, y = A[p].r.y, w = A[p].r.w, h = A[p].r.h, u = u0 * A[p].scale;
    int shape = A[p].shape;
    float hw = shape == SHAPE_BESIDE ? BESIDE_W * u : w; /* the hand's width */
    bool turn = !g->over && s->cur == p;
    panel(x, y, w, h, 1);
    LL_TIPGEO.seat[p] = (cw_rect){ x, y, w, h }, LL_TIPGEO.pieces[p] = (cw_rect){ x, y + 31 * u, w, 22 * u }, LL_TIPGEO.nticket[p] = 0; /* tips.c */
    cw_color sc = bk_seat_color(p);
    cw_r2d_round_rect((cw_rect){ snap(x), snap(y), snap(w), snap(7 * u) }, 3, 4, sc);
    if (turn) cw_r2d_round_rect_lines((cw_rect){ snap(x - 3 * u), snap(y - 3 * u), snap(w + 6 * u), snap(h + 6 * u) }, 12, 3 * u, 6, sc);
    char line[96], nm[48];
    text_plain(seat_name(g, p, nm, sizeof nm), x + 10 * u, y + 10 * u, 17 * u, INK, CW_ALIGN_LEFT);
    if (tg_cpu(g, p)) /* a computer's level, smaller, after its name */
      text_plain(tg_level_name(g->level[p]), x + 16 * u + text_w(nm, 17 * u), y + 12 * u, 14 * u, INK_SOFT, CW_ALIGN_LEFT);
    snprintf(line, sizeof line, "%d", bk_counter_value(&V.score[p]));
    text_plain(line, x + w - 10 * u, y + 6 * u, 26 * u, INK, CW_ALIGN_RIGHT);
    text_plain("points", x + w - 14 * u - text_w(line, 26 * u), y + 13 * u, 15 * u, INK_SOFT, CW_ALIGN_RIGHT);
    /* trains and stations */
    float ty = y + 33 * u;
    cw_r2d_round_rect((cw_rect){ x + 10 * u, ty + 3 * u, 22 * u, 12 * u }, 3, 4, sc);
    snprintf(line, sizeof line, "%d trains", s->trains[p]);
    text_plain(line, x + 37 * u, ty, 16 * u, s->trains[p] <= 6 ? hexc(0xa02a1a, 1) : INK, CW_ALIGN_LEFT);
    float sx = x + 47 * u + text_w(line, 16 * u);
    for (int k = 0; k < LL_STATIONS; k++) {
      bool left = k >= s->stations_built[p];
      cw_vec2 hp[5] = { { sx + (float)k * 20 * u, ty + 17 * u }, { sx + (float)k * 20 * u + 14 * u, ty + 17 * u }, { sx + (float)k * 20 * u + 14 * u, ty + 8 * u },
                        { sx + (float)k * 20 * u + 7 * u, ty + 2 * u }, { sx + (float)k * 20 * u, ty + 8 * u } };
      if (left) cw_r2d_polygon(hp, 5, sc);
      else cw_r2d_polygon_lines(hp, 5, 1.5f, INK_SOFT);
    }
    text_plain("stations", sx + 62 * u, ty, 15 * u, INK_SOFT, CW_ALIGN_LEFT);
    /* the hand: nine small cards with counts (two rows of five and four when the tickets stand beside it) */
    int per = shape == SHAPE_BESIDE ? 5 : 9;
    float cw9 = (hw - 20 * u - (float)(per - 1) * 3 * u) / (float)per, ch = 24 * u, cy = y + 56 * u;
    for (int c = 0; c < LL_NCOL; c++) {
      int col = c == 0 ? 0 : c; /* the engine first */
      float hx = x + 10 * u + (float)(c % per) * (cw9 + 3 * u), hy = cy + (float)(c / per) * (ch + 3 * u);
      mini_card(hx, hy, cw9, ch, col, s->hand[p][col], 1);
      LL_TIPGEO.hand[p][col] = (cw_rect){ hx, hy, cw9, ch };
    }
    /* tickets: two columns of short lines, a mark when joined */
    int tk[LL_MAX_TICKET], nt = 0;
    for (int t = 0; t < LL_MAP->nticket; t++)
      if (s->tk[t] == LL_TK_HELD + p) tk[nt++] = t;
    /* two columns when every name fits at the size the table reads from the couch, else one */
    float rowh = 19 * u, tx0 = shape == SHAPE_BESIDE ? x + hw + 4 * u : x + 10 * u, ty0 = shape == SHAPE_BESIDE ? y + 33 * u : y + 86 * u, fs = 15 * u;
    int cols = shape == SHAPE_BESIDE ? 1 : 2;
    for (int i = 0; i < nt && cols == 2; i++) {
      char nmx[48];
      snprintf(nmx, sizeof nmx, "%s, %s", LL_MAP->city[LL_MAP->ticket[tk[i]].a].name, LL_MAP->city[LL_MAP->ticket[tk[i]].b].name);
      if (text_w(nmx, fs) > (w - 20 * u) / 2 - 48 * u) cols = 1;
    }
    float colw = shape == SHAPE_BESIDE ? x + w - 10 * u - tx0 : (w - 20 * u) / (float)cols;
    int rows = shape == SHAPE_THREE_ROWS ? 3 : 4, shown = nt > rows * cols ? rows * cols - 1 : nt;
    for (int i = 0; i < shown; i++) {
      int t = tk[i];
      float tx = tx0 + (float)(i / rows) * colw, yy = ty0 + (float)(i % rows) * rowh;
      bool done = ll_ticket_joined(s, p, t);
      const ll_ticket *T = &LL_MAP->ticket[t];
      if (LL_TIPGEO.nticket[p] < LL_TIP_TICKETS) LL_TIPGEO.ticket_id[p][LL_TIPGEO.nticket[p]] = t, LL_TIPGEO.ticket[p][LL_TIPGEO.nticket[p]++] = (cw_rect){ tx, yy, colw, rowh };
      snprintf(line, sizeof line, "%d", T->value);
      cw_r2d_round_rect((cw_rect){ tx, yy + 1 * u, 25 * u, 17 * u }, 3, 4, T->is_long ? hexc(0x7a4a1a, 1) : hexc(0x4a5a6a, 1));
      text_plain(line, tx + 12.5f * u, yy, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
      char nmx[48];
      snprintf(nmx, sizeof nmx, "%s, %s", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name);
      cw_color tc = done ? hexc(0x2a7a3a, 1) : INK;
      text_plain(nmx, tx + 30 * u, yy, fs, tc, CW_ALIGN_LEFT);
      if (done) { /* a check mark after the name */
        float cx = tx + 40 * u + text_w(nmx, fs), cyy = yy + 9 * u;
        cw_r2d_line(cw_v2(cx - 5 * u, cyy), cw_v2(cx - 1 * u, cyy + 4 * u), 2.5f * u, tc);
        cw_r2d_line(cw_v2(cx - 1 * u, cyy + 4 * u), cw_v2(cx + 6 * u, cyy - 5 * u), 2.5f * u, tc);
      }
    }
    if (nt > shown) {
      snprintf(line, sizeof line, "+%d more tickets", nt - shown);
      if (LL_TIPGEO.nticket[p] < LL_TIP_TICKETS)
        LL_TIPGEO.ticket_id[p][LL_TIPGEO.nticket[p]] = -1, LL_TIPGEO.ticket[p][LL_TIPGEO.nticket[p]++] = (cw_rect){ tx0 + (float)(cols - 1) * colw, ty0 + (float)(rows - 1) * rowh, colw, rowh };
      text_plain(line, tx0 + (float)(cols - 1) * colw + (cols == 1 ? 0 : 0), ty0 + (float)(rows - 1) * rowh, 15 * u, INK_SOFT, CW_ALIGN_LEFT);
    }
    if (nt == 0) text_plain("no tickets yet", tx0, ty0, 14 * u, INK_SOFT, CW_ALIGN_LEFT);
  }
  /* cards flying to a panel */
  for (int i = 0; i < 6; i++) {
    if (V.fly[i].t < 0 || V.fly[i].seat >= n) continue;
    cw_vec2 from = view_to_screen(V.fly[i].from);
    float u = u0;
    const bk_rect *r = &A[V.fly[i].seat].r;
    cw_vec2 to = cw_v2(r->x + r->w * 0.5f, r->y + 60 * u * A[V.fly[i].seat].scale);
    float e = ease(V.fly[i].t), a = clampf((1 - V.fly[i].t) * 4, 0, 1);
    cw_vec2 p = cw_v2(from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e - sinf(e * 3.14159f) * 50 * u);
    mini_card(p.x - 30 * u, p.y - 20 * u, 60 * u, 40 * u, V.fly[i].colour, 1, a);
  }
}

/* Keep the type in screen pixels. Reserve the same space whether or not the
 * ticket is selected, so cycling through destinations never moves a name. */
static cw_rect LABELS[LL_MAX_CITY];
static int NLABELS;
static int32_t BANNER_HITS, BANNER_SHOWN;

/* Pixel bounds of the plates actually drawn, for gallery readability checks. */
static cw_rect plates[LL_MAX_CITY];
static cw_vec2 markers[LL_MAX_CITY];
static void cmd_labels(int argc, const char **argv, cw_reply *r) {
  (void)argc;
  (void)argv;
  cw_reply_raw(r, "[");
  for (int i = 0; i < NLABELS; i++) {
    cw_rect b = plates[i];
    cw_reply_printf(r, "%s{\"box\":[%.0f,%.0f,%.0f,%.0f],\"marker\":[%.0f,%.0f],\"name\":",
                    i ? "," : "", b.x, b.y, b.w, b.h, markers[i].x, markers[i].y);
    cw_reply_str(r, LL_MAP->city[i].name);
    cw_reply_raw(r, "}");
  }
  cw_reply_raw(r, "]");
}

static bool near_label(cw_rect r, cw_vec2 p, float pad) {
  return p.x > r.x-pad && p.x < r.x+r.w+pad && p.y > r.y-pad && p.y < r.y+r.h+pad;
}

static void place_names(float u, float fs) {
  static const ll_map *last;
  static cw_vec2 canvas;
  cw_vec2 sz = cw_r2d_canvas_size();
  NLABELS = LL_MAP->ncity;
  if (last == LL_MAP && sz.x == canvas.x && sz.y == canvas.y) return;
  last = LL_MAP;
  canvas = sz;
  cw_vec2 city[LL_MAX_CITY], slots[LL_MAX_ROUTE * MAX_CARS];
  int count = 0;
  for (int i = 0; i < NLABELS; i++) city[i] = view_to_screen(ly_city(i));
  for (int i = 0; i < LL_MAP->nroute; i++)
    for (int k = 0; k < LL_MAP->route[i].len && k < MAX_CARS; k++)
      slots[count++] = view_to_screen(ly_slot(i, k, NULL, NULL));

  /* Try below and above first. Keep names off other names, station dots
   * and the ticket tray, then prefer the fewest covered train spaces. */
  static const float offsets[][2] = {
    {0,1}, {0,-1}, {-1,0}, {1,0}, {-0.65f,1}, {0.65f,1}, {-0.65f,-1}, {0.65f,-1},
    {-1,1}, {1,1}, {-1,-1}, {1,-1},
    {1,-0.4f}, {-1,-0.4f}, {1,0.4f}, {-1,0.4f},
    {0,1.8f}, {0,-1.8f}, {-0.65f,1.8f}, {0.65f,1.8f}, {-0.65f,-1.8f}, {0.65f,-1.8f}
  };
  for (int i = 0; i < NLABELS; i++) {
    float w = ceilf(text_w(LL_MAP->city[i].name, fs) + 5*u), h = ceilf(fs * 1.22f);
    int best = 1000000;
    for (int k = 0; k < (int)(sizeof offsets / sizeof *offsets); k++) {
      float x = city[i].x + offsets[k][0] * (w*0.5f + 8*u);
      float y = city[i].y + offsets[k][1] * (h*0.5f + 8*u);
      cw_rect r = { roundf(x - w*0.5f), roundf(y - h*0.5f), w, h };
      int score = k + (k >= 12 ? 1000 : 0);
      if (r.y < 76*u || r.y+h > 542*u || r.x < 2*u || r.x+w > sz.x-298*u) score += 5000;
      for (int j = 0; j < i; j++) {
        cw_rect b = LABELS[j];
        if (r.x < b.x+b.w+u && r.x+w+u > b.x && r.y < b.y+b.h+u && r.y+h+u > b.y) score += 20000;
      }
      for (int j = 0; j < NLABELS; j++)
        if (j != i && near_label(r, city[j], 9*u)) score += 10000;
      for (int j = 0; j < count; j++) {
        if (near_label(r, slots[j], 2*u)) score += 10;
        else if (near_label(r, slots[j], 6*u)) score += 3;
      }
      if (score < best) best = score, LABELS[i] = r;
    }
  }
}

static void hud_labels(const tg_game *g, float u) {
  int t = tg_cursor(g), hot = -1, other = -1;
  if (t >= 0 && t < g->ntargets && !tg_busy(g)) {
    const tg_target *target = &g->target[t];
    if (target->kind == TG_CITY) hot = target->value;
    if (target->kind == TG_KEEP || target->kind == TG_RETURN) {
      const ll_ticket *ticket = &LL_MAP->ticket[target->value];
      hot = ticket->a;
      other = ticket->b;
    }
  }
  float fs = roundf(16*u);
  place_names(u, fs);
  float ratio = cw_pixel_ratio();
  for (int i = 0; i < NLABELS; i++) {
    bool active = i == hot || i == other;
    cw_rect r = LABELS[i];
    cw_vec2 p = view_to_screen(ly_city(i));
    cw_color navy = hexc(0x11284a, 1), gold = hexc(0xffcf43, 1);
    float x0 = fminf(r.x, p.x - 8*u), y0 = fminf(r.y, p.y - 8*u);
    LL_TIPGEO.city[i] = (cw_rect){ x0, y0, fmaxf(r.x+r.w, p.x+8*u)-x0, fmaxf(r.y+r.h, p.y+8*u)-y0 };
    /* A short stem connects each name to its own dot in dense junctions. */
    cw_vec2 q = cw_v2(clampf(p.x, r.x+3*u, r.x+r.w-3*u), clampf(p.y, r.y+3*u, r.y+r.h-3*u));
    float k = 5*u / fmaxf(1, hypotf(q.x-p.x, q.y-p.y));
    cw_r2d_line(cw_v2(p.x + k*(q.x-p.x), p.y + k*(q.y-p.y)), q, 2*u, navy);
    if (active) {
      cw_r2d_circle_lines(p, 9*u, 4*u, 28, navy);
      cw_r2d_circle_lines(p, 9*u, 2*u, 28, gold);
    }
    /* Snap the plate to output pixels. At 1.5x scale an odd canvas
     * coordinate falls on a pixel centre and can round either way. */
    float left = roundf(r.x*ratio), top = roundf(r.y*ratio);
    cw_rect plate = {left/ratio, top/ratio, (roundf((r.x+r.w)*ratio)-left)/ratio,
                     (roundf((r.y+r.h)*ratio)-top)/ratio};
    plates[i] = (cw_rect){left, top, plate.w*ratio, plate.h*ratio};
    markers[i] = cw_v2(p.x*ratio, p.y*ratio);
    cw_r2d_round_rect(plate, 3*u, 5, active ? navy : hexc(0xfff8e7, 1));
    if (active) cw_r2d_round_rect_lines(plate, 3*u, 1.5f*u, 5, gold);
    text_plain(LL_MAP->city[i].name, r.x + r.w*0.5f, r.y, fs, active ? CW_WHITE : navy, CW_ALIGN_CENTER);
  }
  /* the wing's words */
  cw_vec2 d = view_to_screen(v3(ly_deck().x, 0.1f, ly_deck().z + LY_CARD_H * 0.5f + 0.05f));
  cw_vec2 tk = view_to_screen(v3(ly_tickets().x, 0.1f, ly_tickets().z + LY_CARD_H * 0.5f + 0.05f));
  cw_vec2 st = view_to_screen(v3(ly_station_stand().x, 0.1f, ly_station_stand().z + 0.5f));
  const ll_state *s = &g->shown;
  char line[64];
  snprintf(line, sizeof line, "deck %d", ll_deck_count(s));
  text(line, d.x, d.y, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
  snprintf(line, sizeof line, "tickets %d", ll_tickets_left(s));
  text(line, tk.x, tk.y, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
  int cost = s->cur >= 0 && s->cur < s->players ? ll_station_cost(s, s->cur) : 0;
  if (cost) snprintf(line, sizeof line, "station: %d card%s", cost, cost > 1 ? "s" : "");
  else snprintf(line, sizeof line, "no stations left");
  text(line, st.x, st.y, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
  cw_vec2 mk = view_to_screen(v3(LY_WING_X, 0.1f, ly_market(0).z - LY_CARD_H * 0.5f - 0.15f));
  text("market", mk.x, mk.y - 18 * u, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
}

/* what the target under the cursor would do, in plain words */
static void describe(const tg_game *g, const tg_target *t, char *buf, size_t cap) {
  const ll_state *s = &g->shown;
  int p = s->cur;
  buf[0] = 0;
  switch (t->kind) {
  case TG_ROUTE: {
    const ll_route *r = &LL_MAP->route[t->value];
    const char *what = r->kind == LL_ROUTE_TUNNEL ? ": a tunnel, three cards turn and each match asks one more" : r->kind == LL_ROUTE_FERRY ? ": a ferry" : "";
    char eng[48] = "";
    if (r->engines) snprintf(eng, sizeof eng, ", %d engine%s among them", r->engines, r->engines > 1 ? "s" : "");
    snprintf(buf, cap, "Claim %s to %s: %d %s card%s%s, %d points%s", LL_MAP->city[r->a].name, LL_MAP->city[r->b].name, r->len,
             r->colour ? ll_colour_name(r->colour) : "same-colour", r->len > 1 ? "s" : "", eng, ll_route_points(r->len), what);
    break;
  }
  case TG_MARKET:
    if (s->market[t->value] == LL_ENGINE) snprintf(buf, cap, "Take the engine: it stands in for any colour, and it is the whole draw");
    else snprintf(buf, cap, "Take the %s card%s", ll_colour_name(s->market[t->value]), s->phase == LL_PH_DRAW2 ? ": your second card" : ", then draw one more");
    break;
  case TG_DECK: snprintf(buf, cap, "Draw the top card of the deck, unseen%s", s->phase == LL_PH_DRAW2 ? ": your second card" : ", then draw one more"); break;
  case TG_TICKETS: snprintf(buf, cap, "Draw three tickets and keep at least one: join them by the end or lose their points"); break;
  case TG_STAND: snprintf(buf, cap, "Build a station (%d card%s of one colour): at the end it lends you one rival route at its city", ll_station_cost(s, p), ll_station_cost(s, p) > 1 ? "s" : ""); break;
  case TG_CITY: snprintf(buf, cap, "A station in %s: it lends you one rival route that touches %s, for your tickets", LL_MAP->city[t->value].name, LL_MAP->city[t->value].name); break;
  case TG_PAY: {
    int cc = 0, en = 0;
    if (s->pay_kind == LL_PAY_CLAIM) ll_claim_pay(s, p, s->pay_target, t->value, &cc, &en);
    else ll_station_pay(s, p, t->value, &cc, &en);
    if (t->value == 0) snprintf(buf, cap, "Pay with %d engine%s", en, en > 1 ? "s" : "");
    else if (en) snprintf(buf, cap, "Pay %d %s and %d engine%s", cc, ll_colour_name(t->value), en, en > 1 ? "s" : "");
    else snprintf(buf, cap, "Pay %d %s", cc, ll_colour_name(t->value));
    break;
  }
  case TG_BACK: snprintf(buf, cap, "Back to the turn's choice"); break;
  case TG_KEEP: {
    const ll_ticket *T = &LL_MAP->ticket[t->value];
    snprintf(buf, cap, "Keep %s to %s: +%d joined at the end, -%d if not", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name, T->value, T->value);
    break;
  }
  case TG_RETURN: {
    const ll_ticket *T = &LL_MAP->ticket[t->value];
    snprintf(buf, cap, "Send %s to %s back%s", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name, T->is_long && s->phase == LL_PH_KEEP0 ? " (a long ticket leaves the game)" : " under the pile");
    break;
  }
  case TG_TUNNEL_PAY: snprintf(buf, cap, "Pay %d more %s and lay the tunnel", s->tun_extra, s->tun_col ? ll_colour_name(s->tun_col) : "engines"); break;
  case TG_TUNNEL_DROP: snprintf(buf, cap, "Take your cards back: the turn is spent"); break;
  case TG_PASS: snprintf(buf, cap, "Nothing else can be done: pass"); break;
  default: break;
  }
}

/* the cursor on a card, a pile, the station stand or a city: a gold frame that breathes slowly (never a flash) */
static void hud_cursor(const tg_game *g, float u) {
  int t = tg_cursor(g);
  if (t < 0 || t >= g->ntargets || tg_busy(g) || g->dirty) return;
  const tg_target *tt = &g->target[t];
  cw_color gold = hexc(0xf2b84b, 0.75f + 0.2f * sinf(V.time * 2.2f));
  if (tt->kind == TG_MARKET || tt->kind == TG_DECK || tt->kind == TG_TICKETS || tt->kind == TG_STAND) {
    t3_vec3 c = tt->kind == TG_MARKET ? ly_market(tt->value) : tt->kind == TG_DECK ? ly_deck() : tt->kind == TG_TICKETS ? ly_tickets() : ly_station_stand();
    float hw = LY_CARD_W * 0.5f + 0.12f, hh = (tt->kind == TG_STAND ? 0.6f : LY_CARD_H * 0.5f) + 0.12f, y = tt->kind == TG_DECK || tt->kind == TG_TICKETS ? 0.5f : 0.1f;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int k = 0; k < 4; k++) {
      cw_vec2 p = view_to_screen(v3(c.x + (k & 1 ? hw : -hw), y, c.z + (k & 2 ? hh : -hh)));
      x0 = fminf(x0, p.x), y0 = fminf(y0, p.y), x1 = fmaxf(x1, p.x), y1 = fmaxf(y1, p.y);
    }
    cw_r2d_round_rect_lines((cw_rect){ x0, y0, x1 - x0, y1 - y0 }, 8 * u, 4 * u, 6, gold);
  } else if (tt->kind == TG_CITY) {
    cw_vec2 p = view_to_screen(ly_city(tt->value));
    cw_r2d_circle_lines(p, 17 * u, 3.5f * u, 32, gold);
  }
}

/* plates in the wing (payment, tunnel) and ticket cards on offer, each where its cursor point lies, at alpha a */
static void hud_plates(const tg_game *g, const tg_target *target, int ntargets, int t, float u, float a) {
  const ll_state *s = &g->shown;
  for (int i = 0; i < ntargets; i++) {
    const tg_target *tt = &target[i];
    bool on = i == t;
    cw_vec2 p = view_to_screen(tt->at);
    if (tt->kind == TG_KEEP) {
      const ll_ticket *T = &LL_MAP->ticket[tt->value];
      float w = LY_OFFER_WIDTH * u, h = 58 * u, x = snap(p.x - w * 0.5f), y = snap(p.y - h * 0.5f);
      cw_r2d_round_rect((cw_rect){ x, y, w, h }, 8 * u, 6, on ? hexc(0xfff6d8, a) : hexc(0xefe4c8, 0.97f * a));
      cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 8 * u, on ? 3 * u : 1.5f * u, 6, on ? hexc(0xc0601a, a) : hexc(0x8a6a40, a));
      char v[8];
      snprintf(v, sizeof v, "%d", T->value);
      cw_r2d_circle(cw_v2(x + 30 * u, y + h * 0.5f), 21 * u, 28, T->is_long ? hexc(0x7a4a1a, a) : hexc(0x4a5a6a, a));
      text_plain(v, x + 30 * u, y + h * 0.5f - 14 * u, 24 * u, hexc(0xfbf7ee, a), CW_ALIGN_CENTER);
      float fs = 19 * u, room = w - (T->is_long ? 101 : 70) * u;
      float width = text_w(LL_MAP->city[T->a].name, fs);
      if (width > room) fs *= room / width;
      text_plain(LL_MAP->city[T->a].name, x + 60 * u, y + 4 * u, fs, with_a(INK, a), CW_ALIGN_LEFT);
      text_plain(LL_MAP->city[T->b].name, x + 60 * u, y + 29 * u, 19 * u, with_a(INK, a), CW_ALIGN_LEFT);
      if (T->is_long) text_plain("long", x + w - 10 * u, y + 4 * u, 15 * u, hexc(0x7a4a1a, a), CW_ALIGN_RIGHT);
      continue;
    }
    if (tt->kind != TG_PAY && tt->kind != TG_BACK && tt->kind != TG_RETURN && tt->kind != TG_TUNNEL_PAY && tt->kind != TG_TUNNEL_DROP && tt->kind != TG_PASS && tt->kind != TG_SETUP) continue;
    if (tt->kind == TG_BACK && g->mode == UI_STATION) continue; /* the station stand's own words */
    char lab[64];
    tg_target_label(g, tt, lab, sizeof lab);
    float fs = 17 * u, w = fmaxf(170 * u, text_w(lab, fs) + (tt->kind == TG_PAY ? 64 : 30) * u), h = 36 * u;
    if (tt->kind == TG_SETUP) w = fmaxf(w, 200 * u), h = 42 * u;
    float x = snap(p.x - w * 0.5f), y = snap(p.y - h * 0.5f);
    cw_vec2 sz = cw_r2d_canvas_size();
    if (x + w > sz.x - 6 * u) x = sz.x - 6 * u - w;
    bool chosen = tt->kind == TG_SETUP && ((tt->setup == SU_MAP && tt->value == g->setup_map) || (tt->setup == SU_RIVALS && tt->value == g->setup_rivals) || (tt->setup == SU_LEVEL && tt->value == g->setup_level));
    cw_r2d_round_rect((cw_rect){ x, y, w, h }, 9 * u, 6, on ? hexc(0xf2b84b, a) : chosen ? hexc(0x3a6a5a, 0.97f * a) : hexc(0x2a2420, 0.92f * a));
    cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 9 * u, 2, 6, hexc(0xe8d8b0, 0.7f * a));
    float lx = x + w * 0.5f;
    if (tt->kind == TG_PAY) {
      mini_card(x + 8 * u, y + 5 * u, 40 * u, h - 10 * u, tt->value, s->hand[s->cur][tt->value], a);
      lx += 22 * u;
    }
    text_plain(lab, lx, y + h * 0.5f - fs * 0.62f, fs, on ? with_a(INK, a) : hexc(0xfbf7ee, a), CW_ALIGN_CENTER);
  }
  (void)s;
}

/* The plates stay up through the table's short beats. They are drawn while the table waits on a choice, and a move's
 * beat (the table catching up, 6 to 18 frames) used to take them off and put them back: a CPU keeping its opening
 * tickets in the self-playing pace flipped the ticket cards off and on about three times a second, a strobe. Now
 * the last plates drawn are kept and held through a beat while the same choice goes on (HOLD frames at most, and
 * not into a CPU's turn whose plates the table hides), and they swell in and fade out (PLATES_RATE a second), never
 * blink: a new choice (another seat's turn, another mode) lets the old plates fade out before its own swell in.
 * LAMPLINE_TEST_PLATES_OLD=1: the old on/off plates (the flash gate's control, tests/lampline-flash.mjs). */
#define PLATES_HOLD 40
#define PLATES_RATE 6.0f
static struct { tg_target target[TG_MAX_TARGETS]; int n, cursor, off, turn, mode; float a; int old; } PL = { .old = -1 };
static bool any_plate(void) { /* the kept plates draw something (hud_plates' kinds) */
  for (int i = 0; i < PL.n; i++) {
    int k = PL.target[i].kind;
    if (k == TG_KEEP || k == TG_PAY || (k == TG_BACK && PL.mode != UI_STATION) || k == TG_RETURN || k == TG_TUNNEL_PAY || k == TG_TUNNEL_DROP || k == TG_PASS) return true;
  }
  return false;
}
static void hud_plates_held(const tg_game *g, float u, float dt) {
  bool live = !tg_busy(g) && !g->dirty && g->turn >= 0 && (!tg_cpu(g, g->turn) || g->fast);
  if (PL.old < 0) PL.old = cw_test_env("LAMPLINE_TEST_PLATES_OLD") != NULL;
  if (PL.old) {
    if (live) hud_plates(g, g->target, g->ntargets, tg_cursor(g), u, 1);
    return;
  }
  bool same = PL.turn == g->turn && PL.mode == (int)g->mode;
  if (live && (same || PL.a <= 0 || !any_plate())) {
    if (!same) PL.a = 0; /* a new choice's plates swell in */
    PL.n = g->ntargets, PL.cursor = tg_cursor(g), PL.off = 0, PL.turn = g->turn, PL.mode = (int)g->mode;
    memcpy(PL.target, g->target, sizeof(tg_target) * (size_t)g->ntargets);
  } else if (!live) PL.off++;
  bool hold = live ? PL.turn == g->turn && PL.mode == (int)g->mode
                   : PL.off < PLATES_HOLD && same && (g->turn < 0 || !tg_cpu(g, g->turn) || g->fast);
  PL.a = hold ? fminf(1, PL.a + dt * PLATES_RATE) : fmaxf(0, PL.a - dt * PLATES_RATE);
  if (PL.a > 0.004f && PL.n > 0) hud_plates(g, PL.target, PL.n, PL.cursor, u, PL.a * PL.a * (3 - 2 * PL.a));
}

/* the turn's words: who moves, what the cursor's target does, the buttons */
static void hud_choice(const tg_game *g, float u) {
  const ll_state *s = &g->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  int t = tg_cursor(g);
  bool person = g->turn >= 0 && !tg_cpu(g, g->turn);
  char line[220] = "", nm[48], head[120];
  if (t >= 0 && t < g->ntargets && !g->over && !tg_busy(g) && !g->dirty) describe(g, &g->target[t], line, sizeof line);
  float by = 8 * u;
  float bw = fmaxf(560 * u, fmaxf(text_w(line, 16 * u), 0) + 40 * u);
  float cx = sz.x * 0.5f - 40 * u;
  dark_panel(cx - bw * 0.5f, by, bw, 56 * u, 1);
  LL_TIPGEO.choice = (cw_rect){ cx - bw * 0.5f, by, bw, (person && !g->over ? 86 : 56) * u };
  seat_name(g, s->cur, nm, sizeof nm);
  if (g->over) snprintf(head, sizeof head, "The game is over");
  else if (!person) {
    const char *what = s->phase == LL_PH_KEEP0 || s->phase == LL_PH_KEEP ? "chooses tickets" : s->phase == LL_PH_DRAW2 ? "draws a second card" : "is thinking";
    snprintf(head, sizeof head, "%s %s", nm, what);
  } else {
    const char *what = s->phase == LL_PH_KEEP0 ? "keep at least two opening tickets" : s->phase == LL_PH_KEEP ? "keep at least one ticket"
                     : s->phase == LL_PH_DRAW2 ? "draw a second card" : s->phase == LL_PH_PAY ? "choose how to pay"
                     : s->phase == LL_PH_TUNNEL ? "the tunnel asks more" : g->mode == UI_STATION ? "pick a city for the station" : "your turn";
    snprintf(head, sizeof head, "%s: %s", nm, what);
  }
  text(head, cx, by + 4 * u, 18 * u, bk_seat_color(s->cur), CW_ALIGN_CENTER);
  if (person && !g->over) {
    if (line[0]) text(line, cx, by + 28 * u, 16 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
    const char *pr = g->mode == UI_PAY || g->mode == UI_STATION ? "{left|right} {up|down} choose    {choose} do it    {back} back    {how_to_play} how to play"
                                                                 : "{left|right} {up|down} choose    {choose} do it    {how_to_play} how to play";
    float pw2 = 560 * u;
    dark_panel(cx - pw2 * 0.5f, by + 60 * u, pw2, 26 * u, 0.8f);
    cw_prompt_text(font(), pr, tg_input_seat(g), cw_v2(cx, by + 63 * u), 15 * u, cw_rgba(0.98f, 0.96f, 0.9f, 1), CW_ALIGN_CENTER);
  } else if (!g->over && V.last[0]) {
    text(V.last, cx, by + 28 * u, 16 * u, hexc(0xe0d4c0, 1), CW_ALIGN_CENTER);
  }
}

static void hud_top(const tg_game *g, float u) {
  const ll_state *s = &g->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  char line[128];
  snprintf(line, sizeof line, "%s   turn %d%s", LL_MAP->title, s->turns / (s->players ? s->players : 1) + 1, s->last_round ? "   last round" : "");
  float w = text_w(line, 17 * u) + 28 * u;
  dark_panel(10 * u, 8 * u, w, 30 * u, 1);
  LL_TIPGEO.top = (cw_rect){ 10 * u, 8 * u, w, 30 * u };
  text(line, 24 * u, 12 * u, 17 * u, s->last_round ? hexc(0xffd080, 1) : hexc(0xfbf7ee, 1), CW_ALIGN_LEFT);
  (void)sz;
}

/* the tunnel's three turned cards, big, while they matter */
static void hud_tunnel(const tg_game *g, float u) {
  const ll_state *s = &g->shown;
  if (s->tun_route < 0 || (s->phase != LL_PH_TUNNEL && s->ch != LL_CH_TUNNEL)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = 92 * u, h = 62 * u, x0 = sz.x * 0.5f - 40 * u - 1.5f * w - 12 * u, y = 130 * u;
  dark_panel(x0 - 14 * u, y - 34 * u, 3 * w + 52 * u, h + 46 * u, 1);
  text("the tunnel turns three cards", sz.x * 0.5f - 40 * u, y - 30 * u, 15 * u, hexc(0xfbf7ee, 1), CW_ALIGN_CENTER);
  for (int k = 0; k < 3; k++) {
    float x = x0 + (float)k * (w + 12 * u);
    if (k < s->tun_shown) {
      int c = s->tun_card[k];
      LL_TIPGEO.tunnel[k] = (cw_rect){ x, y, w, h }, LL_TIPGEO.ntunnel = k + 1;
      bool match = c == LL_ENGINE || (s->tun_col && c == s->tun_col);
      mini_card(x, y, w, h, c, match ? 1 : 0, 1);
      if (match) cw_r2d_round_rect_lines((cw_rect){ x - 3 * u, y - 3 * u, w + 6 * u, h + 6 * u }, 6, 3 * u, 4, hexc(0xf2b84b, 1));
    } else {
      cw_r2d_round_rect((cw_rect){ x, y, w, h }, 6, 4, hexc(0x1e2a44, 1));
    }
  }
}

static const char *const HELP[] = {
  "Lampline: how to play",
  "Lay trains between real cities. Every hand and every ticket lies face up: you can see what everyone aims for.",
  "On your turn do ONE thing:",
  "  Draw two cards, from the market or the deck. A face-up engine (wild) is the whole draw, and never the second card.",
  "  Claim a route: pay as many cards of its colour as it has cars (grey: any one colour; engines stand in for any).",
  "    A ferry needs the engines it shows. A tunnel turns three cards: each of your colour or an engine asks one more.",
  "  Draw three tickets and keep at least one. A joined ticket adds its value at the end; one not joined takes it away.",
  "  Build a station (1, then 2, then 3 cards of one colour): at the end it lends you one rival route at its city.",
  "Routes score 1, 2, 4, 7, 10, 15 for 1 to 6 cars. Each station not built scores 4; the longest unbroken line adds 10.",
  "A double route takes two companies only with four players. When a company has 2 trains or fewer, everyone",
  "plays one last turn. Most points wins. Glowing routes are the ones you can claim now; rings mark your tickets' cities.",
};
void view_help(const tg_game *g, cw_vec2 sz, bool close_prompt) {
  (void)g;
  float u = sz.y / 720.0f;
  float pw = 1160 * u, ph = 540 * u, px = sz.x * 0.5f - pw * 0.5f, py = sz.y * 0.5f - ph * 0.5f - 60 * u;
  panel(px, py, pw, ph, 1);
  for (unsigned i = 0; i < sizeof HELP / sizeof HELP[0]; i++)
    text_plain(HELP[i], px + 28 * u, py + (16 + (float)i * 33 + (i ? 8 : 0)) * u, (i ? 17 : 26) * u, i ? INK : hexc(0x8a4a1a, 1), CW_ALIGN_LEFT);
  /* the colours and their shapes */
  float y = py + ph - 92 * u;
  for (int c = 0; c < LL_NCOL; c++) {
    float x = px + 40 * u + (float)c * 122 * u;
    mini_card(x, y, 46 * u, 32 * u, c, 1, 1);
    text_plain(c ? ll_colour_name(c) : "engine", x + 52 * u, y + 6 * u, 15 * u, INK, CW_ALIGN_LEFT);
  }
  if (close_prompt) cw_prompt_text(font(), "{choose} close", -1, cw_v2(sz.x * 0.5f, py + ph - 32 * u), 17 * u, INK, CW_ALIGN_CENTER);
}

static void hud_setup(const tg_game *g, float u) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float pw = 1040 * u, ph = 470 * u, px = sz.x * 0.5f - pw * 0.5f, py = 40 * u;
  panel(px, py, pw, ph, 1);
  text_plain("Lampline", sz.x * 0.5f, py + 10 * u, 32 * u, hexc(0x8a4a1a, 1), CW_ALIGN_CENTER);
  const ll_map *m = &LL_MAPS[g->setup_map];
  char line[160];
  snprintf(line, sizeof line, "%s: %d cities, %d routes, %d trains each", m->title, m->ncity, m->nroute, m->trains);
  text_plain(line, sz.x * 0.5f, py + 52 * u, 18 * u, INK, CW_ALIGN_CENTER);
  if (g->seats == 1) {
    cw_vec2 a = view_to_screen(v3(-6.4f - 4.0f, 1.0f, 0.4f)), b = view_to_screen(v3(-6.4f - 4.0f, 1.0f, 2.0f));
    text_plain("rivals", a.x, a.y - 10 * u, 17 * u, INK_SOFT, CW_ALIGN_RIGHT);
    text_plain("level", b.x, b.y - 10 * u, 17 * u, INK_SOFT, CW_ALIGN_RIGHT);
  }
  cw_prompt_text(font(), "{left|right} {up|down} choose    {choose} pick    {how_to_play} how to play", tg_input_seat(g), cw_v2(sz.x * 0.5f, py + ph - 30 * u), 16 * u, INK, CW_ALIGN_CENTER);
}

static void hud_end(const tg_game *g, float u) {
  const ll_state *s = &g->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  float a = clampf((float)g->over_ticks / 30.0f, 0, 1);
  float pw = 860 * u, ph = 120 * u + (float)s->players * 40 * u, px = sz.x * 0.5f - pw * 0.5f, py = 60 * u;
  panel(px, py, pw, ph, a);
  char line[160], nm[48];
  snprintf(line, sizeof line, "%s wins with %d points", seat_name(g, s->result, nm, sizeof nm), s->score[s->result]);
  text_plain(line, sz.x * 0.5f, py + 14 * u, 30 * u, with_a(bk_seat_color(s->result), a), CW_ALIGN_CENTER);
  static const char *const COLS[] = { "routes", "tickets", "stations", "longest line", "total" };
  float x0 = px + 250 * u, cw5 = 120 * u;
  for (int i = 0; i < 5; i++) text_plain(COLS[i], x0 + (float)i * cw5, py + 58 * u, 15 * u, with_a(INK_SOFT, a), CW_ALIGN_CENTER);
  for (int p = 0; p < s->players; p++) {
    float y = py + 82 * u + (float)p * 40 * u;
    snprintf(line, sizeof line, "%s%s", seat_name(g, p, nm, sizeof nm), tg_cpu(g, p) ? " (computer)" : "");
    text_plain(line, px + 24 * u, y, 18 * u, with_a(bk_seat_color(p), a), CW_ALIGN_LEFT);
    int routes = s->score[p] - s->fin_tickets[p] - s->fin_stations[p] - s->fin_bonus[p];
    int v[5] = { routes, s->fin_tickets[p], s->fin_stations[p], s->fin_bonus[p], s->score[p] };
    for (int i = 0; i < 5; i++) {
      snprintf(line, sizeof line, i == 1 && v[i] > 0 ? "+%d" : "%d", v[i]);
      text_plain(line, x0 + (float)i * cw5, y, 19 * u, with_a(i == 1 && v[i] < 0 ? hexc(0xa02a1a, 1) : INK, a), CW_ALIGN_CENTER);
    }
  }
  bk_prompt_plain(font(), "{choose} back to the title", -1, cw_v2(sz.x * 0.5f, py + ph - 30 * u), 17 * u, with_a(INK, a), CW_ALIGN_CENTER);
}

void view_hud(const tg_game *g, float dt) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  memset(&LL_TIPGEO, 0, sizeof LL_TIPGEO); /* what the HUD draws this frame (tips.c) */
  NLABELS = 0;
  static bool dbg;
  if (!dbg) { /* the banner check: frames a banner showed, and the city names the last one covered */
    dbg = true;
    cw_debug_command("city_labels", "city_labels: city plates and markers in output pixels", cmd_labels);
    cw_debug_i32("lampline.banner_frames", &BANNER_SHOWN);
    cw_debug_i32("lampline.banner_hits", &BANNER_HITS);
  }
  if (g->mode == UI_SETUP) {
    hud_setup(g, u);
    hud_plates(g, g->target, g->ntargets, tg_cursor(g), u, 1);
  } else if (g->match) {
    if (!g->help) hud_labels(g, u);
    hud_top(g, u);
    hud_seats(g, u);
    bk_deltas_draw(&V.deltas, font(), 24 * u);
    if (!g->over) {
      hud_tunnel(g, u);
      if (!tg_busy(g) && !g->dirty && g->turn >= 0 && (!tg_cpu(g, g->turn) || g->fast)) hud_cursor(g, u);
      hud_plates_held(g, u, dt);
      hud_choice(g, u);
    }
    if (V.banner[0] && V.banner_t < 3.2f && !g->over) {
      float a = clampf(V.banner_t * 3, 0, 1) * clampf((3.2f - V.banner_t) * 2, 0, 1);
      float w = text_w(V.banner, 20 * u) + 50 * u, h = 38 * u, bx = sz.x * 0.5f - 40 * u - w * 0.5f, by = 96 * u;
      /* under the turn's panel, but never over a city's name: when the map's top labels leave no room it rises over the
       * panel's second line instead (the banner is the newer news) */
      float top = 1e9f;
      for (int i = 0; i < NLABELS; i++)
        if (LABELS[i].x < bx + w && LABELS[i].x + LABELS[i].w > bx && LABELS[i].y < top) top = LABELS[i].y;
      static int old = -1; /* LAMPLINE_TEST_BANNER_OLD=1: the fixed place it had (the banner check's control) */
      if (old < 0 && V.banner_t > 0.1f) old = cw_test_env("LAMPLINE_TEST_BANNER_OLD") != NULL;
      if (old != 1 && by + h > top - 3 * u) by = fmaxf(30 * u, top - 3 * u - h);
      dark_panel(bx, by, w, h, a);
      text(V.banner, sz.x * 0.5f - 40 * u, by + 7 * u, 20 * u, with_a(hexc(V.banner_rgba >> 8, 1), a), CW_ALIGN_CENTER);
      BANNER_SHOWN++;
      BANNER_HITS = 0;
      for (int i = 0; i < NLABELS; i++)
        BANNER_HITS += LABELS[i].x < bx + w && LABELS[i].x + LABELS[i].w > bx && LABELS[i].y < by + h && LABELS[i].y + LABELS[i].h > by;
    }
    if (g->over) hud_end(g, u), PL.a = 0, PL.n = 0;
  }
  ll_tips_draw(g, dt, g->help || g->mode == UI_SETUP);
  if (bk_rules_begin(g->help)) view_help(g, sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}

void view_target_words(const tg_game *g, const tg_target *t, char *buf, size_t cap) { describe(g, t, buf, cap); }
