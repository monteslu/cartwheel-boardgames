/* Cinder Run's painted textures, made in code at load (no image files): the road's sections (packed black sand with
 * worn tyre tracks, faded lane paint, a cell grid so every square reads, the loose cinder at both edges), the finish
 * section's chequered line, the ash dunes around the road, boulder stone, an ash slick and a lava vent's cracks.
 * Deterministic (integer hashing), so every host paints the same road. */
#include "art.h"

#include <math.h>
#include <stdlib.h>

#include "rules.h"

static uint32_t hash2(int x, int y, uint32_t seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd2(int x, int y, uint32_t seed) { return (float)(hash2(x, y, seed) & 0xffffff) / 16777216.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static float vnoise(float x, float y, uint32_t seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = smooth(x - (float)xi), fy = smooth(y - (float)yi);
  float a = rnd2(xi, yi, seed), b = rnd2(xi + 1, yi, seed), c = rnd2(xi, yi + 1, seed), d = rnd2(xi + 1, yi + 1, seed);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm(float x, float y, uint32_t seed, int oct) {
  float s = 0, amp = 0.5f, f = 1;
  for (int i = 0; i < oct; i++) s += vnoise(x * f, y * f, seed + (uint32_t)i * 17u) * amp, amp *= 0.5f, f *= 2.03f;
  return s;
}
static uint8_t srgb(float v) {
  v = v < 0 ? 0 : v > 1 ? 1 : v;
  return (uint8_t)(powf(v, 1.0f / 2.2f) * 255.0f + 0.5f);
}
static void put(uint8_t *o, float r, float g, float b) { o[0] = srgb(r), o[1] = srgb(g), o[2] = srgb(b), o[3] = 255; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* the road: u along the rows (0..CR_SEC_ROWS cells), v across the lanes (0..CR_LANES cells) */
uint8_t *art_road(int w, int h, uint32_t seed, bool finish) {
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float u = ((float)i + 0.5f) / (float)w * CR_SEC_ROWS, v = ((float)j + 0.5f) / (float)h * CR_LANES;
      int lane = (int)v;
      float fu = u - floorf(u), fv = v - floorf(v);
      bool cinder = lane == 0 || lane == CR_LANES - 1;
      float n = fbm(u * 3.0f, v * 3.0f, seed, 5), fine = rnd2(i, j, seed + 3);
      float r, g, b;
      if (cinder) { /* loose cinder: lumpy charcoal clinker with rust and the odd ember */
        float lump = fbm(u * 9.0f, v * 9.0f, seed + 11, 3);
        float k = 0.035f + 0.07f * lump + 0.03f * fine;
        r = k * 1.25f, g = k * 0.95f, b = k * 0.85f;
        float rust = clampf((fbm(u * 2.0f, v * 4.0f, seed + 13, 3) - 0.55f) * 3, 0, 1);
        r = mixf(r, 0.16f, rust * 0.35f), g = mixf(g, 0.07f, rust * 0.35f), b = mixf(b, 0.04f, rust * 0.35f);
        if (fine > 0.9975f) r = 0.9f, g = 0.32f, b = 0.06f; /* an ember */
      } else { /* packed basalt grit, sun-faded, two dark tyre ruts down every lane, fine cracks */
        float k = 0.11f + 0.05f * n + 0.02f * fine;
        r = k * 1.1f, g = k * 1.0f, b = k * 0.92f;
        float rut = expf(-powf((fv - 0.28f) / 0.08f, 2)) + expf(-powf((fv - 0.72f) / 0.08f, 2));
        rut *= 0.55f + 0.45f * fbm(u * 5.0f, v * 0.7f, seed + 7, 2);
        r *= 1 - 0.32f * rut, g *= 1 - 0.32f * rut, b *= 1 - 0.3f * rut;
        float bleach = clampf((fbm(u * 0.7f, v * 0.7f, seed + 9, 3) - 0.45f) * 2.5f, 0, 1);
        r = mixf(r, 0.2f, bleach * 0.3f), g = mixf(g, 0.18f, bleach * 0.3f), b = mixf(b, 0.15f, bleach * 0.3f);
        float crack = clampf(1 - fabsf(fbm(u * 1.8f, v * 1.8f, seed + 15, 4) - 0.5f) * 40, 0, 1);
        r *= 1 - 0.35f * crack, g *= 1 - 0.35f * crack, b *= 1 - 0.35f * crack;
        /* the lane lines: one worn dash a row between the lanes, so rows and lanes read without a grid */
        float paint = 0;
        if (lane >= 1 && lane < CR_LANES - 2 && fv > 0.955f) paint = fu > 0.25f && fu < 0.75f ? 1.0f : 0.0f;
        if (lane >= 2 && lane < CR_LANES - 1 && fv < 0.045f) paint = fu > 0.25f && fu < 0.75f ? 1.0f : 0.0f;
        /* the shoulder lines: solid, with a short tick at each row's start */
        if ((lane == 1 && fv < 0.06f) || (lane == CR_LANES - 2 && fv > 0.94f)) paint = 1.0f;
        if ((lane == 1 && fv < 0.16f && fu < 0.05f) || (lane == CR_LANES - 2 && fv > 0.84f && fu < 0.05f)) paint = 1.0f;
        float wear = clampf(fbm(u * 5, v * 2, seed + 21, 3) * 1.4f - 0.15f, 0, 1);
        float coat = paint * (0.6f + 0.4f * wear) * 0.95f; /* worn, but still clear at the couch: rows and lanes read at 3:1 on the grit */
        r = mixf(r, 0.86f, coat), g = mixf(g, 0.72f, coat), b = mixf(b, 0.38f, coat);
      }
      if (finish && u > CR_SEC_ROWS - 0.5f) { /* the chequered line at the far edge */
        int cu = (int)floorf(u * 4), cv = (int)floorf(v * 4);
        float c = ((cu + cv) & 1) ? 0.72f : 0.03f;
        float wear = 0.85f + 0.15f * fine;
        r = c * wear, g = c * wear, b = c * wear * 0.95f;
      }
      put(px + ((size_t)j * (size_t)w + (size_t)i) * 4, r, g, b);
    }
  return px;
}

/* the road's glow (the emissive map): the cinder at both edges still smouldering, embers and thin hot seams that
 * breathe in the dark; black everywhere else */
uint8_t *art_road_glow(int w, int h, uint32_t seed) {
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float u = ((float)i + 0.5f) / (float)w * CR_SEC_ROWS, v = ((float)j + 0.5f) / (float)h * CR_LANES;
      int lane = (int)v;
      float g = 0;
      if (lane == 0 || lane == CR_LANES - 1) {
        float seam = clampf(1 - fabsf(fbm(u * 2.2f, v * 3.0f, seed + 31, 4) - 0.5f) * 16, 0, 1);
        float fine = rnd2(i, j, seed + 33);
        float patch = clampf((fbm(u * 1.3f, v * 1.3f, seed + 35, 3) - 0.45f) * 3, 0, 1);
        g = seam * patch * 0.8f + (fine > 0.996f ? 0.9f : 0);
      }
      uint8_t *o = px + ((size_t)j * (size_t)w + (size_t)i) * 4;
      put(o, g, g * g * 0.45f, g * g * g * 0.08f);
    }
  return px;
}

/* the scorched desert around the road: rust-red sand and ash, dark basalt flows, wind ripples, grit */
uint8_t *art_ground(int n) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = (float)i / (float)n, y = (float)j / (float)n;
      float broad = fbm(x * 3, y * 3, 51u, 5);
      float rip = 0.5f + 0.5f * sinf((y * 70.0f + fbm(x * 6, y * 6, 52u, 3) * 9.0f) * 6.2831853f / 3.0f);
      float grit = rnd2(i, j, 55u);
      float r = 0.30f + 0.1f * broad + 0.02f * rip + 0.03f * grit, g = 0.14f + 0.05f * broad + 0.012f * rip + 0.015f * grit,
            bl = 0.07f + 0.03f * broad + 0.01f * grit;
      float basalt = clampf((fbm(x * 2.2f + 4, y * 2.2f, 57u, 4) - 0.52f) * 4, 0, 1);
      r = mixf(r, 0.06f, basalt * 0.85f), g = mixf(g, 0.05f, basalt * 0.85f), bl = mixf(bl, 0.045f, basalt * 0.85f);
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, r, g, bl);
    }
  return px;
}

/* the sky over the badlands at dusk, painted on the backdrop behind the far edge: violet above, a hot orange band at
 * the horizon, ash streaks, two ranges of mountains and the volcano with its lava streams and plume (unlit: it is the
 * light). w x h, the horizon at the bottom quarter */
uint8_t *art_backdrop(int w, int h) {
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float x = (float)i / (float)w, y = (float)j / (float)h; /* y 0 at the top */
      float hz = 0.985f; /* the horizon */
      float t = clampf(y / hz, 0, 1);
      float r = mixf(0.16f, 1.0f, powf(t, 2.2f)), g = mixf(0.07f, 0.42f, powf(t, 2.8f)), b = mixf(0.22f, 0.12f, t);
      float sun = expf(-((x - 0.3f) * (x - 0.3f) * 30 + (y - 0.8f) * (y - 0.8f) * 90));
      r += sun * 0.9f, g += sun * 0.6f, b += sun * 0.25f;
      float streak = fbm(x * 3, y * 14, 201u, 4);
      float ash = clampf((streak - 0.5f) * 3, 0, 1) * (1 - t) * 0.6f;
      r = mixf(r, 0.2f, ash), g = mixf(g, 0.1f, ash), b = mixf(b, 0.12f, ash);
      /* the far range, hazy; the near range, dark; the volcano with its glowing streams */
      float far = hz - 0.14f - 0.08f * fbm(x * 6, 0.5f, 203u, 4);
      float near = hz - 0.05f - 0.06f * fbm(x * 9 + 3, 0.5f, 205u, 4);
      float vx = (x - 0.68f) / 0.16f, vol = hz - 0.36f * clampf(1 - fabsf(vx), 0, 1) - 0.02f;
      if (fabsf(vx) < 0.12f) vol = hz - 0.35f + 0.01f * fabsf(vx);
      if (y > far) r = mixf(r, 0.32f, 0.6f), g = mixf(g, 0.12f, 0.6f), b = mixf(b, 0.12f, 0.6f);
      if (y > fminf(vol, hz)) {
        r = 0.07f, g = 0.035f, b = 0.04f;
        float stream = clampf(1 - fabsf(fbm(x * 30, y * 4, 207u, 3) - 0.5f) * 18, 0, 1) * clampf(1 - fabsf(vx), 0, 1);
        r += stream * 1.2f, g += stream * 0.35f, b += stream * 0.05f;
      }
      if (y > near) r = 0.05f, g = 0.03f, b = 0.03f;
      /* the plume over the crater */
      float py = (vol - y);
      if (fabsf(vx) < 0.4f + py * 3 && py > 0 && py < 0.28f) {
        float pl = fbm(x * 8 - py * 3, y * 8, 209u, 4) * clampf(1 - py / 0.28f, 0, 1) * clampf(1 - fabsf(vx) / (0.4f + py * 3), 0, 1);
        r = mixf(r, 0.25f, pl * 0.8f), g = mixf(g, 0.12f, pl * 0.8f), b = mixf(b, 0.1f, pl * 0.8f);
      }
      put(px + ((size_t)j * (size_t)w + (size_t)i) * 4, r, g, b);
    }
  return px;
}

/* boulder stone: dark basalt with lighter weathering */
uint8_t *art_stone(int n) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = (float)i / (float)n * 4, y = (float)j / (float)n * 4;
      float k = 0.07f + 0.09f * fbm(x * 2, y * 2, 71u, 5) + 0.03f * rnd2(i, j, 73u);
      float vein = clampf(1 - fabsf(fbm(x, y, 75u, 4) - 0.5f) * 14, 0, 1);
      k += vein * 0.06f;
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, k * 1.05f, k, k * 0.96f);
    }
  return px;
}

/* an ash slick: pale powdery ash in soft drifts (rgb), its edge faded out (alpha) */
uint8_t *art_slick(int n) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = ((float)i + 0.5f) / (float)n * 2 - 1, y = ((float)j + 0.5f) / (float)n * 2 - 1;
      float r = sqrtf(x * x + y * y) + 0.25f * (fbm(x * 2 + 3, y * 2 + 3, 81u, 4) - 0.5f);
      float a = clampf((0.95f - r) / 0.25f, 0, 1);
      float k = 0.45f + 0.25f * fbm(x * 5, y * 5, 83u, 4);
      uint8_t *o = px + ((size_t)j * (size_t)n + (size_t)i) * 4;
      put(o, k, k * 0.97f, k * 0.93f);
      o[3] = (uint8_t)(a * 255.0f);
    }
  return px;
}

/* a lava vent: a black crust split by glowing cracks (the glow is the emissive map; rgb: the crust) */
uint8_t *art_vent(int n, bool glow) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = ((float)i + 0.5f) / (float)n * 2 - 1, y = ((float)j + 0.5f) / (float)n * 2 - 1;
      float r = sqrtf(x * x + y * y);
      float w = fbm(x * 3 + 5, y * 3 + 5, 91u, 4);
      float crack = clampf(1 - fabsf(w - 0.5f) * (12 + 10 * r), 0, 1) * clampf((1 - r) * 2.2f, 0, 1);
      float core = clampf((0.35f - r) / 0.35f, 0, 1);
      float heat = fmaxf(crack, core * 0.8f);
      uint8_t *o = px + ((size_t)j * (size_t)n + (size_t)i) * 4;
      if (glow) put(o, heat * 1.0f, heat * heat * 0.35f, heat * heat * heat * 0.05f);
      else {
        float k = 0.03f + 0.04f * fbm(x * 8, y * 8, 93u, 3);
        put(o, mixf(k, 0.9f, heat), mixf(k, 0.3f, heat), mixf(k, 0.05f, heat));
      }
      o[3] = 255;
    }
  return px;
}

/* a patch of loose cinder on the road: lumpy charcoal clinker (rgb), its edge broken up (alpha) */
uint8_t *art_cinder(int n) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = ((float)i + 0.5f) / (float)n * 2 - 1, y = ((float)j + 0.5f) / (float)n * 2 - 1;
      float r = fmaxf(fabsf(x), fabsf(y)) + 0.2f * (fbm(x * 3 + 7, y * 3 + 7, 101u, 4) - 0.5f);
      float a = clampf((1.02f - r) / 0.18f, 0, 1);
      float lump = fbm(x * 7, y * 7, 103u, 3), fine = rnd2(i, j, 105u);
      float k = 0.03f + 0.07f * lump + 0.03f * fine;
      uint8_t *o = px + ((size_t)j * (size_t)n + (size_t)i) * 4;
      if (fine > 0.997f) put(o, 0.9f, 0.32f, 0.06f);
      else put(o, k * 1.25f, k * 0.95f, k * 0.85f);
      o[3] = (uint8_t)(a * 255.0f);
    }
  return px;
}
