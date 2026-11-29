/* Northlight Fair: the drawn art (art.h). Plain cw_r2d shapes: every concave shape is built from convex parts. */
#include "art.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"

#define PI 3.14159265f

static cw_font F_DISPLAY, F_TEXT;
void nf_art_fonts(cw_font display, cw_font text) { F_DISPLAY = display, F_TEXT = text; }
cw_font nf_art_display(void) { return F_DISPLAY; }
cw_font nf_art_text(void) { return F_TEXT; }

static const uint32_t KIND_RGB[NF_KINDS] = {
  [NF_AMBER] = 0xe39a2bff, [NF_BANNER] = 0x7d3fa8ff, [NF_FIELD] = 0x5f8f24ff, [NF_RAIN] = 0x2f74c9ff,
  [NF_CRAFT0] = 0xc2452fff, [NF_CRAFT0 + 1] = 0x4e5a66ff, [NF_CRAFT0 + 2] = 0xb8662aff, [NF_CRAFT0 + 3] = 0x8a5a2bff,
  [NF_CRAFT0 + 4] = 0xc48f1eff,
  [NF_LAND0] = 0x2f5f86ff, [NF_LAND0 + 1] = 0x5a6670ff, [NF_LAND0 + 2] = 0x3d6f6aff, [NF_LAND0 + 3] = 0x4b4f7aff,
  [NF_LAND0 + 4] = 0x6a5a3aff, [NF_LAND0 + 5] = 0x2e6a8eff, [NF_LAND0 + 6] = 0x6b6b5eff, [NF_LAND0 + 7] = 0xb4512aff,
  [NF_LIGHT] = 0x3fd9a0ff, [NF_FEUD] = 0xd8433aff, [NF_FROST] = 0x9fd6f2ff, [NF_RAID] = 0xe8662fff, [NF_STORM] = 0xf2d24aff,
};
cw_color nf_kind_color(int kind, float a) {
  cw_color c = cw_hex(KIND_RGB[kind]);
  c.a = a;
  return c;
}

static const char *const WORD[NF_KINDS] = {
  "Amber", "Banner", "Field", "Rain", "Loom", "Forge", "Pots", "Carving", "Brew",
  "Hall", "Stone", "Bridge", "Tower", "Mill", "Pier", "Cairn", "Beacon",
  "Light", "Feud", "Frost", "Raid", "Storm",
};
const char *nf_tile_word(int kind) { return kind >= 0 && kind < NF_KINDS ? WORD[kind] : "?"; }

cw_text_metrics nf_text(cw_font f, const char *s, float x, float y, float size, cw_color col, cw_text_align al) {
  cw_text_style st = { .size = size, .color = col, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float dx = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  return cw_r2d_text(f, s, cw_v2(x + dx, y), &st);
}

static cw_color shade(cw_color c, float k) { return cw_rgba(fminf(1, c.r * k), fminf(1, c.g * k), fminf(1, c.b * k), c.a); }
static cw_vec2 P(cw_vec2 c, float r, float x, float y) { return cw_v2(c.x + r * x, c.y + r * y); }
static void tri(cw_vec2 a, cw_vec2 b, cw_vec2 c, cw_color col) {
  cw_vec2 t[3] = { a, b, c };
  cw_r2d_polygon(t, 3, col);
}
static void quad(cw_vec2 a, cw_vec2 b, cw_vec2 c, cw_vec2 d, cw_color col) {
  cw_vec2 q[4] = { a, b, c, d };
  cw_r2d_polygon(q, 4, col);
}
static void box(cw_vec2 c, float r, float x0, float y0, float x1, float y1, cw_color col) {
  cw_r2d_rect(cw_rect_make(c.x + r * x0, c.y + r * y0, r * (x1 - x0), r * (y1 - y0)), col);
}
static void line(cw_vec2 c, float r, float x0, float y0, float x1, float y1, float w, cw_color col) {
  cw_r2d_line(P(c, r, x0, y0), P(c, r, x1, y1), w * r, col);
}

void nf_icon(int kind, cw_vec2 c, float r, float a) {
  cw_color k = nf_kind_color(kind, a), dk = shade(k, 0.6f), lt = shade(k, 1.35f);
  cw_color white = cw_rgba(1, 1, 1, a), ink = cw_rgba(0.12f, 0.09f, 0.07f, a);
  switch (kind) {
  case NF_AMBER: { /* a cut gem: a hexagon with a light facet */
    cw_vec2 h[6];
    for (int i = 0; i < 6; i++) h[i] = P(c, r, 0.86f * cosf(PI / 6 + i * PI / 3), 0.86f * sinf(PI / 6 + i * PI / 3));
    cw_r2d_polygon(h, 6, k);
    tri(P(c, r, 0, 0), h[3], h[4], lt);
    tri(P(c, r, 0, 0), h[4], h[5], shade(k, 1.15f));
    tri(P(c, r, 0, 0), h[0], h[1], dk);
    cw_r2d_polygon_lines(h, 6, 0.07f * r, dk);
    break;
  }
  case NF_BANNER: /* a pole and a swallow-tailed flag */
    line(c, r, -0.55f, -0.85f, -0.55f, 0.9f, 0.12f, ink);
    quad(P(c, r, -0.5f, -0.8f), P(c, r, 0.8f, -0.8f), P(c, r, 0.4f, -0.32f), P(c, r, -0.5f, -0.32f), k);
    quad(P(c, r, -0.5f, -0.32f), P(c, r, 0.4f, -0.32f), P(c, r, 0.8f, 0.16f), P(c, r, -0.5f, 0.16f), k);
    cw_r2d_circle(P(c, r, -0.05f, -0.33f), 0.2f * r, 20, lt);
    cw_r2d_circle(P(c, r, -0.55f, -0.88f), 0.09f * r, 12, ink);
    break;
  case NF_FIELD: /* a strip field with furrows and an ear of grain */
    quad(P(c, r, -0.9f, 0.1f), P(c, r, 0.9f, 0.1f), P(c, r, 0.75f, 0.85f), P(c, r, -0.75f, 0.85f), k);
    for (int i = 0; i < 4; i++) line(c, r, -0.65f + 0.42f * i, 0.2f, -0.55f + 0.38f * i, 0.78f, 0.06f, dk);
    line(c, r, 0, 0.1f, 0, -0.8f, 0.08f, cw_rgba(0.75f, 0.58f, 0.2f, a));
    for (int i = 0; i < 4; i++) {
      float y = -0.75f + 0.2f * i;
      cw_r2d_circle(P(c, r, -0.14f, y), 0.11f * r, 10, cw_rgba(0.86f, 0.68f, 0.25f, a));
      cw_r2d_circle(P(c, r, 0.14f, y + 0.08f), 0.11f * r, 10, cw_rgba(0.86f, 0.68f, 0.25f, a));
    }
    break;
  case NF_RAIN: /* a drop */
    tri(P(c, r, 0, -0.9f), P(c, r, -0.52f, 0.12f), P(c, r, 0.52f, 0.12f), k);
    cw_r2d_circle(P(c, r, 0, 0.28f), 0.58f * r, 28, k);
    cw_r2d_circle(P(c, r, -0.2f, 0.25f), 0.16f * r, 14, lt);
    break;
  case NF_CRAFT0: /* loom: a woven square */
    box(c, r, -0.7f, -0.7f, 0.7f, 0.7f, k);
    for (int i = 0; i < 4; i++) {
      box(c, r, -0.7f + 0.35f * i + 0.05f, -0.7f, -0.7f + 0.35f * i + 0.15f, 0.7f, lt);
      box(c, r, -0.7f, -0.7f + 0.35f * i + 0.2f, 0.7f, -0.7f + 0.35f * i + 0.28f, dk);
    }
    break;
  case NF_CRAFT0 + 1: /* forge: an anvil */
    quad(P(c, r, -0.85f, -0.45f), P(c, r, 0.75f, -0.45f), P(c, r, 0.55f, -0.1f), P(c, r, -0.45f, -0.1f), k);
    tri(P(c, r, 0.75f, -0.45f), P(c, r, 1.0f, -0.45f), P(c, r, 0.75f, -0.2f), k);
    box(c, r, -0.22f, -0.1f, 0.22f, 0.45f, dk);
    quad(P(c, r, -0.55f, 0.45f), P(c, r, 0.55f, 0.45f), P(c, r, 0.7f, 0.75f), P(c, r, -0.7f, 0.75f), k);
    cw_r2d_circle(P(c, r, 0.3f, -0.8f), 0.12f * r, 10, cw_rgba(1, 0.6f, 0.15f, a));
    break;
  case NF_CRAFT0 + 2: /* pottery: a jar */
    cw_r2d_circle(P(c, r, 0, 0.22f), 0.6f * r, 28, k);
    box(c, r, -0.3f, -0.75f, 0.3f, -0.2f, k);
    box(c, r, -0.42f, -0.85f, 0.42f, -0.68f, dk);
    box(c, r, -0.55f, 0.1f, 0.55f, 0.22f, lt);
    break;
  case NF_CRAFT0 + 3: /* carving: a knife over a block */
    box(c, r, -0.8f, 0.25f, 0.6f, 0.8f, k);
    line(c, r, -0.8f, 0.25f, 0.6f, 0.25f, 0.06f, dk);
    quad(P(c, r, -0.1f, -0.9f), P(c, r, 0.12f, -0.9f), P(c, r, 0.4f, 0.1f), P(c, r, 0.2f, 0.12f), cw_rgba(0.82f, 0.84f, 0.86f, a));
    box(c, r, -0.16f, -0.92f, 0.16f, -0.62f, dk);
    break;
  case NF_CRAFT0 + 4: /* brewing: a mug with foam */
    box(c, r, -0.55f, -0.45f, 0.35f, 0.8f, k);
    cw_r2d_circle_lines(P(c, r, 0.4f, 0.15f), 0.3f * r, 0.12f * r, 20, dk);
    for (int i = 0; i < 3; i++) cw_r2d_circle(P(c, r, -0.4f + 0.3f * i, -0.5f), 0.2f * r, 14, cw_rgba(0.98f, 0.95f, 0.86f, a));
    for (int i = 0; i < 3; i++) box(c, r, -0.45f + 0.28f * i, -0.2f, -0.38f + 0.28f * i, 0.65f, dk);
    break;
  case NF_LAND0: /* hall: a long house */
    tri(P(c, r, -0.95f, -0.05f), P(c, r, 0, -0.85f), P(c, r, 0.95f, -0.05f), dk);
    box(c, r, -0.75f, -0.08f, 0.75f, 0.75f, k);
    box(c, r, -0.16f, 0.25f, 0.16f, 0.75f, dk);
    break;
  case NF_LAND0 + 1: /* standing stone */
    cw_r2d_round_rect(cw_rect_make(c.x - 0.32f * r, c.y - 0.85f * r, 0.64f * r, 1.6f * r), 0.3f * r, 6, k);
    box(c, r, -0.85f, 0.7f, 0.85f, 0.85f, dk);
    line(c, r, -0.12f, -0.4f, 0.12f, -0.1f, 0.07f, lt);
    break;
  case NF_LAND0 + 2: /* bridge: an arch over water */
    box(c, r, -0.95f, -0.3f, 0.95f, -0.12f, k);
    cw_r2d_arc(P(c, r, 0, 0.55f), 0.45f * r, 0.75f * r, PI, 2 * PI, 24, k);
    box(c, r, -0.95f, -0.12f, -0.65f, 0.55f, k);
    box(c, r, 0.65f, -0.12f, 0.95f, 0.55f, k);
    box(c, r, -0.95f, 0.62f, 0.95f, 0.8f, cw_rgba(0.3f, 0.55f, 0.85f, a));
    break;
  case NF_LAND0 + 3: /* tower with battlements */
    box(c, r, -0.4f, -0.5f, 0.4f, 0.85f, k);
    for (int i = 0; i < 3; i++) box(c, r, -0.5f + 0.37f * i, -0.82f, -0.26f + 0.37f * i, -0.45f, k);
    box(c, r, -0.12f, -0.2f, 0.12f, 0.1f, dk);
    break;
  case NF_LAND0 + 4: /* mill: sails on a post */
    box(c, r, -0.2f, -0.1f, 0.2f, 0.85f, dk);
    for (int i = 0; i < 4; i++) {
      float an = PI / 4 + i * PI / 2, cs = cosf(an), sn = sinf(an);
      quad(P(c, r, 0.1f * -sn, -0.2f + 0.1f * cs), P(c, r, 0.85f * cs - 0.18f * sn, -0.2f + 0.85f * sn + 0.18f * cs),
           P(c, r, 0.85f * cs + 0.05f * sn, -0.2f + 0.85f * sn - 0.05f * cs), P(c, r, 0.1f * sn, -0.2f - 0.1f * cs), k);
    }
    cw_r2d_circle(P(c, r, 0, -0.2f), 0.13f * r, 12, ink);
    break;
  case NF_LAND0 + 5: /* pier: a deck on posts over water */
    box(c, r, -0.95f, -0.25f, 0.95f, -0.05f, k);
    for (int i = 0; i < 4; i++) box(c, r, -0.8f + 0.5f * i, -0.05f, -0.68f + 0.5f * i, 0.6f, dk);
    box(c, r, -0.95f, 0.45f, 0.95f, 0.8f, cw_rgba(0.3f, 0.55f, 0.85f, a * 0.85f));
    line(c, r, 0.55f, -0.25f, 0.55f, -0.85f, 0.08f, dk);
    tri(P(c, r, 0.6f, -0.85f), P(c, r, 0.95f, -0.7f), P(c, r, 0.6f, -0.55f), shade(k, 1.3f));
    break;
  case NF_LAND0 + 6: /* cairn: stacked stones */
    cw_r2d_circle(P(c, r, 0, 0.5f), 0.42f * r, 22, k);
    cw_r2d_circle(P(c, r, -0.05f, -0.05f), 0.32f * r, 20, lt);
    cw_r2d_circle(P(c, r, 0.03f, -0.5f), 0.22f * r, 18, k);
    cw_r2d_circle(P(c, r, 0, -0.82f), 0.12f * r, 14, dk);
    break;
  case NF_LAND0 + 7: /* beacon: a fire on a post */
    box(c, r, -0.12f, -0.05f, 0.12f, 0.85f, dk);
    quad(P(c, r, -0.45f, -0.2f), P(c, r, 0.45f, -0.2f), P(c, r, 0.3f, 0.05f), P(c, r, -0.3f, 0.05f), dk);
    tri(P(c, r, -0.42f, -0.2f), P(c, r, 0, -0.95f), P(c, r, 0.42f, -0.2f), k);
    tri(P(c, r, -0.2f, -0.2f), P(c, r, 0.02f, -0.65f), P(c, r, 0.22f, -0.2f), cw_rgba(1, 0.85f, 0.3f, a));
    break;
  case NF_LIGHT: /* three curtains of light */
    for (int b = 0; b < 3; b++) {
      cw_color bc = b == 0 ? k : b == 1 ? cw_rgba(0.45f, 0.95f, 0.85f, a * 0.85f) : cw_rgba(0.62f, 0.5f, 0.95f, a * 0.75f);
      for (int i = 0; i < 12; i++) {
        float x0 = -0.9f + 0.15f * i, x1 = x0 + 0.15f;
        float y0 = -0.35f + 0.28f * b + 0.22f * sinf(x0 * 3.1f + b), y1 = -0.35f + 0.28f * b + 0.22f * sinf(x1 * 3.1f + b);
        quad(P(c, r, x0, y0 - 0.32f), P(c, r, x1, y1 - 0.32f), P(c, r, x1, y1), P(c, r, x0, y0), bc);
      }
    }
    for (int i = 0; i < 5; i++) cw_r2d_circle(P(c, r, -0.7f + 0.35f * i, 0.72f - 0.1f * (i & 1)), 0.05f * r, 8, white);
    break;
  case NF_FEUD: /* two crossed blades */
    line(c, r, -0.7f, -0.7f, 0.6f, 0.6f, 0.16f, cw_rgba(0.86f, 0.86f, 0.88f, a));
    line(c, r, 0.7f, -0.7f, -0.6f, 0.6f, 0.16f, cw_rgba(0.86f, 0.86f, 0.88f, a));
    line(c, r, 0.3f, 0.65f, 0.75f, 0.2f, 0.12f, k);
    line(c, r, -0.3f, 0.65f, -0.75f, 0.2f, 0.12f, k);
    cw_r2d_circle(P(c, r, 0.72f, 0.72f), 0.12f * r, 10, k);
    cw_r2d_circle(P(c, r, -0.72f, 0.72f), 0.12f * r, 10, k);
    break;
  case NF_FROST: /* a snowflake */
    for (int i = 0; i < 3; i++) {
      float an = i * PI / 3;
      line(c, r, -0.85f * cosf(an), -0.85f * sinf(an), 0.85f * cosf(an), 0.85f * sinf(an), 0.12f, k);
      for (int s = -1; s <= 1; s += 2) {
        float ex = 0.55f * cosf(an) * s, ey = 0.55f * sinf(an) * s;
        line(c, r, ex, ey, ex + 0.25f * cosf(an + 0.8f * s), ey + 0.25f * sinf(an + 0.8f * s), 0.08f, k);
        line(c, r, ex, ey, ex + 0.25f * cosf(an - 0.8f * s), ey + 0.25f * sinf(an - 0.8f * s), 0.08f, k);
      }
    }
    break;
  case NF_RAID: /* a flame */
    tri(P(c, r, -0.6f, 0.4f), P(c, r, 0.05f, -0.95f), P(c, r, 0.6f, 0.4f), k);
    cw_r2d_circle(P(c, r, 0, 0.42f), 0.6f * r, 26, k);
    tri(P(c, r, -0.3f, 0.45f), P(c, r, 0.08f, -0.3f), P(c, r, 0.3f, 0.45f), cw_rgba(1, 0.85f, 0.3f, a));
    cw_r2d_circle(P(c, r, 0, 0.5f), 0.3f * r, 20, cw_rgba(1, 0.85f, 0.3f, a));
    break;
  case NF_STORM: /* a bolt under a cloud */
    cw_r2d_circle(P(c, r, -0.35f, -0.45f), 0.35f * r, 20, cw_rgba(0.75f, 0.78f, 0.85f, a));
    cw_r2d_circle(P(c, r, 0.2f, -0.55f), 0.42f * r, 22, cw_rgba(0.75f, 0.78f, 0.85f, a));
    box(c, r, -0.65f, -0.45f, 0.6f, -0.15f, cw_rgba(0.75f, 0.78f, 0.85f, a));
    quad(P(c, r, -0.05f, -0.15f), P(c, r, 0.3f, -0.15f), P(c, r, 0.08f, 0.3f), P(c, r, -0.25f, 0.3f), k);
    quad(P(c, r, -0.15f, 0.25f), P(c, r, 0.35f, 0.25f), P(c, r, -0.1f, 0.95f), P(c, r, -0.05f, 0.5f), k);
    break;
  default: cw_r2d_circle(c, r * 0.6f, 20, k); break;
  }
}

/* the short line under a hazard: what it strikes */
static int hazard_target(int k) { return k == NF_FEUD ? NF_BANNER : k == NF_FROST ? NF_RAIN : k == NF_RAID ? NF_CRAFT0 : NF_LAND0; }

static void stone_face(int v, cw_vec2 px, bool back) {
  float w = px.x, h = px.y;
  cw_vec2 c = cw_v2(w * 0.5f, h * 0.5f);
  /* a pale soapstone disc, a carved ring, the number deep in it */
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xd9d2c1ff));
  if (back) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x4d5a63ff));
    cw_r2d_circle_lines(c, w * 0.36f, w * 0.03f, 40, cw_hex(0x6d7d88ff));
    for (int i = 0; i < 8; i++) {
      float an = i * PI / 4;
      cw_r2d_line(cw_v2(c.x + cosf(an) * w * 0.1f, c.y + sinf(an) * w * 0.1f), cw_v2(c.x + cosf(an) * w * 0.3f, c.y + sinf(an) * w * 0.3f),
                  w * 0.03f, cw_hex(0x6d7d88ff));
    }
    return;
  }
  cw_r2d_circle_lines(c, w * 0.42f, w * 0.025f, 48, cw_hex(0x8a7d62ff));
  char num[4];
  snprintf(num, sizeof num, "%d", v);
  cw_text_style st = { .size = h * 0.56f, .color = cw_hex(0x2a2019ff), .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(F_DISPLAY, num, &st);
  cw_r2d_text(F_DISPLAY, num, cw_v2((w - m.width) * 0.5f, h * 0.5f - m.height * 0.55f), &st);
}

void nf_stone_2d(int value, cw_vec2 c, float r, bool face_down, float a) {
  cw_r2d_circle(cw_v2(c.x, c.y + r * 0.12f), r, 32, cw_rgba(0, 0, 0, 0.35f * a));
  cw_r2d_circle(c, r, 32, face_down ? cw_rgba(0.3f, 0.35f, 0.39f, a) : cw_rgba(0.85f, 0.82f, 0.75f, a));
  cw_r2d_circle_lines(c, r * 0.84f, r * 0.08f, 32, face_down ? cw_rgba(0.43f, 0.49f, 0.53f, a) : cw_rgba(0.54f, 0.49f, 0.38f, a));
  if (face_down) return;
  char num[4];
  snprintf(num, sizeof num, "%d", value);
  cw_text_style st = { .size = r * 1.15f, .color = cw_rgba(0.16f, 0.12f, 0.1f, a), .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(F_DISPLAY, num, &st);
  cw_r2d_text(F_DISPLAY, num, cw_v2(c.x - m.width * 0.5f, c.y - m.height * 0.55f), &st);
}

static void tile_face(int k, cw_vec2 px) {
  float w = px.x, h = px.y;
  bool hz = nf_is_hazard(k), li = k == NF_LIGHT;
  cw_color paper = hz ? cw_hex(0x2b1a1aff) : li ? cw_hex(0x0e1d33ff) : cw_hex(0xf1e8d4ff);
  cw_color band = nf_is_craft(k) ? cw_hex(0xa5552fff) : nf_is_land(k) ? cw_hex(0x3b5870ff) : hz ? cw_hex(0x8e2a24ff) : li ? cw_hex(0x1d6b5aff)
                                                                                                                   : cw_hex(0x8a6a3cff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), paper);
  cw_r2d_round_rect_lines(cw_rect_make(w * 0.04f, h * 0.04f, w * 0.92f, h * 0.92f), w * 0.07f, w * 0.035f, 8, band);
  nf_icon(k, cw_v2(w * 0.5f, h * 0.36f), w * 0.25f, 1);
  cw_color ink = hz || li ? cw_hex(0xf4ecdcff) : cw_hex(0x24190fff);
  cw_text_style st = { .size = h * 0.25f, .color = ink, .fixed_size = true, .own_backdrop = true };
  const char *word = nf_tile_word(k);
  if (hz) {
    /* "-2" and the struck kind's small icon: the cost at a glance */
    cw_text_metrics m = cw_font_measure(F_DISPLAY, "-2", &st);
    float x = w * 0.5f - (m.width + h * 0.2f) * 0.5f;
    cw_r2d_text(F_DISPLAY, "-2", cw_v2(x, h * 0.64f), &st);
    cw_r2d_circle(cw_v2(x + m.width + h * 0.12f, h * 0.77f), h * 0.1f, 20, cw_hex(0xf1e8d4ff));
    nf_icon(hazard_target(k), cw_v2(x + m.width + h * 0.12f, h * 0.77f), h * 0.075f, 1);
    return;
  }
  cw_text_metrics m = cw_font_measure(F_DISPLAY, word, &st);
  cw_r2d_text(F_DISPLAY, word, cw_v2((w - m.width) * 0.5f, h * 0.64f), &st);
}

static void wood(cw_vec2 px, uint32_t base, uint32_t grain) {
  cw_r2d_rect(cw_rect_make(0, 0, px.x, px.y), cw_hex(base));
  for (int i = 0; i < 18; i++) {
    float y = px.y * ((float)i + 0.5f) / 18.0f;
    cw_r2d_line(cw_v2(0, y + 2 * sinf((float)i * 1.7f)), cw_v2(px.x, y - 2 * cosf((float)i * 0.9f)), px.y * 0.006f, cw_hex(grain));
  }
}

void nf_paint(int face, cw_vec2 px, void *user) {
  (void)user;
  float w = px.x, h = px.y;
  if (face == FACE_TILE_BACK || face == FACE_PLAIN_BACK) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x24323fff));
    cw_r2d_round_rect_lines(cw_rect_make(w * 0.08f, h * 0.08f, w * 0.84f, h * 0.84f), w * 0.08f, w * 0.03f, 8, cw_hex(0x6f8796ff));
    if (face == FACE_TILE_BACK) { /* an eight-pointed winter star: it reads the same any way up */
      cw_vec2 c = cw_v2(w * 0.5f, h * 0.5f);
      for (int i = 0; i < 8; i++) {
        float an = (float)i * PI / 4, r0 = w * 0.08f, r1 = w * (i % 2 ? 0.22f : 0.3f);
        cw_vec2 tip = cw_v2(c.x + cosf(an) * r1, c.y + sinf(an) * r1);
        cw_vec2 sa = cw_v2(c.x + cosf(an + 0.35f) * r0, c.y + sinf(an + 0.35f) * r0), sb = cw_v2(c.x + cosf(an - 0.35f) * r0, c.y + sinf(an - 0.35f) * r0);
        tri(sa, tip, sb, cw_hex(0x9fb4c0ff));
      }
      cw_r2d_circle(c, w * 0.08f, 20, cw_hex(0xc9d8e0ff));
      cw_r2d_circle_lines(c, w * 0.36f, w * 0.015f, 40, cw_hex(0x6f8796ff));
    }
    return;
  }
  if (face == FACE_STONE_BACK) { stone_face(0, px, true); return; }
  if (face >= FACE_STONE && face < FACE_STONE + 32) { stone_face(face - FACE_STONE, px, false); return; }
  if (face >= FACE_TILE && face < FACE_TILE + NF_KINDS) { tile_face(face - FACE_TILE, px); return; }
  if (face >= FACE_MAT && face < FACE_MAT + NF_MAX_SEATS) {
    /* a seat's board: oiled birch, a band in the seat's colour, four stone cups, a ledger area */
    wood(px, 0x8a6a45ff, 0x7a5c3bff);
    cw_color sc = bk_seat_color(face - FACE_MAT);
    cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.1f), sc);
    cw_r2d_rect(cw_rect_make(0, h * 0.9f, w, h * 0.1f), sc);
    cw_r2d_round_rect(cw_rect_make(w * 0.04f, h * 0.48f, w * 0.92f, h * 0.38f), h * 0.04f, 6, cw_hex(0xe9dfc8ff));
    cw_r2d_round_rect_lines(cw_rect_make(w * 0.04f, h * 0.48f, w * 0.92f, h * 0.38f), h * 0.04f, h * 0.012f, 6, cw_hex(0x5a4128ff));
    return;
  }
  if (face == FACE_PASS) {
    wood(px, 0x5a3b22ff, 0x4d321dff);
    cw_r2d_round_rect_lines(cw_rect_make(w * 0.05f, h * 0.1f, w * 0.9f, h * 0.8f), h * 0.12f, h * 0.05f, 8, cw_hex(0xd8b36aff));
    cw_text_style st = { .size = h * 0.5f, .color = cw_hex(0xf3e3bcff), .fixed_size = true, .own_backdrop = true };
    cw_text_metrics m = cw_font_measure(F_DISPLAY, "PASS", &st);
    cw_r2d_text(F_DISPLAY, "PASS", cw_v2((w - m.width) * 0.5f, h * 0.5f - m.height * 0.55f), &st);
    return;
  }
  if (face == FACE_ROW) {
    wood(px, 0x6b4a2cff, 0x5c3f25ff);
    for (int i = 0; i < NF_TRACK; i++) { /* the board is 11.6 x 1.6 units, a stall 1.24 square */
      float sx = w * (0.5f + 1.4f * ((float)i - 3.5f) / 11.6f), s = h * 1.24f / 1.6f;
      cw_r2d_round_rect(cw_rect_make(sx - s * 0.5f, (h - s) * 0.5f, s, s), s * 0.08f, 6, cw_hex(0x4a3220ff));
      cw_r2d_round_rect_lines(cw_rect_make(sx - s * 0.5f, (h - s) * 0.5f, s, s), s * 0.08f, s * 0.025f, 6, cw_hex(0x8f6a3fff));
    }
    return;
  }
  if (face == FACE_SKY) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x0c1626ff));
    for (int i = 0; i < 40; i++) {
      float x = fmodf((float)i * 97.3f, w), y = fmodf((float)i * 53.1f + 11, h);
      cw_r2d_circle(cw_v2(x, y), h * 0.008f, 6, cw_rgba(0.85f, 0.9f, 1, 0.5f));
    }
    for (int i = 0; i < NF_LIGHTS; i++) {
      float cx = w * (0.5f + 1.4f * ((float)i - 1.5f) / 6.4f), s = h * 1.24f / 1.6f; /* the board is 6.4 x 1.6 units */
      cw_r2d_round_rect_lines(cw_rect_make(cx - s * 0.5f, (h - s) * 0.5f, s, s), s * 0.08f, s * 0.03f, 6,
                              i == NF_LIGHTS - 1 ? cw_hex(0x63e3b0ff) : cw_hex(0x3a5878ff));
    }
    return;
  }
  if (face == FACE_CLOTH) { /* a heavy wool cloth: a fine twill, and a woven border of diamonds near the edge */
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x0f2a33ff));
    uint32_t r = 99u;
    for (int i = 0; i < 2600; i++) { /* flecks of lighter and darker wool */
      r = r * 1664525u + 1013904223u;
      float x = (float)(r >> 8 & 0xffff) / 65535.0f * w;
      r = r * 1664525u + 1013904223u;
      float y = (float)(r >> 8 & 0xffff) / 65535.0f * h;
      cw_r2d_line(cw_v2(x, y), cw_v2(x + h * 0.006f, y + h * 0.006f), h * 0.0025f, (r >> 3) & 1 ? cw_rgba(0.12f, 0.24f, 0.28f, 0.6f) : cw_rgba(0.03f, 0.1f, 0.13f, 0.6f));
    }
    for (int i = -60; i < 120; i++) { /* the twill: faint diagonals */
      float x = (float)i * h * 0.02f;
      cw_r2d_line(cw_v2(x, 0), cw_v2(x + h, h), h * 0.002f, cw_rgba(0.1f, 0.2f, 0.24f, 0.35f));
    }
    float inset = h * 0.05f, bw = h * 0.045f;
    cw_rect band = cw_rect_make(inset, inset, w - 2 * inset, h - 2 * inset);
    cw_r2d_rect_lines(band, bw, cw_hex(0x4e1f1cff));
    cw_r2d_rect_lines(cw_rect_make(band.x - h * 0.006f, band.y - h * 0.006f, band.w + h * 0.012f, band.h + h * 0.012f), h * 0.004f, cw_hex(0xd9c9a0ff));
    cw_r2d_rect_lines(cw_rect_make(band.x + bw, band.y + bw, band.w - 2 * bw, band.h - 2 * bw), h * 0.004f, cw_hex(0xd9c9a0ff));
    float d = bw * 0.22f;
    for (float x = band.x + bw; x < band.x + band.w - bw; x += bw * 1.1f) /* diamonds along the top and bottom */
      for (int side = 0; side < 2; side++) {
        float y = side ? band.y + band.h - bw * 0.5f : band.y + bw * 0.5f;
        cw_vec2 q[4] = { { x, y - d }, { x + d, y }, { x, y + d }, { x - d, y } };
        cw_r2d_polygon(q, 4, cw_hex(0xb9a886ff));
      }
    for (float y = band.y + bw; y < band.y + band.h - bw; y += bw * 1.1f)
      for (int side = 0; side < 2; side++) {
        float x = side ? band.x + band.w - bw * 0.5f : band.x + bw * 0.5f;
        cw_vec2 q[4] = { { x, y - d }, { x + d, y }, { x, y + d }, { x - d, y } };
        cw_r2d_polygon(q, 4, cw_hex(0xb9a886ff));
      }
    return;
  }
  if (face == FACE_BACKDROP) { /* night over the fair: curtains of light, stars, a line of pines */
    for (int i = 0; i < 24; i++) {
      float t = (float)i / 24.0f;
      cw_r2d_rect(cw_rect_make(0, h * t, w, h / 24.0f + 1), cw_rgba(0.02f + 0.03f * t, 0.04f + 0.05f * t, 0.09f + 0.06f * t, 1));
    }
    uint32_t r = 7u;
    for (int i = 0; i < 260; i++) {
      r = r * 1664525u + 1013904223u;
      float x = (float)(r >> 8 & 0xffff) / 65535.0f * w;
      r = r * 1664525u + 1013904223u;
      float y = (float)(r >> 8 & 0xffff) / 65535.0f * h * 0.75f;
      cw_r2d_circle(cw_v2(x, y), h * 0.003f, 6, cw_rgba(0.85f, 0.9f, 1, 0.7f));
    }
    for (int b = 0; b < 3; b++) { /* the curtains: soft bands, brighter at their lower edge */
      cw_color c0 = b == 1 ? cw_rgba(0.5f, 0.35f, 0.85f, 0.22f) : cw_rgba(0.2f, 0.9f, 0.6f, 0.28f);
      for (int i = 0; i < 160; i++) {
        float x0 = w * (float)i / 160.0f, x1 = w * (float)(i + 1) / 160.0f;
        float y0 = h * (0.3f + 0.08f * b + 0.1f * sinf(x0 / w * 9 + b * 2)), y1 = h * (0.3f + 0.08f * b + 0.1f * sinf(x1 / w * 9 + b * 2));
        cw_vec2 q[4] = { { x0, y0 - h * 0.22f }, { x1, y1 - h * 0.22f }, { x1, y1 }, { x0, y0 } };
        cw_r2d_polygon(q, 4, c0);
        cw_r2d_line(cw_v2(x0, y0), cw_v2(x1, y1), h * 0.01f, cw_rgba(c0.r, c0.g, c0.b, 0.5f));
      }
    }
    for (int i = 0; i < 70; i++) { /* pines along the bottom */
      r = r * 1664525u + 1013904223u;
      float x = w * (float)i / 70.0f + (float)(r >> 20 & 15), th = h * (0.12f + 0.08f * (float)(r >> 12 & 255) / 255.0f);
      cw_vec2 t[3] = { { x, h - h * 0.08f - th }, { x - th * 0.32f, h - h * 0.06f }, { x + th * 0.32f, h - h * 0.06f } };
      cw_r2d_polygon(t, 3, cw_rgba(0.02f, 0.05f, 0.06f, 1));
    }
    cw_r2d_rect(cw_rect_make(0, h * 0.93f, w, h * 0.07f), cw_rgba(0.02f, 0.05f, 0.06f, 1));
    return;
  }
  if (face == FACE_TAG) { /* the bag's tag: a little card with the star the goods wear on their backs */
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xe9dcbcff));
    cw_r2d_rect_lines(cw_rect_make(w * 0.06f, h * 0.06f, w * 0.88f, h * 0.88f), w * 0.03f, cw_hex(0x8a6a3cff));
    for (int i = 0; i < 4; i++) nf_icon(i == 0 ? NF_AMBER : i == 1 ? NF_BANNER : i == 2 ? NF_LAND0 : NF_CRAFT0 + 4, cw_v2(w * (0.3f + 0.4f * (float)(i % 2)), h * (0.3f + 0.4f * (float)(i / 2))), w * 0.15f, 1);
    return;
  }
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xff00ffff)); /* an unknown face: loud, so it is seen */
}
