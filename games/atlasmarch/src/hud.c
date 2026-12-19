/* Atlas March HUD and painted faces (view_internal.h): the cards and plaques, the seat panels, the region and continent
 * names, the troop counts, the band at the foot, the how-to-play card and the results. Plain words for players;
 * prompts name actions, never buttons. No word smaller than about 22 px at 1080p. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static cw_color rgb(uint32_t c, float a) {
  cw_color k = cw_hex((c << 8) | 0xff);
  k.a = a;
  return k;
}
static cw_color seat_col(int o) { return rgb(AM_SEAT_RGB[o == AM_NEUTRAL ? AM_MAX_P : o], 1); }
/* WCAG contrast between two sRGB colours */
static float lum(cw_color c) {
  float v[3] = { c.r, c.g, c.b }, l[3];
  for (int i = 0; i < 3; i++) l[i] = v[i] <= 0.04045f ? v[i] / 12.92f : powf((v[i] + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * l[0] + 0.7152f * l[1] + 0.0722f * l[2];
}
static float contrast(cw_color a, cw_color b) {
  float x = lum(a) + 0.05f, y = lum(b) + 0.05f;
  return x > y ? x / y : y / x;
}
/* the HUD's dark panels and band (the darkest a seat's words sit on) */
static const cw_color HUD_DARK = { 0.09f, 0.07f, 0.05f, 1 };
/* a seat's colour for words on the dark HUD: lifted toward white until it reads at 4.5:1 */
static cw_color seat_text(int o) {
  cw_color c = seat_col(o);
  for (int i = 0; i < 20 && contrast(c, HUD_DARK) < 4.5f; i++)
    c.r += (1 - c.r) * 0.12f, c.g += (1 - c.g) * 0.12f, c.b += (1 - c.b) * 0.12f;
  return c;
}
/* white or dark ink on a seat's colour, whichever reads better */
static cw_color ink_on(cw_color fill) {
  cw_color w = CW_WHITE, d = cw_hex(0x16100aff);
  return contrast(w, fill) >= contrast(d, fill) ? w : d;
}
static float text(float x, float y, float size, cw_color col, const char *s, int align, float outline) {
  cw_font f = cw_ui_font_sans();
  cw_text_style st = { .size = size, .color = col, .outline_width = outline, .outline_color = cw_rgba(0.06f, 0.05f, 0.04f, 0.9f),
                       .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float at = align == 0 ? x : align == 1 ? x - m.width * 0.5f : x - m.width;
  cw_r2d_text(f, s, cw_v2(at, y), &st);
  return m.width;
}
static float measure(float size, const char *s) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}
static float line_h(float size) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), "Ag", &st).height;
}
static void wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_text_style st = { .size = size, .color = col, .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}
/* s shrunk from size until it fits max_w (not below min), then cut with "..." */
static float fit(char *s, size_t cap, float size, float min_size, float max_w) {
  while (size > min_size && measure(size, s) > max_w) size = fmaxf(min_size, size * 0.96f);
  while (measure(size, s) > max_w && strlen(s) > 4) {
    size_t n = strlen(s);
    s[n - 4] = 0;
    snprintf(s + strlen(s), cap - strlen(s), "...");
    if (strlen(s) >= n) break;
  }
  return size;
}

void am_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint) {
  cw_sprite sp = { .texture = AV.icons, .src = { (float)cell * 256.0f, 0, 256, 256 }, .pos = centre, .size = { size, size },
                   .pivot = { 0.5f, 0.5f }, .color = tint };
  cw_r2d_sprite(&sp);
}
const char *am_owner_name(int owner) { return owner == AM_NEUTRAL ? "Neutral" : owner >= 0 && owner < AM_MAX_P ? AM_SEAT_NAMES[owner] : "nobody"; }
static const uint32_t DESIGN_RGB[4] = { 0x6a4a2a, 0x2a4a6a, 0x5a2a2a, 0x6a5a1a };

/* ── faces: the cards (an icon and the region, big), the card back, the plaques ─────────── */
static void paint_card(int c, float w, float h) {
  int d = am_card_design(c);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf3ead2ff));
  uint32_t band = c < AM_NTERR ? AM_CONTS[AM_TERRS[c].cont].rgb : 0xc9a85a;
  cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.2f), rgb(band, 1));
  cw_r2d_rect_lines(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h - w * 0.08f), w * 0.02f, cw_hex(0x5a4028ff));
  char name[32];
  snprintf(name, sizeof name, "%s", c < AM_NTERR ? AM_TERRS[c].name : "Wild");
  float ns = fit(name, sizeof name, h * 0.17f, h * 0.1f, w * 0.9f);
  text(w * 0.5f, h * 0.2f + (h * 0.2f - ns) * 0.1f, ns, cw_hex(0x1a120cff), name, 1, 0);
  am_hud_icon(d, cw_v2(w * 0.5f, h * 0.66f), w * 0.8f, rgb(DESIGN_RGB[d], 1));
}
static void paint_back(float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2a3a44ff));
  cw_r2d_rect_lines(cw_rect_make(w * 0.06f, w * 0.06f, w * 0.88f, h - w * 0.12f), w * 0.025f, cw_hex(0xc9a85aff));
  am_hud_icon(IC_CARD, cw_v2(w * 0.5f, h * 0.5f), w * 0.5f, cw_hex(0xc9a85aff));
}
void am_paint_face(int face, cw_vec2 px) {
  float w = px.x, h = px.y;
  if (face >= AM_FACE_CARD0 && face < AM_FACE_CARD0 + AM_NCARDS) { paint_card(face - AM_FACE_CARD0, w, h); return; }
  if (face == AM_FACE_BACK) { paint_back(w, h); return; }
  int i = face - AM_FACE_BTN0;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x33231aff));
  for (int k = 0; k < 10; k++) cw_r2d_rect(cw_rect_make(0, h * (float)k / 10, w, h * 0.02f), cw_rgba(0.1f, 0.05f, 0.02f, 0.25f));
  cw_r2d_rect_lines(cw_rect_make(h * 0.07f, h * 0.07f, w - h * 0.14f, h * 0.86f), h * 0.05f, cw_hex(0xc9a45aff));
  if (i < 0 || i >= LY_BTNS) return;
  char t[40];
  snprintf(t, sizeof t, "%s", AV.plaque_text[i]);
  float size = fit(t, sizeof t, h * 0.5f, h * 0.3f, w - h * 0.4f);
  text(w * 0.5f, h * 0.5f - size * 0.62f, size, cw_hex(0xf8ead0ff), t, 1, 0);
}

/* ── seat panels ───────────────────────────────────────────────────── */
static cw_rect panel_rect(int seat, int players) {
  cw_vec2 sz = cw_r2d_canvas_size();
  /* the whole width goes to the players there: fewer players, wider and a little taller panels (bigger words and cards) */
  int n = players < 2 ? 2 : players;
  float gap = sz.x * 0.008f, w = (sz.x * 0.976f - gap * (float)(n - 1)) / (float)n;
  float h = sz.y * (n == 2 ? 0.138f : n == 3 ? 0.128f : 0.118f);
  return cw_rect_make(sz.x * 0.012f + (float)seat * (w + gap), sz.y * 0.008f, w, h);
}
cw_rect am_hud_panel_rect(int seat) { return panel_rect(seat, am_game_state(AV.g)->players); }
cw_vec2 am_hud_panel_point(int seat) {
  cw_rect r = panel_rect(seat, am_game_state(AV.g)->players);
  return cw_v2(r.x + r.w * 0.86f, r.y + r.h * 1.12f);
}
static void draw_panels(const char *const *names) {
  const am_state *s = am_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = bk_match_turn(AV.g->match);
  const float small = fmaxf(sz.y * 0.021f, panel_rect(0, s->players).h * 0.178f);
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p, s->players);
    float u = r.h;
    AV.tip_panel[p] = r;
    AV.tip_army[p] = AV.tip_income[p] = AV.tip_caps[p] = (cw_rect){ 0, 0, 0, 0 };
    for (int k = 0; k < AM_TIP_TILES; k++) AV.tip_tile[p][k] = (cw_rect){ 0, 0, 0, 0 }, AV.tip_tile_card[p][k] = -1;
    bool now = p == turn && !bk_match_over(AV.g->match);
    cw_r2d_round_rect(r, u * 0.1f, 6, cw_rgba(0.09f, 0.07f, 0.05f, now ? 0.93f : 0.8f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.1f, u * 0.03f, 6, seat_col(p));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.06f, r.y + u * 0.12f, u * 0.05f, u * 0.76f), seat_col(p));
    char line[96];
    const bk_seat *st = &AV.g->seat[p];
    snprintf(line, sizeof line, "%s%s", names[p], st->kind == BK_SEAT_CPU ? (st->level == 0 ? "  Easy" : st->level == 1 ? "  Normal" : "  Hard") : "");
    text(r.x + u * 0.2f, r.y + u * 0.05f, u * 0.2f, seat_text(p), line, 0, u * 0.012f);
    if (s->out[p]) {
      text(r.x + r.w - u * 0.08f, r.y + u * 0.06f, u * 0.2f, cw_hex(0xb8a890ff), "out", 2, 0);
      continue;
    }
    /* regions and troops, and what the next turn brings */
    snprintf(line, sizeof line, "%d", bk_counter_value(&AV.regions[p]));
    float x = r.x + u * 0.2f, y = r.y + u * 0.36f;
    float w1 = text(x, y, u * 0.25f, CW_WHITE, line, 0, 0);
    text(x + w1 + u * 0.06f, y + u * 0.06f, small, cw_hex(0xd8ccb0ff), "regions", 0, 0);
    x += w1 + u * 0.06f + measure(small, "regions") + u * 0.2f;
    am_hud_icon(IC_TROOP, cw_v2(x + u * 0.1f, y + u * 0.14f), u * 0.24f, seat_text(p)); /* (the seat colour lifted to 4.5:1 on the dark panel, as its words are) */
    snprintf(line, sizeof line, "%d", bk_counter_value(&AV.troops[p]));
    x += u * 0.24f;
    float w2 = text(x, y, u * 0.25f, CW_WHITE, line, 0, 0);
    AV.tip_army[p] = cw_rect_make(r.x + u * 0.16f, y - u * 0.02f, x + w2 - r.x - u * 0.12f, u * 0.32f);
    snprintf(line, sizeof line, "+%d a turn", am_income(s, p));
    float w3 = text(r.x + r.w - u * 0.08f, y + u * 0.06f, small, cw_hex(0xf2d27aff), line, 2, 0);
    AV.tip_income[p] = cw_rect_make(r.x + r.w - u * 0.12f - w3, y - u * 0.02f, w3 + u * 0.08f, u * 0.32f);
    /* the hand, face up: one tile per card, its design */
    float cx = r.x + u * 0.2f, cy = r.y + u * 0.7f, cs = u * 0.24f;
    int n = 0;
    for (int c = 0; c < AM_NCARDS; c++) {
      if (!((s->hand[p] >> c) & 1u)) continue;
      int d = am_card_design(c);
      cw_rect tile = cw_rect_make(cx + (float)n * cs * 0.86f, cy, cs * 0.76f, cs);
      if (n < AM_TIP_TILES) AV.tip_tile[p][n] = tile, AV.tip_tile_card[p][n] = (int8_t)c;
      cw_r2d_round_rect(tile, cs * 0.08f, 4, cw_hex(0xf3ead2ff));
      am_hud_icon(d, cw_v2(tile.x + tile.w * 0.5f, tile.y + tile.h * 0.5f), tile.w * 0.9f, rgb(DESIGN_RGB[d], 1));
      n++;
    }
    if (n == 0) text(cx, cy + u * 0.02f, small, cw_hex(0x9a8c74ff), "no cards", 0, 0);
    if (s->goal == AM_GOAL_CAPITALS) {
      snprintf(line, sizeof line, "%d of %d capitals", am_capitals_held(s, p) + (s->capital[p] >= 0 && s->owner[s->capital[p]] == p), s->players);
      am_hud_icon(IC_CAPITAL, cw_v2(r.x + r.w - u * 0.08f - measure(small, line) - u * 0.14f, cy + u * 0.12f), u * 0.22f, cw_hex(0xf0c850ff));
      float wc = text(r.x + r.w - u * 0.08f, cy + u * 0.02f, small, cw_hex(0xf0d890ff), line, 2, 0);
      AV.tip_caps[p] = cw_rect_make(r.x + r.w - u * 0.3f - wc, cy - u * 0.01f, wc + u * 0.26f, u * 0.27f);
    }
  }
}

/* ── the map's words: continents, region names, troop counts ──────────────── */
static void draw_labels(void) {
  const am_state *s = am_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float size = sz.y * 0.021f;
  cw_font f = cw_ui_font_sans();
  for (int c = 0; c < AM_NCONT; c++) {
    cw_vec2 p = am_view_screen((t3_vec3){ AM_CONTS[c].lx, LY_BOARD_Y, AM_CONTS[c].lz });
    char line[48];
    snprintf(line, sizeof line, "%s +%d", AM_CONTS[c].name, AM_CONTS[c].bonus);
    float w = measure(sz.y * 0.025f, line);
    AV.tip_cont[c] = cw_rect_make(p.x - w * 0.5f - sz.y * 0.008f, p.y - sz.y * 0.004f, w + sz.y * 0.016f, sz.y * 0.034f);
    cw_r2d_round_rect(AV.tip_cont[c], sz.y * 0.008f, 4, rgb(AM_CONTS[c].rgb, 0.85f));
    text(p.x, p.y, sz.y * 0.025f, cw_hex(0x1a120cff), line, 1, 0);
  }
  /* name plates: the troop count on a disc in the owner's colour, then the region's name */
  cw_rect box[AM_NTERR];
  int over = 0;
  bool counts = s->phase > AM_PH_DEAL;
  AV.stats.overlap_pair[0] = AV.stats.overlap_pair[1] = -1;
  for (int t = 0; t < AM_NTERR; t++) {
    cw_vec2 c = am_view_screen((t3_vec3){ AM_TERRS[t].lx, LY_BOARD_Y, AM_TERRS[t].lz });
    float w = measure(size, AM_TERRS[t].name), r = sz.y * 0.0165f, ns = sz.y * 0.023f;
    char n[12];
    snprintf(n, sizeof n, "%d", counts ? s->troops[t] : 0);
    float dw = counts ? fmaxf(r * 2, measure(ns, n) + r * 0.9f) : 0, gap = counts ? sz.y * 0.006f : 0;
    float x0 = c.x - (w + dw + gap) * 0.5f;
    box[t] = cw_rect_make(x0, c.y - size * 0.62f, w + dw + gap, size * 1.24f);
    AV.tip_name[t] = box[t];
    for (int q = 0; q < t; q++)
      if (box[t].x < box[q].x + box[q].w && box[q].x < box[t].x + box[t].w && box[t].y < box[q].y + box[q].h && box[q].y < box[t].y + box[t].h) {
        if (!over) AV.stats.overlap_pair[0] = q, AV.stats.overlap_pair[1] = t;
        over++;
      }
    if (counts && s->owner[t] >= 0) {
      cw_rect d = cw_rect_make(x0, c.y - r, dw, r * 2);
      cw_r2d_round_rect(d, r, 10, seat_col(s->owner[t]));
      cw_r2d_round_rect_lines(d, r, sz.y * 0.0022f, 10, cw_rgba(0.98f, 0.95f, 0.86f, 0.95f));
      cw_color ink = ink_on(seat_col(s->owner[t]));
      text(x0 + dw * 0.5f, c.y - r * 0.8f, ns, ink, n, 1, ink.r > 0.5f ? sz.y * 0.0014f : 0);
    }
    cw_text_style st = { .size = size, .color = cw_hex(0x1c140cff), .outline_width = size * 0.18f, .outline_color = cw_rgba(0.97f, 0.93f, 0.82f, 0.92f),
                         .fixed_size = true, .own_backdrop = true };
    cw_r2d_text(f, AM_TERRS[t].name, cw_v2(x0 + dw + gap, c.y - size * 0.62f), &st);
  }
  AV.stats.labels_drawn = AM_NTERR;
  AV.stats.label_overlaps = over;
}

/* ── words ─────────────────────────────────────────────────────────── */
void am_event_words(const am_state *s, char *buf, size_t cap) {
  const char *who = am_owner_name(s->last_seat);
  int a = s->last_a, b = s->last_b;
  buf[0] = 0;
  if (s->last_kind == AM_MV_ATTACK || s->last_kind == AM_MV_BLITZ) {
    if (s->owner[b] == s->last_seat) snprintf(buf, cap, "%s takes %s from %s (lost %d, beat %d)", who, AM_TERRS[b].name, AM_TERRS[a].name, s->lost_a, s->lost_d);
    else snprintf(buf, cap, "%s attacks %s from %s: %s loses %d, %s loses %d", who, AM_TERRS[b].name, AM_TERRS[a].name, who, s->lost_a, am_owner_name(s->owner[b]), s->lost_d);
    return;
  }
  switch (s->last_kind) {
  case AM_MV_MODE: snprintf(buf, cap, "%s chooses: %s", who, s->goal == AM_GOAL_CAPITALS ? "capitals, the shorter game" : "conquer the world"); break;
  case AM_MV_SETUP: snprintf(buf, cap, "%s sets a %s troop on %s", who, s->last_n == AM_NEUTRAL ? "neutral" : "starting", AM_TERRS[a].name); break;
  case AM_MV_CAPITAL: snprintf(buf, cap, "%s names %s the capital", who, AM_TERRS[a].name); break;
  case AM_MV_TRADE:
    snprintf(buf, cap, "%s trades a set for %d troops%s%s", who, s->last_n, b ? ", +2 on " : "", b ? AM_TERRS[b - 1].name : "");
    break;
  case AM_MV_KEEP: snprintf(buf, cap, "%s keeps the cards", who); break;
  case AM_MV_PLACE: snprintf(buf, cap, "%s sets %d troop%s on %s", who, s->last_n, s->last_n == 1 ? "" : "s", AM_TERRS[a].name); break;
  case AM_MV_STOP: snprintf(buf, cap, "%s stops attacking", who); break;
  case AM_MV_OCCUPY: snprintf(buf, cap, "%s moves %d into %s", who, s->last_n, AM_TERRS[b].name); break;
  case AM_MV_FORTIFY: snprintf(buf, cap, "%s moves %d from %s to %s", who, s->last_n, AM_TERRS[a].name, AM_TERRS[b].name); break;
  case AM_MV_END: snprintf(buf, cap, "%s ends the turn", who); break;
  case AM_EV_CARD: snprintf(buf, cap, "%s draws a card: %s", who, a < AM_NTERR ? AM_TERRS[a].name : "Wild"); break;
  default: break;
  }
}

/* what the cursor's target does, in words */
void am_choice_words(const am_state *s, int turn, int tg, char *buf, size_t cap) {
  const am_game *g = AV.g;
  buf[0] = 0;
  if (tg < 0) return;
  const am_act *a = &g->act[tg];
  if (a->type == A_NONE) return;
  char rb[120] = "";
  if (tg < AM_NTERR) {
    int o = s->owner[tg];
    snprintf(rb, sizeof rb, "%s (%s +%d): %s, %d troop%s", AM_TERRS[tg].name, AM_CONTS[AM_TERRS[tg].cont].name, AM_CONTS[AM_TERRS[tg].cont].bonus,
             am_owner_name(o), s->troops[tg], s->troops[tg] == 1 ? "" : "s");
  }
  if (tg >= LY_T_CARD0 && tg < LY_T_BTN0) {
    int c = g->hand_card[tg - LY_T_CARD0];
    bool held = c < AM_NTERR && s->owner[c] == turn;
    snprintf(buf, cap, "%s card: %s%s. %s", AM_DESIGN_NAMES[am_card_design(c)], c < AM_NTERR ? AM_TERRS[c].name : "Wild",
             held ? " (yours: +2 there if traded)" : "", ((g->picked >> c) & 1u) ? "Picked: choose it again to put it back" : "Pick it for a set of three");
    snprintf(buf + strlen(buf), cap - strlen(buf), " (the next set is worth %d)", am_set_value(s->sets_traded));
    return;
  }
  int role = tg >= LY_T_BTN0 ? g->btn_role[tg - LY_T_BTN0] : 0;
  switch (a->type) {
  case A_FROM:
    if (s->phase == AM_PH_PLACE) snprintf(buf, cap, "Set troops down on %s", rb);
    else if (s->phase == AM_PH_ATTACK) snprintf(buf, cap, "Attack from %s", rb);
    else snprintf(buf, cap, "Move troops away from %s", rb);
    return;
  case A_TO:
    if (s->phase == AM_PH_ATTACK) snprintf(buf, cap, "Attack %s", rb);
    else snprintf(buf, cap, "Move troops to %s", rb);
    return;
  case A_BONUS: snprintf(buf, cap, "Two of these cards show your regions: next, choose where the 2 extra troops go"); return;
  case A_BACK: snprintf(buf, cap, "Go back a step"); return;
  case A_MINUS: snprintf(buf, cap, "One troop fewer (now %d)", g->count); return;
  case A_PLUS: snprintf(buf, cap, "One troop more (now %d)", g->count); return;
  default: break;
  }
  bk_move m = a->move;
  int k = am_mv_kind(m);
  switch (k) {
  case AM_MV_MODE: snprintf(buf, cap, am_mv_a(m) ? "Capitals: hold your own capital and take every rival's (a shorter game)" : "Conquer the world: put every rival out of the game"); break;
  case AM_MV_SETUP: snprintf(buf, cap, "Set a %s troop on %s", s->players == 2 && s->setup_step == 2 ? "neutral" : "starting", rb); break;
  case AM_MV_CAPITAL: snprintf(buf, cap, "Name %s your capital", rb); break;
  case AM_MV_TRADE: snprintf(buf, cap, "Trade these three for %d troops%s%s", am_set_value(s->sets_traded), am_mv_d(m) ? ", +2 on " : "",
                             am_mv_d(m) ? AM_TERRS[am_mv_d(m) - 1].name : ""); break;
  case AM_MV_KEEP: snprintf(buf, cap, "Keep the cards for later (the next set is worth %d)", am_set_value(s->sets_traded)); break;
  case AM_MV_PLACE: snprintf(buf, cap, "Set %d of your %d troops on %s", am_mv_place_n(m), s->pending, AM_TERRS[am_mv_a(m)].name); break;
  case AM_MV_ATTACK: snprintf(buf, cap, "Roll %d %s against %d (the defender wins ties)", am_mv_c(m), am_mv_c(m) == 1 ? "die" : "dice", s->troops[am_mv_b(m)] >= 2 ? 2 : 1); break;
  case AM_MV_BLITZ: snprintf(buf, cap, "Roll again and again with the most dice until %s falls or 1 troop is left", AM_TERRS[am_mv_b(m)].name); break;
  case AM_MV_STOP: snprintf(buf, cap, s->took ? "Stop attacking and draw a card for the regions taken" : "Stop attacking (take a region to earn a card)"); break;
  case AM_MV_OCCUPY: snprintf(buf, cap, "Move %d troops into %s (at least %d)", am_mv_occupy_n(m), AM_TERRS[s->occ_to].name, s->occ_min); break;
  case AM_MV_FORTIFY: snprintf(buf, cap, "Move %d troops from %s to %s, ending the turn", am_mv_count(m), AM_TERRS[am_mv_a(m)].name, AM_TERRS[am_mv_b(m)].name); break;
  case AM_MV_END: snprintf(buf, cap, "End the turn without a move"); break;
  default: break;
  }
  (void)role;
}

static void phase_words(const am_state *s, char *buf, size_t cap) {
  const char *who = am_owner_name(s->cur);
  const am_game *g = AV.g;
  switch (s->phase) {
  case AM_PH_MODE: snprintf(buf, cap, "%s, choose the goal of this war", who); break;
  case AM_PH_SETUP:
    if (s->players == 2 && s->setup_step == 2) snprintf(buf, cap, "%s: set a neutral troop where it blocks your rival (%d left)", who, s->setup_left[AM_NEUTRAL]);
    else snprintf(buf, cap, "%s: set a starting troop on one of your regions (%d left)", who, s->setup_left[s->cur]);
    break;
  case AM_PH_CAPITAL: snprintf(buf, cap, "%s: name one of your regions your capital", who); break;
  case AM_PH_TRADE:
    if (g->stage == ST_BONUS) snprintf(buf, cap, "%s: where do the 2 extra troops go?", who);
    else if (s->forced) snprintf(buf, cap, "%s: too many cards: trade down to four (%d picked)", who, am_hand_count(g->picked));
    else if (am_hand_count(s->hand[s->cur]) >= 5) snprintf(buf, cap, "%s: five cards or more: trade a set (%d picked)", who, am_hand_count(g->picked));
    else snprintf(buf, cap, "%s: trade a set of three for %d troops, or keep the cards (%d picked)", who, am_set_value(s->sets_traded), am_hand_count(g->picked));
    break;
  case AM_PH_PLACE:
    if (g->stage == ST_COUNT) snprintf(buf, cap, "%s: how many on %s? (%d to set down)", who, AM_TERRS[g->from].name, s->pending);
    else snprintf(buf, cap, "%s: %d troop%s to set down on your regions", who, s->pending, s->pending == 1 ? "" : "s");
    break;
  case AM_PH_ATTACK:
    if (g->stage == ST_AIM) snprintf(buf, cap, "%s: attack from %s into which region?", who, AM_TERRS[g->from].name);
    else if (g->stage == ST_ROLL) snprintf(buf, cap, "%s: %s (%d) against %s (%d): roll", who, AM_TERRS[g->from].name, s->troops[g->from], AM_TERRS[g->to].name, s->troops[g->to]);
    else snprintf(buf, cap, "%s: attack from a region of 2 troops or more, or stop", who);
    break;
  case AM_PH_OCCUPY: snprintf(buf, cap, "%s took %s: how many move in?", who, AM_TERRS[s->occ_to].name); break;
  case AM_PH_FORTIFY:
    if (g->stage == ST_AIM) snprintf(buf, cap, "%s: move troops from %s to which of your regions?", who, AM_TERRS[g->from].name);
    else if (g->stage == ST_COUNT) snprintf(buf, cap, "%s: how many move to %s?", who, AM_TERRS[g->to].name);
    else snprintf(buf, cap, "%s: one move of troops through your own regions, or end the turn", who);
    break;
  default: buf[0] = 0; break;
  }
}
static const char *prompt_for(const am_game *g) {
  const am_state *s = am_game_state(g);
  if (s->phase == AM_PH_MODE) return "{left|right} choose    {ok} do it";
  if (g->stage == ST_ROLL || g->stage == ST_COUNT) return "{left|right} choose    {ok} do it    {back} go back";
  if (s->phase == AM_PH_TRADE) return "{left|right} {up|down} pick cards or a plaque    {ok} choose    {back} put them back";
  return "{left|right} {up|down} choose a lit region or plaque    {ok} choose    {back} go back";
}

/* the how-to-play card: over play (with its close prompt) and as the title page */
static void draw_help(cw_vec2 sz, bool prompt) {
  cw_rect r = cw_rect_make(sz.x * 0.12f, sz.y * 0.07f, sz.x * 0.76f, sz.y * 0.86f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.45f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.95f, 0.91f, 0.8f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.32f, 0.22f, 0.13f, 1));
  cw_color ink = cw_rgba(0.15f, 0.1f, 0.06f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.022f, sz.y * 0.048f, ink, "How to play Atlas March", 1, 0);
  static const char *const LINES[] = {
    "The goal: put every rival out of the game, or (capitals, with three or four) hold your own capital and take every rival's. The regions are dealt out, then everyone sets starting troops down one at a time; with two, a grey neutral army holds a third and never attacks.",
    "Each turn, take troops: a third of your regions (at least 3), plus the bonus of each continent you hold whole. Set them down on your regions.",
    "Cards: take a region in your turn and you draw one. Trade three of one picture, one of each, or two and a wild for troops: 4, 6, 8, 10, 12, 15, then 5 more each set. Five cards: you must trade.",
    "Attack from a region of 2 or more troops into a rival's region next door (dashed lines cross the sea). You roll up to 3 dice, always fewer than your troops there; the defender rolls 2, or 1 with a lone troop.",
    "Highest die against highest, next against next: the lower side loses a troop each time, and the defender wins ties. Take a region and move troops in; put a player out and take their cards.",
    "End your turn with one move of troops from one region to another of yours, joined through your own regions. A war still on after 100 rounds goes to the most regions.",
  };
  float y = r.y + sz.y * 0.1f;
  for (int i = 0; i < 6; i++) {
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.03f, y + sz.y * 0.016f), sz.y * 0.007f, 12, cw_rgba(0.55f, 0.18f, 0.12f, 1));
    wrap(r.x + sz.x * 0.045f, y, r.w - sz.x * 0.08f, sz.y * 0.028f, ink, LINES[i]);
    y += sz.y * (i == 0 || i == 2 || i == 3 ? 0.12f : 0.09f);
  }
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{look} look closer at anything    {ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.055f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
  else cw_prompt_text(cw_ui_font_sans(), "Rest the pointer or the cursor on anything to read what it is.    {look} look closer", -1,
                      cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.055f), sz.y * 0.028f, ink, CW_ALIGN_CENTER);
}

/* ── the band at the foot: whose turn and what to do, what the choice under the cursor does, the prompt; the last
 * event on the right. Boxes as drawn go to AV.foot (am.foot) */
static void foot_box(int i, float x, float y, float w, float h) {
  float *r = &AV.foot[4 * i];
  r[0] = x, r[1] = y, r[2] = w, r[3] = h;
}
static void foot_draw(const am_state *s, int turn, const char *const *names) {
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  const float min_size = sz.y * 0.0205f;
  memset(AV.foot, 0, sizeof AV.foot);
  AV.foot[AM_FOOT_BOXES * 4] = sz.x, AV.foot[AM_FOOT_BOXES * 4 + 1] = sz.y;
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.885f, sz.x, sz.y * 0.115f), cw_rgba(0.07f, 0.05f, 0.035f, 0.85f));
  char line[240];
  float mid_w = sz.x * 0.62f, cx = sz.x * 0.36f;
  /* the round and goal, top right */
  snprintf(line, sizeof line, "Round %d  %s", s->round + 1, s->goal == AM_GOAL_CAPITALS ? "Capitals" : "World");
  AV.tip_round = (cw_rect){ 0, 0, 0, 0 };
  if (s->phase >= AM_PH_TRADE) {
    float wr = text(sz.x * 0.985f, sz.y * 0.893f, sz.y * 0.024f, cw_hex(0xd8ccb0ff), line, 2, 0);
    AV.tip_round = cw_rect_make(sz.x * 0.985f - wr - sz.y * 0.006f, sz.y * 0.889f, wr + sz.y * 0.012f, sz.y * 0.034f);
  }
  if (bk_match_over(AV.g->match)) {
    if (AV.g->over_ticks > 240) cw_prompt_text(f, "{ok} play again", -1, cw_v2(cx, sz.y * 0.94f), sz.y * 0.032f, CW_WHITE, CW_ALIGN_CENTER);
    return;
  }
  if (turn < 0) return;
  bool cpu = am_game_is_cpu(AV.g, turn);
  phase_words(s, line, sizeof line);
  float ps = fit(line, sizeof line, sz.y * 0.028f, min_size, mid_w);
  float w0 = text(cx, sz.y * 0.892f, ps, seat_text(turn), line, 1, sz.y * 0.002f);
  foot_box(0, cx - w0 * 0.5f, sz.y * 0.892f, w0, line_h(ps));
  /* a person's cursor and pointer: the tooltip beside the thing says what it is and what choosing it does; a CPU's
   * cursor: what it is lining up, here */
  int tg = bk_select_target(AV.g->sel, turn);
  if (cpu && !(AV.g->stage == ST_BASE && tg >= 0 && AV.g->act[tg].type == A_NONE)) {
    am_choice_words(s, turn, tg, line, sizeof line);
    if (line[0]) {
      float cs = fit(line, sizeof line, sz.y * 0.026f, min_size, mid_w);
      float w1 = text(cx, sz.y * 0.927f, cs, cw_hex(0xf4e7c8ff), line, 1, 0);
      foot_box(1, cx - w1 * 0.5f, sz.y * 0.927f, w1, line_h(cs));
    }
  }
  if (cpu) {
    snprintf(line, sizeof line, "%s is thinking", names[turn]);
    float w2 = text(cx, sz.y * 0.958f, sz.y * 0.025f, seat_text(turn), line, 1, 0);
    foot_box(2, cx - w2 * 0.5f, sz.y * 0.958f, w2, line_h(sz.y * 0.025f));
  } else if (!AV.g->help_open) {
    const char *pr = prompt_for(AV.g);
    float ps2 = sz.y * 0.026f;
    while (ps2 > min_size && cw_prompt_text_size(f, pr, turn, ps2).x > mid_w) ps2 = fmaxf(min_size, ps2 * 0.96f);
    cw_vec2 b = cw_prompt_text(f, pr, turn, cw_v2(cx, sz.y * 0.958f), ps2, CW_WHITE, CW_ALIGN_CENTER);
    foot_box(2, cx - b.x * 0.5f, sz.y * 0.958f, b.x, b.y);
  }
  /* the last event, right, wrapped in its column */
  if (AV.event[0] && AV.event_age < 8 && AV.event_seat >= 0) {
    float x0 = sz.x * 0.7f, w = sz.x * 0.285f;
    float es = sz.y * 0.022f;
    cw_text_style st = { .size = es, .color = seat_text(AV.event_seat), .wrap_width = w, .align = CW_ALIGN_RIGHT, .fixed_size = true, .own_backdrop = true };
    cw_r2d_text(f, AV.event, cw_v2(x0, sz.y * 0.925f), &st);
    foot_box(3, x0, sz.y * 0.925f, w, line_h(es) * 2);
  }
}

static void draw_results(const char *const *names) {
  const am_state *s = am_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.25f, sz.y * 0.26f, sz.x * 0.5f, sz.y * (0.18f + 0.07f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.09f, 0.07f, 0.05f, 0.94f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  int8_t o[AM_MAX_P];
  am_standing(s, o);
  char line[96];
  snprintf(line, sizeof line, "%s wins the war", names[o[0]]);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.05f, seat_text(o[0]), line, 1, 0);
  text(r.x + r.w * 0.62f, r.y + sz.y * 0.1f, sz.y * 0.024f, cw_hex(0xd8c8a8ff), "regions", 1, 0);
  text(r.x + r.w * 0.85f, r.y + sz.y * 0.1f, sz.y * 0.024f, cw_hex(0xd8c8a8ff), "troops", 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.14f + 0.07f * (float)k);
    snprintf(line, sizeof line, "%d. %s%s", k + 1, names[p], s->out[p] ? "  (out)" : "");
    text(r.x + r.w * 0.06f, y, sz.y * 0.034f, seat_text(p), line, 0, 0);
    snprintf(line, sizeof line, "%d", am_regions_of(s, p));
    text(r.x + r.w * 0.62f, y, sz.y * 0.034f, CW_WHITE, line, 1, 0);
    snprintf(line, sizeof line, "%d", am_troops_of(s, p));
    text(r.x + r.w * 0.85f, y, sz.y * 0.034f, CW_WHITE, line, 1, 0);
  }
}

/* the dice under the attack: the rolled faces in words, beside the tray */
static void draw_battle(const am_state *s) {
  AV.tip_battle = (cw_rect){ 0, 0, 0, 0 };
  /* only while that attack is the one on the table: its player's attack (or the region it took), never into the next
   * player's turn */
  bool attacking = s->phase == AM_PH_ATTACK || s->phase == AM_PH_BATTLE || s->phase == AM_PH_OCCUPY || s->phase == AM_PH_DRAW;
  if (AV.dice_n == 0 || AV.die_t > 3.0f || s->cur != AV.dice_cur || !attacking) return; /* the throw (0.8 s) and a moment to read it */
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_vec2 p = am_view_screen((t3_vec3){ -1.6f, LY_BOARD_Y, 3.7f });
  char line[96], la[24], ld[24];
  if (s->lost_a) snprintf(la, sizeof la, "-%d", s->lost_a); else snprintf(la, sizeof la, "no loss");
  if (s->lost_d) snprintf(ld, sizeof ld, "-%d", s->lost_d); else snprintf(ld, sizeof ld, "no loss");
  if (s->rolls > 1) snprintf(line, sizeof line, "%d rolls: attack %s, defence %s", s->rolls, la, ld);
  else snprintf(line, sizeof line, "attack %s, defence %s", la, ld);
  float w = measure(sz.y * 0.022f, line);
  AV.tip_battle = cw_rect_make(p.x - w * 0.5f - sz.y * 0.01f, p.y - sz.y * 0.006f, w + sz.y * 0.02f, sz.y * 0.034f);
  cw_r2d_round_rect(AV.tip_battle, sz.y * 0.008f, 4, cw_rgba(0.08f, 0.06f, 0.04f, 0.85f));
  text(p.x, p.y, sz.y * 0.022f, CW_WHITE, line, 1, 0);
}

/* a hand card's or a plaque's place on the canvas (tipped toward the players), with a small margin */
static cw_rect place_rect(t3_vec3 c, bool card, float lift) {
  float k = card ? ly_card_scale(AV.g->hand_n) : 1.0f;
  float hw = (card ? LY_CARD_W * k : LY_BTN_W) * 0.5f + 0.06f, hh = (card ? LY_CARD_H * k : LY_BTN_H) * 0.5f + 0.06f;
  float cy = cosf(0.3f), sy = sinf(0.3f);
  cw_vec2 a = am_view_screen((t3_vec3){ c.x - hw, c.y + hh * sy + (card ? 0.22f * lift : 0), c.z - hh * cy });
  cw_vec2 b = am_view_screen((t3_vec3){ c.x + hw, c.y - hh * sy, c.z + hh * cy });
  return cw_rect_make(fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y));
}
cw_rect am_hand_card_rect(int i) { return place_rect(ly_card(i, AV.g->hand_n), true, AV.card_lift[i]); }
cw_rect am_plaque_rect(int i) { return place_rect(ly_button(i, AV.g->btn_n), false, 0); }

/* the card or plaque under the cursor of the player to move: a frame round it in the player's colour */
static void draw_focus(void) {
  int turn = bk_match_turn(AV.g->match);
  if (turn < 0 || bk_match_over(AV.g->match)) return;
  int t = bk_select_target(AV.g->sel, turn);
  if (t < LY_T_CARD0 || AV.g->act[t].type == A_NONE) return;
  bool card = t < LY_T_BTN0;
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = card ? am_hand_card_rect(t - LY_T_CARD0) : am_plaque_rect(t - LY_T_BTN0);
  float pulse = 0.75f + 0.25f * sinf(am_clock() * 3.0f);
  cw_r2d_round_rect_lines(r, sz.y * 0.008f, sz.y * 0.005f, 6, rgb(AM_SEAT_RGB[turn], pulse));
}

void am_view_hud(float dt, bool help, const char *const *names) {
  if (!AV.g->match) return;
  const am_state *s = am_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  draw_labels();
  draw_battle(s);
  draw_focus();
  draw_panels(names);
  for (int i = 0; i < AM_FLYERS; i++)
    if (AV.fly_t[i] > .5f && AV.fly_t[i] < 1)
      bk_accent(BK_CLASH, am_view_screen(AV.fly_to[i]), (AV.fly_t[i] - .5f) * 2, i);
  bk_deltas_draw(&AV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  int turn = bk_match_turn(AV.g->match);
  foot_draw(s, turn, names);
  if (bk_match_over(AV.g->match)) draw_results(names);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  am_tips_draw(dt, help || bk_match_over(AV.g->match));
}

void am_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
