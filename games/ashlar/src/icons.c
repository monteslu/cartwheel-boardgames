/* Ashlar's icons (icons.h). */
#include "icons.h"

#include <math.h>
#include <stdio.h>

#include "boardkit/bk_contrast.h"
#include "cards.h"
#include "cartwheel/ui.h"

const uint32_t AS_KIND_RGB[7] = { 0x8a5a2b, 0x6f7884, 0x2c66b0, 0xd29a1a, 0xb3302a, 0x2e8a48, 0x7a3f9a };
const uint32_t AS_RES_RGB[7] = { 0x3f7a35, 0x9a9890, 0xc0613a, 0x4a4e58, 0x5cc4dc, 0xb7a6d8, 0xeadcb0 };

/* the rim drawn round an icon (as_icon_rim): while it is drawn, every colour an icon asks for is the rim's */
static struct { bool on, drawing; uint32_t rgb; float width; } RIM;
as_rim as_icon_rim(uint32_t rgb, float width) {
  as_rim was = { RIM.on ? RIM.rgb : 0, RIM.on ? RIM.width : 0 };
  RIM.on = width > 0, RIM.rgb = rgb, RIM.width = width;
  return was;
}

cw_color as_rgb(uint32_t c, float a) {
  cw_color k = cw_hex(((RIM.drawing ? RIM.rgb : c) << 8) | 0xff);
  k.a = a;
  return k;
}

/* what the HUD text being drawn sits on (as_text_ground): its colours are made readable there (bk_contrast.h) */
static struct { bool on; cw_color ground; const uint32_t *seats; int n; } G;
void as_text_ground(uint32_t rgb, const uint32_t *seats, int n) {
  G.on = seats != NULL, G.ground = cw_hex((rgb << 8) | 0xff), G.seats = seats, G.n = n < 8 ? n : 8;
}
cw_color as_ink(cw_color c) {
  if (!G.on) return c;
  cw_color pal[8];
  for (int p = 0; p < G.n; p++) pal[p] = cw_hex((G.seats[p] << 8) | 0xff);
  return bk_ink_on(c, G.ground, pal, G.n);
}

float as_text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = as_ink(col), .outline_width = outline, .outline_color = cw_rgba(0.06f, 0.05f, 0.04f, 0.92f),
                       .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float at = align == 0 ? x : align == 1 ? x - m.width * 0.5f : x - m.width;
  st.color = bk_ink_here(st.color, cw_v2(at + m.width * 0.5f, y + m.height * 0.5f)); /* and on what this pass painted under it (a chip, a face) */
  cw_r2d_text(f, s, cw_v2(at, y), &st);
  return m.width;
}
float as_measure(float size, const char *s) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}

static cw_vec2 P(cw_vec2 c, float s, float x, float y) { return cw_v2(c.x + x * s, c.y + y * s); }
static cw_rect R(cw_vec2 c, float s, float x, float y, float w, float h) { return cw_rect_make(c.x + x * s, c.y + y * s, w * s, h * s); }

static void shield_shape(cw_vec2 c, float s, cw_color fill, cw_color rim) {
  cw_vec2 o[7] = { P(c, s, -0.42f, -0.44f), P(c, s, 0.42f, -0.44f), P(c, s, 0.42f, 0.0f), P(c, s, 0.28f, 0.28f), P(c, s, 0.0f, 0.48f),
                   P(c, s, -0.28f, 0.28f), P(c, s, -0.42f, 0.0f) };
  cw_r2d_polygon(o, 7, rim);
  cw_vec2 i[7];
  for (int k = 0; k < 7; k++) i[k] = cw_v2(c.x + (o[k].x - c.x) * 0.8f, c.y + (o[k].y - c.y) * 0.8f - s * 0.01f);
  cw_r2d_polygon(i, 7, fill);
}

static void gear(cw_vec2 c, float s, cw_color col, cw_color hole) {
  cw_vec2 pts[32];
  for (int k = 0; k < 32; k++) {
    float a = (float)k / 32.0f * 6.2831853f, r = (k % 4 < 2) ? 0.46f : 0.34f;
    pts[k] = P(c, s, cosf(a) * r, sinf(a) * r);
  }
  cw_r2d_polygon(pts, 32, col);
  cw_r2d_circle(c, s * 0.13f, 20, hole);
}

static void icon_shapes(int icon, cw_vec2 c, float s, float a);

/* An icon on a rim of the ground's opposite (as_icon_rim): the icon drawn in the rim's colour eight times around its
 * place, then itself on top, so every edge of it stands off what it lies on whatever its own colours are. */
void as_icon(int icon, cw_vec2 c, float s, float a) {
  if (RIM.on && a > 0) {
    float r = s * RIM.width;
    RIM.drawing = true;
    for (int k = 0; k < 8; k++) {
      float an = (float)k * 0.7853982f;
      icon_shapes(icon, cw_v2(c.x + cosf(an) * r, c.y + sinf(an) * r), s, a);
    }
    RIM.drawing = false;
  }
  icon_shapes(icon, c, s, a);
}

static void icon_shapes(int icon, cw_vec2 c, float s, float a) {
  cw_color dark = as_rgb(0x1f1712, a);
  switch (icon) {
  case AS_IC_RES0 + AS_TIMBER: /* a fir tree */
    cw_r2d_rect(R(c, s, -0.07f, 0.18f, 0.14f, 0.28f), as_rgb(0x5a3415, a));
    {
      cw_vec2 t1[3] = { P(c, s, 0, -0.48f), P(c, s, 0.3f, -0.05f), P(c, s, -0.3f, -0.05f) };
      cw_vec2 t2[3] = { P(c, s, 0, -0.25f), P(c, s, 0.4f, 0.24f), P(c, s, -0.4f, 0.24f) };
      cw_r2d_polygon(t2, 3, as_rgb(0x1f5e1c, a));
      cw_r2d_polygon(t1, 3, as_rgb(0x2f8a2a, a));
    }
    break;
  case AS_IC_RES0 + AS_STONE: /* three cut blocks */
    cw_r2d_rect(R(c, s, -0.44f, 0.02f, 0.42f, 0.36f), as_rgb(0x4f5560, a));
    cw_r2d_rect(R(c, s, 0.02f, 0.02f, 0.42f, 0.36f), as_rgb(0x4f5560, a));
    cw_r2d_rect(R(c, s, -0.21f, -0.38f, 0.42f, 0.36f), as_rgb(0x4f5560, a));
    cw_r2d_rect(R(c, s, -0.40f, 0.06f, 0.34f, 0.28f), as_rgb(0x9aa3b2, a));
    cw_r2d_rect(R(c, s, 0.06f, 0.06f, 0.34f, 0.28f), as_rgb(0x8a93a3, a));
    cw_r2d_rect(R(c, s, -0.17f, -0.34f, 0.34f, 0.28f), as_rgb(0xaab4c4, a));
    break;
  case AS_IC_RES0 + AS_CLAY: /* two bricks */
    cw_r2d_round_rect(R(c, s, -0.46f, 0.02f, 0.92f, 0.34f), s * 0.05f, 4, as_rgb(0x7a2a10, a));
    cw_r2d_round_rect(R(c, s, -0.42f, 0.05f, 0.84f, 0.26f), s * 0.04f, 4, as_rgb(0xc8501e, a));
    cw_r2d_round_rect(R(c, s, -0.3f, -0.36f, 0.6f, 0.34f), s * 0.05f, 4, as_rgb(0x7a2a10, a));
    cw_r2d_round_rect(R(c, s, -0.26f, -0.33f, 0.52f, 0.26f), s * 0.04f, 4, as_rgb(0xe0642a, a));
    break;
  case AS_IC_RES0 + AS_ORE: { /* a dark nugget with copper glints */
    cw_vec2 o[6] = { P(c, s, -0.42f, 0.1f), P(c, s, -0.2f, -0.38f), P(c, s, 0.22f, -0.42f), P(c, s, 0.46f, -0.02f), P(c, s, 0.26f, 0.4f),
                     P(c, s, -0.24f, 0.38f) };
    cw_r2d_polygon(o, 6, as_rgb(0x2e3138, a));
    cw_vec2 f[4] = { P(c, s, -0.16f, -0.26f), P(c, s, 0.18f, -0.3f), P(c, s, 0.3f, -0.02f), P(c, s, -0.06f, 0.02f) };
    cw_r2d_polygon(f, 4, as_rgb(0x5d636e, a));
    cw_r2d_circle(P(c, s, 0.12f, 0.18f), s * 0.07f, 10, as_rgb(0xd88a44, a));
    cw_r2d_circle(P(c, s, -0.2f, 0.16f), s * 0.05f, 10, as_rgb(0xd88a44, a));
    break;
  }
  case AS_IC_RES0 + AS_GLASS: { /* a cut gem of glass */
    cw_vec2 o[5] = { P(c, s, -0.4f, -0.14f), P(c, s, -0.2f, -0.42f), P(c, s, 0.2f, -0.42f), P(c, s, 0.4f, -0.14f), P(c, s, 0, 0.46f) };
    cw_r2d_polygon(o, 5, as_rgb(0x0f6f8e, a));
    cw_vec2 i[4] = { P(c, s, -0.26f, -0.14f), P(c, s, -0.12f, -0.32f), P(c, s, 0.12f, -0.32f), P(c, s, 0, 0.3f) };
    cw_r2d_polygon(i, 4, as_rgb(0x5fd0ea, a));
    break;
  }
  case AS_IC_RES0 + AS_LINEN: /* a folded bolt of cloth */
    cw_r2d_round_rect(R(c, s, -0.44f, -0.3f, 0.88f, 0.6f), s * 0.08f, 4, as_rgb(0x55408a, a));
    cw_r2d_round_rect(R(c, s, -0.4f, -0.26f, 0.8f, 0.52f), s * 0.07f, 4, as_rgb(0xa48ad8, a));
    cw_r2d_rect(R(c, s, -0.4f, -0.06f, 0.8f, 0.06f), as_rgb(0x6f58b0, a));
    cw_r2d_rect(R(c, s, -0.4f, 0.1f, 0.8f, 0.05f), as_rgb(0x6f58b0, a));
    break;
  case AS_IC_RES0 + AS_PARCHMENT: /* a scroll */
    cw_r2d_rect(R(c, s, -0.32f, -0.32f, 0.64f, 0.64f), as_rgb(0x7a5a28, a));
    cw_r2d_rect(R(c, s, -0.29f, -0.29f, 0.58f, 0.58f), as_rgb(0xf0d890, a));
    cw_r2d_circle(P(c, s, -0.32f, 0), s * 0.12f, 14, as_rgb(0x7a5a28, a));
    cw_r2d_circle(P(c, s, 0.32f, 0), s * 0.12f, 14, as_rgb(0x7a5a28, a));
    for (int k = 0; k < 3; k++) cw_r2d_rect(R(c, s, -0.18f, -0.16f + 0.14f * (float)k, 0.36f, 0.04f), as_rgb(0x7a5a28, a));
    break;
  case AS_IC_COIN:
    cw_r2d_circle(c, s * 0.46f, 28, as_rgb(0x8a5a08, a));
    cw_r2d_circle(c, s * 0.4f, 28, as_rgb(0xf2b820, a));
    cw_r2d_circle_lines(c, s * 0.3f, s * 0.035f, 28, as_rgb(0xb07808, a));
    break;
  case AS_IC_VP: { /* a laurel medal: green with a light star */
    cw_r2d_circle(c, s * 0.47f, 28, as_rgb(0x1f5a2a, a));
    cw_r2d_circle(c, s * 0.41f, 28, as_rgb(0x2b7a37, a)); /* deep enough for its white number at 4.5:1 */
    break;
  }
  case AS_IC_SHIELD: shield_shape(c, s, as_rgb(0xd0403a, a), as_rgb(0x5a1410, a)); break;
  case AS_IC_DEFEAT:
    shield_shape(c, s, as_rgb(0x7a7470, a), as_rgb(0x302c2a, a));
    cw_r2d_line(P(c, s, -0.2f, -0.3f), P(c, s, 0.18f, 0.3f), s * 0.07f, as_rgb(0x302c2a, a));
    break;
  case AS_IC_SYM0: /* healing: a mortar and pestle */
    cw_r2d_circle(c, s * 0.48f, 28, as_rgb(0x1e6a36, a));
    cw_r2d_line(P(c, s, -0.08f, 0.0f), P(c, s, 0.22f, -0.34f), s * 0.09f, as_rgb(0xeef6e6, a));
    cw_r2d_arc(P(c, s, 0, -0.02f), 0, s * 0.3f, 0, 3.14159f, 20, as_rgb(0xeef6e6, a));
    cw_r2d_rect(R(c, s, -0.16f, 0.28f, 0.32f, 0.07f), as_rgb(0xeef6e6, a));
    break;
  case AS_IC_SYM0 + 1: /* gears */
    cw_r2d_circle(c, s * 0.48f, 28, as_rgb(0x1e6a36, a));
    gear(c, s * 0.82f, as_rgb(0xeef6e6, a), as_rgb(0x1e6a36, a));
    break;
  case AS_IC_SYM0 + 2: /* writing: a tablet */
    cw_r2d_circle(c, s * 0.48f, 28, as_rgb(0x1e6a36, a));
    cw_r2d_round_rect(R(c, s, -0.22f, -0.3f, 0.44f, 0.6f), s * 0.08f, 4, as_rgb(0xeef6e6, a));
    for (int k = 0; k < 3; k++) cw_r2d_rect(R(c, s, -0.14f, -0.17f + 0.13f * (float)k, 0.28f, 0.045f), as_rgb(0x1e6a36, a));
    break;
  case AS_IC_WILD: /* any symbol: the three small, round one ring */
    cw_r2d_circle(c, s * 0.48f, 28, as_rgb(0x1e6a36, a));
    for (int k = 0; k < 3; k++) {
      float an = -1.5708f + (float)k * 2.0944f;
      cw_vec2 q = P(c, s, cosf(an) * 0.22f, sinf(an) * 0.22f);
      cw_r2d_circle(q, s * 0.12f, 14, as_rgb(0xeef6e6, a));
    }
    break;
  case AS_IC_CHAIN:
    cw_r2d_circle_lines(P(c, s, -0.15f, 0), s * 0.22f, s * 0.08f, 20, as_rgb(0x4a4038, a));
    cw_r2d_circle_lines(P(c, s, 0.15f, 0), s * 0.22f, s * 0.08f, 20, as_rgb(0x4a4038, a));
    break;
  case AS_IC_ARROW_L:
  case AS_IC_ARROW_R: {
    float d = icon == AS_IC_ARROW_L ? -1.0f : 1.0f;
    cw_vec2 o[7] = { P(c, s, d * 0.46f, 0), P(c, s, d * 0.06f, -0.36f), P(c, s, d * 0.06f, -0.14f), P(c, s, -d * 0.42f, -0.14f),
                     P(c, s, -d * 0.42f, 0.14f), P(c, s, d * 0.06f, 0.14f), P(c, s, d * 0.06f, 0.36f) };
    cw_vec2 tri[3] = { o[0], o[1], o[6] };
    cw_r2d_polygon(tri, 3, dark);
    cw_r2d_rect(cw_rect_make(fminf(o[3].x, o[2].x), o[2].y, fabsf(o[3].x - o[2].x), o[4].y - o[2].y), dark);
    break;
  }
  case AS_IC_STAGE: /* three steps of a monument */
    cw_r2d_rect(R(c, s, -0.46f, 0.14f, 0.92f, 0.3f), as_rgb(0x7a6236, a));
    cw_r2d_rect(R(c, s, -0.32f, -0.14f, 0.64f, 0.28f), as_rgb(0xa88850, a));
    cw_r2d_rect(R(c, s, -0.18f, -0.42f, 0.36f, 0.28f), as_rgb(0xd8b46a, a));
    break;
  default: break;
  }
}

void as_icon_num(int icon, int n, cw_vec2 c, float s, float a) {
  as_icon(icon, c, s, a);
  char b[8];
  snprintf(b, sizeof b, "%d", n);
  /* the numbers drawn heavy (an outline of their own ink) so they read across the room */
  if (icon == AS_IC_COIN) as_text(c.x, c.y - s * 0.36f, s * 0.62f, cw_rgba(0.3f, 0.17f, 0.0f, a), b, 1, s * 0.025f);
  else if (icon == AS_IC_VP) as_text(c.x, c.y - s * 0.38f, s * 0.64f, cw_rgba(1, 1, 1, a), b, 1, s * 0.03f);
  else as_text(c.x + s * 0.55f, c.y - s * 0.46f, s * 0.82f, cw_rgba(0.12f, 0.09f, 0.07f, a), b, 0, s * 0.035f);
}

void as_kind_chip(int kind, cw_vec2 c, float s, float a) {
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.3f, c.y - s * 0.42f, s * 0.6f, s * 0.84f), s * 0.08f, 4, as_rgb(0x2a2018, a));
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.26f, c.y - s * 0.38f, s * 0.52f, s * 0.76f), s * 0.06f, 4, as_rgb(AS_KIND_RGB[kind], a));
}
