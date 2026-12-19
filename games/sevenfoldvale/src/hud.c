/* Sevenfold Vale HUD and painted faces (view_internal.h): option plaques, power actions, boons, the path board, the
 * player panels with their power bowls, the round tiles, the focus panel, prompts, the how-to-play card and the
 * results. Plain words for players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_contrast.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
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
/* text no wider than maxw: the size shrinks to fit */
static float fit_text(float x, float y, float size, float maxw, cw_color col, const char *str, int align, float outline) {
  float w = text_w(size, str);
  if (w > maxw) size *= maxw / w;
  return text(x, y, size, col, str, align, outline);
}
static void wrap(float x, float y, float w, float size, cw_color col, const char *s, int align) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = col, .wrap_width = w, .align = align ? CW_ALIGN_CENTER : CW_ALIGN_LEFT, .fixed_size = true,
                       .own_backdrop = true };
  cw_r2d_text(f, s, cw_v2(x, y), &st);
}

/* ── icons ── */
static void icon_coin(float cx, float cy, float r) {
  cw_r2d_circle(cw_v2(cx, cy), r, 24, cw_hex(0x8a6418ff));
  cw_r2d_circle(cw_v2(cx, cy), r * 0.86f, 24, cw_hex(0xf2c64aff));
  cw_r2d_circle(cw_v2(cx - r * 0.2f, cy - r * 0.2f), r * 0.3f, 12, cw_hex(0xfde9a0ff));
}
static void icon_worker(float cx, float cy, float r) {
  cw_color c = cw_hex(0xd9a066ff), d = cw_hex(0x6b4321ff);
  cw_r2d_round_rect(cw_rect_make(cx - r * 0.62f, cy - r * 0.05f, r * 1.24f, r * 1.0f), r * 0.4f, 6, d);
  cw_r2d_round_rect(cw_rect_make(cx - r * 0.5f, cy + r * 0.03f, r * 1.0f, r * 0.86f), r * 0.34f, 6, c);
  cw_r2d_circle(cw_v2(cx, cy - r * 0.45f), r * 0.42f, 18, d);
  cw_r2d_circle(cw_v2(cx, cy - r * 0.45f), r * 0.34f, 18, c);
}
static void icon_sage(float cx, float cy, float r) {
  cw_color c = cw_hex(0xb48ce0ff), d = cw_hex(0x3e2560ff);
  cw_vec2 robe[3] = { { cx - r * 0.75f, cy + r * 0.95f }, { cx + r * 0.75f, cy + r * 0.95f }, { cx, cy - r * 1.0f } };
  cw_r2d_polygon(robe, 3, d);
  cw_vec2 in[3] = { { cx - r * 0.58f, cy + r * 0.85f }, { cx + r * 0.58f, cy + r * 0.85f }, { cx, cy - r * 0.78f } };
  cw_r2d_polygon(in, 3, c);
  cw_r2d_circle(cw_v2(cx, cy - r * 0.15f), r * 0.24f, 14, cw_hex(0xf1e4d0ff));
}
static void icon_power(float cx, float cy, float r) {
  cw_r2d_circle(cw_v2(cx, cy), r, 24, cw_hex(0x3a1f63ff));
  cw_r2d_circle(cw_v2(cx, cy), r * 0.84f, 24, cw_hex(0x9b59e6ff));
  cw_r2d_circle(cw_v2(cx - r * 0.25f, cy - r * 0.25f), r * 0.28f, 12, cw_hex(0xe7d4ffff));
}
static void icon_step(float cx, float cy, float r) { /* a spade */
  cw_r2d_rect(cw_rect_make(cx - r * 0.09f, cy - r * 1.0f, r * 0.18f, r * 1.1f), cw_hex(0x7a5230ff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.32f, cy - r * 1.02f, r * 0.64f, r * 0.16f), cw_hex(0x7a5230ff));
  cw_vec2 blade[5] = { { cx - r * 0.5f, cy + r * 0.05f }, { cx + r * 0.5f, cy + r * 0.05f }, { cx + r * 0.42f, cy + r * 0.7f },
                       { cx, cy + r * 1.0f }, { cx - r * 0.42f, cy + r * 0.7f } };
  cw_r2d_polygon(blade, 5, cw_hex(0x9aa0a8ff));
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
static void icon_land(int t, float cx, float cy, float r) {
  cw_vec2 hx[6];
  for (int i = 0; i < 6; i++) hx[i] = cw_v2(cx + r * cosf((float)M_PI / 6 + (float)i * (float)M_PI / 3), cy + r * sinf((float)M_PI / 6 + (float)i * (float)M_PI / 3));
  cw_r2d_polygon(hx, 6, rgb(SV_LAND_RGB[t], 1));
  cw_r2d_polygon_lines(hx, 6, r * 0.1f, cw_hex(0x1c1610ff));
}
static void icon_boat(float cx, float cy, float r) {
  cw_vec2 hull[4] = { { cx - r, cy + r * 0.2f }, { cx + r, cy + r * 0.2f }, { cx + r * 0.65f, cy + r * 0.65f }, { cx - r * 0.65f, cy + r * 0.65f } };
  cw_r2d_polygon(hull, 4, cw_hex(0x7a5230ff));
  cw_vec2 sail[3] = { { cx + r * 0.05f, cy - r * 0.95f }, { cx + r * 0.75f, cy + r * 0.1f }, { cx + r * 0.05f, cy + r * 0.1f } };
  cw_r2d_polygon(sail, 3, cw_hex(0xf3ead6ff));
  cw_r2d_rect(cw_rect_make(cx - r * 0.04f, cy - r * 0.95f, r * 0.08f, r * 1.15f), cw_hex(0x4a3220ff));
}
static void icon_building(int k, float cx, float cy, float s, cw_color c) {
  cw_color d = cw_hex(0x2b1f16ff);
  switch (k) {
  case SV_B_COTTAGE: {
    cw_r2d_rect(cw_rect_make(cx - s * 0.5f, cy - s * 0.05f, s, s * 0.6f), c);
    cw_vec2 roof[3] = { { cx - s * 0.66f, cy }, { cx + s * 0.66f, cy }, { cx, cy - s * 0.55f } };
    cw_r2d_polygon(roof, 3, d);
    cw_r2d_rect(cw_rect_make(cx - s * 0.1f, cy + s * 0.22f, s * 0.2f, s * 0.33f), d);
    break;
  }
  case SV_B_MARKET: {
    cw_r2d_rect(cw_rect_make(cx - s * 0.7f, cy - s * 0.2f, s * 1.4f, s * 0.75f), c);
    cw_vec2 roof[3] = { { cx - s * 0.85f, cy - s * 0.15f }, { cx + s * 0.85f, cy - s * 0.15f }, { cx, cy - s * 0.65f } };
    cw_r2d_polygon(roof, 3, d);
    for (int i = 0; i < 4; i++) cw_r2d_rect(cw_rect_make(cx - s * 0.7f + (float)i * s * 0.35f, cy + s * 0.05f, s * 0.18f, s * 0.12f), d);
    break;
  }
  case SV_B_SHRINE: {
    cw_r2d_rect(cw_rect_make(cx - s * 0.42f, cy - s * 0.05f, s * 0.84f, s * 0.6f), c);
    cw_vec2 roof[3] = { { cx - s * 0.6f, cy }, { cx + s * 0.6f, cy }, { cx, cy - s * 0.65f } };
    cw_r2d_polygon(roof, 3, d);
    cw_r2d_rect(cw_rect_make(cx - s * 0.03f, cy - s * 0.95f, s * 0.06f, s * 0.32f), d);
    break;
  }
  case SV_B_KEEP: {
    cw_r2d_rect(cw_rect_make(cx - s * 0.4f, cy - s * 0.55f, s * 0.8f, s * 1.1f), c);
    for (int i = 0; i < 3; i++) cw_r2d_rect(cw_rect_make(cx - s * 0.4f + (float)i * s * 0.31f, cy - s * 0.72f, s * 0.18f, s * 0.2f), c);
    cw_r2d_rect(cw_rect_make(cx - s * 0.1f, cy + s * 0.2f, s * 0.2f, s * 0.35f), d);
    break;
  }
  default: {
    cw_r2d_rect(cw_rect_make(cx - s * 0.6f, cy - s * 0.05f, s * 1.2f, s * 0.6f), c);
    cw_r2d_circle(cw_v2(cx, cy - s * 0.05f), s * 0.55f, 24, d);
    cw_r2d_circle(cw_v2(cx, cy - s * 0.05f), s * 0.46f, 24, c);
    cw_r2d_rect(cw_rect_make(cx - s * 0.6f, cy - s * 0.05f, s * 1.2f, s * 0.6f), c);
    break;
  }
  }
}
/* a resource icon: 0 coins, 1 workers, 2 sages, 3 power, 4 steps, 5 points */
static void icon_res(int k, float cx, float cy, float r) {
  switch (k) {
  case 0: icon_coin(cx, cy, r); break;
  case 1: icon_worker(cx, cy, r); break;
  case 2: icon_sage(cx, cy, r); break;
  case 3: icon_power(cx, cy, r); break;
  case 4: icon_step(cx, cy, r); break;
  default: icon_star(cx, cy, r, cw_hex(0xf2c64aff)); break;
  }
}

/* ── faces ── */
static void wood(float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x3b2617ff));
  for (int i = 0; i < 12; i++) cw_r2d_rect(cw_rect_make(0, h * (float)i / 12, w, h * 0.02f), cw_rgba(0.1f, 0.05f, 0.02f, 0.25f));
  cw_r2d_rect_lines(cw_rect_make(h * 0.05f, h * 0.05f, w - h * 0.1f, h * 0.9f), h * 0.03f, cw_hex(0xc9a45aff));
}
static void parchment(float w, float h, uint32_t band) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf0e4c6ff));
  for (int i = 0; i < 30; i++) cw_r2d_rect(cw_rect_make(0, h * (float)i / 30, w, h * 0.008f), cw_rgba(0.6f, 0.5f, 0.35f, 0.05f));
  if (band) cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.07f), rgb(band, 1));
  cw_r2d_rect_lines(cw_rect_make(w * 0.03f, w * 0.03f, w * 0.94f, h - w * 0.06f), w * 0.015f, cw_hex(0x3b2a1aff));
}
static const cw_color BRASS = { 0.95f, 0.86f, 0.63f, 1 };

/* an option plaque: a small icon on the left, a big word filling the rest (it must read at the table camera) */
static void plaque(float w, float h, const char *label, int icon, int arg) {
  wood(w, h);
  float ix = h * 0.34f, iy = h * 0.5f, ir = h * 0.19f;
  switch (icon) {
  case 0: icon_boat(ix, iy, ir); break;
  case 1: icon_step(ix, iy, ir); break;
  case 2: icon_building(SV_B_KEEP, ix, iy + ir * 0.15f, ir, cw_hex(0xd8cbb0ff)); break;
  case 3: icon_star(ix, iy, ir, BRASS); break;
  case 4: icon_building(arg, ix, iy + ir * 0.2f, ir * 1.1f, cw_hex(0xe7dcc4ff)); break;
  case 5: icon_power(ix, iy, ir); break;
  case 6: icon_land(arg, ix, iy, ir * 1.1f); break;
  default: break;
  }
  float x0 = h * 0.6f, x1 = w - h * 0.08f;
  fit_text((x0 + x1) * 0.5f, h * 0.24f, h * 0.38f, x1 - x0, BRASS, label, 1, 0);
}
/* a folk's plaque: its name big across the top, its home land below */
static void folk_plaque(int f, float w, float h) {
  wood(w, h);
  fit_text(w * 0.5f, h * 0.1f, h * 0.36f, w - h * 0.2f, BRASS, SV_FOLK[f].name, 1, 0);
  icon_land(f, w * 0.3f, h * 0.7f, h * 0.15f);
  text(w * 0.36f, h * 0.53f, h * 0.3f, cw_hex(0xe8dcc0ff), SV_LAND_NAMES[f], 0, 0);
}

static void paint_paths(float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2d2a3aff));
  /* rows run from step 10 at the far end to step 0 near the players (layout.h: 0.5 m a step on a 6.25 m board whose
   * step 0 sits 5.405 m from its top edge); the scale of steps and the power they pay down the left, the four paths in
   * columns to its right, the marked steps lit in each */
  const float board_h = 6.25f, mpx = w / SV_PATH_BOARD_W, col_w = SV_PATH_W * mpx;
  static const int AT[4] = { 3, 5, 7, 10 }, GAIN[4] = { 1, 2, 2, 3 };
  float gx = 0.5f * SV_PATH_GUTTER * mpx;
  for (int i = 0; i <= SV_PATH_TOP; i++) {
    float fy = (5.405f - 0.5f * (float)i) / board_h * h;
    int gain = 0;
    for (int k = 0; k < 4; k++) gain = AT[k] == i ? GAIN[k] : gain;
    char num[8];
    snprintf(num, sizeof num, "%d", i);
    text(0.22f * mpx, fy - h * 0.028f, h * 0.048f, cw_hex(0xf1eaffff), num, 1, 0);
    if (gain) {
      icon_power(0.53f * mpx, fy, h * 0.021f);
      snprintf(num, sizeof num, "%d", gain);
      text(0.53f * mpx, fy - h * 0.016f, h * 0.028f, cw_hex(0xffffffff), num, 1, 0);
    }
  }
  for (int t = 0; t < SV_PATHS; t++) {
    float cx = (0.5f * SV_PATH_BOARD_W + 0.5f * SV_PATH_GUTTER + ((float)t - 1.5f) * SV_PATH_W) * mpx;
    cw_r2d_rect(cw_rect_make(cx - col_w * 0.47f, h * 0.03f, col_w * 0.94f, h * 0.85f), rgb(SV_PATH_RGB[t], 0.2f));
    for (int i = 0; i <= SV_PATH_TOP; i++) {
      float fy = (5.405f - 0.5f * (float)i) / board_h * h;
      bool mark = i == 3 || i == 5 || i == 7 || i == 10;
      cw_r2d_round_rect(cw_rect_make(cx - col_w * 0.43f, fy - h * 0.036f, col_w * 0.86f, h * 0.072f), h * 0.01f, 6,
                        mark ? rgb(SV_PATH_RGB[t], 0.8f) : cw_rgba(0.95f, 0.92f, 0.85f, 0.12f));
    }
    /* its name at the foot, where the cursor stops to send a sage */
    float fy = (5.405f + 0.55f) / board_h * h;
    cw_r2d_round_rect(cw_rect_make(cx - col_w * 0.48f, fy - h * 0.032f, col_w * 0.96f, h * 0.064f), h * 0.012f, 6, rgb(SV_PATH_RGB[t], 1));
    fit_text(cx, fy - h * 0.025f, h * 0.042f, col_w * 0.88f, cw_hex(0x1a1420ff), SV_PATH_NAMES[t], 1, 0);
  }
}

/* the tiles on the far edge: two rows, each one big icon and one big number (they must read at the table camera) */
#define TILE_Y1 0.27f
#define TILE_Y2 0.74f
#define TILE_R 0.19f
#define TILE_TEXT 0.44f
static void tile_row(float w, float h, float y, const char *num, cw_color ink) {
  text(w * 0.68f, h * (y - 0.25f), h * TILE_TEXT, ink, num, 1, 0);
}
static void paint_power(int a, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2a1d40ff));
  cw_r2d_rect_lines(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h * 0.92f), w * 0.025f, cw_hex(0xb48ce0ff));
  cw_r2d_rect(cw_rect_make(w * 0.1f, h * 0.495f, w * 0.8f, h * 0.012f), cw_hex(0x6b4aa0ff));
  char line[16];
  icon_power(w * 0.27f, h * TILE_Y1, h * TILE_R);
  snprintf(line, sizeof line, "%d", SV_POWER_COST[a]);
  tile_row(w, h, TILE_Y1, line, cw_hex(0xf1e6ffff));
  static const int ICON[SV_POWER_ACTS] = { 2, 1, 0, 4, 4 }, N[SV_POWER_ACTS] = { 1, 2, 7, 1, 2 };
  icon_res(ICON[a], w * 0.27f, h * TILE_Y2, h * TILE_R);
  snprintf(line, sizeof line, "%d", N[a]);
  tile_row(w, h, TILE_Y2, line, cw_hex(0xffffffff));
}

static void paint_boon(int b, float w, float h) {
  parchment(w, h, 0xc9a45a);
  /* its income on top, its extra below */
  cw_color ink = cw_hex(0x2b1d10ff);
  float x = w * 0.27f, y1 = h * TILE_Y1, y2 = h * TILE_Y2, r = h * TILE_R;
  cw_color wall = cw_hex(0xa0763eff), gold = cw_hex(0xc9a032ff);
  switch (b) {
  case 0: icon_coin(x, y1, r); tile_row(w, h, TILE_Y1, "+2", ink); icon_step(x, y2, r); tile_row(w, h, TILE_Y2, "1", ink); break;
  case 1: icon_worker(x, y1, r); tile_row(w, h, TILE_Y1, "+1", ink); icon_power(x, y2, r); tile_row(w, h, TILE_Y2, "+3", ink); break;
  case 2: icon_sage(w * 0.3f, h * 0.5f, h * 0.26f); tile_row(w, h, 0.5f, "+1", ink); break;
  case 3: icon_coin(w * 0.3f, h * 0.5f, h * 0.24f); tile_row(w, h, 0.5f, "+4", ink); break;
  case 4:
    icon_coin(x, y1, r); tile_row(w, h, TILE_Y1, "+2", ink);
    icon_building(SV_B_COTTAGE, w * 0.22f, y2, r * 1.15f, wall);
    text(w * 0.53f, y2 - h * 0.25f, h * TILE_TEXT, ink, "1", 1, 0);
    icon_star(w * 0.8f, y2, r * 0.85f, gold);
    break;
  case 5:
    icon_worker(x, y1, r); tile_row(w, h, TILE_Y1, "+1", ink);
    icon_building(SV_B_MARKET, w * 0.22f, y2, r * 0.95f, wall);
    text(w * 0.53f, y2 - h * 0.25f, h * TILE_TEXT, ink, "2", 1, 0);
    icon_star(w * 0.8f, y2, r * 0.85f, gold);
    break;
  default: icon_power(x, y1, r); tile_row(w, h, TILE_Y1, "+3", ink); icon_boat(x, y2, r); tile_row(w, h, TILE_Y2, "+1", ink); break;
  }
}

static void paint_town(int k, float w, float h) {
  wood(w, h);
  static const int VP[SV_TOWN_KINDS] = { 5, 7, 9, 6 }, N[SV_TOWN_KINDS] = { 6, 2, 1, 8 }, ICON[SV_TOWN_KINDS] = { 0, 1, 2, 3 };
  char line[16];
  icon_star(h * 0.45f, h * 0.5f, h * 0.25f, BRASS);
  snprintf(line, sizeof line, "%d", VP[k]);
  text(h * 0.95f, h * 0.24f, h * 0.48f, BRASS, line, 1, 0);
  icon_res(ICON[k], w * 0.62f, h * 0.5f, h * 0.22f);
  snprintf(line, sizeof line, "%d", N[k]);
  text(w * 0.82f, h * 0.24f, h * 0.48f, BRASS, line, 1, 0);
}

void sv_paint_face(int face, cw_vec2 px) {
  float w = px.x, h = px.y;
  if (face >= SV_FACE_POWER0 && face < SV_FACE_POWER0 + SV_POWER_ACTS) { paint_power(face - SV_FACE_POWER0, w, h); return; }
  if (face >= SV_FACE_BOON0 && face < SV_FACE_BOON0 + SV_BOONS) { paint_boon(face - SV_FACE_BOON0, w, h); return; }
  if (face == SV_FACE_PATHS) { paint_paths(w, h); return; }
  if (face >= SV_FACE_TOWN0 && face < SV_FACE_TOWN0 + SV_TOWN_KINDS) { paint_town(face - SV_FACE_TOWN0, w, h); return; }
  if (face >= SV_FACE_FOLK0 && face < SV_FACE_FOLK0 + SV_FOLKS) {
    folk_plaque(face - SV_FACE_FOLK0, w, h);
    return;
  }
  switch (face) {
  case SV_FACE_SHIP: plaque(w, h, "Shipping", 0, 0); break;
  case SV_FACE_DIG: plaque(w, h, "Digging", 1, 0); break;
  case SV_FACE_KEEPSTEP: plaque(w, h, "Keep step", 2, 0); break;
  case SV_FACE_BOONSTEP: plaque(w, h, "Boon step", 1, 0); break;
  case SV_FACE_PASS: plaque(w, h, "Pass", 3, 0); break;
  case SV_FACE_BUILD: plaque(w, h, "Build", 4, SV_B_COTTAGE); break;
  case SV_FACE_LEAVE: plaque(w, h, "Leave bare", 1, 0); break;
  case SV_FACE_SHRINE: plaque(w, h, "Shrine", 4, SV_B_SHRINE); break;
  case SV_FACE_KEEP: plaque(w, h, "Keep", 4, SV_B_KEEP); break;
  case SV_FACE_TAKE: plaque(w, h, "Take power", 5, 0); break;
  case SV_FACE_DECLINE: plaque(w, h, "Decline", 3, 0); break;
  default: cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x3b2617ff)); break;
  }
}

int sv_option_face(const sv_state *s, bk_move m) {
  (void)s;
  int k = sv_mv_kind(m), a = sv_mv_a(m);
  switch (k) {
  case SV_MV_FOLK: return SV_FACE_FOLK0 + a;
  case SV_MV_SHIP: return SV_FACE_SHIP;
  case SV_MV_DIG: return SV_FACE_DIG;
  case SV_MV_SPECIAL: return a ? SV_FACE_BOONSTEP : SV_FACE_KEEPSTEP;
  case SV_MV_PASS: return SV_FACE_PASS;
  case SV_MV_BUILD: return SV_FACE_BUILD;
  case SV_MV_LEAVE: return SV_FACE_LEAVE;
  case SV_MV_SHRINE: return SV_FACE_SHRINE;
  case SV_MV_KEEP: return SV_FACE_KEEP;
  case SV_MV_TOWN: return SV_FACE_TOWN0 + a;
  case SV_MV_TAKE: return SV_FACE_TAKE;
  case SV_MV_DECLINE: return SV_FACE_DECLINE;
  default: return SV_FACE_PASS;
  }
}

/* ── the player panels ── */
/* The panels share the strip above the boons: four side by side at the size they always had; at fewer seats
 * bk_seat_areas tries two other forms of the same content, so a strip that cannot get taller still shows everything
 * bigger: a middle form in three rows (name, folk and points; coins, workers, sages, boats and the step cost; the
 * bowls, then keys and the CPU level), a little wider than the four-seat one (three seats share the room four had),
 * and a wide form with the rows in two (name, folk and points over the bowls, goods and boats: two seats). */
#define SV_PANEL_WIDE_W 3.8f /* the wide form in units of the four-seat panel height */
#define SV_PANEL_WIDE_H 0.68f
#define SV_PANEL_MID_W 3.0f /* the middle form, in the same units */
#define SV_PANEL_MID_H 0.86f
enum { FORM_FOUR, FORM_WIDE, FORM_MID };
#define MID_ROW2 0.47f /* the middle form's rows: goods and boats, then the bowls (centres, content units) */
#define MID_ROW3 0.72f
static bk_seat_area PANEL[SV_MAX_PLAYERS];
float sv_seat_scale, sv_seat_cover;
static void layout_panels(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * 0.232f, gap = sz.x * 0.008f, h = sz.y * 0.158f;
  bk_seat_layout L = { .space = { sz.x * 0.02f, sz.y * 0.01f, 4 * w + 3 * gap, h }, .w = w, .h = h, .gap = gap, .arrange = BK_SEATS_ROW,
                       .nshapes = 2, .shape = { { SV_PANEL_WIDE_W * h, SV_PANEL_WIDE_H * h }, { SV_PANEL_MID_W * h, SV_PANEL_MID_H * h } } };
  int n = SV.g->players;
  sv_seat_scale = bk_seat_areas(&L, n, PANEL);
  float cover = 0;
  for (int i = 0; i < n; i++) cover += PANEL[i].r.w * PANEL[i].r.h;
  sv_seat_cover = cover / (sz.x * sz.y);
}
static cw_rect panel_rect(int seat) {
  const bk_rect *b = &PANEL[seat].r;
  return cw_rect_make(b->x, b->y, b->w, b->h);
}
cw_rect sv_hud_panel_rect(int seat) {
  layout_panels();
  return panel_rect(seat);
}
static bool panel_wide(int seat) { return PANEL[seat].shape == FORM_WIDE; }
static bool panel_mid(int seat) { return PANEL[seat].shape == FORM_MID; }
/* the content unit: the four-seat panel height times the seat's scale */
static float panel_unit(int seat) {
  cw_rect r = panel_rect(seat);
  return panel_wide(seat) ? r.h / SV_PANEL_WIDE_H : panel_mid(seat) ? r.h / SV_PANEL_MID_H : r.h;
}
/* where each of the five goods and boats sits: its icon's centre (coins, workers, sages, shipping, the step cost) */
static cw_vec2 goods_point(int seat, int k) {
  cw_rect r = panel_rect(seat);
  float u = panel_unit(seat);
  if (panel_wide(seat)) {
    static const float X[5] = { 1.7f, 2.16f, 2.62f, 3.05f, 3.42f };
    return cw_v2(r.x + u * X[k], r.y + u * 0.5f);
  }
  if (panel_mid(seat)) {
    static const float X[5] = { 0.3f, 0.8f, 1.3f, 1.82f, 2.25f };
    return cw_v2(r.x + u * X[k], r.y + u * MID_ROW2);
  }
  if (k < 3) return cw_v2(r.x + u * 0.29f + (float)k * r.w * 0.19f, r.y + u * 0.6f);
  return cw_v2(r.x + r.w * 0.8f, r.y + u * (k == 3 ? 0.6f : 0.85f));
}
cw_vec2 sv_hud_vp_point(int seat) {
  layout_panels();
  cw_rect r = panel_rect(seat);
  if (panel_wide(seat) || panel_mid(seat)) return cw_v2(r.x + r.w - panel_unit(seat) * 0.4f, r.y + r.h + panel_unit(seat) * 0.2f);
  return cw_v2(r.x + r.w * 0.86f, r.y + r.h * 1.18f);
}
cw_vec2 sv_hud_bowl_point(int seat, int bowl) {
  cw_rect r = panel_rect(seat);
  if (panel_wide(seat) || panel_mid(seat)) {
    float u = panel_unit(seat);
    return cw_v2(r.x + u * (0.52f + 0.42f * (float)bowl), r.y + u * (panel_mid(seat) ? MID_ROW3 : 0.5f));
  }
  return cw_v2(r.x + r.w * (0.215f + 0.17f * (float)bowl), r.y + r.h * 0.86f);
}
cw_rect sv_hud_part_rect(int seat, int part) {
  layout_panels();
  cw_rect r = panel_rect(seat);
  bool small = panel_wide(seat) || panel_mid(seat); /* the wide and middle forms: each part sized by the content unit */
  float u = panel_unit(seat);
  if (part < 5) {
    cw_vec2 c = goods_point(seat, part);
    if (part < 3) return cw_rect_make(c.x - u * 0.12f, c.y - u * 0.13f, small ? u * 0.4f : r.w * 0.17f, u * 0.26f); /* coins, workers, sages */
    if (part == 3) return cw_rect_make(c.x - u * 0.1f, c.y - u * 0.13f, small ? u * 0.34f : r.w * 0.19f, u * 0.24f); /* shipping */
    return cw_rect_make(c.x - u * 0.1f, c.y - u * 0.12f, small ? u * 0.34f : r.w * 0.19f, u * 0.24f); /* the workers a reshaping step costs */
  }
  cw_vec2 c = sv_hud_bowl_point(seat, part - 5); /* bowls I to III */
  float w = small ? u * 0.32f : r.w * 0.15f;
  return cw_rect_make(c.x - w * 0.5f, c.y - u * 0.1f, w, u * 0.2f);
}
/* a power bowl: its numeral (I, II, III) small on the left, the tokens in it big on the right */
static void draw_bowl(cw_vec2 c, float w, float h, int n, int which) {
  static const uint32_t BOWL[3] = { 0x4a3a66, 0x6b4aa0, 0x9b59e6 };
  static const char *const NUMERAL[3] = { "I", "II", "III" };
  cw_rect r = cw_rect_make(c.x - w * 0.5f, c.y - h * 0.5f, w, h);
  cw_r2d_round_rect(r, h * 0.45f, 8, rgb(BOWL[which], 1));
  cw_r2d_round_rect_lines(r, h * 0.45f, h * 0.07f, 8, cw_hex(0x150f1fff));
  text(r.x + h * 0.3f, c.y - h * 0.36f, h * 0.6f, cw_hex(0xe4d4ffff), NUMERAL[which], 0, 0);
  char num[8];
  snprintf(num, sizeof num, "%d", n);
  text(r.x + w - h * 0.3f, c.y - h * 0.5f, h * 0.88f, cw_hex(0xffffffff), num, 2, 0);
}

static const char *const LEVEL_NAMES[3] = { "Easy", "Normal", "Hard" };

static void draw_panels(const char *const *names) {
  const sv_state *s = sv_game_state(SV.g);
  int turn = bk_match_turn(SV.g->match);
  layout_panels();
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p);
    bool wide = panel_wide(p), mid = panel_mid(p), row1 = wide || mid; /* row1: folk beside the name */
    float u = panel_unit(p);
    const sv_player *pl = &s->p[p];
    bool now = p == turn && !bk_match_over(SV.g->match);
    cw_r2d_round_rect(r, u * 0.1f, 6, cw_rgba(0.08f, 0.065f, 0.05f, now ? 0.92f : 0.78f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.1f, u * 0.03f, 6, rgb(SV_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.06f, r.y + r.h * 0.1f, u * 0.05f, r.h * 0.8f), rgb(SV_SEAT_RGB[p], 1));
    /* the seat's name (and a CPU's level), its folk under it (beside it, wide) with the home land, points on the right */
    char line[96];
    const bk_seat *st = &SV.g->seat[p];
    float x = r.x + u * 0.17f;
    snprintf(line, sizeof line, "%d", bk_counter_value(&SV.vp[p]));
    float vw0 = text_w(u * 0.3f, line);
    float nw = fit_text(x, r.y + u * 0.03f, u * 0.19f, row1 ? u * 0.85f : r.w * 0.3f, rgb(SV_SEAT_RGB[p], 1), names[p], 0, 0);
    /* the middle form: the folk right after the name, up to the room a points change leaves left of the star */
    float fx = mid ? x + nw + u * 0.1f : row1 ? r.x + u * 1.07f : x, fy = row1 ? r.y + u * 0.07f : r.y + u * 0.28f;
    if (pl->folk >= 0) {
      icon_land(pl->folk, fx + u * 0.07f, fy + u * 0.09f, u * 0.075f);
      float fw = wide ? u * 0.72f : mid ? r.x + r.w - u * 0.83f - vw0 - (fx + u * 0.18f) : r.x + r.w * 0.48f - (x + u * 0.18f);
      fit_text(fx + u * 0.18f, fy, u * 0.14f, fw, cw_hex(0xe6dac2ff), SV_FOLK[pl->folk].name, 0, 0);
    }
    /* the CPU level: right of the folk (wide), on the bowls' row at the right (middle), under the points (four seats) */
    if (st->kind == BK_SEAT_CPU)
      text(wide ? r.x + r.w - u * 0.82f : r.x + r.w - u * 0.08f, r.y + (wide ? u * 0.09f : mid ? u * (MID_ROW3 - 0.065f) : u * 0.3f), u * 0.13f,
           cw_hex(0xb9ad98ff), LEVEL_NAMES[st->level], 2, 0);
    if (SV.pill_age[p] < SV_PILL_LIFE && SV.pill_value[p]) { /* the points change: swells in, holds, fades */
      float t = SV.pill_age[p] / SV_PILL_LIFE, a = t < 0.15f ? t / 0.15f : t > 0.75f ? (1 - t) / 0.25f : 1;
      char pv[16];
      snprintf(pv, sizeof pv, "%+d", SV.pill_value[p]);
      float ph = u * 0.24f, pw = text_w(u * 0.18f, pv) + u * 0.2f, py = r.y + u * 0.05f;
      /* the middle form: just left of the star (the folk's name ends before it) */
      float px = wide ? r.x + r.w - u * 1.55f : mid ? r.x + r.w - u * 0.33f - vw0 - pw : r.x + r.w * 0.5f;
      cw_r2d_round_rect(cw_rect_make(px, py, pw, ph), ph * 0.5f, 8, cw_rgba(0.13f, 0.1f, 0.08f, a));
      cw_r2d_round_rect_lines(cw_rect_make(px, py, pw, ph), ph * 0.5f, ph * 0.08f, 8, rgb(SV_SEAT_RGB[p], a));
      text(px + pw * 0.5f, py + ph * 0.06f, u * 0.18f, SV.pill_value[p] > 0 ? cw_rgba(0.72f, 0.95f, 0.6f, a) : cw_rgba(1.0f, 0.62f, 0.55f, a), pv, 1, 0);
    }
    snprintf(line, sizeof line, "%d", bk_counter_value(&SV.vp[p]));
    float vw = text(r.x + r.w - u * 0.08f, r.y + u * 0.02f, u * 0.3f, cw_hex(0xf6e7bdff), line, 2, 0);
    icon_star(r.x + r.w - u * 0.19f - vw, r.y + u * 0.19f, u * 0.09f, cw_hex(0xf2c64aff));
    /* coins, workers, sages; shipping and the workers a reshaping step costs */
    int vals[3] = { pl->coins, pl->workers, pl->sages };
    for (int k = 0; k < 3; k++) {
      cw_vec2 c = goods_point(p, k);
      icon_res(k, c.x, c.y, u * 0.095f);
      snprintf(line, sizeof line, "%d", vals[k]);
      text(c.x + u * 0.13f, c.y - u * 0.12f, u * 0.2f, cw_hex(0xf4efe4ff), line, 0, 0);
    }
    cw_vec2 bc = goods_point(p, 3), tc = goods_point(p, 4);
    icon_boat(bc.x, bc.y, u * 0.08f);
    snprintf(line, sizeof line, "%d", pl->ship + (pl->boon == 6));
    text(bc.x + u * 0.11f, bc.y - u * 0.11f, u * 0.18f, cw_hex(0xd8e6f0ff), line, 0, 0);
    icon_step(tc.x, tc.y, u * 0.075f);
    snprintf(line, sizeof line, "%d", sv_step_workers(s, p));
    text(tc.x + u * 0.11f, tc.y - u * 0.1f, u * 0.18f, cw_hex(0xd8e6f0ff), line, 0, 0);
    /* power: an orb, then bowls I to III with arrows the way tokens move */
    icon_power(r.x + u * 0.25f, sv_hud_bowl_point(p, 0).y, u * 0.075f);
    for (int b = 0; b < 3; b++) {
      cw_vec2 c = sv_hud_bowl_point(p, b);
      draw_bowl(c, row1 ? u * 0.36f : r.w * 0.15f, u * 0.2f, SV.shown_bowl[p][b], b);
      if (b < 2) {
        float ax = c.x + (sv_hud_bowl_point(p, b + 1).x - c.x) * 0.5f;
        cw_vec2 tri[3] = { { ax - u * 0.025f, c.y - u * 0.035f }, { ax + u * 0.025f, c.y }, { ax - u * 0.025f, c.y + u * 0.035f } };
        cw_r2d_polygon(tri, 3, cw_hex(0xb9a6d6ff));
      }
    }
    float kx = wide ? r.x + u * 1.95f : mid ? r.x + u * 1.75f : r.x + r.w * 0.5f, ky = wide ? r.y + u * 0.09f : mid ? r.y + u * (MID_ROW3 - 0.065f) : r.y + u * 0.3f;
    if (pl->passed && s->phase != SV_PH_OVER) text(kx, ky, u * 0.13f, cw_hex(0xb8b0a0ff), "passed", 0, 0);
    else if (pl->keys) {
      snprintf(line, sizeof line, "%d key%s", pl->keys, pl->keys > 1 ? "s" : "");
      text(kx, ky, u * 0.13f, cw_hex(0xf2d27aff), line, 0, 0);
    }
  }
  /* tokens in flight: small orbs on an arc from bowl to bowl (a burnt token rises and fades) */
  for (int i = 0; i < SV_TOKENS; i++) {
    const sv_token *t = &SV.tok[i];
    if (!t->live || t->delay > 0) continue;
    cw_rect r = sv_hud_panel_rect(t->seat);
    cw_vec2 a = sv_hud_bowl_point(t->seat, t->from);
    float u = t->t * t->t * (3 - 2 * t->t);
    cw_vec2 b = t->to >= 0 ? sv_hud_bowl_point(t->seat, t->to) : cw_v2(a.x, a.y - r.h * 0.5f);
    float x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u - r.h * 0.32f * sinf(u * (float)M_PI);
    if (t->to >= 0) bk_accent(BK_BEAD, b, (t->t - .4f) / .6f, i);
    float alpha = t->to >= 0 ? 1 : 1 - u;
    cw_r2d_circle(cw_v2(x, y), r.h * 0.05f, 14, cw_rgba(0.25f, 0.12f, 0.4f, alpha));
    cw_r2d_circle(cw_v2(x, y), r.h * 0.04f, 14, cw_rgba(0.82f, 0.62f, 1.0f, alpha));
  }
}

/* ── the round tiles, down the left side ── */
static void tile_reward_words(const sv_round_tile *rt, char *buf, size_t cap) {
  static const char *const R[4] = { "sage", "worker", "coins", "power" };
  snprintf(buf, cap, "%s %d: %d %s", SV_PATH_NAMES[rt->path], rt->per, rt->amount, rt->amount > 1 && rt->reward < 2 ? (rt->reward ? "workers" : "sages") : R[rt->reward]);
}
cw_rect sv_hud_round_rect(int i) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * 0.105f, h = sz.y * 0.086f;
  return cw_rect_make(sz.x * 0.006f, sz.y * 0.255f + (float)i * (h + sz.y * 0.008f), w, h);
}
static void draw_rounds(void) {
  const sv_state *s = sv_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * 0.105f, h = sz.y * 0.086f, x = sz.x * 0.006f, y0 = sz.y * 0.255f;
  for (int i = 0; i < SV_ROUNDS; i++) {
    const sv_round_tile *rt = &SV_ROUND_TILE[s->tiles[i]];
    bool now = s->round == i + 1, past = s->round > i + 1;
    cw_rect r = sv_hud_round_rect(i);
    cw_r2d_round_rect(r, h * 0.12f, 6, past ? cw_rgba(0.12f, 0.1f, 0.08f, 0.8f) : cw_rgba(0.94f, 0.89f, 0.77f, now ? 1.0f : 0.86f));
    if (now) cw_r2d_round_rect_lines(r, h * 0.12f, h * 0.05f, 6, cw_hex(0xf2c64aff));
    cw_color ink = past ? cw_hex(0xa89f8eff) : cw_hex(0x2b1d10ff);
    char line[48];
    snprintf(line, sizeof line, "%d", i + 1);
    text(r.x + h * 0.08f, r.y + h * 0.04f, h * 0.3f, ink, line, 0, 0);
    /* what scores: a building, a step, a town or a sage, and its points */
    float ix = r.x + w * 0.38f, iy = r.y + h * 0.32f;
    cw_color wall = past ? cw_hex(0x8a8070ff) : cw_hex(0xb07a3aff);
    if (rt->build > 0) icon_building(rt->build, ix, iy, h * 0.22f, wall);
    else if (rt->build == 0) icon_step(ix, iy, h * 0.2f);
    else if (rt->build == -1) icon_star(ix, iy, h * 0.2f, wall);
    else icon_sage(ix, iy, h * 0.2f);
    snprintf(line, sizeof line, "+%d", rt->vp);
    text(r.x + w * 0.62f, r.y + h * 0.06f, h * 0.36f, ink, line, 0, 0);
    if (i < SV_ROUNDS - 1) tile_reward_words(rt, line, sizeof line);
    else snprintf(line, sizeof line, "the last round");
    fit_text(r.x + w * 0.5f, r.y + h * 0.6f, h * 0.27f, w * 0.92f, ink, line, 1, 0);
  }
}

/* ── what the cursor's choice does, in words ── */
/* next round's income after a choice, each part with its change: "7 workers (+1), 2 coins, 1 power" */
static void income_words(sv_income was, sv_income a, char *buf, size_t cap) {
  const int now[4] = { a.workers, a.coins, a.sages, a.power }, old[4] = { was.workers, was.coins, was.sages, was.power };
  static const char *const ONE[4] = { "worker", "coin", "sage", "power" }, *const MANY[4] = { "workers", "coins", "sages", "power" };
  size_t n = 0;
  buf[0] = 0;
  for (int i = 0; i < 4 && n < cap; i++) {
    if (!now[i] && !old[i]) continue;
    n += (size_t)snprintf(buf + n, cap - n, "%s%d %s", n ? ", " : "", now[i], now[i] == 1 ? ONE[i] : MANY[i]);
    if (now[i] != old[i] && n < cap) n += (size_t)snprintf(buf + n, cap - n, " (%+d)", now[i] - old[i]);
  }
}
static void cost_words(const sv_state *s, int seat, sv_cost c, char *buf, size_t cap) {
  char parts[96] = "";
  size_t n = 0;
  if (c.workers) n += (size_t)snprintf(parts + n, sizeof parts - n, "%d worker%s", c.workers, c.workers > 1 ? "s" : "");
  if (c.coins) n += (size_t)snprintf(parts + n, sizeof parts - n, "%s%d coin%s", n ? ", " : "", c.coins, c.coins > 1 ? "s" : "");
  if (c.sages) n += (size_t)snprintf(parts + n, sizeof parts - n, "%s%d sage%s", n ? ", " : "", c.sages, c.sages > 1 ? "s" : "");
  if (!n) snprintf(parts, sizeof parts, "free");
  int pw = sv_power_for(s, seat, c);
  if (pw > 0) snprintf(buf, cap, "%s (%d power covers what you lack)", parts, pw);
  else snprintf(buf, cap, "%s", parts);
}

static void choice_words(const sv_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap) {
  int k = sv_mv_kind(m), a = sv_mv_a(m), b = sv_mv_b(m);
  char c[160], d[160];
  l1[0] = l2[0] = 0;
  const sv_player *p = &s->p[seat];
  switch (k) {
  case SV_MV_FOLK:
    snprintf(l1, cap, "%s, home land %s: %s", SV_FOLK[a].name, SV_LAND_NAMES[a], SV_FOLK[a].ability);
    snprintf(l2, cap, "With its keep: %s", SV_FOLK[a].keep);
    break;
  case SV_MV_PLACE: snprintf(l1, cap, "Place a starting cottage on this %s hex", SV_LAND_NAMES[s->terrain[a]]); break;
  case SV_MV_SETTLE: {
    int steps = sv_steps(s, seat, s->terrain[a]);
    if (s->phase == SV_PH_SPADE) {
      int extra = steps > s->spades ? (steps - s->spades) * sv_step_workers(s, seat) : 0;
      snprintf(l1, cap, "Reshape %s into %s with your free step%s", SV_LAND_NAMES[s->terrain[a]], SV_LAND_NAMES[sv_home(s, seat)], s->spades > 1 ? "s" : "");
      if (extra) snprintf(l2, cap, "%d step%s: %d more worker%s", steps, steps > 1 ? "s" : "", extra, extra > 1 ? "s" : "");
      else snprintf(l2, cap, "%d step%s, nothing more to pay", steps, steps > 1 ? "s" : "");
    } else if (steps == 0) {
      cost_words(s, seat, sv_build_cost(s, seat, SV_B_COTTAGE, a), c, sizeof c);
      snprintf(l1, cap, "Build a cottage here: %s", c);
      income_words(sv_income_of(s, seat), sv_income_with(s, seat, SV_B_COTTAGE, 0), d, sizeof d);
      snprintf(l2, cap, "Income next round: %s", d);
    } else {
      cost_words(s, seat, (sv_cost){ 0, steps * sv_step_workers(s, seat), 0 }, c, sizeof c);
      snprintf(l1, cap, "Reshape %s into %s: %d step%s, %s", SV_LAND_NAMES[s->terrain[a]], SV_LAND_NAMES[sv_home(s, seat)], steps, steps > 1 ? "s" : "", c);
      snprintf(l2, cap, "Then a cottage there if you wish (1 worker, %d coin%s)", sv_build_cost(s, seat, SV_B_COTTAGE, a).coins, sv_build_cost(s, seat, SV_B_COTTAGE, a).coins > 1 ? "s" : "");
    }
    break;
  }
  case SV_MV_UPGRADE: {
    int from = s->bld[a];
    if (b == 0) {
      snprintf(l1, cap, "Upgrade this market to a shrine or the keep (you choose next)");
      sv_cost cs = sv_build_cost(s, seat, SV_B_SHRINE, a), ck = sv_build_cost(s, seat, SV_B_KEEP, a);
      snprintf(l2, cap, "Shrine %d workers, %d coins: +1 sage a round. Keep %d workers, %d coins: %s", cs.workers, cs.coins, ck.workers, ck.coins, SV_FOLK[p->folk].keep);
    } else {
      cost_words(s, seat, sv_build_cost(s, seat, b, a), c, sizeof c);
      snprintf(l1, cap, "Upgrade the %s to a %s: %s", SV_BUILD_NAMES[from], SV_BUILD_NAMES[b], c);
      income_words(sv_income_of(s, seat), sv_income_with(s, seat, b, from), d, sizeof d);
      if (b == SV_B_KEEP) snprintf(l2, cap, "%s. Income next round: %s", SV_FOLK[p->folk].keep, d);
      else snprintf(l2, cap, "Income next round: %s", d);
    }
    break;
  }
  case SV_MV_PATH: {
    int steps = SV_SAGE_STEPS + (p->folk == SV_F_DUNEWALKERS), to = p->path[a] + steps;
    int cap10 = p->keys > 0 && s->path_top[a] < 0 ? SV_PATH_TOP : SV_PATH_TOP - 1;
    if (to > cap10) to = cap10;
    cost_words(s, seat, (sv_cost){ 0, 0, 1 }, c, sizeof c);
    snprintf(l1, cap, "Send a sage up the %s path, step %d to %d: %s", SV_PATH_NAMES[a], p->path[a], to, c);
    sv_path_pay_words(d, sizeof d);
    snprintf(l2, cap, "%s; step %d needs a key. The path's leaders score at the end", d, SV_PATH_TOP);
    break;
  }
  case SV_MV_POWER: {
    sv_gain_words(&SV_POWER_GAIN[a], c, sizeof c);
    snprintf(l1, cap, "Spend %d power from bowl III for %s", sv_power_act_cost(s, seat, a), c);
    snprintf(l2, cap, "Each power action can be taken once a round. Bowl III holds %d, bowl II %d (two from bowl II burn into one)", p->bowl[2], p->bowl[1]);
    break;
  }
  case SV_MV_SHIP: {
    sv_cost sc = { 4, 0, p->folk == SV_F_REEDFOLK ? 0 : 1 };
    cost_words(s, seat, sc, c, sizeof c);
    snprintf(l1, cap, "Shipping %d to %d: reach land across %d river hex%s. %s", p->ship, p->ship + 1, p->ship + 1, p->ship ? "es" : "", c);
    snprintf(l2, cap, "Scores %d points now", 2 + p->ship + (p->folk == SV_F_REEDFOLK));
    break;
  }
  case SV_MV_DIG:
    cost_words(s, seat, (sv_cost){ 5, 2, 1 }, c, sizeof c);
    snprintf(l1, cap, "Better digging: a reshaping step costs %d workers, not %d. %s", sv_step_workers(s, seat) - 1, sv_step_workers(s, seat), c);
    snprintf(l2, cap, "Scores 6 points now");
    break;
  case SV_MV_SPECIAL: snprintf(l1, cap, a ? "Use the boon's free reshaping step (once a round)" : "Use the keep's free reshaping step (once a round)"); break;
  case SV_MV_PASS:
    snprintf(l1, cap, s->round < SV_ROUNDS ? "Pass for this round, then trade your boon for another" : "Pass: your last turn of the game");
    if (p->boon >= 0 && SV_BOON[p->boon].pass_vp) {
      const sv_boon_def *bd = &SV_BOON[p->boon];
      snprintf(l2, cap, "Your boon scores %d now (%d a %s). The first to pass goes first next round", bd->pass_vp * sv_count(s, seat, bd->pass_build), bd->pass_vp, SV_BUILD_NAMES[bd->pass_build]);
    }
    else snprintf(l2, cap, "The first to pass goes first next round");
    break;
  case SV_MV_BUILD:
    cost_words(s, seat, sv_build_cost(s, seat, SV_B_COTTAGE, s->pick_hex), c, sizeof c);
    snprintf(l1, cap, "Build a cottage on the new land: %s", c);
    income_words(sv_income_of(s, seat), sv_income_with(s, seat, SV_B_COTTAGE, 0), d, sizeof d);
    snprintf(l2, cap, "Income next round: %s", d);
    break;
  case SV_MV_LEAVE: snprintf(l1, cap, "Leave the new land bare for now"); break;
  case SV_MV_SHRINE:
  case SV_MV_KEEP: {
    int to = k == SV_MV_SHRINE ? SV_B_SHRINE : SV_B_KEEP;
    cost_words(s, seat, sv_build_cost(s, seat, to, s->pick_hex), c, sizeof c);
    snprintf(l1, cap, "The market becomes a %s: %s", SV_BUILD_NAMES[to], c);
    if (to == SV_B_KEEP) snprintf(l2, cap, "%s", SV_FOLK[p->folk].keep);
    else snprintf(l2, cap, "A shrine gives a sage every round");
    break;
  }
  case SV_MV_TOWN:
    sv_gain_words(&SV_TOWN_GIFT[a], c, sizeof c);
    snprintf(l1, cap, "Found the town with this tile: %s, and a key", c);
    break;
  case SV_MV_TAKE: {
    int amt = s->lq_amt[s->lq_at], cost = p->folk == SV_F_HEATHSEERS ? 0 : amt - 1;
    snprintf(l1, cap, "Take %d power for %d point%s", amt, cost, cost == 1 ? "" : "s");
    break;
  }
  case SV_MV_DECLINE: snprintf(l1, cap, "Decline the power and keep your points"); break;
  case SV_MV_BOON:
    snprintf(l1, cap, "Take the boon %s%s", SV_BOON_NAMES[a], s->boon_coins[a] ? " and the coins on it" : "");
    if (s->boon_coins[a]) snprintf(l2, cap, "%d coin%s on it", s->boon_coins[a], s->boon_coins[a] > 1 ? "s" : "");
    break;
  default: break;
  }
}

void sv_choice_words(const sv_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap) { choice_words(s, seat, m, l1, l2, cap); }

static const char *prompt_for(const sv_state *s, int target) {
  switch (s->phase) {
  case SV_PH_FOLK: return "{left|right} choose a folk    {ok} play it    {how_to_play} how to play";
  case SV_PH_PLACE: return "{left|right|up|down} choose a lit hex    {ok} place a cottage";
  case SV_PH_START_BOON:
  case SV_PH_BOON: return "{left|right} choose a boon    {ok} take it";
  case SV_PH_ACT:
    return target >= SV_T_HEX0 ? "{left|right|up|down} choose    {ok} build here    {how_to_play} how to play"
                               : "{left|right|up|down} choose    {ok} take this action    {how_to_play} how to play";
  case SV_PH_BUILDQ: return "{left|right} choose    {ok} confirm    {back} undo the reshape";
  case SV_PH_UPG2: return "{left|right} shrine or keep    {ok} confirm    {back} take it back";
  case SV_PH_SPADE: return "{left|right|up|down} choose a lit hex    {ok} reshape it    {back} take it back";
  case SV_PH_TOWN: return "{left|right} choose a town tile    {ok} take it";
  case SV_PH_LEECH: return "{left|right} choose    {ok} confirm";
  default: return "";
  }
}

static const char *phase_name(const sv_state *s) {
  switch (s->phase) {
  case SV_PH_FOLK: return "Choosing folks";
  case SV_PH_PLACE: return "Placing the first cottages";
  case SV_PH_START_BOON: return "Taking first boons";
  case SV_PH_OVER: return "Final count";
  default: return "Actions";
  }
}

/* a label over the hex under the cursor: the reshaping cost in big numbers */
static void hex_label(const sv_state *s, int turn, bk_move m) {
  int k = sv_mv_kind(m), a = sv_mv_a(m);
  if (k != SV_MV_SETTLE) return;
  int steps = sv_steps(s, turn, s->terrain[a]);
  int free_steps = s->phase == SV_PH_SPADE ? s->spades : 0, paid = steps > free_steps ? steps - free_steps : 0;
  int workers = paid * sv_step_workers(s, turn);
  cw_vec2 sz = cw_r2d_canvas_size();
  float depth = 0;
  cw_vec2 q = cw_camera3d_world_to_screen(SV.cam, cw_rect_make(0, 0, sz.x, sz.y), sv_hex_at(a, sv_ground(s->terrain[a]) + 0.9f), &depth);
  float h = sz.y * 0.05f, w = steps ? h * 3.4f : h * 2.6f;
  cw_rect r = cw_rect_make(q.x - w * 0.5f, q.y - h, w, h);
  cw_r2d_round_rect(r, h * 0.2f, 6, cw_rgba(0.08f, 0.06f, 0.05f, 0.9f));
  cw_r2d_round_rect_lines(r, h * 0.2f, h * 0.05f, 6, rgb(SV_SEAT_RGB[turn], 1));
  char line[16];
  if (steps) {
    icon_step(r.x + h * 0.4f, r.y + h * 0.48f, h * 0.3f);
    snprintf(line, sizeof line, "%d", steps);
    text(r.x + h * 0.95f, r.y + h * 0.1f, h * 0.7f, cw_hex(0xffffffff), line, 1, 0);
    icon_worker(r.x + h * 1.9f, r.y + h * 0.52f, h * 0.3f);
    snprintf(line, sizeof line, "%d", workers);
    text(r.x + h * 2.6f, r.y + h * 0.1f, h * 0.7f, cw_hex(0xffffffff), line, 1, 0);
  } else {
    icon_building(SV_B_COTTAGE, r.x + h * 0.5f, r.y + h * 0.55f, h * 0.32f, rgb(SV_SEAT_RGB[turn], 1));
    text(r.x + h * 1.6f, r.y + h * 0.16f, h * 0.55f, cw_hex(0xffffffff), "build", 1, 0);
  }
  SV.stats.cost_shown++;
}

/* the how-to-play card: over play (with its close prompt) and as the title page */
static void draw_help(cw_vec2 sz, bool prompt) {
  cw_rect r = cw_rect_make(sz.x * 0.14f, sz.y * 0.1f, sz.x * 0.72f, sz.y * 0.8f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.4f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.94f, 0.89f, 0.77f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.35f, 0.22f, 0.12f, 1));
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.07f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.05f, ink, "How to play Sevenfold Vale", 1, 0);
  static const char *const LINES[] = {
    "Your folk lives on one kind of land. Reshape the hexes next to your buildings into it, then build cottages there.",
    "Lands sit on a cycle: Meadow, Grove, Fen, Heath, Crag, Dune, Redrock. Each step around it costs workers.",
    "Upgrade cottages to markets (coins and power), markets to shrines (sages) or your keep, a shrine to the sanctum.",
    "Build beside a rival and they may take power from it. Power moves from bowl I to II to III; spend it from III.",
    "Send sages up the four paths for power and end points. Four joined buildings worth 7 make a town.",
    "Six rounds: take one action a turn until all pass. The round tile on the left scores what it shows.",
    "At the end: the biggest joined group, each path's leaders and what is left score too. Most points wins.",
  };
  for (int i = 0; i < 7; i++) wrap(r.x + sz.x * 0.04f, r.y + sz.y * (0.11f + 0.082f * (float)i), r.w - sz.x * 0.08f, sz.y * 0.029f, ink, LINES[i], 0);
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor onto it, to read what it is.    {look} look closer", -1,
                 cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * (prompt ? 0.105f : 0.06f)), sz.y * 0.026f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} back to the valley", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.065f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

static void draw_results(const char *const *names) {
  const sv_state *s = sv_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.25f, sz.y * 0.24f, sz.x * 0.5f, sz.y * (0.2f + 0.075f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.08f, 0.065f, 0.05f, 0.93f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  int8_t o[SV_MAX_PLAYERS];
  sv_standing(s, o);
  char line[96];
  snprintf(line, sizeof line, "%s wins", names[o[0]]);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.055f, rgb(SV_SEAT_RGB[o[0]], 1), line, 1, 0);
  static const char *const HEAD[4] = { "group", "paths", "left over", "total" };
  for (int i = 0; i < 4; i++) text(r.x + r.w * (0.47f + 0.15f * (float)i), r.y + sz.y * 0.11f, sz.y * 0.024f, cw_hex(0xd8c8a8ff), HEAD[i], 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    sv_final f = sv_final_parts(s, p);
    float y = r.y + sz.y * (0.155f + 0.075f * (float)k);
    snprintf(line, sizeof line, "%s (%s)", names[p], SV_FOLK[s->p[p].folk].name);
    fit_text(r.x + r.w * 0.04f, y, sz.y * 0.032f, r.w * 0.34f, rgb(SV_SEAT_RGB[p], 1), line, 0, 0);
    int v[4] = { f.network, f.paths, f.resources, s->p[p].vp };
    for (int i = 0; i < 4; i++) {
      snprintf(line, sizeof line, i < 3 ? "+%d" : "%d", v[i]);
      text(r.x + r.w * (0.47f + 0.15f * (float)i), y, sz.y * 0.034f, i == 3 ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void sv_view_hud(float dt, bool help, const char *const *names) {
  { /* the see-through panels lie on the table (this colour where they sit), and the seats' colours (bk_contrast.h) */
    cw_color seats[SV_MAX_PLAYERS];
    for (int p = 0; p < SV_MAX_PLAYERS; p++) seats[p] = cw_hex((SV_SEAT_RGB[p] << 8) | 0xff);
    bk_hud_ground(cw_hex(0x6a4a34ff), seats, SV_MAX_PLAYERS);
  }
  (void)dt;
  if (!SV.g->match) return;
  const sv_state *s = sv_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  draw_panels(names);
  if (s->round > 0) draw_rounds();
  int turn = bk_match_turn(SV.g->match);
  char line[64];
  snprintf(line, sizeof line, "Round %d of %d", s->round < 1 ? 1 : s->round > SV_ROUNDS ? SV_ROUNDS : s->round, SV_ROUNDS);
  /* the round and phase, top right under the panels (the left column holds the round tiles) */
  if (s->round > 0) text(sz.x * 0.006f, sz.y * 0.178f, sz.y * 0.03f, cw_hex(0xf4efe4ff), line, 0, 2);
  text(sz.x * 0.006f, sz.y * 0.215f, sz.y * 0.024f, cw_hex(0xe0d2b4ff), phase_name(s), 0, 2);
  /* the focus band: what the choice does, what it costs and gives, and the prompt */
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.855f, sz.x, sz.y * 0.145f), cw_rgba(0.05f, 0.04f, 0.03f, 0.72f));
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y * 0.958f);
  if (bk_match_over(SV.g->match)) {
    draw_results(names);
    if (SV.g->over_ticks > 240) cw_prompt_text(f, "{ok} play again", -1, at, sz.y * 0.032f, ink, CW_ALIGN_CENTER);
  } else if (turn >= 0) {
    bool cpu = sv_game_is_cpu(SV.g, turn);
    int tg = bk_select_target(SV.g->sel, turn);
    bk_move m = tg >= 0 ? SV.g->tmove[tg] : BK_MOVE_NONE;
    char l1[256], l2[256];
    if (s->phase == SV_PH_LEECH) {
      int amt = s->lq_amt[s->lq_at], cost = s->p[turn].folk == SV_F_HEATHSEERS ? 0 : amt - 1;
      snprintf(l1, sizeof l1, "%s built next to %s: %d power for %d point%s?", names[s->actor], names[turn], amt, cost, cost == 1 ? "" : "s");
      text(sz.x * 0.5f, sz.y * 0.8f, sz.y * 0.034f, rgb(SV_SEAT_RGB[turn], 1), l1, 1, 2.5f);
    }
    if (m != BK_MOVE_NONE && !cpu && sv_tips_says_choice(tg)) {
      /* the tooltip beside the choice says it in words: the band keeps only the prompt */
      if (!help) hex_label(s, turn, m);
    } else if (m != BK_MOVE_NONE) {
      choice_words(s, turn, m, l1, l2, sizeof l1);
      fit_text(sz.x * 0.5f, sz.y * 0.86f, sz.y * 0.03f, sz.x * 0.96f, cw_hex(0xf6e9cbff), l1, 1, 0);
      if (l2[0]) fit_text(sz.x * 0.5f, sz.y * 0.9f, sz.y * 0.025f, sz.x * 0.96f, cw_hex(0xcfc2a6ff), l2, 1, 0);
      if (!help) hex_label(s, turn, m);
    }
    if (cpu) {
      snprintf(line, sizeof line, "%s is thinking", names[turn]);
      text(sz.x * 0.5f, sz.y * 0.94f, sz.y * 0.032f, rgb(SV_SEAT_RGB[turn], 1), line, 1, 0);
    } else {
      cw_prompt_text(f, prompt_for(s, tg), turn, at, sz.y * 0.032f, ink, CW_ALIGN_CENTER);
    }
  }
  sv_tips_draw(dt, help);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}

void sv_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
