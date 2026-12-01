/* Sunpeak Trail tooltips (boardkit/bk_tip.h): every thing on the map and in the HUD in words, whatever the pad cursor
 * is on or the pointer rests on.
 *
 * The inventory (kinds):
 *   card      a card in the hand of the explorer to move, or a cave find beside it: its terrain and strength (or coins,
 *             or what the action does), single use or not, what it pays toward a buy, what a confirm does now (its
 *             face, close up)
 *   market    a card in one of the six market places: what it does, its price, how many are left, whether it can be
 *             bought now (its face, close up)
 *   reserve   a card in the reserve under the market: the same, and whether the reserve is open (its face, close up)
 *   hex       a hex of the map: its terrain and what it takes to enter (strength, cards to discard or remove), a cave's
 *             finds, the terrace, who stands on it, and what a confirm does when it is a choice now
 *   barrier   a standing barrier between two pieces: what opens it (a card of its terrain and strength, or cards
 *             discarded for a rockfall), and that its opener keeps it
 *   plate     an end-of-turn plate (end the turn, keep the hand and end, back, done removing): what it does
 *   explorer  an explorer's row in the panel on the left: who plays it, hexes to go, barriers kept, cards owned
 *   openhand  the open hand in an explorer's row: every card in it, by name and strength
 *   round     the panel's head: the round and the route
 *   route     the route at a glance: where each explorer is, the barriers and caves still standing
 * Cards are drawn as the hand draws them, scaled up (view_card_close), for the close-up. Rects come from layout.h in
 * stage units (1280 x 720) and go onto the canvas through the stage transform; map things are projected through the
 * camera each frame. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/shell.h"
#include "layout.h"
#include "view.h"

static const char *const KINDS[] = { "card", "market", "reserve", "hex", "barrier", "plate", "explorer", "openhand", "round", "route", NULL };
static const char *const FACES[] = { "card", "market", "reserve", NULL };

enum {
  R_HEX0 = 0,
  R_BAR0 = R_HEX0 + SP_MAX_HEX,
  R_MKT0 = R_BAR0 + SP_MAX_BLOCKS,
  R_RES0 = R_MKT0 + SP_MARKET,
  R_RES_N = 10,
  R_HAND0 = R_RES0 + R_RES_N,
  R_HAND_N = 16,
  R_SEAT0 = R_HAND0 + R_HAND_N,
  R_OPEN0 = R_SEAT0 + SP_MAX_P,
  R_ROUND = R_OPEN0 + SP_MAX_P,
  R_ROUTE,
  R_COUNT
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "sunpeaktrail: too many tooltip regions");

static struct {
  bk_tip *tip;
  tg_game *g;
  /* the card each face shows (thing -> card type, price, left), set by describe for the face painter */
  int face_type, face_price, face_left;
} T;

static const char *kind_word(int k) {
  static const char *const W[] = { "Jungle", "Water", "Coin", "Wild", "Action" };
  return k >= 0 && k <= SP_K_ACTION ? W[k] : "?";
}

/* ── the stage and the camera onto the canvas ── */
static cw_rect stage_rect(float x, float y, float w, float h) {
  cw_vec2 a = tg_stage(T.g, x, y);
  float u = T.g->st_u > 0 ? T.g->st_u : 1;
  return (cw_rect){ a.x, a.y, w * u, h * u };
}
static cw_rect world_box(t3_vec3 c, float hx, float hz) {
  cw_vec2 p[4] = { tg_project(T.g, (t3_vec3){ c.x - hx, c.y, c.z }), tg_project(T.g, (t3_vec3){ c.x + hx, c.y, c.z }),
                   tg_project(T.g, (t3_vec3){ c.x, c.y, c.z - hz }), tg_project(T.g, (t3_vec3){ c.x, c.y, c.z + hz }) };
  float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
  for (int i = 1; i < 4; i++) x0 = fminf(x0, p[i].x), x1 = fmaxf(x1, p[i].x), y0 = fminf(y0, p[i].y), y1 = fmaxf(y1, p[i].y);
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}
/* a map point is on the open part of the screen (not under a HUD panel, on the canvas) */
static bool open_point(cw_vec2 canvas) {
  cw_vec2 sz = cw_r2d_canvas_size();
  if (canvas.x < 0 || canvas.y < 0 || canvas.x >= sz.x || canvas.y >= sz.y) return false;
  return !view_under_panel(tg_unstage(T.g, canvas));
}

/* ── the target that stands for a region (the same thing as a choice now), or -1 ── */
static int target_of(int kind, int value, int extra) {
  for (int i = 0; i < T.g->ntargets; i++) {
    const tg_target *t = &T.g->target[i];
    if (t->kind == kind && t->value == value && ((kind != TG_MARKET && kind != TG_RESERVE) || t->extra == extra)) return i;
  }
  return -1;
}
static int hand_target(int index) {
  for (int i = 0, seen = 0; i < T.g->ntargets; i++)
    if (T.g->target[i].kind == TG_CARD) {
      if (seen == index) return i;
      seen++;
    }
  return -1;
}
static void say_action(int target, bk_tip_text *t) {
  if (target < 0 || T.g->turn < 0 || tg_cpu(T.g, T.g->turn)) return;
  char line[200];
  view_target_words(T.g, &T.g->target[target], line, sizeof line);
  if (line[0]) bk_tip_line(t, "%s", line);
}

/* ── cards ── */
/* a card's rule in words, from the card table the rules read (SP_CARDS: kind, power, draw, trash, guide): what playing it
 * does, with every number. The tooltip, the close look and the rules check (tips_rules_audit) all use this. */
static void card_rule(int type, char *buf, size_t cap) {
  const sp_card *c = &SP_CARDS[type];
  switch (c->kind) {
  case SP_K_JUNGLE: snprintf(buf, cap, "Jungle %d: one move across jungle hexes whose strengths add up to %d or less", c->power, c->power); break;
  case SP_K_WATER: snprintf(buf, cap, "Water %d: one move across water hexes whose strengths add up to %d or less", c->power, c->power); break;
  case SP_K_COIN:
    snprintf(buf, cap, "%d coin%s toward a buy, or one move into villages whose strengths add up to %d or less", c->power, c->power == 1 ? "" : "s", c->power);
    break;
  case SP_K_WILD: snprintf(buf, cap, "Any terrain %d: pick jungle, water or village for one move of strength %d", c->power, c->power); break;
  default:
    if (c->guide) snprintf(buf, cap, "Move %d hex onto any open hex next to you, whatever it needs", c->guide);
    else if (c->trash) snprintf(buf, cap, "Draw %d card%s, then remove up to %d card%s from your deck for good", c->draw, c->draw == 1 ? "" : "s", c->trash, c->trash == 1 ? "" : "s");
    else snprintf(buf, cap, "Draw %d card%s", c->draw, c->draw == 1 ? "" : "s");
    break;
  }
}
/* the rules check's control: SUNPEAKTRAIL_TIP_DROP_RULE=<card type> leaves that card's rule out of its tooltip */
static int drop_rule(void) {
  const char *v = cw_test_env("SUNPEAKTRAIL_TIP_DROP_RULE");
  return v && *v ? atoi(v) : -1;
}
static void say_card_body(int type, bk_tip_text *t) {
  const sp_card *c = &SP_CARDS[type];
  if (type >= SP_FIRST_FIND) bk_tip_line(t, "A cave find: kept beside the hand, used once");
  char rule[112];
  card_rule(type, rule, sizeof rule);
  if (type != drop_rule()) bk_tip_line(t, "%s", rule);
  if (c->single && type < SP_FIRST_FIND) bk_tip_line(t, "Single use: it leaves the game once played");
  int half = sp_card_half(type);
  if (c->kind != SP_K_COIN) bk_tip_line(t, half % 2 ? "Pays half a coin toward a buy" : "Pays %d coin%s toward a buy", half / 2, half / 2 == 1 ? "" : "s");
}
static void say_hand(int index, int target, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  int p = s->cur, i = 0;
  for (int z = 0; z < 2; z++)
    for (int ty = 0; ty < SP_NCARDS; ty++)
      for (int k = 0; k < s->zone[p][z ? Z_TRAY : Z_HAND][ty]; k++, i++) {
        if (i != index) continue;
        char nm[32];
        t->kind = "card";
        t->accent = bk_seat_color(p);
        bk_tip_title(t, "%s", SP_CARDS[ty].name);
        say_card_body(ty, t);
        bk_tip_line(t, "In %s's hand", view_who_name(T.g, p, nm, sizeof nm));
        say_action(target, t);
        T.face_type = ty, T.face_price = 0, T.face_left = 0;
        t->face_aspect = LY_CARD_W / LY_CARD_H;
        return;
      }
  t->absent = true;
}
static void say_market(int type, bool reserve, int target, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  t->kind = reserve ? "reserve" : "market";
  bk_tip_title(t, "%s%s", SP_CARDS[type].name, reserve ? " (reserve)" : "");
  say_card_body(type, t);
  bk_tip_line(t, "Costs %d coins; %d left in its stack", SP_CARDS[type].cost, s->stock[type]);
  if (reserve && !sp_reserve_open(s)) bk_tip_line(t, "The reserve opens once a market stack sells out");
  say_action(target, t);
  T.face_type = type, T.face_price = SP_CARDS[type].cost, T.face_left = s->stock[type];
  t->face_aspect = LY_CARD_W / LY_CARD_H;
}

/* ── the map ── */
static void say_hex(int h, int target, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  const sp_map *m = sp_map_get(s->map);
  if (h < 0 || h >= m->nhex) { t->absent = true; return; }
  const sp_hex *e = &m->hex[h];
  t->kind = "hex";
  switch (e->kind) {
  case SP_JUNGLE: case SP_WATER: case SP_VILLAGE: {
    const char *what = e->kind == SP_JUNGLE ? "a jungle card" : e->kind == SP_WATER ? "a water card" : "a coin card";
    bk_tip_title(t, "%s%s, strength %d", e->kind == SP_JUNGLE ? "Jungle" : e->kind == SP_WATER ? "Water" : "Village", e->start != SP_NO ? " (the landing)" : "", e->need);
    bk_tip_line(t, "Enter with %s (or a wild card) of %d or more, counting every hex of the move", what, e->need);
    break;
  }
  case SP_RUBBLE:
    bk_tip_title(t, "Rubble, %d", e->need);
    bk_tip_line(t, "Climb it by discarding %d card%s from your hand", e->need, e->need == 1 ? "" : "s");
    break;
  case SP_CAMP:
    bk_tip_title(t, "Camp, %d", e->need);
    bk_tip_line(t, "Step in by removing %d card%s from your deck for good", e->need, e->need == 1 ? "" : "s");
    break;
  case SP_MOUNTAIN:
    bk_tip_title(t, "Mountain");
    bk_tip_line(t, "Nobody can enter it: go round");
    break;
  case SP_CAVE: {
    int c = e->cave;
    bk_tip_title(t, "Cave");
    bk_tip_line(t, "Nobody can enter it. End a move next to it to take its top find (once a turn)");
    if (c != SP_NO && s->cave_left[c] > 0) {
      int top = s->cave_find[c][SP_CAVE_FINDS - s->cave_left[c]];
      char rule[112];
      card_rule(top, rule, sizeof rule);
      bk_tip_line(t, "%d find%s left; the top one is %s, used once:", s->cave_left[c], s->cave_left[c] == 1 ? "" : "s", SP_CARDS[top].name);
      if (top != drop_rule()) bk_tip_line(t, "%s", rule);
      T.face_type = top, T.face_price = 0, T.face_left = 0;
      t->face_aspect = LY_CARD_W / LY_CARD_H;
    } else bk_tip_line(t, "Empty: every find has been taken");
    break;
  }
  default:
    bk_tip_title(t, "The sun terrace");
    bk_tip_line(t, "Reach it and the round is played out; of those here, the most barriers kept wins");
    break;
  }
  char who[112] = "";
  size_t n = 0;
  for (int p = 0; p < s->players; p++)
    if (s->pos[p] == h) {
      char nm[32];
      n += (size_t)snprintf(who + n, sizeof who - n, "%s%s", n ? ", " : "", view_who_name(T.g, p, nm, sizeof nm));
      if (n >= sizeof who) break;
    }
  if (who[0]) bk_tip_line(t, "Here: %s", who);
  say_action(target, t);
}
static void say_barrier(int b, int target, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  const sp_map *m = sp_map_get(s->map);
  if (b < 0 || b >= m->nblocks || s->block_owner[b]) { t->absent = true; return; }
  const sp_block *k = &m->block[b];
  t->kind = "barrier";
  if (k->kind == SP_RUBBLE) {
    bk_tip_title(t, "Rockfall, %d", k->need);
    bk_tip_line(t, "Clear it from the hex beside it by discarding %d card%s", k->need, k->need == 1 ? "" : "s");
  } else {
    bk_tip_title(t, "%s barrier, %d", k->kind == SP_JUNGLE ? "Jungle" : k->kind == SP_WATER ? "Water" : "Village", k->need);
    bk_tip_line(t, "Open it from the hex beside it with one %s card (or a wild card) of %d or more", k->kind == SP_JUNGLE ? "jungle" : k->kind == SP_WATER ? "water" : "coin", k->need);
  }
  bk_tip_line(t, "It closes the border between two pieces until someone opens it");
  bk_tip_line(t, "The opener keeps it: at the terrace, the most barriers kept wins");
  say_action(target, t);
}
static void say_plate(int target, bk_tip_text *t) {
  const tg_target *tt = &T.g->target[target];
  t->kind = "plate";
  bk_tip_title(t, "%s", tt->value == PL_END ? "End turn" : tt->value == PL_KEEP ? "Keep hand, end" : tt->value == PL_BACK ? "Back" : "Done");
  char line[200];
  view_target_words(T.g, tt, line, sizeof line);
  bk_tip_line(t, "%s", line);
  if (!tt->on) bk_tip_line(t, "Not open now");
}

/* ── the panel on the left ── */
static void say_explorer(int p, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  if (p >= s->players) { t->absent = true; return; }
  char nm[32], tag[24];
  t->kind = "explorer";
  t->accent = bk_seat_color(p);
  bk_tip_title(t, "%s (%s)%s", view_who_name(T.g, p, nm, sizeof nm), view_who_tag(T.g, p, tag, sizeof tag), p == s->cur && !T.g->over ? ", to move" : "");
  if (s->done[p]) bk_tip_line(t, "At the sun terrace");
  else bk_tip_line(t, "%d hexes to go to the terrace", sp_goal_distance(s, p));
  bk_tip_line(t, "%d barrier%s kept (strength %d in all): the tie-break at the terrace", s->blocks_won[p], s->blocks_won[p] == 1 ? "" : "s", s->block_value[p]);
  bk_tip_line(t, "%d cards owned: %d in hand, %d to draw, %d discarded", sp_owned(s, p) + sp_count(s, p, Z_TRAY), sp_count(s, p, Z_HAND) + sp_count(s, p, Z_TRAY),
              sp_count(s, p, Z_DECK), sp_count(s, p, Z_DISC));
}
static void say_openhand(int p, bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  if (p >= s->players) { t->absent = true; return; }
  char nm[32], line[112] = "";
  size_t n = 0;
  t->kind = "openhand";
  t->accent = bk_seat_color(p);
  bk_tip_title(t, "%s's hand (open)", view_who_name(T.g, p, nm, sizeof nm));
  for (int z = 0; z < 2; z++)
    for (int ty = 0; ty < SP_NCARDS; ty++) {
      int c = s->zone[p][z ? Z_TRAY : Z_HAND][ty];
      if (!c) continue;
      char item[64];
      if (c > 1) snprintf(item, sizeof item, "%d %s (%s)%s", c, SP_CARDS[ty].name, SP_CARDS[ty].text, z ? ", finds" : "");
      else snprintf(item, sizeof item, "%s (%s)%s", SP_CARDS[ty].name, SP_CARDS[ty].text, z ? ", a find" : "");
      if (n + strlen(item) + 2 >= 100 && line[0]) {
        bk_tip_line(t, "%s", line);
        line[0] = 0, n = 0;
      }
      n += (size_t)snprintf(line + n, sizeof line - n, "%s%s", n ? ", " : "", item);
    }
  if (line[0]) bk_tip_line(t, "%s", line);
  if (!t->nlines) bk_tip_line(t, "No cards in hand now");
}
static void say_round(bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  const sp_map *m = sp_map_get(s->map);
  t->kind = "round";
  bk_tip_title(t, "Round %d on %s", s->round + 1, m->name);
  bk_tip_line(t, "%s", m->blurb);
  bk_tip_line(t, "A round: every explorer takes one turn. Once someone reaches the terrace, the round is played out");
}
static void say_route(bk_tip_text *t) {
  const sp_state *s = &T.g->shown;
  const sp_map *m = sp_map_get(s->map);
  t->kind = "route";
  bk_tip_title(t, "The route at a glance");
  bk_tip_line(t, "From the landing on the left to the terrace (the sun) on the right; dots are the explorers");
  int standing = 0, caves = 0;
  for (int b = 0; b < m->nblocks; b++) standing += !s->block_owner[b];
  for (int c = 0; c < m->ncaves; c++) caves += s->cave_left[c] > 0;
  bk_tip_line(t, "%d barrier%s still standing, %d cave%s with finds", standing, standing == 1 ? "" : "s", caves, caves == 1 ? "" : "s");
  char line[112];
  size_t n = 0;
  for (int p = 0; p < s->players && n < sizeof line; p++) {
    char nm[32];
    n += (size_t)snprintf(line + n, sizeof line - n, "%s%s %d", p ? ", " : "", view_who_name(T.g, p, nm, sizeof nm), s->done[p] ? 0 : sp_goal_distance(s, p));
  }
  bk_tip_line(t, "Hexes to go: %s", line);
}

static bool describe(int thing, bk_tip_text *t, void *user);
/* the close-up: describe says which card a thing shows (the sweep describes every thing each frame, so ask again) */
static void face(int thing, cw_rect r, void *user) {
  bk_tip_text x;
  memset(&x, 0, sizeof x);
  describe(thing, &x, user);
  if (T.face_type >= 0) view_card_close(T.face_type, r, T.face_price, T.face_left);
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  tg_game *g = T.g;
  if (!g->match) { t->absent = true; return false; }
  T.face_type = -1;
  if (thing < BK_TIP_REGION) {
    if (thing >= g->ntargets) { t->absent = true; return false; }
    const tg_target *tt = &g->target[thing];
    switch (tt->kind) {
    case TG_CARD: {
      int index = 0;
      for (int i = 0; i < thing; i++) index += g->target[i].kind == TG_CARD;
      say_hand(index, thing, t);
      break;
    }
    case TG_MARKET: say_market(tt->value, false, thing, t); break;
    case TG_RESERVE: say_market(tt->value, true, thing, t); break;
    case TG_HEX: say_hex(tt->value, thing, t); break;
    case TG_BARRIER: say_barrier(tt->value, thing, t); break;
    case TG_PLATE: say_plate(thing, t); break;
    default: t->absent = true; return false; /* the setup card: tooltips hide while it shows */
    }
  } else {
    const sp_state *s = &g->shown;
    int r = thing - BK_TIP_REGION;
    if (r < R_BAR0) say_hex(r - R_HEX0, target_of(TG_HEX, r - R_HEX0, 0), t);
    else if (r < R_MKT0) say_barrier(r - R_BAR0, target_of(TG_BARRIER, r - R_BAR0, 0), t);
    else if (r < R_RES0) {
      int i = r - R_MKT0;
      if (s->market[i] < 0) { t->absent = true; return false; }
      say_market(s->market[i], false, target_of(TG_MARKET, s->market[i], i), t);
    } else if (r < R_HAND0) {
      int want = r - R_RES0, k = 0, type = -1;
      for (int ty = SP_FIRST_MARKET; ty <= SP_LAST_MARKET && type < 0; ty++) {
        bool in = false;
        for (int i = 0; i < SP_MARKET; i++) in |= s->market[i] == ty;
        if (in || !s->stock[ty]) continue;
        if (k++ == want) type = ty;
      }
      if (type < 0) { t->absent = true; return false; }
      say_market(type, true, target_of(TG_RESERVE, type, want), t);
    } else if (r < R_SEAT0) say_hand(r - R_HAND0, hand_target(r - R_HAND0), t);
    else if (r < R_OPEN0) say_explorer(r - R_SEAT0, t);
    else if (r < R_ROUND) say_openhand(r - R_OPEN0, t);
    else if (r == R_ROUND) say_round(t);
    else say_route(t);
  }
  if (t->absent) return false;
  if (thing < BK_TIP_REGION) { /* a choice's whole shape on the canvas, so the box sits beside it, never over it */
    const tg_target *tt = &g->target[thing];
    const sp_state *s = &g->shown;
    const sp_map *m = sp_map_get(s->map);
    switch (tt->kind) {
    case TG_CARD: {
      int index = 0, count = sp_count(s, s->cur, Z_HAND) + sp_count(s, s->cur, Z_TRAY);
      for (int i = 0; i < thing; i++) index += g->target[i].kind == TG_CARD;
      t->bounds = stage_rect(ly_hand_x(index, count), LY_HAND_Y - 14, ly_hand_w(count), LY_CARD_H + 14);
      break;
    }
    case TG_MARKET: t->bounds = stage_rect(ly_mkt_x(tt->extra), ly_mkt_y(tt->extra), LY_MKT_W, LY_MKT_H); break;
    case TG_RESERVE: t->bounds = stage_rect(ly_res_x(tt->extra), ly_res_y(tt->extra), LY_MKT_W, LY_RES_H); break;
    case TG_HEX: t->bounds = world_box(ly_hex(m, tt->value), 0.8f, 0.8f); break;
    case TG_BARRIER: t->bounds = world_box(ly_barrier(m, tt->value), 0.5f, 0.5f); break;
    case TG_PLATE: {
      cw_vec2 c = tg_unstage(g, tt->at);
      t->bounds = stage_rect(c.x - LY_PLATE_W * 0.5f, c.y - LY_PLATE_H * 0.5f, LY_PLATE_W, LY_PLATE_H);
      break;
    }
    default: break;
    }
  }
  if (T.face_type >= 0) t->face = face;
  return true;
}

/* the rules check (with BK_TIP_SWEEP): every card type's tooltip, and every card face on the table now, carries the
 * card's rule in words (card_rule, from SP_CARDS). sunpeaktrail.tip_rules_missing counts those without it. */
static int32_t RULES_MISSING, RULES_CHECKED;
static bool has_line(const bk_tip_text *t, const char *want) {
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], want)) return true;
  return false;
}
static void rules_audit(void) {
  char rule[112];
  for (int ty = 0; ty < SP_NCARDS; ty++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_card_body(ty, &x);
    card_rule(ty, rule, sizeof rule);
    RULES_CHECKED++;
    if (!has_line(&x, rule)) RULES_MISSING++;
  }
  int n = T.g->ntargets;
  for (int th = 0; th < n + R_COUNT; th++) {
    int thing = th < n ? th : BK_TIP_REGION + (th - n);
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    if (!describe(thing, &x, NULL) || T.face_type < 0) continue;
    int ty = T.face_type;
    card_rule(ty, rule, sizeof rule);
    RULES_CHECKED++;
    if (!has_line(&x, rule)) RULES_MISSING++;
  }
}
void tips_init(tg_game *g) {
  T.g = g;
  cw_debug_i32("sunpeaktrail.tip_rules_missing", &RULES_MISSING);
  cw_debug_i32("sunpeaktrail.tip_rules_checked", &RULES_CHECKED);
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 40 });
}

void tips_draw(tg_game *g, float dt) {
  if (!T.tip) return;
  T.g = g;
  bool shown = cw_shell_hud_shown() && !bk_hud_hidden();
  if (!shown || !g->match || g->help || g->over || g->mode == UI_SETUP) { bk_tip_hide(T.tip, dt); return; }
  const sp_state *s = &g->shown;
  const sp_map *m = sp_map_get(s->map);
  const char *sw = cw_test_env("BK_TIP_SWEEP");
  if (sw && strcmp(sw, "0")) rules_audit();
  /* the map: every hex on the open part of the screen, then the standing barriers */
  for (int h = 0; h < m->nhex; h++) { /* boxes as wide as a hex and as deep as its rows: no gaps between them */
    t3_vec3 c = ly_hex(m, h);
    if (!open_point(tg_project(g, c))) continue;
    bk_tip_region(T.tip, R_HEX0 + h, world_box(c, 0.87f, 0.78f));
  }
  for (int b = 0; b < m->nblocks; b++) {
    if (s->block_owner[b]) continue;
    t3_vec3 c = ly_barrier(m, b);
    if (!open_point(tg_project(g, c))) continue;
    bk_tip_region(T.tip, R_BAR0 + b, world_box(c, 0.4f, 0.4f));
  }
  /* the market and the reserve (as hud_market draws them) */
  for (int i = 0; i < SP_MARKET; i++)
    if (s->market[i] >= 0) bk_tip_region(T.tip, R_MKT0 + i, stage_rect(ly_mkt_x(i), ly_mkt_y(i), LY_MKT_W, LY_MKT_H));
  int r = 0;
  for (int ty = SP_FIRST_MARKET; ty <= SP_LAST_MARKET && r < R_RES_N; ty++) {
    bool in = false;
    for (int i = 0; i < SP_MARKET; i++) in |= s->market[i] == ty;
    if (in || !s->stock[ty]) continue;
    bk_tip_region(T.tip, R_RES0 + r, stage_rect(ly_res_x(r), ly_res_y(r), LY_MKT_W, LY_RES_H));
    r++;
  }
  /* the hand of the explorer to move (as hud_hand lays it out) */
  int count = sp_count(s, s->cur, Z_HAND) + sp_count(s, s->cur, Z_TRAY);
  for (int i = 0; i < count && i < R_HAND_N; i++)
    bk_tip_region(T.tip, R_HAND0 + i, stage_rect(ly_hand_x(i, count), LY_HAND_Y - 14, ly_hand_w(count), LY_CARD_H + 14));
  /* the panel on the left: the head, each explorer's row and its open hand, the route */
  float x = 10, y = 10, w = 330, row = 62;
  bk_tip_region(T.tip, R_ROUND, stage_rect(x, y, w, 30));
  for (int p = 0; p < g->players; p++) {
    float ry = y + 32 + row * (float)p;
    bk_tip_region(T.tip, R_SEAT0 + p, stage_rect(x + 4, ry, w - 8, row - 4));
    float hw = w - 74 - 26 * (float)s->blocks_won[p];
    if (sp_count(s, p, Z_HAND) + sp_count(s, p, Z_TRAY) > 0 && hw > 20) bk_tip_region(T.tip, R_OPEN0 + p, stage_rect(x + 44, ry + 24, hw, 28));
  }
  float by = 44 + 62 * (float)g->players, bh = 486 - by;
  if (bh >= 120) bk_tip_region(T.tip, R_ROUTE, stage_rect(10, by, 330, bh));
  /* the person's own hand and the line over it stay clear */
  bool person = g->turn >= 0 && !tg_cpu(g, g->turn);
  if (person && tg_ready(g)) {
    cw_rect lr = view_line_rect();
    bk_tip_keepout(T.tip, stage_rect(lr.x, lr.y, lr.w, lr.h));
    bk_tip_keepout(T.tip, stage_rect(0, LY_HAND_Y - 16, LY_PLATE_X - 4, LY_CANVAS_H - LY_HAND_Y + 16));
  }
  bk_tip_draw(T.tip, g->sel, person ? tg_input_seat(g) : -1, dt);
}
