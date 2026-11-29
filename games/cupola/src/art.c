/* Cupola: geometry (art.h). Everything is built from boxes, grids and lathe profiles, coloured per vertex: the
 * limewash of the tower levels breathes a little (a soft noise), windows and doors are inset in deep blue, the
 * cupolas are glazed cobalt, the terrace is warm limestone and the island grass, rock and sand. */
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
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->ix, b->ni, 1));
  t3_geometry_compute_vertex_normals(g);
  t3_geometry_compute_bounding_sphere(g);
  free(b->p), free(b->c), free(b->ix);
  return g;
}

/* ── noise ───────────────────────────────────────────────────────────── */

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
/* an axis box of one colour */
static void box(mb *b, float x0, float y0, float z0, float x1, float y1, float z1, const float col[3]) {
  float p[8][3] = { { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 }, { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
  quad(b, p[4], p[5], p[6], p[7], col); /* +z */
  quad(b, p[1], p[0], p[3], p[2], col); /* -z */
  quad(b, p[5], p[1], p[2], p[6], col); /* +x */
  quad(b, p[0], p[4], p[7], p[3], col); /* -x */
  quad(b, p[7], p[6], p[2], p[3], col); /* +y */
  quad(b, p[0], p[1], p[5], p[4], col); /* -y */
}

/* a lathe: profile (r, y) pairs from bottom to top, seg around, colour by height */
typedef void (*lathe_col)(float y, float r, float out[3], const void *u);
static void lathe(mb *b, const float (*prof)[2], int n, int seg, float cx, float cz, lathe_col lc, const void *u) {
  int base = b->nv;
  for (int i = 0; i < n; i++)
    for (int k = 0; k <= seg; k++) {
      float a = 2 * PI * (float)k / (float)seg, col[3];
      lc(prof[i][1], prof[i][0], col, u);
      vtx(b, cx + prof[i][0] * cosf(a), prof[i][1], cz + prof[i][0] * sinf(a), col);
    }
  for (int i = 0; i + 1 < n; i++)
    for (int k = 0; k < seg; k++) {
      int a = base + i * (seg + 1) + k, c = a + seg + 1;
      tri(b, a, c + 1, a + 1);
      tri(b, a, c, c + 1);
    }
}

/* ── tower levels ─────────────────────────────────────────────────────── */

static const float LEVEL_HALF[4] = { 0, 0.465f, 0.405f, 0.345f };
static const float BLUE[3] = { 0.07f, 0.20f, 0.47f };

static void wash(float x, float y, float z, float out[3], const void *u) {
  int lv = *(const int *)u;
  float n = fbm(x * 6 + z * 3 + (float)lv * 11, y * 7 + z * 5, 3 + lv);
  float v = 0.86f + 0.09f * n;
  out[0] = v * 1.0f, out[1] = v * 0.985f, out[2] = v * 0.955f;
}

/* an inset opening on a wall: an arch (a rectangle and a half disc) a hair proud of the wall plane */
static void opening(mb *b, int face, float half, float y0, float w, float h, float off, float shift) {
  /* face: 0 +z, 1 -z, 2 +x, 3 -x; the wall plane at distance half + off from the centre */
  float d = half + off;
  float r = w * 0.5f;
  const int ARC = 8;
  float px[ARC + 4][2]; /* (along, up) outline, counterclockwise from bottom left */
  int n = 0;
  px[n][0] = shift - r, px[n][1] = y0, n++;
  px[n][0] = shift + r, px[n][1] = y0, n++;
  for (int i = 0; i <= ARC; i++) {
    float a = PI * (float)i / (float)ARC;
    px[n][0] = shift + r * cosf(a), px[n][1] = y0 + h - r + r * sinf(a), n++;
  }
  /* a fan from the opening's middle */
  float mid[2] = { shift, y0 + (h - r) * 0.5f };
  float pts[ARC + 4][3], m3[3];
  for (int i = 0; i <= n; i++) {
    const float *q = i < n ? px[i] : mid;
    float al = q[0], up = q[1], *o = i < n ? pts[i] : m3;
    switch (face) {
    case 0: o[0] = al, o[1] = up, o[2] = d; break;
    case 1: o[0] = -al, o[1] = up, o[2] = -d; break;
    case 2: o[0] = d, o[1] = up, o[2] = -al; break;
    default: o[0] = -d, o[1] = up, o[2] = al; break;
    }
  }
  int c = vtx(b, m3[0], m3[1], m3[2], BLUE);
  int first = b->nv;
  for (int i = 0; i < n; i++) vtx(b, pts[i][0], pts[i][1], pts[i][2], BLUE);
  for (int i = 0; i < n; i++) tri(b, c, first + i, first + (i + 1) % n);
}

t3_geometry *art_level_geometry(int level) {
  if (level < 1 || level > 3) CW_FATAL("cupola art: level %d", level);
  mb b = { 0 };
  float h = ART_LEVEL_Y[level] - ART_LEVEL_Y[level - 1], s = LEVEL_HALF[level], bev = 0.035f;
  int lv = level;
  /* walls: four grids, then a chamfer and the roof */
  for (int f = 0; f < 4; f++) {
    float o[3], u[3], v[3] = { 0, h - bev, 0 };
    switch (f) {
    case 0: o[0] = -s, o[1] = 0, o[2] = s, u[0] = 2 * s, u[1] = 0, u[2] = 0; break;
    case 1: o[0] = s, o[1] = 0, o[2] = -s, u[0] = -2 * s, u[1] = 0, u[2] = 0; break;
    case 2: o[0] = s, o[1] = 0, o[2] = s, u[0] = 0, u[1] = 0, u[2] = -2 * s; break;
    default: o[0] = -s, o[1] = 0, o[2] = -s, u[0] = 0, u[1] = 0, u[2] = 2 * s; break;
    }
    grid(&b, o, u, v, 8, 4, wash, &lv);
    /* the chamfer */
    float in = s - bev, y1 = h - bev, y2 = h;
    float c0[3], c1[3], c2[3], c3[3];
    switch (f) {
    case 0: c0[0] = -s, c0[2] = s, c1[0] = s, c1[2] = s, c2[0] = in, c2[2] = in, c3[0] = -in, c3[2] = in; break;
    case 1: c0[0] = s, c0[2] = -s, c1[0] = -s, c1[2] = -s, c2[0] = -in, c2[2] = -in, c3[0] = in, c3[2] = -in; break;
    case 2: c0[0] = s, c0[2] = s, c1[0] = s, c1[2] = -s, c2[0] = in, c2[2] = -in, c3[0] = in, c3[2] = in; break;
    default: c0[0] = -s, c0[2] = -s, c1[0] = -s, c1[2] = s, c2[0] = -in, c2[2] = in, c3[0] = -in, c3[2] = -in; break;
    }
    c0[1] = c1[1] = y1, c2[1] = c3[1] = y2;
    float wc[3];
    wash(0, y2, (float)f, wc, &lv);
    quad(&b, c0, c1, c2, c3, wc);
  }
  {
    float in = s - bev, o[3] = { -in, h, in }, u[3] = { 2 * in, 0, 0 }, v[3] = { 0, 0, -2 * in };
    grid(&b, o, u, v, 6, 6, wash, &lv);
  }
  /* openings: a door below, windows above, on every face (each face shows a little of village life) */
  for (int f = 0; f < 4; f++) {
    if (level == 1) {
      opening(&b, f, s, 0.0f, 0.17f, 0.27f, 0.003f, (f & 1) ? 0.14f : -0.14f);
      opening(&b, f, s, 0.17f, 0.10f, 0.13f, 0.003f, (f & 1) ? -0.17f : 0.17f);
    } else if (level == 2) {
      opening(&b, f, s, 0.12f, 0.10f, 0.15f, 0.003f, -0.13f);
      opening(&b, f, s, 0.12f, 0.10f, 0.15f, 0.003f, 0.13f);
    } else {
      opening(&b, f, s, 0.10f, 0.11f, 0.16f, 0.003f, 0);
    }
  }
  /* a slim cornice under the roof edge */
  {
    float c = s + 0.012f, y0 = h - bev - 0.035f, y1 = h - bev - 0.012f, col[3] = { 0.95f, 0.94f, 0.91f };
    box(&b, -c, y0, -c, c, y1, c, col);
  }
  return finish(&b);
}

static void dome_col(float y, float r, float out[3], const void *u) {
  (void)u, (void)r;
  float t = y / 0.30f;
  out[0] = 0.10f + 0.06f * t, out[1] = 0.26f + 0.10f * t, out[2] = 0.66f + 0.10f * t;
}
static void white_col(float y, float r, float out[3], const void *u) {
  (void)y, (void)r, (void)u;
  out[0] = 0.93f, out[1] = 0.92f, out[2] = 0.89f;
}

t3_geometry *art_dome_geometry(void) {
  mb b = { 0 };
  /* a short white drum, then the cobalt dome and a small white finial */
  const float drum[4][2] = { { 0.0f, 0.0f }, { 0.318f, 0.0f }, { 0.318f, 0.055f }, { 0.30f, 0.06f } };
  lathe(&b, drum, 4, 32, 0, 0, white_col, NULL);
  float prof[13][2];
  for (int i = 0; i <= 12; i++) {
    float a = (PI * 0.5f) * (float)i / 12.0f;
    prof[i][0] = 0.30f * cosf(a), prof[i][1] = 0.06f + 0.29f * sinf(a);
  }
  lathe(&b, (const float(*)[2])prof, 13, 32, 0, 0, dome_col, NULL);
  const float fin[6][2] = { { 0.0f, 0.34f }, { 0.03f, 0.35f }, { 0.03f, 0.39f }, { 0.045f, 0.41f }, { 0.03f, 0.44f }, { 0.0f, 0.45f } };
  lathe(&b, fin, 6, 12, 0, 0, white_col, NULL);
  return finish(&b);
}

/* ── builders ─────────────────────────────────────────────────────────── */

typedef struct { float body[3]; } bcol;
static void builder_col(float y, float r, float out[3], const void *u) {
  (void)r;
  const bcol *c = u;
  if (y < 0.075f) { /* the base: the body colour, darker */
    out[0] = c->body[0] * 0.62f, out[1] = c->body[1] * 0.62f, out[2] = c->body[2] * 0.62f;
  } else if (y > 0.255f && y < 0.30f) { /* a sash */
    out[0] = 0.95f, out[1] = 0.93f, out[2] = 0.86f;
  } else if (y < 0.50f) {
    float t = 0.9f + 0.1f * (y / 0.5f);
    out[0] = c->body[0] * t, out[1] = c->body[1] * t, out[2] = c->body[2] * t;
  } else if (y < 0.655f) { /* the face */
    out[0] = 0.80f, out[1] = 0.60f, out[2] = 0.46f;
  } else { /* a straw hat */
    out[0] = 0.86f, out[1] = 0.74f, out[2] = 0.46f;
  }
}

t3_geometry *art_builder_geometry(const float rgb[3]) {
  mb b = { 0 };
  bcol c = { { rgb[0], rgb[1], rgb[2] } };
  const float body[][2] = {
    { 0.0f, 0.0f }, { 0.205f, 0.0f }, { 0.215f, 0.025f }, { 0.205f, 0.06f }, { 0.17f, 0.074f }, { 0.165f, 0.08f },
    { 0.15f, 0.16f }, { 0.13f, 0.255f }, { 0.135f, 0.27f }, { 0.13f, 0.30f }, { 0.115f, 0.38f }, { 0.122f, 0.44f },
    { 0.10f, 0.485f }, { 0.055f, 0.50f }, { 0.045f, 0.515f },
  };
  lathe(&b, body, (int)(sizeof body / sizeof body[0]), 28, 0, 0, builder_col, &c);
  /* the head */
  float head[11][2];
  for (int i = 0; i <= 10; i++) {
    float a = -PI * 0.5f + PI * (float)i / 10.0f;
    head[i][0] = 0.078f * cosf(a), head[i][1] = 0.585f + 0.078f * sinf(a);
  }
  lathe(&b, (const float(*)[2])head, 11, 20, 0, 0, builder_col, &c);
  /* a wide sun hat: brim and crown */
  const float hat[][2] = { { 0.0f, 0.648f }, { 0.155f, 0.652f }, { 0.16f, 0.664f }, { 0.08f, 0.672f }, { 0.07f, 0.715f }, { 0.04f, 0.73f }, { 0.0f, 0.732f } };
  lathe(&b, hat, (int)(sizeof hat / sizeof hat[0]), 28, 0, 0, builder_col, &c);
  return finish(&b);
}

/* ── the terrace ──────────────────────────────────────────────────────── */

static void flag_col(float x, float y, float z, float out[3], const void *u) {
  (void)u, (void)y;
  int cx = (int)floorf(x + 2.5f), cz = (int)floorf(z + 2.5f);
  float tone = hash3(cx, cz, 5) * 0.06f;
  float n = fbm(x * 3.1f, z * 3.1f, 21) * 0.08f;
  float v = 0.70f + tone + n; /* warm sandstone flags: the white towers stand out on them */
  out[0] = v * 1.0f, out[1] = v * 0.80f, out[2] = v * 0.60f;
}

static const float RIM_BLUE[3] = { 0.12f, 0.34f, 0.66f };
static void wall_col(float x, float y, float z, float out[3], const void *u) {
  (void)u;
  float n = fbm(x * 3.0f + y, z * 3.0f - y * 2, 33) * 0.07f, v = 0.86f + n;
  out[0] = v, out[1] = v * 0.98f, out[2] = v * 0.94f;
}
t3_geometry *art_terrace_geometry(void) {
  mb b = { 0 };
  /* the flags: 25 slightly raised slabs with a gap of mortar between */
  const float g = 0.025f;
  for (int r = 0; r < 5; r++)
    for (int q = 0; q < 5; q++) {
      float x0 = -2.5f + (float)q + g, x1 = x0 + 1 - 2 * g, z0 = -2.5f + (float)r + g, z1 = z0 + 1 - 2 * g;
      float o[3] = { x0, 0, z1 }, u[3] = { x1 - x0, 0, 0 }, v[3] = { 0, 0, z0 - z1 };
      grid(&b, o, u, v, 4, 4, flag_col, NULL);
      float y0 = -0.03f, col[3];
      flag_col(x0, 0, z0, col, NULL);
      col[0] *= 0.85f, col[1] *= 0.85f, col[2] *= 0.85f;
      float a[3] = { x0, y0, z1 }, bb[3] = { x1, y0, z1 }, c[3] = { x1, 0, z1 }, d[3] = { x0, 0, z1 };
      quad(&b, a, bb, c, d, col);
      float a2[3] = { x1, y0, z0 }, b2[3] = { x0, y0, z0 }, c2[3] = { x0, 0, z0 }, d2[3] = { x1, 0, z0 };
      quad(&b, a2, b2, c2, d2, col);
      float a3[3] = { x1, y0, z1 }, b3[3] = { x1, y0, z0 }, c3[3] = { x1, 0, z0 }, d3[3] = { x1, 0, z1 };
      quad(&b, a3, b3, c3, d3, col);
      float a4[3] = { x0, y0, z0 }, b4[3] = { x0, y0, z1 }, c4[3] = { x0, 0, z1 }, d4[3] = { x0, 0, z0 };
      quad(&b, a4, b4, c4, d4, col);
    }
  /* the mortar bed and the rim: a low wall of darker stone round the flags, then the plinth down to the hill */
  const float mortar[3] = { 0.90f, 0.87f, 0.80f };
  {
    float o[3] = { -2.5f, -0.03f, 2.5f }, u[3] = { 5, 0, 0 }, v[3] = { 0, 0, -5 };
    grid(&b, o, u, v, 1, 1, flat, mortar);
  }
  const float R0 = 2.5f, R1 = 2.78f, top = 0.06f;
  /* the rim's top and its inner and outer faces, as four strips */
  for (int f = 0; f < 4; f++) {
    float o[3], u[3], v[3];
    /* top: a strip from the inner edge to the outer edge along the side */
    switch (f) {
    case 0: o[0] = -R1, o[2] = R1, u[0] = 2 * R1, u[2] = 0, v[0] = 0, v[2] = -(R1 - R0); break;
    case 1: o[0] = R1, o[2] = -R1, u[0] = -2 * R1, u[2] = 0, v[0] = 0, v[2] = R1 - R0; break;
    case 2: o[0] = R1, o[2] = R1, u[0] = 0, u[2] = -2 * R1, v[0] = -(R1 - R0), v[2] = 0; break;
    default: o[0] = -R1, o[2] = -R1, u[0] = 0, u[2] = 2 * R1, v[0] = R1 - R0, v[2] = 0; break;
    }
    o[1] = top, u[1] = v[1] = 0;
    grid(&b, o, u, v, 16, 1, flat, RIM_BLUE);
    /* the outer face down to the plinth's foot */
    float oo[3] = { o[0], -0.42f, o[2] }, vv[3] = { 0, top + 0.42f, 0 };
    grid(&b, oo, u, vv, 16, 3, wall_col, NULL);
    /* the inner face, from the flags up to the rim top */
    /* the inner face runs from corner to corner of the flags */
    float io[3] = { 0, -0.03f, 0 }, iu[3] = { 0, 0, 0 }, ix0 = 0, iz0 = 0;
    switch (f) {
    case 0: ix0 = R0, iz0 = R0, iu[0] = -2 * R0, iu[2] = 0; break;
    case 1: ix0 = -R0, iz0 = -R0, iu[0] = 2 * R0, iu[2] = 0; break;
    case 2: ix0 = R0, iz0 = -R0, iu[0] = 0, iu[2] = 2 * R0; break;
    default: ix0 = -R0, iz0 = R0, iu[0] = 0, iu[2] = -2 * R0; break;
    }
    io[0] = ix0, io[2] = iz0;
    float iv[3] = { 0, top + 0.03f, 0 };
    grid(&b, io, iu, iv, 10, 1, wall_col, NULL);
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
static void hill_col(float x, float y, float z, float out[3], const void *u) {
  (void)u;
  float n = fbm(x * 0.8f, z * 0.8f, 47);
  float dry[3] = { 0.62f + 0.08f * n, 0.60f + 0.06f * n, 0.34f }, green[3] = { 0.42f, 0.52f + 0.06f * n, 0.26f };
  float rock[3] = { 0.60f + 0.1f * n, 0.53f + 0.08f * n, 0.46f + 0.06f * n }, sand[3] = { 0.92f, 0.84f, 0.66f };
  float g = fbm(x * 0.5f + 3, z * 0.5f, 49);
  float top[3];
  for (int i = 0; i < 3; i++) top[i] = dry[i] + (green[i] - dry[i]) * (g > 0.55f ? 1.0f : g / 0.55f * 0.5f);
  float t = (y + 0.30f) / (SEA_Y + 0.30f); /* 0 at the top, 1 at the sea */
  for (int i = 0; i < 3; i++) {
    float c = t < 0.3f ? top[i] : t < 0.78f ? top[i] + (rock[i] - top[i]) * (t - 0.3f) / 0.48f : t < 0.92f ? rock[i] + (sand[i] - rock[i]) * (t - 0.78f) / 0.14f : sand[i];
    out[i] = c;
  }
}

t3_geometry *art_island_geometry(void) {
  mb b = { 0 };
  /* the hill: a polar grid out past the shore, its middle (under the terrace) a flat disc */
  const int RINGS = 40, SEG = 96;
  const float RMAX = 20.0f;
  int base = b.nv;
  for (int i = 0; i <= RINGS; i++)
    for (int k = 0; k <= SEG; k++) {
      float r = RMAX * powf((float)i / (float)RINGS, 1.3f), a = 2 * PI * (float)k / (float)SEG;
      float x = r * cosf(a), z = r * sinf(a) - 1.0f, y = hill_y(x, z), col[3];
      hill_col(x, y, z, col, NULL);
      vtx(&b, x, y, z, col);
    }
  for (int i = 0; i < RINGS; i++)
    for (int k = 0; k < SEG; k++) {
      int a = base + i * (SEG + 1) + k, c = a + SEG + 1;
      tri(&b, a, a + 1, c + 1);
      tri(&b, a, c + 1, c);
    }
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

/* the village: whitewashed houses with blue doors and a few cupolas, down the slope behind the terrace */
t3_geometry *art_village_geometry(void) {
  mb b = { 0 };
  static const float HOUSES[][5] = {
    /* x, z, half width, half depth, height */
    { -5.6f, -4.4f, 0.55f, 0.45f, 0.75f }, { -4.5f, -5.4f, 0.45f, 0.5f, 0.6f }, { -6.4f, -5.9f, 0.6f, 0.5f, 0.9f },
    { -3.2f, -6.2f, 0.5f, 0.45f, 0.7f }, { 4.6f, -4.6f, 0.5f, 0.55f, 0.8f }, { 5.8f, -5.6f, 0.55f, 0.45f, 0.65f },
    { 3.6f, -5.9f, 0.45f, 0.45f, 0.6f }, { 6.6f, -4.0f, 0.4f, 0.5f, 0.7f }, { -1.6f, -6.8f, 0.55f, 0.45f, 0.65f },
    { 1.4f, -7.0f, 0.5f, 0.5f, 0.75f }, { -7.2f, -3.2f, 0.45f, 0.45f, 0.6f }, { 7.4f, -6.6f, 0.5f, 0.45f, 0.7f },
    { -5.0f, -7.4f, 0.5f, 0.5f, 0.7f }, { 5.0f, -7.6f, 0.55f, 0.5f, 0.65f },
  };
  int nh = (int)(sizeof HOUSES / sizeof HOUSES[0]);
  for (int i = 0; i < nh; i++) {
    float x = HOUSES[i][0], z = HOUSES[i][1], hw = HOUSES[i][2] * 0.8f, hd = HOUSES[i][3] * 0.8f, hh = HOUSES[i][4] * 0.85f;
    float y0 = hill_y(x, z) - 0.25f, y1 = hill_y(x, z) + hh;
    float w = 0.90f + 0.06f * hash3(i, 1, 2);
    float col[3] = { w, w * 0.985f, w * 0.95f };
    box(&b, x - hw, y0, z - hd, x + hw, y1, z + hd, col);
    /* a door and a window on the side facing the terrace (+z) */
    float d0[3] = { x - 0.09f, y1 - hh + 0.0f, z + hd + 0.004f }, d1[3] = { x + 0.09f, y1 - hh, z + hd + 0.004f };
    float d2[3] = { x + 0.09f, y1 - hh + 0.28f, z + hd + 0.004f }, d3[3] = { x - 0.09f, y1 - hh + 0.28f, z + hd + 0.004f };
    float dc[3] = { 0.08f, 0.22f + 0.1f * hash3(i, 3, 4), 0.50f };
    quad(&b, d0, d1, d2, d3, dc);
    if (hw > 0.45f) {
      float w0[3] = { x + hw * 0.5f - 0.07f, y1 - 0.30f, z + hd + 0.004f }, w1[3] = { x + hw * 0.5f + 0.07f, y1 - 0.30f, z + hd + 0.004f };
      float w2[3] = { x + hw * 0.5f + 0.07f, y1 - 0.16f, z + hd + 0.004f }, w3[3] = { x + hw * 0.5f - 0.07f, y1 - 0.16f, z + hd + 0.004f };
      quad(&b, w0, w1, w2, w3, dc);
    }
    /* every few houses a small cupola */
    if (i % 4 == 1) {
      float prof[9][2];
      for (int k = 0; k <= 8; k++) {
        float a = (PI * 0.5f) * (float)k / 8.0f;
        prof[k][0] = 0.30f * cosf(a), prof[k][1] = y1 + 0.28f * sinf(a);
      }
      lathe(&b, (const float(*)[2])prof, 9, 20, x, z, dome_col, NULL);
    }
  }
  /* a stair of low walls leading down the slope in front */
  return finish(&b);
}

static void tree_col(float y, float r, float out[3], const void *u) {
  (void)r;
  const float *c = u;
  float t = 0.85f + 0.15f * fmodf(fabsf(y) * 3.1f, 1.0f);
  out[0] = c[0] * t, out[1] = c[1] * t, out[2] = c[2] * t;
}
/* cypresses (tall dark flames) and olive trees (round grey-green crowns on a twisted trunk) on the hill */
t3_geometry *art_trees_geometry(void) {
  mb b = { 0 };
  static const float CYP[][3] = { { -4.0f, -3.4f, 1.5f }, { -3.6f, -3.9f, 1.2f }, { 4.1f, -3.3f, 1.6f }, { 6.2f, -2.4f, 1.3f },
                                  { -6.6f, -1.6f, 1.4f }, { 2.6f, -6.4f, 1.3f }, { -2.6f, -5.6f, 1.2f } };
  const float dark[3] = { 0.16f, 0.30f, 0.15f }, trunk[3] = { 0.36f, 0.27f, 0.18f }, olive[3] = { 0.44f, 0.52f, 0.36f };
  for (int i = 0; i < (int)(sizeof CYP / sizeof CYP[0]); i++) {
    float x = CYP[i][0], z = CYP[i][1], h = CYP[i][2], y = hill_y(x, z) - 0.05f;
    float prof[10][2];
    for (int k = 0; k < 10; k++) {
      float t = (float)k / 9.0f;
      prof[k][0] = 0.24f * sinf(PI * powf(t, 0.75f)) * (1 - 0.2f * t) + (k == 0 ? 0.04f : 0);
      prof[k][1] = y + h * t;
    }
    prof[9][0] = 0;
    lathe(&b, (const float(*)[2])prof, 10, 14, x, z, tree_col, dark);
  }
  static const float OLV[][3] = { { -4.8f, -1.6f, 0.55f }, { 5.2f, -1.2f, 0.6f }, { -6.0f, 1.2f, 0.5f }, { 6.4f, 1.8f, 0.55f },
                                  { 3.4f, 4.6f, 0.5f }, { -3.6f, 4.8f, 0.55f } };
  for (int i = 0; i < (int)(sizeof OLV / sizeof OLV[0]); i++) {
    float x = OLV[i][0], z = OLV[i][1], s = OLV[i][2], y = hill_y(x, z);
    const float tr[4][2] = { { 0.08f, y - 0.1f }, { 0.06f, y + 0.25f }, { 0.07f, y + 0.4f }, { 0.0f, y + 0.5f } };
    lathe(&b, tr, 4, 8, x, z, tree_col, trunk);
    for (int c = 0; c < 4; c++) {
      float cx = x + (hash3(i, c, 7) - 0.5f) * s, cz = z + (hash3(i, c, 8) - 0.5f) * s, cy = y + 0.5f + hash3(i, c, 9) * 0.25f, r = s * (0.45f + 0.2f * hash3(i, c, 10));
      float prof[9][2];
      for (int k = 0; k <= 8; k++) {
        float a = -PI * 0.5f + PI * (float)k / 8.0f;
        prof[k][0] = r * cosf(a), prof[k][1] = cy + r * 0.75f * sinf(a);
      }
      lathe(&b, (const float(*)[2])prof, 9, 12, cx, cz, tree_col, olive);
    }
  }
  return finish(&b);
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

static void plaque_col(float y, float r, float out[3], const void *u) {
  (void)u, (void)r;
  float v = y > -0.01f ? 0.90f : 0.72f;
  out[0] = v, out[1] = v * 0.92f, out[2] = v * 0.80f;
}
t3_geometry *art_plaque_geometry(float r) {
  mb b = { 0 };
  const float prof[][2] = { { 0, -0.10f }, { r, -0.10f }, { r, -0.02f }, { r - 0.02f, 0 }, { 0, 0 } };
  lathe(&b, prof, 5, 40, 0, 0, plaque_col, NULL);
  return finish(&b);
}

static void arrow_col(float y, float r, float out[3], const void *u) {
  (void)u, (void)r;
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
