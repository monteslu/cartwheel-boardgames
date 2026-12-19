/* Worsted HUD and painted faces (view_internal.h): the cards, the industry tiles, the plaques and market tiles; the
 * seat panels with every hand face up, the place names, the tiles' levels, the era, the band at the
 * foot, the how-to-play card and the results. Plain words for players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "cartwheel/debug.h"
#include "boardkit/bk_contrast.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static cw_rect panel_rect(int seat);
cw_rect wo_hud_panel_rect(int seat) { return panel_rect(seat); }

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
}
/* an industry's colour deepened, as the backing of its light emblem: the emblem's edge reads at 4.5:1 or more on it */
static cw_color deep(uint32_t c) {
  cw_color k = rgb(c, 1);
  k.r *= 0.62f, k.g *= 0.62f, k.b *= 0.62f;
  return k;
}
/* what the HUD text being drawn sits on (bk_contrast.h): every colour the helpers draw is made readable on it, a seat
 * colour as that seat's ink; card faces (no ground) keep their colours */
static cw_color GROUND;
static bool HAS_GROUND;
static void on_ground(uint32_t rgb) { GROUND = cw_hex((rgb << 8) | 0xff), HAS_GROUND = true; }
static cw_color ink_of(cw_color c) {
  if (!HAS_GROUND) return c;
  cw_color seats[WO_MAX_P];
  for (int p = 0; p < WO_MAX_P; p++) seats[p] = cw_hex((WO_SEAT_RGB[p] << 8) | 0xff);
  return bk_ink_on(c, GROUND, seats, WO_MAX_P);
}
static float text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = ink_of(col), .outline_width = outline, .outline_color = cw_rgba(0.08f, 0.06f, 0.04f, 0.9f),
                       .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float at = align == 0 ? x : align == 1 ? x - m.width * 0.5f : x - m.width;
  st.color = bk_ink_here(st.color, cw_v2(at + m.width * 0.5f, y + m.height * 0.5f)); /* and on what this pass painted under it (a chip, a face) */
  cw_r2d_text(f, s, cw_v2(at, y), &st);
  return m.width;
}
static float measure(float size, const char *s) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}
static void wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_text_style st = { .size = size, .color = ink_of(col), .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}
void wo_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint) {
  cw_sprite sp = { .texture = WV.icons, .src = { (float)cell * 256.0f, 0, 256, 256 }, .pos = centre, .size = { size, size },
                   .pivot = { 0.5f, 0.5f }, .color = tint };
  cw_r2d_sprite(&sp);
}

/* ── names ─────────────────────────────────────────────────────────── */
static const char *const IND_CARD_NAMES[7] = { "Ironworks", "Colliery", "Pottery", "Brewery", "Mill or works", "Any town", "Any industry" };
const char *wo_card_name(int c) { return c < WO_NTOWN ? WO_PLACES[c].name : IND_CARD_NAMES[c - WO_NTOWN]; }
int wo_card_face(int c) { return WO_FACE_CARD0 + c; }
static const char *const ERA_NAMES[2] = { "Canal era", "Railway era" };
static const char *const BONUS_WORDS[4] = { "barrel: +5 money", "barrel: a free develop", "barrel: +%d points", "barrel: +2 income" };

/* ── painted faces ─────────────────────────────────────────────────── */
static void face_text(float cx, float y, float size, cw_color col, const char *s, float max_w) {
  float w = measure(size, s);
  if (w > max_w) size *= max_w / w;
  text(cx, y, size, col, s, 1, 0);
}
static int card_ind(int c) {
  switch (c) {
  case WO_C_IRON: return WO_IRON;
  case WO_C_COAL: return WO_COAL;
  case WO_C_POTTERY: return WO_POTTERY;
  case WO_C_BREW: return WO_BREW;
  default: return -1;
  }
}
static void paint_card(int c, float w, float h) {
  cw_color ink = cw_hex(0x2a1e14ff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf3e9d0ff));
  cw_r2d_rect_lines(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h - w * 0.08f), w * 0.015f, cw_hex(0x8a6a44ff));
  if (c < WO_NTOWN) { /* a town: its name big, the industries its spaces take below */
    cw_r2d_rect(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h * 0.2f), cw_hex(0x3a5a6aff));
    face_text(w * 0.5f, h * 0.055f, h * 0.1f, cw_hex(0xf3e9d0ff), "Town", w * 0.8f);
    face_text(w * 0.5f, h * 0.3f, h * 0.17f, ink, WO_PLACES[c].name, w * 0.9f);
    int seen = 0, ind[WO_NIND], n = 0;
    for (int j = 0; j < WO_PLACES[c].nslot; j++) seen |= WO_SLOT_MASK[WO_PLACES[c].slot0 + j];
    for (int i = 0; i < WO_NIND; i++) if (seen & (1 << i)) ind[n++] = i;
    float s = fminf(w * 0.86f / (float)(n > 0 ? n : 1), h * 0.25f);
    for (int k = 0; k < n; k++) {
      float cx = w * 0.5f + ((float)k - (float)(n - 1) * 0.5f) * s;
      cw_r2d_circle(cw_v2(cx, h * 0.72f), s * 0.48f, 32, deep(WO_IND_RGB[ind[k]]));
      wo_hud_icon(WO_ICON_IND0 + ind[k], cw_v2(cx, h * 0.72f), s * 0.86f, CW_WHITE);
    }
    return;
  }
  if (c == WO_C_WILDLOC || c == WO_C_WILDIND) {
    cw_r2d_rect(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h - w * 0.08f), cw_hex(0xe8c460ff));
    wo_hud_icon(WO_ICON_POINTS, cw_v2(w * 0.5f, h * 0.36f), w * 0.55f, cw_hex(0x6a4a14ff));
    face_text(w * 0.5f, h * 0.64f, h * 0.12f, ink, c == WO_C_WILDLOC ? "Any town" : "Any industry", w * 0.88f);
    return;
  }
  /* an industry card: the industry's colour, its emblem and name */
  int ind = card_ind(c);
  uint32_t band = ind >= 0 ? WO_IND_RGB[ind] : 0x5a6a8a;
  cw_r2d_rect(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h * 0.2f), rgb(band, 1));
  face_text(w * 0.5f, h * 0.055f, h * 0.1f, cw_hex(0xf3e9d0ff), "Industry", w * 0.8f);
  if (ind >= 0) {
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.3f, 32, deep(band));
    wo_hud_icon(WO_ICON_IND0 + ind, cw_v2(w * 0.5f, h * 0.5f), w * 0.54f, CW_WHITE);
  } else { /* mill or works */
    for (int k = 0; k < 2; k++) {
      float cx = w * (0.3f + 0.4f * (float)k);
      cw_r2d_circle(cw_v2(cx, h * 0.5f), w * 0.19f, 28, deep(WO_IND_RGB[k]));
      wo_hud_icon(WO_ICON_IND0 + k, cw_v2(cx, h * 0.5f), w * 0.35f, CW_WHITE);
    }
  }
  face_text(w * 0.5f, h * 0.74f, h * 0.14f, ink, IND_CARD_NAMES[c - WO_NTOWN], w * 0.9f);
}
static void paint_tile(int ind, int lv, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2e2218ff));
  cw_r2d_rect(cw_rect_make(w * 0.05f, w * 0.05f, w * 0.9f, h * 0.32f), deep(WO_IND_RGB[ind]));
  char b[32];
  if (lv < 0) {
    wo_hud_icon(WO_ICON_IND0 + ind, cw_v2(w * 0.5f, h * 0.21f), h * 0.3f, cw_rgba(1, 1, 1, 0.5f));
    face_text(w * 0.5f, h * 0.48f, h * 0.15f, cw_hex(0xb8a888ff), "none left", w * 0.85f);
    return;
  }
  const wo_tile_def *t = &WO_TILES[ind][lv];
  wo_hud_icon(WO_ICON_IND0 + ind, cw_v2(w * 0.32f, h * 0.21f), h * 0.3f, CW_WHITE);
  snprintf(b, sizeof b, "%d", lv + 1);
  text(w * 0.78f, h * 0.06f, h * 0.24f, CW_WHITE, b, 1, 0);
  /* the cost, big; what it scores, big */
  snprintf(b, sizeof b, "%d", t->cost);
  wo_hud_icon(WO_ICON_MONEY, cw_v2(w * 0.17f, h * 0.5f), h * 0.2f, CW_WHITE);
  text(w * 0.3f, h * 0.38f, h * 0.24f, cw_hex(0xf6e6b8ff), b, 0, 0);
  snprintf(b, sizeof b, "%d", t->vp);
  wo_hud_icon(WO_ICON_POINTS, cw_v2(w * 0.17f, h * 0.78f), h * 0.2f, CW_WHITE);
  text(w * 0.3f, h * 0.66f, h * 0.24f, cw_hex(0xf2d27aff), b, 0, 0);
  /* coal and iron it needs, as cubes */
  int n = 0;
  for (int i = 0; i < t->coal; i++, n++) wo_hud_icon(WO_ICON_COAL, cw_v2(w * 0.71f + (float)(n % 2) * w * 0.19f, h * 0.5f + (float)(n / 2) * h * 0.15f), h * 0.16f, CW_WHITE);
  for (int i = 0; i < t->iron; i++, n++) wo_hud_icon(WO_ICON_IRON, cw_v2(w * 0.71f + (float)(n % 2) * w * 0.19f, h * 0.5f + (float)(n / 2) * h * 0.15f), h * 0.16f, CW_WHITE);
}
static const char *const BTN_WORDS[LY_BTNS] = { "Take a loan", "Scout", "Pass", "Done" };
static void paint_plaque(int i, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x3b2617ff));
  for (int k = 0; k < 10; k++) cw_r2d_rect(cw_rect_make(0, h * (float)k / 10, w, h * 0.02f), cw_rgba(0.1f, 0.05f, 0.02f, 0.25f));
  cw_r2d_rect_lines(cw_rect_make(h * 0.07f, h * 0.07f, w - h * 0.14f, h * 0.86f), h * 0.04f, cw_hex(0xc9a45aff));
  face_text(w * 0.5f, h * 0.5f - h * 0.42f * 0.62f, h * 0.42f, cw_hex(0xf6e6b8ff), BTN_WORDS[i], w - h * 0.5f);
}
static void paint_market(int t, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf0e2c0ff));
  cw_r2d_rect_lines(cw_rect_make(w * 0.05f, h * 0.05f, w * 0.9f, h * 0.9f), w * 0.03f, cw_hex(0x7a3e36ff));
  int inds[3], n = 0;
  if (t == WO_MT_MILL) inds[n++] = WO_MILL;
  else if (t == WO_MT_WORKS) inds[n++] = WO_WORKS;
  else if (t == WO_MT_POTTERY) inds[n++] = WO_POTTERY;
  else if (t == WO_MT_ANY) inds[n++] = WO_MILL, inds[n++] = WO_WORKS, inds[n++] = WO_POTTERY;
  for (int k = 0; k < n; k++) {
    float cx = n == 1 ? w * 0.5f : w * (0.3f + 0.4f * (float)(k % 2)), cy = n == 1 ? h * 0.5f : h * (k < 2 ? 0.32f : 0.7f);
    if (n == 3 && k == 2) cx = w * 0.5f;
    float r = n == 1 ? w * 0.36f : w * 0.2f;
    cw_r2d_circle(cw_v2(cx, cy), r, 28, deep(WO_IND_RGB[inds[k]]));
    wo_hud_icon(WO_ICON_IND0 + inds[k], cw_v2(cx, cy), r * 1.6f, CW_WHITE);
  }
}
void wo_paint_face(int face, cw_vec2 px) {
  HAS_GROUND = false; /* its own colours */
  float w = px.x, h = px.y;
  if (face >= WO_FACE_CARD0 && face < WO_FACE_CARD0 + WO_NCARD) paint_card(face - WO_FACE_CARD0, w, h);
  else if (face >= WO_FACE_TILE0 && face < WO_FACE_GONE0) paint_tile((face - WO_FACE_TILE0) / 8, (face - WO_FACE_TILE0) % 8, w, h);
  else if (face >= WO_FACE_GONE0 && face < WO_FACE_BTN0) paint_tile(face - WO_FACE_GONE0, -1, w, h);
  else if (face >= WO_FACE_BTN0 && face < WO_FACE_MT0) paint_plaque(face - WO_FACE_BTN0, w, h);
  else if (face >= WO_FACE_MT0 && face < WO_FACE_LAST) paint_market(face - WO_FACE_MT0, w, h);
  else cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x6a4a30ff));
}

/* ── seat panels: down the left, every hand face up ───────────────── */
/* The panels share the column left of the board, which cannot widen without covering it: fewer seats lay a
 * panel out taller and narrower for its content (bk_seat_areas with the panel's reflowed shapes) so everything on
 * it grows with the panel's width: at two the hand is one column and the level and spending get their own line,
 * at three the level stays on the name line. Published as bk.seat_scale, bk.seat_cover (the share of the screen the
 * panels cover) and bk.seat_rects (x, y, w, h per seat). */
enum { SHAPE_FOUR, SHAPE_TALL, SHAPE_THREE };
static float SEAT_SCALE, SEAT_COVER, SEAT_RECTS[16];
static void seat_areas(int n, bk_seat_area out[4]) {
  static bool published;
  if (!published) {
    published = true;
    cw_debug_f32("bk.seat_scale", &SEAT_SCALE);
    cw_debug_f32("bk.seat_cover", &SEAT_COVER);
    cw_debug_f32_array("bk.seat_rects", SEAT_RECTS, 16);
  }
  cw_vec2 sz = cw_r2d_canvas_size();
  float top = sz.y * 0.008f, bottom = sz.y * 0.868f, gap = sz.y * 0.008f, w = sz.x * 0.19f;
  bk_seat_layout L = { .space = { sz.x * 0.005f, top, w, bottom - top }, .w = w, .h = (bottom - top - gap * 3) / 4, .gap = gap,
                       .arrange = BK_SEATS_COLUMN, .nshapes = 2, .shape = { { w / 1.3f, sz.y * 0.316f }, { w / 1.15f, sz.y * 0.244f } } };
  SEAT_SCALE = bk_seat_areas(&L, n, out);
  SEAT_COVER = 0;
  memset(SEAT_RECTS, 0, sizeof SEAT_RECTS);
  for (int i = 0; i < n; i++) {
    SEAT_COVER += out[i].r.w * out[i].r.h / (sz.x * sz.y);
    SEAT_RECTS[i * 4] = out[i].r.x, SEAT_RECTS[i * 4 + 1] = out[i].r.y, SEAT_RECTS[i * 4 + 2] = out[i].r.w, SEAT_RECTS[i * 4 + 3] = out[i].r.h;
  }
}
static bk_seat_area seat_area(int seat) {
  bk_seat_area a[4];
  int n = wo_game_state(WV.g)->players;
  seat_areas(n < 1 ? 1 : n > 4 ? 4 : n, a);
  return a[seat < n ? seat : 0];
}
static cw_rect panel_rect(int seat) {
  bk_rect r = seat_area(seat).r;
  return cw_rect_make(r.x, r.y, r.w, r.h);
}
cw_vec2 wo_hud_panel_point(int seat) { /* beside the points, on the table just right of the panel */
  cw_rect r = panel_rect(seat);
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_v2(r.x + r.w + sz.y * 0.035f, r.y + sz.y * 0.03f);
}
static void draw_panels(void) {
  on_ground(0x241a12);
  const wo_state *s = wo_game_state(WV.g);
  cw_vec2 sz0 = cw_r2d_canvas_size();
  int turn = bk_match_over(WV.g->match) ? -1 : bk_match_turn(WV.g->match);
  char line[96];
  for (int p = 0; p < s->players; p++) {
    bk_seat_area A = seat_area(p);
    cw_rect r = cw_rect_make(A.r.x, A.r.y, A.r.w, A.r.h);
    cw_vec2 sz = cw_v2(sz0.x, sz0.y * A.scale); /* everything on the panel grows with it */
    const float small = sz.y * 0.0206f;         /* (22 px at 1080 at four seats) */
    bool now = p == turn;
    cw_r2d_round_rect(r, sz.y * 0.012f, 6, cw_rgba(0.1f, 0.075f, 0.05f, now ? 0.94f : 0.82f));
    if (now) cw_r2d_round_rect_lines(r, sz.y * 0.012f, sz.y * 0.003f, 6, rgb(WO_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + sz.y * 0.006f, r.y + sz.y * 0.012f, sz.y * 0.006f, r.h - sz.y * 0.024f), rgb(WO_SEAT_RGB[p], 1));
    const wo_player *pl = &s->p[p];
    const bk_seat *st = &WV.g->seat[p];
    float x0 = r.x + sz.y * 0.02f, y = r.y + sz.y * 0.006f;
    const char *lvl = st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Easy" : st->level == 1 ? "Normal" : "Hard") : "";
    if (A.shape == SHAPE_TALL) snprintf(line, sizeof line, "%s", WO_SEAT_NAMES[p]); /* the level gets its own line */
    else snprintf(line, sizeof line, "%s%s%s", WO_SEAT_NAMES[p], lvl[0] ? "  " : "", lvl);
    text(x0, y, sz.y * 0.025f, rgb(WO_SEAT_RGB[p], 1), line, 0, sz.y * 0.0015f);
    /* points, big, at the right */
    snprintf(line, sizeof line, "%d", bk_counter_value(&WV.vp[p]));
    float pw = text(r.x + r.w - sz.y * 0.01f, y - sz.y * 0.004f, sz.y * 0.036f, cw_hex(0xf2d27aff), line, 2, 0);
    wo_hud_icon(WO_ICON_POINTS, cw_v2(r.x + r.w - sz.y * 0.02f - pw - sz.y * 0.012f, y + sz.y * 0.017f), sz.y * 0.026f, CW_WHITE);
    /* money and income */
    y += sz.y * 0.036f;
    wo_hud_icon(WO_ICON_MONEY, cw_v2(x0 + small * 0.5f, y + small * 0.62f), small * 1.05f, CW_WHITE);
    snprintf(line, sizeof line, "%d", bk_counter_value(&WV.money[p]));
    float mw = text(x0 + small * 1.15f, y, small * 1.1f, CW_WHITE, line, 0, 0);
    int il = wo_income_level(pl->inc);
    float ix = x0 + small * 1.15f + mw + small * 0.9f;
    wo_hud_icon(WO_ICON_INCOME, cw_v2(ix + small * 0.5f, y + small * 0.62f), small * 1.1f, il < 0 ? cw_hex(0xff9080ff) : CW_WHITE);
    snprintf(line, sizeof line, "income %+d", il);
    float iw = text(ix + small * 1.2f, y, small, il < 0 ? cw_hex(0xff9a88ff) : cw_hex(0xb8e8a0ff), line, 0, 0);
    snprintf(line, sizeof line, "spent %d", pl->spent);
    float sx = ix + small * 1.2f + iw + small * 0.8f;
    if (A.shape == SHAPE_TALL || (A.shape == SHAPE_THREE && pl->spent && sx + measure(small, line) > r.x + r.w - sz0.y * 0.01f)) {
      /* the level (tall panel) and the spending on a line of their own when they do not fit beside the income */
      y += sz.y * 0.032f;
      float lw = A.shape == SHAPE_TALL && lvl[0] ? text(x0, y, small, rgb(WO_SEAT_RGB[p], 1), lvl, 0, 0) + small * 0.9f : 0;
      if (pl->spent) text(x0 + lw, y, small, cw_hex(0xc8b898ff), line, 0, 0);
    } else if (pl->spent) {
      text(sx, y, small, cw_hex(0xc8b898ff), line, 0, 0);
    }
    /* the hand: two columns of four (one column of eight on a tall panel), a card's kind once with its count */
    y += sz.y * 0.032f;
    int n = 0, hcols = A.shape == SHAPE_TALL ? 1 : 2;
    float colw = (r.w - sz.y * 0.03f) / (float)hcols;
    for (int c = 0; c < WO_NCARD && n < 8; c++) {
      if (!pl->hand[c]) continue;
      float cx = x0 + (float)(n % hcols) * colw, cy = y + (float)(n / hcols) * small * 1.22f;
      bool wild = c >= WO_C_WILDLOC;
      int ind = card_ind(c);
      uint32_t dot = c < WO_NTOWN ? 0x5a8aa0 : wild ? 0xe8c460 : ind >= 0 ? WO_IND_RGB[ind] : 0x8e8ec0;
      cw_r2d_round_rect(cw_rect_make(cx, cy + small * 0.1f, small * 0.55f, small * 0.95f), small * 0.12f, 4, rgb(dot, 1));
      char nm[48];
      if (pl->hand[c] > 1) snprintf(nm, sizeof nm, "%s x%d", wo_card_name(c), pl->hand[c]);
      else snprintf(nm, sizeof nm, "%s", wo_card_name(c));
      float room = colw - small * 0.9f, size = small;
      if (measure(size, nm) > room) size = fmaxf(sz0.y * 0.0206f * 0.86f, size * room / measure(size, nm)); /* never smaller than at four seats */
      text(cx + small * 0.75f, cy, size, cw_hex(0xece0c4ff), nm, 0, 0);
      n++;
    }
    if (n == 0) text(x0, y, small, cw_hex(0xa09078ff), "no cards", 0, 0);
  }
}

/* ── names on the board, the tiles' levels ───────────────────────── */
static void draw_labels(void) {
  HAS_GROUND = false; /* its own colours */
  const wo_state *s = wo_game_state(WV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float size = sz.y * 0.0215f;
  cw_rect box[WO_NPLACE * 2];
  int nbox = 0, over = 0, pc = s->players == 4 ? 0 : s->players == 3 ? 1 : 2;
  /* the seat panels down the left: a name or a barrel's words near the board's left edge move right, clear of them
   * (Manchester's barrel words ran under them); one still under a panel counts as an overlap */
  cw_rect pan[4];
  int npan = s->players < 1 ? 0 : s->players > 4 ? 4 : s->players;
  for (int q = 0; q < npan; q++) pan[q] = panel_rect(q);
  float clear = sz.y * 0.008f;
  for (int p = 0; p < WO_NPLACE; p++) {
    float bw, bh;
    wo_block_size(p, &bw, &bh);
    const wo_place_def *d = &WO_PLACES[p];
    bool market = d->kind == 2;
    /* the name above the block; a market's beer bonus (or that it opens only with more players) below it */
    for (int line = 0; line < (market ? 2 : 1); line++) {
      char nm[96];
      float sz2 = line ? size * 0.92f : size;
      if (!line) snprintf(nm, sizeof nm, "%s", d->name);
      else if (d->spaces[pc]) snprintf(nm, sizeof nm, BONUS_WORDS[d->bonus], d->bonus_n);
      else snprintf(nm, sizeof nm, "%s", d->spaces[1] ? "3 or 4 players" : "4 players only");
      cw_vec2 c = wo_view_screen((t3_vec3){ d->x, LY_BOARD_Y, line ? d->z + bh * 0.5f + 0.08f : d->z - bh * 0.5f - 0.04f });
      float w = measure(sz2, nm);
      cw_rect b = line ? cw_rect_make(c.x - w * 0.5f, c.y, w, sz2 * 1.15f) : cw_rect_make(c.x - w * 0.5f, c.y - sz2 * 1.2f, w, sz2 * 1.15f);
      for (int q = 0; q < npan; q++)
        if (b.y < pan[q].y + pan[q].h && pan[q].y < b.y + b.h && b.x < pan[q].x + pan[q].w + clear) b.x = pan[q].x + pan[q].w + clear;
      for (int q = 0; q < npan; q++)
        if (b.x < pan[q].x + pan[q].w && pan[q].x < b.x + b.w && b.y < pan[q].y + pan[q].h && pan[q].y < b.y + b.h) over++;
      for (int q = 0; q < nbox; q++)
        if (b.x < box[q].x + box[q].w && box[q].x < b.x + b.w && b.y < box[q].y + box[q].h && box[q].y < b.y + b.h) over++;
      box[nbox++] = b;
      cw_text_style st = { .size = sz2, .color = market ? cw_hex(0xfff0d8ff) : cw_hex(0x1e140cff), .outline_width = sz2 * 0.18f,
                           .outline_color = market ? cw_rgba(0.35f, 0.12f, 0.1f, 0.95f) : cw_rgba(0.97f, 0.92f, 0.8f, 0.92f), .fixed_size = true, .own_backdrop = true };
      cw_r2d_text(cw_ui_font_sans(), nm, cw_v2(b.x, b.y), &st);
    }
  }
  WV.stats.labels_drawn = WO_NPLACE;
  WV.stats.label_overlaps = over;
  /* each tile's industry and level on a tab at the space's front: the industry's colour and emblem, the level beside it;
   * a gold rim once it has flipped */
  float r = sz.y * 0.0116f;
  for (int k = 0; k < WO_NSLOT; k++) {
    int o = s->slot_owner[k];
    if (o < 0 || WV.land[k] < 1) continue;
    cw_vec2 c = wo_view_screen((t3_vec3){ WO_SLOT_X[k], LY_BOARD_Y, WO_SLOT_Z[k] + LY_SLOT * 0.5f });
    cw_rect tab = cw_rect_make(c.x - r * 1.75f, c.y - r * 1.0f, r * 3.5f, r * 2.0f);
    if (s->slot_flip[k]) cw_r2d_round_rect(cw_rect_make(tab.x - r * 0.25f, tab.y - r * 0.25f, tab.w + r * 0.5f, tab.h + r * 0.5f), r * 0.9f, 6, cw_hex(0xf2d27aff));
    cw_r2d_round_rect(tab, r * 0.75f, 6, deep(WO_IND_RGB[s->slot_ind[k]]));
    wo_hud_icon(WO_ICON_IND0 + s->slot_ind[k], cw_v2(tab.x + r * 0.95f, c.y), r * 2.0f, CW_WHITE);
    char b[8];
    snprintf(b, sizeof b, "%d", s->slot_lvl[k] + 1);
    text(tab.x + r * 2.6f, c.y - r * 1.02f, r * 1.8f, CW_WHITE, b, 1, 0);
  }
  /* the price board: the price over each pair of spaces */
  for (int j = 0; j < 7; j++) {
    t3_vec3 p = ly_coal(2 * j);
    cw_vec2 q = wo_view_screen((t3_vec3){ p.x, p.y, p.z - 0.33f });
    char b[8];
    snprintf(b, sizeof b, "%d", j + 1);
    text(q.x, q.y - sz.y * 0.013f, sz.y * 0.022f, cw_hex(0x2a1e14ff), b, 1, 0);
    if (j < 5) {
      p = ly_iron(2 * j);
      q = wo_view_screen((t3_vec3){ p.x, p.y, p.z - 0.33f });
      text(q.x, q.y - sz.y * 0.013f, sz.y * 0.022f, cw_hex(0x5a2a14ff), b, 1, 0);
    }
  }
  /* the hand: copies held */
  for (int c = 0; c < WO_NCARD; c++) {
    int j = WV.g->hand_slot[c], seat = WV.g->hand_seat;
    if (j < 0 || seat < 0 || s->p[seat].hand[c] < 2) continue;
    t3_vec3 p = ly_hand(j);
    cw_vec2 q = wo_view_screen((t3_vec3){ p.x + LY_CARD_W * 0.36f, p.y + 0.3f, p.z - LY_CARD_H * 0.36f });
    char b[8];
    snprintf(b, sizeof b, "x%d", s->p[seat].hand[c]);
    cw_r2d_circle(q, sz.y * 0.02f, 20, cw_hex(0x3a2a1cff));
    text(q.x, q.y - sz.y * 0.014f, sz.y * 0.024f, CW_WHITE, b, 1, 0);
  }
}

/* ── words ─────────────────────────────────────────────────────────── */
static const char *place_name(int p) { return WO_PLACES[p].name; }
static const char *const IND_LOWER[WO_NIND] = { "mill", "works", "pottery", "colliery", "ironworks", "brewery" };
void wo_event_words(const wo_state *s, char *buf, size_t cap) {
  const char *who = s->last_seat >= 0 ? WO_SEAT_NAMES[s->last_seat] : "";
  int a = s->last_a, b = s->last_b;
  switch (s->last_kind) {
  case WO_MV_BUILD:
    snprintf(buf, cap, "%s builds %s %s (level %d) in %s for %d", who, b == WO_IRON ? "an" : "a", IND_LOWER[b], s->slot_lvl[a] + 1, place_name(WO_SLOT_PLACE[a]), s->last_paid);
    break;
  case WO_MV_LINK:
    snprintf(buf, cap, "%s opens a %s from %s to %s", who, s->era ? "railway" : "canal", place_name(WO_LINES[a].a), place_name(WO_LINES[a].b));
    break;
  case WO_MV_SELL:
  case WO_MV_MARKET: {
    int m = s->last_market, k = s->last_kind == WO_MV_SELL ? a : s->sell_slot;
    if (s->phase == WO_PH_SELLM) snprintf(buf, cap, "%s sells from %s: to which market?", who, place_name(WO_SLOT_PLACE[k]));
    else snprintf(buf, cap, "%s sells from %s to %s", who, place_name(WO_SLOT_PLACE[k]), m >= 0 ? place_name(WO_MSLOT_PLACE[m]) : "a market");
    break;
  }
  case WO_MV_DEVELOP: snprintf(buf, cap, "%s develops: a %s tile off the board", who, IND_LOWER[a]); break;
  case WO_MV_FREEDEV: snprintf(buf, cap, "%s takes a free develop: a %s tile off the board", who, IND_LOWER[a]); break;
  case WO_MV_LOAN: snprintf(buf, cap, "%s takes a loan of 30", who); break;
  case WO_MV_SCOUT: snprintf(buf, cap, "%s scouts for two wild cards", who); break;
  case WO_MV_PASS: snprintf(buf, cap, "%s passes", who); break;
  case WO_MV_STOP: snprintf(buf, cap, "%s is done", who); break;
  default: buf[0] = 0; break;
  }
}

/* what the cursor's choice does, in words */
static void choice_words(const wo_state *s, int turn, bk_move m, char *buf, size_t cap) {
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  int cost = wo_move_cost(s, m);
  buf[0] = 0;
  switch (k) {
  case WO_MV_BUILD: {
    int lv = wo_lowest_level(s, turn, b);
    const wo_tile_def *t = &WO_TILES[b][lv];
    snprintf(buf, cap, "Build %s %s, level %d, in %s for %d%s: %d points and %+d income once %s", b == WO_IRON ? "an" : "a", IND_LOWER[b], lv + 1, place_name(WO_SLOT_PLACE[a]), cost,
             s->slot_owner[a] >= 0 ? " (replacing the tile there)" : "", t->vp, t->income,
             b == WO_COAL ? "its coal is used" : b == WO_IRON ? "its iron is used" : b == WO_BREW ? "its beer is drunk" : "sold");
    break;
  }
  case WO_MV_LINK:
    snprintf(buf, cap, "Open a %s from %s to %s for %d", s->era ? "railway" : "canal", place_name(WO_LINES[a].a), place_name(WO_LINES[a].b), cost);
    break;
  case WO_MV_SELL: {
    const wo_tile_def *t = &WO_TILES[s->slot_ind[a]][s->slot_lvl[a]];
    snprintf(buf, cap, "Sell from your %s in %s: %d beer, %+d income", IND_LOWER[s->slot_ind[a]], place_name(WO_SLOT_PLACE[a]), t->beer, t->income);
    break;
  }
  case WO_MV_MARKET: {
    const wo_place_def *pd = &WO_PLACES[WO_MSLOT_PLACE[a]];
    static const char *const PAYS[4] = { "5 money", "a free develop", "%d points", "2 income" };
    char bon[48];
    snprintf(bon, sizeof bon, PAYS[pd->bonus], pd->bonus_n);
    bool barrel = s->mbeer[a] && WO_TILES[s->slot_ind[s->sell_slot]][s->slot_lvl[s->sell_slot]].beer > 0;
    if (barrel) snprintf(buf, cap, "Sell to %s: drink its barrel for %s", pd->name, bon);
    else snprintf(buf, cap, "Sell to %s (no barrel there for you)", pd->name);
    break;
  }
  case WO_MV_DEVELOP: snprintf(buf, cap, "Develop: take your next %s tile off the board for an iron (%d)", IND_LOWER[a], cost); break;
  case WO_MV_FREEDEV: snprintf(buf, cap, "Free develop: take your next %s tile off the board", IND_LOWER[a]); break;
  case WO_MV_LOAN: snprintf(buf, cap, "Take 30 now; your income drops 3 levels to %+d", wo_income_level(wo_level_top(wo_income_level(s->p[turn].inc) - 3))); break;
  case WO_MV_SCOUT: snprintf(buf, cap, "Scout: discard three cards for an any-town and an any-industry card"); break;
  case WO_MV_PASS: snprintf(buf, cap, "Pass this action (a card is still discarded)"); break;
  case WO_MV_CARD:
    if (s->scout_left > 0) snprintf(buf, cap, "Discard %s (%d more to scout)", wo_card_name(a), s->scout_left - 1);
    else snprintf(buf, cap, "Pay with the %s card", wo_card_name(a));
    break;
  case WO_MV_STOP: snprintf(buf, cap, s->phase == WO_PH_BONUS ? "Skip the free develop" : "Done: end this action"); break;
  default: break;
  }
}
static const char *prompt_for(const wo_state *s) {
  switch (s->phase) {
  case WO_PH_ACT: return "{left|right} {up|down} choose a lit space, line, tile or plaque    {ok} do it";
  case WO_PH_CARD: return "{left|right} choose a lit card to pay with    {ok} play it    {back} take the action back";
  case WO_PH_DEV2: return "{left|right} {up|down} develop a second tile, or Done    {ok} choose";
  case WO_PH_NET2: return "{left|right} {up|down} a second railway, or Done    {ok} choose";
  case WO_PH_SELL2: return "{left|right} {up|down} sell another, or Done    {ok} choose";
  case WO_PH_BONUS: return "{left|right} {up|down} choose a tile to develop free, or Done    {ok} choose";
  case WO_PH_SELLM: return "{left|right} {up|down} choose the market to sell to    {ok} sell    {back} take it back";
  default: return "";
  }
}
static void phase_words(const wo_state *s, char *buf, size_t cap) {
  const char *who = WO_SEAT_NAMES[s->cur];
  switch (s->phase) {
  case WO_PH_ACT: snprintf(buf, cap, "%s: %d action%s left this turn", who, s->acts, s->acts == 1 ? "" : "s"); break;
  case WO_PH_CARD: snprintf(buf, cap, s->scout_left > 0 ? "%s: discard a card to scout" : "%s: pay for it with a card", who); break;
  case WO_PH_DEV2: snprintf(buf, cap, "%s may develop one more tile", who); break;
  case WO_PH_NET2: snprintf(buf, cap, "%s may lay a second railway (10 more and a barrel)", who); break;
  case WO_PH_SELL2: snprintf(buf, cap, "%s may sell another tile", who); break;
  case WO_PH_BONUS: snprintf(buf, cap, "%s earned a free develop", who); break;
  case WO_PH_SELLM: snprintf(buf, cap, "%s: to which market?", who); break;
  default: snprintf(buf, cap, "Final count"); break;
  }
}

/* ── the how-to-play card ─────────────────────────────────────────── */
static void draw_help(cw_vec2 sz, bool prompt) {
  on_ground(0xf2e6c9);
  cw_rect r = cw_rect_make(sz.x * 0.1f, sz.y * 0.05f, sz.x * 0.8f, sz.y * 0.9f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.45f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.95f, 0.9f, 0.79f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.35f, 0.22f, 0.12f, 1));
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.07f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.02f, sz.y * 0.045f, ink, "How to play Worsted", 1, 0);
  /* the debt line from the rules constants (rules.h), so the card and the rules agree */
  _Static_assert(WO_DEBT_SELL_DIV == 2, "the how-to-play card says half: reword it");
  char debt[256];
  snprintf(debt, sizeof debt,
           "Debt: income that leaves you under 0 money sells your own tiles back, the cheapest first, for half their cost (rounded down) until you are out of debt; each money still owed then costs %d point%s (never below 0 points).",
           WO_DEBT_VP_PER_MONEY, WO_DEBT_VP_PER_MONEY == 1 ? "" : "s");
  const char *const LINES[] = {
    "Two eras, canals then railways. Each turn: two actions, each paid with a card from your hand of eight (everyone's hand is on show).",
    "Build: your next tile of an industry on a lit space. A town card builds in that town; an industry card builds in your network. Pay money, coal (nearest joined colliery, or bought through a line to a market) and iron.",
    "Network: open a canal (3) or a railway (5 and a coal) next to your network. Sell: mills, works and potteries joined to a market that buys them, with beer.",
    "Develop skips tiles for an iron each. Loan: 30 now, income down three levels. Scout: three cards for two wild ones. Spending less goes first next round.",
    debt,
    "Flipped tiles raise your income. At each era's end links score the link points at both ends, then flipped tiles score. Canals and level 1 tiles then go. Most points wins.",
  };
  enum { NLINES = sizeof LINES / sizeof LINES[0] };
  /* each line as tall as it wraps, the words a little smaller when they would push the industries, the look closer line
   * or the start prompt off the card */
  float lw = r.w - sz.x * 0.08f, ls = sz.y * 0.028f, gap = sz.y * 0.014f, top = r.y + sz.y * 0.1f;
  float room = (r.y + r.h - sz.y * 0.065f) - sz.y * 0.19f - top; /* below: a gap, two rows of industries, the look closer line */
  float lh[NLINES];
  for (int pass = 0; pass < 12; pass++) {
    float tot = 0;
    for (int i = 0; i < NLINES; i++) {
      cw_text_style st = { .size = ls, .wrap_width = lw, .align = CW_ALIGN_LEFT, .fixed_size = true };
      lh[i] = cw_font_measure(cw_ui_font_sans(), LINES[i], &st).height;
      tot += lh[i] + (i ? gap : 0);
    }
    if (tot <= room) break;
    ls *= 0.97f, gap *= 0.97f;
  }
  float y = top;
  for (int i = 0; i < NLINES; i++) {
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.03f, y + ls * 0.57f), sz.y * 0.007f, 12, cw_rgba(0.45f, 0.18f, 0.12f, 1));
    wrap(r.x + sz.x * 0.045f, y, lw, ls, ink, LINES[i]);
    y += lh[i] + gap;
  }
  y += sz.y * 0.025f - gap;
  /* the six industries, with what flips them */
  static const char *const FLIP[WO_NIND] = { "flips when sold", "flips when sold", "flips when sold", "flips when its coal is used", "flips when its iron is used", "flips when its beer is drunk" };
  float x0 = r.x + sz.x * 0.04f, cw = (r.w - sz.x * 0.08f) / 3.0f;
  for (int i = 0; i < WO_NIND; i++) {
    float cx = x0 + cw * (float)(i % 3), cy = y + sz.y * 0.065f * (float)(i / 3);
    cw_r2d_circle(cw_v2(cx + sz.y * 0.022f, cy + sz.y * 0.02f), sz.y * 0.022f, 24, deep(WO_IND_RGB[i]));
    wo_hud_icon(WO_ICON_IND0 + i, cw_v2(cx + sz.y * 0.022f, cy + sz.y * 0.02f), sz.y * 0.034f, CW_WHITE);
    text(cx + sz.y * 0.055f, cy - sz.y * 0.002f, sz.y * 0.025f, ink, WO_IND_NAMES[i], 0, 0);
    text(cx + sz.y * 0.055f, cy + sz.y * 0.024f, sz.y * 0.021f, cw_rgba(0.35f, 0.25f, 0.16f, 1), FLIP[i], 0, 0);
  }
  cw_prompt_text(cw_ui_font_sans(), "{look} look closer at whatever the cursor or the pointer is on: its words and its face, big", -1, cw_v2(sz.x * 0.5f, y + sz.y * 0.135f), sz.y * 0.025f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.055f), sz.y * 0.03f, ink, CW_ALIGN_CENTER);
}

/* ── the era at the top, its change as a banner that swells and fades ── */
static void draw_era(const wo_state *s) {
  on_ground(0x261c13);
  cw_vec2 sz = cw_r2d_canvas_size();
  char line[128];
  int rounds = wo_rounds_for(s->players);
  snprintf(line, sizeof line, "%s  -  round %d of %d  -  %d cards left to draw", ERA_NAMES[s->era], s->round > rounds ? rounds : s->round, rounds, wo_deck_count(s));
  float size = sz.y * 0.024f, w = measure(size, line), cx = sz.x * 0.595f;
  WV.era_rect = cw_rect_make(cx - w * 0.5f - sz.y * 0.015f, sz.y * 0.006f, w + sz.y * 0.03f, size * 1.45f);
  cw_r2d_round_rect(WV.era_rect, size * 0.5f, 8, cw_rgba(0.1f, 0.075f, 0.05f, 0.85f));
  text(cx, sz.y * 0.006f + size * 0.12f, size, cw_hex(0xf6e6b8ff), line, 1, 0);
  if (WV.era_banner > 0 && s->era == 1) {
    float t = WV.era_banner, a = t < 0.8f ? t / 0.8f : t > 3.5f ? 4.5f - t : 1;
    a = a * a * (3 - 2 * a);
    cw_rect r = cw_rect_make(sz.x * 0.33f, sz.y * 0.36f, sz.x * 0.52f, sz.y * 0.14f);
    cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.1f, 0.075f, 0.05f, 0.9f * a));
    cw_color c = cw_hex(0xf2d27aff);
    c.a = a;
    text(r.x + r.w * 0.5f, r.y + sz.y * 0.015f, sz.y * 0.05f, c, "The railway era begins", 1, 0);
    cw_color c2 = cw_hex(0xe8dcc0ff);
    c2.a = a;
    text(r.x + r.w * 0.5f, r.y + sz.y * 0.08f, sz.y * 0.025f, c2, "canals scored and cleared, level 1 tiles gone, new hands", 1, 0);
  }
}

/* ── the band at the foot ─────────────────────────────────────────── */
static void foot_box(int i, float x, float y, float w, float h) {
  float *r = &WV.foot[4 * i];
  r[0] = x, r[1] = y, r[2] = w, r[3] = h;
}
static float line_h(float size) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), "Ag", &st).height;
}
static void chop(char *s) {
  size_t n = strlen(s);
  while (n > 0 && ((unsigned char)s[n - 1] & 0xc0) == 0x80) n--;
  if (n > 0) n--;
  s[n] = 0;
}
static void cut_to(char *s, size_t cap, float size, float max_w) {
  char t[320];
  if (measure(size, s) <= max_w) return;
  while (s[0]) {
    chop(s);
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
    snprintf(t, sizeof t, "%s...", s);
    if (measure(size, t) <= max_w) break;
  }
  snprintf(t, sizeof t, "%s...", s);
  if (measure(size, t) > max_w) t[0] = 0;
  snprintf(s, cap, "%s", t);
}
static float fit(char *s, size_t cap, float size, float min_size, float max_w) {
  while (size > min_size && measure(size, s) > max_w) size = fmaxf(min_size, size * 0.96f);
  if (measure(size, s) > max_w) cut_to(s, cap, size, max_w);
  return size;
}
/* the test switch WORSTED_TEST_FOOT=<n>: words padded out to n characters (the layout check) */
static void foot_pad(char *s, size_t cap) {
  const char *e = cw_test_env("WORSTED_TEST_FOOT");
  int n = e ? atoi(e) : 0;
  if (n <= 0) return;
  static const char *const MORE = " and on from Huddersfield to Gainsborough";
  size_t len = strlen(s), k = 0;
  while ((int)len < n && len + 1 < cap) s[len++] = MORE[k++ % strlen(MORE)];
  s[len] = 0;
}
static void foot_draw(const wo_state *s, int turn) {
  on_ground(0x1d1510);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  const float min_size = sz.y * 0.0206f;
  memset(WV.foot, 0, sizeof WV.foot);
  WV.foot[WO_FOOT_BOXES * 4] = sz.x, WV.foot[WO_FOOT_BOXES * 4 + 1] = sz.y;
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.872f, sz.x, sz.y * 0.128f), cw_rgba(0.07f, 0.05f, 0.035f, 0.86f));
  char line[320];
  /* the left: the last thing that happened, two lines at most */
  float lx = sz.x * 0.012f, lw = sz.x * 0.3f;
  if (WV.event[0] && WV.event_seat >= 0) {
    snprintf(line, sizeof line, "%s", WV.event);
    foot_pad(line, sizeof line);
    cw_color c = rgb(WO_SEAT_RGB[WV.event_seat], 1);
    float size = sz.y * 0.024f;
    cw_text_style st = { .size = size, .color = ink_of(c), .wrap_width = lw, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true,
                         .outline_width = sz.y * 0.0015f, .outline_color = cw_rgba(0, 0, 0, 0.8f) };
    cw_text_metrics m = cw_font_measure(f, line, &st);
    while (m.height > line_h(size) * 2.2f && size > min_size) {
      size = fmaxf(min_size, size * 0.95f);
      st.size = size;
      m = cw_font_measure(f, line, &st);
    }
    if (m.height > line_h(size) * 2.2f) { /* still three lines: cut to what two hold */
      while (line[0] && cw_font_measure(f, line, &st).height > line_h(size) * 2.2f) chop(line);
      size_t n = strlen(line);
      if (n > 3) line[n - 3] = line[n - 2] = line[n - 1] = '.';
      m = cw_font_measure(f, line, &st);
    }
    cw_r2d_text(f, line, cw_v2(lx, sz.y * 0.885f), &st);
    foot_box(4, lx, sz.y * 0.885f, m.width, m.height);
  }
  /* the middle and right: whose turn, what the choice does, the prompt */
  float mx0 = sz.x * 0.33f, mw = sz.x * 0.66f, cx = mx0 + mw * 0.5f;
  static const float ROW_Y[3] = { 0.878f, 0.914f, 0.952f };
  bool over = bk_match_over(WV.g->match);
  if (over) {
    if (WV.g->over_ticks > 240) {
      cw_vec2 b = cw_prompt_text(f, "{ok} play again", -1, cw_v2(cx, sz.y * ROW_Y[2]), sz.y * 0.03f, CW_WHITE, CW_ALIGN_CENTER);
      foot_box(3, cx - b.x * 0.5f, sz.y * ROW_Y[2], b.x, b.y);
    }
    return;
  }
  if (turn < 0) return;
  bool cpu = wo_game_is_cpu(WV.g, turn);
  phase_words(s, line, sizeof line);
  foot_pad(line, sizeof line);
  float ps = fit(line, sizeof line, sz.y * 0.027f, min_size, mw);
  float w0 = text(cx, sz.y * ROW_Y[0], ps, rgb(WO_SEAT_RGB[turn], 1), line, 1, sz.y * 0.002f);
  foot_box(1, cx - w0 * 0.5f, sz.y * ROW_Y[0], w0, line_h(ps));
  int tg = bk_select_target(WV.g->sel, turn);
  bk_move m = tg >= 0 ? WV.g->tmove[tg] : BK_MOVE_NONE;
  if (m != BK_MOVE_NONE) {
    choice_words(s, turn, m, line, sizeof line);
    foot_pad(line, sizeof line);
    float cs = fit(line, sizeof line, sz.y * 0.026f, min_size, mw);
    float w1 = text(cx, sz.y * ROW_Y[1], cs, cw_hex(0xf4e7c8ff), line, 1, 0);
    foot_box(2, cx - w1 * 0.5f, sz.y * ROW_Y[1], w1, line_h(cs));
  }
  if (cpu) {
    snprintf(line, sizeof line, "%s is thinking", WO_SEAT_NAMES[turn]);
    float w2 = text(cx, sz.y * ROW_Y[2], sz.y * 0.027f, rgb(WO_SEAT_RGB[turn], 1), line, 1, 0);
    foot_box(3, cx - w2 * 0.5f, sz.y * ROW_Y[2], w2, line_h(sz.y * 0.027f));
  } else {
    const char *pr = prompt_for(s);
    float p2 = sz.y * 0.027f;
    while (p2 > min_size && cw_prompt_text_size(f, pr, turn, p2).x > mw) p2 = fmaxf(min_size, p2 * 0.96f);
    cw_vec2 b = cw_prompt_text(f, pr, turn, cw_v2(cx, sz.y * ROW_Y[2]), p2, CW_WHITE, CW_ALIGN_CENTER);
    foot_box(3, cx - b.x * 0.5f, sz.y * ROW_Y[2], b.x, b.y);
  }
}

static void draw_results(void) {
  on_ground(0x1c150e);
  const wo_state *s = wo_game_state(WV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.26f, sz.y * 0.2f, sz.x * 0.6f, sz.y * (0.2f + 0.075f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.1f, 0.075f, 0.05f, 0.94f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  int8_t o[WO_MAX_P];
  wo_standing(s, o);
  char line[96];
  snprintf(line, sizeof line, "%s wins", WO_SEAT_NAMES[o[0]]);
  text(r.x + r.w * 0.5f, r.y + sz.y * 0.02f, sz.y * 0.055f, rgb(WO_SEAT_RGB[o[0]], 1), line, 1, 0);
  /* the columns are wo_score_parts, so they always add up to the total: the eras' links and tiles, the markets' point
   * bonuses, and points lost to money a seat could not pay */
  static const char *const COLS[WO_SC_N + 1][2] = { { "canal", "links" }, { "canal", "tiles" }, { "rail", "links" }, { "rail", "tiles" },
                                                   { "market", "bonus" }, { "debt", "" }, { "total", "" } };
  for (int c = 0; c <= WO_SC_N; c++)
    for (int l = 0; l < 2; l++)
      if (COLS[c][l][0]) text(r.x + r.w * (0.3f + 0.105f * (float)c), r.y + sz.y * (0.09f + 0.025f * (float)l), sz.y * 0.022f, cw_hex(0xd8c8a8ff), COLS[c][l], 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.155f + 0.075f * (float)k);
    text(r.x + r.w * 0.04f, y, sz.y * 0.034f, rgb(WO_SEAT_RGB[p], 1), WO_SEAT_NAMES[p], 0, 0);
    int v[WO_SC_N + 1];
    v[WO_SC_N] = wo_score_parts(s, p, v);
    for (int c = 0; c <= WO_SC_N; c++) {
      snprintf(line, sizeof line, "%d", v[c]);
      text(r.x + r.w * (0.3f + 0.105f * (float)c), y, sz.y * 0.034f, c == WO_SC_N ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void wo_view_hud(float dt, bool help) {
  if (!WV.g->match) return;
  const wo_state *s = wo_game_state(WV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = bk_match_over(WV.g->match) ? -1 : bk_match_turn(WV.g->match);
  draw_labels();
  draw_panels();
  draw_era(s);
  foot_draw(s, turn);
  bk_gain(&WV.deltas, BK_THREAD);
  bk_deltas_draw(&WV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  wo_tips_draw(dt, help); /* the tooltip of the thing under the cursor or the pointer (tips.c) */
  if (bk_match_over(WV.g->match)) draw_results();
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  HAS_GROUND = false;
}

void wo_view_help_page(cw_vec2 canvas) {
  draw_help(canvas, false);
  HAS_GROUND = false;
}
