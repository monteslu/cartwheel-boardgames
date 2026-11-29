/* Tramontane: the ships, the chart and the markers, built at start-up from our own designs (art.h).
 *
 * A ship is a game piece with weight: a round enamelled plinth in its fleet's colour with a brass rim, and on it a
 * small carved hull (lofted cross-sections, varnished wood with a fleet-colour stripe), masts and billowing sails
 * in the fleet's colour. A flagship is longer, carries two masts and a gold pennant. Faces are wound outward by
 * checking each triangle against a point inside its part, so the lighting is right whatever order the corners
 * come in. */
#include "art.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float smooth(float e0, float e1, float x) {
  float t = clampf((x - e0) / (e1 - e0), 0, 1);
  return t * t * (3 - 2 * t);
}
static float hash2(int x, int y, int seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
static float vnoise(float x, float y, int seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = x - (float)xi, fy = y - (float)yi;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  float a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm(float x, float y, int seed, int oct) {
  float v = 0, amp = 0.5f, tot = 0;
  for (int i = 0; i < oct; i++, x *= 2.03f, y *= 2.03f, amp *= 0.5f) v += amp * vnoise(x, y, seed + i * 17), tot += amp;
  return v / tot;
}

static const float FLEET[2][3] = { { 0.66f, 0.13f, 0.11f }, { 0.13f, 0.30f, 0.70f } };
const float *art_fleet_color(int side) { return FLEET[side ? 1 : 0]; }

/* ── the mesh builder ─────────────────────────────────────────────────── */

typedef struct {
  float *p, *c;
  uint32_t *ix;
  int nv, ni, cv, ci;
} mesh_buf;

static int add_v(mesh_buf *b, const float p[3], const float col[3]) {
  if (b->nv >= b->cv) {
    b->cv = b->cv ? b->cv * 2 : 1024;
    if (b->cv > (1 << 22)) CW_FATAL("tramontane art: too many vertices");
    b->p = realloc(b->p, sizeof(float) * 3 * (size_t)b->cv);
    b->c = realloc(b->c, sizeof(float) * 3 * (size_t)b->cv);
    if (!b->p || !b->c) CW_FATAL("tramontane art: out of memory");
  }
  memcpy(b->p + b->nv * 3, p, sizeof(float) * 3);
  memcpy(b->c + b->nv * 3, col, sizeof(float) * 3);
  return b->nv++;
}
static void add_t(mesh_buf *b, int i, int j, int k) {
  if (b->ni + 3 > b->ci) {
    b->ci = b->ci ? b->ci * 2 : 3072;
    if (b->ci > (1 << 24)) CW_FATAL("tramontane art: too many indices");
    b->ix = realloc(b->ix, sizeof(uint32_t) * (size_t)b->ci);
    if (!b->ix) CW_FATAL("tramontane art: out of memory");
  }
  b->ix[b->ni++] = (uint32_t)i, b->ix[b->ni++] = (uint32_t)j, b->ix[b->ni++] = (uint32_t)k;
}
/* a triangle of its own vertices, wound to face away from `inside` */
static void tri_out(mesh_buf *b, const float *p0, const float *p1, const float *p2, const float col[3], const float inside[3]) {
  float u[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] }, v[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
  float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
  float c[3] = { (p0[0] + p1[0] + p2[0]) / 3 - inside[0], (p0[1] + p1[1] + p2[1]) / 3 - inside[1], (p0[2] + p1[2] + p2[2]) / 3 - inside[2] };
  int a = add_v(b, p0, col), bb = add_v(b, p1, col), cc = add_v(b, p2, col);
  if (n[0] * c[0] + n[1] * c[1] + n[2] * c[2] >= 0) add_t(b, a, bb, cc);
  else add_t(b, a, cc, bb);
}
static void quad_out(mesh_buf *b, const float *p0, const float *p1, const float *p2, const float *p3, const float col[3], const float inside[3]) {
  tri_out(b, p0, p1, p2, col, inside);
  tri_out(b, p0, p2, p3, col, inside);
}
/* a thin surface seen from both sides (a sail): each side its own vertices */
static void quad_both(mesh_buf *b, const float *p0, const float *p1, const float *p2, const float *p3, const float col[3]) {
  int i[4], j[4];
  const float *ps[4] = { p0, p1, p2, p3 };
  for (int k = 0; k < 4; k++) i[k] = add_v(b, ps[k], col), j[k] = add_v(b, ps[k], col);
  add_t(b, i[0], i[1], i[2]), add_t(b, i[0], i[2], i[3]);
  add_t(b, j[0], j[2], j[1]), add_t(b, j[0], j[3], j[2]);
}
/* a box (a mast, a yard) from its centre and half sizes */
static void box(mesh_buf *b, float cx, float cy, float cz, float hx, float hy, float hz, const float col[3]) {
  float in[3] = { cx, cy, cz };
  float c[8][3];
  for (int k = 0; k < 8; k++) c[k][0] = cx + (k & 1 ? hx : -hx), c[k][1] = cy + (k & 2 ? hy : -hy), c[k][2] = cz + (k & 4 ? hz : -hz);
  static const int F[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
  for (int f = 0; f < 6; f++) quad_out(b, c[F[f][0]], c[F[f][1]], c[F[f][2]], c[F[f][3]], col, in);
}

static t3_geometry *finish(mesh_buf *b) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->ix, b->ni, 1));
  t3_geometry_compute_vertex_normals(g);
  t3_geometry_compute_bounding_sphere(g);
  free(b->p), free(b->c), free(b->ix);
  return g;
}

/* ── the ships ────────────────────────────────────────────────────────── */

/* a round plinth: enamel side, a brass rim and a top of enamel a little darker toward its middle */
static void plinth(mesh_buf *b, int side, float r, float h) {
  enum { SEG = 40 };
  const float *fc = FLEET[side];
  float brass[3] = { 0.78f, 0.60f, 0.28f }, dark[3] = { fc[0] * 0.55f, fc[1] * 0.55f, fc[2] * 0.55f };
  float inside[3] = { 0, h * 0.5f, 0 }, rim = 0.035f, bev = 0.018f;
  for (int i = 0; i < SEG; i++) {
    float a0 = 6.2831853f * (float)i / SEG, a1 = 6.2831853f * (float)(i + 1) / SEG;
    float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
    /* the wall (enamel, a brass band at its top), then a bevel up to the top */
    float w0[3] = { r * c0, 0, r * s0 }, w1[3] = { r * c1, 0, r * s1 };
    float m0[3] = { r * c0, h - rim, r * s0 }, m1[3] = { r * c1, h - rim, r * s1 };
    float u0[3] = { r * c0, h - bev, r * s0 }, u1[3] = { r * c1, h - bev, r * s1 };
    float t0[3] = { (r - bev) * c0, h, (r - bev) * s0 }, t1[3] = { (r - bev) * c1, h, (r - bev) * s1 };
    quad_out(b, w0, w1, m1, m0, dark, inside);
    quad_out(b, m0, m1, u1, u0, brass, inside);
    quad_out(b, u0, u1, t1, t0, brass, inside);
    /* the top: an outer brass ring, then enamel to the middle */
    float r2 = r - bev - 0.03f;
    float q0[3] = { r2 * c0, h, r2 * s0 }, q1[3] = { r2 * c1, h, r2 * s1 }, mid[3] = { 0, h, 0 };
    float down[3] = { 0, h - 1, 0 };
    quad_out(b, t0, t1, q1, q0, brass, down);
    float col[3] = { fc[0], fc[1], fc[2] };
    tri_out(b, q0, q1, mid, col, down);
    float bot[3] = { 0, 0, 0 }, up[3] = { 0, 1, 0 };
    tri_out(b, w0, w1, bot, dark, up);
  }
}

/* the hull's half width along its length, t 0 bow .. 1 stern */
static float hull_w(float t) {
  float bow = smooth(0.0f, 0.45f, t);
  return 0.18f + 0.82f * sqrtf(bow) - 0.12f * smooth(0.8f, 1.0f, t);
}

/* a sail between two yards, bellied toward -z (the wind behind it), u across, v down */
static void sail(mesh_buf *b, float z, float y_top, float y_bot, float half_top, float half_bot, float belly, const float col[3]) {
  enum { NU = 6, NV = 5 };
  float p[NV + 1][NU + 1][3];
  for (int j = 0; j <= NV; j++)
    for (int i = 0; i <= NU; i++) {
      float u = (float)i / NU * 2 - 1, v = (float)j / NV;
      float half = half_top + (half_bot - half_top) * v;
      float bulge = belly * (1 - u * u) * sinf(3.14159f * (0.15f + 0.85f * v));
      p[j][i][0] = u * half;
      p[j][i][1] = y_top + (y_bot - y_top) * v;
      p[j][i][2] = z - bulge;
    }
  for (int j = 0; j < NV; j++)
    for (int i = 0; i < NU; i++) {
      float shade = 0.90f + 0.10f * (float)((i + j) & 1); /* the canvas panels */
      float c[3] = { col[0] * shade, col[1] * shade, col[2] * shade };
      quad_both(b, p[j][i], p[j][i + 1], p[j + 1][i + 1], p[j + 1][i], c);
    }
}

t3_geometry *art_ship_geometry(int side, bool flag) {
  mesh_buf b = { 0 };
  const float *fc = FLEET[side];
  float base_r = flag ? 0.44f : 0.40f, base_h = 0.075f;
  plinth(&b, side, base_r, base_h);
  /* the hull: lofted sections, bow at -z */
  const float L = flag ? 0.92f : 0.78f, W = flag ? 0.22f : 0.19f;
  const float y0 = base_h, deck = y0 + (flag ? 0.20f : 0.17f), keel = y0 + 0.01f;
  enum { NS = 14 };
  float sec[NS + 1][5][3]; /* per section: deck right, bilge right, keel, bilge left, deck left */
  for (int i = 0; i <= NS; i++) {
    float t = (float)i / NS, z = -L * 0.5f + L * t, w = W * hull_w(t);
    float sheer = 0.045f * (1 - t) * (1 - t) + 0.03f * t * t * t; /* the deck line rises to bow and stern */
    float dy = deck + sheer, by = keel + (deck - keel) * 0.42f;
    float set[5][3] = { { w, dy, z }, { w * 0.86f, by, z }, { 0, keel, z }, { -w * 0.86f, by, z }, { -w, dy, z } };
    memcpy(sec[i], set, sizeof set);
  }
  float wood[3] = { 0.30f, 0.17f, 0.08f }, stripe[3] = { fc[0] * 0.9f, fc[1] * 0.9f, fc[2] * 0.9f };
  float gold[3] = { 0.86f, 0.66f, 0.26f }, deckc[3] = { 0.56f, 0.40f, 0.22f };
  for (int i = 0; i < NS; i++) {
    float zin = (sec[i][2][2] + sec[i + 1][2][2]) * 0.5f;
    float inside[3] = { 0, (deck + keel) * 0.5f, zin };
    /* the upper strake (the fleet's stripe, gold on a flagship) and the lower hull */
    for (int k = 0; k < 4; k++) {
      const float *col = k == 0 || k == 3 ? (flag ? gold : stripe) : wood;
      float grain = 0.9f + 0.2f * hash2(i, k, side + (flag ? 5 : 0));
      float c[3] = { col[0] * grain, col[1] * grain, col[2] * grain };
      quad_out(&b, sec[i][k], sec[i + 1][k], sec[i + 1][k + 1], sec[i][k + 1], c, inside);
    }
    /* the deck */
    float below[3] = { 0, keel, zin };
    float plank = 0.92f + 0.12f * (float)(i & 1);
    float dc[3] = { deckc[0] * plank, deckc[1] * plank, deckc[2] * plank };
    quad_out(&b, sec[i][0], sec[i + 1][0], sec[i + 1][4], sec[i][4], dc, below);
  }
  /* the transom (the flat stern) */
  {
    float inside[3] = { 0, (deck + keel) * 0.5f, 0 };
    float *s = sec[NS][0];
    (void)s;
    tri_out(&b, sec[NS][0], sec[NS][1], sec[NS][2], wood, inside);
    tri_out(&b, sec[NS][0], sec[NS][2], sec[NS][4], wood, inside);
    tri_out(&b, sec[NS][4], sec[NS][2], sec[NS][3], wood, inside);
  }
  /* masts, yards and sails */
  float mast[3] = { 0.38f, 0.25f, 0.13f };
  float sailc[3] = { 0.55f + fc[0] * 0.45f, 0.52f + fc[1] * 0.45f, 0.50f + fc[2] * 0.45f };
  if (side == 0) sailc[0] = 0.80f, sailc[1] = 0.17f, sailc[2] = 0.12f;
  else sailc[0] = 0.16f, sailc[1] = 0.36f, sailc[2] = 0.84f;
  int masts = flag ? 2 : 1;
  for (int k = 0; k < masts; k++) {
    float mz = masts == 1 ? -0.04f : (k == 0 ? -0.17f : 0.17f);
    float top = deck + (flag ? (k == 0 ? 0.74f : 0.60f) : 0.60f);
    box(&b, 0, (deck + top) * 0.5f, mz, 0.014f, (top - deck) * 0.5f, 0.014f, mast);
    float half = flag ? 0.25f : 0.23f;
    box(&b, 0, top - 0.04f, mz - 0.012f, half + 0.03f, 0.01f, 0.01f, mast);
    sail(&b, mz - 0.02f, top - 0.04f, deck + 0.09f, half, half * 1.12f, 0.08f, sailc);
    if (flag && k == 0) { /* the gold pennant at the masthead */
      float p0[3] = { 0, top + 0.01f, mz }, p1[3] = { 0, top - 0.07f, mz }, p2[3] = { 0.0f, top - 0.03f, mz + 0.20f };
      float p3[3] = { 0, top - 0.035f, mz + 0.19f };
      quad_both(&b, p0, p2, p3, p1, gold);
    }
  }
  if (flag) { /* a gold crown finial on the plinth's front edge, so the flagship reads from any side */
    box(&b, 0, base_h + 0.02f, -base_r + 0.07f, 0.05f, 0.02f, 0.02f, gold);
  }
  return finish(&b);
}

/* ── the chart ────────────────────────────────────────────────────────── */

static void sea_color(float x, float z, float out[3]) {
  /* square coordinates: cx 0..5 across, cy 0..5 from Crimson's edge */
  float cx = x + 2.5f, cy = 2.5f - z;
  int ix = (int)floorf(clampf(cx, 0, 4.999f)), iy = (int)floorf(clampf(cy, 0, 4.999f));
  float fx = cx - (float)ix, fy = cy - (float)iy;
  float swell = fbm(x * 0.9f, z * 0.9f, 31, 4), ripple = vnoise(x * 7 + swell * 3, z * 3, 41);
  float checker = (ix + iy) & 1 ? 0.94f : 1.04f;
  float k = (0.84f + 0.26f * swell + 0.06f * ripple) * checker;
  float c[3] = { 0.10f * k, 0.30f * k, 0.34f * k };
  /* the grid: thin dark ink lines at the square edges */
  float e = fminf(fminf(fx, 1 - fx), fminf(fy, 1 - fy));
  float line = 1 - smooth(0.012f, 0.03f, e);
  for (int i = 0; i < 3; i++) c[i] = c[i] * (1 - 0.6f * line);
  /* the harbours: a ring and a filled centre in the fleet's colour on the middle square of each home row */
  for (int side = 0; side < 2; side++) {
    int hy = side ? 4 : 0;
    if (ix != 2 || iy != hy) continue;
    float d = hypotf(fx - 0.5f, fy - 0.5f);
    float ring = smooth(0.40f, 0.37f, d) * smooth(0.30f, 0.33f, d);
    float fill = smooth(0.30f, 0.27f, d) * 0.28f;
    /* four short spokes, a compass mark */
    float spoke = 0;
    if (d < 0.46f && d > 0.33f) spoke = (fabsf(fx - 0.5f) < 0.018f || fabsf(fy - 0.5f) < 0.018f) ? 1.0f : 0.0f;
    float a = fminf(1.0f, ring + fill + spoke);
    const float *fc = FLEET[side];
    for (int i = 0; i < 3; i++) c[i] = c[i] * (1 - a) + fc[i] * 1.05f * a;
  }
  /* a faint compass rose on the middle square */
  if (ix == 2 && iy == 2) {
    float dx = fx - 0.5f, dy = fy - 0.5f, d = hypotf(dx, dy), ang = atan2f(dy, dx);
    float star = fabsf(cosf(ang * 2)) * 0.42f;
    float in = d < star * 0.9f + 0.02f ? 0.14f : 0;
    float circle = smooth(0.43f, 0.42f, d) * smooth(0.40f, 0.41f, d) * 0.5f;
    for (int i = 0; i < 3; i++) c[i] += (in + circle) * (i == 0 ? 0.55f : i == 1 ? 0.62f : 0.58f);
  }
  memcpy(out, c, sizeof c);
}

t3_geometry *art_chart_geometry(void) {
  mesh_buf b = { 0 };
  const float H = 2.5f;
  const int N = 150; /* vertices along a side: fine enough for the ink lines and the harbour rings */
  int base = b.nv;
  for (int j = 0; j <= N; j++)
    for (int i = 0; i <= N; i++) {
      float p[3] = { -H + 2 * H * (float)i / N, 0, -H + 2 * H * (float)j / N }, c[3];
      sea_color(p[0], p[2], c);
      add_v(&b, p, c);
    }
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      int a = base + j * (N + 1) + i;
      add_t(&b, a, a + N + 1, a + 1);
      add_t(&b, a + 1, a + N + 1, a + N + 2);
    }
  return finish(&b);
}

t3_geometry *art_rect_ring_geometry(float hw, float hd, float line) {
  mesh_buf b = { 0 };
  float col[3] = { 1, 1, 1 }, up[3] = { 0, -1, 0 };
  float o[4][3] = { { -hw, 0, -hd }, { hw, 0, -hd }, { hw, 0, hd }, { -hw, 0, hd } };
  float in[4][3] = { { -hw + line, 0, -hd + line }, { hw - line, 0, -hd + line }, { hw - line, 0, hd - line }, { -hw + line, 0, hd - line } };
  for (int i = 0; i < 4; i++) {
    int k = (i + 1) % 4;
    quad_out(&b, o[i], o[k], in[k], in[i], col, up);
  }
  return finish(&b);
}

t3_geometry *art_disc_geometry(float r) {
  mesh_buf b = { 0 };
  float col[3] = { 1, 1, 1 }, mid[3] = { 0, 0, 0 }, below[3] = { 0, -1, 0 };
  enum { SEG = 32 };
  for (int i = 0; i < SEG; i++) {
    float a0 = 6.2831853f * (float)i / SEG, a1 = 6.2831853f * (float)(i + 1) / SEG;
    float p0[3] = { r * cosf(a0), 0, r * sinf(a0) }, p1[3] = { r * cosf(a1), 0, r * sinf(a1) };
    tri_out(&b, mid, p0, p1, col, below);
  }
  return finish(&b);
}

/* walnut planks along x, each plank its own strip with a crisp seam, grain along the plank */
typedef struct { float z0, z1, tone, seed, half_x; } plank_u;
static void wood_color(float x, float z, float out[3], const plank_u *p) {
  float t = (z - p->z0) / (p->z1 - p->z0);
  float streak = fbm(x * 0.6f + p->seed, t * 9.0f + p->seed * 3, 23, 4);
  float ring = 0.5f + 0.5f * sinf(t * 18.0f + streak * 7.0f + x * 0.05f);
  float edge = t < 0.04f || t > 0.96f ? 0.55f : 1.0f;
  float k = (0.72f + 0.3f * streak + 0.12f * ring) * p->tone * edge;
  k *= 0.7f + 0.3f * smooth(0.0f, 0.4f, 1 - fabsf(x) / p->half_x);
  out[0] = 0.235f * k, out[1] = 0.135f * k, out[2] = 0.072f * k;
}
t3_geometry *art_wood_top_geometry(float half_x, float half_z, float plank) {
  mesh_buf b = { 0 };
  int n = (int)ceilf(half_z * 2 / plank);
  for (int i = 0; i < n; i++) {
    plank_u p = { -half_z + plank * (float)i, fminf(half_z, -half_z + plank * (float)(i + 1)), 0.82f + 0.3f * hash2(i, 3, 9), hash2(i, 7, 2) * 40, half_x };
    int nx = (int)(half_x * 2 / 0.25f), nz = 6, base = b.nv;
    for (int j = 0; j <= nz; j++)
      for (int k = 0; k <= nx; k++) {
        float q[3] = { -half_x + 2 * half_x * (float)k / (float)nx, 0, p.z0 + (p.z1 - p.z0) * (float)j / (float)nz }, c[3];
        wood_color(q[0], q[2], c, &p);
        add_v(&b, q, c);
      }
    for (int j = 0; j < nz; j++)
      for (int k = 0; k < nx; k++) {
        int a = base + j * (nx + 1) + k;
        add_t(&b, a, a + nx + 1, a + 1);
        add_t(&b, a + 1, a + nx + 1, a + nx + 2);
      }
  }
  return finish(&b);
}
