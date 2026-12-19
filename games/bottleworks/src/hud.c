/* Bottleworks HUD and painted faces (view.h): tile faces, option plates, order and power tiles, the seat panels, price
 * tags over the market, the band at the foot, the how-to-play card and the results. Plain words for
 * players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_contrast.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "geom.h"
#include "view.h"

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
}
static float measure(float size, const char *s) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}
static float line_h(float size) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), "Ag", &st).height;
}
/* text with its top at y; align 0 left, 1 centre, 2 right; returns the width */
static float text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = col, .outline_width = outline, .outline_color = cw_rgba(0.05f, 0.06f, 0.07f, 0.9f),
                       .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float at = align == 0 ? x : align == 1 ? x - m.width * 0.5f : x - m.width;
  cw_r2d_text(f, s, cw_v2(at, y), &st);
  return m.width;
}
static void wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_text_style st = { .size = size, .color = col, .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}
/* shrink s's size until it fits w */
static float fit_size(const char *s, float size, float min, float w) {
  while (size > min && measure(size, s) > w) size *= 0.95f;
  return size;
}

/* ── icons, drawn with shapes ── */
void bw_icon(int icon, cw_vec2 c, float s, cw_color col) {
  switch (icon) {
  case BW_ICON_BOTTLE:
  { /* the 3D bottle's outline: body, rounded shoulder, neck, lip and a crown cap wider than the neck */
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.2f, c.y - s * 0.08f, s * 0.4f, s * 0.56f), s * 0.08f, 6, col);
    cw_vec2 sh[10];
    for (int i = 0; i < 5; i++) { /* the shoulder: a quarter ellipse each side, from the body in to the neck */
      float a = 1.5708f * (float)i / 4.0f, dx = 0.07f + 0.13f * cosf(a), dy = -0.06f - 0.18f * sinf(a);
      sh[i] = cw_v2(c.x - s * dx, c.y + s * dy), sh[9 - i] = cw_v2(c.x + s * dx, c.y + s * dy);
    }
    cw_r2d_polygon(sh, 10, col);
    cw_r2d_rect(cw_rect_make(c.x - s * 0.07f, c.y - s * 0.4f, s * 0.14f, s * 0.18f), col);  /* the neck */
    cw_r2d_rect(cw_rect_make(c.x - s * 0.105f, c.y - s * 0.49f, s * 0.21f, s * 0.1f), col); /* the cap */
    break;
  }
  case BW_ICON_CRATE:
    cw_r2d_rect_lines(cw_rect_make(c.x - s * 0.4f, c.y - s * 0.4f, s * 0.8f, s * 0.8f), s * 0.11f, col);
    cw_r2d_line(cw_v2(c.x - s * 0.36f, c.y - s * 0.36f), cw_v2(c.x + s * 0.36f, c.y + s * 0.36f), s * 0.1f, col);
    cw_r2d_line(cw_v2(c.x + s * 0.36f, c.y - s * 0.36f), cw_v2(c.x - s * 0.36f, c.y + s * 0.36f), s * 0.1f, col);
    break;
  case BW_ICON_BOLT:
    cw_r2d_polygon((cw_vec2[]){ { c.x + s * 0.1f, c.y - s * 0.5f }, { c.x - s * 0.3f, c.y + s * 0.08f }, { c.x - s * 0.02f, c.y + s * 0.08f } }, 3, col);
    cw_r2d_polygon((cw_vec2[]){ { c.x + s * 0.02f, c.y - s * 0.08f }, { c.x + s * 0.3f, c.y - s * 0.08f }, { c.x - s * 0.1f, c.y + s * 0.5f } }, 3, col);
    cw_r2d_rect(cw_rect_make(c.x - s * 0.12f, c.y - s * 0.1f, s * 0.26f, s * 0.2f), col);
    break;
  case BW_ICON_CREW:
    cw_r2d_circle(cw_v2(c.x, c.y - s * 0.25f), s * 0.2f, 14, col);
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.3f, c.y + s * 0.0f, s * 0.6f, s * 0.48f), s * 0.2f, 6, col);
    break;
  default: /* a coin */
    cw_r2d_circle(c, s * 0.45f, 18, cw_hex(0xe8b43aff));
    cw_r2d_circle_lines(c, s * 0.34f, s * 0.06f, 18, cw_hex(0xa8741aff));
    break;
  }
}

/* ── faces ── */
static const char *const KIND_TITLE[BW_KINDS] = { "Racks", "Bottlers", "Robot arms", "Crew bots", "Desks", "Savers" };

/* a tile's numbers: icon and value, up to three groups */
typedef struct stat { int icon; int value; bool sign; } stat;
static int tile_stats(const bw_tile_def *d, stat *out) {
  int n = 0;
  switch (d->kind) {
  case BW_RACK: out[n++] = (stat){ BW_ICON_CRATE, d->store, true }; break;
  case BW_BOTTLER:
    out[n++] = (stat){ BW_ICON_BOTTLE, d->bottle, true };
    out[n++] = (stat){ BW_ICON_BOLT, d->power, false };
    out[n++] = (stat){ BW_ICON_CREW, d->crew, false };
    break;
  case BW_ARM: out[n++] = (stat){ BW_ICON_BOTTLE, d->bottle, true }, out[n++] = (stat){ BW_ICON_BOLT, d->power, false }; break;
  case BW_CREWBOT: out[n++] = (stat){ BW_ICON_CREW, -d->crew, true }, out[n++] = (stat){ BW_ICON_BOLT, d->power, false }; break;
  case BW_DESK:
    out[n++] = (stat){ BW_ICON_CREW, -d->crew, true };
    out[n++] = (stat){ BW_ICON_BOTTLE, d->bottle, true };
    if (d->power) out[n++] = (stat){ BW_ICON_BOLT, d->power, false };
    break;
  default: out[n++] = (stat){ BW_ICON_BOLT, -d->power, true }; break;
  }
  return n;
}

static void paint_tile(int t, float w, float h) {
  const bw_tile_def *d = &BW_TILE[t];
  cw_r2d_rect(cw_rect_make(0, 0, w, h), rgb(bw_mix(BW_KIND_RGB[d->kind], 0xf4efe4, 0.25f), 1));
  /* the numbers band: dark ink on a light face */
  float by = h * 0.52f;
  cw_r2d_rect(cw_rect_make(0, by, w, h - by), cw_hex(0xf6f1e6ff));
  cw_r2d_rect(cw_rect_make(0, by - h * 0.02f, w, h * 0.02f), rgb(bw_shade(BW_KIND_RGB[d->kind], 0.6f), 1));
  /* the main number big on the left, the others (power drawn, crew needed) smaller on the right */
  stat st[3];
  int n = tile_stats(d, st);
  char num[8];
  float cy = by + (h - by) * 0.5f, size = h * 0.42f;
  snprintf(num, sizeof num, st[0].sign ? "%+d" : "%d", st[0].value);
  float iw = size * 0.72f, left = n > 1 ? w * 0.56f : w, total = iw + measure(size, num) + size * 0.04f;
  float x0 = (left - total) * 0.5f;
  bw_icon(st[0].icon, cw_v2(x0 + iw * 0.5f, cy), iw, cw_hex(0x24282eff));
  text(x0 + iw + size * 0.04f, cy - size * 0.62f, size, cw_hex(0x15181cff), num, 0, 0);
  if (n > 1) cw_r2d_rect(cw_rect_make(w * 0.565f, by + h * 0.05f, w * 0.012f, h - by - h * 0.1f), cw_hex(0xc8c0b0ff));
  for (int i = 1; i < n; i++) {
    float s2 = h * (n == 2 ? 0.34f : 0.29f), y = n == 2 ? cy : by + (h - by) * (i == 1 ? 0.27f : 0.75f);
    snprintf(num, sizeof num, st[i].sign ? "%+d" : "%d", st[i].value);
    float i2 = s2 * 0.75f, t2 = i2 + measure(s2, num) + s2 * 0.06f, x2 = w * 0.58f + (w * 0.42f - t2) * 0.5f;
    bw_icon(st[i].icon, cw_v2(x2 + i2 * 0.5f, y), i2, cw_hex(0x3a3f46ff));
    text(x2 + i2 + s2 * 0.06f, y - s2 * 0.62f, s2, cw_hex(0x24282eff), num, 0, 0);
  }
  if (d->flags & BW_TF_SPARE) cw_r2d_circle(cw_v2(w * 0.92f, h * 0.08f), h * 0.04f, 10, cw_hex(0xffffffff));
}

void bw_paint_face(int face, cw_vec2 px) {
  float w = px.x, h = px.y;
  if (face >= 0 && face < BW_NTILE) { paint_tile(face, w, h); return; }
  if (face >= BW_FACE_OPT0 && face < BW_FACE_OPT0 + LY_OPTS) {
    int i = face - BW_FACE_OPT0;
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x262b33ff));
    cw_r2d_round_rect_lines(cw_rect_make(h * 0.06f, h * 0.06f, w - h * 0.12f, h * 0.88f), h * 0.08f, h * 0.04f, 6, cw_hex(0xf2c230ff));
    const char *lab = BV.opt_label[i], *sub = BV.opt_sub[i];
    float ls = fit_size(lab, h * 0.44f, h * 0.2f, w * 0.88f);
    float ss = fit_size(sub, h * 0.27f, h * 0.15f, w * 0.88f);
    if (sub[0]) {
      text(w * 0.5f, h * 0.08f, ls, cw_hex(0xfff6dcff), lab, 1, 0);
      text(w * 0.5f, h * 0.56f, ss, cw_hex(0xd4dce4ff), sub, 1, 0);
    } else
      text(w * 0.5f, h * 0.5f - ls * 0.6f, ls, cw_hex(0xfff6dcff), lab, 1, 0);
    return;
  }
  if (face > BW_FACE_ORD0 && face <= BW_FACE_ORD0 + BW_ORDER_TILES) {
    int n = face - BW_FACE_ORD0;
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf4ecd8ff));
    cw_r2d_circle_lines(cw_v2(w * 0.5f, h * 0.5f), h * 0.44f, h * 0.04f, 40, cw_hex(0x3a3f46ff));
    char num[8];
    snprintf(num, sizeof num, "%d", n);
    text(w * 0.5f, h * 0.1f, h * 0.5f, cw_hex(0x15181cff), num, 1, 0);
    int dsc = bw_discount(n);
    if (dsc) {
      snprintf(num, sizeof num, "-%d", dsc);
      float tw = measure(h * 0.24f, num);
      bw_icon(BW_ICON_COIN, cw_v2(w * 0.5f - tw * 0.5f - h * 0.08f, h * 0.76f), h * 0.2f, CW_WHITE);
      text(w * 0.5f + h * 0.05f, h * 0.63f, h * 0.24f, cw_hex(0x8a3a14ff), num, 1, 0);
    }
    return;
  }
  if (face >= BW_FACE_PW0 && face < BW_FACE_PW0 + 3) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf2d24aff));
    char num[8];
    snprintf(num, sizeof num, "+%d", face - BW_FACE_PW0);
    bw_icon(BW_ICON_BOLT, cw_v2(w * 0.3f, h * 0.5f), h * 0.6f, cw_hex(0x24282eff));
    text(w * 0.68f, h * 0.18f, h * 0.55f, cw_hex(0x15181cff), num, 1, 0);
    return;
  }
  if (face == BW_FACE_GAUGE) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x1c2026ff));
    for (int i = 1; i <= 11; i++) {
      char num[8];
      snprintf(num, sizeof num, "%d", i);
      float x = w * (0.25f + 0.55f * (float)(i - 1)) / 6.0f;
      text(x, h * 0.12f, h * 0.7f, cw_hex(0xf2d24aff), num, 1, 0);
    }
    return;
  }
  if (face == BW_FACE_TILEBACK || face == BW_FACE_ORDBACK || face == BW_FACE_PWBACK) {
    cw_r2d_rect(cw_rect_make(0, 0, w, h), face == BW_FACE_PWBACK ? cw_hex(0x5a5030ff) : cw_hex(0x3a3f46ff));
    bw_icon(face == BW_FACE_PWBACK ? BW_ICON_BOLT : BW_ICON_BOTTLE, cw_v2(w * 0.5f, h * 0.5f), h * 0.5f, cw_hex(0x8a949cff));
    return;
  }
  if (face == BW_FACE_TILEBACK + 3) { /* a paid bay: striped, with its price */
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2a2f36ff));
    for (int i = -4; i < 8; i++)
      cw_r2d_polygon((cw_vec2[]){ { (float)i * w * 0.2f, 0 }, { (float)i * w * 0.2f + w * 0.1f, 0 }, { (float)i * w * 0.2f + w * 0.1f + h, h }, { (float)i * w * 0.2f + h, h } }, 4,
                     cw_hex(0xe0b02a55));
    cw_r2d_round_rect(cw_rect_make(w * 0.12f, h * 0.28f, w * 0.76f, h * 0.44f), h * 0.08f, 6, cw_hex(0xf6f1e6ff));
    bw_icon(BW_ICON_COIN, cw_v2(w * 0.3f, h * 0.5f), h * 0.3f, CW_WHITE);
    text(w * 0.62f, h * 0.31f, h * 0.36f, cw_hex(0x15181cff), "10", 1, 0);
    return;
  }
  if (face >= BW_FACE_COLUMN0 && face < BW_FACE_COLUMN0 + BW_KINDS) {
    int k = face - BW_FACE_COLUMN0;
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf6f1e6ff));
    cw_r2d_rect(cw_rect_make(0, 0, h * 0.18f, h), rgb(BW_KIND_RGB[k], 1));
    float s = fit_size(KIND_TITLE[k], h * 0.62f, h * 0.3f, w * 0.84f);
    text(w * 0.54f, h * 0.5f - s * 0.62f, s, cw_hex(0x15181cff), KIND_TITLE[k], 1, 0);
    return;
  }
}

/* ── words ── */
void bw_option_words(const bw_state *s, bk_move m, char *lab, size_t lc, char *sub, size_t sc) {
  int k = bw_mv_kind(m), a = bw_mv_a(m), c = s->cur;
  sub[0] = 0;
  switch (k) {
  case BW_MV_BID:
    snprintf(lab, lc, "Bid %d", a);
    snprintf(sub, sc, "crew");
    break;
  case BW_MV_PASS: snprintf(lab, lc, "Drop out"); break;
  case BW_MV_PLEDGE:
    snprintf(lab, lc, a ? "Leave %d" : "Take it", a);
    snprintf(sub, sc, a ? "crew on it" : "for nothing");
    break;
  case BW_MV_ENOUGH: snprintf(lab, lc, "No more"); break;
  case BW_MV_KEEP: snprintf(lab, lc, "Keep it"); snprintf(sub, sc, "for later"); break;
  case BW_MV_DONE: snprintf(lab, lc, "Done"); snprintf(sub, sc, "building"); break;
  case BW_MV_HIRE:
    if (a == 0) snprintf(lab, lc, "No temps");
    else {
      snprintf(lab, lc, "Hire %d", a);
      snprintf(sub, sc, "for %d", a * bw_temp_price(s, c));
    }
    break;
  case BW_MV_RUN: {
    const bw_plan *pl = &s->p[c].plan[a];
    snprintf(lab, lc, "Pay %d", pl->pay * bw_pay_mult(s->round));
    snprintf(sub, sc, "%d crew free", bw_total_crew(s, c) - pl->crew);
    break;
  }
  default: snprintf(lab, lc, "?"); break;
  }
}

static const char *seat_name(int p) { return p >= 0 && p < BW_MAX_P ? BW_SEAT_NAMES[p] : "?"; }

void bw_event_words(const bw_state *s, char *buf, size_t cap) {
  int k = s->last_kind, p = s->last_seat, a = s->last_a, b = s->last_b;
  const char *who = seat_name(p);
  switch (k) {
  case BW_MV_PICK: snprintf(buf, cap, "%s put order tile %d up for bids", who, b); break;
  case BW_MV_BID: snprintf(buf, cap, "%s bids %d crew for order tile %d", who, a, b); break;
  case BW_MV_PASS: snprintf(buf, cap, "%s drops out", who); break;
  case BW_MV_PLEDGE: snprintf(buf, cap, a ? "%s takes order tile %d and leaves %d crew on it" : "%s takes order tile %d", who, b, a); break;
  case BW_MV_COLUMN: snprintf(buf, cap, "%s brings a %s to market", who, bw_kind_name(BW_TILE[b].kind)); break;
  case BW_MV_ENOUGH: snprintf(buf, cap, "%s adds no more", who); break;
  case BW_MV_BUY: snprintf(buf, cap, "%s buys a %s", who, bw_kind_name(BW_TILE[b].kind)); break;
  case BW_MV_PLACE:
    snprintf(buf, cap, "%s sets the %s on its floor", who, bw_kind_name(BW_TILE[b].kind));
    break;
  case BW_MV_KEEP: snprintf(buf, cap, "%s keeps the %s for later", who, bw_kind_name(BW_TILE[b].kind)); break;
  case BW_MV_SETKEPT: snprintf(buf, cap, "%s takes out its kept %s", who, bw_kind_name(BW_TILE[b].kind)); break;
  case BW_MV_TEAR: snprintf(buf, cap, "%s tears down a %s", who, bw_kind_name(BW_TILE[b].kind)); break;
  case BW_MV_DONE: snprintf(buf, cap, "%s is done building", who); break;
  case BW_MV_HIRE: snprintf(buf, cap, a ? "%s hires %d temp%s" : "%s hires no temps", who, a, a == 1 ? "" : "s"); break;
  case BW_MV_RUN: snprintf(buf, cap, "%s starts its shift: pays %d at this price", who, b * bw_pay_mult(s->round)); break;
  default: buf[0] = 0; break;
  }
}

static void phase_words(const bw_state *s, char *buf, size_t cap) {
  const char *who = seat_name(s->cur);
  switch (s->phase) {
  case BW_PH_PICK: snprintf(buf, cap, "%s picks an order tile to auction", who); break;
  case BW_PH_BID:
    if (s->auc_high < 0) snprintf(buf, cap, "%s opens the bidding for order tile %d", who, s->drawn[s->auc_slot]);
    else snprintf(buf, cap, "%s: raise %s's bid of %d crew for tile %d, or drop out", who, seat_name(s->auc_leader), s->auc_high, s->drawn[s->auc_slot]);
    break;
  case BW_PH_PLEDGE: snprintf(buf, cap, "%s gets the last order tile, %d", who, s->p[s->cur].tile); break;
  case BW_PH_MARKET: snprintf(buf, cap, "%s brings %d more tile%s to market", who, s->picks_left, s->picks_left == 1 ? "" : "s"); break;
  case BW_PH_EXTRA: snprintf(buf, cap, "%s may bring up to %d more", who, s->extra_left); break;
  case BW_PH_BUILD: snprintf(buf, cap, "%s builds: %d free crew, %d cash", who, bw_free_crew(s, s->cur), s->p[s->cur].cash); break;
  case BW_PH_PLACE: snprintf(buf, cap, "%s: where does the %s go?", who, bw_kind_name(BW_TILE[s->to_place].kind)); break;
  case BW_PH_HIRE: snprintf(buf, cap, "%s: temps for next round, %d each", who, bw_temp_price(s, s->cur)); break;
  case BW_PH_RUN: snprintf(buf, cap, "%s chooses what runs this shift", who); break;
  default: snprintf(buf, cap, "Final count"); break;
  }
}

/* what a confirm on the cursor's choice would do */
void bw_choice_words(const bw_state *s, int seat, bk_move m, char *buf, size_t cap) {
  int k = bw_mv_kind(m), a = bw_mv_a(m), pr = s->price;
  int now = bw_best_pay(s, seat, pr) * bw_pay_mult(s->round);
  switch (k) {
  case BW_MV_PICK: {
    int t = s->drawn[a], d = bw_discount(t);
    if (d) snprintf(buf, cap, "Auction order tile %d: %s, %d off every buy", t, t <= 3 ? "early" : "later in line", d);
    else snprintf(buf, cap, "Auction order tile %d: early in line, no discount", t);
    break;
  }
  case BW_MV_COLUMN: {
    int t = bw_column_top(s, a);
    snprintf(buf, cap, "Bring the cheapest %s (%d) to market", bw_kind_name(a), BW_TILE[t].cost);
    break;
  }
  case BW_MV_BUY: {
    int t = s->market[a];
    int then = bw_best_pay_with(s, seat, t, pr) * bw_pay_mult(s->round);
    snprintf(buf, cap, "Buy this %s for %d: pay %d becomes %d", bw_kind_name(BW_TILE[t].kind), bw_price(s, seat, t), now, then);
    break;
  }
  case BW_MV_PLACE:
    if (a >= BW_PAID_BAY && a < BW_FLOOR && !(s->p[seat].opened & (1 << (a - BW_PAID_BAY)))) snprintf(buf, cap, "Open this bay for 10 and set it here");
    else snprintf(buf, cap, "Set it in this bay");
    break;
  case BW_MV_SETKEPT: snprintf(buf, cap, "Set the kept %s in an empty bay (no crew needed)", bw_kind_name(BW_TILE[(int)s->p[seat].kept[a]].kind)); break;
  case BW_MV_TEAR: {
    int then = bw_best_pay_without(s, seat, a, pr) * bw_pay_mult(s->round);
    snprintf(buf, cap, "Tear down this %s for good: pay %d becomes %d", bw_kind_name(BW_TILE[(int)s->p[seat].bay[a]].kind), now, then);
    break;
  }
  case BW_MV_BID: snprintf(buf, cap, "Put %d crew on order tile %d (they sit out the market and building)", a, s->drawn[s->auc_slot]); break;
  case BW_MV_PASS: snprintf(buf, cap, "Drop out of this auction"); break;
  case BW_MV_PLEDGE: snprintf(buf, cap, a ? "Leave %d crew on the tile: fewer tiles to bring to market" : "Take the last tile for nothing", a); break;
  case BW_MV_ENOUGH: snprintf(buf, cap, "Bring no more tiles to market"); break;
  case BW_MV_KEEP: snprintf(buf, cap, "Keep it beside the works and set it in a later round"); break;
  case BW_MV_DONE: snprintf(buf, cap, "Stop building this round"); break;
  case BW_MV_HIRE: snprintf(buf, cap, a ? "Hire %d temp%s for %d: extra crew until the end of next round's building" : "Hire no temps", a, a == 1 ? "" : "s", a * bw_temp_price(s, seat)); break;
  case BW_MV_RUN: {
    const bw_plan *pl = &s->p[seat].plan[a];
    snprintf(buf, cap, "Run %d batches with %d crew in: pay %d now, %d free next round", pl->bottle < pl->store ? pl->bottle : pl->store, pl->crew,
             pl->pay * bw_pay_mult(s->round), bw_total_crew(s, seat) - pl->crew);
    break;
  }
  default: buf[0] = 0; break;
  }
}

static const char *prompt_for(const bw_state *s) {
  switch (s->phase) {
  case BW_PH_PLACE:
  case BW_PH_BUILD:
  case BW_PH_MARKET:
  case BW_PH_BID: return "{left|right} choose   {ok} confirm   {back} take back";
  default: return "{left|right} choose   {ok} confirm";
  }
}

/* ── the seat panels across the top ── */
static cw_vec2 CANVAS = { 1920, 1080 }; /* the canvas as the last HUD pass saw it (deltas are placed outside a pass) */
/* four fill the width; fewer grow (bk_seat_areas) down toward the price tags, their words with them (they size from
 * the panel's height) */
cw_rect bw_hud_panel_rect(int seat, int players) {
  cw_vec2 sz = CANVAS;
  float gap = sz.x * 0.008f, w = (sz.x * 0.976f - gap * 3) / 4;
  bk_seat_layout L = { .space = { sz.x * 0.012f, sz.y * 0.008f, sz.x * 0.976f, sz.y * 0.17f }, .w = w, .h = sz.y * 0.142f, .gap = gap,
                       .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 0 };
  bk_seat_area a[BW_MAX_P];
  if (players < 1 || players > BW_MAX_P || seat < 0 || seat >= players || bk_seat_areas(&L, players, a) <= 0)
    return cw_rect_make(0, sz.y * 0.008f, w, sz.y * 0.142f);
  return cw_rect_make(a[seat].r.x, a[seat].r.y, a[seat].r.w, a[seat].r.h);
}
cw_vec2 bw_hud_panel_point(int seat) {
  const bw_state *s = bw_game_state(BV.g);
  cw_rect r = bw_hud_panel_rect(seat, s->players);
  /* under the panel: the number (drawn CANVAS.y * 0.04 high, bk_deltas_draw below) rises CANVAS.y * rise over its life
   * and its top stays clear of the panel's foot all the way */
  float size = CANVAS.y * 0.04f, rise = CANVAS.y * BV.deltas.rise;
  return cw_v2(r.x + r.w * 0.8f, r.y + r.h + 0.08f * size + 0.65f * size + rise);
}

/* the seat-area check (tests/seat-shots.mjs): the share of the screen the works cover, the smallest works scale, and
 * the share the seat panels along the top cover */
static float seat_cover, seat_scale, seat_hud_cover;
static void seat_cover_measure(const bw_state *s, cw_vec2 sz) {
  static bool registered;
  if (!registered) {
    cw_debug_f32("bk.seat_cover", &seat_cover);
    cw_debug_f32("bk.seat_scale", &seat_scale);
    cw_debug_f32("bk.seat_hud_cover", &seat_hud_cover);
    registered = true;
  }
  seat_cover = seat_hud_cover = 0, seat_scale = 9;
  for (int p = 0; p < s->players; p++) {
    float k = ly_works_s(s->players, p), x0 = ly_works_x(s->players, p), x1 = x0 + LY_WORKS_W * k, z0 = LY_WORKS_Z0, z1 = z0 + LY_WORKS_D * k;
    cw_vec2 q[4] = { bw_view_screen((t3_vec3){ x0, LY_TOP, z0 }), bw_view_screen((t3_vec3){ x1, LY_TOP, z0 }), bw_view_screen((t3_vec3){ x1, LY_TOP, z1 }), bw_view_screen((t3_vec3){ x0, LY_TOP, z1 }) };
    float a2 = 0;
    for (int i = 0; i < 4; i++) a2 += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
    seat_cover += fabsf(a2) * 0.5f / (sz.x * sz.y);
    cw_rect r = bw_hud_panel_rect(p, s->players);
    seat_hud_cover += r.w * r.h / (sz.x * sz.y);
    seat_scale = fminf(seat_scale, k);
  }
}

static void draw_panels(const char *const *names) {
  const bw_state *s = bw_game_state(BV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  seat_cover_measure(s, sz);
  int turn = bk_match_turn(BV.g->match);
  const float small = sz.y * 0.0215f;
  char line[96];
  for (int p = 0; p < s->players; p++) {
    cw_rect r = bw_hud_panel_rect(p, s->players);
    float u = r.h;
    bool now = p == turn && !bk_match_over(BV.g->match);
    const bw_player *q = &s->p[p];
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.09f, 0.1f, 0.12f, now ? 0.93f : 0.82f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.025f, 6, rgb(BW_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.05f, r.y + u * 0.1f, u * 0.04f, u * 0.8f), rgb(BW_SEAT_RGB[p], 1));
    const bk_seat *st = &BV.g->seat[p];
    snprintf(line, sizeof line, "%s%s", names[p], st->kind == BK_SEAT_CPU ? (st->level == 0 ? "  Easy" : st->level == 1 ? "  Normal" : "  Hard") : "");
    /* the panel is see-through over the lit floor: the seat colour made readable on the ground that shows through */
    text(r.x + u * 0.15f, r.y + u * 0.05f, u * 0.17f, bk_readable(rgb(BW_SEAT_RGB[p], 1), cw_hex(0x2c383bff)), line, 0, u * 0.01f);
    /* cash, big, with its coin */
    snprintf(line, sizeof line, "%d", bk_counter_value(&BV.cash[p]));
    float cwid = text(r.x + r.w - u * 0.08f, r.y - u * 0.01f, u * 0.3f, cw_hex(0xfff2c8ff), line, 2, 0);
    bw_icon(BW_ICON_COIN, cw_v2(r.x + r.w - u * 0.08f - cwid - u * 0.13f, r.y + u * 0.17f), u * 0.22f, CW_WHITE);
    /* the meters: bottle, store, power and what the shift pays at today's price */
    /* what runs this shift once the seat has chosen; until then the best its floor can do */
    int b, stv, pw;
    bool chosen = s->phase == BW_PH_POWER || s->phase == BW_PH_OVER;
    for (int i = 0; s->phase == BW_PH_RUN && i < s->oi; i++) chosen = chosen || s->order[i] == p;
    if (chosen) bw_meters(s, p, q->run_mask, &b, &stv, &pw, NULL);
    else {
      bw_plan pl[BW_PLAN_MAX];
      int np = bw_plans(s, p, s->price, pl, BW_PLAN_MAX);
      b = pl[np - 1].bottle, stv = pl[np - 1].store, pw = pl[np - 1].power;
    }
    int pay = (10 * (b < stv ? b : stv) - pw * s->price) * bw_pay_mult(s->round);
    float y = r.y + u * 0.36f, x = r.x + u * 0.16f, isz = u * 0.2f, nsz = u * 0.2f;
    const int icons[3] = { BW_ICON_BOTTLE, BW_ICON_CRATE, BW_ICON_BOLT };
    const int vals[3] = { b, stv, pw };
    for (int i = 0; i < 3; i++) {
      bw_icon(icons[i], cw_v2(x + isz * 0.5f, y + nsz * 0.55f), isz, cw_hex(0xd8dee4ff));
      snprintf(line, sizeof line, "%d", vals[i]);
      bool low = (i == 0 && b < stv) || (i == 1 && stv < b);
      x += isz * 1.05f + text(x + isz * 1.05f, y, nsz, low ? cw_hex(0xffb070ff) : CW_WHITE, line, 0, 0) + u * 0.14f;
    }
    snprintf(line, sizeof line, "pays %d", pay);
    text(r.x + r.w - u * 0.08f, y + u * 0.02f, small, pay >= 0 ? cw_hex(0xb8f0b0ff) : cw_hex(0xffa090ff), line, 2, 0);
    /* crew and the order tile */
    y = r.y + u * 0.7f;
    bw_icon(BW_ICON_CREW, cw_v2(r.x + u * 0.25f, y + small * 0.6f), small * 1.1f, rgb(BW_SEAT_RGB[p], 1));
    snprintf(line, sizeof line, "%d free of %d%s", bw_free_crew(s, p), bw_total_crew(s, p), q->temps ? (q->temps == 1 ? " (1 temp)" : " (2 temps)") : "");
    text(r.x + u * 0.36f, y, small, CW_WHITE, line, 0, 0);
    int tile = q->tile ? q->tile : q->old_tile;
    if (tile) {
      snprintf(line, sizeof line, bw_discount(tile) ? "tile %d, %d off" : "tile %d", tile, bw_discount(tile));
      text(r.x + r.w - u * 0.08f, y, small, cw_hex(0xd8dee4ff), line, 2, 0);
    }
  }
}

/* price tags over the market tiles and the supply columns' tops, for the seat to move */
static void draw_tags(void) {
  const bw_state *s = bw_game_state(BV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int seat = s->cur >= 0 && s->cur < s->players ? s->cur : 0;
  float size = sz.y * 0.024f;
  char num[8];
  for (int i = 0; i < s->nmarket + BW_KINDS; i++) {
    int t;
    t3_vec3 at;
    if (i < s->nmarket) t = s->market[i], at = ly_market(i);
    else {
      t = bw_column_top(s, i - s->nmarket);
      if (t < 0) continue;
      at = ly_column(i - s->nmarket);
      at.y += 0.062f * (float)bw_column_count(s, i - s->nmarket);
    }
    int price = i < s->nmarket && (s->phase == BW_PH_BUILD || s->phase == BW_PH_PLACE) ? bw_price(s, seat, t) : BW_TILE[t].cost;
    cw_vec2 c = bw_view_screen((t3_vec3){ at.x - 0.42f, at.y + 0.05f, at.z - 0.55f });
    snprintf(num, sizeof num, "%d", price);
    float w = measure(size, num) + size * 1.25f;
    cw_r2d_round_rect(cw_rect_make(c.x - size * 0.6f, c.y - size * 0.62f, w, size * 1.24f), size * 0.5f, 8, cw_rgba(0.98f, 0.96f, 0.9f, 0.96f));
    bw_icon(BW_ICON_COIN, cw_v2(c.x, c.y), size * 0.9f, CW_WHITE);
    text(c.x + size * 0.5f, c.y - size * 0.6f, size, cw_hex(0x15181cff), num, 0, 0);
  }
}

/* a tile in full words (the tooltip, tips.c) */
void bw_tile_lines(const bw_tile_def *d, char lines[4][96]) {
  for (int i = 0; i < 4; i++) lines[i][0] = 0;
  switch (d->kind) {
  case BW_RACK: snprintf(lines[0], 96, "Stores %d crate%s of bottled soda", d->store, d->store == 1 ? "" : "s"); snprintf(lines[1], 96, "No crew, no power"); break;
  case BW_BOTTLER:
    snprintf(lines[0], 96, "Bottles %d batch%s a shift", d->bottle, d->bottle == 1 ? "" : "es");
    snprintf(lines[1], 96, "Draws %d power, needs %d crew", d->power, d->crew);
    break;
  case BW_ARM:
    snprintf(lines[0], 96, "Bottles %d more batch%s", d->bottle, d->bottle == 1 ? "" : "es");
    snprintf(lines[1], 96, "Draws %d power; one robot per running bottler", d->power);
    break;
  case BW_CREWBOT:
    snprintf(lines[0], 96, "Does the work of %d crew", d->crew);
    snprintf(lines[1], 96, "Draws %d power; one robot per running bottler", d->power);
    break;
  case BW_DESK:
    snprintf(lines[0], 96, "Needs %d fewer crew, bottles %d more batch%s", d->crew, d->bottle, d->bottle == 1 ? "" : "es");
    snprintf(lines[1], 96, "Draws %d power; goes in the desk bay", d->power);
    break;
  default: snprintf(lines[0], 96, "Saves %d power every shift", d->power); snprintf(lines[1], 96, "Goes in the saver bay"); break;
  }
}

/* ── the band at the foot: the round, whose turn, the choice and the prompt, the last event ── */
static void draw_foot(const char *const *names) {
  const bw_state *s = bw_game_state(BV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f), cw_rgba(0.06f, 0.07f, 0.08f, 0.84f));
  const float min_size = sz.y * 0.0205f;
  char line[256];
  snprintf(line, sizeof line, "Round %d of %d%s", s->round, BW_ROUNDS, s->round == BW_ROUNDS ? ": pay doubles" : "");
  text(sz.x * 0.015f, sz.y * 0.885f, sz.y * 0.03f, cw_hex(0xfff2c8ff), line, 0, 0);
  snprintf(line, sizeof line, "Power price %d", s->price);
  bw_icon(BW_ICON_BOLT, cw_v2(sz.x * 0.015f + sz.y * 0.012f, sz.y * 0.94f), sz.y * 0.026f, cw_hex(0xf2d24aff));
  text(sz.x * 0.015f + sz.y * 0.03f, sz.y * 0.927f, sz.y * 0.025f, cw_hex(0xd8dee4ff), line, 0, 0);
  float half = sz.x * 0.25f;
  int turn = bk_match_turn(BV.g->match);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  if (bk_match_over(BV.g->match)) {
    if (BV.g->over_ticks > 240) cw_prompt_text(f, "{ok} play again", -1, cw_v2(sz.x * 0.5f, sz.y * 0.95f), sz.y * 0.03f, ink, CW_ALIGN_CENTER);
  } else if (turn >= 0) {
    phase_words(s, line, sizeof line);
    float ps = fit_size(line, sz.y * 0.028f, min_size, 2 * half);
    text(sz.x * 0.5f, sz.y * 0.876f, ps, bk_readable(rgb(BW_SEAT_RGB[turn], 1), cw_hex(0x2c383bff)), line, 1, sz.y * 0.002f);
    int tg = bk_select_target(BV.g->sel, turn);
    bk_move m = tg >= 0 ? BV.g->tmove[tg] : BK_MOVE_NONE;
    if (m != BK_MOVE_NONE) {
      bw_choice_words(s, turn, m, line, sizeof line);
      float cs = fit_size(line, sz.y * 0.026f, min_size, 2 * half);
      text(sz.x * 0.5f, sz.y * 0.913f, cs, cw_hex(0xf0f2e8ff), line, 1, 0);
    }
    if (bw_game_is_cpu(BV.g, turn)) {
      snprintf(line, sizeof line, "%s is thinking", names[turn]);
      text(sz.x * 0.5f, sz.y * 0.952f, sz.y * 0.026f, bk_readable(rgb(BW_SEAT_RGB[turn], 1), cw_hex(0x2c383bff)), line, 1, 0);
    } else {
      const char *pr = prompt_for(s);
      float ps2 = sz.y * 0.027f;
      while (ps2 > min_size && cw_prompt_text_size(f, pr, turn, ps2).x > 2 * half) ps2 = fmaxf(min_size, ps2 * 0.96f);
      cw_prompt_text(f, pr, turn, cw_v2(sz.x * 0.5f, sz.y * 0.952f), ps2, ink, CW_ALIGN_CENTER);
    }
  }
  if (BV.event[0] && BV.event_age < 7 && BV.event_seat >= 0) {
    float es = fit_size(BV.event, sz.y * 0.025f, min_size, sz.x * 0.2f);
    if (measure(es, BV.event) <= sz.x * 0.2f) text(sz.x * 0.985f, sz.y * 0.9f, es, rgb(BW_SEAT_RGB[BV.event_seat], 1), BV.event, 2, sz.y * 0.002f);
    else wrap(sz.x * 0.775f, sz.y * 0.88f, sz.x * 0.21f, min_size, bk_readable(rgb(BW_SEAT_RGB[BV.event_seat], 1), cw_hex(0x232d2dff)), BV.event);
  }
}

static void draw_help(cw_vec2 sz, bool prompt) {
  cw_rect r = cw_rect_make(sz.x * 0.12f, sz.y * 0.07f, sz.x * 0.76f, sz.y * 0.86f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.45f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.96f, 0.94f, 0.88f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.18f, 0.6f, 0.58f, 1));
  cw_color ink = cw_rgba(0.1f, 0.11f, 0.13f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.022f, sz.y * 0.048f, ink, "How to play Bottleworks", 1, 0);
  static const char *const LINES[] = {
    "Five rounds. The most cash at the end wins. Each shift pays 10 for every batch your works can both bottle and store, less its power times the power price. Round 5 pays double.",
    "1. Order: bid free crew for the order tiles. Low numbers act first; 4 and up take cash off every buy.",
    "2. Market: in order, bring one tile to market for each free crew: the cheapest of any column.",
    "3. Build: each free crew buys one market tile for a bay, or tears one down. Kept tiles go in for free. Then hire temps for next round.",
    /* keys-ok: "Shift" is the round's phase (a work shift), no key */
    "4. Shift: pick which machines run. Bottlers need crew; robots run beside a bottler; one crew always stays free. Then the power price rises.",
    "Keep bottling and storing even, and watch the power you draw.",
  };
  float y = r.y + sz.y * 0.1f;
  for (int i = 0; i < 6; i++) {
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.032f, y + sz.y * 0.016f), sz.y * 0.007f, 12, cw_rgba(0.18f, 0.6f, 0.58f, 1));
    wrap(r.x + sz.x * 0.048f, y, r.w - sz.x * 0.08f, sz.y * 0.029f, ink, LINES[i]);
    y += sz.y * (i == 0 || i == 3 || i == 4 ? 0.118f : 0.08f);
  }
  cw_prompt_text(cw_ui_font_sans(), "Rest the cursor or the pointer on anything to read it;   {look} look closer", -1, cw_v2(sz.x * 0.5f, y + sz.y * 0.01f), sz.y * 0.027f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.055f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

static void draw_results(const char *const *names) {
  const bw_state *s = bw_game_state(BV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.26f, sz.y * 0.25f, sz.x * 0.48f, sz.y * (0.17f + 0.07f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.08f, 0.09f, 0.11f, 0.94f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xf2c230ff));
  int o[BW_MAX_P];
  for (int i = 0; i < s->players; i++) o[i] = i;
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0; j--) {
      const bw_player *a = &s->p[o[j]], *b = &s->p[o[j - 1]];
      if (a->cash > b->cash || (a->cash == b->cash && a->last_pay > b->last_pay)) { int x = o[j]; o[j] = o[j - 1], o[j - 1] = x; }
      else break;
    }
  char line[96];
  snprintf(line, sizeof line, "%s wins", names[o[0]]);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.055f, rgb(BW_SEAT_RGB[o[0]], 1), line, 1, 0);
  text(r.x + r.w * 0.62f, r.y + sz.y * 0.105f, sz.y * 0.024f, cw_hex(0xc8d0d8ff), "cash", 1, 0);
  text(r.x + r.w * 0.85f, r.y + sz.y * 0.105f, sz.y * 0.024f, cw_hex(0xc8d0d8ff), "last pay", 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.145f + 0.07f * (float)k);
    text(r.x + r.w * 0.06f, y, sz.y * 0.036f, rgb(BW_SEAT_RGB[p], 1), names[p], 0, 0);
    snprintf(line, sizeof line, "%d", s->p[p].cash);
    text(r.x + r.w * 0.62f, y, sz.y * 0.036f, cw_hex(0xfff2c8ff), line, 1, 0);
    snprintf(line, sizeof line, "%d", s->p[p].last_pay);
    text(r.x + r.w * 0.85f, y, sz.y * 0.036f, CW_WHITE, line, 1, 0);
  }
}

void bw_view_hud(float dt, bool help, const char *const *names) {
  if (!BV.g->match) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  CANVAS = sz;
  draw_tags();
  draw_panels(names);
  bk_gain(&BV.deltas, BK_FIZZ);
  bk_deltas_draw(&BV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  draw_foot(names);
  if (bk_match_over(BV.g->match)) draw_results(names);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  if (help || bk_match_over(BV.g->match)) bw_tips_hide(dt); /* the card or the results cover the table */
  else bw_tips_draw(dt);
}

void bw_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
