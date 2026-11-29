/* Saltmark HUD and painted faces (view_internal.h): the plaques, the seat panels, the town names, prompts, the
 * how-to-play card and the results. Plain words for players; prompts name actions, never buttons. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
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
static cw_rect panel_rect(int seat) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float gap = sz.x * 0.008f, w = (sz.x * 0.976f - gap * 3) / 4, x0 = sz.x * 0.012f;
  return cw_rect_make(x0 + (float)seat * (w + gap), sz.y * 0.008f, w, sz.y * 0.152f);
}
cw_vec2 sm_hud_panel_point(int seat) {
  cw_rect r = panel_rect(seat);
  return cw_v2(r.x + r.w * 0.86f, r.y + r.h * 1.12f);
}

static void draw_panels(const char *const *names) {
  const sm_state *s = sm_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = bk_match_turn(SV.g->match);
  /* no word smaller than 22 px at 1080p */
  const float small = sz.y * 0.0205f;
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p);
    float u = r.h;
    bool now = p == turn && !bk_match_over(SV.g->match);
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.1f, 0.075f, 0.05f, now ? 0.92f : 0.8f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.025f, 6, rgb(SM_SEAT_RGB[p], 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.05f, r.y + u * 0.1f, u * 0.04f, u * 0.8f), rgb(SM_SEAT_RGB[p], 1));
    const sm_player *pl = &s->p[p];
    char line[96];
    const bk_seat *st = &SV.g->seat[p];
    /* the name and the points */
    snprintf(line, sizeof line, "%s%s", names[p], st->kind == BK_SEAT_CPU ? (st->level == 0 ? "  Easy" : st->level == 1 ? "  Normal" : "  Hard") : "");
    text(r.x + u * 0.15f, r.y + u * 0.04f, u * 0.165f, rgb(SM_SEAT_RGB[p], 1), line, 0, u * 0.01f);
    snprintf(line, sizeof line, "%d", bk_counter_value(&SV.points[p]));
    float pw = text(r.x + r.w - u * 0.06f, r.y - u * 0.01f, u * 0.25f, cw_hex(0xf6e6b8ff), line, 2, 0);
    sm_hud_icon(7, cw_v2(r.x + r.w - u * 0.06f - pw - u * 0.12f, r.y + u * 0.15f), u * 0.18f, CW_WHITE);
    /* abilities: five columns, each an emblem and its value over its name */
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
      sm_hud_icon(a, cw_v2(x0 + iw * 0.5f, r.y + u * 0.42f), iw, top ? cw_hex(0xffd860ff) : cw_hex(0xe8dcc0ff));
      text(x0 + iw + gap, r.y + u * 0.3f, u * 0.2f, c, line, 0, 0);
      text(cx, r.y + u * 0.535f, small, top ? cw_hex(0xffd860ff) : cw_hex(0xcfc2a4ff), SM_AB_NAMES[a], 1, 0);
      if (a > 0) /* a hairline between the columns, so each name reads as its own */
        cw_r2d_rect(cw_rect_make(cx - cw * 0.5f, r.y + u * 0.3f, u * 0.008f, u * 0.4f), cw_rgba(0.85f, 0.75f, 0.55f, 0.35f));
    }
    /* traders ready, at home, offices */
    float y = r.y + u * 0.75f;
    sm_hud_icon(5, cw_v2(r.x + u * 0.23f, y + small * 0.62f), small * 1.1f, rgb(SM_SEAT_RGB[p], 1));
    snprintf(line, sizeof line, "%d ready", pl->supply);
    float w1 = text(r.x + u * 0.33f, y, small, CW_WHITE, line, 0, 0);
    snprintf(line, sizeof line, "%d at home", pl->reserve);
    float w2 = text(r.x + u * 0.33f + w1 + u * 0.14f, y, small, cw_hex(0xd8ccb0ff), line, 0, 0);
    float ox = r.x + u * 0.33f + w1 + w2 + u * 0.3f;
    sm_hud_icon(6, cw_v2(ox, y + small * 0.55f), small * 1.1f, rgb(SM_SEAT_RGB[p], 1));
    snprintf(line, sizeof line, "%d office%s", sm_offices(s, p), sm_offices(s, p) == 1 ? "" : "s");
    text(ox + small * 0.8f, y, small, CW_WHITE, line, 0, 0);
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
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.06f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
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
  cw_font f = cw_ui_font_sans();
  draw_labels();
  draw_panels(names);
  bk_deltas_draw(&SV.deltas, f, sz.y * 0.04f);
  int turn = bk_match_turn(SV.g->match);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  /* the band at the foot: the last thing that happened, what the cursor's choice does, the prompt */
  cw_r2d_rect(cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f), cw_rgba(0.07f, 0.05f, 0.035f, 0.82f));
  char line[200];
  snprintf(line, sizeof line, "Round %d of %d", s->round > s->rounds ? s->rounds : s->round, s->rounds);
  text(sz.x * 0.015f, sz.y * 0.88f, sz.y * 0.03f, cw_hex(0xf6e6b8ff), line, 0, 0);
  int lead = 0;
  for (int p = 0; p < s->players; p++) lead = s->p[p].points > lead ? s->p[p].points : lead;
  snprintf(line, sizeof line, "%d points ends it", SM_WIN_POINTS);
  text(sz.x * 0.015f, sz.y * 0.92f, sz.y * 0.024f, cw_hex(0xd8ccb0ff), line, 0, 0);
  if (SV.event[0] && SV.event_age < 6 && SV.event_seat >= 0)
    text(sz.x * 0.985f, sz.y * 0.88f, sz.y * 0.025f, rgb(SM_SEAT_RGB[SV.event_seat], 1), SV.event, 2, sz.y * 0.002f);
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y * 0.955f);
  if (bk_match_over(SV.g->match)) {
    draw_results(names);
    if (SV.g->over_ticks > 240) cw_prompt_text(f, "{ok} play again", -1, at, sz.y * 0.032f, ink, CW_ALIGN_CENTER);
  } else if (turn >= 0) {
    bool cpu = sm_game_is_cpu(SV.g, turn);
    phase_words(s, line, sizeof line);
    text(sz.x * 0.5f, sz.y * 0.876f, sz.y * 0.027f, rgb(SM_SEAT_RGB[turn], 1), line, 1, sz.y * 0.002f);
    int tg = bk_select_target(SV.g->sel, turn);
    bk_move m = tg >= 0 ? SV.g->tmove[tg] : BK_MOVE_NONE;
    if (m != BK_MOVE_NONE) {
      choice_words(s, turn, m, line, sizeof line);
      text(sz.x * 0.5f, sz.y * 0.913f, sz.y * 0.027f, cw_hex(0xf4e7c8ff), line, 1, 0);
    }
    if (cpu) {
      snprintf(line, sizeof line, "%s is thinking", names[turn]);
      text(sz.x * 0.5f, sz.y * 0.952f, sz.y * 0.028f, rgb(SM_SEAT_RGB[turn], 1), line, 1, 0);
    } else {
      cw_prompt_text(f, prompt_for(s), turn, at, sz.y * 0.028f, ink, CW_ALIGN_CENTER);
    }
  }
  if (help) draw_help(sz, true);
}

void sm_view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
