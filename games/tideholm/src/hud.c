/* Tideholm HUD and painted faces (view_internal.h): number tokens, harbour tokens, plaques, each player's open hand
 * down the left, the turn banner, the offer panel, the focus band with what the cursor's choice does, the how-to-play
 * card and the results. Plain words for players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
}
/* a seat's colour made readable as text on the dark panels and bands: the colour lifted 42% toward white (each passes
 * 4.5:1 against the panel's near-black; WCAG relative luminance, see tests in the report) */
static cw_color seat_ink(int seat) {
  uint32_t c = TH_SEAT_RGB[seat], o = 0;
  for (int s = 0; s < 24; s += 8) {
    float x = (float)((c >> s) & 255);
    o |= (uint32_t)(x + (255.0f - x) * 0.42f + 0.5f) << s;
  }
  return rgb(o, 1);
}
static float text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = col, .outline_width = outline, .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float at = align == 0 ? x : align == 1 ? x - m.width * 0.5f : x - m.width;
  cw_r2d_text(f, s, cw_v2(at, y), &st);
  return m.width;
}
static float text_w(float size, const char *s) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}
static float fit_text(float x, float y, float size, float maxw, cw_color col, const char *str, int align, float outline) {
  float w = text_w(size, str);
  if (w > maxw) size *= maxw / w;
  return text(x, y, size, col, str, align, outline);
}
/* wrapped text; returns its height */
static float wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = col, .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(f, s, cw_v2(x, y), &st);
  return cw_font_measure(f, s, &st).height;
}

/* ── icons ── */
static void icon_timber(float cx, float cy, float r) {
  cw_color bark = cw_hex(0x6b4423ff), cut = cw_hex(0xe3b980ff), ring = cw_hex(0xa8763eff);
  for (int i = 0; i < 3; i++) {
    float y = cy + r * (0.35f - 0.42f * (float)(i == 2)), x = cx + r * (i == 2 ? 0.0f : (i ? 0.42f : -0.42f));
    cw_r2d_rect(cw_rect_make(x - r * 0.55f, y - r * 0.22f, r * 0.9f, r * 0.44f), bark);
    cw_r2d_circle(cw_v2(x + r * 0.35f, y), r * 0.24f, 14, cut);
    cw_r2d_circle_lines(cw_v2(x + r * 0.35f, y), r * 0.13f, r * 0.04f, 14, ring);
  }
}
static void icon_clay(float cx, float cy, float r) {
  cw_color brick = cw_hex(0xc0633bff), dark = cw_hex(0x6e2f18ff);
  for (int row = 0; row < 2; row++)
    for (int i = 0; i < 2; i++) {
      float x = cx - r * 0.9f + (float)i * r * 0.92f + (row ? r * 0.3f : 0), y = cy - r * 0.5f + (float)row * r * 0.52f;
      cw_r2d_rect(cw_rect_make(x, y, r * 0.86f, r * 0.46f), dark);
      cw_r2d_rect(cw_rect_make(x + r * 0.04f, y + r * 0.04f, r * 0.78f, r * 0.38f), brick);
    }
}
static void icon_kelp(float cx, float cy, float r) {
  cw_color dark = cw_hex(0x1f4a2cff);
  static const float OX[3] = { -0.45f, 0.0f, 0.45f }, H[3] = { 0.8f, 1.0f, 0.75f };
  for (int i = 0; i < 3; i++) {
    float bx = cx + r * OX[i];
    cw_vec2 leaf[5] = { { bx - r * 0.16f, cy + r * 0.9f }, { bx + r * 0.16f, cy + r * 0.9f }, { bx + r * 0.22f, cy }, { bx, cy - r * H[i] },
                        { bx - r * 0.2f, cy - r * 0.1f } };
    cw_r2d_polygon(leaf, 5, dark);
    cw_vec2 in[5] = { { bx - r * 0.09f, cy + r * 0.85f }, { bx + r * 0.09f, cy + r * 0.85f }, { bx + r * 0.14f, cy }, { bx, cy - r * H[i] * 0.86f },
                      { bx - r * 0.12f, cy - r * 0.1f } };
    cw_r2d_polygon(in, 5, i == 1 ? cw_hex(0x58a85aff) : cw_hex(0x3e8f62ff));
  }
}
static void icon_salt(float cx, float cy, float r) {
  cw_vec2 heap[3] = { { cx - r, cy + r * 0.7f }, { cx + r, cy + r * 0.7f }, { cx, cy - r * 0.75f } };
  cw_r2d_polygon(heap, 3, cw_hex(0x6d7f86ff));
  cw_vec2 in[3] = { { cx - r * 0.8f, cy + r * 0.6f }, { cx + r * 0.8f, cy + r * 0.6f }, { cx, cy - r * 0.55f } };
  cw_r2d_polygon(in, 3, cw_hex(0xf7f4ecff));
  cw_r2d_circle(cw_v2(cx + r * 0.15f, cy - r * 0.05f), r * 0.12f, 8, cw_hex(0xc9e4ecff));
  cw_r2d_circle(cw_v2(cx - r * 0.3f, cy + r * 0.3f), r * 0.09f, 8, cw_hex(0xc9e4ecff));
}
static void icon_basalt(float cx, float cy, float r) {
  static const float OX[3] = { -0.5f, 0.0f, 0.5f }, TOP[3] = { -0.3f, -0.8f, -0.5f };
  for (int i = 0; i < 3; i++) {
    float x = cx + r * OX[i], y0 = cy + r * TOP[i];
    cw_r2d_rect(cw_rect_make(x - r * 0.26f, y0, r * 0.52f, cy + r * 0.85f - y0), cw_hex(0x23252bff));
    cw_r2d_rect(cw_rect_make(x - r * 0.2f, y0 + r * 0.06f, r * 0.4f, cy + r * 0.73f - y0), i == 1 ? cw_hex(0x7c818dff) : cw_hex(0x5f6370ff));
    cw_r2d_rect(cw_rect_make(x - r * 0.2f, y0 + r * 0.06f, r * 0.4f, r * 0.12f), cw_hex(0x9ea3aeff));
  }
}
void th_icon_res(int r, float cx, float cy, float rad) {
  switch (r) {
  case TH_R_TIMBER: icon_timber(cx, cy, rad); break;
  case TH_R_CLAY: icon_clay(cx, cy, rad); break;
  case TH_R_KELP: icon_kelp(cx, cy, rad); break;
  case TH_R_SALT: icon_salt(cx, cy, rad); break;
  default: icon_basalt(cx, cy, rad); break;
  }
}
static void icon_star(float cx, float cy, float r, cw_color c) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = -(float)M_PI / 2 + (float)i * (float)M_PI / 5, rr = i % 2 ? r * 0.45f : r;
    p[i] = cw_v2(cx + rr * cosf(a), cy + rr * sinf(a));
  }
  for (int i = 0; i < 10; i++) {
    cw_vec2 tri[3] = { { cx, cy }, p[i], p[(i + 1) % 10] };
    cw_r2d_polygon(tri, 3, c);
  }
}
static void icon_ship(float cx, float cy, float r) {
  cw_vec2 hull[4] = { { cx - r, cy + r * 0.25f }, { cx + r, cy + r * 0.25f }, { cx + r * 0.65f, cy + r * 0.7f }, { cx - r * 0.65f, cy + r * 0.7f } };
  cw_r2d_polygon(hull, 4, cw_hex(0x221c1eff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.05f, cy - r * 0.95f, r * 0.1f, r * 1.2f), cw_hex(0x4a3220ff));
  cw_vec2 sail[4] = { { cx + r * 0.08f, cy - r * 0.9f }, { cx + r * 0.75f, cy - r * 0.75f }, { cx + r * 0.7f, cy + r * 0.1f }, { cx + r * 0.08f, cy + r * 0.12f } };
  cw_r2d_polygon(sail, 4, cw_hex(0xa62f2fff));
  cw_vec2 jib[3] = { { cx - r * 0.08f, cy - r * 0.8f }, { cx - r * 0.08f, cy + r * 0.12f }, { cx - r * 0.7f, cy + r * 0.12f } };
  cw_r2d_polygon(jib, 3, cw_hex(0x8a2626ff));
}
/* a player's ship: a light hull, one mast, a sail in the seat's colour */
static void icon_sail(float cx, float cy, float r, cw_color sail) {
  cw_vec2 hull[4] = { { cx - r, cy + r * 0.3f }, { cx + r, cy + r * 0.3f }, { cx + r * 0.6f, cy + r * 0.75f }, { cx - r * 0.7f, cy + r * 0.75f } };
  cw_r2d_polygon(hull, 4, cw_hex(0x6b4a2cff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.05f, cy - r * 0.9f, r * 0.1f, r * 1.2f), cw_hex(0x3a2818ff));
  cw_vec2 sl[3] = { { cx + r * 0.1f, cy - r * 0.85f }, { cx + r * 0.1f, cy + r * 0.2f }, { cx + r * 0.8f, cy + r * 0.2f } };
  cw_r2d_polygon(sl, 3, sail);
  cw_vec2 jb[3] = { { cx - r * 0.1f, cy - r * 0.7f }, { cx - r * 0.1f, cy + r * 0.2f }, { cx - r * 0.65f, cy + r * 0.2f } };
  cw_r2d_polygon(jb, 3, sail);
}
void th_icon_sail(float cx, float cy, float r, cw_color sail) { icon_sail(cx, cy, r, sail); }
static void icon_bridge(float cx, float cy, float r) {
  cw_color st = cw_hex(0xb08a5aff), dk = cw_hex(0x4a3420ff);
  cw_r2d_rect(cw_rect_make(cx - r, cy - r * 0.35f, r * 2, r * 0.3f), dk);
  cw_r2d_rect(cw_rect_make(cx - r * 0.95f, cy - r * 0.32f, r * 1.9f, r * 0.22f), st);
  for (int i = -1; i <= 1; i += 2) cw_r2d_rect(cw_rect_make(cx + (float)i * r * 0.55f - r * 0.14f, cy - r * 0.1f, r * 0.28f, r * 0.85f), dk);
  cw_r2d_arc(cw_v2(cx, cy + r * 0.75f), r * 0.32f, r * 0.42f, (float)M_PI, 2 * (float)M_PI, 12, cw_hex(0x2c6a86ff));
}
static void icon_bounty(float cx, float cy, float r) {
  cw_r2d_round_rect(cw_rect_make(cx - r * 0.8f, cy - r * 0.2f, r * 1.6f, r * 0.95f), r * 0.2f, 6, cw_hex(0x7a5028ff));
  cw_r2d_round_rect(cw_rect_make(cx - r * 0.7f, cy - r * 0.1f, r * 1.4f, r * 0.75f), r * 0.15f, 6, cw_hex(0xc08a48ff));
  cw_r2d_circle(cw_v2(cx - r * 0.3f, cy - r * 0.35f), r * 0.32f, 14, cw_hex(0xe9e4d6ff));
  cw_r2d_circle(cw_v2(cx + r * 0.3f, cy - r * 0.4f), r * 0.3f, 14, cw_hex(0x4f9a4aff));
  cw_r2d_circle(cw_v2(cx, cy - r * 0.62f), r * 0.26f, 14, cw_hex(0xc0633bff));
}
static void icon_levy(float cx, float cy, float r) {
  cw_r2d_rect(cw_rect_make(cx - r * 0.65f, cy - r * 0.8f, r * 1.3f, r * 1.6f), cw_hex(0x5a4028ff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.58f, cy - r * 0.74f, r * 1.16f, r * 1.48f), cw_hex(0xf1e2bcff));
  for (int i = 0; i < 4; i++) cw_r2d_rect(cw_rect_make(cx - r * 0.4f, cy - r * 0.45f + (float)i * r * 0.28f, r * (i == 3 ? 0.5f : 0.8f), r * 0.08f), cw_hex(0x6a5a44ff));
  cw_r2d_circle(cw_v2(cx + r * 0.35f, cy + r * 0.5f), r * 0.22f, 14, cw_hex(0xa62f2fff));
}
static void icon_landmark(float cx, float cy, float r) {
  cw_vec2 tower[4] = { { cx - r * 0.42f, cy + r * 0.9f }, { cx + r * 0.42f, cy + r * 0.9f }, { cx + r * 0.25f, cy - r * 0.45f }, { cx - r * 0.25f, cy - r * 0.45f } };
  cw_r2d_polygon(tower, 4, cw_hex(0xf2ece0ff));
  cw_r2d_polygon_lines(tower, 4, r * 0.07f, cw_hex(0x3a2a1aff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.36f, cy + r * 0.25f, r * 0.72f, r * 0.2f), cw_hex(0xb83a2eff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.3f, cy - r * 0.15f, r * 0.6f, r * 0.18f), cw_hex(0xb83a2eff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.2f, cy - r * 0.8f, r * 0.4f, r * 0.36f), cw_hex(0xffe08aff));
  cw_vec2 roof[3] = { { cx - r * 0.3f, cy - r * 0.8f }, { cx + r * 0.3f, cy - r * 0.8f }, { cx, cy - r * 1.05f } };
  cw_r2d_polygon(roof, 3, cw_hex(0x3a2a1aff));
}
void th_icon_chart(int k, float cx, float cy, float r);
static void icon_chart(int k, float cx, float cy, float r) { th_icon_chart(k, cx, cy, r); }
void th_icon_chart(int k, float cx, float cy, float r) {
  switch (k) {
  case TH_C_PRIVATEER: icon_ship(cx, cy, r); break;
  case TH_C_CAUSEWAY: icon_bridge(cx, cy, r); break;
  case TH_C_BOUNTY: icon_bounty(cx, cy, r); break;
  case TH_C_LEVY: icon_levy(cx, cy, r); break;
  default: icon_landmark(cx, cy, r); break;
  }
}
static void icon_dice(float cx, float cy, float r) {
  for (int d = 0; d < 2; d++) {
    float x = cx + (d ? r * 0.35f : -r * 0.45f), y = cy + (d ? r * 0.2f : -r * 0.25f), s = r * 0.62f;
    cw_r2d_round_rect(cw_rect_make(x - s, y - s, 2 * s, 2 * s), s * 0.25f, 6, cw_hex(0x2a1d14ff));
    cw_r2d_round_rect(cw_rect_make(x - s * 0.88f, y - s * 0.88f, 1.76f * s, 1.76f * s), s * 0.22f, 6, cw_hex(0xf2ead8ff));
    cw_r2d_circle(cw_v2(x, y), s * 0.18f, 10, cw_hex(0x2a1d14ff));
    if (d) {
      cw_r2d_circle(cw_v2(x - s * 0.45f, y - s * 0.45f), s * 0.16f, 10, cw_hex(0x2a1d14ff));
      cw_r2d_circle(cw_v2(x + s * 0.45f, y + s * 0.45f), s * 0.16f, 10, cw_hex(0x2a1d14ff));
    }
  }
}
static void icon_house(float cx, float cy, float s, cw_color c, bool town) {
  cw_color d = cw_hex(0x2b1f16ff);
  if (town) {
    cw_r2d_rect(cw_rect_make(cx + s * 0.1f, cy - s * 0.7f, s * 0.5f, s * 1.25f), c);
    cw_vec2 sp[3] = { { cx + s * 0.05f, cy - s * 0.7f }, { cx + s * 0.65f, cy - s * 0.7f }, { cx + s * 0.35f, cy - s * 1.15f } };
    cw_r2d_polygon(sp, 3, d);
  }
  cw_r2d_rect(cw_rect_make(cx - s * 0.6f, cy - s * 0.05f, s * 0.95f, s * 0.6f), c);
  cw_vec2 roof[3] = { { cx - s * 0.75f, cy }, { cx + s * 0.5f, cy }, { cx - s * 0.12f, cy - s * 0.55f } };
  cw_r2d_polygon(roof, 3, d);
}
static void icon_path(float cx, float cy, float r, cw_color c) {
  cw_vec2 p[4] = { { cx - r, cy + r * 0.25f }, { cx + r * 0.75f, cy - r * 0.55f }, { cx + r, cy - r * 0.25f }, { cx - r * 0.75f, cy + r * 0.55f } };
  cw_r2d_polygon(p, 4, cw_hex(0x2b1f16ff));
  cw_vec2 q[4] = { { cx - r * 0.85f, cy + r * 0.22f }, { cx + r * 0.72f, cy - r * 0.45f }, { cx + r * 0.85f, cy - r * 0.22f }, { cx - r * 0.72f, cy + r * 0.45f } };
  cw_r2d_polygon(q, 4, c);
}
static void icon_trade(float cx, float cy, float r) {
  cw_color c = cw_hex(0xf2d9a0ff);
  cw_r2d_rect(cw_rect_make(cx - r * 0.8f, cy - r * 0.45f, r * 1.2f, r * 0.2f), c);
  cw_vec2 a[3] = { { cx + r * 0.4f, cy - r * 0.7f }, { cx + r * 0.9f, cy - r * 0.35f }, { cx + r * 0.4f, cy } };
  cw_r2d_polygon(a, 3, c);
  cw_r2d_rect(cw_rect_make(cx - r * 0.4f, cy + r * 0.25f, r * 1.2f, r * 0.2f), c);
  cw_vec2 b[3] = { { cx - r * 0.4f, cy }, { cx - r * 0.9f, cy + r * 0.35f }, { cx - r * 0.4f, cy + r * 0.7f } };
  cw_r2d_polygon(b, 3, c);
}

/* ── faces ── */
static const cw_color BRASS = { 0.97f, 0.88f, 0.66f, 1 };
static void wood(float w, float h, uint32_t band) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x3b2617ff));
  for (int i = 0; i < 12; i++) cw_r2d_rect(cw_rect_make(0, h * (float)i / 12, w, h * 0.02f), cw_rgba(0.1f, 0.05f, 0.02f, 0.25f));
  if (band) cw_r2d_rect(cw_rect_make(0, 0, h * 0.09f, h), rgb(band, 1));
  cw_r2d_rect_lines(cw_rect_make(h * 0.05f, h * 0.05f, w - h * 0.1f, h * 0.9f), h * 0.03f, cw_hex(0xc9a45aff));
}
/* an icon on the left, a short word filling the rest (it must read at the table camera) */
static void plaque_begin(float w, float h, uint32_t band) { wood(w, h, band); }
static void plaque_label(float w, float h, const char *label) {
  float x0 = h * 0.82f, x1 = w - h * 0.1f;
  fit_text((x0 + x1) * 0.5f, h * 0.22f, h * 0.44f, x1 - x0, BRASS, label, 1, 0);
}
static void plaque_small(float w, float h, const char *top, const char *big) {
  float x0 = h * 0.82f, x1 = w - h * 0.1f;
  fit_text((x0 + x1) * 0.5f, h * 0.1f, h * 0.27f, x1 - x0, cw_hex(0xd8c49aff), top, 1, 0);
  fit_text((x0 + x1) * 0.5f, h * 0.38f, h * 0.42f, x1 - x0, BRASS, big, 1, 0);
}

static void paint_number(int n, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xefe3c4ff));
  cw_r2d_circle_lines(cw_v2(w * 0.5f, h * 0.5f), w * 0.46f, w * 0.025f, 48, cw_hex(0x8a6a44ff));
  char num[8];
  snprintf(num, sizeof num, "%d", n);
  bool hot = n == 6 || n == 8;
  cw_color ink = hot ? cw_hex(0xb3261eff) : cw_hex(0x2a1d14ff);
  text(w * 0.5f, h * 0.1f, h * 0.58f, ink, num, 1, 0);
  int pips = th_pips(n);
  for (int i = 0; i < pips; i++) cw_r2d_circle(cw_v2(w * 0.5f + ((float)i - (float)(pips - 1) * 0.5f) * w * 0.085f, h * 0.8f), w * 0.032f, 10, ink);
}
static void paint_harbour(int kind, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf3e9cfff));
  cw_r2d_circle_lines(cw_v2(w * 0.5f, h * 0.5f), w * 0.46f, w * 0.03f, 48, cw_hex(0x5a4028ff));
  cw_color ink = cw_hex(0x2a1d14ff);
  if (kind >= 2) {
    th_icon_res(kind - 2, w * 0.5f, h * 0.3f, w * 0.17f);
    text(w * 0.5f, h * 0.46f, h * 0.42f, ink, "2:1", 1, 0);
  } else { /* any kind: the five colours round the top */
    for (int k = 0; k < TH_RES; k++) {
      cw_r2d_circle(cw_v2(w * (0.26f + 0.12f * (float)k), h * 0.27f), w * 0.055f, 12, cw_hex(0x2a1d14ff));
      cw_r2d_circle(cw_v2(w * (0.26f + 0.12f * (float)k), h * 0.27f), w * 0.042f, 12, rgb(TH_RES_RGB[k], 1));
    }
    text(w * 0.5f, h * 0.4f, h * 0.44f, ink, "3:1", 1, 0);
  }
}

static int seat_band(int seat) { return seat >= 0 && seat < TH_MAX_PLAYERS ? (int)TH_SEAT_RGB[seat] : 0; }
void th_paint_face(int face, cw_vec2 px) {
  float w = px.x, h = px.y, ix = h * 0.42f, iy = h * 0.5f, ir = h * 0.26f;
  char line[48];
  if (face >= TH_FACE_NUM0 && face < TH_FACE_NUM0 + 13) { paint_number(face - TH_FACE_NUM0, w, h); return; }
  if (face >= TH_FACE_HARBOUR0 && face < TH_FACE_HARBOUR0 + 7) { paint_harbour(face - TH_FACE_HARBOUR0, w, h); return; }
  if (face >= TH_FACE_PLAY0 && face < TH_FACE_PLAY0 + TH_CHARTS) {
    plaque_begin(w, h, 0);
    icon_chart(face - TH_FACE_PLAY0, ix, iy, ir);
    plaque_small(w, h, "play", TH_CHART_NAMES[face - TH_FACE_PLAY0]);
    return;
  }
  if (face >= TH_FACE_GIVE0 && face < TH_FACE_GIVE0 + TH_RES) {
    plaque_begin(w, h, 0xc9a45a);
    th_icon_res(face - TH_FACE_GIVE0, ix, iy, ir);
    plaque_small(w, h, "give", TH_RES_NAMES[face - TH_FACE_GIVE0]);
    return;
  }
  if (face >= TH_FACE_GET0 && face < TH_FACE_GET0 + TH_RES) {
    plaque_begin(w, h, 0x7ab0c8);
    th_icon_res(face - TH_FACE_GET0, ix, iy, ir);
    plaque_small(w, h, "want", TH_RES_NAMES[face - TH_FACE_GET0]);
    return;
  }
  if (face >= TH_FACE_DISCARD0 && face < TH_FACE_DISCARD0 + TH_RES) {
    plaque_begin(w, h, 0xb05040);
    th_icon_res(face - TH_FACE_DISCARD0, ix, iy, ir);
    plaque_small(w, h, "give back", TH_RES_NAMES[face - TH_FACE_DISCARD0]);
    return;
  }
  if (face >= TH_FACE_PICK0 && face < TH_FACE_PICK0 + TH_RES) {
    plaque_begin(w, h, 0x5aa060);
    th_icon_res(face - TH_FACE_PICK0, ix, iy, ir);
    plaque_small(w, h, "take", TH_RES_NAMES[face - TH_FACE_PICK0]);
    return;
  }
  if (face >= TH_FACE_OFFER0 && face < TH_FACE_OFFER0 + TH_MAX_PLAYERS) {
    int q = face - TH_FACE_OFFER0;
    plaque_begin(w, h, (uint32_t)seat_band(q));
    icon_trade(ix, iy, ir);
    plaque_small(w, h, "offer to", TH_SEAT_NAMES[q]);
    return;
  }
  if (face >= TH_FACE_STEAL0 && face < TH_FACE_STEAL0 + TH_MAX_PLAYERS) {
    int q = face - TH_FACE_STEAL0;
    plaque_begin(w, h, (uint32_t)seat_band(q));
    icon_ship(ix, iy, ir);
    plaque_small(w, h, "take from", TH_SEAT_NAMES[q]);
    return;
  }
  if (face >= TH_FACE_MAP0 && face < TH_FACE_MAP0 + TH_MAPS) { /* a small island of its shape, its name */
    int m = face - TH_FACE_MAP0;
    plaque_begin(w, h, 0x3a9fb4);
    if (TH_MAP_DEFS[m].sea) { /* the seven rows in little hexes: water, land by island, the dune belt */
      static const uint32_t ISLE[4] = { 0x55803f, 0xbd7448, 0xe6dfcb, 0x3e9e8e };
      float r = h * 0.052f;
      cw_r2d_round_rect(cw_rect_make(ix - r * 7.4f, iy - r * 5.6f, r * 14.8f, r * 11.2f), r, 6, cw_hex(0x24607aff));
      for (int row = -3; row <= 3; row++)
        for (int x = -6; x <= 6; x++) {
          if (((x - row) % 2 + 2) % 2) continue;
          char ch = TH_MAP_DEFS[m].rows[row + 3][x + 6];
          bool scattered = TH_MAP_DEFS[m].land != NULL;
          uint32_t col = ch == 'D' ? 0xdcc08a : ch >= '0' && ch <= '7' ? ISLE[(ch - '0') % 4] : 0;
          if (scattered && ((x * 7 + row * 13 + 40) % 5 < 2)) col = ISLE[(x + 6 + row + 3) % 4]; /* a sketch of scattered isles */
          if (!col) continue;
          float cx = ix + (float)x * r * 0.866f * 1.04f, cy = iy + (float)row * r * 1.5f * 1.04f;
          cw_vec2 hx[6];
          for (int k = 0; k < 6; k++) hx[k] = cw_v2(cx + r * cosf((float)M_PI / 6 + (float)k * (float)M_PI / 3), cy + r * sinf((float)M_PI / 6 + (float)k * (float)M_PI / 3));
          cw_r2d_polygon(hx, 6, cw_hex((col << 8) | 0xff));
        }
      plaque_small(w, h, "sea map", TH_MAP_DEFS[m].name);
      return;
    }
    for (int i = 0; i < 7; i++) {
      static const float CL[7][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0.5f, 0.86f }, { -0.5f, 0.86f }, { 0.5f, -0.86f }, { -0.5f, -0.86f } };
      static const float WL[7][2] = { { 0, 0 }, { 1, 0 }, { -0.5f, 0.86f }, { 0.5f, -0.86f }, { 1.5f, -0.86f }, { -1, 1.72f }, { 2, 0 } };
      const float (*c)[2] = m == TH_MAP_CLASSIC ? CL : WL;
      float r = h * 0.085f, cx = ix - (m == TH_MAP_WILD ? r * 0.6f : 0) + c[i][0] * r * 1.75f, cy = iy + c[i][1] * r * 1.75f;
      cw_vec2 hx[6];
      for (int k = 0; k < 6; k++) hx[k] = cw_v2(cx + r * cosf((float)M_PI / 6 + (float)k * (float)M_PI / 3), cy + r * sinf((float)M_PI / 6 + (float)k * (float)M_PI / 3));
      cw_r2d_polygon(hx, 6, i % 3 == 0 ? cw_hex(0x55803fff) : i % 3 == 1 ? cw_hex(0xbd7448ff) : cw_hex(0xe6dfcbff));
    }
    plaque_small(w, h, "island", TH_MAP_DEFS[m].name);
    return;
  }
  plaque_begin(w, h, 0);
  switch (face) {
  case TH_FACE_ROLL: icon_dice(ix, iy, ir); plaque_label(w, h, "Roll"); break;
  case TH_FACE_END: icon_star(ix, iy, ir * 0.9f, BRASS); plaque_label(w, h, "End turn"); break;
  case TH_FACE_BUY: icon_landmark(ix, iy, ir); plaque_small(w, h, "draw a", "Chart"); break;
  case TH_FACE_TRADE: icon_trade(ix, iy, ir); plaque_label(w, h, "Trade"); break;
  case TH_FACE_BANK: icon_trade(ix, iy, ir); plaque_small(w, h, "trade with", "the Bank"); break;
  case TH_FACE_CLEAR: icon_trade(ix, iy, ir); plaque_label(w, h, "Clear"); break;
  case TH_FACE_CLOSE: icon_star(ix, iy, ir * 0.8f, cw_hex(0x9a8a70ff)); plaque_label(w, h, "Close"); break;
  case TH_FACE_ACCEPT: icon_trade(ix, iy, ir); plaque_label(w, h, "Accept"); break;
  case TH_FACE_DECLINE: icon_star(ix, iy, ir * 0.8f, cw_hex(0x9a8a70ff)); plaque_label(w, h, "Decline"); break;
  case TH_FACE_UNSAIL: icon_sail(ix, iy, ir, cw_hex(0xe9e1cfff)); plaque_small(w, h, "leave the", "Ship"); break;
  default:
    snprintf(line, sizeof line, "?");
    plaque_label(w, h, line);
    break;
  }
}

int th_option_face(const th_state *s, bk_move m) {
  (void)s;
  int k = th_mv_kind(m), a = th_mv_a(m);
  switch (k) {
  case TH_MV_ROLL: return TH_FACE_ROLL;
  case TH_MV_END: return TH_FACE_END;
  case TH_MV_BUY: return TH_FACE_BUY;
  case TH_MV_PLAY: return TH_FACE_PLAY0 + a;
  case TH_MV_BANK: return TH_FACE_BANK;
  case TH_MV_OFFER: return TH_FACE_OFFER0 + a;
  case TH_MV_ACCEPT: return TH_FACE_ACCEPT;
  case TH_MV_DECLINE: return TH_FACE_DECLINE;
  case TH_MV_DISCARD: return TH_FACE_DISCARD0 + a;
  case TH_MV_PICK: return TH_FACE_PICK0 + a;
  case TH_MV_STEAL: return TH_FACE_STEAL0 + a;
  case TH_UI_TRADE: return TH_FACE_TRADE;
  case TH_UI_GIVE: return TH_FACE_GIVE0 + a;
  case TH_UI_GET: return TH_FACE_GET0 + a;
  case TH_UI_CLEAR: return TH_FACE_CLEAR;
  case TH_UI_CLOSE: return TH_FACE_CLOSE;
  case TH_UI_MAP: return TH_FACE_MAP0 + a;
  case TH_UI_UNSAIL: return TH_FACE_UNSAIL;
  default: return TH_FACE_END;
  }
}

/* ── the players' open hands, down the left ── */
/* the hands down the left: the column shared by the players there are, so three players get taller, wider panels
 * (bigger cards and text) and no empty space is left where a fourth would sit */
cw_rect th_hud_panel_rect(int seat);
static cw_rect panel_rect(int seat) { return th_hud_panel_rect(seat); }
/* the setup card's title bar (the tooltips keep off it: tips.c) */
#define SETUP_TITLE "Choose the island for this game"
cw_rect th_hud_setup_title_rect(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float bw = text_w(sz.y * 0.04f, SETUP_TITLE) + sz.y * 0.08f;
  return cw_rect_make(sz.x * 0.54f - bw * 0.5f, sz.y * 0.02f, bw, sz.y * 0.07f);
}
cw_rect th_hud_panel_rect(int seat) {
  cw_vec2 sz = cw_r2d_canvas_size();
  int n = TV.g && TV.g->match ? th_game_state(TV.g)->players : 4;
  float gap = 0.01f, h = (0.832f - gap * (float)(n - 1)) / (float)n;
  if (h > 0.27f) h = 0.27f;
  float w = n >= 4 ? 0.228f : 0.25f;
  return cw_rect_make(sz.x * 0.008f, sz.y * (0.012f + (h + gap) * (float)seat), sz.x * w, sz.y * h);
}
cw_vec2 th_hud_res_point(int seat, int r) {
  cw_rect pr = panel_rect(seat);
  return cw_v2(pr.x + pr.w * 0.137f + (float)r * pr.w * 0.182f, pr.y + pr.h * 0.5f);
}
cw_vec2 th_hud_vp_point(int seat) {
  cw_rect r = panel_rect(seat);
  return cw_v2(r.x + r.w - r.h * 0.25f, r.y + r.h * 0.42f);
}

static const char *const LEVEL_NAMES[3] = { "Easy", "Normal", "Hard" };

static void draw_panels(void) {
  const th_state *s = th_game_state(TV.g);
  int turn = bk_match_turn(TV.g->match), owner = s->turn;
  char line[64];
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p);
    float u = r.h;
    const th_player *pl = &s->p[p];
    bool now = p == owner && !bk_match_over(TV.g->match), asked = p == turn && p != owner;
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.07f, 0.06f, 0.05f, now || asked ? 0.93f : 0.8f));
    if (now || asked) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.025f, 6, rgb(TH_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.05f, r.y + u * 0.08f, u * 0.045f, u * 0.84f), rgb(TH_SEAT_RGB[p], 1));
    float x = r.x + u * 0.14f;
    float nw = fit_text(x, r.y + u * 0.03f, u * 0.19f, r.w * 0.34f, seat_ink(p), TH_SEAT_NAMES[p], 0, 0);
    const bk_seat *st = &TV.g->seat[p];
    int cards = th_cards(s, p);
    snprintf(line, sizeof line, "%s%s%d card%s", st->kind == BK_SEAT_CPU ? LEVEL_NAMES[st->level] : "", st->kind == BK_SEAT_CPU ? ", " : "", cards,
             cards == 1 ? "" : "s");
    /* points: a star and a big number, right; the level and hand size between, shrunk to fit */
    char pts[8];
    snprintf(pts, sizeof pts, "%d", bk_counter_value(&TV.vp[p]));
    float pw = text_w(u * 0.3f, pts) + u * 0.32f;
    fit_text(x + nw + u * 0.08f, r.y + u * 0.07f, u * 0.13f, r.x + r.w - pw - (x + nw + u * 0.12f), cards > TH_HAND_LIMIT ? cw_hex(0xff9a7aff) : cw_hex(0xb9ad98ff), line, 0, 0);
    if (asked) text(r.x + r.w * 0.52f, r.y + u * 0.24f, u * 0.12f, seat_ink(p), s->phase == TH_PH_REPLY ? "answering" : "giving back", 0, 0);
    /* points: a star and a big number */
    snprintf(line, sizeof line, "%d", bk_counter_value(&TV.vp[p]));
    float vw = text(r.x + r.w - u * 0.08f, r.y + u * 0.0f, u * 0.3f, cw_hex(0xf6e7bdff), line, 2, 0);
    icon_star(r.x + r.w - u * 0.2f - vw, r.y + u * 0.17f, u * 0.1f, cw_hex(0xf2c64aff));
    /* the hand: five kinds, icon and count, face up for everyone */
    for (int k = 0; k < TH_RES; k++) {
      cw_vec2 c = th_hud_res_point(p, k);
      float ir = fminf(u * 0.1f, r.w * 0.049f), off = fminf(u * 0.12f, r.w * 0.059f), fs = fminf(u * 0.25f, r.w * 0.122f);
      cw_r2d_round_rect(cw_rect_make(c.x - r.w * 0.0445f, c.y - u * 0.15f, r.w * 0.17f, u * 0.3f), u * 0.05f, 6, cw_rgba(0.95f, 0.91f, 0.82f, 0.1f));
      th_icon_res(k, c.x, c.y, ir);
      int v = bk_counter_value(&TV.res[p][k]);
      snprintf(line, sizeof line, "%d", v);
      text(c.x + off, c.y - fs * 0.6f, fs, v ? cw_hex(0xfbf6ecff) : cw_hex(0x6f675cff), line, 0, 0);
    }
    float v = fminf(u, r.w * 0.488f); /* the row's own unit: the panel's width bounds it */
    /* charts held, face up (a chart drawn this turn is dimmed: it plays next turn); then the run and the fleet */
    float cx = r.x + v * 0.25f, cy = r.y + u * 0.83f;
    for (int k = 0; k < TH_CHARTS; k++) {
      if (!pl->charts[k]) continue;
      icon_chart(k, cx, cy, v * 0.085f);
      snprintf(line, sizeof line, "%d", pl->charts[k]);
      text(cx + v * 0.11f, cy - v * 0.11f, v * 0.19f, pl->fresh[k] == pl->charts[k] && k != TH_C_LANDMARK ? cw_hex(0x9a8f80ff) : cw_hex(0xf4efe4ff), line, 0, 0);
      cx += v * 0.42f;
    }
    if (cx == r.x + v * 0.25f) text(cx - v * 0.08f, cy - v * 0.1f, v * 0.14f, cw_hex(0x8a8070ff), "no charts", 0, 0);
    /* the run of paths and the fleet, gold when held */
    float bx = r.x + r.w - v * 0.98f;
    bool lp = s->longest == p, lf = s->fleet == p;
    icon_path(bx, cy, v * 0.09f, lp ? cw_hex(0xf2c64aff) : rgb(TH_SEAT_RGB[p], 1));
    snprintf(line, sizeof line, "%d", pl->path_len);
    text(bx + v * 0.12f, cy - v * 0.11f, v * 0.19f, lp ? cw_hex(0xf2d27aff) : cw_hex(0xd8d0c0ff), line, 0, 0);
    for (int k = 0; k < 3; k++) icon_ship(bx + v * (0.4f + 0.09f * (float)k), cy + v * (0.04f - 0.04f * (float)k), v * 0.06f); /* the fleet: Privateers played */
    snprintf(line, sizeof line, "%d", pl->played_privateers);
    text(bx + v * 0.62f, cy - v * 0.11f, v * 0.19f, lf ? cw_hex(0xf2d27aff) : cw_hex(0xd8d0c0ff), line, 0, 0);
    if (lp) cw_r2d_round_rect_lines(cw_rect_make(bx - v * 0.14f, cy - v * 0.14f, v * 0.46f, v * 0.28f), v * 0.06f, v * 0.02f, 6, cw_hex(0xf2c64aff));
    if (lf) cw_r2d_round_rect_lines(cw_rect_make(bx + v * 0.36f, cy - v * 0.14f, v * 0.46f, v * 0.28f), v * 0.06f, v * 0.02f, 6, cw_hex(0xf2c64aff));
  }
  /* cards in flight from a land to a hand: each flies to the hand's row just outside its panel, where the hand's
   * change shows (the pills), shrinking and fading as it lands there, so it never passes over a panel or sits on its
   * numbers */
  for (int i = 0; i < TH_FLIERS; i++) {
    const th_flier *f = &TV.fly[i];
    if (!f->live || f->delay > 0) continue;
    cw_rect pr = panel_rect(f->seat);
    cw_vec2 b = cw_v2(pr.x + pr.w + cw_r2d_canvas_size().x * 0.004f + pr.h * 0.13f, pr.y + pr.h * 0.5f);
    float t = f->t * f->t * (3 - 2 * f->t), h = panel_rect(0).h;
    float x = f->from.x + (b.x - f->from.x) * t, y = f->from.y + (b.y - f->from.y) * t - h * 0.6f * sinf(t * (float)M_PI);
    float land = f->t > 0.6f ? (f->t - 0.6f) / 0.4f : 0, k = 1 - 0.6f * land, a = 1 - land;
    bk_accent(BK_RIPPLE, f->from, f->t, i);
    if (a <= 0.02f) continue;
    cw_color card = cw_hex(0xf3ead6ff);
    card.a = a;
    cw_r2d_round_rect(cw_rect_make(x - h * 0.13f * k, y - h * 0.16f * k, h * 0.26f * k, h * 0.32f * k), h * 0.04f * k, 6, card);
    if (a > 0.5f) th_icon_res(f->res, x, y, h * 0.09f * k);
  }
}

/* ── words for the cursor's choice ── */
static void cost_words(const int8_t cost[TH_RES], char *buf, size_t cap) {
  size_t n = 0;
  buf[0] = 0;
  for (int r = 0; r < TH_RES && n < cap; r++)
    if (cost[r]) n += (size_t)snprintf(buf + n, cap - n, "%s%d %s", n ? ", " : "", cost[r], TH_RES_NAMES[r]);
}
void th_lands_words(const th_state *s, int v, char *buf, size_t cap) {
  const th_geo *G = th_geometry();
  size_t n = 0;
  buf[0] = 0;
  for (int i = 0; i < 3; i++) {
    int c = G->v_cell[v][i];
    if (c < 0 || !th_land(s, c) || n >= cap) continue;
    if (s->terrain[c] == TH_T_DUNES) n += (size_t)snprintf(buf + n, cap - n, "%sdunes", n ? ", " : "");
    else n += (size_t)snprintf(buf + n, cap - n, "%s%s on %d", n ? ", " : "", TH_RES_NAMES[s->terrain[c] - 1], s->number[c]);
  }
  if (s->harbour[v] && n < cap) {
    if (s->harbour[v] == 1) snprintf(buf + n, cap - n, "; a harbour: any three for one");
    else snprintf(buf + n, cap - n, "; a harbour: two %s for one", TH_RES_NAMES[s->harbour[v] - 2]);
  }
}
static void hand_words(const int8_t v[TH_RES], char *buf, size_t cap) {
  size_t n = 0;
  buf[0] = 0;
  for (int r = 0; r < TH_RES && n < cap; r++)
    if (v[r]) n += (size_t)snprintf(buf + n, cap - n, "%s%d %s", n ? ", " : "", v[r], TH_RES_NAMES[r]);
  if (!n) snprintf(buf, cap, "nothing yet");
}

void th_choice_words(const th_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap);
static void choice_words(const th_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap) { th_choice_words(s, seat, m, l1, l2, cap); }
void th_choice_words(const th_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap) {
  int k = th_mv_kind(m), a = th_mv_a(m), b = th_mv_b(m);
  char c[160];
  l1[0] = l2[0] = 0;
  switch (k) {
  case TH_MV_HAMLET:
    if (s->phase == TH_PH_SETUP_HAMLET) snprintf(l1, cap, s->setup_step >= s->players ? "Place your second hamlet here: it takes a card from each land around it" : "Place your first hamlet here");
    else if (th_bonus_at(s, seat, a)) {
      cost_words(TH_COST_HAMLET, c, sizeof c);
      snprintf(l1, cap, "Build a hamlet here: 1 point and %d island bonus (a new island for you): %s", th_bonus_at(s, seat, a), c);
    } else { cost_words(TH_COST_HAMLET, c, sizeof c); snprintf(l1, cap, "Build a hamlet here (1 point): %s", c); }
    th_lands_words(s, a, c, sizeof c);
    snprintf(l2, cap, "Lands: %s", c);
    TV.stats.cost_shown++;
    break;
  case TH_MV_TOWN:
    cost_words(TH_COST_TOWN, c, sizeof c);
    snprintf(l1, cap, "Raise this hamlet to a town (2 points, two cards a roll): %s", c);
    th_lands_words(s, a, c, sizeof c);
    snprintf(l2, cap, "Lands: %s", c);
    TV.stats.cost_shown++;
    break;
  case TH_MV_PATH:
    if (s->phase == TH_PH_SETUP_PATH) snprintf(l1, cap, "Lay a path from your new hamlet along this side");
    else if (s->phase == TH_PH_FREE_PATH) snprintf(l1, cap, "Lay a free path here (%d left from the Causeway)", s->free_paths);
    else { cost_words(TH_COST_PATH, c, sizeof c); snprintf(l1, cap, "Lay a path here: %s", c); }
    if (th_sea_map(s)) snprintf(l2, cap, "Your longest run of paths and ships: %d. Five or more, the longest, holds Longest Path (2 points)", s->p[seat].path_len);
    else snprintf(l2, cap, "Your longest run of paths: %d. Five or more, the longest, holds Longest Path (2 points)", s->p[seat].path_len);
    break;
  case TH_MV_SHIP:
    if (s->phase == TH_PH_SETUP_PATH) snprintf(l1, cap, "Put out a ship from your new hamlet on this side (instead of a path)");
    else if (s->phase == TH_PH_FREE_PATH) snprintf(l1, cap, "Lay a free ship here (%d left from the Causeway)", s->free_paths);
    else { cost_words(TH_COST_SHIP, c, sizeof c); snprintf(l1, cap, "Build a ship here: %s (%d ships left)", c, s->p[seat].ships_left); }
    snprintf(l2, cap, "Ships join your hamlet, town or ship; a path and a ship join only at your own hamlet or town. Run of paths and ships: %d", s->p[seat].path_len);
    break;
  case TH_UI_SAIL:
    snprintf(l1, cap, "Sail this ship: it is at the open end of its line; then choose where it goes (once a turn)");
    snprintf(l2, cap, "It may go wherever a new ship could be built now; never beside the pirate");
    break;
  case TH_MV_SAIL:
    snprintf(l1, cap, "Sail the ship here, for nothing (one sail a turn)");
    snprintf(l2, cap, "Your run of paths and ships is %d now", s->p[seat].path_len);
    break;
  case TH_UI_UNSAIL: snprintf(l1, cap, "Leave the ship where it is and choose something else"); break;
  case TH_MV_PIRATE: {
    int8_t v[TH_MAX_PLAYERS];
    int n = th_victims(s, s->turn, a, v);
    snprintf(l1, cap, "Sail the pirate here: no ship may be built on, or sail to or from, this sea's sides while it stays");
    size_t o = (size_t)snprintf(l2, cap, n ? "Then take a card from a ship's owner here:" : "No ships here to take a card from");
    for (int i = 0; i < n && o < cap; i++) o += (size_t)snprintf(l2 + o, cap - o, " %s (%d)", TH_SEAT_NAMES[v[i]], th_cards(s, v[i]));
    break;
  }
  case TH_MV_ROLL:
    snprintf(l1, cap, "Roll the dice: every land with that number yields to the buildings on its corners");
    snprintf(l2, cap, th_sea_map(s) ? "A 7 sends the corsair or the pirate" : "A 7 sends the corsair");
    break;
  case TH_MV_END: snprintf(l1, cap, "End your turn"); break;
  case TH_MV_BUY: {
    cost_words(TH_COST_CHART, c, sizeof c);
    snprintf(l1, cap, "Draw a chart: %s", c);
    snprintf(l2, cap, "Left in the pile: %d Privateer, %d Causeway, %d Bounty, %d Levy, %d Landmark", s->deck[0], s->deck[1], s->deck[2], s->deck[3], s->deck[4]);
    break;
  }
  case TH_MV_PLAY: {
    char rule[160];
    th_shown_chart_rule(a, rule, sizeof rule);
    snprintf(l1, cap, "%s: %s", TH_CHART_NAMES[a], rule); snprintf(l2, cap, "One chart a turn; a chart drawn this turn waits for the next");
    break;
  }
  case TH_MV_BANK:
    if (a > 4) { snprintf(l1, cap, "The bank takes one kind at your rate (4, or 3 or 2 at your harbours) for one card"); break; }
    snprintf(l1, cap, "Trade %d %s to the bank for 1 %s", th_ratio(s, seat, a), TH_RES_NAMES[a], TH_RES_NAMES[b]);
    break;
  case TH_MV_OFFER: {
    char g1[80], g2[80];
    int8_t give[TH_RES], get[TH_RES];
    th_offer_parts(m, give, get);
    hand_words(give, g1, sizeof g1), hand_words(get, g2, sizeof g2);
    snprintf(l1, cap, "Offer %s: you give %s for %s", TH_SEAT_NAMES[a], g1, g2);
    snprintf(l2, cap, "%s holds %d card%s. Two offers a turn; a player who says no is not asked again this turn", TH_SEAT_NAMES[a], th_cards(s, a), th_cards(s, a) == 1 ? "" : "s");
    break;
  }
  case TH_MV_ACCEPT:
  case TH_MV_DECLINE: {
    char g1[80], g2[80];
    hand_words(s->offer_give, g1, sizeof g1), hand_words(s->offer_get, g2, sizeof g2);
    snprintf(l1, cap, k == TH_MV_ACCEPT ? "Accept: you get %s and give %s" : "Decline: keep your cards (%s may not ask you again this turn)",
             k == TH_MV_ACCEPT ? g1 : TH_SEAT_NAMES[s->turn], g2);
    break;
  }
  case TH_MV_DISCARD: snprintf(l1, cap, "Give back one %s (%d more to give back)", TH_RES_NAMES[a], s->p[seat].discard - 1); break;
  case TH_MV_CORSAIR: {
    int8_t v[TH_MAX_PLAYERS];
    int n = th_victims(s, s->turn, a, v);
    if (s->terrain[a] == TH_T_DUNES) snprintf(l1, cap, "Sail the corsair to the dunes");
    else snprintf(l1, cap, "Sail the corsair to these %s: the %d yields nothing while it stays", TH_TERRAIN_NAMES[s->terrain[a]], s->number[a]);
    size_t o = (size_t)snprintf(l2, cap, n ? "Then take a card from:" : "Nobody here to take a card from");
    for (int i = 0; i < n && o < cap; i++) o += (size_t)snprintf(l2 + o, cap - o, " %s (%d)", TH_SEAT_NAMES[v[i]], th_cards(s, v[i]));
    break;
  }
  case TH_MV_STEAL: {
    char g1[100];
    hand_words(s->p[a].res, g1, sizeof g1);
    snprintf(l1, cap, "Take a random card from %s", TH_SEAT_NAMES[a]);
    snprintf(l2, cap, "%s holds %s", TH_SEAT_NAMES[a], g1);
    break;
  }
  case TH_MV_PICK:
    if (s->pick_kind == 2) {
      int all = 0;
      for (int q = 0; q < s->players; q++)
        if (q != seat) all += s->p[q].res[a];
      snprintf(l1, cap, "Levy %s: every other player gives you all theirs (%d in all)", TH_RES_NAMES[a], all);
    } else snprintf(l1, cap, "Take a %s from the bank (%d pick%s left)", TH_RES_NAMES[a], s->picks, s->picks == 1 ? "" : "s");
    break;
  case TH_UI_TRADE: snprintf(l1, cap, "Trade: choose what you give and what you want, then offer it to a player or the bank"); break;
  case TH_UI_GIVE: snprintf(l1, cap, "Add one %s to what you give (you hold %d)", TH_RES_NAMES[a], s->p[seat].res[a]); break;
  case TH_UI_GET: snprintf(l1, cap, "Add one %s to what you want", TH_RES_NAMES[a]); break;
  case TH_UI_CLEAR: snprintf(l1, cap, "Clear the offer and start again"); break;
  case TH_UI_CLOSE: snprintf(l1, cap, "Close the trade table"); break;
  case TH_UI_MAP:
    snprintf(l1, cap, "Play on the %s island: %s", TH_MAP_DEFS[a].name, TH_MAP_DEFS[a].blurb);
    if (TH_MAP_DEFS[a].sea) {
      char b2[160];
      th_bonus_rule(a, b2, sizeof b2);
      snprintf(l2, cap, "Ships, the pirate and %d points to win. %s", TH_MAP_DEFS[a].win, b2);
    } else
      snprintf(l2, cap, "The lands, numbers and harbours are dealt anew each game; 6 and 8 never touch. The two home islands play the same rules");
    break;
  default: break;
  }
}

static const char *prompt_for(const th_state *s, int target, bool trade) {
  if (trade) return "{left|right|up|down} choose    {ok} add or send    {back} close the trade table";
  switch (s->phase) {
  case TH_PH_SETUP_HAMLET: return "{left|right|up|down} choose a lit corner    {ok} place a hamlet    {how_to_play} how to play";
  case TH_PH_SETUP_PATH:
    return th_sea_map(s) ? "{left|right|up|down} choose a path or a ship    {ok} lay it    {back} take the hamlet back"
                         : "{left|right|up|down} choose a side    {ok} lay the path    {back} take the hamlet back";
  case TH_PH_ROLL: return "{up|down} choose    {ok} confirm    {how_to_play} how to play";
  case TH_PH_DISCARD: return "{up|down} choose a card    {ok} give it back";
  case TH_PH_CORSAIR:
    return th_sea_map(s) ? "{left|right|up|down} choose a land or a sea    {ok} sail the corsair or the pirate there"
                         : "{left|right|up|down} choose a land    {ok} sail the corsair there";
  case TH_PH_STEAL: return "{up|down} choose a player    {ok} take a card";
  case TH_PH_REPLY: return "{up|down} choose    {ok} answer the offer";
  case TH_PH_PICK: return "{up|down} choose    {ok} take it";
  case TH_PH_FREE_PATH: return th_sea_map(s) ? "{left|right|up|down} choose a side    {ok} lay a free path or ship" : "{left|right|up|down} choose a side    {ok} lay a free path";
  default:
    if (TV.g->sail_from >= 0) return "{left|right|up|down} choose where it sails    {ok} sail it there    {back} leave it";
    return target >= TH_T_OPT0 ? "{left|right|up|down} choose    {ok} confirm    {back} take back    {how_to_play} how to play"
                               : "{left|right|up|down} choose    {ok} build here    {back} take back    {how_to_play} how to play";
  }
}

static const char *phase_words(const th_state *s) {
  switch (s->phase) {
  case TH_PH_SETUP_HAMLET:
  case TH_PH_SETUP_PATH: return "settling the island";
  case TH_PH_ROLL: return "to roll";
  case TH_PH_DISCARD: return "a 7: big hands give back half";
  case TH_PH_CORSAIR: return th_sea_map(s) ? "moving the corsair or the pirate" : "moving the corsair";
  case TH_PH_STEAL: return s->by_pirate ? "the pirate takes a card" : "the corsair takes a card";
  case TH_PH_REPLY: return "waiting for an answer";
  case TH_PH_FREE_PATH: return th_sea_map(s) ? "laying free paths or ships" : "laying free paths";
  case TH_PH_PICK: return "taking cards";
  default: return "building and trading";
  }
}

/* a small row of resource icons with counts, left to right from x; returns the end */
static float icon_row(float x, float y, float r, const int8_t v[TH_RES], cw_color ink) {
  char num[8];
  bool any = false;
  for (int k = 0; k < TH_RES; k++) {
    if (!v[k]) continue;
    any = true;
    th_icon_res(k, x + r, y, r);
    snprintf(num, sizeof num, "%d", v[k]);
    float w = text(x + r * 2.2f, y - r * 1.15f, r * 2.0f, ink, num, 0, 0);
    x += r * 2.6f + w + r * 0.6f;
  }
  if (!any) x += text(x, y - r * 0.9f, r * 1.5f, cw_hex(0x9a8f80ff), "nothing", 0, 0) + r;
  return x;
}

/* the offer on the table: who offers whom, what goes each way (also the composer's offer while it is being built) */
static void draw_offer(const th_state *s) {
  int8_t give[TH_RES], get[TH_RES];
  int from = s->turn, to = -1;
  bool composing = TV.g->trade_open;
  if (s->phase == TH_PH_REPLY) memcpy(give, s->offer_give, TH_RES), memcpy(get, s->offer_get, TH_RES), to = s->offer_to;
  else if (composing) memcpy(give, TV.g->give, TH_RES), memcpy(get, TV.g->get, TH_RES);
  else return;
  TV.stats.offer_shown++;
  cw_vec2 sz = cw_r2d_canvas_size();
  float h = sz.y * 0.13f, w = sz.x * 0.42f, x = sz.x * 0.33f, y = sz.y * 0.035f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), h * 0.12f, 8, cw_rgba(0.95f, 0.9f, 0.78f, 0.96f));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), h * 0.12f, h * 0.035f, 8, rgb(TH_SEAT_RGB[from], 1));
  cw_color ink = cw_hex(0x2a1d14ff);
  char line[96];
  if (to >= 0) snprintf(line, sizeof line, "%s offers %s", TH_SEAT_NAMES[from], TH_SEAT_NAMES[to]);
  else snprintf(line, sizeof line, "%s's offer", TH_SEAT_NAMES[from]);
  text(x + w * 0.5f, y + h * 0.05f, h * 0.25f, ink, line, 1, 0);
  float r = h * 0.13f, ry = y + h * 0.68f;
  text(x + w * 0.03f, ry - h * 0.15f, h * 0.2f, cw_hex(0x6a5034ff), "gives", 0, 0);
  float ex = icon_row(x + w * 0.16f, ry, r, give, ink);
  float mid = ex > x + w * 0.5f ? ex : x + w * 0.5f;
  text(mid, ry - h * 0.15f, h * 0.2f, cw_hex(0x6a5034ff), "for", 0, 0);
  icon_row(mid + w * 0.08f, ry, r, get, ink);
}

/* the how-to-play card: over play (with its close prompt) and as the title page */
static void draw_help(cw_vec2 sz, bool prompt) {
  cw_rect r = cw_rect_make(sz.x * 0.12f, sz.y * 0.07f, sz.x * 0.76f, sz.y * 0.86f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.4f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.94f, 0.9f, 0.8f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.2f, 0.32f, 0.4f, 1));
  cw_color ink = cw_rgba(0.13f, 0.1f, 0.08f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.02f, sz.y * 0.05f, ink, "How to play Tideholm", 1, 0);
  static const char *const LINES[] = {
    "Settle the island first to 10 points. Place two hamlets, each with a path; the second takes a card from each land around it.",
    "Each turn roll two dice: every land showing that number yields its card to each hamlet on its corners, two to a town.",
    "A 7 yields nothing: anyone holding more than 7 cards gives back half, then the roller sails the corsair to a land, which then "
    "yields nothing, and takes a random card from a player there.",
    "Every hand is open: everyone sees every card and chart. Trade by offering cards to one player (two offers a turn), or with the "
    "bank: 4 of a kind for 1, or 3 or 2 at a harbour you have built on.",
    "Charts are drawn from a pile: Privateer (move the corsair), Causeway (two free paths), Bounty (two cards), Levy (take one "
    "resource from everyone), Landmark (a point). One chart a turn, never the one just drawn.",
    "Points: hamlet 1, town 2, Landmark 1, Longest Path 2 (a run of 5 or more), Largest Fleet 2 (3 or more Privateers).",
  };
  /* a sea map: its own lines (ships, sailing, the pirate, islands, its target) */
  const th_state *st = TV.g && TV.g->match ? th_game_state(TV.g) : NULL;
  bool sea = st && th_sea_map(st) && prompt;
  char sea_lines[7][320];
  const char *lines[7];
  int nl = 6;
  for (int i = 0; i < 6; i++) lines[i] = LINES[i];
  if (sea) {
    const th_map *m = &TH_MAP_DEFS[st->map];
    char bonus[160];
    th_bonus_rule(st->map, bonus, sizeof bonus);
    snprintf(sea_lines[0], sizeof sea_lines[0], "%s: settle the islands first to %d points. Place two hamlets%s, each with a path or a ship; the second takes a card from each land around it.",
             m->name, m->win, m->home_only ? " on the home island" : " on any island (their islands are your home)");
    snprintf(sea_lines[1], sizeof sea_lines[1], "Ships (timber and kelp) lie on sides with sea, joined to your hamlet, town or ship; a path and a ship join only at your own hamlet or town. "
             "Once a turn sail the ship at the open end of a line (not one built this turn) to any place a new ship could go.");
    snprintf(sea_lines[2], sizeof sea_lines[2], "A 7 yields nothing: anyone holding more than 7 cards gives back half, then the roller sails the corsair to a land or the pirate to a sea "
             "and takes a random card from a player there. No ship is built, or sails, beside the pirate.");
    snprintf(sea_lines[3], sizeof sea_lines[3], "Points: hamlet 1, town 2, Landmark 1, Longest Path 2 (paths and ships, a run of 5 or more), Largest Fleet 2. %s.", bonus);
    lines[0] = sea_lines[0], lines[1] = LINES[1], lines[2] = sea_lines[2], lines[3] = sea_lines[1], lines[4] = LINES[3], lines[5] = LINES[4], lines[6] = sea_lines[3];
    nl = 7;
  }
  float y = r.y + sz.y * 0.095f, ts = sea ? sz.y * 0.024f : sz.y * 0.027f;
  for (int i = 0; i < nl; i++) {
    y += wrap(r.x + sz.x * 0.03f, y, r.w - sz.x * 0.06f, ts, ink, lines[i]) + sz.y * (sea ? 0.008f : 0.012f);
  }
  /* the costs, as icons */
  static const char *const WHAT[5] = { "Path", "Hamlet", "Town", "Chart", "Ship" };
  const int8_t *COST[5] = { TH_COST_PATH, TH_COST_HAMLET, TH_COST_TOWN, TH_COST_CHART, TH_COST_SHIP };
  int nc = sea ? 5 : 4;
  float cy = r.y + r.h - sz.y * (prompt ? 0.2f : 0.15f);
  /* the five resources by name, then what each thing costs */
  for (int k = 0; k < TH_RES; k++) {
    float lx = r.x + sz.x * 0.03f + (float)k * r.w * 0.19f;
    th_icon_res(k, lx + sz.y * 0.018f, cy - sz.y * 0.075f, sz.y * 0.018f);
    text(lx + sz.y * 0.045f, cy - sz.y * 0.093f, sz.y * 0.026f, ink, TH_RES_NAMES[k], 0, 0);
  }
  for (int i = 0; i < nc; i++) {
    float cx = r.x + sz.x * 0.03f + (float)i * r.w * (sea ? 0.195f : 0.245f);
    text(cx, cy - sz.y * 0.035f, sz.y * 0.028f, ink, WHAT[i], 0, 0);
    icon_row(cx, cy + sz.y * 0.025f, sz.y * 0.016f, COST[i], ink);
  }
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor onto it, to read what it is    {look} look closer", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * (prompt ? 0.11f : 0.06f)), sz.y * 0.027f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} back to the island", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.06f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

static void draw_results(void) {
  const th_state *s = th_game_state(TV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.3f, sz.y * 0.2f, sz.x * 0.55f, sz.y * (0.2f + 0.075f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.07f, 0.06f, 0.05f, 0.93f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  char line[96];
  snprintf(line, sizeof line, "%s settles Tideholm", TH_SEAT_NAMES[s->winner]);
  text(r.x + r.w * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.055f, seat_ink(s->winner), line, 1, 0);
  bool sea = th_sea_map(s);
  int ncol = sea ? 7 : 6;
  float colw = sea ? 0.098f : 0.115f;
  static const char *const HEAD[7] = { "hamlets", "towns", "landmarks", "path", "fleet", "islands", "total" };
  for (int i = 0; i < ncol; i++)
    text(r.x + r.w * (0.33f + colw * (float)i), r.y + sz.y * 0.11f, sz.y * 0.022f, cw_hex(0xd8c8a8ff), HEAD[i == ncol - 1 ? 6 : i], 1, 0);
  int order[TH_MAX_PLAYERS];
  for (int i = 0; i < s->players; i++) order[i] = i;
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++)
      if (th_points(s, order[j]) > th_points(s, order[i]) || (order[j] == s->winner && order[i] != s->winner)) {
        int t = order[i];
        order[i] = order[j], order[j] = t;
      }
  for (int k = 0; k < s->players; k++) {
    int p = order[k];
    const th_player *pl = &s->p[p];
    float y = r.y + sz.y * (0.155f + 0.075f * (float)k);
    fit_text(r.x + r.w * 0.04f, y, sz.y * 0.034f, r.w * 0.22f, seat_ink(p), TH_SEAT_NAMES[p], 0, 0);
    int ham = TH_HAMLETS - pl->hamlets_left, town = TH_TOWNS - pl->towns_left;
    int v[7] = { ham, 2 * town, pl->charts[TH_C_LANDMARK], s->longest == p ? 2 : 0, s->fleet == p ? 2 : 0, pl->bonus, th_points(s, p) };
    if (!sea) v[5] = v[6];
    for (int i = 0; i < ncol; i++) {
      snprintf(line, sizeof line, i < ncol - 1 ? "+%d" : "%d", v[i]);
      text(r.x + r.w * (0.33f + colw * (float)i), y, sz.y * 0.034f, i == ncol - 1 ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void th_view_hud(float dt, bool help) {
  if (!TV.g->match) return;
  const th_state *s = th_game_state(TV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  draw_panels();
  if (TV.g->setup_open) { /* the setup card: the island is chosen before the first hamlet */
    cw_r2d_round_rect(th_hud_setup_title_rect(), sz.y * 0.02f, 8, cw_rgba(0.07f, 0.06f, 0.05f, 0.88f));
    text(sz.x * 0.54f, sz.y * 0.032f, sz.y * 0.04f, cw_hex(0xf6e7bdff), SETUP_TITLE, 1, 0);
    cw_r2d_rect(cw_rect_make(0, sz.y * 0.865f, sz.x, sz.y * 0.135f), cw_rgba(0.03f, 0.03f, 0.04f, 0.9f));
    int p = 0;
    while (p < s->players && th_game_is_cpu(TV.g, p)) p++;
    int tg = bk_select_hover(TV.g->sel) >= 0 ? bk_select_hover(TV.g->sel) : bk_select_target(TV.g->sel, p);
    if (tg >= 0 && TV.g->tmove[tg] != BK_MOVE_NONE) {
      char l1[256], l2[256];
      choice_words(s, p, TV.g->tmove[tg], l1, l2, sizeof l1);
      fit_text(sz.x * 0.5f, sz.y * 0.872f, sz.y * 0.031f, sz.x * 0.96f, cw_hex(0xf6e9cbff), l1, 1, 0);
      fit_text(sz.x * 0.5f, sz.y * 0.912f, sz.y * 0.025f, sz.x * 0.96f, cw_hex(0xcfc2a6ff), l2, 1, 0);
    }
    cw_prompt_text(f, "{up|down} choose an island    {ok} play on it", p, cw_v2(sz.x * 0.5f, sz.y * 0.955f), sz.y * 0.031f, cw_rgba(1, 1, 1, 0.95f), CW_ALIGN_CENTER);
    th_tips_draw(dt, true);
    (void)help;
    return;
  }
  /* changes to the hands: pills beside each panel (right of it, in the panel's own rows), newest outermost; they swell in
   * and fade, and never sit on the panel's words or numbers */
  for (int q = 0; q < s->players; q++) {
    cw_rect pr = panel_rect(q);
    float ph = pr.h * 0.2f, x = pr.x + pr.w + sz.x * 0.004f;
    for (int i = 0; i < TH_PILLS; i++) {
      const th_pill *pl = &TV.pill[i];
      if (!pl->live || pl->seat != q || !pl->value) continue;
      int younger = 0; /* the newest three only: the row stays off the island */
      for (int j = 0; j < TH_PILLS; j++)
        younger += j != i && TV.pill[j].live && TV.pill[j].seat == q && TV.pill[j].value && (TV.pill[j].age < pl->age || (TV.pill[j].age == pl->age && j > i));
      if (younger >= 3) continue;
      float t = pl->age / TH_PILL_LIFE, a = t < 0.12f ? t / 0.12f : t > 0.7f ? (1 - t) / 0.3f : 1;
      char num[8];
      snprintf(num, sizeof num, "%+d", pl->value);
      float pw = ph * 1.05f + text_w(ph * 0.7f, num) + ph * 0.25f;
      float y = pl->res < 0 ? pr.y + pr.h * 0.04f : pr.y + pr.h * 0.5f - ph * 0.5f;
      cw_r2d_round_rect(cw_rect_make(x, y, pw, ph), ph * 0.3f, 8, cw_rgba(0.07f, 0.06f, 0.05f, 0.9f * a));
      cw_r2d_round_rect_lines(cw_rect_make(x, y, pw, ph), ph * 0.3f, ph * 0.06f, 8, pl->value > 0 ? cw_rgba(0.6f, 0.9f, 0.5f, a) : cw_rgba(1.0f, 0.55f, 0.45f, a));
      if (pl->res < 0) icon_star(x + ph * 0.55f, y + ph * 0.5f, ph * 0.33f, cw_rgba(0.95f, 0.78f, 0.29f, a));
      else th_icon_res(pl->res, x + ph * 0.55f, y + ph * 0.5f, ph * 0.33f);
      bk__audit_transient = a < 1; /* it inks itself on its own pill, fading with it (never re-inked dark on the sea) */
      /* outlined: a card landing in the row can pass behind the pill as it fades in */
      text(x + ph * 1.0f, y + ph * 0.08f, ph * 0.7f, pl->value > 0 ? cw_rgba(0.75f, 0.97f, 0.65f, a) : cw_rgba(1.0f, 0.7f, 0.62f, a), num, 0, ph * 0.08f);
      bk__audit_transient = false;
      x += pw + sz.x * 0.003f;
    }
  }
  int turn = bk_match_turn(TV.g->match);
  char line[128];
  /* the turn banner, top middle over the sea: whose turn, what is happening, the last roll */
  if (!bk_match_over(TV.g->match)) {
    snprintf(line, sizeof line, "%s: %s", TH_SEAT_NAMES[s->turn], phase_words(s));
    float bw = text_w(sz.y * 0.034f, line) + sz.y * 0.06f;
    bool offer = s->phase == TH_PH_REPLY || TV.g->trade_open;
    float by = offer ? sz.y * 0.175f : sz.y * 0.02f;
    cw_r2d_round_rect(cw_rect_make(sz.x * 0.54f - bw * 0.5f, by, bw, sz.y * 0.055f), sz.y * 0.02f, 8, cw_rgba(0.07f, 0.06f, 0.05f, 0.82f));
    text(sz.x * 0.54f, by + sz.y * 0.008f, sz.y * 0.034f, seat_ink(s->turn), line, 1, 0);
    if (s->dice && s->phase != TH_PH_SETUP_HAMLET && s->phase != TH_PH_SETUP_PATH && s->phase != TH_PH_ROLL) {
      snprintf(line, sizeof line, "rolled %d", s->dice);
      text(sz.x * 0.54f + bw * 0.5f + sz.y * 0.015f, by + sz.y * 0.01f, sz.y * 0.03f, cw_hex(0xf4efe4ff), line, 0, 2.5f);
    }
    if (s->last_offer_result && s->phase == TH_PH_MAIN && !TV.g->trade_open) {
      snprintf(line, sizeof line, s->last_offer_result == 1 ? "%s accepted the offer" : "%s declined the offer", TH_SEAT_NAMES[s->offer_to]);
      text(sz.x * 0.54f, by + sz.y * 0.065f, sz.y * 0.028f, s->last_offer_result == 1 ? cw_hex(0xb8f0a0ff) : cw_hex(0xffc0a8ff), line, 1, 2.5f);
    }
  }
  draw_offer(s);
  /* the focus band: what the choice does, what it costs, and the prompt */
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.865f, sz.x, sz.y * 0.135f), cw_rgba(0.03f, 0.03f, 0.04f, 0.9f));
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y * 0.955f);
  if (bk_match_over(TV.g->match)) {
    draw_results();
    if (TV.g->over_ticks > 240) cw_prompt_text(f, "{ok} play again", -1, at, sz.y * 0.032f, ink, CW_ALIGN_CENTER);
  } else if (turn >= 0) {
    bool cpu = th_game_is_cpu(TV.g, turn);
    int tg = bk_select_target(TV.g->sel, turn);
    bk_move m = tg >= 0 ? TV.g->tmove[tg] : BK_MOVE_NONE;
    char l1[256], l2[256];
    int hv = bk_select_hover(TV.g->sel);
    if (hv >= 0 && TV.g->tmove[hv] != BK_MOVE_NONE && TV.g->ton[hv]) m = TV.g->tmove[hv]; /* a lit choice under the pointer */
    /* the band: the cursor's choice (anything else the pointer rests on is told in its tooltip) */
    if (m != BK_MOVE_NONE) {
      choice_words(s, turn, m, l1, l2, sizeof l1);
      fit_text(sz.x * 0.5f, sz.y * 0.872f, sz.y * 0.031f, sz.x * 0.96f, cw_hex(0xf6e9cbff), l1, 1, 0);
      if (l2[0]) fit_text(sz.x * 0.5f, sz.y * 0.912f, sz.y * 0.025f, sz.x * 0.96f, cw_hex(0xcfc2a6ff), l2, 1, 0);
    }
    if (cpu) {
      snprintf(line, sizeof line, s->phase == TH_PH_REPLY ? "%s is thinking about the offer" : "%s is thinking", TH_SEAT_NAMES[turn]);
      text(sz.x * 0.5f, sz.y * 0.948f, sz.y * 0.031f, seat_ink(turn), line, 1, 0);
    } else {
      cw_prompt_text(f, prompt_for(s, tg, TV.g->trade_open), turn, at, sz.y * 0.031f, ink, CW_ALIGN_CENTER);
    }
  }
  th_tips_draw(dt, help || bk_match_over(TV.g->match));
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}

void th_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
