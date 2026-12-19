/* Bottleworks view (view.h): the works floors, the machines, crew, supply, market, order tiles, power gauge and option
 * plates. The HUD is in hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "geom.h"
#include "sound.h"

bw_view_state BV;

const uint32_t BW_SEAT_RGB[BW_MAX_P] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
const char *const BW_SEAT_NAMES[BW_MAX_P] = { "Cherry", "Blueberry", "Lime", "Orange" };
const uint32_t BW_KIND_RGB[BW_KINDS] = { 0xb98550, 0x2f9a96, 0xe07a2e, 0xe8bd2c, 0x5a78a8, 0x4ea866 };

#define CREW_PER_SEAT (BW_CREW + BW_TEMPS)
#define ORDER_TOKENS (BW_ORDER_TILES + 1)
#define POWER_TILES 8

typedef struct piece {
  cw_node node;
  t3_vec3 at, from, to; /* now, the hop's start and end */
  float t, scale, scale_to;
  bool shown;
} piece;

typedef struct tile_view {
  piece pc;
  cw_node model, spin; /* spin: the part that runs (a carousel, an arm, a fan, a crew bot), or 0 */
  t3_material *glow;   /* a desk's screen */
  float phase, run;    /* run: 0..1 eased toward running */
  bool card_up;
} tile_view;

static struct {
  tile_view tile[BW_NTILE_MAX];
  piece crew[BW_MAX_P][CREW_PER_SEAT];
  t3_material *crew_mat[BW_MAX_P][CREW_PER_SEAT];
  cw_node crew_hat[BW_MAX_P][CREW_PER_SEAT];
  piece order[ORDER_TOKENS];
  piece power[POWER_TILES];
  int power_value[POWER_TILES];
  cw_node works[BW_MAX_P], paid_plate[BW_MAX_P][2];
  int works_for; /* the player count the works were laid for */
  cw_node bulb;
  t3_material *bulb_mat;
  cw_node belt, belt_rail[2]; /* the market belt: as deep as the rows of tiles on it (belt_rows, easing), shut while empty */
  float belt_rows, belt_closed_t;
  cw_node plate[LY_OPTS];
  t3_material *hint_mat[LY_TARGETS];
  cw_node hint[LY_TARGETS];
  cw_node marker, pointer;
  cw_node ghost[BW_KINDS];
  cw_node ghost_card[BW_KINDS];
  int shown_turn, shown_cursor, shown_laid;
  bool shown_over;
  float now;
} V;

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float smooth(float t) { return t * t * (3 - 2 * t); }

cw_vec2 bw_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(BV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

/* a picture is colour (sRGB), said before its first load */
static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("bottleworks: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("bottleworks: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("bottleworks: %s is not a texture", path);
  return t;
}

static cw_node geo_node(cw_node parent, const char *name, bw_gb *b, t3_material *m, bool shadow) {
  t3_geometry *g = bw_gb_geometry(b);
  bw_gb_free(b);
  cw_node n = bw_mesh_node(parent, name, g, &m, 1, shadow);
  t3_release(g);
  return n;
}

/* ── machine models (tile space: the card's face at y 0, its top edge toward -z; models stand on the far half) ── */
static t3_material *VC; /* the vertex-coloured material every model shares */

/* ── the bottle: green glass soda bottle turned on a lathe (base, body with its label, rounded shoulder, neck, rolled
 * lip) under a crimped crown cap. Its glass is its own glossy material, so the sun draws a highlight down its side;
 * the soda shows darker through the body, the empty neck and the lip lighter. ── */
static t3_material *GLASS, *CAPS;
#define CAP_RED 0xd8332a
#define CAP_CREAM 0xe8e4d8
static const float BOTTLE_R[] = { 0, 0.03f, 0.037f, 0.039f, 0.039f, 0.0392f, 0.0392f, 0.0392f, 0.0392f, 0.0392f, 0.0392f, 0.039f,
                                  0.0386f, 0.035f, 0.029f, 0.022f, 0.0165f, 0.0145f, 0.0145f, 0.0138f, 0.0138f, 0.0148f, 0.015f, 0.0136f };
static const float BOTTLE_Y[] = { 0, 0, 0.004f, 0.012f, 0.04f, 0.04f, 0.052f, 0.052f, 0.06f, 0.06f, 0.072f, 0.072f,
                                  0.1f, 0.118f, 0.133f, 0.146f, 0.158f, 0.168f, 0.168f, 0.2f, 0.2f, 0.203f, 0.21f, 0.213f };
#define GL_SODA 0x113d25  /* the body, soda behind the glass */
#define GL_EMPTY 0x2a6a48 /* the neck above the soda */
#define GL_RIM 0x6aa886   /* the lip, where the glass is seen edge on */
#define LABEL 0xefe4c8
static const uint32_t BOTTLE_C[] = { 0x0d2e1c, GL_SODA, GL_SODA, GL_SODA, GL_SODA, LABEL, LABEL, CAP_RED, CAP_RED, LABEL, LABEL, GL_SODA,
                                     GL_SODA, 0x14432a, 0x184a2f, 0x1c5134, 0x205839, 0x225b3b, GL_EMPTY, GL_EMPTY, GL_RIM, GL_RIM, GL_RIM, GL_RIM };
#define BOTTLE_N ((int)(sizeof BOTTLE_R / sizeof BOTTLE_R[0]))
#define BOTTLE_CAP_Y 0.204f
#define BOTTLE_H 0.218f /* to the top of the cap */

/* a bottle standing at base, scaled s; only its profile from height `from` (bottle units) up: the part over a crate's top */
static void bottle(bw_gb *glass, bw_gb *cap, t3_vec3 base, float s, float from, int seg, uint32_t cap_rgb) {
  float r[BOTTLE_N], y[BOTTLE_N];
  uint32_t c[BOTTLE_N];
  int n = 0;
  for (int i = 0; i < BOTTLE_N; i++)
    if (BOTTLE_Y[i] >= from) r[n] = BOTTLE_R[i] * s, y[n] = BOTTLE_Y[i] * s, c[n++] = BOTTLE_C[i];
  bw_gb_lathe(glass, base, r, y, c, n, seg);
  bw_gb_crown(cap, v3(base.x, base.y + BOTTLE_CAP_Y * s, base.z), 0.0172f * s, 0.011f * s, seg >= 18 ? 21 : 14, cap_rgb);
}
/* what the glass reflects: a small studio cube of the bottling hall (a bright ceiling, two tall windows behind the
 * player, pale walls, a dark floor). Only the glass and the caps carry it; the scene's own lights are unchanged. */
static float smoothstepf(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
static float studio(float x, float y, float z) {
  float l = sqrtf(x * x + y * y + z * z);
  x /= l, y /= l, z /= l;
  float v = 0.03f + 0.09f * smoothstepf(-0.98f, 0.3f, y);   /* a dim hall: dark floor, darker walls */
  v += 0.7f * smoothstepf(0.6f, 0.9f, y);                   /* the ceiling's lamps */
  float az = atan2f(x, z);                                  /* 0: toward the player */
  v += 0.22f * smoothstepf(2.2f, 3.0f, fabsf(az));          /* the hall behind the bottle: a lighter rim at its edges */
  /* the windows: tall soft-edged strips (they reach low, since the table camera looks down and the glass reflects
   * the hall below its eye line) */
  const float wc[3] = { 0.32f, -0.55f, 1.25f }, wh[3] = { 0.24f, 0.06f, 0.08f }, wk[3] = { 1.0f, 0.9f, 0.45f };
  for (int w = 0; w < 3; w++) {
    float d = fabsf(az - wc[w]);
    v += wk[w] * (1 - smoothstepf(wh[w] * 0.55f, wh[w], d)) * smoothstepf(-0.97f, -0.9f, y) * (1 - smoothstepf(0.65f, 0.8f, y));
  }
  return clampf(v, 0, 1);
}
static t3_texture *glass_env(void) {
  enum { S = 48 };
  static uint8_t face[6][S * S * 4];
  for (int f = 0; f < 6; f++)
    for (int j = 0; j < S; j++)
      for (int i = 0; i < S; i++) {
        float sc = 2 * ((float)i + 0.5f) / S - 1, tc = 2 * ((float)j + 0.5f) / S - 1, x, y, z;
        switch (f) { /* the GL cube faces px, nx, py, ny, pz, nz, row 0 at the top */
        case 0: x = 1, y = -tc, z = -sc; break;
        case 1: x = -1, y = -tc, z = sc; break;
        case 2: x = sc, y = 1, z = tc; break;
        case 3: x = sc, y = -1, z = -tc; break;
        case 4: x = sc, y = -tc, z = 1; break;
        default: x = -sc, y = -tc, z = -1; break;
        }
        float v = studio(x, y, z);
        float e = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - 0.055f;
        uint8_t *p = &face[f][(j * S + i) * 4];
        p[0] = (uint8_t)(e * 255 * 0.97f + 0.5f), p[1] = (uint8_t)(e * 255 * 0.99f + 0.5f), p[2] = (uint8_t)(e * 255 + 0.5f), p[3] = 255;
      }
  const uint8_t *faces[6] = { face[0], face[1], face[2], face[3], face[4], face[5] };
  t3_texture *t = t3_cube_texture_new(S, faces);
  t->color_space = T3_SRGB_COLOR_SPACE;
  return t;
}

static void bottle_nodes(cw_node parent, bw_gb *glass, bw_gb *cap) {
  geo_node(parent, "Glass", glass, GLASS, true);
  geo_node(parent, "Caps", cap, CAPS, true);
}

static void model_rack(cw_node parent, const bw_tile_def *d, uint32_t seed) {
  bw_gb *b = bw_gb_new();
  const uint32_t wood = 0xc58c4c, pallet = 0x8a6238;
  /* the pallet */
  for (int i = 0; i < 3; i++) bw_gb_box(b, v3(0, 0.025f, -0.42f + 0.21f * (float)i), v3(0.5f, 0.025f, 0.035f), 0, bw_shade(pallet, 0.85f));
  for (int i = 0; i < 5; i++) bw_gb_box(b, v3(-0.4f + 0.2f * (float)i, 0.06f, -0.21f), v3(0.07f, 0.012f, 0.25f), 0, pallet);
  /* crates: a layer of up to four, then a second layer; each crate with none over it shows its bottles' shoulders,
   * necks and caps over its top */
  int n = d->store > 8 ? 8 : d->store;
  bw_gb *glass = bw_gb_new(), *cap = bw_gb_new();
  for (int i = 0; i < n; i++) {
    int layer = i / 4, k = i % 4;
    float x = -0.24f + 0.48f * (float)(k % 2), z = -0.33f + 0.24f * (float)(k / 2), y = 0.072f + 0.16f * (float)layer;
    if (layer == 1) x *= 0.8f, z = -0.21f + (z + 0.21f) * 0.8f;
    uint32_t c = bw_shade(wood, 0.85f + 0.3f * rnd(seed + (uint32_t)i));
    float yaw = 0.06f * (rnd(seed * 7u + (uint32_t)i) - 0.5f);
    bw_gb_box(b, v3(x, y + 0.075f, z), v3(0.22f, 0.075f, 0.11f), yaw, c);
    bw_gb_box(b, v3(x, y + 0.152f, z), v3(0.205f, 0.004f, 0.095f), yaw, bw_shade(c, 0.55f)); /* the crate's dark inside */
    if (layer == 0 && k < n - 4) continue; /* under a crate of the second layer */
    for (int r = 0; r < 2; r++)
      for (int q = 0; q < 4; q++) {
        float bx = x - 0.15f + 0.1f * (float)q, bz = z - 0.045f + 0.09f * (float)r;
        bottle(glass, cap, v3(bx, y + 0.152f - 0.105f * 0.85f, bz), 0.85f, 0.1f, 14, (q + r) % 3 ? CAP_RED : CAP_CREAM);
      }
  }
  geo_node(parent, "Rack", b, VC, true);
  if (bw_gb_verts(glass)) bottle_nodes(parent, glass, cap);
  else bw_gb_free(glass), bw_gb_free(cap);
}

static cw_node model_bottler(cw_node parent, const bw_tile_def *d) {
  bw_gb *b = bw_gb_new();
  const uint32_t body = 0x2f9a96, steel = 0xa9b4bc;
  bw_gb_box(b, v3(0, 0.1f, -0.2f), v3(0.48f, 0.1f, 0.36f), 0, bw_shade(body, 0.9f));
  bw_gb_box(b, v3(0, 0.205f, -0.2f), v3(0.49f, 0.008f, 0.37f), 0, steel);
  /* the syrup tank */
  bw_gb_cyl(b, v3(0.3f, 0.2f, -0.38f), v3(0.3f, 0.62f + 0.04f * (float)d->bottle, -0.38f), 0.13f, 18, steel);
  bw_gb_dome(b, v3(0.3f, 0.62f + 0.04f * (float)d->bottle, -0.38f), 0.13f, 0.07f, 14, bw_shade(steel, 1.1f));
  bw_gb_cyl(b, v3(0.3f, 0.5f, -0.38f), v3(-0.1f, 0.5f, -0.24f), 0.025f, 8, bw_shade(steel, 0.8f)); /* the feed pipe */
  bw_gb_box(b, v3(-0.42f, 0.32f, -0.2f), v3(0.04f, 0.1f, 0.06f), 0, 0x2a2f36); /* the control box */
  geo_node(parent, "Bottler", b, VC, true);
  /* the carousel with its bottles: spins while the works runs it */
  cw_node spin = cw_node_new("Node3D", "Carousel");
  cw_node_add_child(parent, spin);
  cw_node3d_set_position(spin, v3(-0.1f, 0.21f, -0.24f));
  bw_gb *c = bw_gb_new();
  bw_gb_cyl(c, v3(0, 0, 0), v3(0, 0.05f, 0), 0.3f, 24, body);
  bw_gb_cyl(c, v3(0, 0.05f, 0), v3(0, 0.3f, 0), 0.03f, 8, steel);
  bw_gb_cyl(c, v3(0, 0.3f, 0), v3(0, 0.33f, 0), 0.22f, 20, steel);
  geo_node(spin, "Turntable", c, VC, true);
  int n = 4 + 2 * d->bottle;
  if (n > 14) n = 14;
  bw_gb *glass = bw_gb_new(), *cap = bw_gb_new();
  for (int i = 0; i < n; i++) {
    float a = 6.2832f * (float)i / (float)n, x = 0.24f * cosf(a), z = 0.24f * sinf(a);
    bottle(glass, cap, v3(x, 0.05f, z), 1.0f, 0, 20, CAP_RED);
  }
  cw_node bottles = cw_node_new("Node3D", "Bottles");
  cw_node_add_child(spin, bottles);
  bottle_nodes(bottles, glass, cap);
  return spin;
}

static cw_node model_arm(cw_node parent, const bw_tile_def *d) {
  bw_gb *b = bw_gb_new();
  const uint32_t col = 0xe07a2e, dark = 0x3a3f46;
  bw_gb_box(b, v3(0, 0.03f, -0.22f), v3(0.36f, 0.03f, 0.3f), 0, dark);
  bw_gb_cyl(b, v3(0, 0.06f, -0.22f), v3(0, 0.14f, -0.22f), 0.17f, 20, bw_shade(col, 0.8f));
  geo_node(parent, "ArmBase", b, VC, true);
  cw_node spin = cw_node_new("Node3D", "Arm");
  cw_node_add_child(parent, spin);
  cw_node3d_set_position(spin, v3(0, 0.14f, -0.22f));
  float L = 0.32f + 0.04f * (float)d->bottle;
  bw_gb *a = bw_gb_new();
  bw_gb_cyl(a, v3(0, 0, 0), v3(0, 0.12f, 0), 0.09f, 16, col);
  bw_gb_cyl(a, v3(0, 0.12f, 0), v3(0.12f, 0.12f + L * 0.85f, 0), 0.055f, 12, col);       /* the upper arm */
  bw_gb_dome(a, v3(0.12f, 0.12f + L * 0.85f, 0), 0.07f, 0.07f, 12, dark);                /* the elbow */
  bw_gb_cyl(a, v3(0.12f, 0.12f + L * 0.85f, 0), v3(0.12f + L, 0.1f + L * 0.55f, 0), 0.045f, 12, col); /* the forearm */
  float gx = 0.12f + L, gy = 0.1f + L * 0.55f;
  bw_gb_box(a, v3(gx, gy - 0.05f, 0), v3(0.04f, 0.05f, 0.05f), 0, dark);                   /* the gripper */
  bw_gb_box(a, v3(gx, gy - 0.13f, 0.035f), v3(0.015f, 0.04f, 0.012f), 0, dark);
  bw_gb_box(a, v3(gx, gy - 0.13f, -0.035f), v3(0.015f, 0.04f, 0.012f), 0, dark);
  geo_node(spin, "ArmParts", a, VC, true);
  bw_gb *glass = bw_gb_new(), *cap = bw_gb_new(); /* a bottle held by its neck */
  bottle(glass, cap, v3(gx, gy - 0.285f, 0), 0.8f, 0, 18, CAP_RED);
  bottle_nodes(spin, glass, cap);
  cw_node3d_set_rotation(spin, v3(0, 0.6f, 0));
  return spin;
}

static cw_node model_crewbot(cw_node parent, const bw_tile_def *d) {
  cw_node spin = cw_node_new("Node3D", "Bots");
  cw_node_add_child(parent, spin);
  cw_node3d_set_position(spin, v3(0, 0, -0.22f));
  bw_gb *b = bw_gb_new();
  int n = d->crew < 1 ? 1 : d->crew > 3 ? 3 : d->crew;
  for (int i = 0; i < n; i++) {
    float x = n == 1 ? 0 : -0.26f + 0.52f * (float)i / (float)(n - 1);
    const uint32_t body = 0xe8bd2c;
    bw_gb_box(b, v3(x, 0.17f, 0), v3(0.12f, 0.11f, 0.1f), 0, body);
    bw_gb_dome(b, v3(x, 0.28f, 0), 0.1f, 0.09f, 14, bw_shade(body, 1.1f));
    bw_gb_box(b, v3(x, 0.3f, 0.085f), v3(0.07f, 0.025f, 0.012f), 0, 0x22303a);           /* the visor */
    bw_gb_box(b, v3(x - 0.03f, 0.3f, 0.098f), v3(0.012f, 0.012f, 0.004f), 0, 0x9ee8ff);  /* eyes */
    bw_gb_box(b, v3(x + 0.03f, 0.3f, 0.098f), v3(0.012f, 0.012f, 0.004f), 0, 0x9ee8ff);
    for (int w = -1; w <= 1; w += 2) bw_gb_cyl(b, v3(x + 0.13f * (float)w, 0.05f, 0), v3(x + 0.1f * (float)w, 0.05f, 0), 0.05f, 12, 0x2a2f36);
    bw_gb_cyl(b, v3(x, 0.37f, 0), v3(x, 0.44f, 0), 0.008f, 6, 0x2a2f36);                 /* an antenna */
    bw_gb_dome(b, v3(x, 0.44f, 0), 0.02f, 0.02f, 8, 0xd8332a);
  }
  geo_node(spin, "Bot", b, VC, true);
  return spin;
}

static cw_node model_desk(cw_node parent, const bw_tile_def *d, t3_material **glow) {
  bw_gb *b = bw_gb_new();
  const uint32_t col = 0x5a78a8, dark = 0x2a2f36;
  bw_gb_box(b, v3(0, 0.15f, -0.25f), v3(0.46f, 0.15f, 0.22f), 0, col);
  /* the sloped top and a bank of dials */
  bw_gb_box(b, v3(0, 0.33f, -0.3f), v3(0.46f, 0.03f, 0.18f), 0, bw_shade(col, 1.15f));
  for (int i = 0; i < 4 + d->crew; i++) {
    float x = -0.38f + 0.76f * (float)i / (float)(3 + d->crew);
    bw_gb_cyl(b, v3(x, 0.36f, -0.2f), v3(x, 0.38f, -0.2f), 0.03f, 10, i % 2 ? 0xe8e2d0 : dark);
  }
  bw_gb_box(b, v3(0, 0.55f, -0.42f), v3(0.4f, 0.2f, 0.03f), 0, dark); /* the screen's frame */
  geo_node(parent, "Desk", b, VC, true);
  /* the screen: its own material, which swells (never flashes) while the works runs */
  bw_gb *s = bw_gb_new();
  bw_gb_box(s, v3(0, 0.55f, -0.388f), v3(0.36f, 0.16f, 0.004f), 0, 0xffffff);
  for (int i = 0; i < 4; i++) bw_gb_box(s, v3(-0.25f + 0.17f * (float)i, 0.5f + 0.04f * (float)(i % 2), -0.383f), v3(0.05f, 0.06f + 0.03f * (float)i, 0.002f), 0, 0x9ee8a0);
  t3_material *m = t3_mesh_standard_material_new(0x1c3a44);
  m->vertex_colors = true;
  m->emissive = bw_lin(0x3fd8c8);
  m->emissive_intensity = 0.2f;
  m->roughness = 0.3f;
  geo_node(parent, "Screen", s, m, false);
  *glow = m;
  return (cw_node){ 0 };
}

static cw_node model_saver(cw_node parent, const bw_tile_def *d) {
  bw_gb *b = bw_gb_new();
  const uint32_t col = 0x4ea866, steel = 0xa9b4bc;
  bw_gb_box(b, v3(0, 0.25f, -0.25f), v3(0.44f, 0.25f, 0.2f), 0, col);
  bw_gb_ring(b, v3(-0.12f, 0, -0.045f), 0.2f, 0.25f, 24, 0, 0, steel);
  bw_gb_box(b, v3(0.33f, 0.25f, -0.04f), v3(0.07f, 0.2f, 0.01f), 0, bw_shade(col, 0.7f)); /* louvres */
  for (int i = 0; i < 5; i++) bw_gb_box(b, v3(0.33f, 0.1f + 0.075f * (float)i, -0.03f), v3(0.065f, 0.01f, 0.01f), 0, steel);
  for (int i = 0; i < d->power && i < 5; i++) /* a leaf badge per power saved */
    bw_gb_dome(b, v3(-0.38f + 0.1f * (float)i, 0.5f, -0.2f), 0.035f, 0.03f, 8, 0xd8f0a0);
  geo_node(parent, "Saver", b, VC, true);
  cw_node spin = cw_node_new("Node3D", "Fan");
  cw_node_add_child(parent, spin);
  cw_node3d_set_position(spin, v3(-0.12f, 0.25f, -0.04f));
  cw_node3d_set_rotation(spin, v3(1.5708f, 0, 0));
  bw_gb *f = bw_gb_new();
  bw_gb_cyl(f, v3(0, -0.01f, 0), v3(0, 0.02f, 0), 0.05f, 12, 0x2a2f36);
  for (int i = 0; i < 4; i++) {
    float a = 1.5708f * (float)i;
    bw_gb_box(f, v3(0.11f * cosf(a), 0, 0.11f * sinf(a)), v3(0.08f, 0.006f, 0.035f), -a, steel);
  }
  geo_node(spin, "Blades", f, VC, true);
  return spin;
}

/* the card under a model: a rounded slab whose face shows the tile's numbers */
static void build_tile(int t) {
  const bw_tile_def *d = &BW_TILE[t];
  tile_view *tv = &V.tile[t];
  tv->pc.node = bk_card_new(BV.world, "Tile", &(bk_card_desc){ .width = LY_TILE, .height = LY_TILE, .thickness = 0.06f, .corner = 0.1f, .front = t,
                                                               .back = BW_FACE_TILEBACK, .face_px = 256, .edge = cw_hex(0x2a2f36ff) });
  tv->model = cw_node_new("Node3D", "Model");
  cw_node_add_child(tv->pc.node, tv->model);
  cw_node3d_set_position(tv->model, v3(0, 0.03f, -0.07f)); /* (clear of the numbers band) */
  cw_node3d_set_scale(tv->model, v3(0.92f, 0.92f, 0.92f));
  tv->spin = (cw_node){ 0 };
  switch (d->kind) {
  case BW_RACK: model_rack(tv->model, d, (uint32_t)t * 17u); break;
  case BW_BOTTLER: tv->spin = model_bottler(tv->model, d); break;
  case BW_ARM: tv->spin = model_arm(tv->model, d); break;
  case BW_CREWBOT: tv->spin = model_crewbot(tv->model, d); break;
  case BW_DESK: model_desk(tv->model, d, &tv->glow); break;
  case BW_SAVER: tv->spin = model_saver(tv->model, d); break;
  default: break;
  }
  tv->phase = rnd((uint32_t)t * 31u) * 6.0f;
  tv->pc.scale = tv->pc.scale_to = 1;
  tv->pc.t = 1;
  show(tv->pc.node, false);
}

/* a ghost per kind: the start tile's look, see-through, worn where a choice would put a tile */
static void build_ghost(int kind) {
  int t = -1;
  for (int i = 0; i < BW_NTILE; i++)
    if (BW_TILE[i].kind == kind && !(BW_TILE[i].flags & BW_TF_START)) { t = i; break; }
  cw_node root = cw_node_new("Node3D", "Ghost");
  cw_node_add_child(BV.world, root);
  V.ghost_card[kind] = bk_card_new(root, "GhostCard", &(bk_card_desc){ .width = LY_TILE, .height = LY_TILE, .thickness = 0.06f, .corner = 0.1f,
                                                                      .front = t, .back = BW_FACE_TILEBACK, .face_px = 256, .edge = cw_hex(0x2a2f36ff) });
  cw_node model = cw_node_new("Node3D", "Model");
  cw_node_add_child(root, model);
  cw_node3d_set_position(model, v3(0, 0.03f, -0.07f));
  cw_node3d_set_scale(model, v3(0.92f, 0.92f, 0.92f));
  const bw_tile_def *d = &BW_TILE[t];
  t3_material *gl = NULL;
  switch (kind) {
  case BW_RACK: model_rack(model, d, 5); break;
  case BW_BOTTLER: model_bottler(model, d); break;
  case BW_ARM: model_arm(model, d); break;
  case BW_CREWBOT: model_crewbot(model, d); break;
  case BW_DESK: model_desk(model, d, &gl); break;
  default: model_saver(model, d); break;
  }
  if (bk_ghost_set(root, 0.45f) < 1) CW_FATAL("bottleworks: the %s ghost has no mesh", bw_kind_name(kind));
  V.ghost[kind] = root;
  show(root, false);
}

/* a works floor: a concrete slab, its twelve bays with painted corners, the desk and saver bays, the canteen, and a
 * trim in the seat's colour */
static void build_works(int players) {
  for (int p = 0; p < BW_MAX_P; p++)
    if (cw_node_valid(V.works[p])) cw_node_free(V.works[p]), V.works[p] = (cw_node){ 0 };
  for (int p = 0; p < players; p++) {
    cw_node root = cw_node_new("Node3D", "Works");
    cw_node_add_child(BV.world, root);
    V.works[p] = root;
    /* built in the works' own units and placed (and, with fewer seats, grown) by its node */
    float ws = ly_works_s(players, p);
    cw_node3d_set_position(root, v3(ly_works_x(players, p), 0, LY_WORKS_Z0 * (1 - ws)));
    cw_node3d_set_scale(root, v3(ws, 1, ws));
    float x0 = 0, z0 = LY_WORKS_Z0, w = LY_WORKS_W, dz = LY_WORKS_D;
    bw_gb *b = bw_gb_new();
    bw_gb_box(b, v3(x0 + w * 0.5f, LY_TOP * 0.5f + 0.01f, z0 + dz * 0.5f), v3(w * 0.5f, LY_TOP * 0.5f, dz * 0.5f), 0, 0xc9c1b0);
    /* the trim */
    uint32_t sc = BW_SEAT_RGB[p];
    bw_gb_box(b, v3(x0 + w * 0.5f, LY_TOP + 0.03f, z0 + 0.04f), v3(w * 0.5f, 0.03f, 0.04f), 0, sc);
    bw_gb_box(b, v3(x0 + w * 0.5f, LY_TOP + 0.03f, z0 + dz - 0.04f), v3(w * 0.5f, 0.03f, 0.04f), 0, sc);
    bw_gb_box(b, v3(x0 + 0.04f, LY_TOP + 0.03f, z0 + dz * 0.5f), v3(0.04f, 0.03f, dz * 0.5f), 0, sc);
    bw_gb_box(b, v3(x0 + w - 0.04f, LY_TOP + 0.03f, z0 + dz * 0.5f), v3(0.04f, 0.03f, dz * 0.5f), 0, sc);
    /* the bays: darker squares with yellow corner marks; the paid bays striped */
    for (int bay = 0; bay < BW_BAYS; bay++) {
      t3_vec3 c = ly_bay_l(bay);
      bool paid = bay >= BW_PAID_BAY && bay < BW_FLOOR;
      uint32_t floor = bay >= BW_FLOOR ? 0xa9b4b8 : paid ? 0xb0a48c : 0xb3aa98;
      bw_gb_box(b, v3(c.x, LY_TOP + 0.004f, c.z), v3(0.68f, 0.004f, 0.68f), 0, floor);
      for (int k = 0; k < 4; k++) {
        float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f;
        bw_gb_box(b, v3(c.x + sx * 0.6f, LY_TOP + 0.01f, c.z + sz * 0.66f), v3(0.08f, 0.006f, 0.02f), 0, 0xf2c230);
        bw_gb_box(b, v3(c.x + sx * 0.66f, LY_TOP + 0.01f, c.z + sz * 0.6f), v3(0.02f, 0.006f, 0.08f), 0, 0xf2c230);
      }
    }
    /* the canteen: low walls, benches and a coffee urn */
    t3_vec3 ct = ly_canteen_l();
    bw_gb_box(b, v3(ct.x, LY_TOP + 0.005f, ct.z), v3(0.68f, 0.005f, 0.68f), 0, 0xc9b48c);
    bw_gb_box(b, v3(ct.x, LY_TOP + 0.08f, ct.z - 0.68f), v3(0.7f, 0.08f, 0.02f), 0, 0xe6dcc6);
    bw_gb_box(b, v3(ct.x + 0.68f, LY_TOP + 0.08f, ct.z), v3(0.02f, 0.08f, 0.7f), 0, 0xe6dcc6);
    bw_gb_cyl(b, v3(ct.x + 0.5f, LY_TOP, ct.z - 0.5f), v3(ct.x + 0.5f, LY_TOP + 0.22f, ct.z - 0.5f), 0.07f, 12, 0xb0b8c0);
    /* the crew strip */
    bw_gb_box(b, v3(x0 + 1.85f, LY_TOP + 0.003f, LY_WORKS_Z + 5.25f), v3(1.8f, 0.003f, 0.3f), 0, 0xa39a88);
    geo_node(root, "Floor", b, VC, false);
    /* the paid bays' plates (until opened) */
    for (int k = 0; k < 2; k++) {
      V.paid_plate[p][k] = bk_card_new(root, "PaidPlate", &(bk_card_desc){ .width = 1.15f, .height = 1.15f, .thickness = 0.015f, .corner = 0.08f,
                                                                           .front = BW_FACE_TILEBACK + 3, .back = -1, .face_px = 192 });
      t3_vec3 c = ly_bay_l(BW_PAID_BAY + k);
      cw_node3d_set_position(V.paid_plate[p][k], v3(c.x, LY_TOP + 0.015f, c.z));
    }
  }
  V.works_for = players;
}

static void belt_place(float rows);
static void build_table(void) {
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *floor = t3_mesh_standard_material_new(0xffffff);
  floor->roughness = 0.51f;
  t3_material_set_map(floor, tt);
  t3_geometry *tg = t3_plane_geometry_new(90, 60, 1, 1);
  float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
  for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 6;
  cw_node tn = bw_mesh_node(BV.world, "Table", tg, &floor, 1, false);
  cw_node3d_set_rotation(tn, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(floor);
  bw_gb *b = bw_gb_new();
  /* the market belt: a long rubber belt with rollers at its ends, one row of tiles deep (belt_sync stretches it to the
   * rows the market holds and folds it shut while the market is empty, so no empty strip of belt shows) */
  {
    float half = (float)LY_MARKET_ROW * 0.5f * LY_MARKET_PITCH + 0.25f;
    bw_gb *bb = bw_gb_new();
    bw_gb_box(bb, v3(0, 0.05f, 0), v3(half, 0.05f, LY_BELT_HALF), 0, 0x50565e);
    for (int i = 0; i < 24; i++) /* the belt's slats */
      bw_gb_box(bb, v3(-half + (float)i * half / 12.0f + half / 24.0f, 0.101f, 0), v3(0.012f, 0.002f, LY_BELT_HALF - 0.05f), 0, 0x3e434a);
    for (int s = -1; s <= 1; s += 2) bw_gb_cyl(bb, v3(half * (float)s, 0.1f, -LY_BELT_HALF), v3(half * (float)s, 0.1f, LY_BELT_HALF), 0.1f, 14, 0x8a949c);
    V.belt = geo_node(BV.world, "Belt", bb, VC, false);
    for (int i = 0; i < 2; i++) {
      bw_gb *rb = bw_gb_new();
      bw_gb_box(rb, v3(0, 0.08f, 0), v3(half + 0.12f, 0.08f, 0.05f), 0, 0xe0b02a);
      V.belt_rail[i] = geo_node(BV.world, "BeltRail", rb, VC, false);
    }
    V.belt_rows = 1;
    belt_place(1);
  }
  /* the supply shelf */
  float sx0 = LY_SUPPLY_X0 - 0.85f, sx1 = LY_SUPPLY_X0 + (float)(BW_KINDS - 1) * LY_SUPPLY_PITCH + 0.85f;
  bw_gb_box(b, v3((sx0 + sx1) * 0.5f, 0.04f, LY_TOPROW_Z + 0.25f), v3((sx1 - sx0) * 0.5f, 0.04f, 1.25f), 0, 0x4d5560);
  /* the order rack */
  bw_gb_box(b, v3(LY_ORDER_X0 + 1.5f * LY_ORDER_PITCH + 0.6f, 0.03f, LY_TOPROW_Z), v3(3.6f, 0.03f, 0.75f), 0, 0x4d5560);
  /* the power gauge: a panel with eleven lamp sockets */
  bw_gb_box(b, v3(LY_GAUGE_X0 + 2.75f, 0.06f, LY_TOPROW_Z + 0.05f), v3(3.15f, 0.06f, 1.05f), 0, 0x30353c);
  for (int i = 1; i <= 11; i++) {
    t3_vec3 g = ly_gauge(i);
    bw_gb_cyl(b, v3(g.x, 0.12f, g.z - 0.3f), v3(g.x, 0.17f, g.z - 0.3f), 0.17f, 16, 0x8a949c);
    bw_gb_dome(b, v3(g.x, 0.17f, g.z - 0.3f), 0.12f, 0.1f, 12, bw_mix(0x5c5040, 0xb08040, (float)i / 11.0f));
  }
  geo_node(BV.world, "Fixtures", b, VC, false);
  /* name plates under the supply columns and the scale under the lamps */
  for (int k = 0; k < BW_KINDS; k++) {
    cw_node c = bk_card_new(BV.world, "ColumnPlate", &(bk_card_desc){ .width = 1.45f, .height = 0.5f, .thickness = 0.02f, .corner = 0.06f,
                                                                       .front = BW_FACE_COLUMN0 + k, .back = -1, .face_px = 128 });
    t3_vec3 at = ly_column(k);
    cw_node3d_set_position(c, v3(at.x, 0.09f, at.z + 1.05f));
  }
  cw_node gs = bk_card_new(BV.world, "Scale", &(bk_card_desc){ .width = 6.0f, .height = 0.5f, .thickness = 0.02f, .corner = 0.06f,
                                                               .front = BW_FACE_GAUGE, .back = -1, .face_px = 128 });
  cw_node3d_set_position(gs, v3(LY_GAUGE_X0 + 2.75f, 0.13f, LY_TOPROW_Z + 0.5f));
  /* the lit lamp: a warm bulb over the price, glowing brighter as the price climbs */
  V.bulb_mat = bw_flat_material(0xffe0a0, 0.3f, 0);
  V.bulb_mat->emissive = bw_lin(0xffb040);
  V.bulb_mat->emissive_intensity = 1.2f;
  bw_gb *bb = bw_gb_new();
  bw_gb_dome(bb, v3(0, 0, 0), 0.13f, 0.17f, 14, 0xffffff);
  V.bulb = geo_node(BV.world, "Bulb", bb, V.bulb_mat, false);
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  bw_paint_face(face, px);
}

void bw_view_init(cw_tree *tree, cw_node world, cw_node cam, bw_game *g) {
  memset(&BV, 0, sizeof BV);
  memset(&V, 0, sizeof V);
  BV.tree = tree, BV.world = world, BV.cam = cam, BV.g = g;
  bk_cards_init(tree, paint, NULL);
  bw_sound_init();
  VC = bw_vc_material(0.6f);
  GLASS = bw_vc_material(0.1f); /* polished glass: a tight highlight from the sun */
  CAPS = bw_vc_material(0.32f); /* pressed tin, painted */
  CAPS->metalness = 0.35f;
  t3_texture *env = glass_env();
  t3_material_set_texture(GLASS, T3_ENV_MAP, env);
  t3_material_set_texture(CAPS, T3_ENV_MAP, env);
  GLASS->env_map_intensity = 2.0f;
  CAPS->env_map_intensity = 0.6f;
  t3_release(env);
  build_table();
  for (int t = 0; t < BW_NTILE; t++) build_tile(t);
  for (int k = 0; k < BW_KINDS; k++) build_ghost(k);
  /* crew: a figure per crew member, in the seat's colour; temps wear a white hard hat */
  bw_gb *mb = bw_gb_new();
  bw_gb_cyl(mb, v3(0, 0, 0), v3(0, 0.3f, 0), 0.13f, 14, 0xffffff);
  bw_gb_dome(mb, v3(0, 0.3f, 0), 0.13f, 0.06f, 12, 0xffffff);
  bw_gb_dome(mb, v3(0, 0.38f, 0), 0.11f, 0.11f, 12, 0xffffff);
  bw_gb_dome(mb, v3(0, 0.38f, 0), 0.11f, -0.1f, 12, 0xffffff);
  t3_geometry *mg = bw_gb_geometry(mb);
  bw_gb_free(mb);
  bw_gb *hb = bw_gb_new();
  bw_gb_dome(hb, v3(0, 0.43f, 0), 0.125f, 0.09f, 12, 0xf6f6f0);
  bw_gb_cyl(hb, v3(0, 0.425f, 0), v3(0, 0.44f, 0), 0.16f, 14, 0xf6f6f0);
  t3_geometry *hg = bw_gb_geometry(hb);
  bw_gb_free(hb);
  t3_material *hat = bw_flat_material(0xf4f2ea, 0.5f, 0);
  for (int p = 0; p < BW_MAX_P; p++)
    for (int i = 0; i < CREW_PER_SEAT; i++) {
      t3_material *m = bw_flat_material(BW_SEAT_RGB[p], 0.55f, 0);
      V.crew_mat[p][i] = m;
      piece *c = &V.crew[p][i];
      c->node = cw_node_new("Node3D", "Crew");
      cw_node_add_child(world, c->node);
      bw_mesh_node(c->node, "Body", mg, &m, 1, true);
      t3_release(m);
      if (i >= BW_CREW) V.crew_hat[p][i] = bw_mesh_node(c->node, "Hat", hg, &hat, 1, true);
      c->scale = c->scale_to = 1, c->t = 1;
      show(c->node, false);
    }
  t3_release(mg), t3_release(hg), t3_release(hat);
  /* order tiles: round tokens with their number; power tiles: small squares */
  for (int n = 1; n < ORDER_TOKENS; n++) {
    piece *o = &V.order[n];
    o->node = bk_card_new(world, "Order", &(bk_card_desc){ .width = 0.95f, .height = 0.95f, .thickness = 0.09f, .corner = 0.47f,
                                                          .front = BW_FACE_ORD0 + n, .back = BW_FACE_ORDBACK, .face_px = 192, .edge = cw_hex(0xe8dcc0ff) });
    o->scale = o->scale_to = 1, o->t = 1;
    show(o->node, false);
  }
  for (int i = 0; i < POWER_TILES; i++) {
    piece *w = &V.power[i];
    w->node = bk_card_new(world, "Power", &(bk_card_desc){ .width = 0.62f, .height = 0.62f, .thickness = 0.05f, .corner = 0.06f,
                                                          .front = BW_FACE_PW0, .back = BW_FACE_PWBACK, .face_px = 128, .edge = cw_hex(0x30353cff) });
    w->scale = w->scale_to = 1, w->t = 1;
    show(w->node, false);
  }
  /* the option plates */
  for (int i = 0; i < LY_OPTS; i++) {
    V.plate[i] = bk_card_new(world, "Option", &(bk_card_desc){ .width = LY_OPT_W, .height = LY_OPT_D, .thickness = 0.06f, .corner = 0.1f,
                                                              .front = BW_FACE_OPT0 + i, .back = -1, .face_px = 160, .edge = cw_hex(0x1c2026ff) });
    show(V.plate[i], false);
  }
  /* hint rings round lit targets, the cursor ring and bead */
  bw_gb *rb = bw_gb_new();
  bw_gb_ring(rb, v3(0, 0, 0), 0.62f, 0.7f, 32, 0, 0.004f, 0xffffff);
  t3_geometry *rg = bw_gb_geometry(rb);
  bw_gb_free(rb);
  for (int t = 0; t < LY_T_OPT0; t++) {
    V.hint_mat[t] = bw_flat_material(0xffffff, 0.5f, 0);
    V.hint[t] = bw_mesh_node(world, "Hint", rg, &V.hint_mat[t], 1, false);
    show(V.hint[t], false);
  }
  t3_release(rg);
  V.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, V.marker);
  cw_node_set(V.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(V.marker, "size", cw_val_vec3(1.55f, 0.012f, 1.55f));
  cw_node_set(V.marker, "layers", cw_val_int(2));
  V.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(world, V.pointer);
  cw_node_set(V.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(V.pointer, "size", cw_val_vec3(0.2f, 0.2f, 0.2f));
  cw_node_set(V.pointer, "layers", cw_val_int(2));
  cw_node3d_set_position(cam, v3(0, 28.2f, 16.3f));
  cw_node3d_look_at(cam, v3(0, 0, 0.35f), v3(0, 1, 0));
  bk_deltas_init(&BV.deltas);
  BV.deltas.rise = 0.03f;
}

void bw_view_start(void) {
  const bw_state *s = bw_game_state(BV.g);
  build_works(s->players);
  for (int t = 0; t < BW_NTILE; t++) V.tile[t].pc.shown = false, V.tile[t].pc.t = 1, V.tile[t].run = 0, show(V.tile[t].pc.node, false);
  for (int p = 0; p < BW_MAX_P; p++) {
    for (int i = 0; i < CREW_PER_SEAT; i++) V.crew[p][i].shown = false, V.crew[p][i].t = 1, show(V.crew[p][i].node, false);
    bk_counter_init(&BV.cash[p], s->p[p].cash);
  }
  for (int n = 1; n < ORDER_TOKENS; n++) V.order[n].shown = false, V.order[n].t = 1, show(V.order[n].node, false);
  for (int i = 0; i < POWER_TILES; i++) V.power[i].shown = false, V.power[i].t = 1, show(V.power[i].node, false);
  BV.event[0] = 0, BV.event_seat = -1, BV.event_age = 99;
  BV.last_decisions = s->decisions, BV.last_round = s->round, BV.last_price = s->price;
  V.shown_turn = -2, V.shown_cursor = -1, V.shown_laid = -1, V.shown_over = false;
}

const bw_view_stats *bw_view_stats_get(void) { return &BV.stats; }

/* ── pieces ──────────────────────────────────────────────────────────── */
/* a piece goes somewhere: a hop (lift, travel, land with a little squash) when it moves, at once when it first shows */
static bool place_piece(piece *p, t3_vec3 to, float scale, bool on) {
  bool landed = false;
  if (!on) {
    if (p->shown) show(p->node, false), p->shown = false;
    return false;
  }
  if (!p->shown) {
    p->shown = true;
    p->at = p->from = to;
    p->from.y += 1.4f;
    p->to = to;
    p->t = 0;
    p->scale = scale;
    show(p->node, true);
  } else if (fabsf(to.x - p->to.x) > 1e-3f || fabsf(to.z - p->to.z) > 1e-3f || fabsf(to.y - p->to.y) > 1e-3f) {
    p->from = p->at, p->to = to, p->t = 0;
  }
  p->scale_to = scale;
  return landed;
}
static bool step_piece(piece *p, float dt, float dur, float lift) {
  if (!p->shown) return false;
  float t0 = p->t;
  p->t = clampf(p->t + dt / dur, 0, 1);
  float u = smooth(p->t);
  float dist = hypotf(p->to.x - p->from.x, p->to.z - p->from.z);
  float hop = lift * sinf(p->t * 3.14159f) * clampf(dist * 0.5f, 0.15f, 1.0f);
  p->at.x = p->from.x + (p->to.x - p->from.x) * u;
  p->at.z = p->from.z + (p->to.z - p->from.z) * u;
  p->at.y = p->from.y + (p->to.y - p->from.y) * u + hop;
  p->scale += (p->scale_to - p->scale) * clampf(dt * 8, 0, 1);
  float sq = p->t > 0.82f && p->t < 1 ? 1 - 0.14f * sinf((p->t - 0.82f) / 0.18f * 3.14159f) : 1;
  cw_node3d_set_position(p->node, p->at);
  cw_node3d_set_scale(p->node, v3(p->scale * (1 + (1 - sq) * 0.5f), p->scale * sq, p->scale * (1 + (1 - sq) * 0.5f)));
  return t0 < 1 && p->t >= 1;
}

/* where every tile belongs now */
/* the belt as deep as rows of tiles, row 0 under ly_market(0..LY_MARKET_ROW-1); below one row it folds toward its
 * middle line, rollers and rails with it, and at none it is gone */
static void belt_place(float rows) {
  float open = fminf(fmaxf(rows, 0), 1), more = fmaxf(rows - 1, 0);
  float halfd = LY_BELT_HALF * open + 0.5f * LY_MARKET_PITCH * more, zc = LY_MARKET_Z0 + 0.5f * LY_MARKET_PITCH * more;
  bool on = open > 0.02f;
  show(V.belt, on);
  for (int i = 0; i < 2; i++) show(V.belt_rail[i], on);
  if (!on) return;
  cw_node3d_set_position(V.belt, v3(LY_MARKET_X, 0, zc));
  cw_node3d_set_scale(V.belt, v3(1, 1, halfd / LY_BELT_HALF));
  for (int i = 0; i < 2; i++) cw_node3d_set_position(V.belt_rail[i], v3(LY_MARKET_X, 0, zc + (i ? 1.0f : -1.0f) * (halfd + 0.02f)));
}
/* the rows the belt holds: the market's, one while tiles are moved onto it (the market phases), none when the market
 * is empty. Test switch BOTTLEWORKS_TEST_BELT_OLD=1 (the belt check's control): an empty market keeps a row of bare
 * belt. */
static void belt_sync(const bw_state *s, float dt) {
  static int old = -1;
  if (old < 0) {
    const char *e = cw_test_env("BOTTLEWORKS_TEST_BELT_OLD");
    old = e && *e == '1';
  }
  bool filling = s->phase == BW_PH_MARKET || s->phase == BW_PH_EXTRA;
  int rows = s->nmarket > 0 ? (s->nmarket + LY_MARKET_ROW - 1) / LY_MARKET_ROW : (filling || old) ? 1 : 0;
  float k = 1.0f - expf(-dt * 6.0f);
  V.belt_rows += ((float)rows - V.belt_rows) * k;
  if (fabsf(V.belt_rows - (float)rows) < 0.002f) V.belt_rows = (float)rows;
  belt_place(V.belt_rows);
  V.belt_closed_t = s->nmarket == 0 && !filling ? V.belt_closed_t + dt : 0;
  if (V.belt_closed_t > 1.0f && V.belt_rows > 0.02f) BV.stats.belt_empty++;
}

static void sync_tiles(const bw_state *s, float dt) {
  belt_sync(s, dt);
  int n = s->players;
  int knocks = 0;
  /* supply stacks: cheapest on top */
  for (int k = 0; k < BW_KINDS; k++) {
    int ids[BW_NTILE_MAX], m = 0;
    for (int t = 0; t < BW_NTILE; t++)
      if (s->loc[t] == BW_L_SUPPLY && BW_TILE[t].kind == k) ids[m++] = t;
    for (int i = 1; i < m; i++) /* by cost, dearest at the bottom */
      for (int j = i; j > 0 && BW_TILE[ids[j]].cost > BW_TILE[ids[j - 1]].cost; j--) { int x = ids[j]; ids[j] = ids[j - 1], ids[j - 1] = x; }
    t3_vec3 c = ly_column(k);
    for (int i = 0; i < m; i++) {
      tile_view *tv = &V.tile[ids[i]];
      place_piece(&tv->pc, v3(c.x, LY_TOP + 0.03f + 0.062f * (float)i, c.z), 1, true);
      bool top = i == m - 1;
      if (top != tv->card_up) show(tv->model, top), tv->card_up = top;
    }
  }
  for (int i = 0; i < s->nmarket; i++) {
    tile_view *tv = &V.tile[(int)s->market[i]];
    place_piece(&tv->pc, ly_market(i), 1, true);
    if (!tv->card_up) show(tv->model, true), tv->card_up = true;
  }
  for (int p = 0; p < n; p++) {
    const bw_player *q = &s->p[p];
    for (int b = 0; b < BW_BAYS; b++)
      if (q->bay[b] >= 0) {
        tile_view *tv = &V.tile[(int)q->bay[b]];
        place_piece(&tv->pc, ly_bay(n, p, b), ly_works_s(n, p), true);
        if (!tv->card_up) show(tv->model, true), tv->card_up = true;
      }
    for (int k = 0; k < BW_KEEP; k++)
      if (q->kept[k] >= 0) {
        tile_view *tv = &V.tile[(int)q->kept[k]];
        t3_vec3 at = ly_kept(n, p, k);
        at.y += 0.02f;
        place_piece(&tv->pc, at, 0.66f * ly_works_s(n, p), true);
        if (!tv->card_up) show(tv->model, true), tv->card_up = true;
      }
    for (int k = 0; k < 2; k++) show(V.paid_plate[p][k], !(q->opened & (1 << k)) && q->bay[BW_PAID_BAY + k] < 0);
  }
  if (s->phase == BW_PH_PLACE && s->to_place >= 0) { /* the tile in hand hovers over its works */
    tile_view *tv = &V.tile[s->to_place];
    t3_vec3 at = ly_bay(n, s->cur, 5);
    float ws = ly_works_s(n, s->cur);
    at.x += 0.75f * ws, at.y += 1.3f + 0.06f * sinf(V.now * 2.2f);
    place_piece(&tv->pc, at, ws, true);
    if (!tv->card_up) show(tv->model, true), tv->card_up = true;
  }
  for (int t = 0; t < BW_NTILE; t++) {
    tile_view *tv = &V.tile[t];
    bool somewhere = s->loc[t] != BW_L_BOX;
    if (!somewhere) place_piece(&tv->pc, v3(0, 0, 0), 1, false);
    if (step_piece(&tv->pc, dt, 0.5f, 1.1f)) {
      BV.stats.tiles_landed++;
      if (!knocks++) bw_sound_play(BW_SND_THUNK, 0.5f, 0.92f + 0.16f * rnd((uint32_t)t * 13u + 5u));
    }
  }
}

/* machines run while their works runs them: carousels turn, arms swing, fans spin, bots bob, screens swell */
static void sync_machines(const bw_state *s, float dt) {
  int running = 0;
  for (int p = 0; p < s->players; p++) {
    const bw_player *q = &s->p[p];
    for (int b = 0; b < BW_BAYS; b++) {
      int t = q->bay[b];
      if (t < 0) continue;
      tile_view *tv = &V.tile[t];
      int k = BW_TILE[t].kind;
      bool on = k == BW_DESK || k == BW_SAVER ? true : (q->run_mask & (1 << b)) != 0;
      if (k == BW_RACK) continue;
      tv->run += ((on ? 1.0f : 0.0f) - tv->run) * clampf(dt * 2.5f, 0, 1);
      running += on;
      float speed = tv->run;
      tv->phase += dt * speed;
      if (!cw_node_valid(tv->spin) && k != BW_DESK) continue;
      switch (k) {
      case BW_BOTTLER: cw_node3d_set_rotation(tv->spin, v3(0, tv->phase * 1.8f, 0)); break;
      case BW_ARM: cw_node3d_set_rotation(tv->spin, v3(0, 0.6f + 1.0f * sinf(tv->phase * 1.6f) * speed, 0)); break;
      case BW_CREWBOT: {
        float bob = 0.025f * fabsf(sinf(tv->phase * 5.0f)) * speed;
        cw_node3d_set_position(tv->spin, v3(0.06f * sinf(tv->phase * 1.3f) * speed, bob, -0.22f));
        break;
      }
      case BW_SAVER: cw_node3d_set_rotation(tv->spin, v3(1.5708f, tv->phase * 6.0f, 0)); break;
      case BW_DESK:
        if (tv->glow) tv->glow->emissive_intensity = 0.15f + 0.55f * tv->run * (0.75f + 0.25f * sinf(V.now * 1.2f + tv->phase));
        break;
      default: break;
      }
    }
  }
  BV.stats.machines_running = running;
}

/* crew: in the canteen, on the order tile (a bid), busy (spent building this round), or free in the line */
static void sync_crew(const bw_state *s, float dt) {
  int n = s->players;
  for (int p = 0; p < BW_MAX_P; p++) {
    const bw_player *q = &s->p[p];
    int total = p < n ? bw_total_crew(s, p) : 0;
    int canteen = q->crew_in, bid = q->tile > 0 ? q->bid : 0, used = q->used;
    for (int i = 0; i < CREW_PER_SEAT; i++) {
      piece *c = &V.crew[p][i];
      if (i >= total) { place_piece(c, v3(0, 0, 0), 1, false); continue; }
      t3_vec3 at;
      float ws = p < n ? ly_works_s(n, p) : 1; /* crew at their works' scale */
      if (i < canteen) {
        t3_vec3 ct = ly_canteen(n, p);
        at = v3(ct.x + (-0.42f + 0.32f * (float)(i % 3)) * ws, LY_TOP + 0.01f, ct.z + (-0.36f + 0.34f * (float)(i / 3)) * ws);
      } else if (i < canteen + bid) {
        t3_vec3 bd = ly_badge(n, p);
        int k = i - canteen;
        at = v3(bd.x + (-0.25f + 0.25f * (float)(k % 3)) * ws, LY_TOP + 0.14f, bd.z + (-0.2f + 0.25f * (float)(k / 3)) * ws);
      } else if (i < canteen + bid + used) {
        at = ly_crew_spot(n, p, 8 - (i - canteen - bid)); /* busy: at the far end of the line */
        at.z -= 0.18f * ws;
      } else
        at = ly_crew_spot(n, p, i - canteen - bid - used);
      place_piece(c, at, ws, true);
      if (step_piece(c, dt, 0.4f, 0.5f)) BV.stats.crew_moved++;
    }
  }
}

static void sync_tokens(const bw_state *s, float dt) {
  int n = s->players;
  bool where[ORDER_TOKENS] = { 0 };
  t3_vec3 at[ORDER_TOKENS];
  for (int i = 0; i < s->ndrawn; i++)
    if (s->drawn[i]) where[s->drawn[i]] = true, at[s->drawn[i]] = ly_order(i);
  for (int p = 0; p < n; p++) {
    const bw_player *q = &s->p[p];
    if (q->tile) where[q->tile] = true, at[q->tile] = ly_badge(n, p);
    else if (q->old_tile && !where[q->old_tile]) { /* while the auction runs the old tile waits beside the works, a little lower */
      where[q->old_tile] = true;
      at[q->old_tile] = ly_badge(n, p);
      at[q->old_tile].x -= 0.0f;
      at[q->old_tile].y -= 0.0f;
    }
  }
  /* the face-down stack: the rest, piled at the rack's end */
  int pile = 0;
  for (int t = 1; t < ORDER_TOKENS; t++) {
    piece *o = &V.order[t];
    if (!where[t] && (s->in_stack & (1 << t))) {
      place_piece(o, v3(LY_ORDER_X0 + 4.0f * LY_ORDER_PITCH + 0.2f, LY_TOP + 0.05f + 0.1f * (float)pile++, LY_TOPROW_Z), 1, true);
      cw_node3d_set_rotation(o->node, v3(0, 0, 3.14159f)); /* face down */
    } else if (where[t]) {
      at[t].y += 0.05f;
      int on_works = -1; /* a seat's order tile at its works' scale */
      for (int p = 0; p < n; p++)
        if (s->p[p].tile == t || (!s->p[p].tile && s->p[p].old_tile == t)) on_works = p;
      place_piece(o, at[t], on_works >= 0 ? ly_works_s(n, on_works) : 1, true);
      cw_node3d_set_rotation(o->node, v3(0, 0, 0));
    } else
      place_piece(o, v3(0, 0, 0), 1, false);
    step_piece(o, dt, 0.5f, 0.9f);
  }
  /* power tiles: those drawn lie face up beside the gauge, the rest of the five face down */
  int drawn[3] = { 2 - s->power_left[0], 4 - s->power_left[1], 2 - s->power_left[2] };
  int nd = 0;
  for (int v = 0; v < 3; v++)
    for (int i = 0; i < drawn[v]; i++) {
      piece *w = &V.power[nd];
      V.power_value[nd] = v;
      bk_card_set_front(w->node, BW_FACE_PW0 + v);
      place_piece(w, v3(LY_GAUGE_X0 - 0.15f + 0.72f * (float)nd, LY_TOP + 0.13f, LY_TOPROW_Z - 0.75f), 1, true);
      cw_node3d_set_rotation(w->node, v3(0, 0, 0));
      nd++;
    }
  int left = BW_ROUNDS - s->power_drawn;
  for (int i = 0; i < POWER_TILES; i++) {
    piece *w = &V.power[i];
    if (i >= nd && i < nd + left) {
      place_piece(w, v3(LY_GAUGE_X0 + 5.6f, LY_TOP + 0.15f + 0.055f * (float)(i - nd), LY_TOPROW_Z - 0.75f), 1, true);
      cw_node3d_set_rotation(w->node, v3(0, 0, 3.14159f));
    } else if (i >= nd + left)
      place_piece(w, v3(0, 0, 0), 1, false);
    step_piece(w, dt, 0.5f, 0.8f);
  }
  /* the bulb over the price */
  t3_vec3 g = ly_gauge(s->price > 11 ? 11 : s->price);
  t3_vec3 cur = cw_node3d_position(V.bulb);
  t3_vec3 want = v3(g.x, 0.27f, g.z - 0.3f);
  if (cur.y < 0.1f) cur = want;
  cur.x += (want.x - cur.x) * clampf(dt * 4, 0, 1);
  cw_node3d_set_position(V.bulb, v3(cur.x, want.y, want.z));
  V.bulb_mat->emissive_intensity = 1.0f + 0.12f * (float)s->price + 0.15f * sinf(V.now * 1.5f);
}

static void sync_targets(const bw_state *s) {
  bw_game *g = BV.g;
  int turn = bk_match_turn(g->match);
  bool over = bk_match_over(g->match);
  bool person = turn >= 0 && !over && !bw_game_is_cpu(g, turn) && !g->help_open;
  cw_color tc = turn >= 0 ? cw_hex((BW_SEAT_RGB[turn] << 8) | 0xff) : cw_hex(0xffffffff);
  /* option plates: their words change with the choice (each a face of its own, painted again when it changes) */
  for (int i = 0; i < LY_OPTS; i++) {
    int t = LY_T_OPT0 + i;
    bool on = !over && i < g->nopts && g->tmove[t] != BK_MOVE_NONE;
    show(V.plate[i], on);
    if (!on) continue;
    char lab[48], sub[48];
    bw_option_words(s, g->tmove[t], lab, sizeof lab, sub, sizeof sub);
    if (strcmp(lab, BV.opt_label[i]) || strcmp(sub, BV.opt_sub[i])) {
      snprintf(BV.opt_label[i], sizeof BV.opt_label[i], "%s", lab);
      snprintf(BV.opt_sub[i], sizeof BV.opt_sub[i], "%s", sub);
      bk_card_face_refresh(BW_FACE_OPT0 + i);
    }
    float glow = turn >= 0 ? bk_select_glow(g->sel, turn, t) : 0;
    t3_vec3 at = g->tpos[t];
    float sc = 1 + 0.08f * glow;
    at.y += 0.12f * glow + 0.5f * LY_OPT_D * sc * sinf(0.55f); /* tilted 0.55 up toward the players: its near edge stays above the cloth */
    cw_node3d_set_position(V.plate[i], at);
    cw_node3d_set_scale(V.plate[i], v3(sc, sc, sc));
    cw_node3d_set_rotation(V.plate[i], v3(0.55f, 0, 0)); /* turned up toward the players */
  }
  /* rings round every lit board target while a person chooses: a slow swell, never a flash */
  float sw = 1.0f + 0.06f * (0.5f + 0.5f * sinf(V.now * 2.4f));
  for (int t = 0; t < LY_T_OPT0; t++) {
    bool lit = person && g->tmove[t] != BK_MOVE_NONE;
    show(V.hint[t], lit);
    if (!lit) continue;
    t3_vec3 p = g->tpos[t];
    float r = (t >= LY_T_KEPT0 && t < LY_T_OPT0 ? 0.78f : t < LY_T_COL0 ? 0.8f : 1.0f) * (t >= LY_T_BAY0 ? ly_works_s(s->players, turn) : 1);
    cw_node3d_set_position(V.hint[t], v3(p.x, LY_TOP + 0.012f, p.z));
    cw_node3d_set_scale(V.hint[t], v3(r * sw, 1, r * sw));
    V.hint_mat[t]->color = bw_lin(BW_SEAT_RGB[turn]);
    V.hint_mat[t]->emissive = bw_lin(BW_SEAT_RGB[turn]);
    V.hint_mat[t]->emissive_intensity = 0.4f;
  }
  /* the cursor and the ghost of what a confirm would do */
  int tg = turn >= 0 && !over ? bk_select_target(g->sel, turn) : -1;
  bool on = tg >= 0 && g->tmove[tg] != BK_MOVE_NONE && !(g->help_open && !bw_game_is_cpu(g, turn));
  bool board = on && tg < LY_T_OPT0;
  show(V.marker, board);
  show(V.pointer, on && board);
  for (int k = 0; k < BW_KINDS; k++) show(V.ghost[k], false);
  if (!on) return;
  t3_vec3 at = g->tpos[tg];
  float bob = 0.05f * sinf(V.now * 2.2f);
  float msz = (tg < LY_T_COL0 ? 1.0f : tg >= LY_T_KEPT0 ? 1.0f : 1.55f) * (tg >= LY_T_BAY0 ? ly_works_s(s->players, turn) : 1);
  cw_node_set(V.marker, "size", cw_val_vec3(msz, 0.012f, msz));
  cw_node3d_set_position(V.marker, v3(at.x, LY_TOP + 0.008f, at.z));
  cw_node_set(V.marker, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(V.marker, "emissive", cw_val_color(tc.r * 0.5f, tc.g * 0.5f, tc.b * 0.5f, 1));
  cw_node3d_set_position(V.pointer, v3(at.x, at.y + 1.25f + bob, at.z));
  cw_node_set(V.pointer, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(V.pointer, "emissive", cw_val_color(tc.r * 0.7f, tc.g * 0.7f, tc.b * 0.7f, 1));
  bk_move m = g->tmove[tg];
  int k = bw_mv_kind(m), a = bw_mv_a(m), tile = -1;
  t3_vec3 gat = at;
  float gk = 1; /* a ghost on a works at the works' scale */
  if (k == BW_MV_PLACE) tile = s->to_place, gk = ly_works_s(s->players, turn);
  else if (k == BW_MV_SETKEPT) {
    tile = s->p[turn].kept[a];
    for (int b = 0; b < BW_BAYS; b++)
      if (bw_bay_ok(s, turn, tile, b)) { gat = ly_bay(s->players, turn, b); break; }
    gk = ly_works_s(s->players, turn);
  } else if (k == BW_MV_COLUMN) {
    tile = bw_column_top(s, a);
    gat = ly_market(s->nmarket);
  } else if (k == BW_MV_BUY) {
    tile = s->market[a];
    gat = ly_bay(s->players, turn, 5);
    gat.x += 0.75f * ly_works_s(s->players, turn), gat.y += 1.3f;
    for (int b = 0; b < BW_BAYS; b++)
      if (bw_bay_ok(s, turn, tile, b)) { gat = ly_bay(s->players, turn, b); break; }
    gk = ly_works_s(s->players, turn);
  }
  if (tile >= 0) {
    int kind = BW_TILE[tile].kind;
    bk_card_set_front(V.ghost_card[kind], tile);
    cw_node3d_set_position(V.ghost[kind], v3(gat.x, gat.y + 0.05f, gat.z));
    cw_node3d_set_scale(V.ghost[kind], v3(gk, gk, gk));
    show(V.ghost[kind], true);
    BV.stats.ghost_shown++;
  }
}

/* cash changes rise from the seat's panel; the last decision becomes the event line */
static void sync_scores(const bw_state *s, float dt) {
  for (int p = 0; p < s->players; p++) {
    if (s->p[p].cash != BV.cash[p].target) {
      int d = s->p[p].cash - BV.cash[p].target;
      bk_counter_set(&BV.cash[p], s->p[p].cash);
      /* One number per seat. A quick second change replaces the first before their labels can overlap. */
      BV.deltas.d[p] = (bk_delta){ .at = bw_hud_panel_point(p), .value = d, .live = true,
                                    .color = cw_hex((BW_SEAT_RGB[p] << 8) | 0xff) };
      if (d > 0) bw_sound_play(BW_SND_COIN, 0.45f, 1);
    }
    bk_counter_update(&BV.cash[p], dt);
  }
  if (s->decisions != BV.last_decisions) {
    BV.last_decisions = s->decisions;
    bw_event_words(s, BV.event, sizeof BV.event);
    BV.event_seat = s->last_seat;
    BV.event_age = 0;
    switch (s->last_kind) {
    case BW_MV_BID:
    case BW_MV_PLEDGE: bw_sound_play(BW_SND_BID, 0.5f, 1); break;
    case BW_MV_PASS: bw_sound_play(BW_SND_PASS, 0.45f, 1); break;
    case BW_MV_RUN: bw_sound_play(BW_SND_WHISTLE, 0.45f, 1); break;
    case BW_MV_TEAR: bw_sound_play(BW_SND_TEAR, 0.5f, 1); break;
    case BW_MV_HIRE:
    case BW_MV_DONE:
    case BW_MV_ENOUGH:
    case BW_MV_PICK: bw_sound_play(BW_SND_CONFIRM, 0.45f, 1); break;
    default: break;
    }
  }
  if (s->price != BV.last_price) {
    if (s->price > BV.last_price) bw_sound_play(BW_SND_POWER, 0.5f, 1);
    BV.last_price = s->price;
  }
  BV.event_age += dt;
}

static void sync_sound(void) {
  bw_game *g = BV.g;
  int turn = bk_match_turn(g->match);
  bool over = bk_match_over(g->match);
  if (over && !V.shown_over) bw_sound_play(BW_SND_END, 0.55f, 1);
  else if (!over && turn >= 0 && turn != V.shown_turn && V.shown_turn != -2) bw_sound_play(BW_SND_TURN, bw_game_is_cpu(g, turn) ? 0.25f : 0.4f, 1);
  int cur = turn >= 0 && !over && !bw_game_is_cpu(g, turn) && !g->help_open ? bk_select_target(g->sel, turn) : -1;
  if (cur >= 0 && V.shown_cursor >= 0 && cur != V.shown_cursor && V.shown_laid == g->targets_for) bw_sound_play(BW_SND_PICK, 0.32f, 1);
  V.shown_turn = turn, V.shown_over = over, V.shown_cursor = cur, V.shown_laid = g->targets_for;
}

void bw_view_update(float dt) {
  if (!BV.g->match) return;
  V.now += dt;
  const bw_state *s = bw_game_state(BV.g);
  if (V.works_for != s->players) build_works(s->players);
  sync_sound();
  sync_tiles(s, dt);
  sync_machines(s, dt);
  sync_crew(s, dt);
  sync_tokens(s, dt);
  sync_targets(s);
  sync_scores(s, dt);
  bk_deltas_update(&BV.deltas, dt);
  bk_select_update(BV.g->sel, dt);
}
