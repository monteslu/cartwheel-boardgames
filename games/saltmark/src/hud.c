/* Saltmark HUD and painted faces (view_internal.h): the plaques, the seat panels, the town names, prompts, the
 * how-to-play card and the results. Plain words for players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "boardkit/bk_contrast.h"
#include "cartwheel/debug.h"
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
  cw_text_style st = { .size = size, .color = col, .outline_width = outline, .outline_color = cw_rgba(0.08f, 0.06f, 0.04f, 0.9f),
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
static void wrap(float x, float y, float w, float size, cw_color col, const char *s) {
  cw_text_style st = { .size = size, .color = col, .wrap_width = w, .align = CW_ALIGN_LEFT, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st);
}

/* A seat's colour for an icon on its dark panel. The trader and office icons are shaded (their middle face is 0.82 of
 * the tint), and the panel lets the table through (measured on screen: 0x281b12 round the icons): the colour is lifted
 * toward white until that face reads at 4.5:1 on that ground, as the seat's words do. */
static cw_color seat_icon_ink(int p) {
  cw_color ground = cw_hex(0x281b12ff), c = rgb(SM_SEAT_RGB[p], 1);
  for (int i = 0; i < 40; i++) {
    cw_color mid = { c.r * 0.82f, c.g * 0.82f, c.b * 0.82f, 1 };
    if (bk_contrast(mid, ground) >= 4.5f) break;
    c.r += (1 - c.r) * 0.08f, c.g += (1 - c.g) * 0.08f, c.b += (1 - c.b) * 0.08f;
  }
  return c;
}
void sm_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint) {
  cw_sprite sp = { .texture = SV.icons, .src = { (float)cell * 256.0f, 0, 256, 256 }, .pos = centre, .size = { size, size },
                   .pivot = { 0.5f, 0.5f }, .color = tint };
  cw_r2d_sprite(&sp);
}

/* ── plaques ─────────────────────────────────────────────────────────── */
static const char *const BTN_WORDS[LY_BTNS] = { "Bring traders", "End turn", "Stop moving", "Take 1 point" };
void sm_paint_face(int face, cw_vec2 px) {
  float w = px.x, h = px.y;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x3b2617ff));
  for (int i = 0; i < 12; i++) cw_r2d_rect(cw_rect_make(0, h * (float)i / 12, w, h * 0.02f), cw_rgba(0.1f, 0.05f, 0.02f, 0.25f));
  cw_r2d_rect_lines(cw_rect_make(h * 0.07f, h * 0.07f, w - h * 0.14f, h * 0.86f), h * 0.04f, cw_hex(0xc9a45aff));
  int i = face - SM_FACE_BTN0;
  if (i < 0 || i >= LY_BTNS) return;
  static const int ICON[LY_BTNS] = { -1, -1, -1, -1 }; /* (words only: they read larger) */
  float tx = w * 0.5f, size = h * 0.42f;
  if (ICON[i] >= 0) {
    sm_hud_icon(ICON[i], cw_v2(h * 0.5f, h * 0.5f), h * 0.52f, cw_hex(0xf1dca0ff));
    tx = h * 0.85f + (w - h * 0.95f) * 0.5f;
  }
  float tw = measure(size, BTN_WORDS[i]), room = ICON[i] >= 0 ? w - h * 1.0f : w - h * 0.4f;
  if (tw > room) size *= room / tw;
  text(tx, h * 0.5f - size * 0.62f, size, cw_hex(0xf6e6b8ff), BTN_WORDS[i], 1, 0);
}

/* ── panels ─────────────────────────────────────────────────────────── */
/* The panels share the strip above the map: four side by side at the size they always had; at fewer seats
 * bk_seat_areas tries two other forms of the same content, so a strip that cannot get taller still shows the
 * abilities, points and traders bigger: a close form (the four-seat rows with the room between them taken in, a
 * little wider: three seats share the room four had) and a wide form (the traders line beside the name: two seats). */
#define SM_PANEL_WIDE_W 4.3f /* the wide form in units of the four-seat panel height */
#define SM_PANEL_WIDE_H 0.74f
#define SM_PANEL_CLOSE_W 3.1f /* the close form, in the same units */
#define SM_PANEL_CLOSE_H 0.85f
enum { FORM_FOUR, FORM_WIDE, FORM_CLOSE };
#define CLOSE_UP 0.05f /* the close form: the abilities row this much higher (content units), the traders line 0.09 */
#define CLOSE_TRADERS_UP 0.09f
static bk_seat_area PANEL[SM_MAX_P];
float sm_seat_scale, sm_seat_cover;
static void layout_panels(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float gap = sz.x * 0.008f, w = (sz.x * 0.976f - gap * 3) / 4, h = sz.y * 0.152f;
  bk_seat_layout L = { .space = { sz.x * 0.012f, sz.y * 0.008f, sz.x * 0.976f, h }, .w = w, .h = h, .gap = gap, .arrange = BK_SEATS_ROW,
                       .nshapes = 2, .shape = { { SM_PANEL_WIDE_W * h, SM_PANEL_WIDE_H * h }, { SM_PANEL_CLOSE_W * h, SM_PANEL_CLOSE_H * h } } };
  int n = sm_game_state(SV.g)->players;
  sm_seat_scale = bk_seat_areas(&L, n, PANEL);
  float cover = 0;
  for (int i = 0; i < n; i++) cover += PANEL[i].r.w * PANEL[i].r.h;
  sm_seat_cover = cover / (sz.x * sz.y);
}
static cw_rect panel_rect(int seat) {
  const bk_rect *b = &PANEL[seat].r;
  return cw_rect_make(b->x, b->y, b->w, b->h);
}
/* the content unit: the four-seat panel height times the seat's scale */
static float panel_unit(int seat) {
  int f = PANEL[seat].shape;
  return PANEL[seat].r.h / (f == FORM_WIDE ? SM_PANEL_WIDE_H : f == FORM_CLOSE ? SM_PANEL_CLOSE_H : 1.0f);
}
cw_rect sm_hud_panel_rect(int seat) {
  layout_panels();
  return panel_rect(seat);
}
cw_rect sm_hud_part_rect(int seat, int part) {
  layout_panels();
  cw_rect r = panel_rect(seat);
  bool wide = PANEL[seat].shape == FORM_WIDE, close = PANEL[seat].shape == FORM_CLOSE;
  float u = panel_unit(seat), ay = wide ? u * 0.02f : close ? -u * CLOSE_UP : 0, cw = (r.w - u * 0.17f) / 5.0f;
  if (part < SM_ABILITIES) return cw_rect_make(r.x + u * 0.13f + cw * (float)part, r.y + ay + u * 0.28f, cw, u * (close ? 0.38f : 0.4f));
  if (!wide) { /* traders under the abilities: ready and at home, then offices */
    float ty = r.y + u * (0.7f - (close ? CLOSE_TRADERS_UP : 0)), th = r.y + r.h - u * 0.02f - ty;
    return part == SM_ABILITIES ? cw_rect_make(r.x + u * 0.12f, ty, r.w * 0.58f - u * 0.12f, th)
                                : cw_rect_make(r.x + r.w * 0.58f, ty, r.w * 0.42f, th);
  }
  /* the wide form: beside the name, between it and the points (draw_panels shrinks the words to that room) */
  float left = r.x + u * 1.47f, right = r.x + r.w - u * 0.75f, mid = left + (right - left) * 0.68f;
  return part == SM_ABILITIES ? cw_rect_make(left, r.y + u * 0.03f, mid - left, u * 0.22f) : cw_rect_make(mid, r.y + u * 0.03f, right - mid, u * 0.22f);
}
cw_vec2 sm_hud_panel_point(int seat) {
  layout_panels();
  cw_rect r = panel_rect(seat);
  if (PANEL[seat].shape == FORM_WIDE) return cw_v2(r.x + r.w - panel_unit(seat) * 0.3f, r.y + r.h + panel_unit(seat) * 0.12f);
  return cw_v2(r.x + r.w * 0.86f, r.y + r.h * 1.12f);
}

static void draw_panels(const char *const *names) {
  const sm_state *s = sm_game_state(SV.g);
  int turn = bk_match_turn(SV.g->match);
  layout_panels();
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p);
    bool wide = PANEL[p].shape == FORM_WIDE, close = PANEL[p].shape == FORM_CLOSE;
    float u = panel_unit(p);
    /* no word smaller than 22 px at 1080p (0.135 of the four-seat panel height) */
    float small = u * 0.135f;
    bool now = p == turn && !bk_match_over(SV.g->match);
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.1f, 0.075f, 0.05f, now ? 0.92f : 0.8f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.025f, 6, rgb(SM_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.05f, r.y + r.h * 0.1f, u * 0.04f, r.h * 0.8f), rgb(SM_SEAT_RGB[p], 1));
    const sm_player *pl = &s->p[p];
    char line[96];
    const bk_seat *st = &SV.g->seat[p];
    /* the name and the points */
    snprintf(line, sizeof line, "%s%s", names[p], st->kind == BK_SEAT_CPU ? (st->level == 0 ? "  Easy" : st->level == 1 ? "  Normal" : "  Hard") : "");
    float ns = u * 0.165f, nw = measure(ns, line);
    if (wide && nw > u * 1.2f) ns *= u * 1.2f / nw;
    text(r.x + u * 0.15f, r.y + u * 0.04f, ns, rgb(SM_SEAT_RGB[p], 1), line, 0, u * 0.01f);
    snprintf(line, sizeof line, "%d", bk_counter_value(&SV.points[p]));
    float pw = text(r.x + r.w - u * 0.06f, r.y - u * 0.01f, u * 0.25f, cw_hex(0xf6e6b8ff), line, 2, 0);
    sm_hud_icon(7, cw_v2(r.x + r.w - u * 0.06f - pw - u * 0.12f, r.y + u * 0.15f), u * 0.18f, CW_WHITE);
    /* abilities: five columns, each an emblem and its value over its name */
    float ay = wide ? u * 0.02f : close ? -u * CLOSE_UP : 0; /* the wide form's row sits a little lower under the name line */
    float cw = (r.w - u * 0.17f) / 5.0f;
    for (int a = 0; a < SM_ABILITIES; a++) {
      float cx = r.x + u * 0.13f + cw * ((float)a + 0.5f);
      bool top = pl->ab[a] == sm_ab_levels(a) - 1;
      cw_color c = top ? cw_hex(0xffd860ff) : CW_WHITE;
      int v = sm_ab_value(a, pl->ab[a]);
      if (a == SM_AB_INCOME && v >= 99) snprintf(line, sizeof line, "all");
      else if (a == SM_AB_NETWORK) snprintf(line, sizeof line, "x%d", v);
      else snprintf(line, sizeof line, "%d", v);
      float vw = measure(u * 0.2f, line), iw = u * 0.18f, gap = u * 0.04f, x0 = cx - (iw + gap + vw) * 0.5f;
      sm_hud_icon(a, cw_v2(x0 + iw * 0.5f, r.y + ay + u * 0.42f), iw, top ? cw_hex(0xffd860ff) : cw_hex(0xe8dcc0ff));
      text(x0 + iw + gap, r.y + ay + u * 0.3f, u * 0.2f, c, line, 0, 0);
      text(cx, r.y + ay + u * 0.535f, small, top ? cw_hex(0xffd860ff) : cw_hex(0xcfc2a4ff), SM_AB_NAMES[a], 1, 0);
      if (a > 0) /* a hairline between the columns, so each name reads as its own */
        cw_r2d_rect(cw_rect_make(cx - cw * 0.5f, r.y + ay + u * 0.3f, u * 0.008f, u * 0.4f), cw_rgba(0.85f, 0.75f, 0.55f, 0.35f));
    }
    /* traders ready, at home, offices: under the abilities, or beside the name in the wide form */
    char l1[24], l2[24], l3[24];
    snprintf(l1, sizeof l1, "%d ready", pl->supply);
    snprintf(l2, sizeof l2, "%d at home", pl->reserve);
    snprintf(l3, sizeof l3, "%d office%s", sm_offices(s, p), sm_offices(s, p) == 1 ? "" : "s");
    float x = r.x + u * 0.33f, y = r.y + u * (0.75f - (close ? CLOSE_TRADERS_UP : 0));
    if (wide) { /* between the name and the points, shrunk to the room it has */
      float left = r.x + u * 0.15f + u * 1.2f + u * 0.12f, right = r.x + r.w - u * 0.06f - pw - u * 0.3f;
      float need = small * 0.8f + measure(small, l1) + u * 0.14f + measure(small, l2) + u * 0.3f + small * 0.8f + measure(small, l3);
      if (need > right - left) small *= (right - left) / need;
      x = left + small * 0.8f, y = r.y + u * 0.06f;
    }
    sm_hud_icon(5, cw_v2(x - u * 0.1f * small / (u * 0.135f), y + small * 0.62f), small * 1.1f, seat_icon_ink(p));
    float w1 = text(x, y, small, CW_WHITE, l1, 0, 0);
    float w2 = text(x + w1 + u * 0.14f, y, small, cw_hex(0xd8ccb0ff), l2, 0, 0);
    float ox = x + w1 + w2 + u * 0.3f;
    sm_hud_icon(6, cw_v2(ox, y + small * 0.55f), small * 1.1f, seat_icon_ink(p));
    text(ox + small * 0.8f, y, small, CW_WHITE, l3, 0, 0);
  }
}

/* ── town names: dark ink with a pale halo, at the place gen-map.mjs found clear ─────────────── */
static void draw_labels(void) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float size = sz.y * 0.024f;
  cw_rect box[SM_NTOWN];
  int over = 0;
  for (int t = 0; t < SM_NTOWN; t++) {
    cw_vec2 c = sm_view_screen((t3_vec3){ SM_TOWNS[t].label_x, LY_BOARD_Y, SM_TOWNS[t].label_z });
    float w = measure(size, SM_TOWNS[t].name);
    box[t] = cw_rect_make(c.x - w * 0.5f, c.y - size * 0.6f, w, size * 1.2f);
    for (int q = 0; q < t; q++)
      if (box[t].x < box[q].x + box[q].w && box[q].x < box[t].x + box[t].w && box[t].y < box[q].y + box[q].h && box[q].y < box[t].y + box[t].h) over++;
    cw_text_style st = { .size = size, .color = cw_hex(0x24180eff), .outline_width = size * 0.16f, .outline_color = cw_rgba(0.96f, 0.91f, 0.78f, 0.9f),
                         .fixed_size = true, .own_backdrop = true };
    cw_r2d_text(cw_ui_font_sans(), SM_TOWNS[t].name, cw_v2(box[t].x, box[t].y), &st);
  }
  SV.stats.labels_drawn = SM_NTOWN;
  SV.stats.label_overlaps = over;
}

/* ── words ─────────────────────────────────────────────────────────── */
static void route_words(int r, char *buf, size_t cap) { snprintf(buf, cap, "between %s and %s", SM_TOWNS[SM_ROUTES[r].a].name, SM_TOWNS[SM_ROUTES[r].b].name); }

void sm_event_words(const sm_state *before, const sm_state *s, char *buf, size_t cap) {
  (void)before;
  const char *who = s->last_seat >= 0 ? SM_SEAT_NAMES[s->last_seat] : "";
  char rw[96];
  int a = s->last_a;
  switch (s->last_kind) {
  case SM_MV_END: snprintf(buf, cap, "%s ends the turn", who); break;
  case SM_MV_INCOME: snprintf(buf, cap, "%s brings %d trader%s from home", who, s->last_b, s->last_b == 1 ? "" : "s"); break;
  case SM_MV_PLACE: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "%s places a trader %s", who, rw); break;
  case SM_MV_PUSH: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "%s pushes %s aside %s", who, SM_SEAT_NAMES[s->last_b], rw); break;
  case SM_MV_LIFT: snprintf(buf, cap, "%s picks up a trader to move it", who); break;
  case SM_MV_DROP: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "%s moves a trader %s", who, rw); break;
  case SM_MV_STOP: snprintf(buf, cap, "%s stops moving", who); break;
  case SM_MV_CLAIM: route_words(a, rw, sizeof rw); snprintf(buf, cap, "%s claims the route %s", who, rw); break;
  case SM_MV_OFFICE: snprintf(buf, cap, "%s opens an office in %s", who, SM_TOWNS[a].name); break;
  case SM_MV_LEARN: {
    int ab = SM_TOWNS[a].ability, v = sm_ab_value(ab, s->p[s->last_seat].ab[ab]);
    if (ab == SM_AB_INCOME && v >= 99) snprintf(buf, cap, "%s learns Income in %s: all traders home", who, SM_TOWNS[a].name);
    else snprintf(buf, cap, "%s learns %s in %s: now %s%d", who, SM_AB_NAMES[ab], SM_TOWNS[a].name, ab == SM_AB_NETWORK ? "x" : "", v);
    break;
  }
  case SM_MV_POINT: snprintf(buf, cap, "%s takes 1 point for the route", who); break;
  case SM_MV_BUMP: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "%s sets a pushed trader down %s", who, rw); break;
  default: buf[0] = 0; break;
  }
}

static const char *RANK_WORDS[5] = { "", "1", "2", "3", "4" };

/* what the cursor's choice does, in words */
static void choice_words(const sm_state *s, int turn, bk_move m, char *buf, size_t cap) {
  int k = sm_mv_kind(m), a = sm_mv_a(m);
  char rw[96];
  buf[0] = 0;
  switch (k) {
  case SM_MV_END: snprintf(buf, cap, "End the turn now (%d action%s unused)", s->acts, s->acts == 1 ? "" : "s"); break;
  case SM_MV_INCOME: {
    int n = sm_ab_value(SM_AB_INCOME, s->p[turn].ab[SM_AB_INCOME]);
    if (n > s->p[turn].reserve) n = s->p[turn].reserve;
    snprintf(buf, cap, "Bring %d trader%s from home into your supply", n, n == 1 ? "" : "s");
    break;
  }
  case SM_MV_PLACE: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "Place a trader %s", rw); break;
  case SM_MV_PUSH:
    route_words(SM_POST_ROUTE[a], rw, sizeof rw);
    snprintf(buf, cap, "Push %s aside %s: costs 2 traders, %s gets 1 back", SM_SEAT_NAMES[s->post[a]], rw, SM_SEAT_NAMES[s->post[a]]);
    break;
  case SM_MV_LIFT: snprintf(buf, cap, "Pick up this trader to move it (up to %d)", s->phase == SM_PH_ACT ? sm_ab_value(SM_AB_MOVES, s->p[turn].ab[SM_AB_MOVES]) : s->moves_left); break;
  case SM_MV_DROP: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "Set the trader down %s", rw); break;
  case SM_MV_STOP: snprintf(buf, cap, "Stop moving traders"); break;
  case SM_MV_CLAIM: route_words(a, rw, sizeof rw); snprintf(buf, cap, "Claim the route %s", rw); break;
  case SM_MV_OFFICE: {
    int sl = sm_town_next_slot(s, a), c = sm_town_controller(s, a);
    snprintf(buf, cap, "Open an office in %s (rank %s square)%s%s", SM_TOWNS[a].name, sl >= 0 ? RANK_WORDS[SM_SLOT_RANK[sl]] : "?",
             c >= 0 && c != turn ? ", now held by " : "", c >= 0 && c != turn ? SM_SEAT_NAMES[c] : "");
    break;
  }
  case SM_MV_LEARN: {
    int ab = SM_TOWNS[a].ability, lv = s->p[turn].ab[ab];
    int now = sm_ab_value(ab, lv), next = sm_ab_value(ab, lv + 1);
    if (ab == SM_AB_INCOME && next >= 99) snprintf(buf, cap, "Learn Income in %s: bring all traders home at once", SM_TOWNS[a].name);
    else snprintf(buf, cap, "Learn %s in %s: %s%d becomes %s%d", SM_AB_NAMES[ab], SM_TOWNS[a].name, ab == SM_AB_NETWORK ? "x" : "", now,
                  ab == SM_AB_NETWORK ? "x" : "", next);
    break;
  }
  case SM_MV_POINT: snprintf(buf, cap, "Take 1 point instead of an office or an ability"); break;
  case SM_MV_BUMP: route_words(SM_POST_ROUTE[a], rw, sizeof rw); snprintf(buf, cap, "Set your pushed trader down %s", rw); break;
  default: break;
  }
}

static const char *prompt_for(const sm_state *s) {
  switch (s->phase) {
  case SM_PH_ACT: return "{left|right} {up|down} choose a lit post, seal or plaque    {ok} do it";
  case SM_PH_DROP: return "{left|right} {up|down} choose an empty post    {ok} set it down    {back} take it back";
  case SM_PH_MOVEON: return "{ok} pick up another trader, or stop moving    {back} take it back";
  case SM_PH_REWARD: return "{left|right} choose an office square, an ability or the point    {ok} take it";
  case SM_PH_BUMP: return "{left|right} {up|down} choose a lit post next door    {ok} set your trader there";
  default: return "";
  }
}
static const char *phase_words(const sm_state *s, char *buf, size_t cap) {
  switch (s->phase) {
  case SM_PH_ACT: snprintf(buf, cap, "%s: %d action%s left", SM_SEAT_NAMES[s->cur], s->acts, s->acts == 1 ? "" : "s"); break;
  case SM_PH_DROP:
  case SM_PH_MOVEON: snprintf(buf, cap, "%s is moving traders: %d move%s left", SM_SEAT_NAMES[s->cur], s->moves_left, s->moves_left == 1 ? "" : "s"); break;
  case SM_PH_REWARD: snprintf(buf, cap, "%s claimed a route: choose the reward", SM_SEAT_NAMES[s->cur]); break;
  case SM_PH_BUMP: snprintf(buf, cap, "%s was pushed: set %d trader%s down next door", SM_SEAT_NAMES[s->bumped], s->bump_n, s->bump_n == 1 ? "" : "s"); break;
  default: snprintf(buf, cap, "Final count"); break;
  }
  return buf;
}

/* the how-to-play card: over play (with its close prompt) and as the title page */
static void draw_help(cw_vec2 sz, bool prompt) {
  cw_rect r = cw_rect_make(sz.x * 0.14f, sz.y * 0.1f, sz.x * 0.72f, sz.y * 0.8f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.4f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.95f, 0.9f, 0.79f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.35f, 0.22f, 0.12f, 1));
  cw_color ink = cw_rgba(0.16f, 0.11f, 0.07f, 1);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.048f, ink, "How to play Saltmark", 1, 0);
  static const char *const LINES[] = {
    "Each turn take as many actions as your Actions number. Place a trader on an empty post of a route, or bring traders from home.",
    "Hold every post of a route and a seal rises over it: claim it. Open an office in one of its two towns, learn the ability its town shows, or take 1 point.",
    "Each of the two towns then scores 1 point for whoever holds the most offices there. Office squares show by their dots the rank you need.",
    "Push a rival off a post: it costs you a second trader. They set the pushed trader, plus one more, on routes next door.",
    "Move picks up your traders and sets them on other posts. Abilities: Actions, Income, Rank, Moves and Network.",
    "The game ends after the round someone reaches 20 points, or after the last round. Then add 4 for each ability at its top, 2 for each town you hold, and your largest chain of office towns times your Network.",
  };
  float y = r.y + sz.y * 0.11f;
  for (int i = 0; i < 6; i++) {
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.035f, y + sz.y * 0.016f), sz.y * 0.007f, 12, cw_rgba(0.45f, 0.18f, 0.12f, 1));
    wrap(r.x + sz.x * 0.05f, y, r.w - sz.x * 0.09f, sz.y * 0.029f, ink, LINES[i]);
    y += sz.y * (i == 1 || i == 5 ? 0.11f : 0.09f);
  }
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor onto it, to read what it is.    {look} look closer", -1,
                 cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * (prompt ? 0.105f : 0.06f)), sz.y * 0.026f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.06f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

/* ── the band at the foot ─────────────────────────────────────────────
 * Three columns that never run into each other at any length: the round (fixed words) on the left; whose turn, what
 * the choice does and the prompt centred, each shrunk to fit the middle (down to the smallest size) and then cut with
 * "..."; the last event right-aligned beside them, wrapped onto up to three lines, each only as wide as the room the
 * middle row beside it leaves, shrunk and then cut the same way. Every box drawn goes to SV.foot (sm.foot). */
#define FOOT_GAP 0.02f /* between columns, of the canvas width */
static void foot_box(int i, float x, float y, float w, float h) {
  float *r = &SV.foot[4 * i];
  r[0] = x, r[1] = y, r[2] = w, r[3] = h;
}
static float line_h(float size) {
  cw_text_style st = { .size = size, .fixed_size = true };
  return cw_font_measure(cw_ui_font_sans(), "Ag", &st).height;
}
/* drop the last character of s (a whole UTF-8 sequence) */
static void chop(char *s) {
  size_t n = strlen(s);
  while (n > 0 && ((unsigned char)s[n - 1] & 0xc0) == 0x80) n--;
  if (n > 0) n--;
  s[n] = 0;
}
/* s cut until s plus "..." fits max_w (the caller's copy) */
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
/* the size at which s fits max_w (from size down to min_size), and s cut if it does not fit even then */
static float fit(char *s, size_t cap, float size, float min_size, float max_w) {
  while (size > min_size && measure(size, s) > max_w) size = fmaxf(min_size, size * 0.96f);
  if (measure(size, s) > max_w) cut_to(s, cap, size, max_w);
  return size;
}
/* the event's words over up to three lines of widths avail[]: 1 when they all fit, 0 when the last line had to be cut */
static int wrap_lines(const char *src, float size, const float *avail, int nl, char lines[][320]) {
  const char *p = src;
  for (int i = 0; i < nl; i++) {
    lines[i][0] = 0;
    while (*p == ' ') p++;
    if (!*p) continue;
    char cur[160] = "";
    while (*p) {
      const char *e = p;
      while (*e && *e != ' ') e++;
      char t[160];
      snprintf(t, sizeof t, "%s%s%.*s", cur, cur[0] ? " " : "", (int)(e - p), p);
      if (measure(size, t) <= avail[i] || !cur[0]) {
        if (!cur[0] && measure(size, t) > avail[i]) break; /* a word wider than the line: cut below */
        snprintf(cur, sizeof cur, "%s", t);
        p = e;
        while (*p == ' ') p++;
      } else break;
    }
    if (!cur[0] && *p) { /* the first word alone is too wide: as much of it as fits */
      snprintf(cur, sizeof cur, "%s", p);
      cut_to(cur, sizeof cur, size, avail[i]);
      while (*p && *p != ' ') p++;
    }
    snprintf(lines[i], 320, "%s", cur);
  }
  while (*p == ' ') p++;
  if (!*p) return 1;
  /* words left over: the last line takes them and is cut */
  char last[480];
  snprintf(last, sizeof last, "%s %s", lines[nl - 1], p);
  cut_to(last, sizeof last, size, avail[nl - 1]);
  size_t ln = strlen(last) < 319 ? strlen(last) : 319; /* (cut_to made it fit a line: far shorter) */
  memcpy(lines[nl - 1], last, ln), lines[nl - 1][ln] = 0;
  return 0;
}
/* the test switch SALTMARK_TEST_FOOT=<n>: words padded out to n characters (the layout check) */
static void foot_pad(char *s, size_t cap) {
  const char *e = cw_test_env("SALTMARK_TEST_FOOT");
  int n = e ? atoi(e) : 0;
  if (n <= 0) return;
  static const char *const MORE = " and on between Stockholm and Visby";
  size_t len = strlen(s), k = 0;
  while ((int)len < n && len + 1 < cap) s[len++] = MORE[k++ % strlen(MORE)];
  s[len] = 0;
}

static void foot_draw(const sm_state *s, int turn, const char *const *names, cw_color ink) {
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  const float min_size = sz.y * 0.0205f, gap = sz.x * FOOT_GAP;
  memset(SV.foot, 0, sizeof SV.foot);
  SV.foot[SM_FOOT_BOXES * 4 + 2] = sz.x, SV.foot[SM_FOOT_BOXES * 4 + 3] = sz.y;
  char line[256];
  /* the left column */
  snprintf(line, sizeof line, "Round %d of %d", s->round > s->rounds ? s->rounds : s->round, s->rounds);
  float lw = text(sz.x * 0.015f, sz.y * 0.88f, sz.y * 0.03f, cw_hex(0xf6e6b8ff), line, 0, 0);
  foot_box(0, sz.x * 0.015f, sz.y * 0.88f, lw, line_h(sz.y * 0.03f));
  snprintf(line, sizeof line, "%d points ends it", SM_WIN_POINTS);
  float lw2 = text(sz.x * 0.015f, sz.y * 0.92f, sz.y * 0.024f, cw_hex(0xd8ccb0ff), line, 0, 0);
  foot_box(1, sz.x * 0.015f, sz.y * 0.92f, lw2, line_h(sz.y * 0.024f));
  float left = sz.x * 0.015f + fmaxf(lw, lw2) + gap;
  /* the middle: centred, at most as wide as the left column allows on both sides, and leaving the event a column */
  float half = fminf(sz.x * 0.5f - left, sz.x * 0.3f);
  static const float ROW_Y[3] = { 0.876f, 0.913f, 0.952f };
  float row_w[3] = { 0, 0, 0 }, row_h[3] = { 0, 0, 0 };
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y * ROW_Y[2]);
  bool over = bk_match_over(SV.g->match);
  if (over) {
    if (SV.g->over_ticks > 240) {
      float ps = sz.y * 0.032f;
      while (ps > min_size && cw_prompt_text_size(f, "{ok} play again", -1, ps).x > 2 * half) ps = fmaxf(min_size, ps * 0.96f);
      cw_vec2 b = cw_prompt_text(f, "{ok} play again", -1, at, ps, ink, CW_ALIGN_CENTER);
      row_w[2] = b.x, row_h[2] = b.y;
    }
  } else if (turn >= 0) {
    bool cpu = sm_game_is_cpu(SV.g, turn);
    phase_words(s, line, sizeof line);
    foot_pad(line, sizeof line);
    float ps = fit(line, sizeof line, sz.y * 0.027f, min_size, 2 * half);
    row_w[0] = text(sz.x * 0.5f, sz.y * ROW_Y[0], ps, rgb(SM_SEAT_RGB[turn], 1), line, 1, sz.y * 0.002f), row_h[0] = line_h(ps);
    int tg = bk_select_target(SV.g->sel, turn);
    bk_move m = tg >= 0 ? SV.g->tmove[tg] : BK_MOVE_NONE;
    if (m != BK_MOVE_NONE) {
      choice_words(s, turn, m, line, sizeof line);
      foot_pad(line, sizeof line);
      float cs = fit(line, sizeof line, sz.y * 0.027f, min_size, 2 * half);
      row_w[1] = text(sz.x * 0.5f, sz.y * ROW_Y[1], cs, cw_hex(0xf4e7c8ff), line, 1, 0), row_h[1] = line_h(cs);
    }
    if (cpu) {
      snprintf(line, sizeof line, "%s is thinking", names[turn]);
      float ts = fit(line, sizeof line, sz.y * 0.028f, min_size, 2 * half);
      row_w[2] = text(sz.x * 0.5f, sz.y * ROW_Y[2], ts, rgb(SM_SEAT_RGB[turn], 1), line, 1, 0), row_h[2] = line_h(ts);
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
  /* the event: right-aligned at the band's right edge, each line beside the middle rows it lies next to */
  if (!(SV.event[0] && SV.event_age < 6 && SV.event_seat >= 0)) return;
  char ev[256];
  snprintf(ev, sizeof ev, "%s", SV.event);
  foot_pad(ev, sizeof ev);
  SV.foot[SM_FOOT_BOXES * 4 + 1] = measure(sz.y * 0.025f, ev); /* (how wide it drew on one line before) */
  const float right = sz.x * 0.985f, top = sz.y * 0.878f, bottom = sz.y * 0.995f;
  char lines[3][320];
  float size = sz.y * 0.025f, lh = 0, avail[3];
  int nl = 0;
  for (;;) {
    lh = line_h(size) * 1.02f;
    nl = 0;
    for (int i = 0; i < 3 && top + lh * (float)(i + 1) <= bottom; i++) {
      float y0 = top + lh * (float)i, y1 = y0 + lh, from = sz.x * 0.5f; /* (the right half: the middle rows are centred) */
      for (int r = 0; r < 3; r++) /* a middle row beside this line: the line starts past it */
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
      float w = text(right, top + lh * (float)i, size, rgb(SM_SEAT_RGB[SV.event_seat], 1), lines[i], 2, sz.y * 0.002f);
      foot_box(5 + i, right - w, top + lh * (float)i, w, line_h(size));
      used = i + 1;
    }
  SV.foot[SM_FOOT_BOXES * 4] = (float)used;
}

static void draw_results(const char *const *names) {
  const sm_state *s = sm_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.2f, sz.y * 0.24f, sz.x * 0.6f, sz.y * (0.2f + 0.075f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.1f, 0.075f, 0.05f, 0.93f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  int8_t o[SM_MAX_P];
  sm_standing(s, o);
  char line[96];
  snprintf(line, sizeof line, "%s wins", names[o[0]]);
  text(sz.x * 0.5f, r.y + sz.y * 0.025f, sz.y * 0.055f, rgb(SM_SEAT_RGB[o[0]], 1), line, 1, 0);
  static const char *const COLS[5] = { "points", "abilities", "towns", "network", "total" };
  for (int c = 0; c < 5; c++) text(r.x + r.w * (0.4f + 0.13f * (float)c), r.y + sz.y * 0.11f, sz.y * 0.024f, cw_hex(0xd8c8a8ff), COLS[c], 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.155f + 0.075f * (float)k);
    text(r.x + r.w * 0.05f, y, sz.y * 0.036f, rgb(SM_SEAT_RGB[p], 1), names[p], 0, 0);
    sm_breakdown b = sm_score_breakdown(s, p);
    int v[5] = { b.points, b.abilities, b.towns, b.network, b.total };
    for (int c = 0; c < 5; c++) {
      snprintf(line, sizeof line, c == 0 || c == 4 ? "%d" : "+%d", v[c]);
      text(r.x + r.w * (0.4f + 0.13f * (float)c), y, sz.y * 0.036f, c == 4 ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void sm_view_hud(float dt, bool help, const char *const *names) {
  (void)dt;
  if (!SV.g->match) return;
  const sm_state *s = sm_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  draw_labels();
  draw_panels(names);
  bk_gain(&SV.deltas, BK_SEAL);
  bk_deltas_draw(&SV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  int turn = bk_match_turn(SV.g->match);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  /* the band at the foot: the round on the left, whose turn, what the choice does and the prompt in the middle, the last
   * thing that happened on the right (foot_draw keeps them apart) */
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f), cw_rgba(0.07f, 0.05f, 0.035f, 0.82f));
  foot_draw(s, turn, names, ink);
  if (bk_match_over(SV.g->match)) draw_results(names);
  sm_tips_draw(dt, help);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}

void sm_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
