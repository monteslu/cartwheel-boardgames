/* Kitamae HUD and painted faces (view_internal.h): card faces, tokens, seals, plaques, the seat panels, the town
 * names, prompts, the how-to-play card and the results. Plain words for players; prompts name
 * actions, never buttons. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_contrast.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
}
/* what the HUD text being drawn sits on (bk_contrast.h): every colour the helpers draw is made readable on it, a seat
 * colour as that seat's ink; card faces (no ground) keep their colours */
static cw_color GROUND;
static bool HAS_GROUND;
static void on_ground(uint32_t rgb) { GROUND = cw_hex((rgb << 8) | 0xff), HAS_GROUND = true; }
static cw_color ink_of(cw_color c) {
  if (!HAS_GROUND) return c;
  cw_color seats[KI_MAX_P];
  for (int p = 0; p < KI_MAX_P; p++) seats[p] = cw_hex((KI_SEAT_RGB[p] << 8) | 0xff);
  return bk_ink_on(c, GROUND, seats, KI_MAX_P);
}
static float text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = ink_of(col), .outline_width = outline, .outline_color = cw_rgba(0.06f, 0.05f, 0.04f, 0.9f),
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
static float wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_text_style st = { .size = size, .color = ink_of(col), .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  float h = cw_font_measure(cw_ui_font_sans(), s, &st).height;
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
  return h;
}

void ki_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint) {
  cw_sprite sp = { .texture = KV.icons, .src = { (float)(cell % 8) * 256.0f, (float)(cell / 8) * 256.0f, 256, 256 }, .pos = centre,
                   .size = { size, size }, .pivot = { 0.5f, 0.5f }, .color = tint };
  cw_r2d_sprite(&sp);
}
/* An icon on a ground it does not stand off at 4.5:1 gets a rim round its silhouette (the icon drawn eight times in
 * the rim colour, nudged out by rim px, then once in its own): dark on a pale ground (a pale good or a patron emblem on
 * a pale disc), pale on a dark one (a brown or pink good on a dark disc or panel), so its edge reads at 4.5:1 or more
 * and stays hard when the face is drawn small on the table. An icon that already reads at need is drawn plain: 4.5 on
 * the HUD; a card face asks more (FACE_NEED), since the table's light and its slant pull a face's colours together (a
 * patron emblem at 4.5:1 in its colours measured 2.5:1 on the table). */
#define FACE_NEED 7.0f
static const cw_color RIM_DARK = { 0.165f, 0.125f, 0.094f, 1 }, RIM_PALE = { 0.953f, 0.91f, 0.8f, 1 }; /* the ink, the paper */
static void icon_rimmed(int cell, cw_vec2 c, float size, cw_color tint, float rim, uint32_t ground, float need) {
  static const float D[8][2] = { { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f }, { -1, 0 }, { -0.7071f, -0.7071f }, { 0, -1 }, { 0.7071f, -0.7071f } };
  cw_color g = rgb(ground, 1);
  if (bk_contrast(tint, g) < need) {
    cw_color rc = bk_luminance(g) > 0.18f ? RIM_DARK : RIM_PALE;
    for (int k = 0; k < 8; k++) ki_hud_icon(cell, cw_v2(c.x + D[k][0] * rim, c.y + D[k][1] * rim), size, rc);
  }
  ki_hud_icon(cell, c, size, tint);
}


/* ── faces ─────────────────────────────────────────────────────────── */
static const uint32_t PAPER = 0xf3e8cc, INK = 0x2a2018;
static void paint_card(int c, float w, float h) {
  const ki_card_def *d = &KI_CARD[c];
  cw_r2d_round_rect(cw_rect_make(0, 0, w, h), w * 0.07f, 8, rgb(PAPER, 1));
  /* the patron's band across the top, its emblem on a pale disc */
  cw_r2d_round_rect(cw_rect_make(0, 0, w, h * 0.26f), w * 0.07f, 8, rgb(KI_PATRON_RGB[d->patron], 1));
  cw_r2d_rect(cw_rect_make(0, h * 0.16f, w, h * 0.1f), rgb(KI_PATRON_RGB[d->patron], 1));
  cw_r2d_circle(cw_v2(w * 0.5f, h * 0.13f), h * 0.105f, 24, rgb(PAPER, 1));
  icon_rimmed(KI_ICON_PATRON0 + d->patron, cw_v2(w * 0.5f, h * 0.13f), h * 0.16f, rgb(KI_PATRON_RGB[d->patron], 1), h * 0.011f, PAPER, FACE_NEED);
  /* the action: one big emblem (a maker shows its good) */
  cw_vec2 mid = cw_v2(w * 0.5f, h * (d->tier ? 0.56f : 0.6f));
  if (d->type >= KI_C_FORESTER) {
    int g = d->type - KI_C_FORESTER;
    cw_r2d_circle(mid, w * 0.36f, 32, rgb(0x3a2c20, 1));
    icon_rimmed(KI_ICON_GOOD0 + g, mid, w * 0.56f, rgb(KI_GOOD_RGB[g], 1), w * 0.02f, 0x3a2c20, FACE_NEED);
    cw_r2d_circle(cw_v2(mid.x + w * 0.27f, mid.y + w * 0.27f), w * 0.12f, 20, rgb(PAPER, 1));
    ki_hud_icon(KI_ICON_PATRON0 + KI_P_CRAFT, cw_v2(mid.x + w * 0.27f, mid.y + w * 0.27f), w * 0.17f, rgb(INK, 1));
  } else
    ki_hud_icon(KI_ICON_CTYPE0 + d->type, mid, w * 0.72f, rgb(INK, 1));
  /* the cost: goods on pale discs along the foot */
  if (d->tier) {
    int n = 0, gs[6];
    for (int g = 0; g < KI_GOODS; g++)
      for (int k = 0; k < d->cost[g]; k++) gs[n++] = g;
    float r = w * 0.13f, gap = w * 0.03f, x0 = w * 0.5f - ((float)n * 2 * r + (float)(n - 1) * gap) * 0.5f + r;
    cw_r2d_rect(cw_rect_make(w * 0.08f, h * 0.81f, w * 0.84f, h * 0.006f), rgb(0x8a7a5a, 1));
    for (int i = 0; i < n; i++) {
      cw_vec2 at = cw_v2(x0 + (float)i * (2 * r + gap), h * 0.9f);
      cw_r2d_circle(at, r, 20, rgb(0x3a2c20, 1));
      icon_rimmed(KI_ICON_GOOD0 + gs[i], at, r * 1.55f, rgb(KI_GOOD_RGB[gs[i]], 1), r * 0.09f, 0x3a2c20, FACE_NEED);
    }
  }
  cw_r2d_round_rect_lines(cw_rect_make(w * 0.03f, w * 0.03f, w * 0.94f, h - w * 0.06f), w * 0.05f, w * 0.012f, 8, rgb(0x6a5a40, 0.7f));
}
static void paint_back(float w, float h) {
  cw_r2d_round_rect(cw_rect_make(0, 0, w, h), w * 0.07f, 8, rgb(0x1e3350, 1));
  for (int r = 0; r < 9; r++)
    for (int k = 0; k < 6; k++) {
      float cx = (float)k * w / 5 + ((r & 1) ? w / 10 : 0), cy = (float)r * h / 8;
      cw_r2d_circle(cw_v2(cx, cy), w * 0.09f, 18, rgb(0x2c4a6e, 1));
      cw_r2d_circle(cw_v2(cx, cy), w * 0.06f, 18, rgb(0x1e3350, 1));
    }
  cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.26f, 32, rgb(0xb8402e, 1));
  ki_hud_icon(KI_ICON_BONUS, cw_v2(w * 0.5f, h * 0.5f), w * 0.42f, rgb(0xf3d890, 1));
  cw_r2d_round_rect_lines(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h - w * 0.08f), w * 0.05f, w * 0.015f, 8, rgb(0xc8a660, 1));
}
static void plaque(float w, float h, const char *words, int icon, uint32_t icon_rgb) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2a1c12ff));
  for (int i = 0; i < 10; i++) cw_r2d_rect(cw_rect_make(0, h * (float)i / 10, w, h * 0.02f), cw_rgba(0.08f, 0.04f, 0.02f, 0.3f));
  cw_r2d_rect_lines(cw_rect_make(h * 0.07f, h * 0.07f, w - h * 0.14f, h * 0.86f), h * 0.04f, cw_hex(0xc8a660ff));
  float tx = w * 0.5f, size = h * 0.46f;
  if (icon >= 0) {
    ki_hud_icon(icon, cw_v2(h * 0.62f, h * 0.5f), h * 0.62f, rgb(icon_rgb, 1));
    tx = h * 1.0f + (w - h * 1.1f) * 0.5f;
  }
  float tw = measure(size, words), room = icon >= 0 ? w - h * 1.25f : w - h * 0.4f;
  if (tw > room) size *= room / tw;
  text(tx, h * 0.5f - size * 0.62f, size, cw_hex(0xf6e6b8ff), words, 1, 0);
}
static const char *const BTN_WORDS[LY_BTNS] = { "End turn", "Start building", "Take coins" };
static const int BTN_ICON[LY_BTNS] = { -1, -1, -1 }; /* (words alone: they read larger) */
void ki_paint_face(int face, cw_vec2 px) {
  HAS_GROUND = false; /* a card face keeps its own colours */
  float w = px.x, h = px.y;
  if (face >= KI_FACE_CARD0 && face < KI_FACE_CARD0 + KI_NCARD) { paint_card(face - KI_FACE_CARD0, w, h); return; }
  if (face == KI_FACE_CARD_BACK) { paint_back(w, h); return; }
  if (face >= KI_FACE_GOOD0 && face < KI_FACE_GOOD0 + KI_GOODS) {
    int g = face - KI_FACE_GOOD0;
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.5f, 40, rgb(0x2a2018, 1));
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.44f, 40, rgb(PAPER, 1));
    icon_rimmed(KI_ICON_GOOD0 + g, cw_v2(w * 0.5f, h * 0.5f), w * 0.72f, rgb(KI_GOOD_RGB[g], 1), w * 0.035f, PAPER, FACE_NEED);
    return;
  }
  if (face >= KI_FACE_SEAL_UP0 && face < KI_FACE_SEAL_UP0 + KI_GOODS) {
    int g = face - KI_FACE_SEAL_UP0;
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.5f, 40, rgb(0xa02a1c, 1));
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.4f, 40, rgb(0xf6e6c0, 1));
    icon_rimmed(KI_ICON_GOOD0 + g, cw_v2(w * 0.5f, h * 0.5f), w * 0.62f, rgb(KI_GOOD_RGB[g], 1), w * 0.03f, PAPER, FACE_NEED);
    return;
  }
  if (face >= KI_FACE_SEAL_DOWN0 + 1 && face <= KI_FACE_SEAL_DOWN0 + 2) {
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.5f, 40, rgb(0x3a2c22, 1));
    ki_hud_icon(KI_ICON_COIN, cw_v2(w * 0.36f, h * 0.5f), w * 0.46f, rgb(0xe8c050, 1));
    char n[4];
    snprintf(n, sizeof n, "%d", face - KI_FACE_SEAL_DOWN0);
    text(w * 0.72f, h * 0.5f - w * 0.25f, w * 0.42f, cw_hex(0xf6e6b8ff), n, 1, 0);
    return;
  }
  if (face >= KI_FACE_BTN0 && face < KI_FACE_BTN0 + LY_BTNS) {
    int i = face - KI_FACE_BTN0;
    plaque(w, h, BTN_WORDS[i], BTN_ICON[i], 0xf3d890);
    return;
  }
  if (face >= KI_FACE_TRADE0 && face < KI_FACE_TRADE0 + 2 * KI_GOODS) {
    int g = (face - KI_FACE_TRADE0) / 2, sell = (face - KI_FACE_TRADE0) % 2;
    char words[48];
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(sell ? 0x2c2216ff : 0x1c2a22ff));
    cw_r2d_rect_lines(cw_rect_make(h * 0.04f, h * 0.04f, w - h * 0.08f, h * 0.92f), h * 0.025f, cw_hex(0xc8a660ff));
    text(w * 0.5f, h * 0.06f, h * 0.34f, cw_hex(sell ? 0xffc890ff : 0xb8f0c0ff), sell ? "Sell" : "Buy", 1, 0);
    cw_r2d_circle(cw_v2(w * 0.3f, h * 0.68f), h * 0.22f, 28, rgb(PAPER, 1));
    icon_rimmed(KI_ICON_GOOD0 + g, cw_v2(w * 0.3f, h * 0.68f), h * 0.34f, rgb(KI_GOOD_RGB[g], 1), h * 0.02f, PAPER, FACE_NEED);
    snprintf(words, sizeof words, "%d", KI_PRICE[g]);
    text(w * 0.7f, h * 0.68f - h * 0.24f, h * 0.42f, cw_hex(0xf6e6b8ff), words, 1, 0);
    return;
  }
}

/* ── panels ─────────────────────────────────────────────────────────── */
/* what the pointer can rest on in the HUD (laid out as it is drawn, read by the tooltips the same frame: tips.c) */
static ki_hud_hit HITS[KI_HUD_HITS];
static int NHITS;
static void hit_add(cw_rect r, int kind, int seat, int a) {
  if (NHITS < KI_HUD_HITS) HITS[NHITS].r = r, HITS[NHITS].kind = kind, HITS[NHITS].seat = seat, HITS[NHITS].a = a, NHITS++;
}
int ki_hud_hits(const ki_hud_hit **out) {
  *out = HITS;
  return NHITS;
}

/* The seats down the two sides of the table: four seats: 0 and 2 on the left, 1 and 3 on the right; three: 0 on the
 * left (the log under it), 1 and 2 on the right; two: one a side. Each side is a column the board leaves no room to
 * widen, so its seats share it with bk_seat_areas and the panel's content reflows to grow: the four-seat form (as it
 * always was), a middle form (the storehouse on a line of its own, goods three across: a pair of seats in a column of
 * their own at three seats) and a tall form (the name alone, then the points, coins, houses, travellers and the
 * storehouse a line each: a seat alone in its column). Four seats keep the two panels' height they always had (the
 * log fills the rest of the left column); at fewer seats a column's seats take its whole height. Published as
 * bk.seat_scale (each seat's content scale) and bk.seat_share (each panel's share of the screen). */
#define COL_X 0.006f
#define COL_W 0.122f
#define PANEL_H 0.236f
#define COL_BOTTOM 0.862f /* where the columns end (the prompt band starts) */
enum { FORM_FOUR, FORM_MID, FORM_TALL };
static float SEAT_SCALE[4], SEAT_SHARE[4];
static int seat_side(int seat, int n) { return n == 3 ? seat != 0 : seat % 2; }
static void seat_areas(int n, bk_seat_area out[4]) {
  static bool published;
  if (!published) {
    published = true;
    cw_debug_f32_array("bk.seat_scale", SEAT_SCALE, 4);
    cw_debug_f32_array("bk.seat_share", SEAT_SHARE, 4);
  }
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * COL_W, top = sz.y * 0.008f, gap = sz.y * 0.008f;
  float room = n >= 4 ? 2 * sz.y * PANEL_H + gap : sz.y * COL_BOTTOM - top;
  for (int side = 0; side < 2; side++) {
    int at[4], k = 0;
    for (int p = 0; p < n; p++)
      if (seat_side(p, n) == side) at[k++] = p;
    if (!k) continue;
    bk_seat_layout L = { .space = { side ? sz.x * (1 - COL_X - COL_W) : sz.x * COL_X, top, w, room }, .w = w, .h = sz.y * PANEL_H, .gap = gap,
                         .arrange = BK_SEATS_COLUMN, .nshapes = 2, .shape = { { w / 1.15f, sz.y * 0.30f }, { w / 1.3f, sz.y * 0.38f } } };
    bk_seat_area a[4];
    bk_seat_areas(&L, k, a);
    for (int i = 0; i < k; i++) out[at[i]] = a[i];
  }
  memset(SEAT_SCALE, 0, sizeof SEAT_SCALE), memset(SEAT_SHARE, 0, sizeof SEAT_SHARE);
  for (int p = 0; p < n; p++) SEAT_SCALE[p] = out[p].scale, SEAT_SHARE[p] = out[p].r.w * out[p].r.h / (sz.x * sz.y);
}
static bk_seat_area seat_area(int seat) {
  bk_seat_area a[4];
  memset(a, 0, sizeof a);
  int n = ki_game_state(KV.g)->players;
  n = n < 1 ? 1 : n > 4 ? 4 : n;
  seat_areas(n, a);
  return a[seat < n ? seat : 0];
}
static cw_rect panel_rect(int seat) {
  bk_rect r = seat_area(seat).r;
  return cw_rect_make(r.x, r.y, r.w, r.h);
}
/* where the left column's panels end (the log starts under them) */
static float left_bottom(void) {
  int n = ki_game_state(KV.g)->players;
  float b = 0;
  for (int p = 0; p < n && p < 4; p++)
    if (seat_side(p, n) == 0) {
      cw_rect r = panel_rect(p);
      b = fmaxf(b, r.y + r.h);
    }
  return b;
}
cw_rect ki_hud_panel_rect(int seat) { return panel_rect(seat); }
cw_vec2 ki_hud_panel_point(int seat) {
  cw_rect r = panel_rect(seat);
  return cw_v2(r.x + r.w * 0.62f, r.y + r.h * 0.26f);
}

static void draw_panels(const char *const *names) {
  on_ground(0x231b15); /* the seat panels over the table */
  const ki_state *s = ki_game_state(KV.g);
  NHITS = 0;
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = bk_match_turn(KV.g->match);
  for (int p = 0; p < s->players; p++) {
    bk_seat_area A = seat_area(p);
    const float small = sz.y * 0.0205f * A.scale; /* no word smaller than 22 px at 1080p; it grows with the panel */
    cw_rect r = cw_rect_make(A.r.x, A.r.y, A.r.w, A.r.h);
    float u = sz.y * 0.1f * A.scale; /* a unit: a tenth of the screen's height (four seats) */
    bool tall = A.shape == FORM_TALL, alone = A.shape != FORM_FOUR; /* alone: the store on a line of its own, goods three across */
    bool over = bk_match_over(KV.g->match);
    bool now = !over && (p == turn || (turn < 0 && p == s->cur));
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.08f, 0.07f, 0.06f, now ? 0.94f : 0.84f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.025f, 6, rgb(KI_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x, r.y + u * 0.1f, u * 0.035f, r.h - u * 0.2f), rgb(KI_SEAT_RGB[p], 1));
    const ki_player *pl = &s->p[p];
    char line[96];
    const bk_seat *st = &KV.g->seat[p];
    float x0 = r.x + u * 0.12f, x1 = r.x + r.w - u * 0.08f, y = r.y + u * 0.06f;
    /* the name and the level; the points big on the right (a tall panel: the name alone, the points under it with the
     * level and the badges beside them) */
    text(x0, y, small * 1.2f, rgb(KI_SEAT_TEXT_RGB[p], 1), names[p], 0, u * 0.01f);
    hit_add(cw_rect_make(r.x, r.y, r.w, y + small * (tall ? 3.1f : 1.5f) - r.y), KI_HIT_SEAT, p, 0);
    if (tall) y += small * 1.55f;
    snprintf(line, sizeof line, "%d", bk_counter_value(&KV.points[p]));
    float pw = tall ? text(x0 + small * 1.5f, y - small * 0.15f, small * 1.55f, cw_hex(0xf6e6b8ff), line, 0, 0)
                    : text(x1, y - small * 0.15f, small * 1.55f, cw_hex(0xf6e6b8ff), line, 2, 0);
    ki_hud_icon(KI_ICON_POINTS, cw_v2(tall ? x0 + small * 0.6f : x1 - pw - small * 0.75f, y + small * 0.7f), small * 1.15f, cw_hex(0xf3d890ff));
    float xs = x0;
    if (tall) xs = x0 + small * 1.5f + pw + u * 0.12f;
    else y += small * 1.55f;
    if (st->kind == BK_SEAT_CPU) xs += u * 0.08f + text(xs, y + (tall ? small * 0.1f : 0), small, cw_hex(0xb8ac94ff), st->level == 0 ? "Easy" : st->level == 1 ? "Normal" : "Hard", 0, 0);
    if (tall) y += small * 1.6f, xs = x0;
    if (s->chief == p && s->phase != KI_PH_SETUP) {
      ki_hud_icon(KI_ICON_CHIEF, cw_v2(xs + small * 0.6f, y + small * 0.6f), small * 1.2f, cw_hex(0xe0604cff));
      hit_add(cw_rect_make(xs, y, small * 1.3f, small * 1.3f), KI_HIT_CHIEF, p, 0);
      xs += small * 1.5f;
    }
    if (s->bonus == p) {
      ki_hud_icon(KI_ICON_BONUS, cw_v2(xs + small * 0.6f, y + small * 0.6f), small * 1.2f, cw_hex(0xf3d890ff));
      hit_add(cw_rect_make(xs, y, small * 1.3f, small * 1.3f), KI_HIT_BONUS, p, 0);
      xs += small * 1.5f;
    }
    if (!tall) y += small * 1.45f;
    /* coins and houses; travellers on the map; the storehouse (a tall panel: the coins beside the badges, then the
     * houses, the travellers and the storehouse each on a line) */
    float ic = small * 1.15f, x = tall ? xs : x0;
    ki_hud_icon(KI_ICON_COIN, cw_v2(x + ic * 0.5f, y + small * 0.6f), ic, cw_hex(0xe8c050ff));
    snprintf(line, sizeof line, "%d", bk_counter_value(&KV.money[p]));
    float x_was = x;
    x += ic + u * 0.03f + text(x + ic + u * 0.03f, y, small, CW_WHITE, line, 0, 0) + u * 0.12f;
    hit_add(cw_rect_make(x_was, y, x - x_was - u * 0.06f, small * 1.3f), KI_HIT_COINS, p, 0);
    if (tall) y += small * 1.4f, x = x0;
    ki_hud_icon(KI_ICON_HOUSE, cw_v2(x + ic * 0.5f, y + small * 0.6f), ic, rgb(KI_SEAT_TEXT_RGB[p], 1)); /* (the lighter seat colour: 4.5:1 on the dark panel) */
    snprintf(line, sizeof line, "%d of 15", pl->houses);
    float hw = text(x + ic + u * 0.03f, y, small, CW_WHITE, line, 0, 0);
    hit_add(cw_rect_make(x, y, ic + u * 0.03f + hw, small * 1.3f), KI_HIT_HOUSES, p, 0);
    y += small * 1.4f, x = x0;
    int on_p = 0, on_b = 0;
    for (int i = 0; i < KI_TRAVELLERS; i++)
      if (pl->loc[i] != KI_LOC_STORE) { if (i < 3) on_p++; else on_b++; }
    ki_hud_icon(KI_ICON_PORTER, cw_v2(x + ic * 0.5f, y + small * 0.6f), ic, rgb(KI_SEAT_TEXT_RGB[p], 1)); /* (the lighter seat colour: 4.5:1 on the dark panel) */
    snprintf(line, sizeof line, "%d", on_p);
    x_was = x;
    x += ic + u * 0.02f + text(x + ic + u * 0.02f, y, small, CW_WHITE, line, 0, 0) + u * 0.08f;
    hit_add(cw_rect_make(x_was, y, x - x_was - u * 0.04f, small * 1.3f), KI_HIT_PORTERS, p, 0);
    ki_hud_icon(KI_ICON_BOAT, cw_v2(x + ic * 0.5f, y + small * 0.6f), ic, rgb(KI_SEAT_TEXT_RGB[p], 1)); /* (the lighter seat colour: 4.5:1 on the dark panel) */
    snprintf(line, sizeof line, "%d", on_b);
    float bw = text(x + ic + u * 0.02f, y, small, CW_WHITE, line, 0, 0);
    hit_add(cw_rect_make(x, y, ic + u * 0.02f + bw, small * 1.3f), KI_HIT_BOATS, p, 0);
    snprintf(line, sizeof line, "store %d/12", ki_store_used(s, p));
    if (alone) y += small * 1.4f;
    float sw = text(alone ? x0 : x1, y, small, ki_store_room(s, p) == 0 ? cw_hex(0xff9a7aff) : cw_hex(0xd0c4a8ff), line, alone ? 0 : 2, 0);
    hit_add(cw_rect_make(alone ? x0 : x1 - sw, y, sw, small * 1.3f), KI_HIT_STORE, p, 0);
    /* goods: an icon over its count, five across */
    y += small * 1.45f;
    /* (a tall panel: three goods a row, room to spare) */
    int gcols = alone ? 3 : 5;
    float gw = (x1 - x0) / (float)gcols;
    for (int g = 0; g < KI_GOODS; g++) {
      if (g && g % gcols == 0) y += small * 1.5f;
      float cx = x0 + gw * ((float)(g % gcols) + 0.5f);
      icon_rimmed(KI_ICON_GOOD0 + g, cw_v2(cx - small * 0.45f, y + small * 0.6f), ic * 1.1f, rgb(KI_GOOD_RGB[g], 1), ic * 0.06f, 0x1c1510, 4.5f);
      hit_add(cw_rect_make(cx - small * 0.45f - ic * 0.55f, y, gw, small * 1.2f), KI_HIT_GOOD, p, g);
      snprintf(line, sizeof line, "%d", pl->goods[g]);
      text(cx + small * 0.25f, y, small, pl->goods[g] ? CW_WHITE : cw_hex(0x8a8070ff), line, 0, 0);
    }
    /* the hand, face up: each kind of card on its patron's colour, how many under it */
    y += small * 1.55f;
    cw_r2d_rect(cw_rect_make(x0, y - small * 0.25f, x1 - x0, u * 0.006f), cw_rgba(0.85f, 0.75f, 0.55f, 0.35f));
    int cnt[KI_CTYPES][KI_PATRONS];
    memset(cnt, 0, sizeof cnt);
    for (int c = 0; c < KI_NCARD; c++)
      if (s->where[c] == KI_W_HAND + p) cnt[KI_CARD[c].type][KI_CARD[c].patron]++;
    float cell = small * (alone ? 1.8f : 1.35f), gap = small * 0.3f;
    x = x0;
    for (int t = 0; t < KI_CTYPES; t++)
      for (int pt = 0; pt < KI_PATRONS; pt++) {
        if (!cnt[t][pt]) continue;
        float w = cell + (cnt[t][pt] > 1 ? small * 0.7f : 0);
        if (x + w > x1 + 1) x = x0, y += cell + gap;
        if (y + cell > r.y + r.h - u * 0.03f) break;
        cw_r2d_round_rect(cw_rect_make(x, y, cell, cell), cell * 0.18f, 4, rgb(KI_PATRON_RGB[pt], 1));
        for (int c = 0; c < KI_NCARD; c++)
          if (s->where[c] == KI_W_HAND + p && KI_CARD[c].type == t && KI_CARD[c].patron == pt) { hit_add(cw_rect_make(x, y, w, cell), KI_HIT_CARD, p, c); break; }
        ki_hud_icon(t >= KI_C_FORESTER ? KI_ICON_GOOD0 + t - KI_C_FORESTER : KI_ICON_CTYPE0 + t, cw_v2(x + cell * 0.5f, y + cell * 0.5f), cell * 0.85f, CW_WHITE);
        if (cnt[t][pt] > 1) {
          snprintf(line, sizeof line, "%d", cnt[t][pt]);
          text(x + cell + small * 0.1f, y + (cell - small) * 0.4f, small, CW_WHITE, line, 0, 0);
        }
        x += w + gap;
      }
  }
}

/* the last things that happened, newest first, under the left panels */
static void draw_log(void) {
  on_ground(0x2e2119); /* the log panel over the table */
  cw_vec2 sz = cw_r2d_canvas_size();
  const ki_state *s = ki_game_state(KV.g);
  if (KV.log_n == 0) return;
  (void)s;
  float top = left_bottom() + sz.y * 0.012f;
  cw_rect r = cw_rect_make(sz.x * COL_X, top, sz.x * COL_W, sz.y * COL_BOTTOM - top);
  if (r.h < sz.y * 0.08f) return;
  cw_r2d_round_rect(r, sz.y * 0.008f, 6, cw_rgba(0.08f, 0.07f, 0.06f, 0.72f));
  float fs = sz.y * 0.0205f, y = r.y + fs * 0.4f;
  for (int i = 0; i < KV.log_n && y < r.y + r.h - fs * 1.4f; i++) {
    const int k = (KV.log_head - 1 - i + KI_LOG) % KI_LOG;
    cw_text_style st = { .size = fs, .color = ink_of(rgb(KI_SEAT_RGB[KV.log_seat[k]], i == 0 ? 1.0f : 0.75f)), .wrap_width = r.w - fs * 0.8f,
                         .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
    float h = cw_font_measure(cw_ui_font_sans(), KV.log[k], &st).height;
    if (y + h > r.y + r.h - fs * 0.3f) break;
    cw_r2d_text(cw_ui_font_sans(), KV.log[k], cw_v2(r.x + fs * 0.4f, y), &st);
    y += h + fs * 0.35f;
  }
}

/* each discard pile's owner, under the pile */
static void draw_pile_names(const char *const *names) {
  on_ground(0x131211); /* the names' own dark outline */
  const ki_state *s = ki_game_state(KV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  for (int p = 0; p < s->players; p++) {
    cw_vec2 c = ki_view_screen((t3_vec3){ KI_PILE_X[p], LY_BOARD_Y, KI_PILE_Z + KI_CARD_H * 0.5f + 0.2f });
    text(c.x, c.y - sz.y * 0.012f, sz.y * 0.0215f, rgb(KI_SEAT_TEXT_RGB[p], 1), names[p], 1, sz.y * 0.003f);
  }
}

/* ── town names: dark ink with a pale halo ─────────────────────────── */
static void draw_labels(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float size = sz.y * 0.0208f;
  cw_rect box[KI_NTOWN];
  int over = 0;
  for (int t = 0; t < KI_NTOWN; t++) {
    cw_vec2 c = ki_view_screen((t3_vec3){ KI_TOWNS[t].label_x, LY_BOARD_Y, KI_TOWNS[t].label_z });
    float w = measure(size, KI_TOWNS[t].name);
    box[t] = cw_rect_make(c.x - w * 0.5f, c.y - size * 0.5f, w, size); /* (the letters' own height: the overlap check) */
    for (int q = 0; q < t; q++)
      if (box[t].x < box[q].x + box[q].w && box[q].x < box[t].x + box[t].w && box[t].y < box[q].y + box[q].h && box[q].y < box[t].y + box[t].h) over++;
    cw_text_style st = { .size = size, .color = cw_hex(0x1e160eff), .outline_width = size * 0.17f, .outline_color = cw_rgba(0.97f, 0.92f, 0.8f, 0.92f),
                         .fixed_size = true, .own_backdrop = true };
    cw_r2d_text(cw_ui_font_sans(), KI_TOWNS[t].name, cw_v2(box[t].x, box[t].y - size * 0.1f), &st);
  }
  KV.stats.labels_drawn = KI_NTOWN;
  KV.stats.label_overlaps = over;
}


static void goods_words(const int *goods, char *buf, size_t cap) {
  buf[0] = 0;
  int n = 0;
  for (int g = 0; g < KI_GOODS; g++)
    for (int k = 0; k < goods[g]; k++) {
      size_t l = strlen(buf);
      snprintf(buf + l, cap - l, "%s%s", n++ ? ", " : "", KI_GOOD_NAMES[g]);
    }
  if (!n) snprintf(buf, cap, "nothing");
}
static void link_words(int l, char *buf, size_t cap) {
  snprintf(buf, cap, "the %s between %s and %s", KI_LINKS[l].sea ? "sea lane" : "road", KI_TOWNS[KI_LINKS[l].a].name, KI_TOWNS[KI_LINKS[l].b].name);
}

void ki_event_words(const ki_state *s, char *buf, size_t cap) {
  const char *who = s->last_seat >= 0 ? KI_SEAT_NAMES[s->last_seat] : "";
  char w[120];
  int a = s->last_a, b = s->last_b, v = s->last_v;
  switch (s->last_kind) {
  case KI_MV_PLAY: snprintf(buf, cap, "%s plays a %s", who, KI_CTYPE_NAMES[KI_CARD[a].type]); break;
  case KI_MV_LIFT: snprintf(buf, cap, "%s picks up a %s", who, a >= 3 ? "boat" : "porter"); break;
  case KI_MV_DROP: link_words(a, w, sizeof w); snprintf(buf, cap, "%s moves to %s (%d step%s)", who, w, v, v == 1 ? "" : "s"); break;
  case KI_MV_BUILDNOW: snprintf(buf, cap, "%s starts building", who); break;
  case KI_MV_BUILD: snprintf(buf, cap, "%s builds a house in %s for %d coins", who, KI_TOWNS[a].name, v); break;
  case KI_MV_DONE: snprintf(buf, cap, "%s ends the turn", who); break;
  case KI_MV_PROD: snprintf(buf, cap, "%s: the houses of %s make goods, and %d %s more for %s", who, KI_PROVS[a].name, v, KI_GOOD_NAMES[s->prov_bonus[a]], who); break;
  case KI_MV_COINS: snprintf(buf, cap, "%s takes %d coins", who, v); break;
  case KI_MV_BUY: snprintf(buf, cap, "%s buys %s for %d", who, KI_GOOD_NAMES[a], KI_PRICE[a]); break;
  case KI_MV_SELL: snprintf(buf, cap, "%s sells %s for %d", who, KI_GOOD_NAMES[a], KI_PRICE[a]); break;
  case KI_MV_COPY: snprintf(buf, cap, "%s copies %s's %s", who, KI_SEAT_NAMES[a], b >= 0 ? KI_CTYPE_NAMES[KI_CARD[b].type] : "card"); break;
  case KI_MV_CARD: snprintf(buf, cap, "%s buys a %s card (%s)", who, KI_CTYPE_NAMES[KI_CARD[b].type], KI_PATRON_NAMES[KI_CARD[b].patron]); break;
  case KI_MV_HIRE: snprintf(buf, cap, "%s hires a %s in %s", who, b ? "boat" : "porter", KI_TOWNS[a].name); break;
  default: buf[0] = 0; break;
  }
}

void ki_goods_text(const int *goods, char *buf, size_t cap) { goods_words(goods, buf, cap); }
void ki_link_text(int l, char *buf, size_t cap) { link_words(l, buf, cap); }

/* what the cursor's choice does, in words */
void ki_choice_words(const ki_state *s, int turn, bk_move m, char *buf, size_t cap) {
  int k = ki_mv_kind(m), a = ki_mv_a(m), b = ki_mv_b(m);
  char w[120];
  int goods[KI_GOODS];
  buf[0] = 0;
  switch (k) {
  case KI_MV_PLAY: snprintf(buf, cap, "Play the %s", KI_CTYPE_NAMES[KI_CARD[a].type]); break;
  case KI_MV_LIFT: snprintf(buf, cap, "Pick up this %s to move it (%d step%s left)", a >= 3 ? "boat" : "porter", s->mp, s->mp == 1 ? "" : "s"); break;
  case KI_MV_DROP: {
    int d = ki_steps_to(s, turn, s->lifted, a);
    link_words(a, w, sizeof w);
    snprintf(buf, cap, "Move to %s: %d step%s", w, d, d == 1 ? "" : "s");
    break;
  }
  case KI_MV_BUILDNOW: snprintf(buf, cap, "Stop moving and build"); break;
  case KI_MV_BUILD: {
    int coins = ki_build_cost(s, a, goods);
    char gw[64];
    goods_words(goods, gw, sizeof gw);
    snprintf(buf, cap, "Build in %s (makes %s): %d coins, %s", KI_TOWNS[a].name, KI_GOOD_NAMES[s->good[a]], coins, gw);
    break;
  }
  case KI_MV_DONE: snprintf(buf, cap, "End the turn"); break;
  case KI_MV_PROD: snprintf(buf, cap, "%s makes goods; you take %d %s", KI_PROVS[a].name, s->chief == turn ? 2 : 1, KI_GOOD_NAMES[s->prov_bonus[a]]); break;
  case KI_MV_COINS:
    if (s->phase == KI_PH_STEWARD) snprintf(buf, cap, "Take %d coins for the seals that are down and turn them up", ki_prov_coins(s));
    else snprintf(buf, cap, "Take %d coins instead of hiring", 5 + ki_on_board(s, turn));
    break;
  case KI_MV_BUY: snprintf(buf, cap, "Buy one %s for %d coins", KI_GOOD_NAMES[a], KI_PRICE[a]); break;
  case KI_MV_SELL: snprintf(buf, cap, "Sell one %s for %d coins", KI_GOOD_NAMES[a], KI_PRICE[a]); break;
  case KI_MV_COPY: {
    int top = ki_discard_top(s, a);
    snprintf(buf, cap, "Copy %s's %s", KI_SEAT_NAMES[a], top >= 0 ? KI_CTYPE_NAMES[KI_CARD[top].type] : "card");
    break;
  }
  case KI_MV_CARD: {
    char gw[64];
    ki_card_cost(s, a, s->surcharge, goods);
    goods_words(goods, gw, sizeof gw);
    snprintf(buf, cap, "Buy the %s (%s): pay %s", KI_CTYPE_NAMES[KI_CARD[s->market[a]].type], KI_PATRON_NAMES[KI_CARD[s->market[a]].patron], gw);
    break;
  }
  case KI_MV_HIRE: snprintf(buf, cap, "Hire a %s in %s for a rice and an iron", b ? "boat" : "porter", KI_TOWNS[a].name); break;
  default: break;
  }
}

static const char *prompt_for(const ki_state *s) {
  switch (s->phase) {
  case KI_PH_PLAY: return "{left|right} {up|down} choose a card from your hand    {ok} play it";
  case KI_PH_MOVE: return "{left|right} {up|down} choose a traveller or Start building    {ok} pick it    {back} take back";
  case KI_PH_DROP: return "{left|right} {up|down} choose a lit spot    {ok} move there    {back} take back";
  case KI_PH_BUILD: return "{left|right} {up|down} choose a lit town or End turn    {ok} build    {back} take back";
  case KI_PH_STEWARD: return "{left|right} {up|down} choose a province's seal or Take coins    {ok} choose    {back} take back";
  case KI_PH_TRADE: return "{left|right} {up|down} choose a good to buy or sell    {ok} trade    {back} take back";
  case KI_PH_ENVOY: return "{left|right} choose a discard pile to copy    {ok} copy it    {back} take back";
  case KI_PH_BUYCARD: return "{left|right} {up|down} choose a market card    {ok} buy it    {back} take back";
  case KI_PH_HIRE:
  case KI_PH_SETTLER: return "{left|right} {up|down} choose where to hire    {ok} hire    {back} take back";
  default: return "";
  }
}
static const char *phase_words(const ki_state *s, char *buf, size_t cap) {
  const char *who = KI_SEAT_NAMES[s->cur];
  switch (s->phase) {
  case KI_PH_PLAY: snprintf(buf, cap, "%s: play a card", who); break;
  case KI_PH_MOVE: snprintf(buf, cap, "%s, Builder: %d step%s left to move", who, s->mp, s->mp == 1 ? "" : "s"); break;
  case KI_PH_DROP: snprintf(buf, cap, "%s, Builder: where does it go? %d step%s left", who, s->mp, s->mp == 1 ? "" : "s"); break;
  case KI_PH_BUILD: snprintf(buf, cap, "%s, Builder: build houses", who); break;
  case KI_PH_STEWARD: snprintf(buf, cap, "%s, Steward: a province's goods, or coins", who); break;
  case KI_PH_TRADE: snprintf(buf, cap, "%s, Merchant: trade up to two kinds of goods", who); break;
  case KI_PH_ENVOY: snprintf(buf, cap, "%s, Envoy: whose card to copy?", who); break;
  case KI_PH_BUYCARD: snprintf(buf, cap, "%s, %s: buy %s", who, s->surcharge ? "Broker" : "Agent", s->buys > 1 ? "up to two cards" : "a card"); break;
  case KI_PH_HIRE: snprintf(buf, cap, "%s, Magistrate: hire a traveller?", who); break;
  case KI_PH_SETTLER: snprintf(buf, cap, "%s, Settler: hire travellers or take coins", who); break;
  default: snprintf(buf, cap, "Final count"); break;
  }
  return buf;
}

static float line_h(float size);
static float fit(char *s, size_t cap, float size, float min_size, float max_w);

/* the how-to-play card: over play (with its close prompt) and as the title page */
static void draw_help(cw_vec2 sz, bool prompt) {
  on_ground(0xf5ebd1); /* the paper card */
  cw_rect r = cw_rect_make(sz.x * 0.12f, sz.y * 0.07f, sz.x * 0.76f, sz.y * 0.86f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.4f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.96f, 0.92f, 0.82f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.35f, 0.22f, 0.12f, 1));
  cw_color ink = cw_rgba(0.14f, 0.1f, 0.07f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.02f, sz.y * 0.046f, ink, "How to play Kitamae", 1, 0);
  static const char *const LINES[] = {
    "Each turn, play one card from your hand (everyone's hand is shown) and do what it says. Builders move your porters on roads and boats on sea lanes, then build houses in towns next to them.",
    "Houses cost coins and goods. Stewards make a province's houses produce goods; Merchants trade goods for coins; Brokers and Agents buy new cards from the market.",
    "Played cards pile up: a Magistrate takes them all back into your hand. Settlers hire more travellers into Osaka or your towns.",
    "The game ends when someone builds a fifteenth house or buys the market's last card: they take 7 points and everyone else has one more turn.",
    "Every card you own scores for its patron, shown on its top band: Coin, Town, Province, Trade, Road or Craft. Spread out, make many goods and gather cards of the patrons you are strongest in.",
  };
  float y = r.y + sz.y * 0.1f;
  for (int i = 0; i < 5; i++) {
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.033f, y + sz.y * 0.016f), sz.y * 0.007f, 12, cw_rgba(0.62f, 0.18f, 0.12f, 1));
    y += wrap(r.x + sz.x * 0.05f, y, r.w - sz.x * 0.085f, sz.y * 0.029f, ink, LINES[i]) + sz.y * 0.022f;
  }
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor onto it, to read what it is.    {look} look closer", -1,
                 cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * (prompt ? 0.115f : 0.06f)), sz.y * 0.026f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.06f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

/* ── the band at the foot (the same rules as the other games: three columns that never run into each other) ── */
#define FOOT_GAP 0.02f
static void foot_box(int i, float x, float y, float w, float h) {
  float *r = &KV.foot[4 * i];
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
  char t[256];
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
static int wrap_lines(const char *src, float size, const float *avail, int nl, char lines[][320]) {
  const char *p = src;
  for (int i = 0; i < nl; i++) {
    lines[i][0] = 0;
    while (*p == ' ') p++;
    if (!*p) continue;
    char cur[200] = "";
    while (*p) {
      const char *e = p;
      while (*e && *e != ' ') e++;
      char t[200];
      snprintf(t, sizeof t, "%s%s%.*s", cur, cur[0] ? " " : "", (int)(e - p), p);
      if (measure(size, t) <= avail[i] || !cur[0]) {
        if (!cur[0] && measure(size, t) > avail[i]) break;
        snprintf(cur, sizeof cur, "%s", t);
        p = e;
        while (*p == ' ') p++;
      } else break;
    }
    if (!cur[0] && *p) {
      snprintf(cur, sizeof cur, "%s", p);
      cut_to(cur, sizeof cur, size, avail[i]);
      while (*p && *p != ' ') p++;
    }
    snprintf(lines[i], 320, "%s", cur);
  }
  while (*p == ' ') p++;
  if (!*p) return 1;
  char last[520];
  snprintf(last, sizeof last, "%s %s", lines[nl - 1], p);
  cut_to(last, sizeof last, size, avail[nl - 1]);
  size_t ln = strlen(last) < 319 ? strlen(last) : 319;
  memcpy(lines[nl - 1], last, ln), lines[nl - 1][ln] = 0;
  return 0;
}
/* the test switch KITAMAE_TEST_FOOT=<n>: words padded out to n characters (the layout check) */
static void foot_pad(char *s, size_t cap) {
  const char *e = cw_test_env("KITAMAE_TEST_FOOT");
  int n = e ? atoi(e) : 0;
  if (n <= 0) return;
  static const char *const MORE = " and on along the sea lane between Kagoshima and Nagasaki";
  size_t len = strlen(s), k = 0;
  while ((int)len < n && len + 1 < cap) s[len++] = MORE[k++ % strlen(MORE)];
  s[len] = 0;
}

static void foot_draw(const ki_state *s, int turn, const char *const *names, cw_color ink) {
  on_ground(0x1e1711); /* the bottom band */
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  const float min_size = sz.y * 0.0205f, gap = sz.x * FOOT_GAP;
  memset(KV.foot, 0, sizeof KV.foot);
  KV.foot[KI_FOOT_BOXES * 4 + 2] = sz.x, KV.foot[KI_FOOT_BOXES * 4 + 3] = sz.y;
  char line[256];
  snprintf(line, sizeof line, "Round %d", ki_round(s) > s->rounds ? s->rounds : ki_round(s));
  float lw = text(sz.x * 0.015f, sz.y * 0.88f, sz.y * 0.03f, cw_hex(0xf6e6b8ff), line, 0, 0);
  foot_box(0, sz.x * 0.015f, sz.y * 0.88f, lw, line_h(sz.y * 0.03f));
  if (s->end_by >= 0) snprintf(line, sizeof line, "last turns: %d left", s->final_left);
  else {
    int left_n = ki_deck_left(s);
    for (int k = 0; k < KI_MARKET; k++) left_n += s->market[k] >= 0;
    snprintf(line, sizeof line, "%d card%s left to buy", left_n, left_n == 1 ? "" : "s");
  }
  float lw2 = text(sz.x * 0.015f, sz.y * 0.92f, sz.y * 0.024f, s->end_by >= 0 ? cw_hex(0xffb070ff) : cw_hex(0xd8ccb0ff), line, 0, 0);
  foot_box(1, sz.x * 0.015f, sz.y * 0.92f, lw2, line_h(sz.y * 0.024f));
  float left = sz.x * 0.015f + fmaxf(lw, lw2) + gap;
  float half = fminf(sz.x * 0.5f - left, sz.x * 0.3f);
  static const float ROW_Y[3] = { 0.876f, 0.913f, 0.952f };
  float row_w[3] = { 0, 0, 0 }, row_h[3] = { 0, 0, 0 };
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y * ROW_Y[2]);
  bool over = bk_match_over(KV.g->match);
  if (over) {
    if (KV.g->over_ticks > 240) {
      float ps = sz.y * 0.032f;
      while (ps > min_size && cw_prompt_text_size(f, "{ok} play again", -1, ps).x > 2 * half) ps = fmaxf(min_size, ps * 0.96f);
      cw_vec2 b = cw_prompt_text(f, "{ok} play again", -1, at, ps, ink, CW_ALIGN_CENTER);
      row_w[2] = b.x, row_h[2] = b.y;
    }
  } else if (turn >= 0) {
    bool cpu = ki_game_is_cpu(KV.g, turn);
    phase_words(s, line, sizeof line);
    foot_pad(line, sizeof line);
    float ps = fit(line, sizeof line, sz.y * 0.027f, min_size, 2 * half);
    row_w[0] = text(sz.x * 0.5f, sz.y * ROW_Y[0], ps, rgb(KI_SEAT_TEXT_RGB[turn], 1), line, 1, sz.y * 0.002f), row_h[0] = line_h(ps);
    int tg = bk_select_target(KV.g->sel, turn);
    bk_move m = tg >= 0 ? KV.g->tmove[tg] : BK_MOVE_NONE;
    if (m != BK_MOVE_NONE) {
      ki_choice_words(s, turn, m, line, sizeof line);
      foot_pad(line, sizeof line);
      float cs = fit(line, sizeof line, sz.y * 0.027f, min_size, 2 * half);
      row_w[1] = text(sz.x * 0.5f, sz.y * ROW_Y[1], cs, cw_hex(0xf4e7c8ff), line, 1, 0), row_h[1] = line_h(cs);
    }
    if (cpu) {
      snprintf(line, sizeof line, "%s is thinking", names[turn]);
      float ts = fit(line, sizeof line, sz.y * 0.028f, min_size, 2 * half);
      row_w[2] = text(sz.x * 0.5f, sz.y * ROW_Y[2], ts, rgb(KI_SEAT_TEXT_RGB[turn], 1), line, 1, 0), row_h[2] = line_h(ts);
    } else {
      const char *pr = prompt_for(s);
      float ps2 = sz.y * 0.028f;
      while (ps2 > min_size && cw_prompt_text_size(f, pr, turn, ps2).x > 2 * half) ps2 = fmaxf(min_size, ps2 * 0.96f);
      cw_vec2 b = cw_prompt_text(f, pr, turn, at, ps2, ink, CW_ALIGN_CENTER);
      row_w[2] = b.x, row_h[2] = b.y;
    }
  }
  for (int r = 0; r < 3; r++)
    if (row_w[r] > 0) foot_box(2 + r, sz.x * 0.5f - row_w[r] * 0.5f, sz.y * ROW_Y[r], row_w[r], row_h[r]);
  if (!(KV.event[0] && KV.event_age < 6 && KV.event_seat >= 0)) return;
  char ev[256];
  snprintf(ev, sizeof ev, "%s", KV.event);
  foot_pad(ev, sizeof ev);
  KV.foot[KI_FOOT_BOXES * 4 + 1] = measure(sz.y * 0.025f, ev);
  const float right = sz.x * 0.985f, top = sz.y * 0.878f, bottom = sz.y * 0.995f;
  char lines[3][320];
  float size = sz.y * 0.025f, lh = 0, avail[3];
  int nl = 0;
  for (;;) {
    lh = line_h(size) * 1.02f;
    nl = 0;
    for (int i = 0; i < 3 && top + lh * (float)(i + 1) <= bottom; i++) {
      float y0 = top + lh * (float)i, y1 = y0 + lh, from = sz.x * 0.5f;
      for (int r = 0; r < 3; r++)
        if (row_w[r] > 0 && y0 < sz.y * ROW_Y[r] + row_h[r] && sz.y * ROW_Y[r] < y1) from = fmaxf(from, sz.x * 0.5f + row_w[r] * 0.5f);
      avail[i] = fmaxf(0, right - from - gap);
      nl++;
    }
    if (nl == 0) return;
    if (wrap_lines(ev, size, avail, nl, lines) || size <= min_size) break;
    size = fmaxf(min_size, size * 0.95f);
  }
  int used = 0;
  for (int i = 0; i < nl; i++)
    if (lines[i][0]) {
      float w = text(right, top + lh * (float)i, size, rgb(KI_SEAT_TEXT_RGB[KV.event_seat], 1), lines[i], 2, sz.y * 0.002f);
      foot_box(5 + i, right - w, top + lh * (float)i, w, line_h(size));
      used = i + 1;
    }
  KV.foot[KI_FOOT_BOXES * 4] = (float)used;
}

static void draw_results(const char *const *names) {
  on_ground(0x17130f); /* the results panel */
  const ki_state *s = ki_game_state(KV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.14f, sz.y * 0.22f, sz.x * 0.72f, sz.y * (0.2f + 0.075f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.08f, 0.07f, 0.06f, 0.94f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc8a660ff));
  int8_t o[KI_MAX_P];
  ki_standing(s, o);
  char line[96];
  snprintf(line, sizeof line, "%s wins", names[o[0]]);
  text(sz.x * 0.5f, r.y + sz.y * 0.022f, sz.y * 0.055f, rgb(KI_SEAT_TEXT_RGB[o[0]], 1), line, 1, 0);
  static const char *const COLS[8] = { "Coin", "Town", "Province", "Trade", "Road", "Craft", "bonus", "total" };
  for (int c = 0; c < 8; c++) {
    float cx = r.x + r.w * (0.3f + 0.093f * (float)c);
    if (c < KI_PATRONS) ki_hud_icon(KI_ICON_PATRON0 + c, cw_v2(cx, r.y + sz.y * 0.098f), sz.y * 0.03f, rgb(KI_PATRON_RGB[c], 1));
    text(cx, r.y + sz.y * 0.12f, sz.y * 0.022f, cw_hex(0xd8c8a8ff), COLS[c], 1, 0);
  }
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.165f + 0.075f * (float)k);
    text(r.x + r.w * 0.04f, y, sz.y * 0.036f, rgb(KI_SEAT_TEXT_RGB[p], 1), names[p], 0, 0);
    ki_breakdown b = ki_score(s, p);
    for (int c = 0; c < 8; c++) {
      int v = c < KI_PATRONS ? b.patron[c] : c == 6 ? b.bonus : b.total;
      snprintf(line, sizeof line, "%d", v);
      text(r.x + r.w * (0.3f + 0.093f * (float)c), y, sz.y * 0.036f, c == 7 ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void ki_view_hud(float dt, bool help, const char *const *names) {
  (void)dt;
  if (!KV.g->match) return;
  const ki_state *s = ki_game_state(KV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  bk_marks_draw(&KV.accents, KV.cam);
  draw_labels();
  draw_pile_names(names);
  draw_panels(names);
  draw_log();
  bk_deltas_draw(&KV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  int turn = bk_match_turn(KV.g->match);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f), cw_rgba(0.06f, 0.05f, 0.04f, 0.84f));
  foot_draw(s, turn, names, ink);
  if (bk_match_over(KV.g->match)) draw_results(names);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  HAS_GROUND = false;
}

void ki_view_help_page(cw_vec2 canvas) {
  draw_help(canvas, false);
  HAS_GROUND = false;
}
