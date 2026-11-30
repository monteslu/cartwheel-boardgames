/* Cupola: geometry (art.h). Everything is built from boxes, grids, lathe profiles, tubes and lumpy blobs, coloured
 * per vertex.
 *
 * The towers: limewash over coursed stone (the courses and the corner quoins show through faintly), weathered with
 * rain streaks and a damp foot; doors of old green-painted planks in stone surrounds, shuttered windows with sills, a
 * stepped cornice under each roof. The cupolas: a drum with small arched lights under a ribbed glazed dome. The
 * builders: robed figures in their side's colour with arms, a mallet and a straw hat banded in that colour.
 *
 * The island: dry golden grass and green hollows, bare rock on the steep parts, pale earth paths, dry-stone terrace
 * walls on the slopes, a shore of sand, wet sand and pebbles where the sea meets it. Olives, cypresses, umbrella
 * pines, low evergreen bushes and flowering broom, limestone boulders and a builder's stacks of stone and clay jars
 * stand on it, each foot sunk to the lowest ground under it (art_prop_y), so nothing floats.
 *
 * Calm where the game is read: the terrace's 25 flags stay plain warm sandstone; detail lives on the walls, around
 * the terrace and in subtle surface work on the pieces. */
#include "art.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

#define PI 3.14159265f

/* ── a mesh under construction ────────────────────────────────────────── */

typedef struct {
  float *p, *c;
  uint32_t *ix;
  int nv, ni, cv, ci;
} mb;

static int vtx(mb *b, float x, float y, float z, const float col[3]) {
  if (b->nv >= b->cv) {
    b->cv = b->cv ? b->cv * 2 : 1024;
    if (b->cv <= 0 || b->cv > (1 << 22)) CW_FATAL("cupola art: too many vertices");
    b->p = realloc(b->p, sizeof(float) * 3 * (size_t)b->cv);
    b->c = realloc(b->c, sizeof(float) * 3 * (size_t)b->cv);
    if (!b->p || !b->c) CW_FATAL("cupola art: out of memory");
  }
  b->p[b->nv * 3] = x, b->p[b->nv * 3 + 1] = y, b->p[b->nv * 3 + 2] = z;
  b->c[b->nv * 3] = col[0], b->c[b->nv * 3 + 1] = col[1], b->c[b->nv * 3 + 2] = col[2];
  return b->nv++;
}
static void tri(mb *b, int i, int j, int k) {
  if (b->ni + 3 > b->ci) {
    b->ci = b->ci ? b->ci * 2 : 3072;
    if (b->ci <= 0 || b->ci > (1 << 24)) CW_FATAL("cupola art: too many indices");
    b->ix = realloc(b->ix, sizeof(uint32_t) * (size_t)b->ci);
    if (!b->ix) CW_FATAL("cupola art: out of memory");
  }
  b->ix[b->ni++] = (uint32_t)i, b->ix[b->ni++] = (uint32_t)j, b->ix[b->ni++] = (uint32_t)k;
}
static t3_geometry *finish(mb *b) {
  if (!b->nv || !b->ni) CW_FATAL("cupola art: an empty mesh");
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->ix, b->ni, 1));
  t3_geometry_compute_vertex_normals(g);
  t3_geometry_compute_bounding_sphere(g);
  free(b->p), free(b->c), free(b->ix);
  return g;
}

/* ── noise and colour ────────────────────────────────────────────────── */

static float hash3(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
static float vnoise(float x, float y, int seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = x - (float)xi, fy = y - (float)yi;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  float a = hash3(xi, yi, seed), b = hash3(xi + 1, yi, seed), c = hash3(xi, yi + 1, seed), d = hash3(xi + 1, yi + 1, seed);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm(float x, float y, int seed) { return vnoise(x, y, seed) * 0.55f + vnoise(x * 2.1f, y * 2.1f, seed + 7) * 0.3f + vnoise(x * 4.3f, y * 4.3f, seed + 13) * 0.15f; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float e0, float e1, float x) {
  float t = clampf((x - e0) / (e1 - e0), 0, 1);
  return t * t * (3 - 2 * t);
}
static void mix3(float out[3], const float a[3], const float b[3], float t) {
  for (int i = 0; i < 3; i++) out[i] = a[i] + (b[i] - a[i]) * t;
}
static void scale3(float out[3], const float a[3], float s) {
  for (int i = 0; i < 3; i++) out[i] = a[i] * s;
}

typedef void (*colfn)(float x, float y, float z, float out[3], const void *u);

/* a grid over the parallelogram o + s u + t v, s and t in 0..1, nu by nv cells, counterclockwise seen from the side
 * u x v points to */
static void grid(mb *b, const float o[3], const float u[3], const float v[3], int nu, int nv, colfn cf, const void *cu) {
  int base = b->nv;
  for (int j = 0; j <= nv; j++)
    for (int i = 0; i <= nu; i++) {
      float s = (float)i / (float)nu, t = (float)j / (float)nv;
      float x = o[0] + u[0] * s + v[0] * t, y = o[1] + u[1] * s + v[1] * t, z = o[2] + u[2] * s + v[2] * t;
      float col[3];
      cf(x, y, z, col, cu);
      vtx(b, x, y, z, col);
    }
  for (int j = 0; j < nv; j++)
    for (int i = 0; i < nu; i++) {
      int a = base + j * (nu + 1) + i, c = a + nu + 1;
      tri(b, a, a + 1, c + 1);
      tri(b, a, c + 1, c);
    }
}
static void flat(float x, float y, float z, float out[3], const void *u) {
  (void)x, (void)y, (void)z;
  const float *c = u;
  out[0] = c[0], out[1] = c[1], out[2] = c[2];
}
/* a flat quad of one colour, a b c d counterclockwise seen from outside */
static void quad(mb *b, const float *a, const float *bb, const float *c, const float *d, const float col[3]) {
  int i0 = vtx(b, a[0], a[1], a[2], col), i1 = vtx(b, bb[0], bb[1], bb[2], col), i2 = vtx(b, c[0], c[1], c[2], col), i3 = vtx(b, d[0], d[1], d[2], col);
  tri(b, i0, i1, i2);
  tri(b, i0, i2, i3);
}
/* an axis box of one colour (bottom face only when bottom) */
static void box_b(mb *b, float x0, float y0, float z0, float x1, float y1, float z1, const float col[3], bool bottom) {
  float p[8][3] = { { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 }, { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
  quad(b, p[4], p[5], p[6], p[7], col); /* +z */
  quad(b, p[1], p[0], p[3], p[2], col); /* -z */
  quad(b, p[5], p[1], p[2], p[6], col); /* +x */
  quad(b, p[0], p[4], p[7], p[3], col); /* -x */
  quad(b, p[7], p[6], p[2], p[3], col); /* +y */
  if (bottom) quad(b, p[0], p[1], p[5], p[4], col); /* -y */
}
static void box(mb *b, float x0, float y0, float z0, float x1, float y1, float z1, const float col[3]) { box_b(b, x0, y0, z0, x1, y1, z1, col, true); }
/* a box turned by yaw about its own centre (cx, cz), y from y0 to y1, half sizes hx hz */
static void ybox(mb *b, float cx, float cz, float hx, float hz, float y0, float y1, float yaw, const float col[3]) {
  float c = cosf(yaw), s = sinf(yaw);
  float p[8][3];
  for (int i = 0; i < 8; i++) {
    float lx = (i == 1 || i == 2 || i == 5 || i == 6) ? hx : -hx, lz = i >= 4 ? hz : -hz;
    p[i][0] = cx + lx * c + lz * s, p[i][1] = (i == 2 || i == 3 || i == 6 || i == 7) ? y1 : y0, p[i][2] = cz - lx * s + lz * c;
  }
  quad(b, p[4], p[5], p[6], p[7], col);
  quad(b, p[1], p[0], p[3], p[2], col);
  quad(b, p[5], p[1], p[2], p[6], col);
  quad(b, p[0], p[4], p[7], p[3], col);
  quad(b, p[7], p[6], p[2], p[3], col);
}

/* a lathe: profile (r, y) pairs from bottom to top, seg around, colour by height, radius and angle */
typedef void (*lathe_col)(float y, float r, float a, float out[3], const void *u);
static void lathe(mb *b, const float (*prof)[2], int n, int seg, float cx, float cz, lathe_col lc, const void *u) {
  int base = b->nv;
  for (int i = 0; i < n; i++)
    for (int k = 0; k <= seg; k++) {
      float a = 2 * PI * (float)k / (float)seg, col[3];
      lc(prof[i][1], prof[i][0], a, col, u);
      vtx(b, cx + prof[i][0] * cosf(a), prof[i][1], cz + prof[i][0] * sinf(a), col);
    }
  for (int i = 0; i + 1 < n; i++)
    for (int k = 0; k < seg; k++) {
      int a = base + i * (seg + 1) + k, c = a + seg + 1;
      tri(b, a, c + 1, a + 1);
      tri(b, a, c, c + 1);
    }
}
static void lathe_flat(float y, float r, float a, float out[3], const void *u) {
  (void)y, (void)r, (void)a;
  const float *c = u;
  out[0] = c[0], out[1] = c[1], out[2] = c[2];
}

/* a tube along a polyline: n points with radii, seg around; colour from a base and a bark noise */
static void tube(mb *b, const float (*pt)[3], const float *rad, int n, int seg, const float col[3], int seed) {
  int base = b->nv;
  for (int i = 0; i < n; i++) {
    /* the direction here (averaged), and a frame round it */
    float d[3];
    int i0 = i > 0 ? i - 1 : i, i1 = i + 1 < n ? i + 1 : i;
    for (int k = 0; k < 3; k++) d[k] = pt[i1][k] - pt[i0][k];
    float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dl < 1e-6f) d[0] = 0, d[1] = 1, d[2] = 0, dl = 1;
    for (int k = 0; k < 3; k++) d[k] /= dl;
    float ref[3] = { 1, 0, 0 };
    if (fabsf(d[0]) > 0.9f) ref[0] = 0, ref[2] = 1;
    float e1[3] = { d[1] * ref[2] - d[2] * ref[1], d[2] * ref[0] - d[0] * ref[2], d[0] * ref[1] - d[1] * ref[0] };
    float l1 = sqrtf(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
    for (int k = 0; k < 3; k++) e1[k] /= l1;
    float e2[3] = { d[1] * e1[2] - d[2] * e1[1], d[2] * e1[0] - d[0] * e1[2], d[0] * e1[1] - d[1] * e1[0] };
    for (int k = 0; k <= seg; k++) {
      float a = 2 * PI * (float)k / (float)seg, ca = cosf(a), sa = sinf(a);
      float r = rad[i] * (0.9f + 0.2f * vnoise((float)k * 0.9f, (float)i * 1.3f, seed));
      float c[3], t = 0.82f + 0.3f * vnoise((float)k * 1.7f, (float)i * 2.9f, seed + 3);
      scale3(c, col, t);
      vtx(b, pt[i][0] + r * (ca * e1[0] + sa * e2[0]), pt[i][1] + r * (ca * e1[1] + sa * e2[1]), pt[i][2] + r * (ca * e1[2] + sa * e2[2]), c);
    }
  }
  for (int i = 0; i + 1 < n; i++)
    for (int k = 0; k < seg; k++) {
      int a = base + i * (seg + 1) + k, c = a + seg + 1;
      tri(b, a, a + 1, c + 1);
      tri(b, a, c + 1, c);
    }
}

/* a lumpy blob: an ellipsoid at c with radii r, its surface pushed by noise (rough 0..1), coloured from top to bottom
 * (the underside darker, as a crown shades itself), spotted by a second colour where spot > 0 */
typedef struct {
  float top[3], bot[3], spot[3];
  float spots; /* 0: none; else how much of the surface */
  int seed;
  float freq; /* the lumps' size: lumps across the blob (0: 2.2) */
} blobc;
static void blob(mb *b, float cx, float cy, float cz, float rx, float ry, float rz, int nu, int nv, float rough, const blobc *bc) {
  int base = b->nv;
  for (int j = 0; j <= nv; j++)
    for (int i = 0; i <= nu; i++) {
      float th = PI * (float)j / (float)nv, ph = 2 * PI * (float)i / (float)nu;
      float nx = sinf(th) * cosf(ph), ny = -cosf(th), nz = sinf(th) * sinf(ph);
      if (i == nu) nx = sinf(th), nz = 0; /* the seam closes exactly */
      /* noise on the unit sphere (no seam): two planes' worth, and a finer octave */
      float f = bc->freq > 0 ? bc->freq : 2.2f, sd = (float)bc->seed;
      float n = 0.5f * (vnoise(nx * f + sd, nz * f, bc->seed) + vnoise(ny * f, nx * f + sd, bc->seed + 1)) - 0.5f;
      n += 0.45f * (vnoise(nz * f * 2.3f + sd, ny * f * 2.3f, bc->seed + 5) - 0.5f);
      float k = 1 + rough * n * (j == 0 || j == nv ? 0 : 1);
      float x = cx + rx * nx * k, y = cy + ry * ny * k, z = cz + rz * nz * k, col[3];
      mix3(col, bc->bot, bc->top, clampf(ny * 0.5f + 0.5f + n * 0.4f, 0, 1));
      if (bc->spots > 0 && vnoise(nx * 3.1f + 11, nz * 3.1f + ny * 2.0f, bc->seed + 9) > 1 - bc->spots) mix3(col, col, bc->spot, 0.75f);
      vtx(b, x, y, z, col);
    }
  for (int j = 0; j < nv; j++)
    for (int i = 0; i < nu; i++) {
      int a = base + j * (nu + 1) + i, c = a + nu + 1;
      tri(b, a, c + 1, a + 1);
      tri(b, a, c, c + 1);
    }
}

/* ── tower levels ─────────────────────────────────────────────────────── */

static const float LEVEL_HALF[4] = { 0, 0.465f, 0.405f, 0.345f };
static const float WASH[3] = { 0.93f, 0.91f, 0.86f };      /* limewash, warm */
static const float QUOIN[3] = { 0.80f, 0.74f, 0.63f };     /* the corner stones */
static const float SURROUND[3] = { 0.86f, 0.81f, 0.71f };  /* door and window surrounds, sills */
static const float DARK_IN[3] = { 0.07f, 0.065f, 0.06f };  /* the dark behind a window */
static const float DOOR[3] = { 0.20f, 0.33f, 0.29f };      /* old green-painted planks */
static const float SHUTTER[3] = { 0.24f, 0.39f, 0.34f };

typedef struct {
  int level;
  float h; /* the wall's height */
} washu;
/* limewash over stone, weathered: breathing patches, rain streaks running down, a damp grey foot, darker corners */
static void wash(float x, float y, float z, float out[3], const void *u) {
  const washu *w = u;
  int lv = w->level;
  float along = fabsf(x) > fabsf(z) ? z : x;
  float n = fbm(x * 6 + z * 3 + (float)lv * 11, y * 7 + z * 5, 3 + lv);
  float v = 0.95f + 0.07f * (n - 0.5f);
  float streak = smooth(0.62f, 0.80f, fbm(along * 17 + (float)lv * 3, y * 1.6f, 61 + lv)) * smooth(0, 0.6f, y / w->h);
  float foot = lv == 1 ? (1 - smooth(0.0f, 0.10f, y)) : (1 - smooth(0.0f, 0.03f, y)) * 0.4f;
  float edge = smooth(0.80f, 1.0f, fmaxf(fabsf(x), fabsf(z)) / LEVEL_HALF[lv]) * 0.5f;
  float c[3] = { WASH[0] * v, WASH[1] * v, WASH[2] * v };
  const float grime[3] = { 0.70f, 0.66f, 0.58f }, damp[3] = { 0.62f, 0.60f, 0.55f };
  mix3(c, c, grime, streak * 0.35f + edge * 0.10f);
  mix3(c, c, damp, foot * 0.55f);
  out[0] = c[0], out[1] = c[1], out[2] = c[2];
}

/* a face's frame: face 0 +z, 1 -z, 2 +x, 3 -x; along runs left to right seen from outside, d out from the centre */
static void face_pt(int face, float d, float along, float up, float o[3]) {
  switch (face) {
  case 0: o[0] = along, o[1] = up, o[2] = d; break;
  case 1: o[0] = -along, o[1] = up, o[2] = -d; break;
  case 2: o[0] = d, o[1] = up, o[2] = -along; break;
  default: o[0] = -d, o[1] = up, o[2] = along; break;
  }
}
/* a box on a face: along a0..a1, up y0..y1, from the wall plane s out by depth */
static void face_box(mb *b, int face, float s, float a0, float a1, float y0, float y1, float depth, const float col[3]) {
  float p[3], q[3];
  face_pt(face, s - 0.004f, a0, y0, p);
  face_pt(face, s + depth, a1, y1, q);
  box_b(b, fminf(p[0], q[0]), y0, fminf(p[2], q[2]), fmaxf(p[0], q[0]), y1, fmaxf(p[2], q[2]), col, false);
}
/* a flat quad on a face at distance d */
static void face_rect(mb *b, int face, float d, float a0, float a1, float y0, float y1, const float col[3]) {
  float p0[3], p1[3], p2[3], p3[3];
  face_pt(face, d, a0, y0, p0), face_pt(face, d, a1, y0, p1), face_pt(face, d, a1, y1, p2), face_pt(face, d, a0, y1, p3);
  quad(b, p0, p1, p2, p3, col);
}
/* an arch (a rectangle with a half disc on top) on a face at distance d, as a fan */
static void face_arch(mb *b, int face, float d, float mid, float w, float y0, float h, const float col[3]) {
  const int ARC = 10;
  float r = w * 0.5f;
  float px[ARC + 3][2];
  int n = 0;
  px[n][0] = mid - r, px[n][1] = y0, n++;
  px[n][0] = mid + r, px[n][1] = y0, n++;
  for (int i = 0; i <= ARC; i++) {
    float a = PI * (float)i / (float)ARC;
    px[n][0] = mid + r * cosf(a), px[n][1] = y0 + h - r + r * sinf(a), n++;
  }
  float m3[3];
  face_pt(face, d, mid, y0 + (h - r) * 0.5f, m3);
  int c = vtx(b, m3[0], m3[1], m3[2], col), first = b->nv;
  for (int i = 0; i < n; i++) {
    float o[3];
    face_pt(face, d, px[i][0], px[i][1], o);
    vtx(b, o[0], o[1], o[2], col);
  }
  for (int i = 0; i < n; i++) tri(b, c, first + i, first + (i + 1) % n);
}

/* a door: a stone surround, the planks (with their seams) and a worn step */
static void door(mb *b, int face, float s, float mid, float w, float h) {
  face_arch(b, face, s + 0.006f, mid, w + 0.05f, 0, h + 0.025f, SURROUND);
  face_arch(b, face, s + 0.009f, mid, w, 0, h, DOOR);
  const float seam[3] = { 0.10f, 0.17f, 0.15f };
  for (int k = 1; k < 4; k++) {
    float a = mid - w * 0.5f + w * (float)k / 4.0f;
    face_rect(b, face, s + 0.0105f, a - 0.003f, a + 0.003f, 0.02f, h - w * 0.5f, seam);
  }
  const float knob[3] = { 0.55f, 0.48f, 0.30f };
  face_box(b, face, s + 0.009f, mid + w * 0.25f, mid + w * 0.25f + 0.014f, h * 0.42f, h * 0.42f + 0.014f, 0.012f, knob);
  face_box(b, face, s, mid - w * 0.5f - 0.03f, mid + w * 0.5f + 0.03f, 0, 0.018f, 0.035f, SURROUND);
}
/* a window: a surround, the dark inside, a sill; shutters folded back beside it (shut false) */
static void window(mb *b, int face, float s, float mid, float y0, float w, float h, bool arched, bool shutters) {
  if (arched) {
    face_arch(b, face, s + 0.006f, mid, w + 0.04f, y0 - 0.01f, h + 0.03f, SURROUND);
    face_arch(b, face, s + 0.009f, mid, w, y0, h, DARK_IN);
  } else {
    face_rect(b, face, s + 0.006f, mid - w * 0.5f - 0.02f, mid + w * 0.5f + 0.02f, y0 - 0.01f, y0 + h + 0.02f, SURROUND);
    face_rect(b, face, s + 0.009f, mid - w * 0.5f, mid + w * 0.5f, y0, y0 + h, DARK_IN);
    /* the glazing bars */
    const float bar[3] = { 0.80f, 0.78f, 0.72f };
    face_rect(b, face, s + 0.0105f, mid - 0.004f, mid + 0.004f, y0, y0 + h, bar);
    face_rect(b, face, s + 0.0105f, mid - w * 0.5f, mid + w * 0.5f, y0 + h * 0.55f - 0.004f, y0 + h * 0.55f + 0.004f, bar);
  }
  if (shutters) {
    float sw = w * 0.5f;
    face_box(b, face, s, mid - w * 0.5f - 0.022f - sw, mid - w * 0.5f - 0.022f, y0, y0 + h, 0.008f, SHUTTER);
    face_box(b, face, s, mid + w * 0.5f + 0.022f, mid + w * 0.5f + 0.022f + sw, y0, y0 + h, 0.008f, SHUTTER);
    const float slat[3] = { 0.15f, 0.27f, 0.23f };
    for (int k = 1; k < 5; k++) {
      float y = y0 + h * (float)k / 5.0f;
      face_rect(b, face, s + 0.0085f, mid - w * 0.5f - 0.022f - sw, mid - w * 0.5f - 0.022f, y - 0.002f, y + 0.002f, slat);
      face_rect(b, face, s + 0.0085f, mid + w * 0.5f + 0.022f, mid + w * 0.5f + 0.022f + sw, y - 0.002f, y + 0.002f, slat);
    }
  }
  face_box(b, face, s, mid - w * 0.5f - 0.03f, mid + w * 0.5f + 0.03f, y0 - 0.022f, y0 - 0.006f, 0.028f, SURROUND);
}

t3_geometry *art_level_geometry(int level) {
  if (level < 1 || level > 3) CW_FATAL("cupola art: level %d", level);
  mb b = { 0 };
  const float CORN = 0.055f; /* the cornice's height under the roof */
  float h = ART_LEVEL_Y[level] - ART_LEVEL_Y[level - 1], s = LEVEL_HALF[level];
  float wall_top = h - CORN;
  washu wu = { level, h };
  /* the walls */
  for (int f = 0; f < 4; f++) {
    float o[3], e[3], v[3] = { 0, wall_top, 0 }, u[3];
    face_pt(f, s, -s, 0, o);
    face_pt(f, s, s, 0, e);
    for (int k = 0; k < 3; k++) u[k] = e[k] - o[k];
    grid(&b, o, u, v, 18, level == 1 ? 9 : 8, wash, &wu);
    /* the stone courses under the wash: faint joint lines (a hair proud), the vertical joints staggered */
    const float COURSE = 0.07f;
    int courses = (int)(wall_top / COURSE);
    for (int c = 1; c <= courses; c++) {
      float y = (float)c * COURSE, jc[3];
      wash(o[0], y, o[2], jc, &wu);
      scale3(jc, jc, 0.93f);
      if (y < wall_top - 0.01f) face_rect(&b, f, s + 0.0012f, -s, s, y - 0.0025f, y + 0.0025f, jc);
      float off = (c & 1) ? 0.08f : 0.0f;
      for (float a = -s + 0.10f + off; a < s - 0.08f; a += 0.17f + 0.04f * hash3(c, (int)(a * 100), f + level * 4)) {
        float y0 = y - COURSE + 0.0025f, y1 = fminf(y - 0.0025f, wall_top);
        face_rect(&b, f, s + 0.0012f, a - 0.002f, a + 0.002f, y0, y1, jc);
      }
    }
    /* the quoins: long and short stones turn the corner in turn, a little proud and warmer than the wash */
    for (int c = 0; c < courses; c++) {
      float y0 = (float)c * COURSE + 0.004f, y1 = fminf((float)(c + 1) * COURSE - 0.004f, wall_top);
      float len = (c & 1) ? 0.07f : 0.12f, q[3];
      float t = 0.92f + 0.12f * hash3(c, f, level);
      scale3(q, QUOIN, t);
      face_rect(&b, f, s + 0.0035f, s - len, s, y0, y1, q);
      float len2 = (c & 1) ? 0.12f : 0.07f;
      face_rect(&b, f, s + 0.0035f, -s, -s + len2, y0, y1, q);
    }
  }
  /* the cornice: a fillet, a step out and the roof slab over it */
  {
    float c1 = s + 0.008f, c2 = s + 0.020f, c[3];
    scale3(c, WASH, 0.97f);
    box_b(&b, -c1, wall_top, -c1, c1, wall_top + 0.020f, c1, c, false);
    box_b(&b, -c2, wall_top + 0.020f, -c2, c2, h - 0.001f, c2, WASH, true);
    /* a drip line under the slab's lip */
    const float shade[3] = { 0.66f, 0.63f, 0.57f };
    for (int f = 0; f < 4; f++) face_rect(&b, f, c2 + 0.0005f, -c2, c2, wall_top + 0.020f, wall_top + 0.026f, shade);
  }
  /* the roof: a flat limewashed top (where builders stand and the next level sits), a shade worn */
  {
    float c2 = s + 0.020f, o[3] = { -c2, h, c2 }, u[3] = { 2 * c2, 0, 0 }, v[3] = { 0, 0, -2 * c2 };
    washu top = { level, h };
    grid(&b, o, u, v, 8, 8, wash, &top);
  }
  /* openings: doors below, windows above, on every face (each face shows a little of island life) */
  for (int f = 0; f < 4; f++) {
    float side = (f & 1) ? 1.0f : -1.0f;
    if (level == 1) {
      door(&b, f, s, side * 0.15f, 0.16f, 0.26f);
      window(&b, f, s, -side * 0.17f, 0.17f, 0.085f, 0.11f, false, true);
    } else if (level == 2) {
      window(&b, f, s, -0.13f, 0.12f, 0.085f, 0.13f, false, f >= 2);
      window(&b, f, s, 0.13f, 0.12f, 0.085f, 0.13f, false, f >= 2);
    } else {
      window(&b, f, s, 0, 0.09f, 0.11f, 0.16f, true, false);
    }
  }
  return finish(&b);
}

/* ── cupolas ─────────────────────────────────────────────────────────── */

static void dome_col(float y, float r, float a, float out[3], const void *u) {
  (void)u, (void)r;
  float t = clampf((y - 0.08f) / 0.30f, 0, 1);
  /* glazed tiles: the colour deepens to the foot, each tile's glaze a touch different */
  float tile = 0.94f + 0.10f * hash3((int)floorf(a * 32 / (2 * PI)), (int)floorf(y * 45), 71);
  out[0] = (0.09f + 0.07f * t) * tile, out[1] = (0.24f + 0.12f * t) * tile, out[2] = (0.62f + 0.12f * t) * tile;
}
static void drum_col(float y, float r, float a, float out[3], const void *u) {
  (void)r, (void)u;
  float n = 0.95f + 0.05f * vnoise(a * 5, y * 30, 73);
  float c[3];
  scale3(c, WASH, n);
  if (y < 0.012f) mix3(c, c, QUOIN, 0.5f);
  out[0] = c[0], out[1] = c[1], out[2] = c[2];
}

t3_geometry *art_dome_geometry(void) {
  mb b = { 0 };
  /* the drum: a plinth, the wall with eight small arched lights, a moulded ring */
  const float drum[][2] = { { 0.0f, 0.0f }, { 0.322f, 0.0f }, { 0.322f, 0.018f }, { 0.300f, 0.022f }, { 0.300f, 0.072f },
                            { 0.318f, 0.076f }, { 0.322f, 0.088f }, { 0.300f, 0.092f } };
  lathe(&b, drum, (int)(sizeof drum / sizeof drum[0]), 40, 0, 0, drum_col, NULL);
  for (int k = 0; k < 8; k++) {
    float a = 2 * PI * ((float)k + 0.5f) / 8.0f, ca = cosf(a), sa = sinf(a);
    /* a little arch on the drum's wall, facing out */
    const int ARC = 6;
    float w = 0.022f, y0 = 0.030f, h = 0.036f, r = 0.301f;
    int c = vtx(&b, r * ca, y0 + h * 0.4f, r * sa, DARK_IN), first = b.nv;
    float pts[ARC + 3][2];
    int n = 0;
    pts[n][0] = -w, pts[n][1] = y0, n++;
    pts[n][0] = w, pts[n][1] = y0, n++;
    for (int i = 0; i <= ARC; i++) {
      float t = PI * (float)i / (float)ARC;
      pts[n][0] = w * cosf(t), pts[n][1] = y0 + h - w + w * sinf(t), n++;
    }
    for (int i = 0; i < n; i++) vtx(&b, r * ca - pts[i][0] * sa, pts[i][1], r * sa + pts[i][0] * ca, DARK_IN);
    for (int i = 0; i < n; i++) tri(&b, c, first + (i + 1) % n, first + i);
  }
  /* the dome: a slightly raised profile, glazed tiles */
  float prof[17][2];
  for (int i = 0; i <= 16; i++) {
    float a = (PI * 0.5f) * (float)i / 16.0f;
    prof[i][0] = 0.300f * cosf(a), prof[i][1] = 0.092f + 0.262f * powf(sinf(a), 0.92f);
  }
  lathe(&b, (const float(*)[2])prof, 17, 40, 0, 0, dome_col, NULL);
  /* eight ribs from the ring to the crown, a lighter glaze, standing a hair proud */
  const float rib[3] = { 0.30f, 0.48f, 0.80f };
  for (int k = 0; k < 8; k++) {
    float a = 2 * PI * (float)k / 8.0f, ca = cosf(a), sa = sinf(a), w = 0.010f;
    for (int i = 0; i < 14; i++) {
      float r0 = prof[i][0] + 0.004f, r1 = prof[i + 1][0] + 0.004f, w0 = w * (1 - (float)i / 16.0f), w1 = w * (1 - (float)(i + 1) / 16.0f);
      float p0[3] = { r0 * ca - w0 * sa, prof[i][1], r0 * sa + w0 * ca }, p1[3] = { r0 * ca + w0 * sa, prof[i][1], r0 * sa - w0 * ca };
      float p2[3] = { r1 * ca + w1 * sa, prof[i + 1][1], r1 * sa - w1 * ca }, p3[3] = { r1 * ca - w1 * sa, prof[i + 1][1], r1 * sa + w1 * ca };
      quad(&b, p0, p1, p2, p3, rib);
    }
  }
  /* the lantern: a little collar, a ball and a point */
  const float fin[][2] = { { 0.0f, 0.345f }, { 0.040f, 0.350f }, { 0.040f, 0.366f }, { 0.026f, 0.372f }, { 0.024f, 0.392f },
                           { 0.034f, 0.402f }, { 0.036f, 0.414f }, { 0.030f, 0.426f }, { 0.012f, 0.434f }, { 0.006f, 0.462f }, { 0.0f, 0.470f } };
  lathe(&b, fin, (int)(sizeof fin / sizeof fin[0]), 14, 0, 0, lathe_flat, WASH);
  return finish(&b);
}

/* ── builders ─────────────────────────────────────────────────────────── */

typedef struct { float body[3]; } bcol;
static const float SKIN[3] = { 0.78f, 0.58f, 0.44f }, STRAW[3] = { 0.86f, 0.74f, 0.46f }, SASH[3] = { 0.95f, 0.93f, 0.86f };
static void builder_col(float y, float r, float a, float out[3], const void *u) {
  (void)r;
  const bcol *c = u;
  float fold = 1 + 0.045f * sinf(a * 9 + y * 6); /* the robe's folds */
  if (y < 0.075f) { /* the base: the body colour, darker */
    scale3(out, c->body, 0.62f);
  } else if (y > 0.256f && y < 0.294f) { /* a sash */
    scale3(out, SASH, 0.96f + 0.04f * sinf(a * 14));
  } else if (y >= 0.294f && y < 0.312f) { /* a leather belt under it */
    out[0] = 0.36f, out[1] = 0.24f, out[2] = 0.15f;
  } else if (y < 0.50f) {
    float t = (0.9f + 0.1f * (y / 0.5f)) * fold;
    scale3(out, c->body, t);
  } else if (y < 0.655f) { /* the face */
    scale3(out, SKIN, 1);
  } else if (y > 0.670f && y < 0.690f && r < 0.09f) { /* the hat's band, in the side's colour */
    scale3(out, c->body, 1);
  } else { /* a straw hat, its weave in rings */
    scale3(out, STRAW, 0.93f + 0.07f * sinf(r * 260));
  }
}

t3_geometry *art_builder_geometry(const float rgb[3]) {
  mb b = { 0 };
  bcol c = { { rgb[0], rgb[1], rgb[2] } };
  const float body[][2] = {
    { 0.0f, 0.0f }, { 0.200f, 0.0f }, { 0.212f, 0.012f }, { 0.215f, 0.030f }, { 0.205f, 0.06f }, { 0.17f, 0.074f }, { 0.165f, 0.08f },
    { 0.150f, 0.16f }, { 0.130f, 0.255f }, { 0.132f, 0.258f }, { 0.135f, 0.27f }, { 0.132f, 0.292f }, { 0.130f, 0.296f }, { 0.124f, 0.308f },
    { 0.121f, 0.314f }, { 0.115f, 0.38f }, { 0.122f, 0.44f },
    { 0.110f, 0.475f }, { 0.080f, 0.495f }, { 0.050f, 0.505f }, { 0.045f, 0.515f },
  };
  lathe(&b, body, (int)(sizeof body / sizeof body[0]), 32, 0, 0, builder_col, &c);
  /* the head */
  float head[13][2];
  for (int i = 0; i <= 12; i++) {
    float a = -PI * 0.5f + PI * (float)i / 12.0f;
    head[i][0] = 0.078f * cosf(a), head[i][1] = 0.585f + 0.078f * sinf(a);
  }
  lathe(&b, (const float(*)[2])head, 13, 22, 0, 0, builder_col, &c);
  /* a wide sun hat: brim, a band and the crown */
  const float hat[][2] = { { 0.0f, 0.646f }, { 0.150f, 0.650f }, { 0.160f, 0.656f }, { 0.157f, 0.664f }, { 0.087f, 0.669f }, { 0.085f, 0.672f },
                           { 0.082f, 0.681f }, { 0.080f, 0.689f }, { 0.0795f, 0.692f }, { 0.074f, 0.716f }, { 0.050f, 0.732f }, { 0.0f, 0.735f } };
  lathe(&b, hat, (int)(sizeof hat / sizeof hat[0]), 32, 0, 0, builder_col, &c);
  /* the arms: sleeves in the robe's colour from the shoulders, bent at the elbow, hands forward */
  float sleeve[3];
  scale3(sleeve, rgb, 0.92f);
  for (int sd = -1; sd <= 1; sd += 2) {
    float fx = (float)sd;
    const float arm[4][3] = { { fx * 0.100f, 0.468f, 0.0f }, { fx * 0.135f, 0.400f, 0.010f }, { fx * 0.140f, 0.330f, 0.030f }, { fx * 0.105f, 0.300f, 0.095f } };
    const float rad[4] = { 0.034f, 0.032f, 0.030f, 0.026f };
    tube(&b, arm, rad, 4, 10, sleeve, 80 + sd);
    blobc hand = { { SKIN[0], SKIN[1], SKIN[2] }, { SKIN[0] * 0.8f, SKIN[1] * 0.8f, SKIN[2] * 0.8f }, { 0 }, 0, 83 };
    blob(&b, fx * 0.098f, 0.297f, 0.118f, 0.024f, 0.022f, 0.024f, 8, 6, 0, &hand);
  }
  /* a mallet in the right hand: a wooden handle and a stone-dressing head */
  {
    const float wood[3] = { 0.52f, 0.36f, 0.22f }, head_c[3] = { 0.42f, 0.34f, 0.27f };
    const float hp[2][3] = { { 0.098f, 0.24f, 0.122f }, { 0.098f, 0.39f, 0.150f } };
    const float hr[2] = { 0.009f, 0.009f };
    tube(&b, hp, hr, 2, 8, wood, 85);
    box(&b, 0.060f, 0.385f, 0.130f, 0.136f, 0.418f, 0.170f, head_c);
  }
  return finish(&b);
}

/* ── the terrace ──────────────────────────────────────────────────────── */

static void flag_col(float x, float y, float z, float out[3], const void *u) {
  (void)u, (void)y;
  int cx = (int)floorf(x + 2.5f), cz = (int)floorf(z + 2.5f);
  float tone = hash3(cx, cz, 5) * 0.06f;
  float n = fbm(x * 3.1f, z * 3.1f, 21) * 0.08f;
  float v = 0.50f + tone + n; /* warm terracotta flags, deep enough that the white towers and the pale pieces stand off them at 3:1 */
  out[0] = v * 1.0f, out[1] = v * 0.72f, out[2] = v * 0.52f;
}

static const float COPE[3] = { 0.86f, 0.82f, 0.74f }; /* light limestone coping round the flags */
static void ashlar_col(float x, float y, float z, float out[3], const void *u) {
  (void)u;
  /* coursed limestone blocks: each block its own tone, a weathered surface */
  float along = fabsf(x) > fabsf(z) ? z : x;
  int course = (int)floorf((y + 0.5f) / 0.12f);
  int blk = (int)floorf((along + 2.78f - (float)(course & 1) * 0.22f) / 0.44f);
  float t = 0.88f + 0.12f * hash3(blk, course, 37) + 0.06f * (fbm(along * 5, y * 8, 39) - 0.5f);
  float foot = 1 - smooth(-0.42f, -0.25f, y);
  out[0] = 0.84f * t * (1 - 0.12f * foot), out[1] = 0.78f * t * (1 - 0.14f * foot), out[2] = 0.67f * t * (1 - 0.16f * foot);
}
t3_geometry *art_terrace_geometry(void) {
  mb b = { 0 };
  /* the flags: 25 slightly raised slabs, their edges eased, with a gap of mortar between */
  const float g = 0.025f, ease = 0.014f;
  for (int r = 0; r < 5; r++)
    for (int q = 0; q < 5; q++) {
      float x0 = -2.5f + (float)q + g, x1 = x0 + 1 - 2 * g, z0 = -2.5f + (float)r + g, z1 = z0 + 1 - 2 * g;
      float o[3] = { x0 + ease, 0, z1 - ease }, u[3] = { x1 - x0 - 2 * ease, 0, 0 }, v[3] = { 0, 0, z0 - z1 + 2 * ease };
      grid(&b, o, u, v, 4, 4, flag_col, NULL);
      float col[3], y0 = -0.03f, ye = -0.008f;
      flag_col(x0, 0, z0, col, NULL);
      float ec[3];
      scale3(ec, col, 0.93f);
      scale3(col, col, 0.85f);
      /* the eased edge (a bevel) and the sides */
      float a[3] = { x0, ye, z1 }, bb[3] = { x1, ye, z1 }, c[3] = { x1 - ease, 0, z1 - ease }, d[3] = { x0 + ease, 0, z1 - ease };
      quad(&b, a, bb, c, d, ec);
      float a2[3] = { x1, ye, z0 }, b2[3] = { x0, ye, z0 }, c2[3] = { x0 + ease, 0, z0 + ease }, d2[3] = { x1 - ease, 0, z0 + ease };
      quad(&b, a2, b2, c2, d2, ec);
      float a3[3] = { x1, ye, z1 }, b3[3] = { x1, ye, z0 }, c3[3] = { x1 - ease, 0, z0 + ease }, d3[3] = { x1 - ease, 0, z1 - ease };
      quad(&b, a3, b3, c3, d3, ec);
      float a4[3] = { x0, ye, z0 }, b4[3] = { x0, ye, z1 }, c4[3] = { x0 + ease, 0, z1 - ease }, d4[3] = { x0 + ease, 0, z0 + ease };
      quad(&b, a4, b4, c4, d4, ec);
      box_b(&b, x0, y0, z0, x1, ye, z1, col, false);
    }
  /* the mortar bed */
  const float mortar[3] = { 0.86f, 0.82f, 0.74f };
  {
    float o[3] = { -2.5f, -0.03f, 2.5f }, u[3] = { 5, 0, 0 }, v[3] = { 0, 0, -5 };
    grid(&b, o, u, v, 1, 1, flat, mortar);
  }
  const float R0 = 2.5f, R1 = 2.78f, top = 0.06f;
  /* the coping: blocks of light limestone round the flags, each its own tone, with their joints */
  for (int f = 0; f < 4; f++) {
    const int NB = 8;
    float len = 2 * R1 / (float)NB;
    for (int k = 0; k < NB; k++) {
      float a0 = -R1 + len * (float)k + 0.006f, a1 = a0 + len - 0.012f, cc[3];
      scale3(cc, COPE, 0.92f + 0.10f * hash3(k, f, 91));
      if (f < 2) {
        float z0 = f == 0 ? R0 : -R1, z1 = f == 0 ? R1 : -R0;
        box_b(&b, a0, -0.03f, z0, a1, top, z1, cc, false);
      } else {
        /* the sides run between the front and back runs */
        float b0 = -R0 + (2 * R0 / (float)NB) * (float)k + 0.006f, b1 = b0 + 2 * R0 / (float)NB - 0.012f;
        float x0 = f == 2 ? R0 : -R1, x1 = f == 2 ? R1 : -R0;
        box_b(&b, x0, -0.03f, b0, x1, top, b1, cc, false);
      }
    }
    /* the joints' mortar, a little below the coping's top */
    float o[3], u[3], v[3];
    switch (f) {
    case 0: o[0] = -R1, o[2] = R1, u[0] = 2 * R1, u[2] = 0, v[0] = 0, v[2] = -(R1 - R0); break;
    case 1: o[0] = R1, o[2] = -R1, u[0] = -2 * R1, u[2] = 0, v[0] = 0, v[2] = R1 - R0; break;
    case 2: o[0] = R1, o[2] = R1, u[0] = 0, u[2] = -2 * R1, v[0] = -(R1 - R0), v[2] = 0; break;
    default: o[0] = -R1, o[2] = -R1, u[0] = 0, u[2] = 2 * R1, v[0] = R1 - R0, v[2] = 0; break;
    }
    o[1] = top - 0.012f, u[1] = v[1] = 0;
    float jm[3];
    scale3(jm, COPE, 0.72f);
    grid(&b, o, u, v, 1, 1, flat, jm);
    /* the outer wall down past the plinth's foot: coursed ashlar */
    float oo[3] = { o[0], -0.62f, o[2] }, vv[3] = { 0, 0.59f, 0 };
    grid(&b, oo, u, vv, 40, 10, ashlar_col, NULL);
  }
  /* the outer wall's joints: course lines and staggered block joints, a hair proud */
  const float joint[3] = { 0.55f, 0.50f, 0.43f };
  for (int f = 0; f < 4; f++) {
    float d = R1 + 0.0015f;
    for (int c = 0; c < 5; c++) {
      float y = -0.5f + 0.12f * (float)c;
      if (y > -0.03f) break;
      if (y > -0.62f) face_rect(&b, f, d, -R1, R1, y - 0.004f, y + 0.004f, joint);
      float y0 = fmaxf(y, -0.62f), y1 = fminf(y + 0.12f, -0.03f);
      for (float a = -R1 + 0.22f * (float)(c & 1); a < R1; a += 0.44f) {
        if (a <= -R1 + 0.02f) continue;
        face_rect(&b, f, d, a - 0.004f, a + 0.004f, y0, y1, joint);
      }
    }
  }
  return finish(&b);
}

/* ── the island ───────────────────────────────────────────────────────── */

#define SEA_Y (-2.2f)
/* the hill's height at (x, z): a flat top under the terrace falling to the sea, with noise */
static float hill_y(float x, float z) {
  float r = hypotf(x * 0.92f, z * 1.05f + 1.2f);
  float n = fbm(x * 0.35f + 5, z * 0.35f + 9, 41);
  float edge = 4.2f + 1.2f * n, shore = 8.6f + 2.4f * n;
  if (r < edge) return -0.30f + 0.05f * (n - 0.5f);
  float t = (r - edge) / (shore - edge);
  if (t > 1.3f) return SEA_Y - 1.5f;
  float fall = t < 1 ? (1 - cosf(t * PI)) * 0.5f : 1 + (t - 1) * 1.5f;
  return -0.30f + (SEA_Y - 0.4f + 0.30f) * fall + 0.35f * (fbm(x * 0.9f, z * 0.9f, 43) - 0.5f) * (1 - fabsf(t - 0.5f));
}

/* the paths: pale beaten earth from the terrace's corners down the hill (polylines in x z) */
static const float PATH_A[][2] = { { -2.9f, 2.4f }, { -3.6f, 3.0f }, { -4.6f, 3.3f }, { -5.6f, 3.9f }, { -6.4f, 4.9f }, { -7.0f, 6.2f }, { -7.6f, 7.4f } };
static const float PATH_B[][2] = { { 2.9f, -2.6f }, { 3.4f, -3.2f }, { 3.5f, -4.0f }, { 3.0f, -4.9f }, { 2.3f, -5.6f }, { 1.4f, -6.2f } };
static const float PATH_C[][2] = { { 2.9f, 2.5f }, { 3.7f, 2.9f }, { 4.6f, 2.8f }, { 5.5f, 3.3f }, { 6.2f, 4.2f } };
static float seg_dist(float x, float z, const float a[2], const float b[2]) {
  float dx = b[0] - a[0], dz = b[1] - a[1], t = clampf(((x - a[0]) * dx + (z - a[1]) * dz) / (dx * dx + dz * dz), 0, 1);
  return hypotf(x - a[0] - dx * t, z - a[1] - dz * t);
}
static float path_dist(float x, float z) {
  float d = 99;
  for (int i = 0; i + 1 < (int)(sizeof PATH_A / sizeof PATH_A[0]); i++) d = fminf(d, seg_dist(x, z, PATH_A[i], PATH_A[i + 1]));
  for (int i = 0; i + 1 < (int)(sizeof PATH_B / sizeof PATH_B[0]); i++) d = fminf(d, seg_dist(x, z, PATH_B[i], PATH_B[i + 1]));
  for (int i = 0; i + 1 < (int)(sizeof PATH_C / sizeof PATH_C[0]); i++) d = fminf(d, seg_dist(x, z, PATH_C[i], PATH_C[i + 1]));
  return d;
}

static void hill_col(float x, float y, float z, float out[3], const void *u) {
  (void)u;
  float n = fbm(x * 0.8f, z * 0.8f, 47), fine = fbm(x * 4.5f, z * 4.5f, 48);
  /* dry golden grass, green in the hollows, bare rock where it is steep, sand and wet sand at the sea */
  float dry[3] = { 0.66f + 0.08f * n, 0.58f + 0.06f * n, 0.30f + 0.04f * fine }, green[3] = { 0.34f, 0.50f + 0.08f * n, 0.22f };
  float rock[3] = { 0.62f + 0.1f * n, 0.56f + 0.08f * n, 0.48f + 0.06f * n }, sand[3] = { 0.90f, 0.82f, 0.64f }, wet[3] = { 0.58f, 0.50f, 0.38f };
  float earth[3] = { 0.74f, 0.64f, 0.48f };
  float g = fbm(x * 0.5f + 3, z * 0.5f, 49);
  float top[3];
  mix3(top, dry, green, g > 0.55f ? 0.85f : g / 0.55f * 0.45f);
  scale3(top, top, 0.92f + 0.14f * fine);
  /* the slope: steep ground shows rock */
  float e = 0.12f, sx = (hill_y(x + e, z) - hill_y(x - e, z)) / (2 * e), sz = (hill_y(x, z + e) - hill_y(x, z - e)) / (2 * e);
  float steep = smooth(0.45f, 0.95f, hypotf(sx, sz) + 0.3f * (fine - 0.5f));
  float t = (y + 0.30f) / (SEA_Y + 0.30f); /* 0 at the top, 1 at the sea */
  float c[3];
  if (t < 0.80f) {
    mix3(c, top, rock, clampf(steep * 0.85f + smooth(0.45f, 0.80f, t) * 0.6f, 0, 1));
  } else if (y > SEA_Y + 0.12f) {
    float rc[3];
    mix3(rc, top, rock, clampf(steep * 0.85f + 0.6f, 0, 1));
    mix3(c, rc, sand, smooth(0.80f, 0.92f, t));
  } else {
    mix3(c, sand, wet, smooth(SEA_Y + 0.12f, SEA_Y - 0.02f, y));
  }
  /* the paths, a little ragged at their edges */
  float pd = path_dist(x, z) + 0.12f * (fine - 0.5f);
  if (pd < 0.36f) mix3(c, c, earth, (1 - smooth(0.20f, 0.36f, pd)) * (t < 0.85f ? 1 : 0));
  out[0] = c[0], out[1] = c[1], out[2] = c[2];
}

static const float HOUSES[][5] = {
  /* x, z, half width, half depth, height */
  { -5.6f, -4.4f, 0.55f, 0.45f, 0.75f }, { -4.5f, -5.4f, 0.45f, 0.5f, 0.6f }, { -6.4f, -5.9f, 0.6f, 0.5f, 0.9f },
  { -3.2f, -6.2f, 0.5f, 0.45f, 0.7f }, { 4.6f, -4.6f, 0.5f, 0.55f, 0.8f }, { 5.8f, -5.6f, 0.55f, 0.45f, 0.65f },
  { 3.6f, -5.9f, 0.45f, 0.45f, 0.6f }, { 6.6f, -4.0f, 0.4f, 0.5f, 0.7f }, { -1.6f, -6.8f, 0.55f, 0.45f, 0.65f },
  { 1.4f, -7.0f, 0.5f, 0.5f, 0.75f }, { -7.2f, -3.2f, 0.45f, 0.45f, 0.6f }, { 7.4f, -6.6f, 0.5f, 0.45f, 0.7f },
  { -5.0f, -7.4f, 0.5f, 0.5f, 0.7f }, { 5.0f, -7.6f, 0.55f, 0.5f, 0.65f },
};
#define NHOUSES ((int)(sizeof HOUSES / sizeof HOUSES[0]))

/* hand-placed: the trees that frame the terrace, the builder's supplies by it; the rest scattered by a seeded rule */
static const art_prop PLACED[] = {
  /* cypresses in pairs by the village and the far corners */
  { ART_CYPRESS, -4.0f, -3.4f, 0.0f, 1.00f }, { ART_CYPRESS, -3.6f, -3.95f, 1.0f, 0.82f }, { ART_CYPRESS, 4.1f, -3.3f, 2.0f, 1.05f },
  { ART_CYPRESS, 4.55f, -2.85f, 0.5f, 0.86f }, { ART_CYPRESS, 6.2f, -2.4f, 1.3f, 0.92f }, { ART_CYPRESS, -6.6f, -1.6f, 2.2f, 0.95f },
  { ART_CYPRESS, 2.6f, -6.4f, 0.4f, 0.85f }, { ART_CYPRESS, -2.6f, -5.6f, 1.7f, 0.80f }, { ART_CYPRESS, -7.6f, 1.4f, 0.9f, 0.9f },
  /* olives on the terraces and the hilltop */
  { ART_OLIVE, -4.8f, -1.4f, 0.3f, 1.05f }, { ART_OLIVE, 5.0f, -1.0f, 1.9f, 1.00f }, { ART_OLIVE, -6.0f, 1.4f, 4.0f, 0.95f },
  { ART_OLIVE, 6.3f, 1.6f, 2.6f, 1.05f }, { ART_OLIVE, 3.9f, 4.6f, 0.8f, 0.92f }, { ART_OLIVE, -4.2f, 4.9f, 5.1f, 1.00f },
  { ART_OLIVE, -7.4f, 3.6f, 1.2f, 0.90f }, { ART_OLIVE, 7.6f, 3.9f, 3.3f, 0.95f }, { ART_OLIVE, -5.4f, 6.6f, 2.2f, 0.88f },
  { ART_OLIVE, 5.8f, 6.2f, 0.2f, 0.92f },
  /* umbrella pines: one on each shoulder of the hill */
  { ART_PINE, -6.9f, -0.2f, 0.9f, 1.10f }, { ART_PINE, 7.2f, 0.4f, 3.6f, 1.15f }, { ART_PINE, 1.9f, -7.9f, 2.0f, 1.0f },
  /* the builder's yard: stone ready to raise, jars of water and lime */
  { ART_BLOCKS, -3.75f, 1.2f, 0.25f, 0.8f }, { ART_JARS, -3.6f, -0.35f, 1.4f, 0.72f }, { ART_BLOCKS, 3.8f, -1.6f, -0.35f, 0.75f },
  { ART_JARS, 3.75f, 0.9f, 3.4f, 0.68f },
};
#define NPLACED ((int)(sizeof PLACED / sizeof PLACED[0]))

/* the terrace walls: arcs round the hill's middle (0, HILL_CZ) with radii rx rz, from angle a0 to a1 (in turns of pi:
 * 0 is +x, 0.5 is +z, toward the camera), a height over the ground */
#define HILL_CZ (-1.14f)
static const float WALLS[][5] = {
  { 5.6f, 5.1f, 0.10f, 0.36f, 0.24f }, { 5.6f, 5.1f, 0.64f, 0.92f, 0.24f }, { 6.6f, 6.0f, -0.12f, 0.30f, 0.26f },
  { 6.6f, 6.0f, 0.70f, 1.10f, 0.26f }, { 7.5f, 6.9f, 0.05f, 0.40f, 0.22f },  { 7.5f, 6.9f, 0.60f, 0.98f, 0.22f },
};
#define NWALLS ((int)(sizeof WALLS / sizeof WALLS[0]))
static void wall_pt(int w, float t, float o[2]) {
  float a = (WALLS[w][2] + (WALLS[w][3] - WALLS[w][2]) * t) * PI, wob = 0.12f * (vnoise(t * 9, (float)w, 107) - 0.5f);
  o[0] = (WALLS[w][0] + wob) * cosf(a), o[1] = (WALLS[w][1] + wob) * sinf(a) + HILL_CZ;
}
static float wall_dist(float x, float z) {
  float d = 99;
  for (int w = 0; w < NWALLS; w++)
    for (int i = 0; i <= 60; i++) {
      float p[2];
      wall_pt(w, (float)i / 60.0f, p);
      d = fminf(d, hypotf(x - p[0], z - p[1]));
    }
  return d;
}
/* whether a hand-placed tree stands within r of (x, z) */
static bool near_tree(float x, float z, float r) {
  for (int i = 0; i < NPLACED; i++)
    if ((PLACED[i].kind == ART_OLIVE || PLACED[i].kind == ART_PINE || PLACED[i].kind == ART_CYPRESS) && hypotf(x - PLACED[i].x, z - PLACED[i].z) < r) return true;
  return false;
}

/* the island's polar grid: rings out to RMAX round (0, ISLE_CZ), its vertices on hill_y */
#define ISLE_RINGS 72
#define ISLE_SEG 176
#define ISLE_RMAX 20.0f
#define ISLE_CZ (-1.0f)
static float ring_r(int i) { return ISLE_RMAX * powf((float)i / (float)ISLE_RINGS, 1.3f); }
static void isle_v(int i, int k, float o[3]) {
  float r = ring_r(i), a = 2 * PI * (float)k / (float)ISLE_SEG;
  o[0] = r * cosf(a), o[2] = r * sinf(a) + ISLE_CZ, o[1] = hill_y(o[0], o[2]);
}
/* the drawn surface's height: the triangle of the grid under (x, z), split as art_island_geometry splits each cell */
float art_ground_y(float x, float z) {
  float dz = z - ISLE_CZ, r = hypotf(x, dz);
  if (r >= ISLE_RMAX) return hill_y(x, z);
  float a = atan2f(dz, x);
  if (a < 0) a += 2 * PI;
  int k0 = (int)floorf(a / (2 * PI) * (float)ISLE_SEG);
  int i0 = (int)floorf(powf(r / ISLE_RMAX, 1 / 1.3f) * (float)ISLE_RINGS);
  float best_y = hill_y(x, z), best_err = 1e9f;
  for (int di = -1; di <= 1; di++)
    for (int dk = -1; dk <= 1; dk++) {
      int i = i0 + di, k = ((k0 + dk) % ISLE_SEG + ISLE_SEG) % ISLE_SEG;
      if (i < 0 || i >= ISLE_RINGS) continue;
      float A[3], B[3], C[3], D[3];
      isle_v(i, k, A), isle_v(i, k + 1, B), isle_v(i + 1, k, C), isle_v(i + 1, k + 1, D);
      const float *tris[2][3] = { { A, B, D }, { A, D, C } };
      for (int t = 0; t < 2; t++) {
        const float *p = tris[t][0], *q = tris[t][1], *s = tris[t][2];
        float det = (q[0] - p[0]) * (s[2] - p[2]) - (s[0] - p[0]) * (q[2] - p[2]);
        if (fabsf(det) < 1e-9f) continue;
        float l1 = ((x - p[0]) * (s[2] - p[2]) - (s[0] - p[0]) * (z - p[2])) / det;
        float l2 = ((q[0] - p[0]) * (z - p[2]) - (x - p[0]) * (q[2] - p[2])) / det;
        float l0 = 1 - l1 - l2;
        float err = fmaxf(0, -fminf(l0, fminf(l1, l2)));
        if (err < best_err) best_err = err, best_y = p[1] * l0 + q[1] * l1 + s[1] * l2;
      }
    }
  return best_y;
}
/* the lowest and highest drawn ground in a circle */
static void ground_range(float x, float z, float rad, float *lo, float *hi) {
  float mn = art_ground_y(x, z), mx = mn;
  for (int k = 0; k < 24; k++) {
    float a = 2 * PI * (float)k / 24.0f;
    for (int ring = 1; ring <= 2; ring++) {
      float rr = rad * (float)ring * 0.5f, y = art_ground_y(x + rr * cosf(a), z + rr * sinf(a));
      mn = fminf(mn, y), mx = fmaxf(mx, y);
    }
  }
  *lo = mn, *hi = mx;
}

/* a flat stone set into the ground: its top a little proud of the ground at each corner, its sides sunk */
static void ground_slab(mb *b, float x, float z, float hx, float hz, float yaw, const float col[3]) {
  float c = cosf(yaw), s = sinf(yaw), top[4][3], bot[4][3], lo = 1e9f;
  static const float SX[4] = { -1, 1, 1, -1 }, SZ[4] = { 1, 1, -1, -1 };
  for (int k = 0; k < 4; k++) {
    float lx = SX[k] * hx, lz = SZ[k] * hz;
    top[k][0] = bot[k][0] = x + lx * c + lz * s, top[k][2] = bot[k][2] = z - lx * s + lz * c;
    top[k][1] = art_ground_y(top[k][0], top[k][2]) + 0.010f;
    lo = fminf(lo, top[k][1]);
  }
  for (int k = 0; k < 4; k++) bot[k][1] = lo - 0.06f;
  float side[3];
  scale3(side, col, 0.8f);
  quad(b, top[0], top[1], top[2], top[3], col);
  for (int k = 0; k < 4; k++) {
    int j = (k + 1) % 4;
    quad(b, bot[k], bot[j], top[j], top[k], side);
  }
}

/* a dry-stone wall along a polyline in x z: courses of rough stones, each its own size and tone, staggered, battered
 * (narrower as they rise), the lowest course sunk into the ground under it */
static void dry_wall(mb *b, const float (*pts)[2], int n, float height, float thick, int seed) {
  const float stone[3] = { 0.60f, 0.55f, 0.47f }, ochre[3] = { 0.66f, 0.56f, 0.40f };
  const int COURSES = 4;
  float ch = height / (float)COURSES;
  int sid = 0;
  for (int i = 0; i + 1 < n; i++) {
    float dx = pts[i + 1][0] - pts[i][0], dz = pts[i + 1][1] - pts[i][1], len = hypotf(dx, dz), yaw = atan2f(-dz, dx);
    for (int c = 0; c < COURSES; c++) {
      float t = (c & 1) ? -0.5f : 0;
      while (t < len / 0.22f) {
        sid++;
        float sl = 0.17f + 0.09f * hash3(sid, c, seed);
        float t0 = fmaxf(t * 0.22f, 0), t1 = fminf(t * 0.22f + sl, len);
        t += sl / 0.22f;
        if (t1 - t0 < 0.05f) continue;
        float mx = pts[i][0] + dx * (t0 + t1) * 0.5f / len, mz = pts[i][1] + dz * (t0 + t1) * 0.5f / len;
        float lo, hi;
        ground_range(mx, mz, fmaxf(thick, t1 - t0) * 0.6f, &lo, &hi);
        /* the first course from under the lowest ground to a course over the highest, the rest stacked on it */
        float y0 = c == 0 ? lo - 0.06f : hi + ch * (float)c, y1 = hi + ch * (float)c + ch * (0.85f + 0.2f * hash3(sid, 3, seed));
        float col[3];
        mix3(col, stone, ochre, hash3(sid, 4, seed) > 0.8f ? 0.7f : 0.1f);
        scale3(col, col, (0.72f + 0.38f * hash3(sid, 5, seed)) * (c == COURSES - 1 ? 0.92f : 1));
        float half_t = thick * 0.5f * (1 - 0.10f * (float)c) + 0.01f * (hash3(sid, 6, seed) - 0.5f);
        float jit = 0.012f * (hash3(sid, 7, seed) - 0.5f);
        ybox(b, mx - dz / len * jit, mz + dx / len * jit, (t1 - t0) * 0.5f - 0.008f, half_t, y0, y1, yaw + 0.06f * (hash3(sid, 8, seed) - 0.5f), col);
      }
    }
  }
}
/* a terrace wall, broken where a path or a tree crosses it */
static void terrace_wall(mb *b, int w) {
  float pts[64][2];
  int n = 0;
  int steps = (int)clampf(fabsf(WALLS[w][3] - WALLS[w][2]) * PI * WALLS[w][0] / 0.45f, 3, 60);
  for (int i = 0; i <= steps; i++) {
    float p[2];
    wall_pt(w, (float)i / (float)steps, p);
    bool gap = path_dist(p[0], p[1]) < 0.55f || near_tree(p[0], p[1], 0.45f);
    if (!gap) pts[n][0] = p[0], pts[n][1] = p[1], n++;
    if ((gap || i == steps) && n) {
      if (n >= 4) dry_wall(b, (const float(*)[2])pts, n, WALLS[w][4], 0.16f, 101 + w * 7 + i);
      n = 0;
    }
  }
}

t3_geometry *art_island_geometry(void) {
  mb b = { 0 };
  int base = b.nv;
  for (int i = 0; i <= ISLE_RINGS; i++)
    for (int k = 0; k <= ISLE_SEG; k++) {
      float p[3], col[3];
      isle_v(i, k, p);
      hill_col(p[0], p[1], p[2], col, NULL);
      vtx(&b, p[0], p[1], p[2], col);
    }
  for (int i = 0; i < ISLE_RINGS; i++)
    for (int k = 0; k < ISLE_SEG; k++) {
      int a = base + i * (ISLE_SEG + 1) + k, c = a + ISLE_SEG + 1;
      tri(&b, a, a + 1, c + 1);
      tri(&b, a, c + 1, c);
    }
  /* the terrace walls on the slopes: dry stone holding the hillside in steps (the sides and the front corners) */
  for (int w = 0; w < NWALLS; w++) terrace_wall(&b, w);
  /* far islands on the horizon: low hazy humps */
  static const float FAR[5][4] = { { -38, -70, 16, 4.5f }, { 22, -82, 22, 6.0f }, { 60, -60, 12, 3.0f }, { -75, -48, 14, 3.5f }, { 85, -95, 18, 5.0f } };
  for (int f = 0; f < 5; f++) {
    int fb = b.nv;
    const int FR = 8, FS = 40;
    for (int i = 0; i <= FR; i++)
      for (int k = 0; k <= FS; k++) {
        float t = (float)i / (float)FR, a = 2 * PI * (float)k / (float)FS;
        float rr = FAR[f][2] * t * (0.85f + 0.3f * vnoise(cosf(a) * 2 + (float)f, sinf(a) * 2, 51));
        float x = FAR[f][0] + rr * cosf(a) * 1.6f, z = FAR[f][1] + rr * sinf(a) * 0.7f;
        float y = SEA_Y - 0.5f + FAR[f][3] * (1 - t * t) * (0.8f + 0.4f * vnoise(x * 0.2f, z * 0.2f, 53));
        float col[3] = { 0.52f + 0.1f * t, 0.60f + 0.06f * t, 0.66f + 0.04f * t };
        vtx(&b, x, y, z, col);
      }
    for (int i = 0; i < FR; i++)
      for (int k = 0; k < FS; k++) {
        int a = fb + i * (FS + 1) + k, c = a + FS + 1;
        tri(&b, a, a + 1, c + 1);
        tri(&b, a, c + 1, c);
      }
  }
  return finish(&b);
}

/* whether (x, z) is clear for scatter: off the terrace and the plates in front of it, off the village */
static bool clear_ground(float x, float z, float pad) {
  if (fabsf(x) < 3.05f + pad && fabsf(z) < 3.05f + pad) return false;
  if (fabsf(x) < 1.7f + pad && z > 2.5f && z < 4.3f + pad) return false;
  for (int i = 0; i < NHOUSES; i++) /* the village */
    if (fabsf(x - HOUSES[i][0]) < HOUSES[i][2] + 0.25f + pad && fabsf(z - HOUSES[i][1]) < HOUSES[i][3] + 0.25f + pad) return false;
  if (wall_dist(x, z) < 0.14f + pad) return false;
  return true;
}

/* grass tufts, little flowers and path stones on the hilltop and its slopes */
t3_geometry *art_scatter_geometry(void) {
  mb b = { 0 };
  const float FLOWERS[3][3] = { { 0.95f, 0.86f, 0.30f }, { 0.94f, 0.93f, 0.88f }, { 0.72f, 0.42f, 0.66f } };
  for (int i = 0; i < 1000; i++) {
    float a = 2 * PI * hash3(i, 1, 201), r = 3.0f + 6.5f * sqrtf(hash3(i, 2, 201));
    float x = r * cosf(a) * 1.05f, z = r * sinf(a) * 0.95f - 0.6f;
    if (!clear_ground(x, z, 0.05f)) continue;
    float gy = art_ground_y(x, z);
    if (gy < SEA_Y + 0.35f || path_dist(x, z) < 0.28f) continue;
    float lush = fbm(x * 0.5f + 3, z * 0.5f, 49);
    const float dry[3] = { 0.72f, 0.62f, 0.32f }, green[3] = { 0.36f, 0.52f, 0.22f };
    float col[3];
    mix3(col, dry, green, clampf(lush * 1.3f - 0.2f, 0, 1));
    scale3(col, col, 0.85f + 0.3f * hash3(i, 3, 201));
    /* a tuft: five blades from one root, leaning out */
    int blades = 5;
    float hgt = 0.10f + 0.10f * hash3(i, 4, 201);
    for (int k = 0; k < blades; k++) {
      float ba = 2 * PI * ((float)k + hash3(i, k, 202)) / (float)blades, lean = 0.04f + 0.04f * hash3(i, k, 203);
      float bx = cosf(ba), bz = sinf(ba), w = 0.012f;
      float p0[3] = { x - bz * w, gy - 0.02f, z + bx * w }, p1[3] = { x + bz * w, gy - 0.02f, z - bx * w };
      float tip[3] = { x + bx * lean, gy + hgt * (0.75f + 0.5f * hash3(i, k, 204)), z + bz * lean };
      float dark[3];
      scale3(dark, col, 0.85f);
      int i0 = vtx(&b, p0[0], p0[1], p0[2], dark), i1 = vtx(&b, p1[0], p1[1], p1[2], dark), i2 = vtx(&b, tip[0], tip[1], tip[2], col);
      tri(&b, i0, i1, i2);
      tri(&b, i0, i2, i1);
    }
    /* now and then a flower head over the tuft */
    if (hash3(i, 5, 201) > 0.86f) {
      const float *fc = FLOWERS[(int)(hash3(i, 6, 201) * 2.99f)];
      float fy = gy + hgt + 0.02f, fr = 0.018f;
      int c = vtx(&b, x, fy + 0.004f, z, fc);
      for (int k = 0; k < 5; k++) {
        float a0 = 2 * PI * (float)k / 5.0f, a1 = 2 * PI * (float)(k + 1) / 5.0f;
        int p = vtx(&b, x + fr * cosf(a0), fy, z + fr * sinf(a0), fc), q = vtx(&b, x + fr * cosf(a1), fy, z + fr * sinf(a1), fc);
        tri(&b, c, q, p);
        tri(&b, c, p, q);
      }
      /* its stem down into the tuft */
      const float stem[3] = { 0.30f, 0.42f, 0.20f };
      int s0 = vtx(&b, x - 0.003f, gy, z, stem), s1 = vtx(&b, x + 0.003f, gy, z, stem), s2 = vtx(&b, x, fy, z, stem);
      tri(&b, s0, s1, s2);
      tri(&b, s0, s2, s1);
    }
  }
  /* stepping stones along the paths: flat pale slabs set into the earth */
  const float (*paths[3])[2] = { PATH_A, PATH_B, PATH_C };
  const int pn[3] = { (int)(sizeof PATH_A / sizeof PATH_A[0]), (int)(sizeof PATH_B / sizeof PATH_B[0]), (int)(sizeof PATH_C / sizeof PATH_C[0]) };
  int sid = 0;
  for (int p = 0; p < 3; p++)
    for (int i = 0; i + 1 < pn[p]; i++) {
      float dx = paths[p][i + 1][0] - paths[p][i][0], dz = paths[p][i + 1][1] - paths[p][i][1], len = hypotf(dx, dz);
      for (float t = 0.2f; t < len; t += 0.42f) {
        sid++;
        float x = paths[p][i][0] + dx * t / len + 0.12f * (hash3(sid, 1, 211) - 0.5f), z = paths[p][i][1] + dz * t / len + 0.12f * (hash3(sid, 2, 211) - 0.5f);
        if (!clear_ground(x, z, 0)) continue;
        float c[3] = { 0.60f, 0.56f, 0.49f };
        scale3(c, c, 0.88f + 0.18f * hash3(sid, 3, 211));
        ground_slab(&b, x, z, 0.10f + 0.03f * hash3(sid, 4, 211), 0.08f + 0.02f * hash3(sid, 5, 211), atan2f(dz, dx) + 0.4f * hash3(sid, 6, 211), c);
      }
    }
  /* pebbles on the shore, where the water meets the sand */
  for (int i = 0; i < 360; i++) {
    float a = 2 * PI * hash3(i, 1, 221);
    /* walk out from the hill's middle to the waterline */
    float rlo = 6, rhi = 16, x = 0, z = 0;
    for (int it = 0; it < 18; it++) {
      float rm = (rlo + rhi) * 0.5f;
      x = rm * cosf(a), z = rm * sinf(a) + ISLE_CZ;
      if (art_ground_y(x, z) > SEA_Y) rlo = rm; else rhi = rm;
    }
    float back = 0.9f * hash3(i, 2, 221) - 0.15f;
    x -= back * cosf(a), z -= back * sinf(a);
    float gy = art_ground_y(x, z), s = 0.04f + 0.07f * hash3(i, 3, 221) * hash3(i, 4, 221);
    float c[3] = { 0.78f, 0.74f, 0.68f };
    scale3(c, c, 0.65f + 0.45f * hash3(i, 5, 221));
    blobc pc = { { c[0], c[1], c[2] }, { c[0] * 0.7f, c[1] * 0.7f, c[2] * 0.7f }, { 0 }, 0, 230 + (i & 7) };
    blob(&b, x, gy + s * 0.15f, z, s * 1.3f, s * 0.6f, s, 5, 3, 0.3f, &pc);
  }
  return finish(&b);
}

/* the village: limewashed houses with flat roofs and parapets, stairs, green doors and a few cupolas, down the slope
 * behind the terrace */
t3_geometry *art_village_geometry(void) {
  mb b = { 0 };
  /* a few walls take an ochre or a pale rose wash; most stay white */
  static const float TINTS[3][3] = { { 0.92f, 0.90f, 0.85f }, { 0.90f, 0.78f, 0.58f }, { 0.90f, 0.78f, 0.72f } };
  for (int i = 0; i < NHOUSES; i++) {
    float x = HOUSES[i][0], z = HOUSES[i][1], hw = HOUSES[i][2] * 0.8f, hd = HOUSES[i][3] * 0.8f, hh = HOUSES[i][4] * 0.85f;
    float lo, hi;
    ground_range(x, z, hypotf(hw, hd), &lo, &hi);
    float y0 = lo - 0.10f, y1 = hi + hh;
    const float *tint = TINTS[i % 5 == 2 ? 1 : i % 7 == 4 ? 2 : 0];
    float w = 0.94f + 0.06f * hash3(i, 1, 2), col[3];
    scale3(col, tint, w);
    box_b(&b, x - hw, y0, z - hd, x + hw, y1, z + hd, col, false);
    /* a parapet round the flat roof, a step in from its edge */
    float pc[3];
    scale3(pc, col, 1.02f);
    box_b(&b, x - hw - 0.02f, y1, z - hd - 0.02f, x + hw + 0.02f, y1 + 0.06f, z - hd + 0.04f, pc, false);
    box_b(&b, x - hw - 0.02f, y1, z + hd - 0.04f, x + hw + 0.02f, y1 + 0.06f, z + hd + 0.02f, pc, false);
    box_b(&b, x - hw - 0.02f, y1, z - hd, x - hw + 0.04f, y1 + 0.06f, z + hd, pc, false);
    box_b(&b, x + hw - 0.04f, y1, z - hd, x + hw + 0.02f, y1 + 0.06f, z + hd, pc, false);
    /* a door and a window on the side facing the terrace (+z) */
    float fz = z + hd + 0.004f, gy = hi - 0.02f;
    float dc[3] = { DOOR[0], DOOR[1] + 0.04f * hash3(i, 3, 4), DOOR[2] };
    float sr[4][3] = { { x - 0.12f, gy, fz }, { x + 0.12f, gy, fz }, { x + 0.12f, gy + 0.32f, fz }, { x - 0.12f, gy + 0.32f, fz } };
    quad(&b, sr[0], sr[1], sr[2], sr[3], SURROUND);
    float d0[3] = { x - 0.09f, gy, fz + 0.002f }, d1[3] = { x + 0.09f, gy, fz + 0.002f }, d2[3] = { x + 0.09f, gy + 0.28f, fz + 0.002f }, d3[3] = { x - 0.09f, gy + 0.28f, fz + 0.002f };
    quad(&b, d0, d1, d2, d3, dc);
    if (hw > 0.36f) {
      float wx = x + hw * 0.55f;
      float w0[3] = { wx - 0.07f, y1 - 0.30f, fz + 0.002f }, w1[3] = { wx + 0.07f, y1 - 0.30f, fz + 0.002f };
      float w2[3] = { wx + 0.07f, y1 - 0.14f, fz + 0.002f }, w3[3] = { wx - 0.07f, y1 - 0.14f, fz + 0.002f };
      quad(&b, w0, w1, w2, w3, DARK_IN);
      box_b(&b, wx - 0.15f, y1 - 0.30f, fz - 0.01f, wx - 0.08f, y1 - 0.14f, fz + 0.012f, SHUTTER, false);
      box_b(&b, wx + 0.08f, y1 - 0.30f, fz - 0.01f, wx + 0.15f, y1 - 0.14f, fz + 0.012f, SHUTTER, false);
    }
    /* an outside stair up one side to the roof on some houses */
    if (i % 3 == 0) {
      for (int s = 0; s < 6; s++) {
        float sx = x - hw - 0.16f, sz0 = z + hd - 0.10f - (float)s * 0.11f;
        float top = hi + hh * (float)(s + 1) / 6.0f;
        box_b(&b, sx, y0, sz0 - 0.11f, x - hw + 0.001f, top, sz0, col, false);
      }
    }
    /* a chimney on others */
    if (i % 4 == 2) {
      float cc[3];
      scale3(cc, col, 0.97f);
      box_b(&b, x + hw * 0.4f, y1, z - hd * 0.5f, x + hw * 0.4f + 0.12f, y1 + 0.22f, z - hd * 0.5f + 0.12f, cc, false);
      box_b(&b, x + hw * 0.4f - 0.015f, y1 + 0.22f, z - hd * 0.5f - 0.015f, x + hw * 0.4f + 0.135f, y1 + 0.25f, z - hd * 0.5f + 0.135f, cc, false);
    }
    /* every few houses a small cupola */
    if (i % 4 == 1) {
      float prof[10][2];
      prof[0][0] = 0.32f, prof[0][1] = y1;
      for (int k = 0; k <= 8; k++) {
        float a = (PI * 0.5f) * (float)k / 8.0f;
        prof[k + 1][0] = 0.30f * cosf(a), prof[k + 1][1] = y1 + 0.06f + 0.28f * sinf(a);
      }
      lathe(&b, (const float(*)[2])prof, 10, 20, x, z, dome_col, NULL);
    }
  }
  return finish(&b);
}

/* ── plants, rocks and props ─────────────────────────────────────────── */

static const float BARK_OLIVE[3] = { 0.40f, 0.36f, 0.30f }, BARK_PINE[3] = { 0.44f, 0.28f, 0.20f }, BARK_DARK[3] = { 0.30f, 0.23f, 0.17f };

/* an olive: a short gnarled trunk that splits into three twisting limbs, each ending in grey-green clumps */
static void olive(mb *b, bool far) {
  int seg = far ? 6 : 9;
  const float trunk[5][3] = { { 0, -0.12f, 0 }, { 0.02f, 0.10f, 0.01f }, { -0.03f, 0.26f, 0.03f }, { 0.02f, 0.40f, -0.01f }, { 0.0f, 0.48f, 0.0f } };
  const float tr[5] = { 0.13f, 0.11f, 0.085f, 0.08f, 0.07f };
  tube(b, trunk, tr, 5, seg, BARK_OLIVE, 301);
  /* the root flare */
  const float flare[][2] = { { 0.20f, -0.12f }, { 0.17f, -0.01f }, { 0.12f, 0.05f }, { 0.09f, 0.12f } };
  lathe(b, flare, 4, seg + 2, 0, 0, lathe_flat, BARK_DARK);
  blobc leaf = { { 0.52f, 0.58f, 0.42f }, { 0.22f, 0.28f, 0.19f }, { 0.64f, 0.68f, 0.54f }, 0.22f, 311, 2.6f };
  /* four limbs twisting out and up, each with a twig; clumps of leaves at different heights, the crown wide and airy */
  for (int l = 0; l < 4; l++) {
    float a = 2 * PI * (float)l / 4.0f + 0.4f + 0.3f * hash3(l, 1, 302), ca = cosf(a), sa = sinf(a), reach = 0.30f + 0.12f * hash3(l, 2, 302);
    float top = 0.80f + 0.16f * hash3(l, 3, 302);
    const float limb[4][3] = { { 0, 0.44f, 0 }, { ca * reach * 0.4f, 0.58f, sa * reach * 0.4f }, { ca * reach * 0.8f - sa * 0.05f, top - 0.10f, sa * reach * 0.8f + ca * 0.05f }, { ca * reach, top, sa * reach } };
    const float lr[4] = { 0.050f, 0.040f, 0.030f, 0.018f };
    tube(b, limb, lr, 4, far ? 5 : 7, BARK_OLIVE, 305 + l);
    float tw = a + 0.9f, cw = cosf(tw), sw = sinf(tw);
    const float twig[2][3] = { { ca * reach * 0.6f, top - 0.16f, sa * reach * 0.6f }, { ca * reach * 0.6f + cw * 0.20f, top - 0.06f, sa * reach * 0.6f + sw * 0.20f } };
    const float twr[2] = { 0.018f, 0.009f };
    if (!far) tube(b, twig, twr, 2, 5, BARK_OLIVE, 309 + l);
    leaf.seed = 311 + l * 3;
    blob(b, ca * (reach + 0.02f), top + 0.06f, sa * (reach + 0.02f), 0.27f, 0.17f, 0.27f, far ? 8 : 12, far ? 5 : 8, 0.55f, &leaf);
    leaf.seed = 312 + l * 3;
    blob(b, ca * reach * 0.6f + cw * 0.20f, top - 0.01f, sa * reach * 0.6f + sw * 0.20f, 0.19f, 0.13f, 0.19f, far ? 7 : 10, far ? 4 : 6, 0.55f, &leaf);
  }
  leaf.seed = 320;
  blob(b, 0.02f, 1.05f, -0.02f, 0.26f, 0.15f, 0.26f, far ? 8 : 12, far ? 5 : 8, 0.5f, &leaf);
}

/* a cypress: a short trunk inside a tall dark flame of foliage, tufted in layers */
static void cypress(mb *b, bool far) {
  const float trunk[2][3] = { { 0, -0.12f, 0 }, { 0, 0.30f, 0 } };
  const float tr[2] = { 0.07f, 0.05f };
  tube(b, trunk, tr, 2, 6, BARK_DARK, 321);
  const int ROWS = far ? 12 : 22, SEG = far ? 9 : 16;
  const float H = 1.55f;
  int base = b->nv;
  for (int i = 0; i <= ROWS; i++) {
    float t = (float)i / (float)ROWS;
    float prof = 0.22f * sinf(PI * powf(t, 0.62f)) * (1 - 0.25f * t);
    for (int k = 0; k <= SEG; k++) {
      float a = 2 * PI * (float)k / (float)SEG;
      int kk = k == SEG ? 0 : k;
      float tuft = 1 + 0.30f * (vnoise((float)kk * 1.1f, t * 13, 331) - 0.5f) + 0.18f * sinf(t * 46 + (float)kk * 2.1f);
      float r = i == ROWS ? 0 : prof * tuft + (i == 0 ? 0.03f : 0);
      float y = 0.12f + H * t, col[3];
      float shade = 0.70f + 0.45f * clampf(tuft - 0.8f, 0, 0.6f) + 0.15f * t;
      float c0[3] = { 0.11f, 0.22f, 0.11f };
      scale3(col, c0, shade);
      vtx(b, r * cosf(a), y, r * sinf(a), col);
    }
  }
  for (int i = 0; i < ROWS; i++)
    for (int k = 0; k < SEG; k++) {
      int a = base + i * (SEG + 1) + k, c = a + SEG + 1;
      tri(b, a, c + 1, a + 1);
      tri(b, a, c, c + 1);
    }
}

/* an umbrella pine: a tall leaning trunk, bare below, a broad flat crown of clumps on spreading limbs */
static void pine(mb *b, bool far) {
  const float trunk[6][3] = { { 0, -0.12f, 0 }, { 0.03f, 0.30f, 0 }, { 0.10f, 0.70f, 0.02f }, { 0.16f, 1.05f, 0.03f }, { 0.20f, 1.30f, 0.04f }, { 0.22f, 1.42f, 0.04f } };
  const float tr[6] = { 0.10f, 0.085f, 0.075f, 0.065f, 0.05f, 0.035f };
  tube(b, trunk, tr, 6, far ? 6 : 9, BARK_PINE, 341);
  blobc crown = { { 0.27f, 0.42f, 0.20f }, { 0.11f, 0.20f, 0.10f }, { 0.34f, 0.48f, 0.24f }, 0.15f, 351 };
  for (int l = 0; l < 5; l++) {
    float a = 2 * PI * (float)l / 5.0f + 0.3f, ca = cosf(a), sa = sinf(a), reach = 0.42f + 0.10f * hash3(l, 1, 343);
    const float limb[3][3] = { { 0.18f, 1.18f, 0.03f }, { 0.20f + ca * reach * 0.5f, 1.36f, 0.03f + sa * reach * 0.5f }, { 0.20f + ca * reach, 1.44f, 0.03f + sa * reach } };
    const float lr[3] = { 0.04f, 0.028f, 0.016f };
    tube(b, limb, lr, 3, far ? 4 : 6, BARK_PINE, 345 + l);
    crown.seed = 351 + l;
    blob(b, 0.20f + ca * reach, 1.52f, 0.03f + sa * reach, 0.34f, 0.16f, 0.34f, far ? 9 : 14, far ? 4 : 6, 0.40f, &crown);
  }
  crown.seed = 358;
  blob(b, 0.22f, 1.62f, 0.04f, 0.42f, 0.19f, 0.42f, far ? 10 : 16, far ? 4 : 6, 0.35f, &crown);
}

/* a low round evergreen bush: four clumps, dark and glossy */
static void shrub(mb *b, bool far) {
  blobc c = { { 0.30f, 0.42f, 0.20f }, { 0.12f, 0.19f, 0.10f }, { 0.40f, 0.48f, 0.26f }, 0.18f, 361 };
  static const float CL[4][4] = { { 0, 0.14f, 0, 0.26f }, { 0.20f, 0.10f, 0.08f, 0.19f }, { -0.16f, 0.09f, 0.14f, 0.18f }, { 0.04f, 0.09f, -0.20f, 0.18f } };
  for (int i = 0; i < 4; i++) {
    c.seed = 361 + i;
    blob(b, CL[i][0], CL[i][1], CL[i][2], CL[i][3], CL[i][3] * 0.8f, CL[i][3], far ? 8 : 11, far ? 5 : 7, 0.5f, &c);
  }
}
/* broom: a spray of thin green switches, little yellow flowers crowded along their upper half */
static void broom(mb *b, bool far) {
  const float stem[3] = { 0.36f, 0.46f, 0.22f };
  blobc fl = { { 0.98f, 0.84f, 0.20f }, { 0.82f, 0.62f, 0.10f }, { 0 }, 0, 371, 2.0f };
  int n = far ? 9 : 16;
  for (int i = 0; i < n; i++) {
    float a = 2 * PI * hash3(i, 1, 372), out = 0.10f + 0.22f * hash3(i, 2, 372), up = 0.30f + 0.22f * hash3(i, 3, 372);
    const float sw[3][3] = { { 0, -0.06f, 0 }, { cosf(a) * out * 0.4f, up * 0.55f, sinf(a) * out * 0.4f }, { cosf(a) * out, up, sinf(a) * out } };
    const float sr[3] = { 0.014f, 0.010f, 0.005f };
    tube(b, sw, sr, 3, 4, stem, 373 + i);
    int flowers = far ? 2 : 4;
    for (int k = 0; k < flowers; k++) {
      float t = 0.55f + 0.45f * (float)k / (float)(flowers - 1 > 0 ? flowers - 1 : 1);
      float fx = cosf(a) * out * t, fz = sinf(a) * out * t, fy = up * (0.55f + 0.45f * t) * (t > 0.99f ? 1 : 0.98f);
      blob(b, fx, fy + 0.01f, fz, 0.024f, 0.020f, 0.024f, 5, 3, 0.3f, &fl);
    }
  }
  blobc base = { { 0.30f, 0.38f, 0.18f }, { 0.16f, 0.20f, 0.10f }, { 0 }, 0, 379, 2.0f };
  blob(b, 0, 0.05f, 0, 0.15f, 0.11f, 0.15f, 8, 5, 0.4f, &base);
}
/* a weathered limestone boulder, its lumps broad, lichen spots on it; a flat one is a slab */
static void rock(mb *b, bool flatter, bool far) {
  blobc c = { { 0.66f, 0.62f, 0.55f }, { 0.38f, 0.35f, 0.31f }, { 0.70f, 0.60f, 0.34f }, 0.14f, flatter ? 381 : 383, 1.9f };
  blob(b, 0, flatter ? 0.04f : 0.10f, 0, flatter ? 0.48f : 0.36f, flatter ? 0.16f : 0.30f, flatter ? 0.36f : 0.32f, far ? 10 : 14, far ? 6 : 9, 0.50f, &c);
  if (!flatter) {
    c.seed = 385;
    blob(b, 0.28f, 0.02f, 0.14f, 0.18f, 0.13f, 0.16f, far ? 8 : 10, far ? 5 : 6, 0.35f, &c);
  }
}
/* a builder's supplies: cut blocks stacked on a pallet of planks */
static void blocks(mb *b) {
  const float plank[3] = { 0.50f, 0.38f, 0.26f }, stone[3] = { 0.86f, 0.80f, 0.68f };
  for (int k = 0; k < 4; k++) {
    float z = -0.27f + 0.18f * (float)k, c[3];
    scale3(c, plank, 0.85f + 0.25f * hash3(k, 1, 391));
    box(b, -0.36f, -0.10f, z - 0.07f, 0.36f, 0.05f, z + 0.07f, c);
  }
  static const float BL[6][6] = {
    { -0.17f, 0.05f, -0.15f, 0.17f, 0.21f, 0.0f }, { 0.17f, 0.05f, -0.15f, 0.17f, 0.21f, 0.06f }, { -0.17f, 0.05f, 0.15f, 0.17f, 0.21f, -0.04f },
    { 0.17f, 0.05f, 0.15f, 0.17f, 0.21f, 0.03f }, { -0.02f, 0.21f, -0.06f, 0.17f, 0.37f, 0.30f }, { 0.04f, 0.21f, 0.20f, 0.12f, 0.33f, -0.2f },
  };
  for (int i = 0; i < 6; i++) {
    float c[3];
    scale3(c, stone, 0.88f + 0.14f * hash3(i, 2, 391));
    ybox(b, BL[i][0], BL[i][2], BL[i][3] - 0.01f, 0.13f, BL[i][1], BL[i][4], BL[i][5], c);
  }
}
/* two clay storage jars, one tall, one squat */
static void jar_col(float y, float r, float a, float out[3], const void *u) {
  (void)r;
  const float *c = u;
  float band = (fmodf(y, 0.14f) < 0.012f) ? 0.82f : 1.0f;
  float t = (0.86f + 0.16f * vnoise(a * 3, y * 9, 395)) * band;
  out[0] = c[0] * t, out[1] = c[1] * t, out[2] = c[2] * t;
}
static void jars(mb *b) {
  const float clay[3] = { 0.74f, 0.42f, 0.26f }, pale[3] = { 0.80f, 0.56f, 0.38f };
  const float tall[][2] = { { 0.0f, -0.08f }, { 0.08f, -0.08f }, { 0.10f, 0.02f }, { 0.17f, 0.18f }, { 0.19f, 0.32f }, { 0.16f, 0.46f },
                            { 0.09f, 0.55f }, { 0.07f, 0.60f }, { 0.09f, 0.62f }, { 0.09f, 0.64f }, { 0.06f, 0.64f }, { 0.05f, 0.58f } };
  lathe(b, tall, (int)(sizeof tall / sizeof tall[0]), 18, 0, 0, jar_col, clay);
  const float squat[][2] = { { 0.0f, -0.08f }, { 0.08f, -0.08f }, { 0.14f, 0.04f }, { 0.17f, 0.14f }, { 0.14f, 0.26f }, { 0.08f, 0.31f },
                             { 0.085f, 0.34f }, { 0.06f, 0.34f }, { 0.05f, 0.30f } };
  lathe(b, squat, (int)(sizeof squat / sizeof squat[0]), 16, 0.36f, 0.06f, jar_col, pale);
}

t3_geometry *art_prop_geometry(int kind, bool far) {
  mb b = { 0 };
  switch (kind) {
  case ART_OLIVE: olive(&b, far); break;
  case ART_CYPRESS: cypress(&b, far); break;
  case ART_PINE: pine(&b, far); break;
  case ART_SHRUB: shrub(&b, far); break;
  case ART_BROOM: broom(&b, far); break;
  case ART_ROCK: rock(&b, false, far); break;
  case ART_SLAB: rock(&b, true, far); break;
  case ART_BLOCKS: blocks(&b); break;
  case ART_JARS: jars(&b); break;
  default: CW_FATAL("cupola art: prop kind %d", kind);
  }
  return finish(&b);
}

float art_prop_foot(int kind) {
  switch (kind) {
  case ART_OLIVE: return 0.20f;
  case ART_CYPRESS: return 0.12f;
  case ART_PINE: return 0.10f;
  case ART_SHRUB: return 0.30f;
  case ART_BROOM: return 0.16f;
  case ART_ROCK: return 0.42f;
  case ART_SLAB: return 0.48f;
  case ART_BLOCKS: return 0.46f;
  case ART_JARS: return 0.50f;
  default: CW_FATAL("cupola art: prop kind %d", kind);
  }
}

#define NPROPS_MAX 160
static art_prop props_all[NPROPS_MAX];
static int props_n;

static bool props_clash(float x, float z, float r) {
  for (int i = 0; i < props_n; i++) {
    float rr = art_prop_foot(props_all[i].kind) * props_all[i].scale;
    if (props_all[i].kind == ART_OLIVE || props_all[i].kind == ART_PINE) rr = 0.45f * props_all[i].scale;
    if (hypotf(x - props_all[i].x, z - props_all[i].z) < r + rr) return true;
  }
  return false;
}
int art_props(const art_prop **out) {
  if (!props_n) {
    for (int i = 0; i < NPLACED; i++) props_all[props_n++] = PLACED[i];
    /* bushes, broom and boulders: tried at seeded spots on the hilltop and slopes, kept where clear */
    static const struct { int kind, tries; float rmin, rmax, smin, smax; } SC[] = {
      { ART_SHRUB, 70, 3.4f, 8.5f, 0.7f, 1.2f }, { ART_BROOM, 50, 3.4f, 8.0f, 0.8f, 1.2f },
      { ART_ROCK, 60, 3.6f, 9.5f, 0.5f, 1.1f }, { ART_SLAB, 30, 4.0f, 9.5f, 0.6f, 1.2f },
    };
    for (int s = 0; s < (int)(sizeof SC / sizeof SC[0]); s++)
      for (int t = 0; t < SC[s].tries && props_n < NPROPS_MAX; t++) {
        float a = 2 * PI * hash3(t, s, 401), r = SC[s].rmin + (SC[s].rmax - SC[s].rmin) * sqrtf(hash3(t, s, 402));
        float x = r * cosf(a) * 1.05f, z = r * sinf(a) * 0.95f - 0.6f, sc = SC[s].smin + (SC[s].smax - SC[s].smin) * hash3(t, s, 403);
        float foot = art_prop_foot(SC[s].kind) * sc;
        if (!clear_ground(x, z, foot) || path_dist(x, z) < 0.35f + foot) continue;
        float gy = art_ground_y(x, z);
        if (gy < SEA_Y + 0.25f && SC[s].kind != ART_ROCK && SC[s].kind != ART_SLAB) continue;
        if (gy < SEA_Y - 0.15f) continue;
        if (props_clash(x, z, foot)) continue;
        props_all[props_n++] = (art_prop){ SC[s].kind, x, z, 2 * PI * hash3(t, s, 404), sc };
      }
  }
  *out = props_all;
  return props_n;
}

bool art_prop_far(const art_prop *p) {
  /* the table camera stands at (0, 6.2, 7.7): beyond about 11 m a plant takes its light version */
  return hypotf(p->x, p->z - 7.7f) > 11.0f;
}

float art_prop_y(const art_prop *p) {
  float lo, hi;
  ground_range(p->x, p->z, art_prop_foot(p->kind) * p->scale, &lo, &hi);
  (void)hi;
  return lo - 0.01f;
}

/* ── markers ──────────────────────────────────────────────────────────── */

t3_geometry *art_frame_geometry(float ho, float hi) {
  mb b = { 0 };
  const float w[3] = { 1, 1, 1 };
  float o[4][3] = { { -ho, 0, ho }, { ho, 0, ho }, { ho, 0, -ho }, { -ho, 0, -ho } }, in[4][3] = { { -hi, 0, hi }, { hi, 0, hi }, { hi, 0, -hi }, { -hi, 0, -hi } };
  for (int i = 0; i < 4; i++) {
    int j = (i + 1) % 4;
    quad(&b, o[i], o[j], in[j], in[i], w);
  }
  return finish(&b);
}

t3_geometry *art_disc_geometry(float r, int seg) {
  mb b = { 0 };
  const float w[3] = { 1, 1, 1 };
  int c = vtx(&b, 0, 0, 0, w);
  for (int k = 0; k <= seg; k++) {
    float a = 2 * PI * (float)k / (float)seg;
    vtx(&b, r * cosf(a), 0, -r * sinf(a), w);
  }
  for (int k = 0; k < seg; k++) tri(&b, c, c + 1 + k, c + 2 + k);
  return finish(&b);
}

static void plaque_col(float y, float r, float a, float out[3], const void *u) {
  (void)u, (void)r, (void)a;
  float v = y > -0.01f ? 0.90f : 0.72f;
  out[0] = v, out[1] = v * 0.92f, out[2] = v * 0.80f;
}
t3_geometry *art_plaque_geometry(float r) {
  mb b = { 0 };
  const float prof[][2] = { { 0, -0.10f }, { r, -0.10f }, { r, -0.02f }, { r - 0.02f, 0 }, { 0, 0 } };
  lathe(&b, prof, 5, 40, 0, 0, plaque_col, NULL);
  return finish(&b);
}

static void arrow_col(float y, float r, float a, float out[3], const void *u) {
  (void)u, (void)r, (void)a;
  float t = 0.85f + 0.15f * (y / 0.55f);
  out[0] = 1.0f * t, out[1] = 0.72f * t, out[2] = 0.16f * t;
}
t3_geometry *art_arrow_geometry(void) {
  mb b = { 0 };
  const float prof[][2] = { { 0.0f, 0.0f }, { 0.17f, 0.26f }, { 0.07f, 0.26f }, { 0.07f, 0.52f }, { 0.0f, 0.53f } };
  lathe(&b, prof, 5, 20, 0, 0, arrow_col, NULL);
  return finish(&b);
}

t3_geometry *art_square_geometry(float h) {
  mb b = { 0 };
  const float w[3] = { 1, 1, 1 };
  float o[3] = { -h, 0, h }, u[3] = { 2 * h, 0, 0 }, v[3] = { 0, 0, -2 * h };
  grid(&b, o, u, v, 1, 1, flat, w);
  return finish(&b);
}
