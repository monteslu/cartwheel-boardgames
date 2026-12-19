/* Lantern Harbor: the harbour in 3D and the HUD over it. See view.h. */
#include "boardkit/bk_accent.h"
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_contrast.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "cartwheel/water.h"
#include "cartwheel/waterline.h"
#include "three.h"

#define BOARD_TOP 0.16f
#define CARD_T 0.06f
#define SMALL_W 1.34f
#define GRAND_W 2.84f
#define ROLE_W 2.5f
#define MARKET_W 2.0f   /* market tiles: larger than the town's, the same faces */
#define MARKET_GW 2.9f
#define ROLE_H 1.7f
#define FACE_ROLE 100
#define FACE_PLOT 200
#define FACE_PLOT_BACK BK_FACE_BACK

/* colours of the goods (barrels, HUD) in the rules' order: rice, indigo, glass, tea, spice */
static const uint32_t GOOD_HEX[HB_GOODS] = { 0xe9dfc2ff, 0x4b56c8ff, 0x4fc3b8ff, 0x5d8a3aff, 0xd2632aff };
static const uint32_t GOOD_HOOP[HB_GOODS] = { 0x8a7a55ff, 0x1d1f55ff, 0x237a72ff, 0x34521eff, 0x7a3210ff };

/* ── pieces that move between places ────────────────────────────────── */

enum { K_HIDDEN, K_GOODS, K_HOLD, K_STALL, K_PLOT, K_ROW, K_TOWN, K_FERRY, K_DOCK, K_PLACE_PLOT, K_PLACE_BLD };
static uint32_t key(int kind, int a, int b, int c) { return (uint32_t)kind << 24 | (uint32_t)(a & 0xff) << 16 | (uint32_t)(b & 0xff) << 8 | (uint32_t)(c & 0xff); }
static int key_kind(uint32_t k) { return (int)(k >> 24); }

typedef struct piece {
  cw_node node;
  uint32_t key;
  int boat;              /* the boat (0..2) or the ferry (3) it rides, else -1: the boat's sailing offset moves it */
  t3_vec3 pos, prev, from, to;
  float yaw, prev_yaw;
  int t, dur, delay, settle;
  bool moving, visible, hide_on_arrival;
  float size;            /* its scale: on a grown board, grown with it (eases toward its place's) */
} piece;

typedef struct want { uint32_t key; t3_vec3 p; int boat; } want;

#define MAX_FOLK 80
#define MAX_PLOTS 14
#define MAX_BARRELS 12
#define MAX_TILES 4

typedef struct popup { int seat, kind; char text[24]; int age, life; } popup; /* kind: POP_LANTERNS or POP_COINS */
enum { POP_LANTERNS, POP_COINS };
#define POPUPS 24

static struct {
  cw_tree *tree;
  cw_node world, camera, root, water;
  cw_node lights[4];
  /* materials and shapes */
  t3_material *barrel_mat[HB_GOODS], *ghost_mat, *pawn_mat[4], *coin_mat, *lantern_lit[LY_LANTERNS], *paper_dark;
  t3_geometry *barrel_geo, *pawn_geo, *coin_geo;
  /* pieces */
  piece barrel[HB_GOODS][MAX_BARRELS];
  int nbarrel[HB_GOODS];
  piece plot[HB_PLOT_KINDS][MAX_PLOTS];
  int nplot[HB_PLOT_KINDS];
  piece tile[HB_BUILDINGS][MAX_TILES];
  int ntile[HB_BUILDINGS];
  piece folk[MAX_FOLK];
  int nfolk;
  /* fixed things */
  cw_node role_card[HB_ROLES], role_coins[HB_ROLES][6];
  cw_node market_card[HB_BUILDINGS], market_stack[HB_BUILDINGS];
  cw_node pile_card, stone_card;
  cw_node boards[BK_MAX_SEATS], glow[BK_MAX_SEATS], coins[BK_MAX_SEATS];
  cw_node boat[HB_SHIPS + 1], cargo[HB_SHIPS][7], boat_lamp[HB_SHIPS + 1];
  cw_node lantern[LY_LANTERNS];
  cw_node pass_sign;
  cw_node ghost_card_small, ghost_card_grand, ghost_plot, ghost_pawn, ghost_barrel[7];
  /* state followed */
  int players, nships;
  ly_table lay;
  hb_state seen;
  bool have_seen;
  int ev_seen;
  /* boats sailing: offset along x, the trip's phase */
  float boat_x[HB_SHIPS + 1], boat_prev[HB_SHIPS + 1];
  int boat_t[HB_SHIPS + 1], boat_trip[HB_SHIPS + 1]; /* trip: 0 moored, 1 leaving, 2 arriving */
  int cargo_good[HB_SHIPS], cargo_n[HB_SHIPS];
  float lit[LY_LANTERNS];
  int lit_want;
  float role_lift[HB_ROLES];
  float seat_glow[BK_MAX_SEATS];
  float shown_coins[BK_MAX_SEATS];
  popup pop[POPUPS];
  int ticks;
  cw_sound snd_knock, snd_chime, snd_coin, snd_horn, snd_turn;
  bool attract;
  cw_rect plate[BK_MAX_SEATS], top_line; /* the HUD's plates and top line this frame (tooltip regions) */
  int warm; /* frames left of the warm-up: one of every piece drawn out of sight, so every draw state is surveyed and made */
  bk_marks accents;
} V;

/* debug fields: the share of the screen the seats' boards cover, and each board's scale (tests/seat-shots.mjs) */
static float seat_cover, seat_scale[BK_MAX_SEATS], seat_share[BK_MAX_SEATS]; /* seat_share: each board's share of the screen */

/* ── helpers ────────────────────────────────────────────────────────── */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 at2(ly_point p, float y) { return (t3_vec3){ p.x, y, p.z }; }

/* a picture is colour (sRGB), said before its first load: a PNG would load as data */
static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("lanternharbor: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("lanternharbor: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("lanternharbor: %s is not a texture", path);
  t->anisotropy = 8; /* the table and board lie at a slant: filtered along it, their print stays sharp */
  if (t->color_space != T3_SRGB_COLOR_SPACE) CW_FATAL("lanternharbor: %s did not load as a colour picture", path);
  return t;
}

static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("lanternharbor: could not attach the mesh of %s", name);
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

static t3_material *node_material(cw_node n) {
  t3_object *o = cw_node3d_object(n);
  if (!o || !o->child_count) return NULL;
  t3_mesh *m = (t3_mesh *)o->children[0];
  return m->material_count ? m->materials[0] : NULL;
}

/* a lantern's paper from dark to glowing (k 0..1) */
static void set_glow(cw_node n, float k) {
  t3_material *m = node_material(n);
  if (!m) return;
  t3_color c = { 0.06f + 0.94f * k, 0.03f + 0.52f * k, 0.01f + 0.12f * k }; /* linear: dark glass to a warm amber flame */
  if (fabsf(m->color.r - c.r) > 0.002f) { m->color = c; m->version++; }
}

static void set_emissive(cw_node n, float k) {
  t3_material *m = node_material(n);
  if (m && fabsf(m->emissive_intensity - k) > 0.002f) { m->emissive_intensity = k; m->version++; }
}

static t3_geometry *lathe(const float *xy, int n, int seg) {
  t3_vec2 pts[32];
  for (int i = 0; i < n && i < 32; i++) pts[i] = (t3_vec2){ xy[2 * i], xy[2 * i + 1] };
  return t3_lathe_geometry_new(pts, n, seg, 0, 6.2831853f);
}

/* ── boats: hulls built from lines, as a shipwright would loft them ─────────────────────────────────────────────── */

/* a little mesh builder (positions, normals, uvs, 16-bit indices); the geometry copies the arrays */
typedef struct gbuild { float *p, *n, *uv; uint16_t *ix; int nv, ni, cv, ci; } gbuild;
static void gb_init(gbuild *g, int cv, int ci) {
  g->p = calloc((size_t)cv * 3, sizeof(float)), g->n = calloc((size_t)cv * 3, sizeof(float)), g->uv = calloc((size_t)cv * 2, sizeof(float));
  g->ix = calloc((size_t)ci, sizeof(uint16_t));
  if (!g->p || !g->n || !g->uv || !g->ix) CW_FATAL("lanternharbor: out of memory building a boat");
  g->nv = g->ni = 0, g->cv = cv, g->ci = ci;
}
static int gb_v(gbuild *g, t3_vec3 p, t3_vec3 n, float u, float v) {
  if (g->nv >= g->cv || g->nv >= 65535) CW_FATAL("lanternharbor: a boat mesh outgrew its %d vertices", g->cv);
  float l = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
  if (l < 1e-6f) n = v3(0, 1, 0), l = 1;
  int i = g->nv++;
  g->p[i * 3] = p.x, g->p[i * 3 + 1] = p.y, g->p[i * 3 + 2] = p.z;
  g->n[i * 3] = n.x / l, g->n[i * 3 + 1] = n.y / l, g->n[i * 3 + 2] = n.z / l;
  g->uv[i * 2] = u, g->uv[i * 2 + 1] = v;
  return i;
}
static void gb_tri(gbuild *g, int a, int b, int c) {
  if (g->ni + 3 > g->ci) CW_FATAL("lanternharbor: a boat mesh outgrew its %d indices", g->ci);
  g->ix[g->ni++] = (uint16_t)a, g->ix[g->ni++] = (uint16_t)b, g->ix[g->ni++] = (uint16_t)c;
}
static void gb_quad(gbuild *g, int a, int b, int c, int d) { gb_tri(g, a, b, c), gb_tri(g, a, c, d); }
static t3_geometry *gb_done(gbuild *g) {
  t3_geometry *geo = t3_geometry_new();
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, g->p, g->nv, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, at);
  t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, g->n, g->nv, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, at);
  t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, g->uv, g->nv, 2);
  t3_geometry_set_attribute(geo, T3_ATTR_UV, at);
  t3_release(at);
  at = t3_attribute_new(T3_UINT16, g->ix, g->ni, 1);
  t3_geometry_set_index(geo, at);
  t3_release(at);
  t3_geometry_compute_bounding_box(geo);
  t3_geometry_compute_bounding_sphere(geo);
  free(g->p), free(g->n), free(g->uv), free(g->ix);
  return geo;
}
static t3_vec3 vsub(t3_vec3 a, t3_vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static t3_vec3 vadd(t3_vec3 a, t3_vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static t3_vec3 vscale(t3_vec3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static t3_vec3 vcross(t3_vec3 a, t3_vec3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float vdot(t3_vec3 a, t3_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static t3_vec3 vnorm(t3_vec3 a) { float l = sqrtf(vdot(a, a)); return l > 1e-6f ? vscale(a, 1 / l) : v3(0, 1, 0); }

/* A hull's lines. x along the boat (the bow at +x), y up (the deck at 0), z across. u runs 0 at the stern to 1 at
 * the bow. */
typedef struct hull_desc {
  float len, beam, depth;        /* overall length, beam at the gunwale, keel under the deck amidships */
  float bulwark;                 /* the gunwale's height over the deck amidships */
  float bow_sheer, stern_sheer;  /* how far the sheer line rises at the bow and at the stern */
  float bow_fine;                /* 1 a pointed bow .. 0 a blunt barge bow */
  float transom;                 /* the flat stern's half-width as a share of the half-beam (0 pointed) */
  float fullness;                /* the midship section: 1 a round bilge, under 1 fuller toward a flat bottom */
} hull_desc;

static float hull_half(const hull_desc *h, float u) { /* half-beam at the gunwale */
  float hb = h->beam * 0.5f;
  if (u >= 0.5f) {
    float t = (u - 0.5f) * 2, p = 2.4f + 2.0f * (1 - h->bow_fine), blunt = (1 - h->bow_fine) * 0.6f;
    return hb * (blunt + (1 - blunt) * powf(fmaxf(1 - powf(t, p), 0), 0.85f));
  }
  float t = (0.5f - u) * 2;
  return hb * (h->transom + (1 - h->transom) * sqrtf(fmaxf(1 - powf(t, 4), 0)));
}
static float hull_top(const hull_desc *h, float u) { /* the sheer line */
  float f = u > 0.5f ? (u - 0.5f) * 2 : 0, a = u < 0.5f ? (0.5f - u) * 2 : 0;
  return h->bulwark + h->bow_sheer * f * f + h->stern_sheer * a * a;
}
static float hull_keel(const hull_desc *h, float u) { /* the keel line: the forefoot sweeps up into the stem */
  float f = u > 0.5f ? (u - 0.5f) * 2 : 0, a = u < 0.5f ? (0.5f - u) * 2 : 0;
  return -h->depth * (1 - 0.8f * h->bow_fine * powf(f, 4) - 0.25f * a * a * a);
}
static float hull_exp(const hull_desc *h, float u) { /* the section's shape: full amidships, a V toward a fine bow */
  float f = u > 0.5f ? (u - 0.5f) * 2 : 0;
  return h->fullness + (1.3f - h->fullness) * f * f * h->bow_fine;
}
/* the section at u, angle a in 0..pi: from the +z gunwale down over the keel to the -z one */
static t3_vec3 hull_pt(const hull_desc *h, float u, float a) {
  float half = hull_half(h, u), top = hull_top(h, u), keel = hull_keel(h, u), e = hull_exp(h, u), c = cosf(a), s = fabsf(sinf(a));
  return v3((u - 0.5f) * h->len, top - (top - keel) * powf(s, e), copysignf(powf(fabsf(c), e), c) * half);
}
/* the deck's half-width: where the hull's side crosses y 0 */
static float hull_deck_half(const hull_desc *h, float u) {
  float top = hull_top(h, u), keel = hull_keel(h, u), e = hull_exp(h, u);
  float s = powf(clampf(top / (top - keel), 0, 1), 1 / e), c = sqrtf(fmaxf(1 - s * s, 0));
  return hull_half(h, u) * powf(c, e);
}

enum { HULL_ST = 32, HULL_RIM = 19 };

/* the planking: the outer skin, and a flat transom across the stern when it has one */
static t3_geometry *hull_skin(const hull_desc *h) {
  gbuild g;
  gb_init(&g, (HULL_ST + 1) * HULL_RIM + HULL_RIM + 2, HULL_ST * (HULL_RIM - 1) * 6 + HULL_RIM * 3 + 6);
  for (int i = 0; i <= HULL_ST; i++) {
    float u = (float)i / HULL_ST;
    for (int k = 0; k < HULL_RIM; k++) {
      float a = 3.14159265f * (float)k / (HULL_RIM - 1), du = 0.004f, da = 0.01f;
      t3_vec3 p = hull_pt(h, u, a);
      t3_vec3 pu = vsub(hull_pt(h, fminf(u + du, 1), a), hull_pt(h, fmaxf(u - du, 0), a));
      t3_vec3 pa = vsub(hull_pt(h, u, fminf(a + da, 3.14159265f)), hull_pt(h, u, fmaxf(a - da, 0)));
      t3_vec3 n = vcross(pu, pa);
      if (vdot(n, v3(0, p.y - hull_top(h, u) * 0.5f + h->depth * 0.5f, p.z)) < 0) n = vscale(n, -1); /* outward */
      if (vdot(n, n) < 1e-10f) n = v3(1, 0, 0); /* the stem itself */
      gb_v(&g, p, n, u * h->len * 0.5f, (float)k / (HULL_RIM - 1));
    }
  }
  for (int i = 0; i < HULL_ST; i++)
    for (int k = 0; k < HULL_RIM - 1; k++) {
      int a = i * HULL_RIM + k, b = a + HULL_RIM;
      gb_quad(&g, a, b, b + 1, a + 1);
    }
  if (h->transom > 0) {
    float x0 = -0.5f * h->len;
    int c = gb_v(&g, v3(x0, (hull_top(h, 0) + hull_keel(h, 0)) * 0.5f, 0), v3(-1, 0, 0), 0.5f, 0.5f), first = g.nv;
    for (int k = 0; k < HULL_RIM; k++) {
      t3_vec3 p = hull_pt(h, 0, 3.14159265f * (float)k / (HULL_RIM - 1));
      gb_v(&g, p, v3(-1, 0, 0), 0.5f + p.z, p.y);
    }
    for (int k = 0; k < HULL_RIM - 1; k++) gb_tri(&g, c, first + k + 1, first + k);
    gb_tri(&g, c, first, first + HULL_RIM - 1); /* across the top, gunwale to gunwale */
  }
  return gb_done(&g);
}

/* the deck: planks from the transom to the stem, flat at y 0 */
static t3_geometry *hull_deck(const hull_desc *h) {
  gbuild g;
  gb_init(&g, (HULL_ST + 1) * 2, HULL_ST * 6);
  for (int i = 0; i <= HULL_ST; i++) {
    float u = (float)i / HULL_ST, x = (u - 0.5f) * h->len, d = hull_deck_half(h, u) * 0.98f;
    gb_v(&g, v3(x, 0, d), v3(0, 1, 0), x * 0.35f, 0.5f + d * 0.35f);
    gb_v(&g, v3(x, 0, -d), v3(0, 1, 0), x * 0.35f, 0.5f - d * 0.35f);
  }
  for (int i = 0; i < HULL_ST; i++) gb_quad(&g, i * 2, i * 2 + 1, i * 2 + 3, i * 2 + 2);
  return gb_done(&g);
}

/* a square-section timber along a path (a gunwale rail, the keel and stem): ref is an axis the path never runs along */
static t3_geometry *timber(const t3_vec3 *pts, int n, float hw, float hh, t3_vec3 ref) {
  gbuild g;
  gb_init(&g, n * 4, (n - 1) * 24);
  for (int i = 0; i < n; i++) {
    t3_vec3 t = vnorm(vsub(pts[i < n - 1 ? i + 1 : i], pts[i > 0 ? i - 1 : i]));
    t3_vec3 s = vnorm(vcross(t, ref)), up = vnorm(vcross(s, t));
    for (int c = 0; c < 4; c++) {
      float ss = (c == 0 || c == 3) ? 1.0f : -1.0f, uu = c < 2 ? 1.0f : -1.0f;
      t3_vec3 off = vadd(vscale(s, ss * hw), vscale(up, uu * hh));
      gb_v(&g, vadd(pts[i], off), off, (float)i, (float)c);
    }
  }
  for (int i = 0; i < n - 1; i++)
    for (int c = 0; c < 4; c++) {
      int a = i * 4 + c, b = i * 4 + (c + 1) % 4;
      gb_quad(&g, a, b, b + 4, a + 4);
    }
  return gb_done(&g);
}

/* the gunwale rail: along one side from the bow, across the transom, back along the other */
static t3_geometry *hull_rail(const hull_desc *h, float size) {
  t3_vec3 pts[HULL_ST * 2 + 12];
  int n = 0;
  for (int i = HULL_ST; i >= 0; i--) {
    float u = (float)i / HULL_ST;
    pts[n++] = v3((u - 0.5f) * h->len, hull_top(h, u) + size * 0.5f, hull_half(h, u) - size * 0.3f);
  }
  if (h->transom > 0)
    for (int k = 1; k < 6; k++) {
      float z = hull_half(h, 0) * (1 - 2 * (float)k / 6);
      pts[n++] = v3(-0.5f * h->len, hull_top(h, 0) + size * 0.5f, z - size * 0.3f * (z > 0 ? 1 : -1));
    }
  for (int i = 0; i <= HULL_ST; i++) {
    float u = (float)i / HULL_ST;
    pts[n++] = v3((u - 0.5f) * h->len, hull_top(h, u) + size * 0.5f, -hull_half(h, u) + size * 0.3f);
  }
  return timber(pts, n, size * 0.5f, size * 0.5f, v3(0, 1, 0));
}

/* the keel along the bottom and the stem rising from it at the bow to stand over the gunwale */
static t3_geometry *hull_keel_stem(const hull_desc *h) {
  t3_vec3 pts[HULL_ST + 8];
  int n = 0;
  for (int i = 0; i <= HULL_ST; i++) {
    float u = (float)i / HULL_ST;
    pts[n++] = v3((u - 0.5f) * h->len, hull_keel(h, u) - 0.04f, 0);
  }
  float xb = 0.5f * h->len, kb = hull_keel(h, 1), tb = hull_top(h, 1) + 0.16f;
  for (int k = 1; k <= 5; k++) {
    float t = (float)k / 5;
    pts[n++] = v3(xb + 0.06f + 0.1f * t * t, kb + (tb - kb) * t, 0);
  }
  return timber(pts, n, 0.06f, 0.05f, v3(0, 0, 1));
}

/* the parts of one boat that the frame moves or the waterline shades */
typedef struct boat_parts {
  cw_waterline *wl;
  cw_node hold, hold_floor, hold_bar[4];
  float len;
} boat_parts;
static boat_parts BOATS[HB_SHIPS + 1];

static t3_material *cloth(uint32_t rgb) { t3_material *m = physical(rgb, 0.95f, 0); m->side = T3_DOUBLE_SIDE; return m; }
static t3_material *enamel(uint32_t rgb, float rough) { t3_material *m = physical(rgb, rough, 0); m->side = T3_DOUBLE_SIDE; return m; }

static cw_node part(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, t3_vec3 at, bool cast) {
  cw_node n = mesh_node(parent, name, geo, mat, cast, true);
  cw_node3d_set_position(n, at);
  t3_release(geo);
  t3_release(mat);
  return n;
}
static cw_node box_part(cw_node parent, const char *name, t3_vec3 size, uint32_t rgb, float rough, t3_vec3 at) {
  return part(parent, name, bk_bevel_box(size.x, size.y, size.z), physical(rgb, rough, 0), at, true);
}

/* Three cargo ships (a fine pointed bow, a sheer rising to a high bow and a raised stern, a flat transom, a keel
 * sweeping up into the stem, a cream gunwale rail; an open hold amidships, a foremast with its sail furled on the
 * yard, a deckhouse aft with the stern lamp) and the ferry (a flat-bottomed barge: blunt ends, low sheer, benches
 * open to the sky, a wheelhouse aft). Each rides the swell and carries the engine's waterline shading. */
static void make_boat(int k, bool ferry) {
  static const uint32_t HULL_PAINT[HB_SHIPS] = { 0xa8432eu, 0x2f7a5au, 0xc08a2au };
  static const uint32_t ROOF[HB_SHIPS] = { 0x3c6e8cu, 0x8c3c34u, 0x2f5a7au };
  char name[24];
  snprintf(name, sizeof name, ferry ? "Ferry" : "Boat%d", k);
  int slot = ferry ? HB_SHIPS : k;
  boat_parts *bp = &BOATS[slot];
  cw_node b = cw_node_new("Node3D", name);
  cw_node_add_child(V.root, b);
  hull_desc h = ferry ? (hull_desc){ .len = 6.2f, .beam = 2.1f, .depth = 0.55f, .bulwark = 0.22f, .bow_sheer = 0.16f, .stern_sheer = 0.08f,
                                     .bow_fine = 0.1f, .transom = 0.82f, .fullness = 0.3f }
                      : (hull_desc){ .len = 8.0f, .beam = 2.1f, .depth = 0.95f, .bulwark = 0.2f, .bow_sheer = 0.62f, .stern_sheer = 0.3f,
                                     .bow_fine = 1.0f, .transom = 0.55f, .fullness = 0.62f };
  bp->len = h.len;
  t3_material *skin = enamel(ferry ? 0xe6dcc4u : HULL_PAINT[k], 0.55f);
  t3_material *keel = enamel(0x3a2a1eu, 0.7f);
  cw_node hull = part(b, "Hull", hull_skin(&h), skin, v3(0, 0, 0), true);
  cw_node kn = part(b, "Keel", hull_keel_stem(&h), keel, v3(0, 0, 0), true);
  t3_texture *teak = texture("textures/deck.png"); /* the resource cache's: borrowed, never released here */
  teak->wrap_s = teak->wrap_t = T3_REPEAT;
  t3_material *deck = enamel(0xffffff, 0.7f);
  t3_material_set_map(deck, teak);
  part(b, "Deck", hull_deck(&h), deck, v3(0, 0, 0), false);
  part(b, "Rail", hull_rail(&h, 0.1f), enamel(ferry ? 0x2f5f8au : 0xf2e8d0u, 0.6f), v3(0, 0, 0), true);
  /* the waterline: the hull and keel darken and gloss where the water reaches, a bright line where it meets them */
  bp->wl = cw_waterline_new(NULL);
  if (!cw_waterline_apply_tree(bp->wl, cw_node3d_object(hull), &(cw_waterline_look){ .porosity = 0.15f, .shine = 0.7f }) ||
      !cw_waterline_apply_tree(bp->wl, cw_node3d_object(kn), &(cw_waterline_look){ .porosity = 0.4f, .shine = 0.3f }))
    CW_FATAL("lanternharbor: the waterline did not take on %s's hull", name);
  float lamp_x, lamp_y;
  if (!ferry) {
    /* the hold: a dark floor sunk a little under the deck inside a raised coaming (sized to the ship's hold in
     * place_fixed), the barrels standing on it */
    bp->hold = cw_node_new("Node3D", "Hold");
    cw_node_add_child(b, bp->hold);
    bp->hold_floor = box_part(bp->hold, "HoldFloor", v3(1, 1, 1), 0x2e2116u, 0.9f, v3(0, 0, 0));
    for (int i = 0; i < 4; i++) bp->hold_bar[i] = box_part(bp->hold, "Coaming", v3(1, 1, 1), 0x6e4a2cu, 0.7f, v3(0, 0, 0));
    /* the foremast, the yard across it with the sail furled along it, a pennant at the head */
    float mx = 3.25f;
    part(b, "Mast", t3_cylinder_geometry_new(0.055f, 0.075f, 3.4f, 10, 1, false), physical(0x5a3a22, 0.6f, 0), v3(mx, 1.7f, 0), true);
    cw_node yard = part(b, "Yard", t3_cylinder_geometry_new(0.04f, 0.04f, 1.9f, 8, 1, false), physical(0x5a3a22, 0.6f, 0), v3(mx, 2.75f, 0), true);
    cw_node3d_set_rotation(yard, v3(1.5708f, 0, 0));
    cw_node furl = part(b, "Furled", t3_cylinder_geometry_new(0.11f, 0.08f, 1.7f, 10, 1, false), cloth(0xefe4c8), v3(mx + 0.02f, 2.64f, 0), true);
    cw_node3d_set_rotation(furl, v3(1.5708f, 0, 0));
    t3_geometry *pg = t3_cone_geometry_new(0.12f, 0.6f, 3, 1, false);
    cw_node pen = part(b, "Pennant", pg, cloth(ROOF[k]), v3(mx - 0.32f, 3.3f, 0), false);
    cw_node3d_set_rotation(pen, v3(0, 0, 1.5708f));
    /* the deckhouse aft and its roof */
    box_part(b, "House", v3(0.62f, 0.44f, 0.86f), 0xe8dcc0u, 0.8f, v3(-3.48f, 0.22f, 0));
    box_part(b, "Roof", v3(0.74f, 0.07f, 0.98f), ROOF[k], 0.75f, v3(-3.48f, 0.47f, 0));
    lamp_x = -3.75f, lamp_y = 0.68f;
  } else {
    /* benches across the open deck, the wheelhouse aft, a lamp post at the bow */
    for (int i = 0; i < 7; i++) box_part(b, "Bench", v3(0.12f, 0.12f, 1.4f), 0x7a5232u, 0.8f, v3(-2.25f + (float)i * 0.62f + 0.35f, 0.06f, 0));
    box_part(b, "Wheelhouse", v3(0.7f, 0.62f, 1.1f), 0x2f5f8au, 0.7f, v3(-2.62f, 0.31f, 0));
    box_part(b, "WheelRoof", v3(0.84f, 0.07f, 1.24f), 0xe6dcc4u, 0.75f, v3(-2.62f, 0.66f, 0));
    part(b, "Post", t3_cylinder_geometry_new(0.04f, 0.05f, 1.0f, 8, 1, false), physical(0x3a2a1e, 0.6f, 0), v3(2.75f, 0.55f, 0), true);
    lamp_x = 2.75f, lamp_y = 1.12f;
  }
  /* the boat's lamp: a small glass box that glows, under an iron cap, as the quay's lanterns */
  t3_geometry *lg = bk_bevel_box(0.15f, 0.2f, 0.15f);
  part(b, "LampCap", t3_cone_geometry_new(0.15f, 0.1f, 4, 1, false), physical(0x1c1a18, 0.45f, 0.6f), v3(lamp_x, lamp_y + 0.15f, 0), true);
  t3_material *lm = physical(0xffd9a0, 0.6f, 0);
  lm->emissive = (t3_color){ 1.0f, 0.62f, 0.25f };
  lm->emissive_intensity = 2.2f;
  V.boat_lamp[slot] = part(b, "Lamp", lg, lm, v3(lamp_x, lamp_y, 0), false);
  V.boat[slot] = b;
  if (!ferry)
    for (int i = 0; i < 7; i++) {
      V.cargo[k][i] = mesh_node(b, "Cargo", V.barrel_geo, V.barrel_mat[0], true, false);
      set_visible(V.cargo[k][i], false);
    }
}

/* the hold sized to a ship's capacity: room for its barrels in a row, a coaming round them */
static void size_hold(int k, int cap) {
  boat_parts *bp = &BOATS[k];
  float hx = ((float)(cap - 1) * 0.5f) * 0.92f + 0.3f, hz = 0.33f, zc = 0.05f, t = 0.07f;
  cw_node3d_set_position(bp->hold_floor, v3(0, 0.006f, zc)); /* just over the deck planks, under the barrels */
  cw_node3d_set_scale(bp->hold_floor, v3(hx * 2, 0.012f, hz * 2));
  const t3_vec3 at[4] = { v3(0, 0.02f, zc - hz - t * 0.5f), v3(0, 0.02f, zc + hz + t * 0.5f), v3(-hx - t * 0.5f, 0.02f, zc), v3(hx + t * 0.5f, 0.02f, zc) };
  const t3_vec3 sz[4] = { v3(hx * 2 + t * 2, 0.12f, t), v3(hx * 2 + t * 2, 0.12f, t), v3(t, 0.12f, hz * 2), v3(t, 0.12f, hz * 2) };
  for (int i = 0; i < 4; i++) cw_node3d_set_position(bp->hold_bar[i], at[i]), cw_node3d_set_scale(bp->hold_bar[i], sz[i]);
}

/* a boat on the water: heave, pitch and roll from the waves under its bow, stern and sides */
typedef struct boat_pose { float y, pitch, roll; } boat_pose;
static boat_pose BPOSE[HB_SHIPS + 1];
static void boat_ride(int k, float x, float z) {
  boat_pose *p = &BPOSE[k];
  float half = BOATS[k].len * 0.4f;
  if (!cw_node_valid(V.water)) { *p = (boat_pose){ 0.05f, 0, 0 }; return; }
  double t = cw_water_time(V.water);
  float hb = cw_water_height_at(V.water, x + half, z, t), hs = cw_water_height_at(V.water, x - half, z, t);
  float hp = cw_water_height_at(V.water, x, z + 0.9f, t), hn = cw_water_height_at(V.water, x, z - 0.9f, t);
  p->y = (hb + hs + hp + hn) * 0.25f + 0.33f; /* the deck stands a third of a metre over the water */
  p->pitch = atan2f(hb - hs, half * 2);
  p->roll = -atan2f(hp - hn, 1.8f);
}

/* ── sounds (synthesised) ───────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 1 ? 12 : kind == 3 ? 14 : 4) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 2246822519u + (uint32_t)kind * 7919u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v = 0;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case 0: /* knock: a piece set down on wood */
      v = sinf(6.2832f * (210 - 80 * t) * t) * expf(-t * 30) * 0.7f + noise * expf(-t * 120) * 0.3f;
      break;
    case 1: /* chime: a soft bell as a lantern lights */
      v = (sinf(6.2832f * 784 * t) * 0.5f + sinf(6.2832f * 1176 * t) * 0.25f + sinf(6.2832f * 1568 * t) * 0.12f) * expf(-t * 3.2f) * fminf(1, t * 150);
      break;
    case 2: /* coin: two bright clinks */
      v = (sinf(6.2832f * 3300 * t) * 0.5f + sinf(6.2832f * 4650 * t) * 0.3f) * expf(-t * 40) +
          (t > 0.07f ? (sinf(6.2832f * 3900 * t) * 0.4f) * expf(-(t - 0.07f) * 45) : 0);
      break;
    case 3: /* horn: a low boat horn, swelling and fading */
      v = (sinf(6.2832f * 110 * t) * 0.5f + sinf(6.2832f * 165 * t) * 0.3f + sinf(6.2832f * 220 * t) * 0.15f) * sinf(3.14159f * clampf(t / 1.3f, 0, 1)) * 0.6f;
      break;
    default: /* turn: a low wooden tock */
      v = sinf(6.2832f * 400 * t) * expf(-t * 40) * 0.6f + sinf(6.2832f * 600 * t) * expf(-t * 60) * 0.3f;
    }
    pcm[i] = v * 0.55f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

static void play(cw_sound s, float vol, float pitch) { cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch }); }

/* ── card faces (drawn once each into a texture) ────────────────────── */

static void face_text(const char *s, float x, float y, float size, cw_color c, float wrap, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true, .wrap_width = wrap, .align = al, .line_spacing = 0.95f };
  if (wrap <= 0 && al != CW_ALIGN_LEFT) {
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), s, &st);
    x -= al == CW_ALIGN_CENTER ? m.width * 0.5f : m.width;
    st.align = CW_ALIGN_LEFT;
  }
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}

/* a small lantern glyph (value marks) */
static void glyph_lantern(float x, float y, float r, cw_color c) {
  cw_color iron = cw_hex(0x3a2a1aff);
  cw_r2d_circle_lines(cw_v2(x, y - r * 1.28f), r * 0.22f, r * 0.09f, 16, iron);               /* the ring it hangs by */
  cw_r2d_round_rect(cw_rect_make(x - r * 0.62f, y - r * 1.1f, r * 1.24f, r * 0.3f), r * 0.1f, 4, iron); /* the cap */
  cw_r2d_round_rect(cw_rect_make(x - r * 0.8f, y - r * 0.88f, r * 1.6f, r * 1.76f), r * 0.5f, 8, c); /* the glowing body, taller than wide */
  cw_r2d_round_rect(cw_rect_make(x - r * 0.62f, y + r * 0.82f, r * 1.24f, r * 0.3f), r * 0.1f, 4, iron); /* the base */
}

static void glyph_coin(float x, float y, float r) {
  cw_r2d_circle(cw_v2(x, y), r, 28, cw_hex(0xc9952fff));
  cw_r2d_circle(cw_v2(x, y), r * 0.78f, 28, cw_hex(0xf0c660ff));
}

static void glyph_house(float cx, float cy, float s, cw_color wall, cw_color roof) {
  cw_r2d_rect(cw_rect_make(cx - s * 0.5f, cy - s * 0.1f, s, s * 0.6f), wall);
  cw_vec2 tri[3] = { { cx - s * 0.62f, cy - s * 0.08f }, { cx, cy - s * 0.6f }, { cx + s * 0.62f, cy - s * 0.08f } };
  cw_r2d_polygon(tri, 3, roof);
  cw_r2d_rect(cw_rect_make(cx - s * 0.1f, cy + s * 0.18f, s * 0.2f, s * 0.32f), cw_hex(0x2a1c12ff));
}

/* ── big pictograms (every tile reads by its picture from across the room; words live in the focus panel) ── */

static cw_color hexc(uint32_t h) { return cw_hex(h); }

/* a barrel of a good, standing: s its height */
static void glyph_barrel(float cx, float cy, float s, int g) {
  float w = s * 0.62f;
  cw_r2d_round_rect(cw_rect_make(cx - w * 0.5f, cy - s * 0.5f, w, s), w * 0.3f, 8, hexc(GOOD_HEX[g]));
  cw_r2d_round_rect_lines(cw_rect_make(cx - w * 0.5f, cy - s * 0.5f, w, s), w * 0.3f, s * 0.05f, 8, hexc(0x1a120cff));
  for (int k = -1; k <= 1; k += 2) cw_r2d_line(cw_v2(cx - w * 0.5f, cy + k * s * 0.22f), cw_v2(cx + w * 0.5f, cy + k * s * 0.22f), s * 0.07f, hexc(GOOD_HOOP[g]));
}

static void glyph_pawn(float cx, float cy, float s, cw_color c) {
  cw_r2d_circle(cw_v2(cx, cy - s * 0.3f), s * 0.18f, 18, c);
  cw_vec2 body[4] = { { cx - s * 0.28f, cy + s * 0.42f }, { cx - s * 0.1f, cy - s * 0.12f }, { cx + s * 0.1f, cy - s * 0.12f }, { cx + s * 0.28f, cy + s * 0.42f } };
  cw_r2d_polygon(body, 4, c);
}

static void glyph_crate(float cx, float cy, float s) {
  cw_r2d_rect(cw_rect_make(cx - s * 0.5f, cy - s * 0.5f, s, s), hexc(0xb88a50ff));
  cw_r2d_rect_lines(cw_rect_make(cx - s * 0.5f, cy - s * 0.5f, s, s), s * 0.08f, hexc(0x5a3a1aff));
  cw_r2d_line(cw_v2(cx - s * 0.45f, cy - s * 0.45f), cw_v2(cx + s * 0.45f, cy + s * 0.45f), s * 0.08f, hexc(0x5a3a1aff));
}

static void glyph_boat(float cx, float cy, float s) {
  cw_vec2 hull[4] = { { cx - s * 0.6f, cy }, { cx + s * 0.6f, cy }, { cx + s * 0.4f, cy + s * 0.25f }, { cx - s * 0.4f, cy + s * 0.25f } };
  cw_r2d_polygon(hull, 4, hexc(0x8a5a32ff));
  cw_r2d_line(cw_v2(cx, cy), cw_v2(cx, cy - s * 0.7f), s * 0.05f, hexc(0x3a2a1aff));
  cw_vec2 sail[3] = { { cx + s * 0.04f, cy - s * 0.66f }, { cx + s * 0.45f, cy - s * 0.08f }, { cx + s * 0.04f, cy - s * 0.08f } };
  cw_r2d_polygon(sail, 3, hexc(0xf2e6c8ff));
}

static void glyph_bell(float cx, float cy, float s) {
  cw_vec2 bell[5] = { { cx - s * 0.12f, cy - s * 0.4f }, { cx + s * 0.12f, cy - s * 0.4f }, { cx + s * 0.32f, cy + s * 0.25f }, { cx - s * 0.32f, cy + s * 0.25f }, { cx - s * 0.12f, cy - s * 0.4f } };
  cw_r2d_polygon(bell, 4, hexc(0xe6b84aff));
  cw_r2d_circle(cw_v2(cx, cy + s * 0.34f), s * 0.09f, 14, hexc(0xe6b84aff));
}

static void glyph_sprout(float cx, float cy, float s) {
  cw_r2d_line(cw_v2(cx, cy + s * 0.45f), cw_v2(cx, cy - s * 0.1f), s * 0.08f, hexc(0x4f9a3aff));
  cw_r2d_circle(cw_v2(cx - s * 0.18f, cy - s * 0.15f), s * 0.17f, 16, hexc(0x6fc04aff));
  cw_r2d_circle(cw_v2(cx + s * 0.18f, cy - s * 0.25f), s * 0.17f, 16, hexc(0x6fc04aff));
}

static void big_number(const char *n, float cx, float cy, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .fixed_size = true, .own_backdrop = true, .outline_width = size * 0.1f, .outline_color = hexc(0x140c06ff) };
  cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), n, &st);
  cw_r2d_text(cw_ui_font_sans(), n, cw_v2(cx - m.width * 0.5f, cy - size * 0.6f), &st);
}

/* a building's pictogram, centred, s about its size */
static void glyph_building(int b, float cx, float cy, float s) {
  cw_color ink = hexc(0xfff3d6ff);
  int g = hb_bld[b].good;
  if (g >= 0) { /* a workshop: its good; one barrel small, three large (two for the spice mill) */
    int n = hb_bld[b].slots;
    for (int k = 0; k < n; k++) glyph_barrel(cx + ((float)k - (float)(n - 1) * 0.5f) * s * 0.42f, cy, s * (n == 1 ? 0.85f : 0.6f), g);
    return;
  }
  switch (b) {
  case B_STALL: glyph_coin(cx, cy, s * 0.36f); big_number("+1", cx, cy + s * 0.04f, s * 0.36f, ink); break;
  case B_NIGHT_MARKET: glyph_coin(cx - s * 0.16f, cy, s * 0.3f); glyph_coin(cx + s * 0.16f, cy, s * 0.3f); big_number("+2", cx, cy + s * 0.04f, s * 0.36f, ink); break;
  case B_SEED_SHED: glyph_sprout(cx, cy, s * 0.9f); break;
  case B_STONEYARD:
    for (int k = 0; k < 3; k++) cw_r2d_circle(cw_v2(cx + (k - 1) * s * 0.26f, cy + (k == 1 ? -s * 0.18f : s * 0.08f)), s * 0.2f, 16, hexc(k == 1 ? 0xb5afa4ff : 0x8f897fff));
    break;
  case B_STOREHOUSE: glyph_crate(cx, cy, s * 0.6f); break;
  case B_WAREHOUSE: glyph_crate(cx - s * 0.22f, cy + s * 0.08f, s * 0.46f); glyph_crate(cx + s * 0.22f, cy - s * 0.08f, s * 0.46f); break;
  case B_HOSTEL:
    cw_r2d_rect(cw_rect_make(cx - s * 0.42f, cy + s * 0.12f, s * 0.84f, s * 0.26f), hexc(0x5f9a45ff));
    glyph_pawn(cx, cy - s * 0.08f, s * 0.6f, ink);
    break;
  case B_COUNTING_HOUSE: glyph_barrel(cx - s * 0.2f, cy, s * 0.6f, G_TEA); glyph_barrel(cx + s * 0.2f, cy, s * 0.6f, G_TEA); break;
  case B_COOPERATIVE: for (int k = 0; k < 5; k++) cw_r2d_circle(cw_v2(cx + (k - 2) * s * 0.2f, cy), s * 0.11f, 14, hexc(GOOD_HEX[k])); break;
  case B_ACADEMY:
    glyph_house(cx, cy + s * 0.12f, s * 0.7f, hexc(0x8fb8b0ff), hexc(0x6a2f22ff));
    glyph_pawn(cx, cy - s * 0.12f, s * 0.42f, ink);
    break;
  case B_BEACON: glyph_lantern(cx - s * 0.1f, cy, s * 0.26f, hexc(0xffb050ff)); big_number("+1", cx + s * 0.28f, cy, s * 0.32f, ink); break;
  case B_JETTY: glyph_boat(cx, cy + s * 0.1f, s * 0.8f); break;
  case B_GUILDHALL: for (int k = 0; k < 3; k++) glyph_barrel(cx + (k - 1) * s * 0.34f, cy, s * 0.55f, k + 1); break;
  case B_GARDENS:
    for (int k = 0; k < 6; k++) cw_r2d_rect(cw_rect_make(cx - s * 0.48f + (k % 3) * s * 0.33f, cy - s * 0.3f + (k / 3) * s * 0.33f, s * 0.29f, s * 0.29f), hexc(0x5f9a45ff));
    break;
  case B_BELL_TOWER: glyph_bell(cx, cy, s * 0.9f); break;
  case B_HARBOUR_OFFICE: glyph_lantern(cx - s * 0.2f, cy, s * 0.24f, hexc(0xffb050ff)); glyph_lantern(cx + s * 0.2f, cy, s * 0.24f, hexc(0xffb050ff)); break;
  case B_ASSEMBLY:
    cw_r2d_rect(cw_rect_make(cx - s * 0.45f, cy + s * 0.3f, s * 0.9f, s * 0.08f), ink);
    for (int k = 0; k < 4; k++) cw_r2d_rect(cw_rect_make(cx - s * 0.38f + k * s * 0.24f, cy - s * 0.18f, s * 0.08f, s * 0.48f), ink);
    { cw_vec2 tri[3] = { { cx - s * 0.5f, cy - s * 0.2f }, { cx, cy - s * 0.48f }, { cx + s * 0.5f, cy - s * 0.2f } }; cw_r2d_polygon(tri, 3, ink); }
    break;
  default: break;
  }
}

static float rnd(uint32_t *r) { *r = *r * 1664525u + 1013904223u; return (float)(*r >> 8) / 16777216.0f; }

static void paint_plot(int k, float w, float h) {
  static const uint32_t BASE[HB_PLOT_KINDS] = { 0x4a6e2eff, 0x2f4a28ff, 0x7a5a2aff, 0x2a4e22ff, 0x2c3a1eff, 0x575249ff } /* deep field colours: a plot stands out from the pale hillside */;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(BASE[k]));
  uint32_t r = 1234u + (uint32_t)k * 977u;
  switch (k) {
  case G_RICE:
    for (int i = 0; i < 6; i++) cw_r2d_rect(cw_rect_make(0, h * (0.08f + i * 0.16f), w, h * 0.07f), cw_hex(0x3c6874ff)); /* flooded paddies: deep water between the rows */
    break;
  case G_INDIGO:
    for (int i = 0; i < 60; i++) { float x = rnd(&r) * w, y = rnd(&r) * h; cw_r2d_circle(cw_v2(x, y), w * 0.02f, 8, cw_hex(i % 3 ? 0x5a56c9ff : 0x8b86e8ff)); }
    break;
  case G_GLASS:
    for (int i = 0; i < 7; i++) {
      float y = h * (0.1f + i * 0.13f);
      for (int k2 = 0; k2 < 12; k2++) cw_r2d_line(cw_v2(w * k2 / 12.0f, y + sinf(k2 * 0.9f + i) * h * 0.02f), cw_v2(w * (k2 + 1) / 12.0f, y + sinf((k2 + 1) * 0.9f + i) * h * 0.02f), w * 0.012f, cw_hex(0xb89b62ff));
    }
    break;
  case G_TEA:
    for (int i = 0; i < 5; i++)
      for (int k2 = 0; k2 < 9; k2++) cw_r2d_circle(cw_v2(w * (0.06f + k2 * 0.11f), h * (0.12f + i * 0.19f)), w * 0.05f, 12, cw_hex(0x6fa64aff));
    break;
  case G_SPICE:
    for (int i = 0; i < 14; i++) { float x = rnd(&r) * w; float y = rnd(&r) * h; cw_r2d_circle(cw_v2(x, y), w * 0.07f, 14, cw_hex(0x2f4a24ff)); cw_r2d_circle(cw_v2(x, y), w * 0.025f, 8, cw_hex(0xe0683aff)); }
    break;
  default:
    for (int i = 0; i < 22; i++) { float x = rnd(&r) * w, y = rnd(&r) * h, rr = rnd(&r); cw_r2d_circle(cw_v2(x, y), w * (0.04f + rr * 0.05f), 10, cw_hex(i % 2 ? 0xa39e94ff : 0x8c877dff)); }
  }
  /* the big mark: the good it grows (a barrel), or a heap of stone */
  cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.34f, 32, cw_rgba(0.08f, 0.06f, 0.04f, 0.55f));
  if (k == HB_STONE)
    for (int i = 0; i < 3; i++) cw_r2d_circle(cw_v2(w * (0.36f + i * 0.14f), h * (i == 1 ? 0.44f : 0.56f)), w * 0.12f, 16, cw_hex(i == 1 ? 0xd8d2c6ff : 0xaaa498ff));
  else glyph_barrel(w * 0.5f, h * 0.5f, h * 0.5f, k);
  cw_r2d_rect_lines(cw_rect_make(w * 0.03f, h * 0.03f, w * 0.94f, h * 0.94f), w * 0.05f, cw_rgba(0.1f, 0.07f, 0.04f, 0.9f));
}

/* the jobs' pictograms */
static void glyph_role(int r, float cx, float cy, float s) {
  cw_color ink = hexc(0xfff3d6ff);
  switch (r) {
  case R_SURVEYOR:
    cw_r2d_rect(cw_rect_make(cx - s * 0.45f, cy - s * 0.1f, s * 0.9f, s * 0.5f), hexc(0x5f9a45ff));
    cw_r2d_line(cw_v2(cx, cy + s * 0.1f), cw_v2(cx, cy - s * 0.5f), s * 0.06f, ink);
    { cw_vec2 fl[3] = { { cx, cy - s * 0.5f }, { cx + s * 0.32f, cy - s * 0.38f }, { cx, cy - s * 0.26f } }; cw_r2d_polygon(fl, 3, hexc(0xe0583aff)); }
    break;
  case R_FERRYMASTER: glyph_boat(cx - s * 0.1f, cy + s * 0.05f, s * 0.8f); glyph_pawn(cx - s * 0.25f, cy - s * 0.08f, s * 0.36f, ink); break;
  case R_MASON: glyph_house(cx - s * 0.1f, cy + s * 0.1f, s * 0.8f, hexc(0xc79a6aff), hexc(0x6a2f22ff)); big_number("+", cx + s * 0.42f, cy - s * 0.2f, s * 0.6f, ink); break;
  case R_ARTISAN: for (int k = 0; k < 3; k++) glyph_barrel(cx + (k - 1) * s * 0.34f, cy, s * 0.6f, k + 1); break;
  case R_MERCHANT: glyph_barrel(cx - s * 0.28f, cy, s * 0.6f, G_SPICE); glyph_coin(cx + s * 0.25f, cy, s * 0.26f); break;
  case R_SKIPPER: glyph_boat(cx, cy + s * 0.1f, s * 0.9f); glyph_lantern(cx + s * 0.4f, cy - s * 0.25f, s * 0.14f, hexc(0xffb050ff)); break;
  default: cw_r2d_circle(cw_v2(cx, cy + s * 0.05f), s * 0.34f, 28, hexc(0x2f6a78ff)); cw_r2d_circle(cw_v2(cx, cy + s * 0.05f), s * 0.16f, 20, hexc(0xf4f0e8ff)); break;
  }
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  float w = px.x, h = px.y;
  if (face == FACE_PLOT_BACK) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x4a3220ff));
    cw_r2d_rect_lines(cw_rect_make(w * 0.08f, h * 0.08f, w * 0.84f, h * 0.84f), w * 0.03f, cw_hex(0xc99a4aff));
    glyph_lantern(w * 0.5f, h * 0.52f, w * 0.2f, cw_hex(0xe8a845ff));
    return;
  }
  if (face >= FACE_PLOT) { paint_plot(face - FACE_PLOT, w, h); return; }
  cw_color cream = cw_hex(0xfff3d6ff);
  if (face >= FACE_ROLE) { /* a job: its name big across the top, its picture below */
    int r = face - FACE_ROLE;
    static const uint32_t ROLE_BG[HB_ROLES] = { 0x2f4a2cff, 0x22405cff, 0x5a3a26ff, 0x6a4a1aff, 0x5a2232ff, 0x1c3650ff, 0x22505aff };
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(ROLE_BG[r]));
    cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.4f), cw_rgba(0, 0, 0, 0.3f));
    cw_r2d_rect_lines(cw_rect_make(w * 0.025f, h * 0.035f, w * 0.95f, h * 0.93f), h * 0.03f, cw_hex(0xd8b46aff));
    cw_text_style st = { .size = h * 0.34f, .color = cream, .fixed_size = true, .own_backdrop = true };
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), hb_role_name[r], &st);
    if (m.width > w * 0.92f) { st.size *= w * 0.92f / m.width; m = cw_font_measure(cw_ui_font_sans(), hb_role_name[r], &st); }
    cw_r2d_text(cw_ui_font_sans(), hb_role_name[r], cw_v2((w - m.width) * 0.5f, h * 0.02f), &st);
    glyph_role(r, w * 0.5f, h * 0.7f, h * 0.5f);
    return;
  }
  /* a building: its picture big, its cost (a coin) and lanterns big in the top corners */
  int b = face;
  bool grand = hb_bld[b].lots == 2;
  int g = hb_bld[b].good;
  cw_color bg = g >= 0 ? cw_hex(0x7a4a2aff) : grand ? cw_hex(0x55304aff) : cw_hex(0x24555aff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), bg);
  cw_r2d_rect_lines(cw_rect_make(h * 0.03f, h * 0.03f, w - h * 0.06f, h * 0.94f), h * 0.03f, cw_hex(0xd8b46aff));
  /* the picture large on the left, the lanterns it is worth as a big number on the right (its cost is the coin
   * badge beside it in the market) */
  char num[8];
  glyph_building(b, grand ? w * 0.34f : w * 0.3f, h * 0.42f, h * 0.56f);
  /* the lanterns it is worth: the number in dark ink on a big lit lantern, read as "lanterns" the way the market's
   * gold coin badge reads as the cost */
  float lx = w - h * 0.22f, ly = h * 0.46f, lr = h * 0.2f;
  glyph_lantern(lx, ly, lr, cw_hex(0xffbc4cff));
  snprintf(num, sizeof num, "%d", hb_bld[b].value);
  cw_text_style vs = { .size = h * 0.32f, .color = cw_hex(0x2a1608ff), .fixed_size = true, .own_backdrop = true };
  cw_text_metrics vm = cw_font_measure(cw_ui_font_sans(), num, &vs);
  cw_r2d_text(cw_ui_font_sans(), num, cw_v2(lx - vm.width * 0.5f, ly - h * 0.32f * 0.6f), &vs);
  (void)cream;
  float unit = w / (grand ? GRAND_W : SMALL_W);
  for (int k = 0; k < hb_bld[b].slots; k++) {
    float cx = w * 0.5f + ((float)k - (float)(hb_bld[b].slots - 1) * 0.5f) * 0.42f * unit, cy = h * 0.5f + 0.36f * unit;
    cw_r2d_circle(cw_v2(cx, cy), 0.15f * unit, 24, cw_rgba(0, 0, 0, 0.4f));
    cw_r2d_circle_lines(cw_v2(cx, cy), 0.15f * unit, 0.03f * unit, 24, cw_hex(0xf2dca8ff));
  }
}

/* ── the scene ──────────────────────────────────────────────────────── */

static cw_node card(const char *name, float w, float h, int front, int back) {
  return bk_card_new(V.root, name, &(bk_card_desc){ .width = w, .height = h, .thickness = CARD_T, .corner = 0.08f, .front = front, .back = back,
                                                    .edge = cw_hex(0x2a1d12ff), .face_px = 256 });
}

void view_init(cw_tree *t) {
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_f32_array("bk.seat_scale", seat_scale, BK_MAX_SEATS);
  cw_debug_f32_array("bk.seat_share", seat_share, BK_MAX_SEATS);
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) CW_FATAL("lanternharbor: main.cwscene has no World");
  V.camera = cw_node_get(V.world, "Camera");
  V.water = cw_node_get(V.world, "Water");
  if (!cw_node_valid(V.camera) || !cw_node_valid(V.water)) CW_FATAL("lanternharbor: main.cwscene needs a Camera and a Water");
  for (int i = 0; i < 4; i++) {
    char n[16];
    snprintf(n, sizeof n, "Lamp%d", i);
    V.lights[i] = cw_node_get(V.world, n);
    if (!cw_node_valid(V.lights[i])) CW_FATAL("lanternharbor: main.cwscene has no %s", n);
  }
  V.root = cw_node_new("Node3D", "Harbour");
  cw_node_add_child(V.world, V.root);
  bk_cards_init(t, paint, NULL);

  /* the quay: a long teak deck over the water's edge, its stone face toward the water */
  t3_texture *wood_tex = texture("textures/teak.png");
  wood_tex->wrap_s = wood_tex->wrap_t = T3_REPEAT;
  t3_material *wood = physical(0xffffff, 0.6f, 0);
  t3_material_set_map(wood, wood_tex);
  t3_geometry *tg = t3_box_geometry_new(130, 0.6f, 30, 1, 1, 1);
  {
    t3_attribute *uv = tg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 10, f[i + 1] *= 3;
  }
  cw_node table = mesh_node(V.root, "Deck", tg, wood, false, true);
  cw_node3d_set_position(table, v3(0, -0.3f, 7.4f));
  t3_release(tg);
  t3_release(wood);
  t3_texture *stone_tex = texture("textures/quay.png");
  stone_tex->wrap_s = T3_REPEAT;
  t3_material *stone = physical(0xffffff, 0.85f, 0);
  t3_material_set_map(stone, stone_tex);
  t3_geometry *qg = bk_bevel_box(130, 1.6f, 1.1f);
  {
    t3_attribute *uv = qg->attributes[T3_ATTR_UV];
    float *f = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) f[i] *= 40;
  }
  cw_node quay = mesh_node(V.root, "QuayWall", qg, stone, true, true);
  cw_node3d_set_position(quay, v3(0, -0.72f, -7.95f));
  t3_release(qg);
  t3_release(stone);

  /* the market wharf: a low plank deck on piles along the quay face, where the stall's goods stand */
  {
    float x0 = ly_stall(0).x - 0.7f, x1 = ly_stall(HB_MARKET - 1).x + 0.7f, z0 = ly_stall(0).z - 0.32f, z1 = -7.9f; /* under the quay's edge */
    t3_texture *pt = texture("textures/teak.png");
    pt->wrap_s = pt->wrap_t = T3_REPEAT;
    t3_material *pm = physical(0xffffff, 0.7f, 0);
    t3_material_set_map(pm, pt);
    t3_geometry *pd = t3_box_geometry_new(x1 - x0, 0.2f, z1 - z0, 1, 1, 1);
    cw_node pier = mesh_node(V.root, "Wharf", pd, pm, true, true);
    cw_node3d_set_position(pier, v3((x0 + x1) * 0.5f, -0.0f, (z0 + z1) * 0.5f)); /* its top at 0.1, where the goods stand */
    t3_release(pd);
    t3_release(pm);
    t3_geometry *pg = t3_cylinder_geometry_new(0.13f, 0.15f, 1.6f, 10, 1, false);
    t3_material *pp = physical(0x5a3e26, 0.8f, 0);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 2; j++) {
        cw_node pile = mesh_node(V.root, "Pile", pg, pp, true, false);
        cw_node3d_set_position(pile, v3(x0 + 0.25f + (x1 - x0 - 0.5f) * (float)i / 2, -0.75f, z0 + 0.25f + (z1 - z0 - 0.7f) * (float)j));
      }
    t3_release(pg);
    t3_release(pp);
  }

  /* the far shore: the old town's houses across the water, their windows lit for the evening */
  {
    t3_geometry *box = bk_bevel_box(1, 1, 1);
    t3_geometry *roof = t3_cone_geometry_new(0.75f, 1.0f, 4, 1, false);
    t3_geometry *win = t3_box_geometry_new(0.3f, 0.36f, 0.04f, 1, 1, 1);
    t3_material *wall = physical(0xcdb898, 0.9f, 0), *tile = physical(0xa4503a, 0.85f, 0), *lamp = physical(0x40261a, 0.9f, 0);
    lamp->emissive = (t3_color){ 1.0f, 0.36f, 0.08f };
    lamp->emissive_intensity = 1.1f;
    t3_geometry *hill = t3_box_geometry_new(140, 2.2f, 6, 1, 1, 1);
    t3_material *dark = physical(0x5f7a4a, 1.0f, 0); /* the green hill behind the town */
    cw_node hn = mesh_node(V.root, "Hill", hill, dark, false, false);
    cw_node3d_set_position(hn, v3(0, 0.4f, -18.5f));
    t3_release(hill);
    t3_release(dark);
    uint32_t r = 4242u;
    float x = -38.0f;
    for (int i = 0; x < 38.0f; i++) {
      float w = 1.6f + 1.2f * rnd(&r), h = 1.4f + 2.4f * rnd(&r), d = 1.6f, z = -14.9f - 0.7f * rnd(&r);
      cw_node hs = mesh_node(V.root, "House", box, wall, false, false);
      cw_node3d_set_position(hs, v3(x + w * 0.5f, h * 0.5f - 0.2f, z));
      cw_node3d_set_scale(hs, v3(w, h, d));
      cw_node rf = mesh_node(V.root, "Roof", roof, tile, false, false);
      cw_node3d_set_position(rf, v3(x + w * 0.5f, h - 0.2f + 0.45f, z));
      cw_node3d_set_rotation(rf, v3(0, 0.785f, 0));
      cw_node3d_set_scale(rf, v3(w * 0.95f, 0.9f, d * 0.95f));
      int nw = 1 + (int)(rnd(&r) * 3.0f);
      for (int k = 0; k < nw; k++) {
        if (rnd(&r) < 0.3f) continue;
        cw_node wn = mesh_node(V.root, "Window", win, lamp, false, false);
        cw_node3d_set_position(wn, v3(x + w * (0.25f + 0.5f * (float)k / (float)(nw > 1 ? nw - 1 : 1)) , 0.3f + (h - 0.8f) * rnd(&r), z + d * 0.5f + 0.02f));
      }
      x += w + 0.15f + 0.6f * rnd(&r);
    }
    t3_release(box);
    t3_release(roof);
    t3_release(win);
    t3_release(wall);
    t3_release(tile);
    t3_release(lamp);
  }

  /* barrels, pawns, coins */
  float barrel[] = { 0, 0, 0.15f, 0, 0.19f, 0.06f, 0.21f, 0.19f, 0.19f, 0.32f, 0.15f, 0.38f, 0, 0.38f };
  V.barrel_geo = lathe(barrel, 7, 14);
  for (int g = 0; g < HB_GOODS; g++) {
    V.barrel_mat[g] = physical(GOOD_HEX[g] >> 8, g == G_GLASS ? 0.25f : 0.7f, 0);
    if (g == G_GLASS) V.barrel_mat[g]->clearcoat = 0.8f;
  }
  float pawn[] = { 0, 0, 0.21f, 0, 0.22f, 0.06f, 0.15f, 0.15f, 0.11f, 0.38f, 0.09f, 0.45f, 0.14f, 0.53f, 0.14f, 0.63f, 0.09f, 0.7f, 0, 0.73f };
  V.pawn_geo = lathe(pawn, 10, 14);
  for (int i = 0; i < 4; i++) {
    static const uint32_t SHIRT[4] = { 0xe0b070, 0xc0583a, 0x4f8a86, 0x8e6aa8 };
    V.pawn_mat[i] = physical(SHIRT[i], 0.85f, 0);
  }
  V.coin_geo = bk_counter_disc(0.3f, 1.0f);
  V.coin_mat = physical(0xd6a640, 0.32f, 1.0f);
  V.ghost_mat = t3_mesh_standard_material_new(0xfff0c0);
  V.ghost_mat->transparent = true;
  V.ghost_mat->opacity = 0.55f;
  V.ghost_mat->depth_write = false;
  V.ghost_mat->emissive = (t3_color){ 1.0f, 0.8f, 0.45f };
  V.ghost_mat->emissive_intensity = 0.5f;

  for (int k = 0; k < HB_SHIPS; k++) make_boat(k, false);
  make_boat(0, true);

  /* the quay's lanterns: a post and, on it, a harbour lamp box: a base plate, four dark iron corner bars, a pyramid cap
   * with a ring, and the glass pane inside that glows warm when the lantern is lit (set_glow) */
  t3_geometry *glass = bk_bevel_box(0.27f, 0.4f, 0.27f);
  t3_geometry *bar = t3_box_geometry_new(0.045f, 0.46f, 0.045f, 1, 1, 1);
  t3_geometry *plate = bk_bevel_box(0.37f, 0.05f, 0.37f);
  t3_geometry *cap = t3_cone_geometry_new(0.27f, 0.2f, 4, 1, false);
  t3_geometry *ring = t3_torus_geometry_new(0.05f, 0.012f, 6, 12, 6.2832f);
  t3_geometry *pg = t3_cylinder_geometry_new(0.05f, 0.07f, 1.5f, 8, 1, false);
  t3_material *post = physical(0x3a2618, 0.6f, 0);
  t3_material *iron = physical(0x1c1a18, 0.45f, 0.6f);
  const float LY = 1.78f; /* the pane's centre: the plate rests on the post's top (1.5) */
  for (int i = 0; i < LY_LANTERNS; i++) {
    ly_point p = ly_lantern(i);
    cw_node pn = mesh_node(V.root, "Post", pg, post, true, false);
    cw_node3d_set_position(pn, v3(p.x, 0.75f, p.z));
    cw_node pl = mesh_node(V.root, "LampPlate", plate, iron, true, false);
    cw_node3d_set_position(pl, v3(p.x, LY - 0.235f, p.z));
    for (int b = 0; b < 4; b++) {
      cw_node bn = mesh_node(V.root, "LampBar", bar, iron, true, false);
      cw_node3d_set_position(bn, v3(p.x + (b & 1 ? 0.15f : -0.15f), LY, p.z + (b & 2 ? 0.15f : -0.15f)));
    }
    cw_node cn = mesh_node(V.root, "LampCap", cap, iron, true, false);
    cw_node3d_set_position(cn, v3(p.x, LY + 0.33f, p.z));
    cw_node3d_set_rotation(cn, v3(0, 0.7854f, 0));
    cw_node rn = mesh_node(V.root, "LampRing", ring, iron, true, false);
    cw_node3d_set_position(rn, v3(p.x, LY + 0.47f, p.z));
    t3_material *m = t3_mesh_basic_material_new(0x1a0402); /* the pane with a flame behind it: its own light, not the lamps' */
    m->tone_mapped = false;
    V.lantern[i] = mesh_node(V.root, "Lantern", glass, m, false, false);
    cw_node3d_set_position(V.lantern[i], v3(p.x, LY, p.z));
    t3_release(m);
  }
  t3_release(glass);
  t3_release(bar);
  t3_release(plate);
  t3_release(cap);
  t3_release(ring);
  t3_release(pg);
  t3_release(post);
  t3_release(iron);

  /* the job cards, their coins, the market, the piles, the pass sign */
  for (int r = 0; r < HB_ROLES; r++) {
    char n[24];
    snprintf(n, sizeof n, "Role%d", r);
    V.role_card[r] = card(n, ROLE_W, ROLE_H, FACE_ROLE + r, -1);
    for (int c = 0; c < 6; c++) {
      V.role_coins[r][c] = mesh_node(V.root, "Coin", V.coin_geo, V.coin_mat, true, true);
      cw_node3d_set_scale(V.role_coins[r][c], v3(0.8f, 0.07f, 0.8f));
      set_visible(V.role_coins[r][c], false);
    }
  }
  t3_geometry *stack_geo = bk_bevel_box(1.0f, 1.0f, 1.0f);
  t3_material *stack_mat = physical(0x2a1d12, 0.8f, 0);
  for (int b = 0; b < HB_BUILDINGS; b++) {
    char n[24];
    snprintf(n, sizeof n, "Market%d", b);
    float w = hb_bld[b].lots == 2 ? GRAND_W : SMALL_W;
    V.market_card[b] = card(n, hb_bld[b].lots == 2 ? MARKET_GW : MARKET_W, hb_bld[b].lots == 2 ? MARKET_GW * SMALL_W / GRAND_W : MARKET_W, b, -1);
    V.market_stack[b] = mesh_node(V.root, "Stack", stack_geo, stack_mat, true, true);
    cw_node3d_set_scale(V.market_stack[b], v3(w * 0.98f, 0.01f, SMALL_W * 0.98f));
  }
  t3_release(stack_geo);
  t3_release(stack_mat);
  V.pile_card = card("Pile", SMALL_W, SMALL_W, FACE_PLOT_BACK, -1);
  V.stone_card = card("Stones", SMALL_W, SMALL_W, FACE_PLOT + HB_STONE, -1);
  float sign[] = { 0, 0, 0.75f, 0, 0.78f, 0.06f, 0.7f, 0.12f, 0, 0.12f };
  t3_geometry *sg = lathe(sign, 5, 32);
  t3_material *sm = physical(0x6b4a2a, 0.55f, 0);
  sm->clearcoat = 0.4f;
  V.pass_sign = mesh_node(V.root, "Pass", sg, sm, true, true);
  t3_release(sg);
  t3_release(sm);

  /* ghosts */
  V.ghost_card_small = card("GhostSmall", SMALL_W, SMALL_W, 0, -1);
  V.ghost_card_grand = card("GhostGrand", GRAND_W, SMALL_W, B_GUILDHALL, -1);
  V.ghost_plot = card("GhostPlot", SMALL_W, SMALL_W, FACE_PLOT, -1);
  /* the card ghosts: see-through by mesh opacity, no shadow, from the first frame */
  cw_node ghost_cards[3] = { V.ghost_card_small, V.ghost_card_grand, V.ghost_plot };
  for (int i = 0; i < 3; i++)
    if (bk_ghost_set(ghost_cards[i], 0.55f) <= 0) CW_FATAL("lanternharbor: ghost card %d has no meshes", i);
  V.ghost_pawn = mesh_node(V.root, "GhostPawn", V.pawn_geo, V.ghost_mat, false, false);
  for (int i = 0; i < 7; i++) V.ghost_barrel[i] = mesh_node(V.root, "GhostBarrel", V.barrel_geo, V.ghost_mat, false, false);

  V.snd_knock = synth(0);
  V.snd_chime = synth(1);
  V.snd_coin = synth(2);
  V.snd_horn = synth(3);
  V.snd_turn = synth(4);
}

/* LANTERNHARBOR_LOOK=dusk (a test switch, tests/lanternharbor-look.mjs's control): the lighting and the sea as they
 * were before the table was made bright, which the look check must fail */
static void old_dusk(void) {
  const char *e = cw_test_env("LANTERNHARBOR_LOOK");
  if (!e || strcmp(e, "dusk") != 0) return;
  cw_node env = cw_node_get(V.world, "Env"), sun = cw_node_get(V.world, "Sun"), fill = cw_node_get(V.world, "Fill");
  if (!cw_node_valid(env) || !cw_node_valid(sun) || !cw_node_valid(fill)) CW_FATAL("lanternharbor: main.cwscene needs Env, Sun and Fill");
  bool ok = cw_node_set(env, "ambient_energy", cw_val_float(0.1)) && cw_node_set(env, "hemi_energy", cw_val_float(0.5)) &&
            cw_node_set(env, "sky_color", cw_val_color(0.55f, 0.48f, 0.75f, 1)) && cw_node_set(env, "ground_color", cw_val_color(0.3f, 0.18f, 0.1f, 1)) &&
            cw_node_set(sun, "energy", cw_val_float(1.35)) && cw_node_set(sun, "color", cw_val_color(1, 0.66f, 0.42f, 1)) &&
            cw_node_set(fill, "energy", cw_val_float(0.45)) && cw_node_set(V.water, "deep_color", cw_val_color(0.02f, 0.04f, 0.09f, 1)) &&
            cw_node_set(V.water, "shallow_color", cw_val_color(0.06f, 0.18f, 0.26f, 1)) && cw_node_set(V.water, "color", cw_val_color(0.4f, 0.55f, 0.7f, 1));
  if (!ok) CW_FATAL("lanternharbor: LANTERNHARBOR_LOOK=dusk could not set the old lighting");
}

static void clear_match_nodes(void) {
  for (int g = 0; g < HB_GOODS; g++)
    for (int i = 0; i < V.nbarrel[g]; i++) cw_node_free(V.barrel[g][i].node);
  for (int k = 0; k < HB_PLOT_KINDS; k++)
    for (int i = 0; i < V.nplot[k]; i++) cw_node_free(V.plot[k][i].node);
  for (int b = 0; b < HB_BUILDINGS; b++)
    for (int i = 0; i < V.ntile[b]; i++) cw_node_free(V.tile[b][i].node);
  for (int i = 0; i < V.nfolk; i++) cw_node_free(V.folk[i].node);
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    if (cw_node_valid(V.boards[s])) cw_node_free(V.boards[s]);
    if (cw_node_valid(V.glow[s])) cw_node_free(V.glow[s]);
    if (cw_node_valid(V.coins[s])) cw_node_free(V.coins[s]);
    V.boards[s] = V.glow[s] = V.coins[s] = (cw_node){ 0 };
  }
  memset(V.nbarrel, 0, sizeof V.nbarrel);
  memset(V.nplot, 0, sizeof V.nplot);
  memset(V.ntile, 0, sizeof V.ntile);
  V.nfolk = 0;
}

static void piece_init(piece *p, cw_node n, t3_vec3 at) {
  memset(p, 0, sizeof *p);
  p->node = n;
  p->key = key(K_HIDDEN, 0, 0, 0);
  p->boat = -1;
  p->pos = p->prev = p->from = p->to = at;
  p->size = 1;
  set_visible(n, false);
}

/* the camera frames the whole table, a strip left at the bottom for the prompts */
static void frame_camera(const ly_table *l) {
  float w = l->max_x - l->min_x, h = l->max_z - l->min_z;
  float fov = 30.0f * T3_DEG2RAD, tanv = tanf(fov * 0.5f), aspect = 16.0f / 9.0f;
  float dist = fmaxf(w * 0.5f / (tanv * aspect), h * 0.5f / tanv) * 1.02f + 1.0f;
  float tilt = 0.36f, cz = (l->min_z + l->max_z) * 0.5f + 0.9f;
  cw_node3d_set_position(V.camera, v3(0, dist * cosf(tilt), cz + dist * sinf(tilt)));
  cw_node3d_look_at(V.camera, v3(0, 0, cz), v3(0, 1, 0));
}

static void place_fixed(const hb_state *s) {
  for (int r = 0; r < HB_ROLES; r++) {
    bool in = r < s->roles_in_play;
    set_visible(V.role_card[r], in);
    cw_node3d_set_position(V.role_card[r], at2(ly_role(r), 0.05f));
  }
  for (int b = 0; b < HB_BUILDINGS; b++) cw_node3d_set_position(V.market_card[b], at2(ly_market(b), 0.1f));
  cw_node3d_set_position(V.pile_card, at2(ly_plot_pile(), 0.3f));
  cw_node3d_set_position(V.stone_card, at2(ly_stone_pile(), 0.3f));
  cw_node3d_set_position(V.pass_sign, at2(ly_pass(), 0.0f));
  for (int k = 0; k < HB_SHIPS; k++) {
    set_visible(V.boat[k], k < s->nships);
    if (k < s->nships) cw_node3d_set_position(V.boat[k], at2(ly_ship(s->nships, k), 0.05f)), size_hold(k, s->ship_cap[k]);
  }
  cw_node3d_set_position(V.boat[HB_SHIPS], at2(ly_ferry(), 0.05f));
}

void view_start(const mg_game *g) {
  V.attract = false;
  old_dusk();
  clear_match_nodes();
  const hb_state *s = &g->shown;
  V.players = g->players;
  V.lay = g->lay;
  V.nships = s->nships;
  frame_camera(&V.lay);
  place_fixed(s);
  /* the boards */
  /* the two forms of a board: wide (four seats' form) and tall (a seat alone in its column), each its own face */
  t3_material *bm[2];
  t3_geometry *bg[2];
  for (int f = 0; f < 2; f++) {
    t3_texture *bt = texture(f ? "textures/board-tall.png" : "textures/board.png");
    bm[f] = physical(0xffffff, 0.8f, 0);
    t3_material_set_map(bm[f], bt);
    bg[f] = bk_bevel_box(f ? LY_TALL_W : LY_BOARD_W, BOARD_TOP, f ? LY_TALL_H : LY_BOARD_H);
    /* the top face reads the texture with v toward -z (the texture's row 0 is v 0) */
    t3_attribute *uv = bg[f]->attributes[T3_ATTR_UV];
    float *uvf = (float *)uv->array;
    for (int i = 0; i < uv->count * 2; i += 2) uvf[i + 1] = 1 - uvf[i + 1];
  }
  t3_material *rim = physical(0x24160d, 0.6f, 0);
  for (int i = 0; i < g->players; i++) {
    ly_point o = V.lay.board[i];
    float bs = V.lay.scale[i], bw = ly_board_w(&V.lay, i), bh = ly_board_h(&V.lay, i);
    int f = V.lay.tall[i];
    V.boards[i] = mesh_node(V.root, "Board", bg[f], bm[f], true, true);
    cw_node3d_set_position(V.boards[i], v3(o.x + bw * bs * 0.5f, BOARD_TOP * 0.5f, o.z + bh * bs * 0.5f));
    cw_node3d_set_scale(V.boards[i], v3(bs, 1, bs));
    t3_geometry *fg = bk_bevel_box(bw * bs + 0.36f, 0.05f, bh * bs + 0.36f);
    t3_material *own = t3_material_clone(rim);
    cw_color sc = bk_seat_color(i);
    own->emissive = (t3_color){ sc.r, sc.g, sc.b };
    own->emissive_intensity = 0;
    V.glow[i] = mesh_node(V.root, "Glow", fg, own, false, false);
    cw_node3d_set_position(V.glow[i], v3(o.x + bw * bs * 0.5f, 0.02f, o.z + bh * bs * 0.5f));
    t3_release(own);
    t3_release(fg);
    V.coins[i] = mesh_node(V.root, "Coins", V.coin_geo, V.coin_mat, true, true);
    V.shown_coins[i] = s->p[i].coins;
  }
  for (int f = 0; f < 2; f++) t3_release(bg[f]), t3_release(bm[f]);
  t3_release(rim);
  /* pools sized from the totals the game holds */
  for (int gd = 0; gd < HB_GOODS; gd++) {
    V.nbarrel[gd] = hb_goods_total(s, gd);
    if (V.nbarrel[gd] > MAX_BARRELS) CW_FATAL("lanternharbor view: %d barrels of a good", V.nbarrel[gd]);
    for (int i = 0; i < V.nbarrel[gd]; i++) piece_init(&V.barrel[gd][i], mesh_node(V.root, "Barrel", V.barrel_geo, V.barrel_mat[gd], true, true), v3(0, -1, 0));
  }
  for (int k = 0; k < HB_PLOT_KINDS; k++) {
    int n = k == HB_STONE ? s->stones : s->plot_pile[k];
    for (int i = 0; i < s->players; i++)
      for (int j = 0; j < s->p[i].nplots; j++) n += s->p[i].plot[j] == k;
    for (int j = 0; j < HB_ROW; j++) n += s->row[j] == k;
    if (n > MAX_PLOTS) CW_FATAL("lanternharbor view: %d plots of a kind", n);
    V.nplot[k] = n;
    ly_point from = k == HB_STONE ? ly_stone_pile() : ly_plot_pile();
    for (int i = 0; i < n; i++) piece_init(&V.plot[k][i], card("Plot", SMALL_W, SMALL_W, FACE_PLOT + k, -1), at2(from, 0.3f));
  }
  for (int b = 0; b < HB_BUILDINGS; b++) {
    V.ntile[b] = s->bld_supply[b];
    float w = hb_bld[b].lots == 2 ? GRAND_W : SMALL_W;
    for (int i = 0; i < V.ntile[b]; i++) piece_init(&V.tile[b][i], card("Building", w, SMALL_W, b, -1), at2(ly_market(b), 0.1f));
  }
  V.nfolk = hb_folk_total(s);
  if (V.nfolk > MAX_FOLK) CW_FATAL("lanternharbor view: %d townsfolk", V.nfolk);
  for (int i = 0; i < V.nfolk; i++) piece_init(&V.folk[i], mesh_node(V.root, "Folk", V.pawn_geo, V.pawn_mat[i % 4], true, true), v3(-40, 0, LY_BOAT_Z));
  /* the boats come in */
  for (int k = 0; k <= HB_SHIPS; k++) {
    V.boat_x[k] = V.boat_prev[k] = -46.0f - (float)k * 6.0f;
    V.boat_trip[k] = 2;
    V.boat_t[k] = 0;
  }
  for (int i = 0; i < LY_LANTERNS; i++) V.lit[i] = 0;
  V.have_seen = false;
  V.warm = 45;
  V.ev_seen = g->ev_next;
  memset(V.pop, 0, sizeof V.pop);
  for (int i = 0; i < BK_MAX_SEATS; i++) V.seat_glow[i] = 0;
}

/* ── following the table ────────────────────────────────────────────── */

static float dist2d(t3_vec3 a, t3_vec3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }

/* rise: a piece leaving the hidden supply comes up out of the table where it lands, and one going back sinks where
 * it stands; otherwise it comes from and goes to `home` */
static void follow(piece *pc, int n, const want *w, int nw, bool rise, t3_vec3 home, const bool *instant_boat) {
  if (nw != n) CW_FATAL("lanternharbor view: %d places for %d pieces", nw, n);
  bool taken[MAX_FOLK] = { 0 }, done[MAX_FOLK] = { 0 };
  for (int k = 0; k < nw; k++) {
    if (key_kind(w[k].key) == K_HIDDEN) continue;
    for (int i = 0; i < n; i++)
      if (!taken[i] && pc[i].key == w[k].key) {
        taken[i] = done[k] = true;
        pc[i].boat = w[k].boat;
        if (!pc[i].moving && dist2d(pc[i].to, w[k].p) > 0.01f) { /* the same place moved (a building's places) */
          pc[i].from = pc[i].pos, pc[i].to = w[k].p, pc[i].t = 0, pc[i].dur = 18, pc[i].moving = true, pc[i].delay = 0;
        }
        break;
      }
  }
  int moved = 0;
  for (int k = 0; k < nw; k++) {
    if (done[k]) continue;
    bool hide = key_kind(w[k].key) == K_HIDDEN;
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < n; i++) {
      if (taken[i]) continue;
      float d = dist2d(pc[i].to, w[k].p);
      if (hide) d = key_kind(pc[i].key) == K_HIDDEN ? 0 : 1000 - d;
      else if (key_kind(pc[i].key) == K_HIDDEN) d += rise ? 500 : 0; /* pieces on the table move before new ones come */
      if (d < bd) bd = d, best = i;
    }
    if (best < 0) CW_FATAL("lanternharbor view: no piece left for a place");
    taken[best] = true;
    piece *p = &pc[best];
    bool was_hidden = key_kind(p->key) == K_HIDDEN;
    int old_boat = p->boat;
    p->key = w[k].key;
    p->boat = w[k].boat;
    if (hide && was_hidden) continue;
    if (hide && old_boat >= 0 && instant_boat && instant_boat[old_boat]) { /* it sailed away with its boat */
      p->visible = false, p->moving = false;
      continue;
    }
    if (!hide && was_hidden) {
      p->visible = true;
      p->pos = p->prev = p->from = rise ? v3(w[k].p.x, w[k].p.y - 0.7f, w[k].p.z) : home;
      if (w[k].boat >= 0 && instant_boat && instant_boat[w[k].boat]) p->pos = p->prev = p->from = w[k].p; /* boards out of sight */
    } else {
      p->from = p->pos;
    }
    p->to = hide ? (rise ? v3(p->pos.x, p->pos.y - 0.8f, p->pos.z) : home) : w[k].p;
    float d = dist2d(p->from, p->to);
    p->dur = (int)clampf(16 + d * 1.6f, 16, 50);
    p->t = 0;
    p->delay = moved < 20 ? moved * 2 : 40;
    p->moving = true;
    p->hide_on_arrival = hide;
    moved++;
  }
}

static t3_vec3 pile_pos(ly_point base, int i, float s) {
  /* a pile of barrels: two by two, then a second and a third layer (s: the board's scale) */
  int layer = i / 4, k = i % 4;
  float dx = (k & 1) ? 0.22f : -0.22f, dz = (k & 2) ? 0.2f : -0.2f;
  return v3(base.x + dx * (layer == 1 ? 0.6f : 1) * s, BOARD_TOP + 0.02f + layer * 0.38f * s, base.z + dz * (layer == 1 ? 0.6f : 1) * s);
}

static void follow_goods(const hb_state *s, const bool *instant) {
  for (int g = 0; g < HB_GOODS; g++) {
    want w[MAX_BARRELS];
    int n = 0;
    for (int i = 0; i < s->players; i++)
      for (int k = 0; k < s->p[i].goods[g] && n < MAX_BARRELS; k++)
        w[n++] = (want){ key(K_GOODS, i, k, 0), pile_pos(ly_goods(&V.lay, i, g), k, V.lay.scale[i]), -1 };
    for (int sh = 0; sh < s->nships; sh++)
      if (s->ship_good[sh] == g)
        for (int k = 0; k < s->ship_load[sh] && n < MAX_BARRELS; k++)
          w[n++] = (want){ key(K_HOLD, sh, k, 0), at2(ly_ship_hold(s->nships, sh, s->ship_cap[sh], k), 0.0f), sh };
    for (int k = 0; k < s->nmarket && n < MAX_BARRELS; k++)
      if (s->market[k] == g) w[n++] = (want){ key(K_STALL, k, 0, 0), at2(ly_stall(k), 0.1f), -1 };
    while (n < V.nbarrel[g]) w[n++] = (want){ key(K_HIDDEN, 0, 0, 0), v3(0, -1, 0), -1 };
    follow(V.barrel[g], V.nbarrel[g], w, n, true, v3(0, -1, 0), instant);
  }
}

static void follow_plots(const hb_state *s) {
  for (int kd = 0; kd < HB_PLOT_KINDS; kd++) {
    want w[MAX_PLOTS];
    int n = 0;
    for (int i = 0; i < s->players; i++)
      for (int j = 0; j < s->p[i].nplots; j++)
        if (s->p[i].plot[j] == kd) w[n++] = (want){ key(K_PLOT, i, j, 0), at2(ly_plot(&V.lay, i, j), BOARD_TOP + 0.04f), -1 };
    for (int j = 0; j < HB_ROW; j++)
      if (s->row[j] == kd) w[n++] = (want){ key(K_ROW, j, 0, 0), at2(ly_row(j), 0.05f), -1 };
    while (n < V.nplot[kd]) w[n++] = (want){ key(K_HIDDEN, 0, 0, 0), v3(0, -1, 0), -1 };
    t3_vec3 home = at2(kd == HB_STONE ? ly_stone_pile() : ly_plot_pile(), 0.3f);
    follow(V.plot[kd], V.nplot[kd], w, n, false, home, NULL);
  }
}

static void follow_town(const hb_state *s) {
  for (int b = 0; b < HB_BUILDINGS; b++) {
    want w[MAX_TILES];
    int n = 0;
    for (int i = 0; i < s->players; i++)
      if (hb_owns(&s->p[i], b)) {
        ly_point town[HB_BUILDINGS];
        ly_town(&V.lay, i, &s->p[i], town);
        w[n++] = (want){ key(K_TOWN, i, b, 0), at2(town[b], BOARD_TOP + 0.04f), -1 };
      }
    while (n < V.ntile[b]) w[n++] = (want){ key(K_HIDDEN, 0, 0, 0), v3(0, -1, 0), -1 };
    follow(V.tile[b], V.ntile[b], w, n, false, at2(ly_market(b), 0.1f + 0.06f * s->bld_supply[b]), NULL);
  }
}

static void follow_folk(const hb_state *s, const bool *instant) {
  static want w[MAX_FOLK];
  int n = 0;
  for (int k = 0; k < s->ferry && n < V.nfolk; k++) w[n++] = (want){ key(K_FERRY, k, 0, 0), at2(ly_ferry_seat(k), 0.05f), HB_SHIPS };
  for (int i = 0; i < s->players; i++) {
    const hb_player *pl = &s->p[i];
    for (int k = 0; k < pl->dock && n < V.nfolk; k++) w[n++] = (want){ key(K_DOCK, i, k, 0), at2(ly_dock(&V.lay, i, k), BOARD_TOP), -1 };
    for (int j = 0; j < pl->nplots; j++)
      if (pl->plot_staffed[j]) {
        ly_point p = ly_plot(&V.lay, i, j);
        w[n++] = (want){ key(K_PLACE_PLOT, i, j, 0), v3(p.x + 0.38f * V.lay.scale[i], BOARD_TOP + 0.1f, p.z + 0.36f * V.lay.scale[i]), -1 };
      }
    ly_point town[HB_BUILDINGS];
    ly_town(&V.lay, i, pl, town);
    for (int j = 0; j < pl->nbld; j++) {
      int b = pl->bld[j];
      for (int k = 0; k < pl->staff[b]; k++) w[n++] = (want){ key(K_PLACE_BLD, i, b, k), at2(ly_bld_place(town[b], b, k, V.lay.scale[i]), BOARD_TOP + 0.1f), -1 };
    }
  }
  if (n > V.nfolk) CW_FATAL("lanternharbor view: more places than townsfolk");
  while (n < V.nfolk) w[n++] = (want){ key(K_HIDDEN, 0, 0, 0), v3(-50, 0, LY_BOAT_Z), -1 };
  follow(V.folk, V.nfolk, w, n, false, v3(-50, 0, LY_BOAT_Z), instant);
}

/* a seat's change (lanterns won, coins), shown for about a second and a half beside its board, never on a board: a
 * small paper badge just outside the board's edge (drawn in the HUD, view_hud) */
static void popup_add(int seat, int kind, const char *text) {
  for (int i = 0; i < POPUPS; i++)
    if (V.pop[i].age >= V.pop[i].life) {
      V.pop[i] = (popup){ seat, kind, "", 0, 90 };
      snprintf(V.pop[i].text, sizeof V.pop[i].text, "%s", text);
      return;
    }
}

static int lanterns_shipped(const hb_state *s) {
  int n = 0;
  for (int i = 0; i < s->players; i++) n += s->p[i].lanterns;
  return n;
}

/* what changed between two shown tables: boats sailing, popups, sounds */
static void diff(const hb_state *a, const hb_state *b, bool *instant) {
  for (int k = 0; k < b->nships; k++)
    if (a->ship_load[k] > 0 && b->ship_load[k] == 0) { /* full: it sails off with its cargo and an empty one comes in */
      V.boat_trip[k] = 1;
      V.boat_t[k] = 0;
      V.cargo_good[k] = a->ship_good[k];
      V.cargo_n[k] = a->ship_load[k];
      instant[k] = true;
      play(V.snd_horn, 0.5f, 0.9f + 0.08f * (float)k);
    }
  if (b->ferry > a->ferry || (a->ferry == 0 && b->ferry > 0)) { /* the ferry went for more townsfolk */
    V.boat_trip[HB_SHIPS] = 2;
    V.boat_t[HB_SHIPS] = 0;
    V.boat_x[HB_SHIPS] = V.boat_prev[HB_SHIPS] = -34.0f;
    instant[HB_SHIPS] = true;
  }
  for (int i = 0; i < b->players; i++) {
    int dl = b->p[i].lanterns - a->p[i].lanterns, dc = b->p[i].coins - a->p[i].coins;
    char buf[24];
    if (dl > 0) {
      snprintf(buf, sizeof buf, "+%d", dl);
      popup_add(i, POP_LANTERNS, buf);
      play(V.snd_chime, 0.45f, 1.0f + 0.03f * (float)(dl > 8 ? 8 : dl));
    }
    if (dc != 0) {
      snprintf(buf, sizeof buf, "%+d", dc);
      popup_add(i, POP_COINS, buf);
      play(V.snd_coin, 0.35f, dc > 0 ? 1.0f : 0.85f);
    }
  }
  V.lit_want = (int)floorf((float)LY_LANTERNS * (float)lanterns_shipped(b) / (float)(lanterns_shipped(b) + (b->lantern_supply > 0 ? b->lantern_supply : 0)) + 0.5f);
}

int view_lanterns_lit(void) {
  int n = 0;
  for (int i = 0; i < LY_LANTERNS; i++) n += V.lit[i] > 0.5f;
  return n;
}

static void tick_piece(piece *p, int i) {
  p->prev = p->pos;
  p->prev_yaw = p->yaw;
  if (!p->moving) {
    if (p->settle > 0) p->settle--;
    return;
  }
  if (p->delay > 0) { p->delay--; return; }
  p->t++;
  float u = (float)p->t / (float)p->dur, e = ease(u);
  float d = dist2d(p->from, p->to);
  float arc = sinf(3.14159f * clampf(u, 0, 1)) * (0.3f + d * 0.08f);
  p->pos = v3(p->from.x + (p->to.x - p->from.x) * e, p->from.y + (p->to.y - p->from.y) * e + arc, p->from.z + (p->to.z - p->from.z) * e);
  p->yaw = sinf(3.14159f * u) * 0.3f * ((i & 1) ? 1 : -1);
  if (p->t >= p->dur) {
    p->pos = p->to;
    p->yaw = 0;
    p->moving = false;
    p->settle = 12;
    if (p->hide_on_arrival) p->visible = false;
    else if ((i & 3) == 0) play(V.snd_knock, 0.25f, 0.9f + 0.04f * (float)(i % 5));
  }
}

/* each fixed tick: the water at every boat, for its waterline shading */
static void boat_waterlines(void) {
  for (int k = 0; k <= HB_SHIPS; k++) {
    if (k < HB_SHIPS && k >= V.nships) continue;
    ly_point c = k == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, k);
    cw_waterline_update(BOATS[k].wl, V.water, v3(c.x + V.boat_x[k], BPOSE[k].y, c.z), BOATS[k].len * 0.5f, 1.0f / 60.0f);
  }
}

void view_tick(const mg_game *g) {
  V.ticks++;
  const hb_state *s = &g->shown;
  uint64_t h = hb_hash(s);
  if (!V.have_seen || h != hb_hash(&V.seen)) {
    bool instant[HB_SHIPS + 1] = { 0 };
    if (V.have_seen) diff(&V.seen, s, instant);
    else {
      instant[HB_SHIPS] = true;
      V.lit_want = 0;
    }
    follow_goods(s, instant);
    follow_plots(s);
    follow_town(s);
    follow_folk(s, instant);
    V.seen = *s;
    V.have_seen = true;
  }
  for (; V.ev_seen < g->ev_next; V.ev_seen++) {
    const mg_event *e = &g->ev[V.ev_seen % MG_EVENTS];
    if (e->kind == EV_TURN) play(V.snd_turn, 0.3f, 1.0f);
    else if (e->kind == EV_OVER) play(V.snd_chime, 0.6f, 0.7f);
    else if (e->kind == EV_MOVE && hb_move_type(e->move) == M_ROLE) play(V.snd_knock, 0.5f, 0.8f);
  }
  for (int i = 0; i < POPUPS; i++)
    if (V.pop[i].age < V.pop[i].life) V.pop[i].age++;
  for (int gd = 0; gd < HB_GOODS; gd++)
    for (int i = 0; i < V.nbarrel[gd]; i++) tick_piece(&V.barrel[gd][i], i);
  for (int k = 0; k < HB_PLOT_KINDS; k++)
    for (int i = 0; i < V.nplot[k]; i++) tick_piece(&V.plot[k][i], i);
  for (int b = 0; b < HB_BUILDINGS; b++)
    for (int i = 0; i < V.ntile[b]; i++) tick_piece(&V.tile[b][i], i);
  for (int i = 0; i < V.nfolk; i++) tick_piece(&V.folk[i], i);
  /* boats: leave to the right, come in from the left, slowing as they moor; a wake behind them */
  for (int k = 0; k <= HB_SHIPS; k++) {
    V.boat_prev[k] = V.boat_x[k];
    if (V.boat_trip[k] == 0) continue;
    V.boat_t[k]++;
    float speed;
    if (V.boat_trip[k] == 1) {
      float u = (float)V.boat_t[k] / 80.0f;
      V.boat_x[k] = 46.0f * u * u;
      speed = 92.0f * u / 80.0f;
      if (V.boat_t[k] >= 80) { V.boat_trip[k] = 2; V.boat_t[k] = 0; V.boat_x[k] = V.boat_prev[k] = -46.0f; }
    } else {
      float u = clampf((float)V.boat_t[k] / 100.0f, 0, 1), e = 1 - (1 - u) * (1 - u);
      float start = V.boat_x[k] < -30 && V.boat_t[k] == 1 ? V.boat_x[k] : -46.0f;
      (void)start;
      V.boat_x[k] = -46.0f + 46.0f * e;
      if (k == HB_SHIPS) V.boat_x[k] = -34.0f + 34.0f * e;
      speed = 0.92f * (1 - u);
      if (V.boat_t[k] >= 100) { V.boat_trip[k] = 0; V.boat_x[k] = 0; }
    }
    ly_point c = k == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, k);
    if (V.boat_t[k] == 100) bk_mark_add(&V.accents, BK_TIDE, v3(c.x, BPOSE[k].y, c.z));
    if (speed > 0.05f && cw_node_valid(V.water)) cw_water_wake(V.water, c.x + V.boat_x[k] - 3.2f, c.z, speed * 60.0f, 0, 0.7f, 0.04f, 0.5f);
  }
  boat_waterlines();
  /* lanterns swell on one after another (never a flash): about a second each */
  for (int i = 0; i < LY_LANTERNS; i++) {
    int order = (i * 7) % LY_LANTERNS; /* they light in a scattered order along the quay */
    float want_l = order < V.lit_want ? 1.0f : 0.0f;
    float before = V.lit[i];
    V.lit[i] += clampf(want_l - V.lit[i], -0.02f, 0.02f);
    if (before < 0.5f && V.lit[i] >= 0.5f) play(V.snd_chime, 0.2f, 1.4f + 0.02f * (float)(i % 6));
  }
  for (int r = 0; r < HB_ROLES; r++) {
    bool hot = false;
    const mg_target *t = mg_cursor_target(g);
    if (!mg_busy(g) && t && t->kind == TG_MOVE && hb_move_type(t->move) == M_ROLE && hb_move_a(t->move) == r) hot = true;
    V.role_lift[r] += ((hot ? 0.35f : 0) - V.role_lift[r]) * 0.2f;
  }
  for (int i = 0; i < V.players; i++) {
    float want_g = (!g->over && i == g->turn && !mg_busy(g)) ? 1.0f : 0.0f;
    V.seat_glow[i] += (want_g - V.seat_glow[i]) * 0.06f;
    V.shown_coins[i] += ((float)s->p[i].coins - V.shown_coins[i]) * 0.15f;
  }
}

/* ── the frame ─────────────────────────────────────────────────────── */

static float boat_offset(int boat, float alpha) {
  if (boat < 0) return 0;
  return V.boat_prev[boat] + (V.boat_x[boat] - V.boat_prev[boat]) * alpha;
}

/* a place's piece size: on a seat's board, that board's scale */
static float key_size(uint32_t k) {
  int kind = key_kind(k), seat = (int)(k >> 16 & 0xff);
  bool on_board = kind == K_GOODS || kind == K_PLOT || kind == K_TOWN || kind == K_DOCK || kind == K_PLACE_PLOT || kind == K_PLACE_BLD;
  return on_board && seat < BK_MAX_SEATS ? V.lay.scale[seat] : 1.0f;
}

static void draw_piece(piece *p, float alpha, bool flat) {
  set_visible(p->node, p->visible);
  if (!p->visible) return;
  { /* the size eases toward its place's over the glide (a frame-rate ease: it only shows) */
    float want = key_size(p->key);
    if (p->size <= 0) p->size = want;
    p->size += (want - p->size) * 0.12f;
    if (fabsf(want - p->size) < 0.002f) p->size = want;
  }
  t3_vec3 q = v3(p->prev.x + (p->pos.x - p->prev.x) * alpha, p->prev.y + (p->pos.y - p->prev.y) * alpha, p->prev.z + (p->pos.z - p->prev.z) * alpha);
  q.x += boat_offset(p->boat, alpha);
  if (p->boat >= 0) { /* aboard: it rides with the boat (eased in while it flies there, so it never jumps) */
    ly_point c = p->boat == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, p->boat);
    const boat_pose *bp = &BPOSE[p->boat];
    float on = p->moving ? ease((float)p->t / (float)(p->dur > 0 ? p->dur : 1)) : 1;
    q.y += on * (bp->y + 0.012f + (q.x - c.x - boat_offset(p->boat, alpha)) * tanf(bp->pitch));
  }
  cw_node3d_set_position(p->node, q);
  cw_node3d_set_rotation(p->node, v3(0, flat ? 0 : p->prev_yaw + (p->yaw - p->prev_yaw) * alpha, 0));
  float sq = 0;
  if (p->settle > 0) {
    float k = (12 - p->settle + alpha) / 12.0f;
    sq = sinf(k * 6.2832f) * 0.06f * (1 - k);
  }
  cw_node3d_set_scale(p->node, v3(p->size * (1 + sq * 0.5f), p->size * (1 - sq), p->size * (1 + sq * 0.5f)));
}

static void show_ghost_barrels(int good, const t3_vec3 *at, int n) {
  for (int i = 0; i < 7; i++) {
    set_visible(V.ghost_barrel[i], i < n);
    if (i < n) cw_node3d_set_position(V.ghost_barrel[i], v3(at[i].x, at[i].y + 0.05f * sinf((float)V.ticks * 0.08f), at[i].z));
  }
  (void)good;
}

static void ghosts(const mg_game *g) {
  set_visible(V.ghost_card_small, false);
  set_visible(V.ghost_card_grand, false);
  set_visible(V.ghost_plot, false);
  set_visible(V.ghost_pawn, false);
  show_ghost_barrels(0, NULL, 0);
  bk_move m = mg_preview(g);
  if (m == BK_MOVE_NONE || mg_busy(g) || g->help) return;
  const hb_state *s = &g->shown;
  int seat = s->actor, a = hb_move_a(m), b = hb_move_b(m);
  const hb_player *pl = &s->p[seat];
  float bob = 0.06f * sinf((float)V.ticks * 0.08f);
  { /* a ghost on a grown board is grown with it */
    float gs = V.lay.scale[seat];
    cw_node gn[4] = { V.ghost_plot, V.ghost_card_small, V.ghost_card_grand, V.ghost_pawn };
    for (int i = 0; i < 4; i++) cw_node3d_set_scale(gn[i], v3(gs, gs, gs));
  }
  switch (hb_move_type(m)) {
  case M_TAKE: case M_STONE:
    if (pl->nplots < HB_ISLAND) {
      bk_card_set_front(V.ghost_plot, FACE_PLOT + (hb_move_type(m) == M_STONE ? HB_STONE : a));
      cw_node3d_set_position(V.ghost_plot, at2(ly_plot(&V.lay, seat, pl->nplots), BOARD_TOP + 0.12f + bob));
      set_visible(V.ghost_plot, true);
    }
    break;
  case M_BUILD: {
    cw_node gc = hb_bld[a].lots == 2 ? V.ghost_card_grand : V.ghost_card_small;
    bk_card_set_front(gc, a);
    cw_node3d_set_position(gc, at2(ly_next_lot(&V.lay, seat, pl, a), BOARD_TOP + 0.12f + bob));
    set_visible(gc, true);
    break;
  }
  case M_PLACE_PLOT: {
    for (int i = 0; i < pl->nplots; i++)
      if (pl->plot[i] == a && !pl->plot_staffed[i]) {
        ly_point p = ly_plot(&V.lay, seat, i);
        cw_node3d_set_position(V.ghost_pawn, v3(p.x + 0.38f * V.lay.scale[seat], BOARD_TOP + 0.12f + bob, p.z + 0.36f * V.lay.scale[seat]));
        set_visible(V.ghost_pawn, true);
        break;
      }
    break;
  }
  case M_PLACE_BLD: {
    ly_point town[HB_BUILDINGS];
    ly_town(&V.lay, seat, pl, town);
    cw_node3d_set_position(V.ghost_pawn, at2(ly_bld_place(town[a], a, pl->staff[a], V.lay.scale[seat]), BOARD_TOP + 0.12f + bob));
    set_visible(V.ghost_pawn, true);
    break;
  }
  case M_SELL: {
    t3_vec3 p = at2(ly_stall(s->nmarket < HB_MARKET ? s->nmarket : HB_MARKET - 1), 0.1f);
    show_ghost_barrels(a, &p, 1);
    break;
  }
  case M_EXTRA: {
    t3_vec3 p = pile_pos(ly_goods(&V.lay, seat, a), pl->goods[a], V.lay.scale[seat]);
    show_ghost_barrels(a, &p, 1);
    break;
  }
  case M_LOAD: {
    int n = hb_load_amount(s, seat, a, b);
    t3_vec3 p[7];
    for (int i = 0; i < n && i < 7; i++) p[i] = at2(ly_ship_hold(s->nships, b, s->ship_cap[b], s->ship_load[b] + i), 0.0f);
    show_ghost_barrels(a, p, n < 7 ? n : 7);
    break;
  }
  default: break;
  }
}

void view_frame(const mg_game *g, float alpha) {
  const hb_state *s = &g->shown;
  for (int k = 0; k <= HB_SHIPS; k++) { /* the boats' poses on the swell first: what is aboard rides with them */
    if (k < HB_SHIPS && k >= V.nships) continue;
    ly_point c = k == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, k);
    boat_ride(k, c.x + boat_offset(k, alpha), c.z);
  }
  for (int gd = 0; gd < HB_GOODS; gd++)
    for (int i = 0; i < V.nbarrel[gd]; i++) draw_piece(&V.barrel[gd][i], alpha, false);
  for (int k = 0; k < HB_PLOT_KINDS; k++)
    for (int i = 0; i < V.nplot[k]; i++) draw_piece(&V.plot[k][i], alpha, true);
  for (int b = 0; b < HB_BUILDINGS; b++)
    for (int i = 0; i < V.ntile[b]; i++) draw_piece(&V.tile[b][i], alpha, true);
  for (int i = 0; i < V.nfolk; i++) draw_piece(&V.folk[i], alpha, false);
  /* boats and their cargo on the way out */
  for (int k = 0; k <= HB_SHIPS; k++) {
    if (k < HB_SHIPS && k >= V.nships) continue;
    ly_point c = k == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, k);
    float x = boat_offset(k, alpha);
    cw_node3d_set_position(V.boat[k], v3(c.x + x, BPOSE[k].y, c.z));
    cw_node3d_set_rotation(V.boat[k], v3(BPOSE[k].roll, 0, BPOSE[k].pitch));
    if (k < HB_SHIPS) {
      bool show = V.boat_trip[k] == 1;
      for (int i = 0; i < 7; i++) {
        bool on = show && i < V.cargo_n[k];
        set_visible(V.cargo[k][i], on);
        if (!on) continue;
        float hx = ((float)i - (float)(V.cargo_n[k] - 1) * 0.5f) * 0.92f;
        cw_node3d_set_position(V.cargo[k][i], v3(hx, 0.012f, 0.05f));
        t3_object *o = cw_node3d_object(V.cargo[k][i]);
        if (o && o->child_count) {
          t3_mesh *mm = (t3_mesh *)o->children[0];
          if (mm->material_count && mm->materials[0] != V.barrel_mat[V.cargo_good[k]]) {
            t3_retain(V.barrel_mat[V.cargo_good[k]]);
            t3_release(mm->materials[0]);
            mm->materials[0] = V.barrel_mat[V.cargo_good[k]];
          }
        }
      }
    }
  }
  /* role cards lift under the cursor; taken ones dim; coins on the ones nobody took */
  for (int r = 0; r < s->roles_in_play; r++) {
    ly_point p = ly_role(r);
    float lift = V.role_lift[r];
    cw_node3d_set_position(V.role_card[r], v3(p.x, 0.05f + lift + (s->role_taken[r] ? -0.02f : 0), p.z + (s->role_taken[r] ? 0.25f : 0)));
    cw_node3d_set_rotation(V.role_card[r], v3(s->role_taken[r] ? 0.0f : -lift * 0.5f, s->role_taken[r] ? 0.12f : 0, 0));
    for (int c = 0; c < 6; c++) {
      bool on = c < s->role_coins[r] && !s->role_taken[r];
      set_visible(V.role_coins[r][c], on);
      if (on) cw_node3d_set_position(V.role_coins[r][c], v3(p.x + 0.75f, 0.12f + lift + c * 0.075f, p.z + 0.35f));
    }
  }
  /* the market stacks: thickness for the copies left */
  for (int b = 0; b < HB_BUILDINGS; b++) {
    int left = s->bld_supply[b];
    ly_point p = ly_market(b);
    float hgt = 0.02f + 0.06f * (float)left;
    cw_node3d_set_scale(V.market_stack[b], v3(hb_bld[b].lots == 2 ? MARKET_GW * 0.98f : MARKET_W * 0.98f, hgt, (hb_bld[b].lots == 2 ? MARKET_GW * SMALL_W / GRAND_W : MARKET_W) * 0.98f));
    set_visible(V.market_stack[b], left > 0);
    cw_node3d_set_position(V.market_stack[b], v3(p.x, hgt * 0.5f, p.z));
    set_visible(V.market_card[b], left > 0);
    cw_node3d_set_position(V.market_card[b], v3(p.x, hgt + 0.01f, p.z));
  }
  int pile = 0;
  for (int k = 0; k < HB_GOODS; k++) pile += s->plot_pile[k] + s->plot_discard[k];
  set_visible(V.pile_card, pile > 0);
  set_visible(V.stone_card, s->stones > 0);
  cw_node3d_set_position(V.pile_card, v3(ly_plot_pile().x, 0.02f + 0.02f * (float)(pile > 40 ? 40 : pile), ly_plot_pile().z));
  cw_node3d_set_position(V.stone_card, v3(ly_stone_pile().x, 0.02f + 0.06f * (float)s->stones, ly_stone_pile().z));
  /* coin stacks and the turn glow */
  for (int i = 0; i < V.players; i++) {
    ly_point c = ly_coins(&V.lay, i);
    float n = fmaxf(V.shown_coins[i], 0.2f), hgt = 0.06f * fminf(n, 20.0f) * V.lay.scale[i];
    cw_node3d_set_scale(V.coins[i], v3(V.lay.scale[i], hgt, V.lay.scale[i]));
    cw_node3d_set_position(V.coins[i], v3(c.x, BOARD_TOP + hgt * 0.5f, c.z));
    set_visible(V.coins[i], s->p[i].coins > 0);
    set_emissive(V.glow[i], 1.2f * V.seat_glow[i]);
  }
  /* lanterns and the lamps by the water */
  int lit = 0;
  float total = 0;
  for (int i = 0; i < LY_LANTERNS; i++) {
    set_glow(V.lantern[i], ease(V.lit[i]));
    total += V.lit[i];
    lit += V.lit[i] > 0.5f;
  }
  for (int i = 0; i < 4; i++) {
    float share = 0;
    for (int k = i * 6; k < i * 6 + 6; k++) share += V.lit[k];
    cw_node_set(V.lights[i], "energy", cw_val_float(0.2f + 3.2f * share / 6.0f));
  }
  (void)lit;
  (void)total;
  ghosts(g);
  if (V.warm > 0) { /* under the deck: drawn (their programs made now, not mid-game) and never seen */
    V.warm--;
    for (int gd = 0; gd < HB_GOODS; gd++)
      if (V.nbarrel[gd]) {
        set_visible(V.barrel[gd][0].node, true);
        cw_node3d_set_position(V.barrel[gd][0].node, v3((float)gd, -2.0f, 4));
      }
    cw_node ghost_nodes[5] = { V.ghost_card_small, V.ghost_card_grand, V.ghost_plot, V.ghost_pawn, V.ghost_barrel[0] };
    for (int i = 0; i < 5; i++) {
      set_visible(ghost_nodes[i], true);
      cw_node3d_set_position(ghost_nodes[i], v3((float)i * 3, -2.0f, 6));
    }
    for (int k = 0; k < HB_SHIPS; k++) set_visible(V.cargo[k][0], true);
  }
}

/* ── the HUD ───────────────────────────────────────────────────────── */

static cw_rect view_rect(void) { cw_vec2 sz = cw_r2d_canvas_size(); return (cw_rect){ 0, 0, sz.x, sz.y }; }
static cw_vec2 project(t3_vec3 p) { return cw_camera3d_world_to_screen(V.camera, view_rect(), p, NULL); }

/* every HUD line stays above the engine's text floor (render2d.h: 1.67% of the canvas height) */
static float floor_size(float size) { float m = cw_r2d_canvas_size().y * 0.0206f; /* 22 px at 1080 lines: read from the couch */ return size < m ? m : size; }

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

static float text_w(const char *s, float size) {
  cw_text_style st = { .size = size };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}

/* a word on the table: on a dark pill of its own, so it reads over the light boards, the wood and the water alike */
static void label(const char *s, cw_vec2 at, float size, cw_color c, cw_text_align align) {
  float u = cw_r2d_canvas_size().y / 720.0f, sz = floor_size(size), w = text_w(s, sz) + 16 * u;
  float x = align == CW_ALIGN_CENTER ? at.x - w * 0.5f : align == CW_ALIGN_RIGHT ? at.x - w + 8 * u : at.x - 8 * u;
  cw_r2d_round_rect((cw_rect){ x, at.y - 2 * u, w, sz + 6 * u }, 8 * u, 6, cw_rgba(0.07f, 0.06f, 0.09f, 0.86f));
  text(s, at, size, c, align);
}

static void panel(cw_rect r, float u) {
  r = (cw_rect){ floorf(r.x) + 0.5f, floorf(r.y) + 0.5f, floorf(r.w), floorf(r.h) }; /* on pixel centres: hosts agree on its edges */
  u = floorf(u * 4.0f + 0.5f) / 4.0f;
  cw_r2d_round_rect((cw_rect){ r.x + 5 * u, r.y + 7 * u, r.w, r.h }, 16 * u, 8, cw_rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 16 * u, 8, cw_rgba(0.98f, 0.93f, 0.84f, 0.97f));
  cw_r2d_round_rect_lines(r, 16 * u, 3 * u, 8, cw_rgba(0.74f, 0.52f, 0.2f, 1));
}

static const char *const HELP[] = {
  "Each round every player takes one job from the row, in turn. Everyone then does that job, the taker first and "
  "with a bonus. A job nobody takes gathers a coin for later.",
  "Surveyor: claim a plot. Ferryman: the ferry lands townsfolk; place them on plots and buildings. Mason: raise "
  "a building; staffed stone pits make it cheaper. Artisan: staffed plots with staffed workshops make goods "
  "(rice needs no workshop).",
  "Merchant: sell one good to the stall for coins. Skipper: load goods onto the boats for lanterns. Anyone who can "
  "load must, and goods left over spoil, but you keep one. Diver: dives for a pearl, one coin.",
  "Lanterns are points. The game ends after the round when townsfolk or lanterns run out, or a town fills its "
  "twelve lots. Lanterns, building values and staffed grand buildings' bonuses win.",
};

/* the how-to-play card: over play (with its prompt line) and as the title page (the shell draws the way back) */
static void draw_help(cw_vec2 sz, bool prompt) {
  float u = sz.y / 720.0f;
  cw_rect r = { sz.x * 0.5f - 430 * u, sz.y * 0.5f - 300 * u, 860 * u, 600 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.62f, 0.4f, 0.1f, 1);
  put_text("How to play", (cw_vec2){ r.x + r.w * 0.5f, r.y + 24 * u }, (cw_text_style){ .size = 38 * u, .color = gold, .align = CW_ALIGN_CENTER });
  float y = r.y + 86 * u;
  for (int i = 0; i < 4; i++) { /* each paragraph under the last, an even gap between */
    cw_text_style hs = { .size = 20 * u, .color = ink, .wrap_width = r.w - 80 * u, .line_spacing = 1.12f };
    put_text(HELP[i], (cw_vec2){ r.x + 40 * u, y }, hs);
    hs.size = floor_size(hs.size);
    y += cw_font_measure(cw_ui_font_sans(), HELP[i], &hs).height + 26 * u;
  }
  cw_prompt_text(cw_ui_font_sans(), prompt ? "{choose} play    {how_to_play} this card any time    {look} look closer" : "{look} look closer at anything the cursor is on", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink,
                 CW_ALIGN_CENTER);
}

static void draw_results(const mg_game *g, cw_vec2 sz) {
  float u = sz.y / 720.0f;
  const hb_state *s = mg_state(g);
  cw_rect r = { sz.x * 0.5f - 360 * u, sz.y * 0.5f - 210 * u, 720 * u, 420 * u };
  panel(r, u);
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.08f, 1), gold = cw_rgba(0.62f, 0.4f, 0.1f, 1), soft = cw_rgba(0.42f, 0.33f, 0.25f, 1);
  unsigned w = hb_winners(s);
  int nw = 0, last = 0;
  for (int i = 0; i < s->players; i++)
    if (w >> i & 1) nw++, last = i;
  char line[96];
  if (nw == 1) snprintf(line, sizeof line, "%s lights the harbour", mg_seat_name(last));
  else snprintf(line, sizeof line, "A shared win");
  put_text(line, (cw_vec2){ r.x + r.w * 0.5f, r.y + 24 * u }, (cw_text_style){ .size = 38 * u, .color = gold, .align = CW_ALIGN_CENTER });
  int order[BK_MAX_SEATS];
  for (int i = 0; i < s->players; i++) order[i] = i;
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++)
      if (hb_score(&s->p[order[j]]) > hb_score(&s->p[order[i]])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  static const char *const HEAD[4] = { "lanterns", "buildings", "bonuses", "total" };
  const float colx[4] = { r.x + r.w - 380 * u, r.x + r.w - 270 * u, r.x + r.w - 160 * u, r.x + r.w - 60 * u };
  float y = r.y + 110 * u;
  for (int k = 0; k < 4; k++) put_text(HEAD[k], (cw_vec2){ colx[k], y - 30 * u }, (cw_text_style){ .size = 17 * u, .color = soft, .align = CW_ALIGN_CENTER });
  for (int k = 0; k < s->players; k++) {
    int i = order[k];
    const hb_player *pl = &s->p[i];
    int bv = 0, bonus = 0;
    for (int j = 0; j < pl->nbld; j++) bv += hb_bld[pl->bld[j]].value, bonus += hb_bonus(pl, pl->bld[j]);
    cw_r2d_circle((cw_vec2){ r.x + 50 * u, y + 16 * u }, 11 * u, 20, bk_seat_color(i));
    snprintf(line, sizeof line, "%s%s", mg_seat_name(i), mg_seat_is_cpu(g, i) ? " (computer)" : "");
    put_text(line, (cw_vec2){ r.x + 72 * u, y }, (cw_text_style){ .size = 25 * u, .color = ink });
    const int cell[3] = { pl->lanterns, bv, bonus };
    for (int c = 0; c < 3; c++) {
      snprintf(line, sizeof line, "%d", cell[c]);
      put_text(line, (cw_vec2){ colx[c], y + 2 * u }, (cw_text_style){ .size = 22 * u, .color = ink, .align = CW_ALIGN_CENTER });
    }
    snprintf(line, sizeof line, "%d", hb_score(pl));
    put_text(line, (cw_vec2){ colx[3], y - 2 * u }, (cw_text_style){ .size = 30 * u, .color = gold, .align = CW_ALIGN_CENTER });
    y += 54 * u;
  }
  bk_prompt_plain(cw_ui_font_sans(), "{choose} play again    {back} title", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink,
                 CW_ALIGN_CENTER);
}

/* the card about what the cursor is on: its name, what it does, what it costs */
static const char *phase_prompt(const hb_state *s, ui_mode mode) {
  switch (s->phase) {
  case PH_PICK: return "take a job";
  case PH_SETTLE: return "claim a plot";
  case PH_ARRANGE: return "place your townsfolk";
  case PH_BUILD: return "raise a building, or pass";
  case PH_EXTRA: return "choose your extra good";
  case PH_TRADE: return "sell a good, or pass";
  case PH_SHIP: return mode == UI_PICK ? "choose a good to load" : "choose its boat";
  default: return "";
  }
}

int view_look_px[LOOK_ROWS * 4];
int view_board_px[BK_MAX_SEATS * 4 + 2];

static void look_rect(int row, t3_vec3 lo, t3_vec3 hi) { /* the screen box round a world box */
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int c = 0; c < 8; c++) {
    cw_vec2 q = project(v3(c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z));
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  int *o = &view_look_px[row * 4];
  o[0] = (int)x0, o[1] = (int)y0, o[2] = (int)(x1 - x0), o[3] = (int)(y1 - y0);
}

static void look_disc(int row, t3_vec3 c, float r, int what) { /* a piece's centre and screen radius */
  cw_vec2 a = project(c), b = project(v3(c.x + r, c.y, c.z));
  int *o = &view_look_px[row * 4];
  o[0] = (int)a.x, o[1] = (int)a.y, o[2] = (int)fabsf(b.x - a.x), o[3] = what;
}

static bool look_still(const piece *p, int kind, int seat) {
  return p->visible && !p->moving && p->settle == 0 && p->boat < 0 && key_kind(p->key) == kind && (int)(p->key >> 16 & 0xff) == seat;
}

/* the places tests/lanternharbor-look.mjs measures: seat 1's board, its plate, a piece of each sort resting on it, boat 1 */
static void look_measure(const mg_game *g) {
  for (int i = 0; i < LOOK_ROWS * 4; i++) view_look_px[i] = -1;
  cw_vec2 cs = cw_r2d_canvas_size(); /* the canvas these pixels are in (a screenshot may be larger) */
  view_look_px[LOOK_CANVAS * 4] = (int)cs.x, view_look_px[LOOK_CANVAS * 4 + 1] = (int)cs.y;
  if (V.attract || g->players < 1) return;
  ly_point o = V.lay.board[0];
  look_rect(LOOK_BOARD, v3(o.x, BOARD_TOP, o.z), v3(o.x + ly_board_w(&V.lay, 0) * V.lay.scale[0], BOARD_TOP, o.z + ly_board_h(&V.lay, 0) * V.lay.scale[0]));
  for (int k = 0; k < V.nships && view_look_px[LOOK_BOAT * 4] < 0; k++) { /* the first moored ship with a fore deck clear of its hold */
    if (V.boat_trip[k] != 0) continue;
    ly_point c = ly_ship(V.nships, k);
    float y = BPOSE[k].y;
    float hx = ((float)(V.seen.ship_cap[k] - 1) * 0.5f) * 0.92f + 0.45f, x1 = fminf(hx + 0.6f, 3.05f);
    if (x1 - hx < 0.25f) continue;
    look_rect(LOOK_BOAT, v3(c.x - 4.0f, y, c.z - 1.05f), v3(c.x + 4.0f, y, c.z + 1.05f));
    look_rect(LOOK_DECK, v3(c.x + hx, y, c.z - 0.22f), v3(c.x + x1, y, c.z + 0.22f)); /* the fore deck */
  }
  for (int gd = 0; gd < HB_GOODS && view_look_px[LOOK_HOLD * 4] < 0; gd++) /* a barrel in a moored ship's hold */
    for (int i = 0; i < V.nbarrel[gd]; i++) {
      const piece *p = &V.barrel[gd][i];
      if (p->visible && !p->moving && p->boat >= 0 && p->boat < HB_SHIPS && V.boat_trip[p->boat] == 0 && key_kind(p->key) == K_HOLD) {
        look_disc(LOOK_HOLD, v3(p->pos.x, BPOSE[p->boat].y + 0.28f, p->pos.z), 0.2f, gd);
        break;
      }
    }
  if (V.boat_trip[HB_SHIPS] == 0) {
    ly_point c = ly_ferry();
    look_rect(LOOK_FERRY, v3(c.x - 3.1f, BPOSE[HB_SHIPS].y, c.z - 1.05f), v3(c.x + 3.1f, BPOSE[HB_SHIPS].y, c.z + 1.05f));
  }
  for (int gd = 0; gd < HB_GOODS && view_look_px[LOOK_BARREL * 4] < 0; gd++)
    for (int i = 0; i < V.nbarrel[gd]; i++)
      if (look_still(&V.barrel[gd][i], K_GOODS, 0)) { look_disc(LOOK_BARREL, v3(V.barrel[gd][i].pos.x, V.barrel[gd][i].pos.y + 0.3f, V.barrel[gd][i].pos.z), 0.2f, gd); break; }
  for (int k = 0; k < HB_PLOT_KINDS && view_look_px[LOOK_PLOT * 4] < 0; k++)
    for (int i = 0; i < V.nplot[k]; i++)
      if (look_still(&V.plot[k][i], K_PLOT, 0)) { look_disc(LOOK_PLOT, V.plot[k][i].pos, SMALL_W * 0.5f, k); break; }
  for (int i = 0; i < V.nfolk; i++)
    if (look_still(&V.folk[i], K_PLACE_PLOT, 0) || look_still(&V.folk[i], K_PLACE_BLD, 0)) { look_disc(LOOK_FOLK, v3(V.folk[i].pos.x, V.folk[i].pos.y + 0.5f, V.folk[i].pos.z), 0.13f, 0); break; }
}

void view_hud(const mg_game *g) {
  bk_marks_draw(&V.accents, V.camera);
  look_measure(g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  const hb_state *s = &g->shown;
  cw_color cream = cw_rgba(1, 0.95f, 0.86f, 1);
  char line[192];
  seat_cover = 0;
  for (int i = 0; i < BK_MAX_SEATS; i++) seat_scale[i] = i < g->players ? V.lay.scale[i] : 0, seat_share[i] = 0;
  for (int i = 0; i < g->players; i++) { /* each board on screen, by its projected corners (shoelace) */
    ly_point o = V.lay.board[i];
    float bw = ly_board_w(&V.lay, i) * V.lay.scale[i], bh = ly_board_h(&V.lay, i) * V.lay.scale[i];
    cw_vec2 q[4] = { project(v3(o.x, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z + bh)),
                     project(v3(o.x, BOARD_TOP, o.z + bh)) };
    float ar = 0;
    for (int k = 0; k < 4; k++) ar += q[k].x * q[(k + 1) % 4].y - q[(k + 1) % 4].x * q[k].y;
    seat_share[i] = fabsf(ar) * 0.5f / (sz.x * sz.y);
    seat_cover += seat_share[i];
  }
  /* plates: name and score, then who plays it and the lanterns; counts by the piles in big figures */
  for (int i = 0; i < g->players; i++) {
    const hb_player *pl = &s->p[i];
    ly_point o = ly_plate(&V.lay, i);
    float bs = V.lay.scale[i], u0 = u;
    cw_vec2 a = project(v3(o.x, BOARD_TOP, o.z));
    /* a grown board's plate and counts grow with it, the plate no lower than the band's foot (over the first plots) */
    float foot = project(v3(o.x, BOARD_TOP, o.z + 2.35f * bs)).y - a.y;
    float u = fmaxf(u0, fminf(u0 * bs, foot / 66));
    cw_vec2 b = project(v3(o.x + 3.9f * bs, BOARD_TOP, o.z + 2.2f * bs));
    cw_rect plate = { a.x, a.y, b.x - a.x, 66 * u };
    V.plate[i] = plate;
    if (i == 0) view_look_px[LOOK_PLATE * 4] = (int)plate.x, view_look_px[LOOK_PLATE * 4 + 1] = (int)plate.y, view_look_px[LOOK_PLATE * 4 + 2] = (int)plate.w, view_look_px[LOOK_PLATE * 4 + 3] = (int)plate.h;
    cw_color sc = bk_seat_color(i);
    float glow = V.seat_glow[i];
    cw_r2d_round_rect(plate, 9 * u, 6, cw_rgba(0.07f, 0.06f, 0.09f, 0.82f + 0.15f * glow));
    if (glow > 0.02f) cw_r2d_round_rect_lines(plate, 9 * u, 3 * u, 6, cw_rgba(sc.r, sc.g, sc.b, glow));
    cw_r2d_circle((cw_vec2){ plate.x + 13 * u, plate.y + 14 * u }, 7 * u, 20, sc);
    if (i == s->governor) cw_r2d_circle_lines((cw_vec2){ plate.x + 13 * u, plate.y + 14 * u }, 10 * u, 2.5f * u, 20, cw_rgba(1, 0.8f, 0.35f, 1));
    /* row one: the name; row two: who plays it; the bottom row: the lanterns won. Right: the score, big, with the word under it */
    text(mg_seat_name(i), (cw_vec2){ plate.x + 26 * u, plate.y + 0 * u }, 17 * u, cream, CW_ALIGN_LEFT);
    snprintf(line, sizeof line, "%d", hb_score(pl));
    text(line, (cw_vec2){ plate.x + plate.w - 7 * u, plate.y + 9 * u }, 25 * u, cw_rgba(1, 0.84f, 0.5f, 1), CW_ALIGN_RIGHT);
    text("points", (cw_vec2){ plate.x + plate.w - 7 * u, plate.y + 34 * u }, 15 * u, cw_rgba(0.95f, 0.85f, 0.65f, 1), CW_ALIGN_RIGHT);
    if (mg_seat_is_cpu(g, i)) snprintf(line, sizeof line, "%s", cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[i]));
    else snprintf(line, sizeof line, "player");
    text(line, (cw_vec2){ plate.x + 7 * u, plate.y + 18 * u }, 15 * u, cw_rgba(0.88f, 0.84f, 0.78f, 1), CW_ALIGN_LEFT);
    glyph_lantern(plate.x + 14 * u, plate.y + 59 * u, 5.5f * u, cw_rgba(1, 0.6f, 0.2f, 1));
    snprintf(line, sizeof line, "%d lanterns", pl->lanterns);
    text(line, (cw_vec2){ plate.x + 23 * u, plate.y + 48 * u }, 15 * u, cw_rgba(1, 0.75f, 0.35f, 1), CW_ALIGN_LEFT);
    for (int gd = 0; gd < HB_GOODS; gd++) {
      ly_point p = ly_goods(&V.lay, i, gd);
      cw_vec2 q = project(v3(p.x, BOARD_TOP, p.z + 0.62f * bs));
      /* the count big on a barrel of the good's colour (dim when empty), ink by the barrel's lightness */
      static const bool LIGHT[HB_GOODS] = { true, false, true, false, true };
      bool any = pl->goods[gd] > 0;
      cw_rect br = { q.x - 14 * u, q.y - 12 * u, 28 * u, 26 * u };
      cw_color bc = hexc(GOOD_HEX[gd]);
      if (!any) bc = (cw_color){ bc.r * 0.45f + 0.12f, bc.g * 0.45f + 0.12f, bc.b * 0.45f + 0.12f, 0.96f }; /* none held: a greyed badge, still solid enough for its 0 to read on the lit table */
      cw_r2d_round_rect(br, 8 * u, 8, bc);
      cw_r2d_round_rect_lines(br, 8 * u, 1.6f * u, 8, cw_rgba(0.07f, 0.05f, 0.03f, any ? 1 : 0.5f));
      snprintf(line, sizeof line, "%d", pl->goods[gd]);
      cw_color ink = LIGHT[gd] ? cw_rgba(0.12f, 0.07f, 0.03f, 1) : cw_rgba(1, 0.97f, 0.9f, 1);
      if (!any) ink = bk_readable(ink, (cw_color){ bc.r, bc.g, bc.b, 1 }); /* the greyed badge is lighter: its 0 still reads */
      put_text(line, (cw_vec2){ q.x, q.y - 12 * u }, (cw_text_style){ .size = 21 * u, .color = ink, .align = CW_ALIGN_CENTER });
    }
    /* the coins: the count on a gold coin, as the market's cost badges */
    ly_point cp = ly_coins(&V.lay, i);
    cw_vec2 q = project(v3(cp.x, BOARD_TOP, cp.z + 0.62f * bs));
    snprintf(line, sizeof line, "%d", pl->coins);
    cw_r2d_circle((cw_vec2){ q.x, q.y + 1 * u }, 15 * u, 24, cw_rgba(0.45f, 0.3f, 0.06f, 1));
    cw_r2d_circle((cw_vec2){ q.x, q.y + 1 * u }, 13 * u, 24, cw_rgba(0.95f, 0.72f, 0.26f, 1));
    put_text(line, (cw_vec2){ q.x, q.y - 11 * u }, (cw_text_style){ .size = 20 * u, .color = cw_rgba(0.15f, 0.08f, 0.02f, 1), .align = CW_ALIGN_CENTER });
    if (pl->dock) {
      ly_point dp = ly_dock(&V.lay, i, 7);
      cw_vec2 dq = project(v3(dp.x, BOARD_TOP, dp.z + 0.4f * bs));
      snprintf(line, sizeof line, "%d waiting", pl->dock);
      label(line, (cw_vec2){ dq.x, dq.y }, 15 * u, cream, CW_ALIGN_CENTER);
    }
  }
  /* coins waiting on the jobs nobody took: a coin with the count */
  for (int r = 0; r < s->roles_in_play; r++) {
    if (!s->role_coins[r] || s->role_taken[r]) continue;
    ly_point p = ly_role(r);
    cw_vec2 q = project(v3(p.x + ROLE_W * 0.5f - 0.2f, 0.3f, p.z + ROLE_H * 0.5f - 0.15f)); /* the lower corner, clear of the name */
    cw_r2d_circle(q, 15 * u, 24, cw_rgba(0.62f, 0.42f, 0.1f, 1));
    cw_r2d_circle(q, 12.5f * u, 24, cw_rgba(0.98f, 0.78f, 0.3f, 1));
    snprintf(line, sizeof line, "%d", s->role_coins[r]);
    put_text(line, (cw_vec2){ q.x, q.y - 11 * u }, (cw_text_style){ .size = 18 * u, .color = cw_rgba(0.2f, 0.1f, 0.02f, 1), .align = CW_ALIGN_CENTER });
  }
  /* the market's costs (names too while the mason works) */
  bool building = s->phase == PH_BUILD && !mg_busy(g);
  for (int b = 0; b < HB_BUILDINGS; b++) {
    ly_point p = ly_market(b);
    cw_vec2 q = project(v3(p.x, 0.1f, p.z + SMALL_W * 0.5f + 0.02f));
    int c = building ? hb_build_cost(s, s->actor, b) : hb_bld[b].cost;
    bool can = !building || (s->bld_supply[b] && c <= s->p[s->actor].coins && !hb_owns(&s->p[s->actor], b));
    if (!s->bld_supply[b]) continue;
    snprintf(line, sizeof line, "%d", c);
    /* the cost coin: left of a small building's tile, on the corner of a grand one */
    bool grand_b = hb_bld[b].lots == 2;
    cw_vec2 bq = grand_b ? project(v3(p.x - MARKET_GW * 0.5f + 0.25f, 0.1f, p.z - MARKET_GW * SMALL_W / GRAND_W * 0.5f + 0.25f))
                         : project(v3(p.x - MARKET_W * 0.5f - 0.5f, 0.1f, p.z));
    cw_r2d_circle(bq, 15 * u, 22, cw_rgba(0.45f, 0.3f, 0.06f, 1));
    cw_r2d_circle(bq, 13 * u, 22, can ? cw_rgba(0.95f, 0.72f, 0.26f, 1) : cw_rgba(0.35f, 0.32f, 0.3f, 1));
    put_text(line, (cw_vec2){ bq.x, bq.y - 11 * u }, (cw_text_style){ .size = 18 * u, .color = can ? cw_rgba(0.15f, 0.08f, 0.02f, 1) : cw_rgba(0.85f, 0.8f, 0.72f, 1), .align = CW_ALIGN_CENTER });
    (void)q;
  }
  /* labels by the piles, the pass sign, the stall and the boats */
  {
    cw_vec2 q = project(v3(ly_pass().x, 0.2f, ly_pass().z));
    label("pass", (cw_vec2){ q.x, q.y - 10 * u }, 17 * u, cream, CW_ALIGN_CENTER);
    q = project(v3(ly_plot_pile().x + 0.8f, 0.3f, ly_plot_pile().z));
    label("hidden", (cw_vec2){ q.x + 4 * u, q.y - 9 * u }, 13 * u, cream, CW_ALIGN_LEFT);
    q = project(v3(ly_stone_pile().x + 0.8f, 0.3f, ly_stone_pile().z));
    snprintf(line, sizeof line, "x%d", s->stones);
    label(line, (cw_vec2){ q.x + 4 * u, q.y - 9 * u }, 13 * u, cream, CW_ALIGN_LEFT);
    q = project(v3(ly_stall(0).x - 0.5f, 0.3f, ly_stall(0).z - 1.0f));
    label("market stall", (cw_vec2){ q.x, q.y }, 14 * u, cream, CW_ALIGN_LEFT);
    q = project(v3(ly_ferry().x, 0.3f, ly_ferry().z - 1.4f));
    snprintf(line, sizeof line, "ferry: %d aboard", s->ferry);
    label(line, (cw_vec2){ q.x, q.y }, 14 * u, cream, CW_ALIGN_CENTER);
    for (int k = 0; k < s->nships; k++) {
      ly_point c = ly_ship(s->nships, k);
      q = project(v3(c.x + V.boat_x[k], 0.3f, c.z + 1.25f));
      if (s->ship_load[k]) snprintf(line, sizeof line, "%d of %d %s", s->ship_load[k], s->ship_cap[k], hb_good_name[s->ship_good[k]]);
      else snprintf(line, sizeof line, "empty, holds %d", s->ship_cap[k]);
      label(line, (cw_vec2){ q.x, q.y }, 14 * u, cream, CW_ALIGN_CENTER);
    }
  }
  /* cursor frame: round what it is on, in the seat's colour, breathing slowly */
  const mg_target *t = mg_cursor_target(g);
  if (t && !mg_busy(g) && !g->over && !g->help) {
    float rad = 0.8f, rz = -1; /* rz: a depth half size of its own (else from rad) */
    if (t->kind == TG_MOVE) {
      int ty = hb_move_type(t->move);
      if (ty == M_ROLE) rad = ROLE_W * 0.5f + 0.1f, rz = ROLE_H * 0.5f + 0.14f; /* round the whole job card, clear of its name across the top */
      else if (ty == M_BUILD) rad = hb_bld[hb_move_a(t->move)].lots == 2 ? 1.55f : 1.1f;
      else if (ty == M_LOAD) rad = 2.2f;
      else if (ty == M_PLACE_PLOT || ty == M_PLACE_BLD || ty == M_SELL || ty == M_EXTRA) rad = 0.55f;
    } else rad = 0.55f;
    if (rz < 0) rz = rad * (rad > 1.2f ? 0.55f : 0.9f);
    cw_vec2 a = project(v3(t->at.x - rad, t->y, t->at.z - rz));
    cw_vec2 b = project(v3(t->at.x + rad, t->y, t->at.z + rz));
    if (t->kind == TG_MOVE && hb_move_type(t->move) == M_ROLE) {
      /* a job card lifts and tips toward the camera under the cursor: the frame goes round the card as it stands (its
       * corners projected, either way of tipping), so its line never crosses the job's name across the top */
      int r = hb_move_a(t->move);
      ly_point p = ly_role(r);
      float lift = V.role_lift[r], th = lift * 0.5f, cy = 0.05f + lift;
      a = cw_v2(1e9f, 1e9f), b = cw_v2(-1e9f, -1e9f);
      for (int k = 0; k < 8; k++) {
        float dx = (k & 1 ? 1.0f : -1.0f) * rad, dz = (k & 2 ? 1.0f : -1.0f) * rz, sn = (k & 4 ? 1.0f : -1.0f) * sinf(th);
        cw_vec2 q = project(v3(p.x + dx, cy - dz * sn, p.z + dz * cosf(th)));
        a.x = fminf(a.x, q.x), a.y = fminf(a.y, q.y), b.x = fmaxf(b.x, q.x), b.y = fmaxf(b.y, q.y);
      }
    }
    cw_color sc = bk_seat_color(g->turn);
    float al = 0.75f + 0.25f * sinf((float)V.ticks * 0.07f);
    cw_rect fr = { a.x, a.y, b.x - a.x, b.y - a.y };
    cw_r2d_round_rect_lines(fr, 8 * u, 5 * u, 8, cw_rgba(0, 0, 0, 0.4f * al));
    cw_r2d_round_rect_lines(fr, 8 * u, 3 * u, 8, cw_rgba(sc.r * 0.6f + 0.4f, sc.g * 0.6f + 0.4f, sc.b * 0.6f + 0.4f, al));
  }
  /* the seats' changes: paper badges in a lane just outside each board (above it, or below where another board sits
   * above), oldest first from the board's left corner; each fades in and out with its words (no flash) and drifts up a
   * little in the lane above */
  {
    cw_rect brd[BK_MAX_SEATS];
    for (int i = 0; i < g->players; i++) { /* each board's box on screen */
      ly_point o = V.lay.board[i];
      float bw = ly_board_w(&V.lay, i) * V.lay.scale[i], bh = ly_board_h(&V.lay, i) * V.lay.scale[i];
      cw_vec2 q[4] = { project(v3(o.x, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z)), project(v3(o.x + bw, BOARD_TOP, o.z + bh)),
                       project(v3(o.x, BOARD_TOP, o.z + bh)) };
      float x0 = q[0].x, y0 = q[0].y, x1 = q[0].x, y1 = q[0].y;
      for (int k = 1; k < 4; k++) x0 = fminf(x0, q[k].x), y0 = fminf(y0, q[k].y), x1 = fmaxf(x1, q[k].x), y1 = fmaxf(y1, q[k].y);
      brd[i] = (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
    }
    for (int i = 0; i < BK_MAX_SEATS; i++)
      for (int k = 0; k < 4; k++) view_board_px[i * 4 + k] = i < g->players ? (int)lroundf(k == 0 ? brd[i].x : k == 1 ? brd[i].y : k == 2 ? brd[i].w : brd[i].h) : 0;
    view_board_px[BK_MAX_SEATS * 4] = (int)lroundf(sz.x), view_board_px[BK_MAX_SEATS * 4 + 1] = (int)lroundf(sz.y);
    /* LANTERNHARBOR_TEST_POPUP_ON_BOARD=1: the badges in the lane over the board's own corner, the old place (the overlap
     * check's control) */
    static int on_board = -1;
    if (on_board < 0) on_board = cw_test_env("LANTERNHARBOR_TEST_POPUP_ON_BOARD") != NULL;
    const float bh = 26 * u, ts = 18 * u, gap = 4 * u;
    for (int i = 0; i < g->players; i++) {
      cw_rect R = brd[i];
      /* the lane: above the board unless that is off the canvas or on another board, else below it */
      cw_rect lane = { R.x, R.y - gap - bh, R.w, bh };
      bool clear = lane.y >= 4 * u;
      for (int j = 0; j < g->players && clear; j++)
        if (j != i && lane.x < brd[j].x + brd[j].w && brd[j].x < lane.x + lane.w && lane.y < brd[j].y + brd[j].h && brd[j].y < lane.y + lane.h) clear = false;
      bool above = clear;
      if (!above) lane.y = R.y + R.h + gap;
      if (on_board) lane.y = R.y + gap, above = false;
      float x = R.x + 14 * u;
      for (int k = 0; k < POPUPS; k++) {
        popup *pp = &V.pop[k];
        if (pp->age >= pp->life || pp->seat != i) continue;
        float t = (float)pp->age / (float)pp->life, a = t < 0.12f ? t / 0.12f : t > 0.7f ? (1 - t) / 0.3f : 1;
        float tw = text_w(pp->text, ts), w = tw + 36 * u;
        float y = floorf(lane.y - (above ? 4 * u * t : 0) + 0.5f);
        cw_rect r = { floorf(x + 0.5f), y, floorf(w + 0.5f), bh };
        cw_r2d_round_rect(r, 7 * u, 6, cw_rgba(0.97f, 0.94f, 0.87f, a));
        cw_r2d_round_rect_lines(r, 7 * u, 1.5f * u, 6, cw_rgba(0.55f, 0.38f, 0.16f, a));
        if (pp->kind == POP_LANTERNS) glyph_lantern(r.x + 12 * u, r.y + bh * 0.62f, 5 * u, cw_rgba(1, 0.6f, 0.2f, a));
        else {
          cw_r2d_circle((cw_vec2){ r.x + 12 * u, r.y + bh * 0.5f }, 7 * u, 20, cw_rgba(0.45f, 0.3f, 0.06f, a));
          cw_r2d_circle((cw_vec2){ r.x + 12 * u, r.y + bh * 0.5f }, 5.8f * u, 20, cw_rgba(0.95f, 0.72f, 0.26f, a));
        }
        bool neg = pp->text[0] == '-';
        bk__audit_transient = a < 1; /* it inks itself: dark words on its own paper, fading with it */
        put_text(pp->text, (cw_vec2){ r.x + 24 * u, r.y + (bh - ts * 1.25f) * 0.5f },
                 (cw_text_style){ .size = ts, .fixed_size = true, .color = neg ? cw_rgba(0.55f, 0.12f, 0.06f, a) : cw_rgba(0.16f, 0.11f, 0.08f, a) });
        bk__audit_transient = false;
        x += w + gap;
      }
    }
  }
  /* the top line: the round, the supplies */
  V.top_line = (cw_rect){ 0, 0, 0, 0 };
  if (!g->over) {
    snprintf(line, sizeof line, "Round %d    lanterns left %d    townsfolk left %d", s->round, s->lantern_supply > 0 ? s->lantern_supply : 0, s->folk_supply);
    float w = text_w(line, 18 * u) + 30 * u;
    V.top_line = (cw_rect){ sz.x * 0.5f - w * 0.5f, 4 * u, w, 30 * u };
    cw_r2d_round_rect(V.top_line, 10 * u, 6, cw_rgba(0.06f, 0.05f, 0.09f, 0.7f));
    text(line, (cw_vec2){ sz.x * 0.5f, 8 * u }, 18 * u, cw_rgba(1, 0.9f, 0.72f, 1), CW_ALIGN_CENTER);
  }
  /* the prompt line */
  if (!g->over && !g->help) {
    int seat = g->turn;
    cw_color ink = cw_rgba(1, 0.96f, 0.88f, 1);
    float y = sz.y - 40 * u;
    if (!mg_busy(g)) {
      const char *what = phase_prompt(&g->shown, g->mode);
      const char *job = s->phase != PH_PICK ? hb_role_name[s->role] : "";
      if (mg_seat_is_cpu(g, seat)) snprintf(line, sizeof line, "%s%s%s is thinking: %s", job, *job ? ". " : "", mg_seat_name(seat), what);
      else if (g->mode == UI_PLACE) snprintf(line, sizeof line, "%s: %s    {left|right} {up|down} move    {choose} load    {back} another good", mg_seat_name(seat), what);
      else snprintf(line, sizeof line, "%s%s%s: %s    {left|right} {up|down} move    {choose} choose    {how_to_play} how to play", job, *job ? ". " : "",
                    mg_seat_name(seat), what);
      float w = text_w(line, 21 * u) + 40 * u;
      if (w > sz.x - 20 * u) w = sz.x - 20 * u;
      cw_r2d_round_rect((cw_rect){ sz.x * 0.5f - w * 0.5f, y - 6 * u, w, 36 * u }, 12 * u, 6, cw_rgba(0.06f, 0.05f, 0.09f, 0.78f));
      int *lp = &view_look_px[LOOK_PROMPT * 4];
      lp[0] = (int)(sz.x * 0.5f - w * 0.5f), lp[1] = (int)(y - 6 * u), lp[2] = (int)w, lp[3] = (int)(36 * u);
      cw_prompt_text(cw_ui_font_sans(), line, mg_seat_is_cpu(g, seat) ? -1 : seat, (cw_vec2){ sz.x * 0.5f, y }, 21 * u, ink, CW_ALIGN_CENTER);
    }
  }
  /* what the cursor or the pointer is on: the tooltip (tips.c), drawn last in this pass */
  if (bk_rules_begin(g->help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  if (g->over) draw_results(g, sz);
}

/* the title screens: the harbour at dusk with every lantern lit and the boats moored */
void view_attract(void) {
  if (!V.attract) {
    clear_match_nodes();
    hb_state s;
    hb_init(&s, 3, 1);
    V.nships = 3;
    V.players = 0;
    ly_table l;
    ly_table_make(&l, 4);
    V.lay = l;
    place_fixed(&s);
    frame_camera(&l);
    for (int k = 0; k <= HB_SHIPS; k++) V.boat_x[k] = V.boat_prev[k] = 0, V.boat_trip[k] = 0;
    for (int i = 0; i < LY_LANTERNS; i++) V.lit[i] = 1;
    V.attract = true;
  }
  V.ticks++;
  for (int k = 0; k <= HB_SHIPS; k++) {
    if (k < HB_SHIPS && k >= V.nships) continue;
    ly_point c = k == HB_SHIPS ? ly_ferry() : ly_ship(V.nships, k);
    boat_ride(k, c.x, c.z);
    cw_node3d_set_position(V.boat[k], v3(c.x, BPOSE[k].y, c.z));
    cw_node3d_set_rotation(V.boat[k], v3(BPOSE[k].roll, 0, BPOSE[k].pitch));
  }
  boat_waterlines();
  for (int i = 0; i < LY_LANTERNS; i++) set_glow(V.lantern[i], 1.0f);
  for (int i = 0; i < 4; i++) cw_node_set(V.lights[i], "energy", cw_val_float(3.4f));
  set_visible(V.ghost_card_small, false);
  set_visible(V.ghost_card_grand, false);
  set_visible(V.ghost_plot, false);
  set_visible(V.ghost_pawn, false);
  show_ghost_barrels(0, NULL, 0);
}

void view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }

/* ── for the tooltips (tips.c) ── */
cw_vec2 view_project(t3_vec3 p) { return project(p); }
const ly_table *view_layout(void) { return &V.lay; }
int view_role_face(int role) { return FACE_ROLE + role; }
int view_plot_face(int kind) { return FACE_PLOT + kind; }
int view_building_face(int b) { return b; }
float view_boat_x(int boat) { return V.boat_x[boat]; }
cw_rect view_plate(int seat) { return V.plate[seat]; }
cw_rect view_top_line(void) { return V.top_line; }
