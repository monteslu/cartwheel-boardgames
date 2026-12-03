/* Atlas March tooltips (boardkit/bk_tip.h): every thing on the map and the HUD in words, whatever the pad cursor is on
 * or the pointer rests on. The band under the map keeps whose turn it is, what to do, the prompt and the last event;
 * what a thing is and what choosing it does is said here, beside the thing.
 *
 * The inventory (kinds):
 *   region     a region of the map (its army, or its name plate): continent and its bonus, whose, troops, capital,
 *              neighbours and rivals among them; on a person's turn, what choosing it does
 *   card       a card: the hand on the table (the player to move) and the small cards in every seat panel; its
 *              picture, the region it shows, what a set of three brings (its face big above the words)
 *   plaque     a plaque in the row under the map (trade, keep, roll, stop, end the turn, counts...): what it does now
 *   continent  a continent's name and bonus on the map: its regions, who holds how many, who holds it whole
 *   seat       a seat's panel (name, who plays it): regions, troops, cards, out or not
 *   army       a seat's regions and troops numbers: the largest army, regions taken this turn
 *   income     a seat's "a turn" number: how it is made up (regions, continents held whole)
 *   capitals   a seat's capitals count (the capitals game): which it holds
 *   round      the round and the goal at the foot: how the war ends
 *   battle     the last roll's losses beside the dice
 * Face kinds: card (drawn with the game's own card painter, crisp at any size). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"

#include "boardkit/bk_tip.h"
#include "view_internal.h"

static const char *const KINDS[] = { "region", "card", "plaque", "continent", "seat", "army", "income", "capitals", "round", "battle", NULL };
static const char *const FACES[] = { "card", NULL };

/* HUD regions (ids) */
enum {
  R_NAME0 = 0,                     /* a region's name plate */
  R_ARMY0 = R_NAME0 + AM_NTERR,    /* a region's army on the map */
  R_CONT0 = R_ARMY0 + AM_NTERR,
  R_HAND0 = R_CONT0 + AM_NCONT,    /* the hand on the table */
  R_BTN0 = R_HAND0 + LY_HAND,
  R_SEAT0 = R_BTN0 + LY_BTNS,
  R_SEAT_FIELDS = 4 + AM_TIP_TILES, /* per seat: the panel, army, income, capitals, the card tiles */
  R_ROUND = R_SEAT0 + AM_MAX_P * R_SEAT_FIELDS,
  R_BATTLE,
  R_COUNT,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "atlasmarch: too many tooltip regions");

static bk_tip *TIP;

static int turn_now(void) { return AV.g->match && !bk_match_over(AV.g->match) ? bk_match_turn(AV.g->match) : -1; }
static bool person_turn(void) {
  int t = turn_now();
  return t >= 0 && !am_game_is_cpu(AV.g, t) && !AV.g->help_open;
}
static cw_color seat_accent(int o) {
  if (o < 0) return (cw_color){ 0, 0, 0, 0 };
  return cw_hex((AM_SEAT_RGB[o == AM_NEUTRAL ? AM_MAX_P : o] << 8) | 0xff);
}
static const char *level_words(int p) {
  const bk_seat *st = &AV.g->seat[p];
  if (st->kind != BK_SEAT_CPU) return "A person";
  return st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard";
}

/* what choosing a region does now (a person's turn and the region lit), else nothing */
static void region_choice(const am_state *s, int t, char *buf, size_t cap) {
  buf[0] = 0;
  const am_act *a = &AV.g->act[t];
  if (a->type == A_NONE || !person_turn()) return;
  int g_from = AV.g->from;
  switch (a->type) {
  case A_FROM:
    snprintf(buf, cap, s->phase == AM_PH_PLACE ? "Choose it to set troops down here" : s->phase == AM_PH_ATTACK ? "Choose it to attack from here" : "Choose it to move troops away from here");
    return;
  case A_TO:
    if (g_from >= 0) snprintf(buf, cap, s->phase == AM_PH_ATTACK ? "Choose it to attack it from %s" : "Choose it to move troops here from %s", AM_TERRS[g_from].name);
    return;
  default: break;
  }
  switch (am_mv_kind(a->move)) {
  case AM_MV_SETUP: snprintf(buf, cap, "Choose it to set a %s troop here", s->players == 2 && s->setup_step == 2 ? "neutral" : "starting"); return;
  case AM_MV_CAPITAL: snprintf(buf, cap, "Choose it to name it your capital"); return;
  default: am_choice_words(s, turn_now(), t, buf, cap); return;
  }
}

static void say_region(const am_state *s, int t, bk_tip_text *x) {
  const am_terr_def *d = &AM_TERRS[t];
  const am_cont_def *c = &AM_CONTS[d->cont];
  int o = s->owner[t];
  x->kind = "region";
  x->accent = seat_accent(o);
  bk_tip_title(x, "%s", d->name);
  bk_tip_line(x, "In %s (+%d a turn to whoever holds all %d of its regions)", c->name, c->bonus, c->count);
  if (o < 0) bk_tip_line(x, "Not dealt yet");
  else bk_tip_line(x, "%s: %d troop%s", o == AM_NEUTRAL ? "Neutral army (never attacks)" : AM_SEAT_NAMES[o], s->troops[t], s->troops[t] == 1 ? "" : "s");
  for (int p = 0; p < s->players; p++)
    if (s->capital[p] == t) bk_tip_line(x, "%s's capital", AM_SEAT_NAMES[p]);
  int n = 0, rivals = 0, rt = 0;
  for (int u = 0; u < AM_NTERR; u++)
    if (u != t && am_adjacent(t, u)) {
      n++;
      if (o >= 0 && s->owner[u] >= 0 && s->owner[u] != o) rivals++, rt += s->troops[u];
    }
  if (o >= 0) bk_tip_line(x, "Borders %d region%s; %d held by others with %d troop%s", n, n == 1 ? "" : "s", rivals, rt, rt == 1 ? "" : "s");
  else bk_tip_line(x, "Borders %d region%s", n, n == 1 ? "" : "s");
  char ch[160];
  region_choice(s, t, ch, sizeof ch);
  if (ch[0]) bk_tip_line(x, "%s", ch);
}

static void say_card(const am_state *s, int c, int holder, bk_tip_text *x) {
  int d = am_card_design(c);
  x->kind = "card";
  bk_tip_card(x, AM_FACE_CARD0 + c);
  if (c < AM_NTERR) {
    bk_tip_title(x, "%s card: %s", AM_DESIGN_NAMES[d], AM_TERRS[c].name);
    if (holder >= 0) {
      bool held = s->owner[c] == holder;
      bk_tip_line(x, "%s's card%s", AM_SEAT_NAMES[holder], held ? ": they hold this region, so trading it puts 2 extra troops there" : "");
    }
  } else {
    bk_tip_title(x, "Wild card");
    bk_tip_line(x, "Counts as any picture in a set");
    if (holder >= 0) bk_tip_line(x, "%s's card", AM_SEAT_NAMES[holder]);
  }
  const char *drop = cw_test_env("ATLASMARCH_TIP_DROP_RULE"); /* the rules-text check's control: one card says no rule */
  if (drop && atoi(drop) == c) return;
  bk_tip_line(x, "A set: three of one picture, one of each, or two and a wild");
  bk_tip_line(x, "The next set traded is worth %d troops", am_set_value(s->sets_traded));
}

/* ── the rules-text check: every card's picture is the rule of the sets, so its tooltip (and the close look, which
 * shows the same lines) says that rule in words, from the rules' own facts (am_card_design, AM_DESIGN_NAMES,
 * am_set_value): its picture by name, what a set is, what the next set is worth, and on a card showing a region its
 * holder holds, the 2 extra troops there. Published as am.tip_rules_checked / am.tip_rules_missing (the gate
 * atlasmarch-tip-rules; control ATLASMARCH_TIP_DROP_RULE=<card>) */
static int32_t RULES_CHECKED, RULES_MISSING;
static void rule_check(const bk_tip_text *x, const char *want, int c) {
  RULES_CHECKED++;
  bool found = strstr(x->title, want) != NULL;
  for (int i = 0; i < x->nlines && !found; i++) found = strstr(x->lines[i], want) != NULL;
  if (!found && ++RULES_MISSING <= 8) cw_info("atlasmarch tips: card %d: no words for its rule \"%s\"", c, want);
}
static void rules_text_check(const am_state *s) {
  char w[112];
  for (int c = 0; c < AM_NCARDS; c++)
    for (int holder = -1; holder < s->players; holder++) {
      bk_tip_text x;
      memset(&x, 0, sizeof x);
      say_card(s, c, holder, &x);
      int d = am_card_design(c);
      rule_check(&x, c < AM_NTERR ? AM_DESIGN_NAMES[d] : "Counts as any picture", c);
      rule_check(&x, "three of one picture, one of each, or two and a wild", c);
      snprintf(w, sizeof w, "worth %d troops", am_set_value(s->sets_traded));
      rule_check(&x, w, c);
      if (holder >= 0 && c < AM_NTERR && s->owner[c] == holder) rule_check(&x, "puts 2 extra troops there", c);
    }
}

/* a hand place on the table (the player to move) */
static void say_hand(const am_state *s, int i, bk_tip_text *x) {
  int c = AV.g->hand_card[i], turn = turn_now();
  say_card(s, c, turn, x);
  if ((AV.g->picked >> c) & 1u) bk_tip_line(x, "Picked for the set: choose it again to put it back");
  else if (AV.g->act[LY_T_CARD0 + i].type != A_NONE && person_turn()) bk_tip_line(x, "Choose it to pick it for a set of three");
}

static void say_plaque(const am_state *s, int i, bk_tip_text *x) {
  char buf[40], ch[200];
  int t = LY_T_BTN0 + i, role = AV.g->btn_role[i];
  x->kind = "plaque";
  bk_tip_title(x, "%s", am_button_label(AV.g, role, buf, sizeof buf));
  if (AV.g->act[t].type == A_NONE) {
    if (role == BR_COUNT) bk_tip_line(x, "%d troop%s now: change it with the plaques beside it", AV.g->count, AV.g->count == 1 ? "" : "s");
    else if (role == BR_MINUS || role == BR_PLUS) bk_tip_line(x, "Already at the %s (%d)", role == BR_MINUS ? "least" : "most", AV.g->count);
    else bk_tip_line(x, "Not open now");
    return;
  }
  am_choice_words(s, turn_now(), t, ch, sizeof ch);
  if (ch[0]) bk_tip_line(x, "%s", ch);
  switch (role) {
  case BR_ROLL1: case BR_ROLL2: case BR_ROLL3:
    bk_tip_line(x, "Highest die against highest, next against next; the lower side loses a troop each time");
    break;
  case BR_BLITZ: bk_tip_line(x, "Each roll uses the most dice allowed"); break;
  case BR_TRADE: case BR_KEEP: bk_tip_line(x, "Sets traded so far: %d", s->sets_traded); break;
  case BR_HALF: case BR_ALL: case BR_COUNT: bk_tip_line(x, "Between %d and %d", AV.g->cmin, AV.g->cmax); break;
  default: break;
  }
}

static void say_continent(const am_state *s, int c, bk_tip_text *x) {
  const am_cont_def *d = &AM_CONTS[c];
  int held[AM_MAX_P + 1] = { 0 };
  for (int t = d->first; t < d->first + d->count; t++)
    if (s->owner[t] >= 0) held[s->owner[t] == AM_NEUTRAL ? AM_MAX_P : s->owner[t]]++;
  x->kind = "continent";
  bk_tip_title(x, "%s", d->name);
  bk_tip_line(x, "%d regions; hold them all for +%d troops each turn", d->count, d->bonus);
  char h[112];
  size_t n = 0;
  h[0] = 0;
  for (int p = 0; p <= AM_MAX_P; p++)
    if (held[p] && n < sizeof h) n += (size_t)snprintf(h + n, sizeof h - n, "%s%s %d", n ? ", " : "", p == AM_MAX_P ? "Neutral" : AM_SEAT_NAMES[p], held[p]);
  if (n) bk_tip_line(x, "Held now: %s", h);
  for (int p = 0; p < s->players; p++)
    if (am_holds_continent(s, p, c)) { bk_tip_line(x, "%s holds it whole", AM_SEAT_NAMES[p]); x->accent = seat_accent(p); }
}

static void say_seat(const am_state *s, int p, int field, bk_tip_text *x) {
  x->accent = seat_accent(p);
  int turn = turn_now();
  if (field == 0) {
    x->kind = "seat";
    bk_tip_title(x, "%s%s", AM_SEAT_NAMES[p], turn == p ? ", to play" : "");
    bk_tip_line(x, "%s", level_words(p));
    if (s->out[p]) { bk_tip_line(x, "Out of the war: no regions left"); return; }
    bk_tip_line(x, "%d region%s, %d troop%s", am_regions_of(s, p), am_regions_of(s, p) == 1 ? "" : "s", am_troops_of(s, p), am_troops_of(s, p) == 1 ? "" : "s");
    int nc = am_hand_count(s->hand[p]);
    bk_tip_line(x, "%d card%s in hand%s", nc, nc == 1 ? "" : "s", am_hand_has_set(s->hand[p]) ? ", a set among them" : "");
    if (s->goal == AM_GOAL_CAPITALS && s->capital[p] >= 0) bk_tip_line(x, "Capital: %s", AM_TERRS[s->capital[p]].name);
  } else if (field == 1) {
    int best = -1;
    for (int t = 0; t < AM_NTERR; t++)
      if (s->owner[t] == p && (best < 0 || s->troops[t] > s->troops[best])) best = t;
    x->kind = "army";
    bk_tip_title(x, "%s's army", AM_SEAT_NAMES[p]);
    bk_tip_line(x, "%d region%s held, %d troop%s on the map", am_regions_of(s, p), am_regions_of(s, p) == 1 ? "" : "s", am_troops_of(s, p), am_troops_of(s, p) == 1 ? "" : "s");
    if (best >= 0) bk_tip_line(x, "Largest army: %d in %s", s->troops[best], AM_TERRS[best].name);
    if (turn == p && s->took) bk_tip_line(x, "%d region%s taken this turn: a card at the end of the attacks", s->took, s->took == 1 ? "" : "s");
  } else if (field == 2) {
    int r = am_regions_of(s, p), base = r / 3 < 3 ? 3 : r / 3;
    x->kind = "income";
    bk_tip_title(x, "%s: +%d troops a turn", AM_SEAT_NAMES[p], am_income(s, p));
    bk_tip_line(x, "%d from %d regions (a third, at least 3)", base, r);
    char h[112];
    size_t n = 0;
    h[0] = 0;
    for (int c = 0; c < AM_NCONT; c++)
      if (am_holds_continent(s, p, c) && n < sizeof h) n += (size_t)snprintf(h + n, sizeof h - n, "%s%s +%d", n ? ", " : "", AM_CONTS[c].name, AM_CONTS[c].bonus);
    if (n) bk_tip_line(x, "Continents held whole: %s", h);
    else bk_tip_line(x, "No continent held whole yet");
    bk_tip_line(x, "Trading a set of three cards adds %d more", am_set_value(s->sets_traded));
  } else {
    x->kind = "capitals";
    int mine = s->capital[p] >= 0 && s->owner[s->capital[p]] == p;
    bk_tip_title(x, "%s: %d of %d capitals", AM_SEAT_NAMES[p], am_capitals_held(s, p) + mine, s->players);
    if (s->capital[p] >= 0) bk_tip_line(x, "Own capital %s: %s", AM_TERRS[s->capital[p]].name, mine ? "held" : "lost");
    for (int q = 0; q < s->players; q++)
      if (q != p && s->capital[q] >= 0 && s->owner[s->capital[q]] == p) bk_tip_line(x, "Holds %s's capital, %s", AM_SEAT_NAMES[q], AM_TERRS[s->capital[q]].name);
    bk_tip_line(x, "Hold your own capital and every rival's to win");
  }
}

static bool describe(int thing, bk_tip_text *x, void *user) {
  (void)user;
  if (!AV.g->match) { x->absent = true; return false; }
  const am_state *s = am_game_state(AV.g);
  if (thing < BK_TIP_REGION) {
    /* a target: only while it is lit (else it is parked off the table: its region below has the same words) */
    if (thing >= LY_TARGETS || AV.g->act[thing].type == A_NONE) { x->absent = true; return false; }
    if (thing < LY_T_CARD0) say_region(s, thing, x);
    else if (thing < LY_T_BTN0) say_hand(s, thing - LY_T_CARD0, x);
    else say_plaque(s, thing - LY_T_BTN0, x);
    return true;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_ARMY0) say_region(s, r - R_NAME0, x);
  else if (r < R_CONT0) say_region(s, r - R_ARMY0, x);
  else if (r < R_HAND0) say_continent(s, r - R_CONT0, x);
  else if (r < R_BTN0) say_hand(s, r - R_HAND0, x);
  else if (r < R_SEAT0) say_plaque(s, r - R_BTN0, x);
  else if (r < R_ROUND) {
    int p = (r - R_SEAT0) / R_SEAT_FIELDS, f = (r - R_SEAT0) % R_SEAT_FIELDS;
    if (f < 4) say_seat(s, p, f, x);
    else say_card(s, AV.tip_tile_card[p][f - 4], p, x);
  } else if (r == R_ROUND) {
    x->kind = "round";
    bk_tip_title(x, "Round %d: %s", s->round + 1, s->goal == AM_GOAL_CAPITALS ? "capitals" : "conquer the world");
    if (s->goal == AM_GOAL_CAPITALS) bk_tip_line(x, "Hold your own capital and every rival's to win");
    else bk_tip_line(x, "Put every rival out of the game to win");
    bk_tip_line(x, "After %d rounds the most regions wins (then the most troops)", AM_MAX_ROUNDS);
    bk_tip_line(x, "Players still in: %d", am_alive(s));
  } else {
    x->kind = "battle";
    bk_tip_title(x, "The last attack");
    if (s->rolls > 0 && s->bat_from >= 0 && s->bat_to >= 0)
      bk_tip_line(x, "%s attacked %s from %s", am_owner_name(s->roll_seat), AM_TERRS[s->bat_to].name, AM_TERRS[s->bat_from].name);
    bk_tip_line(x, "%d roll%s: the attack lost %d, the defence lost %d", s->rolls, s->rolls == 1 ? "" : "s", s->lost_a, s->lost_d);
    bk_tip_line(x, "Highest die against highest; the defender wins ties");
  }
  return true;
}

void am_tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 30 });
  cw_debug_i32("am.tip_rules_checked", &RULES_CHECKED);
  cw_debug_i32("am.tip_rules_missing", &RULES_MISSING);
}

static bool drawn(cw_rect r) { return r.w > 0 && r.h > 0; }

void am_tips_draw(float dt, bool covered) {
  if (!TIP) return;
  static bool rules_checked;
  if (!rules_checked && AV.g->match && cw_frame_index() >= 3) { /* (test switches are in from frame 2) */
    rules_checked = true;
    rules_text_check(am_game_state(AV.g));
  }
  if (covered || !AV.g->match || bk_match_over(AV.g->match)) { bk_tip_hide(TIP, dt); return; }
  const am_state *s = am_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 1080.0f;
  /* the map: continents, region names, armies (the smaller things last: they win under the pointer) */
  for (int c = 0; c < AM_NCONT; c++)
    if (drawn(AV.tip_cont[c])) bk_tip_region(TIP, R_CONT0 + c, AV.tip_cont[c]);
  for (int t = 0; t < AM_NTERR; t++)
    if (drawn(AV.tip_name[t])) bk_tip_region(TIP, R_NAME0 + t, AV.tip_name[t]);
  for (int t = 0; t < AM_NTERR; t++) {
    cw_vec2 q = am_view_screen(ly_region(t));
    bk_tip_region(TIP, R_ARMY0 + t, cw_rect_make(q.x - 18 * u, q.y - 30 * u, 36 * u, 40 * u));
  }
  /* the hand on the table and the plaques */
  for (int i = 0; i < LY_HAND; i++)
    if (AV.g->hand_card[i] >= 0) bk_tip_region(TIP, R_HAND0 + i, am_hand_card_rect(i));
  for (int i = 0; i < AV.g->btn_n && !bk_hud_hidden(); i++) bk_tip_region(TIP, R_BTN0 + i, am_plaque_rect(i));
  /* the seat panels: the whole panel first, then its parts */
  for (int p = 0; p < s->players; p++) {
    int base = R_SEAT0 + p * R_SEAT_FIELDS;
    bk_tip_region(TIP, base, AV.tip_panel[p]);
    if (s->out[p]) continue;
    if (drawn(AV.tip_army[p])) bk_tip_region(TIP, base + 1, AV.tip_army[p]);
    if (drawn(AV.tip_income[p])) bk_tip_region(TIP, base + 2, AV.tip_income[p]);
    if (drawn(AV.tip_caps[p])) bk_tip_region(TIP, base + 3, AV.tip_caps[p]);
    for (int k = 0; k < AM_TIP_TILES; k++)
      if (AV.tip_tile_card[p][k] >= 0) bk_tip_region(TIP, base + 4 + k, AV.tip_tile[p][k]);
  }
  if (drawn(AV.tip_round)) bk_tip_region(TIP, R_ROUND, AV.tip_round);
  if (drawn(AV.tip_battle)) bk_tip_region(TIP, R_BATTLE, AV.tip_battle);
  int turn = turn_now();
  bool person = person_turn();
  if (person) bk_tip_keepout(TIP, AV.tip_panel[turn]);
  for (int p = 0; p < s->players; p++) /* every other seat's panel: the box covers a stretch of map before a panel */
    if (!(person && p == turn) && drawn(AV.tip_panel[p])) bk_tip_avoid(TIP, AV.tip_panel[p]);
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.885f, sz.x, sz.y * 0.115f)); /* the band: whose turn, what to do, the prompt */
  bk_tip_draw(TIP, AV.g->sel, person ? turn : -1, dt);
}
