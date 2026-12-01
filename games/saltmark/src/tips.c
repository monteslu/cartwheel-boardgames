/* Saltmark tooltips (boardkit/bk_tip.h): every thing on the chart and the HUD in words, whatever the pad cursor is on
 * or the pointer rests on.
 *
 * The inventory (kinds):
 *   post     a trading post on a route: empty or whose trader, the route it is on, what placing or pushing does
 *   route    a trade route (its claim seal): its posts and who holds them, what claiming it gives
 *   office   a town's next office square (a claim's reward): the rank it needs, the town's offices and controller
 *   badge    a town's ability badge: the ability, its ladder, what learning it there gives
 *   plaque   a plaque under the board (bring traders, end the turn, stop moving, take a point): what it does now
 *   town     a town's name on the chart: its offices, its controller, its ability, the next square's rank
 *   seat     a seat's panel (name and points): whose, the score so far as the final count would make it
 *   ability  one ability column in a seat's panel: its value now, its ladder, where to learn it
 *   traders  a seat's traders: ready, at home, on the board
 *   offices  a seat's offices: towns controlled, the largest network
 *   round    the round box at the foot: the round, how the game ends
 * No card or tile faces: the plaques carry words only, so there is no close-up (no face kinds). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "view_internal.h"

static const char *const KINDS[] = { "post", "route", "office", "badge", "plaque", "town", "seat", "ability", "traders", "offices", "round", NULL };

/* HUD regions (ids) */
enum {
  R_POST0 = 0,
  R_TOWN0 = R_POST0 + SM_NPOST,
  R_ROUTE0 = R_TOWN0 + SM_NTOWN,
  R_BTN0 = R_ROUTE0 + SM_NROUTE,
  R_BADGE0 = R_BTN0 + LY_BTNS, /* one per town (only towns with an ability give one) */
  R_SEAT0 = R_BADGE0 + SM_NTOWN,
  R_SEAT_FIELDS = 8, /* per seat: the panel, five abilities, traders, offices */
  R_ROUND = R_SEAT0 + SM_MAX_P * R_SEAT_FIELDS,
  R_COUNT,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "saltmark: too many tooltip regions");

static bk_tip *TIP;

static const char *const AB_WHAT[SM_ABILITIES] = {
  "Actions a turn",
  "Traders one Bring traders action brings home",
  "The highest office square rank you may open",
  "Traders one move action picks up and sets down",
  "Your largest network counts this many times at the end",
};
static const char *const BTN_TITLE[LY_BTNS] = { "Bring traders", "End turn", "Stop moving", "Take 1 point" };

static int turn_seat(void) { return SV.g->match && !bk_match_over(SV.g->match) ? bk_match_turn(SV.g->match) : -1; }

static void ladder(int ab, char *buf, size_t cap) {
  size_t n = 0;
  buf[0] = 0;
  for (int l = 0; l < sm_ab_levels(ab) && n < cap; l++) {
    int v = sm_ab_value(ab, l);
    if (ab == SM_AB_INCOME && v >= 99) n += (size_t)snprintf(buf + n, cap - n, "%sall", l ? ", " : "");
    else n += (size_t)snprintf(buf + n, cap - n, "%s%s%d", l ? ", " : "", ab == SM_AB_NETWORK ? "x" : "", v);
  }
}
static void value_words(int ab, int lv, char *buf, size_t cap) {
  int v = sm_ab_value(ab, lv);
  if (ab == SM_AB_INCOME && v >= 99) snprintf(buf, cap, "all");
  else snprintf(buf, cap, "%s%d", ab == SM_AB_NETWORK ? "x" : "", v);
}
/* who holds the posts of a route: "2 Crimson, 1 empty" */
static void route_holders(const sm_state *s, int r, char *buf, size_t cap) {
  int cnt[SM_MAX_P + 1] = { 0 };
  const sm_route_def *d = &SM_ROUTES[r];
  for (int k = d->post0; k < d->post0 + d->npost; k++) cnt[s->post[k] < 0 ? SM_MAX_P : s->post[k]]++;
  size_t n = 0;
  buf[0] = 0;
  for (int p = 0; p <= SM_MAX_P; p++)
    if (cnt[p] && n < cap) n += (size_t)snprintf(buf + n, cap - n, "%s%d %s", n ? ", " : "", cnt[p], p == SM_MAX_P ? "empty" : SM_SEAT_NAMES[p]);
}

static void say_post(const sm_state *s, int k, bk_tip_text *t) {
  int r = SM_POST_ROUTE[k], o = s->post[k], me = turn_seat();
  const sm_route_def *d = &SM_ROUTES[r];
  char h[96];
  t->kind = "post";
  if (o >= 0) {
    t->accent = cw_hex((SM_SEAT_RGB[o] << 8) | 0xff);
    bk_tip_title(t, "%s's trader", SM_SEAT_NAMES[o]);
  } else bk_tip_title(t, "Empty trading post");
  bk_tip_line(t, "On the route between %s and %s (post %d of %d)", SM_TOWNS[d->a].name, SM_TOWNS[d->b].name, k - d->post0 + 1, d->npost);
  if (o < 0) bk_tip_line(t, "Place a trader from your supply here: 1 action");
  else if (me >= 0 && o != me) bk_tip_line(t, "Push it aside: 1 action and %d of your traders; %s sets it down nearby and gets 1 more", SM_PUSH_COST, SM_SEAT_NAMES[o]);
  else bk_tip_line(t, "Move it with a move action, or claim the route once you hold every post");
  route_holders(s, r, h, sizeof h);
  bk_tip_line(t, "Posts on this route: %s", h);
}

static void say_route(const sm_state *s, int r, bk_tip_text *t) {
  const sm_route_def *d = &SM_ROUTES[r];
  char h[96];
  int me = turn_seat();
  t->kind = "route";
  bk_tip_title(t, "Route %s to %s", SM_TOWNS[d->a].name, SM_TOWNS[d->b].name);
  route_holders(s, r, h, sizeof h);
  bk_tip_line(t, "%d trading posts: %s", d->npost, h);
  bk_tip_line(t, "Hold every post to claim it: open an office, learn an ability or take %d point", SM_CLAIM_POINTS);
  bk_tip_line(t, "Claiming also scores %d point in each of its two towns for whoever controls it", SM_CLAIM_POINTS);
  if (me >= 0 && sm_route_claimable(s, r, me)) bk_tip_line(t, "%s can claim it now", SM_SEAT_NAMES[me]);
}

static void town_offices(const sm_state *s, int town, char *buf, size_t cap) {
  size_t n = 0;
  buf[0] = 0;
  for (int p = 0; p < s->players; p++) {
    int c = sm_town_offices(s, town, p);
    if (c && n < cap) n += (size_t)snprintf(buf + n, cap - n, "%s%s %d", n ? ", " : "", SM_SEAT_NAMES[p], c);
  }
  if (!n) snprintf(buf, cap, "none yet");
}

static void say_town(const sm_state *s, int town, bk_tip_text *t, bool square) {
  const sm_town_def *d = &SM_TOWNS[town];
  char h[96];
  int filled = 0, next = sm_town_next_slot(s, town), c = sm_town_controller(s, town), me = turn_seat();
  for (int k = d->slot0; k < d->slot0 + d->nslot; k++) filled += s->slot[k] >= 0;
  if (c >= 0) t->accent = cw_hex((SM_SEAT_RGB[c] << 8) | 0xff);
  if (square) {
    t->kind = "office";
    bk_tip_title(t, "Office in %s", d->name);
    char item[16];
    snprintf(item, sizeof item, "office%d", town);
    if (next >= 0 && !bk_tip_rule_dropped(item)) {
      bk_tip_line(t, "This square needs rank %d", SM_SLOT_RANK[next]);
      if (me >= 0) bk_tip_line(t, "%s's rank: %d", SM_SEAT_NAMES[me], sm_ab_value(SM_AB_RANK, s->p[me].ab[SM_AB_RANK]));
      bk_tip_line(t, "One trader from the claimed route stays here for good");
    }
  } else {
    t->kind = "town";
    bk_tip_title(t, "%s", d->name);
    if (next >= 0) bk_tip_line(t, "Next office square needs rank %d", SM_SLOT_RANK[next]);
    else bk_tip_line(t, "Every office square is filled");
  }
  town_offices(s, town, h, sizeof h);
  bk_tip_line(t, "Offices %d of %d: %s", filled, d->nslot, h);
  if (c >= 0) bk_tip_line(t, "Controlled by %s: %d point here for each claim next to it, %d at the end", SM_SEAT_NAMES[c], SM_CLAIM_POINTS, SM_TOWN_POINTS);
  else bk_tip_line(t, "Nobody controls it yet (most offices does)");
  if (!square && d->ability >= 0) bk_tip_line(t, "Teaches %s", SM_AB_NAMES[d->ability]);
}

static void say_badge(const sm_state *s, int town, bk_tip_text *t) {
  int ab = SM_TOWNS[town].ability, me = turn_seat();
  char lad[64], now[16], nxt[16];
  t->kind = "badge";
  bk_tip_title(t, "%s lesson in %s", SM_AB_NAMES[ab], SM_TOWNS[town].name);
  char item[16];
  snprintf(item, sizeof item, "badge%d", town);
  if (!bk_tip_rule_dropped(item)) { /* the rules check's control leaves these out */
    bk_tip_line(t, "%s", AB_WHAT[ab]);
    ladder(ab, lad, sizeof lad);
    bk_tip_line(t, "Steps: %s", lad);
    bk_tip_line(t, "At the top step: %d points at the end", SM_AB_TOP_POINTS);
  }
  bk_tip_line(t, "Claim a route next to %s and take this instead of an office", SM_TOWNS[town].name);
  if (me >= 0) {
    int lv = s->p[me].ab[ab];
    value_words(ab, lv, now, sizeof now);
    if (lv + 1 < sm_ab_levels(ab)) {
      value_words(ab, lv + 1, nxt, sizeof nxt);
      bk_tip_line(t, "%s: %s now, %s after learning", SM_SEAT_NAMES[me], now, nxt);
    } else bk_tip_line(t, "%s already has it at the top (%s): %d points at the end", SM_SEAT_NAMES[me], now, SM_AB_TOP_POINTS);
  }
}

static void say_plaque(const sm_state *s, int i, bk_tip_text *t) {
  int me = turn_seat();
  t->kind = "plaque";
  bk_tip_title(t, "%s", BTN_TITLE[i]);
  switch (i) {
  case LY_BTN_INCOME: {
    bk_tip_line(t, "1 action: bring traders from home into your supply");
    if (me >= 0) {
      int n = sm_ab_value(SM_AB_INCOME, s->p[me].ab[SM_AB_INCOME]);
      if (n > s->p[me].reserve) n = s->p[me].reserve;
      bk_tip_line(t, "%s would bring %d (%d at home)", SM_SEAT_NAMES[me], n, s->p[me].reserve);
    }
    break;
  }
  case LY_BTN_END:
    bk_tip_line(t, "End the turn now");
    if (me >= 0) bk_tip_line(t, "%d action%s left unused", s->acts, s->acts == 1 ? "" : "s");
    break;
  case LY_BTN_STOP:
    bk_tip_line(t, "Stop moving traders and keep the actions left");
    if (s->phase == SM_PH_MOVEON) bk_tip_line(t, "%d move%s left", s->moves_left, s->moves_left == 1 ? "" : "s");
    break;
  default: bk_tip_line(t, "A claim's reward: %d point instead of an office or an ability", SM_CLAIM_POINTS); break;
  }
}

static void say_seat(const sm_state *s, int p, int field, bk_tip_text *t) {
  const sm_player *pl = &s->p[p];
  const bk_seat *st = &SV.g->seat[p];
  t->accent = cw_hex((SM_SEAT_RGB[p] << 8) | 0xff);
  if (field == 0) {
    sm_breakdown b = sm_score_breakdown(s, p);
    t->kind = "seat";
    bk_tip_title(t, "%s%s", SM_SEAT_NAMES[p], turn_seat() == p ? ", to play" : "");
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
    bk_tip_line(t, "%d point%s so far", pl->points, pl->points == 1 ? "" : "s");
    bk_tip_line(t, "If it ended now: %d (points %d, abilities %d, towns %d, network %d)", b.total, b.points, b.abilities, b.towns, b.network);
  } else if (field <= SM_ABILITIES) {
    int ab = field - 1, lv = pl->ab[ab];
    char now[16], lad[64];
    value_words(ab, lv, now, sizeof now);
    ladder(ab, lad, sizeof lad);
    t->kind = "ability";
    bk_tip_title(t, "%s's %s: %s", SM_SEAT_NAMES[p], SM_AB_NAMES[ab], now);
    bk_tip_line(t, "%s", AB_WHAT[ab]);
    bk_tip_line(t, "Steps: %s%s", lad, lv == sm_ab_levels(ab) - 1 ? " (at the top)" : "");
    bk_tip_line(t, "At the top step: %d points at the end", SM_AB_TOP_POINTS);
    for (int town = 0; town < SM_NTOWN; town++)
      if (SM_TOWNS[town].ability == ab) bk_tip_line(t, "Learn it in %s", SM_TOWNS[town].name);
  } else if (field == SM_ABILITIES + 1) {
    t->kind = "traders";
    bk_tip_title(t, "%s's traders", SM_SEAT_NAMES[p]);
    bk_tip_line(t, "%d ready in the supply: these go on posts", pl->supply);
    bk_tip_line(t, "%d at home: Bring traders moves them to the supply", pl->reserve);
    bk_tip_line(t, "%d on the board", sm_traders_on_board(s, p));
  } else {
    t->kind = "offices";
    bk_tip_title(t, "%s's offices: %d", SM_SEAT_NAMES[p], sm_offices(s, p));
    bk_tip_line(t, "Towns controlled: %d (%d points each at the end)", sm_controlled(s, p), SM_TOWN_POINTS);
    bk_tip_line(t, "Largest network: %d town%s, times the Network ability at the end", sm_network(s, p), sm_network(s, p) == 1 ? "" : "s");
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!SV.g->match) { t->absent = true; return false; }
  const sm_state *s = sm_game_state(SV.g);
  if (thing < BK_TIP_REGION) {
    if (thing >= LY_TARGETS || SV.g->tmove[thing] == BK_MOVE_NONE) { t->absent = true; return false; } /* parked off the table */
    if (thing < LY_T_CLAIM0) say_post(s, thing - LY_T_POST0, t);
    else if (thing < LY_T_OFFICE0) say_route(s, thing - LY_T_CLAIM0, t);
    else if (thing < LY_T_LEARN0) say_town(s, thing - LY_T_OFFICE0, t, true);
    else if (thing < LY_T_BTN0) say_badge(s, thing - LY_T_LEARN0, t);
    else say_plaque(s, thing - LY_T_BTN0, t);
    return true;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_TOWN0) say_post(s, r - R_POST0, t);
  else if (r < R_ROUTE0) say_town(s, r - R_TOWN0, t, false);
  else if (r < R_BTN0) say_route(s, r - R_ROUTE0, t);
  else if (r < R_BADGE0) say_plaque(s, r - R_BTN0, t);
  else if (r < R_SEAT0) say_badge(s, r - R_BADGE0, t);
  else if (r < R_ROUND) say_seat(s, (r - R_SEAT0) / R_SEAT_FIELDS, (r - R_SEAT0) % R_SEAT_FIELDS, t);
  else {
    t->kind = "round";
    bk_tip_title(t, "Round %d of %d", s->round + 1, s->rounds);
    bk_tip_line(t, "The game also ends after the round in which someone reaches %d points or %d towns are full", SM_WIN_POINTS, SM_FULL_TOWNS);
    bk_tip_line(t, "Towns full now: %d", sm_full_towns(s));
  }
  return true;
}

/* the rules check (BK_TIP_RULES=1): every ability badge and ability column says what the ability does, every step of
 * its ladder (sm_ab_value) and the top step's points; every next office square says its rank; the point plaque says
 * its points */
static void rules_check(const sm_state *s) {
  bk_tip_rules_reset();
  char item[16], need[64];
  bk_tip_text t;
  for (int town = 0; town < SM_NTOWN; town++) {
    int ab = SM_TOWNS[town].ability;
    if (ab >= 0) {
      memset(&t, 0, sizeof t);
      say_badge(s, town, &t);
      snprintf(item, sizeof item, "badge%d", town);
      bk_tip_rule_expect(&t, item, AB_WHAT[ab]);
      for (int l = 0; l < sm_ab_levels(ab); l++) {
        int v = sm_ab_value(ab, l);
        if (ab == SM_AB_INCOME && v >= 99) snprintf(need, sizeof need, "steps all");
        else snprintf(need, sizeof need, "steps %d", v);
        bk_tip_rule_expect(&t, item, need);
      }
      snprintf(need, sizeof need, "top %d points", SM_AB_TOP_POINTS), bk_tip_rule_expect(&t, item, need);
    }
    int next = sm_town_next_slot(s, town);
    if (next >= 0) {
      memset(&t, 0, sizeof t);
      say_town(s, town, &t, true);
      snprintf(item, sizeof item, "office%d", town);
      snprintf(need, sizeof need, "needs rank %d", SM_SLOT_RANK[next]), bk_tip_rule_expect(&t, item, need);
    }
  }
  for (int ab = 0; ab < SM_ABILITIES; ab++) {
    memset(&t, 0, sizeof t);
    say_seat(s, 0, 1 + ab, &t);
    snprintf(item, sizeof item, "ability%d", ab);
    bk_tip_rule_expect(&t, item, AB_WHAT[ab]);
    snprintf(need, sizeof need, "top %d points", SM_AB_TOP_POINTS), bk_tip_rule_expect(&t, item, need);
  }
  memset(&t, 0, sizeof t);
  say_plaque(s, LY_BTNS - 1, &t);
  snprintf(need, sizeof need, "%d point instead", SM_CLAIM_POINTS), bk_tip_rule_expect(&t, "plaque", need);
}

void sm_tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .radius = 30 });
}

static cw_rect around(t3_vec3 p, float half) {
  cw_vec2 c = sm_view_screen(p);
  return cw_rect_make(c.x - half, c.y - half, 2 * half, 2 * half);
}

void sm_tips_draw(float dt, bool covered) {
  if (!TIP) return;
  if (bk_tip_rules_on() && SV.g->match) rules_check(sm_game_state(SV.g));
  if (covered || !SV.g->match || bk_match_over(SV.g->match)) { bk_tip_hide(TIP, dt); return; }
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 1080.0f;
  const sm_state *s = sm_game_state(SV.g);
  /* the chart: towns (their names), routes (their seals), posts, plaques, badges; smaller things last (they win) */
  for (int town = 0; town < SM_NTOWN; town++) {
    cw_vec2 c = sm_view_screen((t3_vec3){ SM_TOWNS[town].label_x, LY_BOARD_Y, SM_TOWNS[town].label_z });
    float w = (float)strlen(SM_TOWNS[town].name) * sz.y * 0.013f;
    bk_tip_region(TIP, R_TOWN0 + town, cw_rect_make(c.x - w * 0.5f, c.y - sz.y * 0.016f, w, sz.y * 0.032f));
  }
  for (int r = 0; r < SM_NROUTE; r++) bk_tip_region(TIP, R_ROUTE0 + r, around(ly_claim(r), 12 * u));
  for (int i = 0; i < LY_BTNS; i++) {
    cw_vec2 a = sm_view_screen((t3_vec3){ ly_button(i).x - 1.2f, ly_button(i).y, ly_button(i).z - 0.5f });
    cw_vec2 b = sm_view_screen((t3_vec3){ ly_button(i).x + 1.2f, ly_button(i).y, ly_button(i).z + 0.5f });
    bk_tip_region(TIP, R_BTN0 + i, cw_rect_make(fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y)));
  }
  for (int town = 0; town < SM_NTOWN; town++)
    if (SM_TOWNS[town].ability >= 0) bk_tip_region(TIP, R_BADGE0 + town, around(ly_badge(town), 16 * u));
  for (int k = 0; k < SM_NPOST; k++) bk_tip_region(TIP, R_POST0 + k, around(ly_post(k), 11 * u));
  /* the seat panels: the whole panel first, then its parts (the later wins under the pointer) */
  for (int p = 0; p < s->players; p++) {
    cw_rect r = sm_hud_panel_rect(p);
    float h = r.h, cw = (r.w - h * 0.17f) / 5.0f;
    int base = R_SEAT0 + p * R_SEAT_FIELDS;
    bk_tip_region(TIP, base, r);
    for (int a = 0; a < SM_ABILITIES; a++)
      bk_tip_region(TIP, base + 1 + a, cw_rect_make(r.x + h * 0.13f + cw * (float)a, r.y + h * 0.28f, cw, h * 0.4f));
    bk_tip_region(TIP, base + 6, cw_rect_make(r.x + h * 0.12f, r.y + h * 0.7f, r.w * 0.58f - h * 0.12f, h * 0.28f));
    bk_tip_region(TIP, base + 7, cw_rect_make(r.x + r.w * 0.58f, r.y + h * 0.7f, r.w * 0.42f, h * 0.28f));
  }
  if (SV.foot[2] > 0) bk_tip_region(TIP, R_ROUND, cw_rect_make(SV.foot[0], SV.foot[1], SV.foot[2], SV.foot[3]));
  int turn = bk_match_turn(SV.g->match);
  bool person = turn >= 0 && !sm_game_is_cpu(SV.g, turn);
  if (person) bk_tip_keepout(TIP, sm_hud_panel_rect(turn));
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f)); /* the foot band: whose turn, the choice, the prompt */
  bk_tip_draw(TIP, SV.g->sel, person ? turn : -1, dt);
}
