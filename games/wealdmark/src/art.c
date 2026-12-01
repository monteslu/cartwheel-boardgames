/* Wealdmark: the land's art, made here in code: each tile kind's painted top (grass, lanes, cobbles, chapel
 * gravel), the oak of the table, and the little things that stand on a tile (town walls and houses, trees,
 * sheep, a chapel, a well, banners) as one vertex-coloured mesh per tile. Everything is drawn from the same
 * shapes the rules read (tiles.c), so the walls stand where the towns end. See art.h. */
#include "art.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

/* ── noise ───────────────────────────────────────────────────────────── */

static uint32_t hash3(int x, int y, uint32_t seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float hashf(int x, int y, uint32_t seed) { return (float)(hash3(x, y, seed) & 0xffffff) / 16777216.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static float vnoise(float x, float y, uint32_t seed) {
  int ix = (int)floorf(x), iy = (int)floorf(y);
  float fx = smooth(x - (float)ix), fy = smooth(y - (float)iy);
  float a = hashf(ix, iy, seed), b = hashf(ix + 1, iy, seed), c = hashf(ix, iy + 1, seed), d = hashf(ix + 1, iy + 1, seed);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
/* value noise that repeats every px by py cells (a texture that tiles) */
static float vnoise_p(float x, float y, int px, int py, uint32_t seed) {
  int ix = (int)floorf(x), iy = (int)floorf(y);
  float fx = smooth(x - (float)ix), fy = smooth(y - (float)iy);
  int x0 = ((ix % px) + px) % px, x1 = (x0 + 1) % px, y0 = ((iy % py) + py) % py, y1 = (y0 + 1) % py;
  float a = hashf(x0, y0, seed), b = hashf(x1, y0, seed), c = hashf(x0, y1, seed), d = hashf(x1, y1, seed);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float x, float y, uint32_t seed) {
  return 0.55f * vnoise(x, y, seed) + 0.3f * vnoise(x * 2.1f, y * 2.1f, seed + 7) + 0.15f * vnoise(x * 4.3f, y * 4.3f, seed + 13);
}
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float sstep(float a, float b, float x) { return smooth(clampf((x - a) / (b - a), 0, 1)); }

typedef struct rgb { float r, g, b; } rgb;
static rgb mix3(rgb a, rgb b, float t) { return (rgb){ mixf(a.r, b.r, t), mixf(a.g, b.g, t), mixf(a.b, b.b, t) }; }
static rgb scale3(rgb a, float k) { return (rgb){ a.r * k, a.g * k, a.b * k }; }

/* ── a tile's painted top ────────────────────────────────────────────── */

static rgb grass_at(float u, float v, uint32_t seed) {
  /* world-ish coordinates so neighbouring tiles' grass reads as one sward */
  float n = fbm(u * 5, v * 5, seed), f = vnoise(u * 38, v * 38, seed + 3);
  rgb lo = { 0.20f, 0.36f, 0.12f }, mid = { 0.32f, 0.50f, 0.18f }, hi = { 0.47f, 0.60f, 0.24f };
  rgb c = n < 0.5f ? mix3(lo, mid, n * 2) : mix3(mid, hi, (n - 0.5f) * 2);
  c = scale3(c, 0.88f + 0.22f * f);
  /* a few flowers: whole pixels in a handful of colours */
  int px = (int)(u * 256), py = (int)(v * 256);
  uint32_t h = hash3(px / 3, py / 3, seed + 99);
  if ((h & 1023) < 7 && n > 0.35f) {
    static const rgb FL[4] = { { 0.95f, 0.93f, 0.85f }, { 0.96f, 0.82f, 0.25f }, { 0.72f, 0.45f, 0.85f }, { 0.92f, 0.45f, 0.42f } };
    c = FL[(h >> 10) & 3];
  }
  return c;
}

static rgb lane_at(float u, float v, float d, uint32_t seed) {
  float n = fbm(u * 9, v * 9, seed + 21), g = vnoise(u * 60, v * 60, seed + 5);
  rgb earth = { 0.60f, 0.48f, 0.32f };
  earth = scale3(earth, 0.86f + 0.2f * n + 0.08f * g);
  /* two wheel ruts a little darker */
  float rut = 1 - 0.13f * (sstep(0.012f, 0.004f, fabsf(d - 0.026f)));
  return scale3(earth, rut);
}

static rgb cobble_at(float u, float v, uint32_t seed) {
  /* cobbles: the nearest of jittered points on a grid, mortar where two are near equal */
  float gx = u * 22, gy = v * 22;
  int ix = (int)floorf(gx), iy = (int)floorf(gy);
  float d1 = 9, d2 = 9;
  uint32_t best = 0;
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++) {
      int cx = ix + dx, cy = iy + dy;
      float px = (float)cx + 0.2f + 0.6f * hashf(cx, cy, seed + 31), py = (float)cy + 0.2f + 0.6f * hashf(cx, cy, seed + 37);
      float d = (gx - px) * (gx - px) + (gy - py) * (gy - py);
      if (d < d1) d2 = d1, d1 = d, best = hash3(cx, cy, seed + 41);
      else if (d < d2) d2 = d;
    }
  float edge = sqrtf(d2) - sqrtf(d1);
  float shade = 0.78f + 0.26f * (float)(best & 255) / 255.0f;
  rgb stone = { 0.66f * shade, 0.61f * shade, 0.54f * shade };
  rgb mortar = { 0.34f, 0.31f, 0.27f };
  return mix3(mortar, stone, sstep(0.04f, 0.16f, edge));
}

void art_tile_top(int k, int size, uint8_t *rgba) {
  uint32_t seed = 1234u + (uint32_t)k * 17u;
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      float u = ((float)x + 0.5f) / (float)size, v = ((float)y + 0.5f) / (float)size;
      rgb c = grass_at(u, v, seed);
      float town = wm_town_field(k, u, v);
      int we;
      float ld = wm_lane_dist(k, u, v, &we);
      bool chapel = wm_in_chapel(k, u, v), square = wm_in_square(k, u, v);
      /* a lane: earth, edged with a darker verge that fades into the grass */
      if (ld < 0.075f && town <= 0) {
        rgb e = lane_at(u, v, ld, seed);
        float t = sstep(0.072f, 0.054f, ld);
        rgb verge = scale3(c, 0.78f);
        c = mix3(mix3(c, verge, sstep(0.085f, 0.06f, ld)), e, t);
      }
      if (square) c = cobble_at(u, v, seed);
      if (chapel || (wm_kinds[k].chapel && hypotf(u - 0.5f, v - 0.52f) < 0.26f)) {
        float d = hypotf(u - 0.5f, v - 0.52f);
        rgb grav = { 0.74f, 0.71f, 0.63f };
        grav = scale3(grav, 0.9f + 0.15f * vnoise(u * 70, v * 70, seed + 9));
        c = mix3(c, grav, sstep(0.26f, 0.23f, d));
      }
      if (town > -0.02f) {
        rgb cb = cobble_at(u, v, seed + 3);
        c = mix3(c, scale3(cb, 0.55f + 0.45f * sstep(0.0f, 0.05f, town)), sstep(-0.02f, 0.0f, town));
      }
      /* the tile's own edge: a hair darker, so the grid reads without lines */
      float edge = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
      c = scale3(c, 0.9f + 0.1f * sstep(0.0f, 0.02f, edge));
      uint8_t *p = rgba + 4 * (y * size + x);
      p[0] = (uint8_t)(clampf(c.r, 0, 1) * 255 + 0.5f);
      p[1] = (uint8_t)(clampf(c.g, 0, 1) * 255 + 0.5f);
      p[2] = (uint8_t)(clampf(c.b, 0, 1) * 255 + 0.5f);
      p[3] = 255;
    }
}

void art_oak(int size, uint8_t *rgba) {
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      float u = (float)x / (float)size, v = (float)y / (float)size;
      /* planks along x, grain lines warped by noise; tiles seamlessly (noise at whole periods) */
      float plank = floorf(v * 6);
      float warp = vnoise_p(u * 3, v * 18, 3, 18, 77) * 0.6f;
      float grain = 0.5f + 0.5f * sinf((v * 6 - plank) * 40 + warp * 9 + plank * 3.1f);
      float tone = 0.85f + 0.15f * hashf((int)plank, 0, 5);
      float gap = sstep(0.0f, 0.012f, v * 6 - plank) * sstep(1.0f, 0.988f, v * 6 - plank);
      rgb a = { 0.42f, 0.27f, 0.15f }, b = { 0.56f, 0.38f, 0.22f };
      rgb c = scale3(mix3(a, b, grain * 0.7f + 0.3f * vnoise_p(u * 9, v * 40, 9, 40, 3)), tone);
      c = scale3(c, 0.55f + 0.45f * gap);
      uint8_t *p = rgba + 4 * (y * size + x);
      p[0] = (uint8_t)(clampf(c.r, 0, 1) * 255), p[1] = (uint8_t)(clampf(c.g, 0, 1) * 255), p[2] = (uint8_t)(clampf(c.b, 0, 1) * 255), p[3] = 255;
    }
}

void art_grain(int size, uint8_t *rgba) {
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      float u = (float)x / (float)size, v = (float)y / (float)size;
      /* fine growth lines along v, gently wavering, a few darker late-wood streaks; never darker than 0.84 so the
       * seat's colour stays bright */
      float warp = vnoise_p(u * 2, v * 3, 2, 3, 41) * 1.6f;
      float ring = 0.5f + 0.5f * sinf((u * 14 + warp) * 6.2831853f);
      float late = sstep(0.82f, 0.97f, ring);
      float fleck = vnoise_p(u * 24, v * 6, 24, 6, 9);
      float g = 1.0f - 0.09f * late - 0.05f * fleck;
      uint8_t k = (uint8_t)(clampf(g, 0, 1) * 255);
      uint8_t *p = rgba + 4 * (y * size + x);
      p[0] = p[1] = p[2] = k, p[3] = 255;
    }
}

void art_blob(int size, uint8_t *rgba) {
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      float dx = ((float)x + 0.5f) / (float)size * 2 - 1, dy = ((float)y + 0.5f) / (float)size * 2 - 1;
      float r = sqrtf(dx * dx + dy * dy);
      float a = 1 - sstep(0.25f, 1.0f, r);
      uint8_t *p = rgba + 4 * (y * size + x);
      p[0] = p[1] = p[2] = 0, p[3] = (uint8_t)(clampf(a, 0, 1) * 255);
    }
}

/* ── the geometry builder (positions, normals, colours) ─────────────── */

void ab_free(ab *b) {
  free(b->pos), free(b->nrm), free(b->col), free(b->uv), free(b->idx);
  memset(b, 0, sizeof *b);
}

static void grow(ab *b, int v, int i) {
  if (b->nv + v > b->capv) {
    b->capv = (b->nv + v) * 2;
    b->pos = realloc(b->pos, sizeof(float) * 3 * (size_t)b->capv);
    b->nrm = realloc(b->nrm, sizeof(float) * 3 * (size_t)b->capv);
    b->col = realloc(b->col, sizeof(float) * 3 * (size_t)b->capv);
    b->uv = realloc(b->uv, sizeof(float) * 2 * (size_t)b->capv);
  }
  if (b->ni + i > b->capi) {
    b->capi = (b->ni + i) * 2;
    b->idx = realloc(b->idx, sizeof(uint32_t) * (size_t)b->capi);
  }
}

static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 sub(t3_vec3 a, t3_vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static t3_vec3 cross(t3_vec3 a, t3_vec3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static t3_vec3 norm(t3_vec3 a) {
  float l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
  return l > 1e-8f ? v3(a.x / l, a.y / l, a.z / l) : v3(0, 1, 0);
}

static int vert(ab *b, t3_vec3 p, t3_vec3 n, rgb c, float u, float v) {
  grow(b, 1, 0);
  int o = b->nv++;
  b->pos[o * 3] = p.x, b->pos[o * 3 + 1] = p.y, b->pos[o * 3 + 2] = p.z;
  b->nrm[o * 3] = n.x, b->nrm[o * 3 + 1] = n.y, b->nrm[o * 3 + 2] = n.z;
  b->col[o * 3] = c.r, b->col[o * 3 + 1] = c.g, b->col[o * 3 + 2] = c.b;
  b->uv[o * 2] = u, b->uv[o * 2 + 1] = v;
  return o;
}
static void tri_idx(ab *b, int a, int c, int d) {
  grow(b, 0, 3);
  b->idx[b->ni++] = (uint32_t)a, b->idx[b->ni++] = (uint32_t)c, b->idx[b->ni++] = (uint32_t)d;
}
/* a flat triangle, wound counter-clockwise seen from outside */
static void tri(ab *b, t3_vec3 a, t3_vec3 c, t3_vec3 d, rgb col) {
  t3_vec3 n = norm(cross(sub(c, a), sub(d, a)));
  int i0 = vert(b, a, n, col, 0, 0), i1 = vert(b, c, n, col, 0, 0), i2 = vert(b, d, n, col, 0, 0);
  tri_idx(b, i0, i1, i2);
}
static void quad(ab *b, t3_vec3 a, t3_vec3 c, t3_vec3 d, t3_vec3 e, rgb col) {
  t3_vec3 n = norm(cross(sub(c, a), sub(d, a)));
  int i0 = vert(b, a, n, col, 0, 0), i1 = vert(b, c, n, col, 0, 0), i2 = vert(b, d, n, col, 0, 0), i3 = vert(b, e, n, col, 0, 0);
  tri_idx(b, i0, i1, i2);
  tri_idx(b, i0, i2, i3);
}

/* a box on the ground at (x, z), base at y, turned yaw about y */
static void box(ab *b, float x, float y, float z, float sx, float sy, float sz, float yaw, rgb col) {
  float c = cosf(yaw), s = sinf(yaw);
  t3_vec3 p[8];
  for (int i = 0; i < 8; i++) {
    float lx = (i & 1 ? 0.5f : -0.5f) * sx, ly = (i & 2 ? sy : 0), lz = (i & 4 ? 0.5f : -0.5f) * sz;
    p[i] = v3(x + lx * c + lz * s, y + ly, z - lx * s + lz * c);
  }
  rgb top = scale3(col, 1.0f), side = scale3(col, 0.92f);
  quad(b, p[2], p[6], p[7], p[3], top);   /* +y */
  quad(b, p[0], p[1], p[5], p[4], side);  /* -y */
  quad(b, p[1], p[3], p[7], p[5], side);  /* +x */
  quad(b, p[0], p[4], p[6], p[2], side);  /* -x */
  quad(b, p[4], p[5], p[7], p[6], side);  /* +z */
  quad(b, p[0], p[2], p[3], p[1], side);  /* -z */
}

/* a gabled roof over a box of sx by sz at height y, its ridge along local x, rising h */
static void roof(ab *b, float x, float y, float z, float sx, float sz, float h, float yaw, rgb col) {
  float c = cosf(yaw), s = sinf(yaw);
#define P(lx, ly, lz) v3(x + (lx) * c + (lz) * s, y + (ly), z - (lx) * s + (lz) * c)
  float ox = sx * 0.5f + 0.008f, oz = sz * 0.5f + 0.014f;
  t3_vec3 a = P(-ox, 0, -oz), bb = P(ox, 0, -oz), cc = P(ox, 0, oz), d = P(-ox, 0, oz), r0 = P(-ox, h, 0), r1 = P(ox, h, 0);
#undef P
  quad(b, a, r0, r1, bb, col);
  quad(b, d, cc, r1, r0, scale3(col, 0.85f));
  tri(b, a, d, r0, scale3(col, 0.75f));
  tri(b, bb, r1, cc, scale3(col, 0.75f));
}

/* a pyramid roof */
static void spire(ab *b, float x, float y, float z, float w, float h, rgb col) {
  float hw = w * 0.5f;
  t3_vec3 tip = v3(x, y + h, z), a = v3(x - hw, y, z - hw), bb = v3(x + hw, y, z - hw), c = v3(x + hw, y, z + hw), d = v3(x - hw, y, z + hw);
  tri(b, a, tip, bb, col);
  tri(b, bb, tip, c, scale3(col, 0.9f));
  tri(b, c, tip, d, scale3(col, 0.8f));
  tri(b, d, tip, a, scale3(col, 0.9f));
}

/* a cylinder (or cone when r1 = 0) of n sides, smooth-shaded sides */
static void cyl(ab *b, float x, float y, float z, float r0, float r1, float h, int n, rgb col) {
  int base = b->nv;
  float slope = (r0 - r1) / h;
  for (int i = 0; i <= n; i++) {
    float a = 6.2831853f * (float)i / (float)n, ca = cosf(a), sa = sinf(a);
    t3_vec3 nr = norm(v3(ca, slope, sa));
    vert(b, v3(x + ca * r0, y, z + sa * r0), nr, col, 0, 0);
    vert(b, v3(x + ca * r1, y + h, z + sa * r1), nr, scale3(col, 1.05f), 0, 0);
  }
  for (int i = 0; i < n; i++) {
    int a = base + 2 * i;
    tri_idx(b, a, a + 1, a + 3);
    tri_idx(b, a, a + 3, a + 2);
  }
  if (r1 > 0) {
    int c = vert(b, v3(x, y + h, z), v3(0, 1, 0), col, 0, 0);
    for (int i = 0; i < n; i++) {
      float a0 = 6.2831853f * (float)i / (float)n, a1 = 6.2831853f * (float)(i + 1) / (float)n;
      int p0 = vert(b, v3(x + cosf(a0) * r1, y + h, z + sinf(a0) * r1), v3(0, 1, 0), col, 0, 0);
      int p1 = vert(b, v3(x + cosf(a1) * r1, y + h, z + sinf(a1) * r1), v3(0, 1, 0), col, 0, 0);
      tri_idx(b, c, p1, p0);
    }
  }
}

/* a soft lump (a tree crown, a sheep): a squashed sphere of rings */
static void blob(ab *b, float x, float y, float z, float rx, float ry, float rz, rgb col, rgb top) {
  const int R = 5, S = 9;
  int base = b->nv;
  for (int i = 0; i <= R; i++) {
    float t = (float)i / (float)R, ph = 3.14159265f * t, sp = sinf(ph), cp = cosf(ph);
    rgb c = mix3(top, col, t);
    for (int j = 0; j <= S; j++) {
      float th = 6.2831853f * (float)j / (float)S;
      t3_vec3 n = v3(sp * cosf(th), cp, sp * sinf(th));
      vert(b, v3(x + rx * n.x, y + ry * n.y, z + rz * n.z), norm(v3(n.x / rx, n.y / ry, n.z / rz)), c, 0, 0);
    }
  }
  for (int i = 0; i < R; i++)
    for (int j = 0; j < S; j++) {
      int a = base + i * (S + 1) + j, c = a + S + 1;
      tri_idx(b, a, a + 1, c + 1);
      tri_idx(b, a, c + 1, c);
    }
}

t3_geometry *ab_finish(ab *b) {
  if (b->nv == 0) return NULL;
  t3_geometry *g = t3_geometry_new();
  t3_attribute *a = t3_attribute_new(T3_FLOAT32, b->pos, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, a);
  t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->nrm, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, a);
  t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->col, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, a);
  t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, a);
  t3_release(a);
  a = t3_attribute_new(T3_UINT32, b->idx, b->ni, 1);
  t3_geometry_set_index(g, a);
  t3_release(a);
  t3_geometry_compute_bounding_box(g);
  t3_geometry_compute_bounding_sphere(g);
  ab_free(b);
  return g;
}

/* ── what stands on a tile ───────────────────────────────────────────── */

static const rgb STONE = { 0.66f, 0.62f, 0.55f }, STONE_DK = { 0.50f, 0.47f, 0.42f };

/* town walls: the town's edge traced where its strength crosses zero (marching squares), each piece a short wall
 * with a walk on top, a round tower now and then */
static void walls(ab *b, int k, uint32_t seed) {
  const int N = 40;
  float f[41][41];
  for (int y = 0; y <= N; y++)
    for (int x = 0; x <= N; x++) f[y][x] = wm_town_field(k, (float)x / N, (float)y / N);
  int piece = 0;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float c[4] = { f[y][x], f[y][x + 1], f[y + 1][x + 1], f[y + 1][x] };
      float cu[4] = { (float)x / N, (float)(x + 1) / N, (float)(x + 1) / N, (float)x / N };
      float cv[4] = { (float)y / N, (float)y / N, (float)(y + 1) / N, (float)(y + 1) / N };
      t3_vec3 pts[4];
      int np = 0;
      for (int e = 0; e < 4 && np < 4; e++) {
        int a = e, d = (e + 1) & 3;
        if ((c[a] > 0) == (c[d] > 0)) continue;
        float t = c[a] / (c[a] - c[d]);
        pts[np++] = v3(mixf(cu[a], cu[d], t) - 0.5f, 0, mixf(cv[a], cv[d], t) - 0.5f);
      }
      for (int s = 0; s + 1 < np; s += 2) {
        t3_vec3 p0 = pts[s], p1 = pts[s + 1];
        float dx = p1.x - p0.x, dz = p1.z - p0.z, len = sqrtf(dx * dx + dz * dz);
        if (len < 1e-4f) continue;
        float yaw = -atan2f(dz, dx);
        float mx = (p0.x + p1.x) * 0.5f, mz = (p0.z + p1.z) * 0.5f;
        float sh = 0.92f + 0.12f * hashf(x, y, seed);
        box(b, mx, 0, mz, len + 0.012f, 0.085f, 0.03f, yaw, scale3(STONE, sh));
        if ((piece & 1) == 0) box(b, mx, 0.085f, mz, len * 0.45f, 0.018f, 0.032f, yaw, scale3(STONE, sh * 0.95f));
        if (hash3(x, y, seed + 5) % 23 == 0) {
          cyl(b, mx, 0, mz, 0.035f, 0.032f, 0.13f, 10, scale3(STONE_DK, 1.1f));
          cyl(b, mx, 0.13f, mz, 0.04f, 0.0f, 0.06f, 10, (rgb){ 0.46f, 0.24f, 0.18f });
        }
        piece++;
      }
    }
}

static const rgb WALLS[4] = { { 0.92f, 0.88f, 0.78f }, { 0.86f, 0.80f, 0.68f }, { 0.78f, 0.70f, 0.58f }, { 0.94f, 0.92f, 0.86f } };
static const rgb ROOFS[4] = { { 0.66f, 0.28f, 0.19f }, { 0.58f, 0.24f, 0.17f }, { 0.70f, 0.33f, 0.21f }, { 0.40f, 0.40f, 0.44f } };

/* near where a warden stands on one of the kind's segments (a plaza or clearing is kept there) */
static bool near_anchor(int k, float u, float v, float r) {
  for (int s = 0; s < wm_kinds[k].nseg; s++) {
    const wm_seg *g = &wm_kinds[k].seg[s];
    if (g->type == WM_SEG_LANE) continue;
    if ((u - g->au) * (u - g->au) + (v - g->av) * (v - g->av) < r * r) return true;
  }
  return false;
}

/* houses on a jittered grid inside the town, clear of the walls and of the plaza, gables every way */
static void houses(ab *b, int k, uint32_t seed) {
  const float step = 0.13f;
  int n = 0;
  for (int gy = 0; gy < 8; gy++)
    for (int gx = 0; gx < 8; gx++) {
      float u = 0.04f + step * ((float)gx + 0.2f + 0.6f * hashf(gx, gy, seed)), v = 0.04f + step * ((float)gy + 0.2f + 0.6f * hashf(gx, gy, seed + 1));
      if (u > 0.96f || v > 0.96f) continue;
      float t = wm_town_field(k, u, v);
      if (t < 0.055f || wm_lane_dist(k, u, v, NULL) < 0.08f || near_anchor(k, u, v, 0.1f)) continue;
      uint32_t h = hash3(gx, gy, seed + 2);
      if ((h & 3) == 0) continue; /* a yard */
      float yaw = (h >> 3 & 1) ? 1.5708f : 0;
      yaw += ((float)((h >> 4) & 15) / 15.0f - 0.5f) * 0.3f;
      float w = 0.075f + 0.03f * (float)((h >> 8) & 7) / 7.0f, d = 0.055f + 0.015f * (float)((h >> 11) & 3) / 3.0f;
      float ht = 0.045f + 0.03f * (float)((h >> 13) & 3) / 3.0f;
      if (t > 0.16f && ((h >> 15) & 7) == 0) ht += 0.03f;
      rgb wc = WALLS[(h >> 17) & 3], rc = ROOFS[((h >> 19) & 7) < 6 ? (h >> 22) % 3 : 3];
      box(b, u - 0.5f, 0, v - 0.5f, w, ht, d, yaw, wc);
      roof(b, u - 0.5f, ht, v - 0.5f, w, d, d * 0.75f, yaw, rc);
      n++;
    }
  /* a tall stone hall in a big town */
  if (n > 6) {
    float bu = 0.5f, bv = 0.5f, bt = -1;
    for (int i = 0; i < 40; i++) {
      float u = 0.2f + 0.6f * hashf(i, 3, seed), v = 0.2f + 0.6f * hashf(i, 4, seed), t = wm_town_field(k, u, v);
      if (t > bt && wm_lane_dist(k, u, v, NULL) > 0.12f) bt = t, bu = u, bv = v;
    }
    if (bt > 0.12f) {
      box(b, bu - 0.5f, 0, bv - 0.5f, 0.08f, 0.15f, 0.08f, 0.2f, (rgb){ 0.74f, 0.70f, 0.62f });
      spire(b, bu - 0.5f, 0.15f, bv - 0.5f, 0.095f, 0.09f, (rgb){ 0.34f, 0.36f, 0.42f });
    }
  }
}

static bool open_ground(int k, float u, float v, float clear) {
  if (u < 0.07f || v < 0.07f || u > 0.93f || v > 0.93f) return false;
  if (wm_town_field(k, u, v) > -clear) return false;
  if (wm_lane_dist(k, u, v, NULL) < 0.06f + clear) return false;
  if (wm_kinds[k].chapel && hypotf(u - 0.5f, v - 0.52f) < 0.26f + clear) return false;
  if (wm_in_square(k, u, v)) return false;
  if (near_anchor(k, u, v, 0.08f)) return false;
  return true;
}

static void tree(ab *b, float x, float z, uint32_t h) {
  float s = 0.85f + 0.4f * (float)(h & 255) / 255.0f;
  rgb trunk = { 0.36f, 0.25f, 0.16f };
  static const rgb LEAF[4] = { { 0.18f, 0.38f, 0.14f }, { 0.24f, 0.44f, 0.16f }, { 0.30f, 0.42f, 0.12f }, { 0.16f, 0.32f, 0.16f } };
  rgb leaf = LEAF[(h >> 8) & 3];
  if ((h >> 10) % 3 == 0) { /* a fir */
    cyl(b, x, 0, z, 0.012f * s, 0.01f * s, 0.05f * s, 6, trunk);
    cyl(b, x, 0.035f * s, z, 0.06f * s, 0.0f, 0.1f * s, 8, scale3(leaf, 0.8f));
    cyl(b, x, 0.08f * s, z, 0.045f * s, 0.0f, 0.09f * s, 8, scale3(leaf, 0.9f));
  } else { /* a round broadleaf */
    cyl(b, x, 0, z, 0.013f * s, 0.01f * s, 0.07f * s, 6, trunk);
    blob(b, x, 0.1f * s, z, 0.06f * s, 0.055f * s, 0.06f * s, scale3(leaf, 0.75f), scale3(leaf, 1.25f));
    blob(b, x + 0.03f * s, 0.13f * s, z - 0.01f * s, 0.035f * s, 0.035f * s, 0.035f * s, scale3(leaf, 0.9f), scale3(leaf, 1.35f));
  }
}

static void sheep(ab *b, float x, float z, float yaw) {
  rgb wool = { 0.93f, 0.91f, 0.86f }, face = { 0.18f, 0.16f, 0.15f };
  float c = cosf(yaw), s = sinf(yaw);
  blob(b, x, 0.028f, z, 0.026f, 0.02f, 0.02f, scale3(wool, 0.85f), wool);
  box(b, x + c * 0.03f, 0.022f, z - s * 0.03f, 0.016f, 0.016f, 0.014f, yaw, face);
  for (int i = 0; i < 4; i++) {
    float lx = (i & 1 ? 0.014f : -0.014f), lz = (i & 2 ? 0.01f : -0.01f);
    box(b, x + lx * c + lz * s, 0, z - lx * s + lz * c, 0.006f, 0.012f, 0.006f, yaw, face);
  }
}

static void chapel(ab *b) {
  rgb wall = { 0.93f, 0.90f, 0.83f }, rf = { 0.38f, 0.40f, 0.46f }, door = { 0.30f, 0.20f, 0.12f };
  float cx = 0, cz = 0.02f;
  box(b, cx, 0, cz - 0.02f, 0.16f, 0.13f, 0.26f, 0, wall);
  roof(b, cx, 0.13f, cz - 0.02f, 0.26f, 0.16f, 0.1f, 1.5708f, rf);
  box(b, cx, 0, cz + 0.13f, 0.1f, 0.27f, 0.08f, 0, scale3(wall, 0.96f));
  spire(b, cx, 0.27f, cz + 0.13f, 0.11f, 0.16f, rf);
  box(b, cx, 0, cz + 0.172f, 0.04f, 0.07f, 0.004f, 0, door);
  box(b, cx, 0.17f, cz + 0.172f, 0.035f, 0.045f, 0.004f, 0, (rgb){ 0.25f, 0.3f, 0.42f });
  /* a low churchyard wall round it */
  for (int i = 0; i < 18; i++) {
    float a0 = 6.2831853f * (float)i / 18, a1 = 6.2831853f * (float)(i + 1) / 18;
    if (i == 4) continue; /* the gate, toward the south */
    float x0 = cosf(a0) * 0.24f, z0 = 0.02f + sinf(a0) * 0.24f, x1 = cosf(a1) * 0.24f, z1 = 0.02f + sinf(a1) * 0.24f;
    float dx = x1 - x0, dz = z1 - z0;
    box(b, (x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f, sqrtf(dx * dx + dz * dz) + 0.004f, 0.025f, 0.012f, -atan2f(dz, dx), STONE);
  }
}

static void well(ab *b) {
  cyl(b, 0, 0, 0, 0.04f, 0.04f, 0.035f, 12, STONE);
  cyl(b, 0, 0.034f, 0, 0.03f, 0.03f, 0.002f, 12, (rgb){ 0.12f, 0.2f, 0.28f });
  box(b, -0.035f, 0, 0, 0.008f, 0.08f, 0.008f, 0, (rgb){ 0.36f, 0.25f, 0.16f });
  box(b, 0.035f, 0, 0, 0.008f, 0.08f, 0.008f, 0, (rgb){ 0.36f, 0.25f, 0.16f });
  roof(b, 0, 0.08f, 0, 0.09f, 0.06f, 0.03f, 0, (rgb){ 0.48f, 0.22f, 0.17f });
}

static void banner(ab *b, int k) {
  /* on the town's strongest open point, a tall pole and a big two-colour flag that reads from across the room */
  float bu = 0.5f, bv = 0.5f, bt = -1;
  for (int y = 0; y < 20; y++)
    for (int x = 0; x < 20; x++) {
      float u = 0.1f + 0.8f * (float)x / 19, v = 0.1f + 0.8f * (float)y / 19, t = wm_town_field(k, u, v);
      if (wm_lane_dist(k, u, v, NULL) < 0.1f) continue;
      t -= 0.02f * hypotf(u - 0.5f, v - 0.5f);
      if (t > bt) bt = t, bu = u, bv = v;
    }
  float x = bu - 0.5f + 0.06f, z = bv - 0.5f;
  cyl(b, x, 0, z, 0.006f, 0.005f, 0.3f, 6, (rgb){ 0.30f, 0.22f, 0.14f });
  box(b, x + 0.055f, 0.2f, z, 0.1f, 0.09f, 0.006f, 0, (rgb){ 0.14f, 0.26f, 0.62f });
  box(b, x + 0.055f, 0.235f, z + 0.0f, 0.1f, 0.02f, 0.008f, 0, (rgb){ 0.95f, 0.78f, 0.22f });
  cyl(b, x, 0.3f, z, 0.012f, 0.0f, 0.02f, 6, (rgb){ 0.95f, 0.78f, 0.22f });
}

t3_geometry *art_tile_props(int k, uint32_t seed) {
  ab b = { 0 };
  int nt = 0;
  for (int e = 0; e < 4; e++) nt += wm_kinds[k].edge[e] == WM_EDGE_TOWN;
  if (nt) {
    walls(&b, k, seed);
    houses(&b, k, seed);
    if (wm_kinds[k].banner) banner(&b, k);
  }
  if (wm_kinds[k].chapel) chapel(&b);
  if (wm_in_square(k, 0.5f, 0.5f)) well(&b);
  /* the meadows: a few trees (more on quiet tiles), sheep on the open grass, a hay rick now and then */
  int trees = (int)(hash3(k, 1, seed) % 4) + (nt ? 1 : 3);
  int placed = 0;
  for (int i = 0; i < 40 && placed < trees; i++) {
    float u = hashf(i, 11, seed), v = hashf(i, 12, seed);
    if (!open_ground(k, u, v, 0.05f)) continue;
    tree(&b, u - 0.5f, v - 0.5f, hash3(i, 13, seed));
    placed++;
    /* a small copse: a second tree close by */
    float u2 = u + 0.06f * (hashf(i, 14, seed) - 0.5f) * 2, v2 = v + 0.06f * (hashf(i, 15, seed) - 0.5f) * 2;
    if ((hash3(i, 16, seed) & 1) && open_ground(k, u2, v2, 0.03f)) tree(&b, u2 - 0.5f, v2 - 0.5f, hash3(i, 17, seed));
  }
  int flock = (int)(hash3(k, 2, seed) % 3);
  for (int i = 0; i < 30 && flock > 0; i++) {
    float u = hashf(i, 21, seed), v = hashf(i, 22, seed);
    if (!open_ground(k, u, v, 0.03f)) continue;
    for (int j = 0; j < 2 + (int)(hash3(i, 23, seed) % 2); j++) {
      float su = u + 0.05f * (hashf(i * 4 + j, 24, seed) - 0.5f) * 2, sv = v + 0.05f * (hashf(i * 4 + j, 25, seed) - 0.5f) * 2;
      if (open_ground(k, su, sv, 0.0f)) sheep(&b, su - 0.5f, sv - 0.5f, 6.28f * hashf(i * 4 + j, 26, seed));
    }
    flock = 0;
  }
  if (hash3(k, 3, seed) % 4 == 0)
    for (int i = 0; i < 20; i++) {
      float u = hashf(i, 31, seed), v = hashf(i, 32, seed);
      if (!open_ground(k, u, v, 0.03f)) continue;
      cyl(&b, u - 0.5f, 0, v - 0.5f, 0.03f, 0.022f, 0.045f, 10, (rgb){ 0.78f, 0.64f, 0.32f });
      cyl(&b, u - 0.5f, 0.045f, v - 0.5f, 0.022f, 0.0f, 0.025f, 10, (rgb){ 0.84f, 0.70f, 0.36f });
      break;
    }
  /* stones by the lanes */
  for (int i = 0; i < 6; i++) {
    float u = hashf(i, 41, seed), v = hashf(i, 42, seed);
    float d = wm_lane_dist(k, u, v, NULL);
    if (d < 0.065f || d > 0.09f || wm_town_field(k, u, v) > -0.02f || u < 0.04f || v < 0.04f || u > 0.96f || v > 0.96f) continue;
    blob(&b, u - 0.5f, 0.004f, v - 0.5f, 0.012f, 0.008f, 0.01f, STONE_DK, STONE);
  }
  return ab_finish(&b);
}

t3_geometry *art_warden(void) {
  /* a little cloaked figure: a flared cloak, shoulders, a hooded head; about a fifth of a tile tall */
  ab b = { 0 };
  rgb w = { 1, 1, 1 };
  cyl(&b, 0, 0, 0, 0.07f, 0.065f, 0.014f, 20, scale3(w, 0.75f));
  cyl(&b, 0, 0, 0, 0.06f, 0.05f, 0.012f, 16, scale3(w, 0.8f));
  cyl(&b, 0, 0.012f, 0, 0.05f, 0.028f, 0.12f, 16, w);
  blob(&b, 0, 0.13f, 0, 0.034f, 0.022f, 0.03f, w, w);
  blob(&b, 0, 0.17f, 0, 0.03f, 0.032f, 0.03f, scale3(w, 0.95f), w);
  cyl(&b, 0, 0.175f, 0, 0.032f, 0.0f, 0.05f, 12, scale3(w, 0.9f));
  return ab_finish(&b);
}

void art_slab(float half, float h, t3_geometry **top, t3_geometry **sides) {
  ab b = { 0 };
  /* the painted top: u east, v south; a hair inside the edge so the earth shows a bevel */
  float t = half - 0.006f;
  int i0 = vert(&b, v3(-t, h, -t), v3(0, 1, 0), (rgb){ 1, 1, 1 }, 0, 0);
  int i1 = vert(&b, v3(-t, h, t), v3(0, 1, 0), (rgb){ 1, 1, 1 }, 0, 1);
  int i2 = vert(&b, v3(t, h, t), v3(0, 1, 0), (rgb){ 1, 1, 1 }, 1, 1);
  int i3 = vert(&b, v3(t, h, -t), v3(0, 1, 0), (rgb){ 1, 1, 1 }, 1, 0);
  tri_idx(&b, i0, i1, i2);
  tri_idx(&b, i0, i2, i3);
  *top = ab_finish(&b);
  /* the earth under it: a turf rim, then soil, and the bevel up to the painted top */
  rgb turf = { 0.26f, 0.38f, 0.16f }, soil = { 0.36f, 0.26f, 0.17f }, deep = { 0.26f, 0.19f, 0.13f };
  float r = h - 0.025f;
  for (int s = 0; s < 4; s++) {
    float c = s == 0 ? 1.0f : s == 1 ? 0 : s == 2 ? -1.0f : 0, d = s == 1 ? 1.0f : s == 3 ? -1.0f : 0;
    /* the side facing (c, d): corners along it */
    t3_vec3 a0 = v3(c * half - d * half, 0, d * half + c * half), a1 = v3(c * half + d * half, 0, d * half - c * half);
    t3_vec3 m0 = v3(a0.x, r, a0.z), m1 = v3(a1.x, r, a1.z);
    t3_vec3 e0 = v3(a0.x, h - 0.004f, a0.z), e1 = v3(a1.x, h - 0.004f, a1.z);
    t3_vec3 k0 = v3(c * t - d * t, h, d * t + c * t), k1 = v3(c * t + d * t, h, d * t - c * t);
    quad(&b, a0, a1, m1, m0, deep);
    quad(&b, m0, m1, e1, e0, soil);
    quad(&b, e0, e1, k1, k0, turf);
  }
  quad(&b, v3(-half, 0, -half), v3(half, 0, -half), v3(half, 0, half), v3(-half, 0, half), deep);
  *sides = ab_finish(&b);
}
