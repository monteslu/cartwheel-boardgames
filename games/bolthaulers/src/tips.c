/* Bolt Haulers: the tooltips (boardkit bk_tip.h). Whatever the pad cursor is on, or the pointer rests on, says in words
 * what it is: a tile in the yard or bolted on a hull (its face drawn big, turned as it sits), an empty frame cell, the
 * build plaques, a flight choice, the route card, a hauler on the route strip, a crew's panel, its credits and its
 * hull figures, the key to the figures and the round.
 *
 * The inventory (TIP_KINDS):
 *   yard tile    a face-up tile in the yard (or the one in hand): what it does, whether it fits (face)
 *   module       a tile bolted on a hull: what it does and holds now (face, turned as it sits)
 *   frame cell   an empty cell of a hull's frame, and bolting the held tile there
 *   plaque       lock the hull, scrap the held tile, turn it
 *   choice       a flight decision's option (charge, take the bounty, raise the deflector, a moon)
 *   route card   the card in play (face) and what it does
 *   hauler       a crew's hauler on the route strip: days along, flight order
 *   crew panel   a crew's panel: who plays it, credits, tiles, locked or out
 *   credits      a crew's credits
 *   figure       one of a hull's five figures (thrust, firepower, crew, cargo space, open clamps), and the key to them
 *   round        the round and phase
 * Face kinds: yard tile, module, route card.
 *
 * Things that are select targets keep the target's index as their HUD region id (ids 0..TG_COUNT-1), so the pad and the
 * pointer say the same words for them. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/platform.h"

#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "cartwheel/render2d.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "yard tile", "module", "frame cell", "plaque", "choice", "route card", "hauler",
                                         "crew panel", "credits", "figure", "round", NULL };
static const char *const TIP_FACES[] = { "yard tile", "module", "route card", NULL };

enum {
  R_PANEL = 160, R_CREDITS = R_PANEL + BK_MAX_SEATS, R_FIG = R_CREDITS + BK_MAX_SEATS, R_KEY = R_FIG + BK_MAX_SEATS * 5,
  R_ROUND = R_KEY + 5, R_CARD = R_ROUND + 1, R_TOKEN = R_CARD + 1, R_END = R_TOKEN + BK_MAX_SEATS,
};
_Static_assert(TG_COUNT <= R_PANEL, "the target ids fit below the HUD's");
_Static_assert(R_END <= BK_TIP_REGIONS_MAX, "every region fits");

static struct {
  const bh_tips_view *v;
  bk_tip *tip;
} T;

static const char *plural(int n) { return n == 1 ? "" : "s"; }

/* ── the rules in words: a tile's (card's) face is iconography for a rule, so its tooltip and look closer say that
 * rule in words, from the same data the rules read. The check (BK_TIP_SWEEP): every such item's tooltip lines hold its
 * rule's words (tips.rule_items, tips.rule_missing); control BK_TIP_DROP_RULE=<item> empties one item's words. */
static int32_t rule_items, rule_missing, rules_ok; /* tips.rules_ok: items checked and none missing */
static const char *rule_words(int item, const char *words) {
  const char *drop = cw_test_env("BK_TIP_DROP_RULE");
  return drop && atoi(drop) == item ? "" : words;
}
static bool lines_hold(const bk_tip_text *t, const char *words) {
  if (!words || !words[0]) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], words)) return true;
  return false;
}
static void rule_check(const bk_tip_text *t, const char *words) {
  rule_items++;
  if (!lines_hold(t, words) || !words[0]) rule_missing++;
}
static const char *name_of(int s) { return T.v->names[s]; }

/* the design (and its quarter turns) a yard slot or a hull cell shows: what its close-up draws */
static int design_of(int id, int *turn) {
  const bh_state *st = T.v->shown;
  *turn = 0;
  if (id < TG_CELL) {
    int i = id - TG_YARD;
    return st->phase == BH_P_PLACE && st->held_slot == i && st->held != BH_NONE ? st->held : st->yard[i];
  }
  int s = (id - TG_CELL) / BH_CELLS, c = (id - TG_CELL) % BH_CELLS;
  const bh_cell *x = &st->s[s].cell[c];
  if (x->design != BH_NONE) { *turn = x->turn; return x->design; }
  if (T.v->g->ui_cell == c) *turn = T.v->g->ui_turn;
  return st->held;
}

/* a tile's face drawn big, turned as it sits (quarter turns clockwise) */
static void tile_face_fn(int thing, cw_rect r, void *user) {
  (void)user;
  int id = thing >= BK_TIP_REGION ? thing - BK_TIP_REGION : thing, turn = 0;
  int design = id < TG_LOCK ? design_of(id, &turn) : BH_NONE;
  if (design == BH_NONE || design >= BH_DESIGNS) return;
  const float px = 192;
  float k = r.w / px;
  cw_r2d_push_clip(r);
  cw_r2d_rect(r, cw_hex(0x0c1014ff));
  cw_xform2d trs = cw_xform2d_trs(cw_v2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), (float)turn * (float)M_PI * 0.5f, cw_v2(k, k));
  cw_xform2d back = { 1, 0, 0, 1, -px * 0.5f, -px * 0.5f };
  cw_xform2d m = cw_xform2d_mul(&trs, &back);
  cw_r2d_set_transform(&m);
  bh_paint(design, cw_v2(px, px), NULL);
  cw_r2d_set_transform(NULL);
  cw_r2d_pop_clip();
}
static void tile_face(bk_tip_text *t) {
  t->face = tile_face_fn;
  t->face_aspect = 1;
}

/* a route card: what it does, in lines written from its rules data */
static void say_card(bk_tip_text *t, int card) {
  char lines[4][96];
  int n = bh_card_help(card, lines);
  for (int i = 0; i < n; i++) bk_tip_line(t, "%s", rule_words(100 + card, lines[i]));
}

static void say_design(bk_tip_text *t, int design) {
  char help[112];
  bh_tile_help(design, help, sizeof help);
  if (!rule_words(design, "x")[0]) help[0] = 0;
  char *say = strstr(help, ": "); /* the help starts with the kind's name, already the title */
  say = say ? say + 2 : help;
  if (*say >= 'a' && *say <= 'z') *say -= 'a' - 'A';
  bk_tip_line(t, "%s", say);
}

static bool flying_phase(const bh_state *st) { return st->phase == BH_P_DRAW || st->phase == BH_P_DECIDE || st->phase == BH_P_ROLL; }

static bool say_thing(int id, bk_tip_text *t) {
  const bh_tips_view *v = T.v;
  const bh_state *st = v->shown;
  const bh_game *g = v->g;
  if (id < TG_CELL) { /* the yard */
    int i = id - TG_YARD;
    bool building = st->phase == BH_P_PICK || st->phase == BH_P_PLACE || st->phase == BH_P_REFILL;
    bool held = st->phase == BH_P_PLACE && st->held_slot == i && st->held != BH_NONE;
    int d = held ? st->held : st->yard[i];
    if (!building || d == BH_NONE) { t->absent = true; return false; }
    t->kind = "yard tile";
    bk_tip_title(t, "%s%s", bh_kind_name(bh_designs[d].kind), held ? ", in hand" : "");
    say_design(t, d);
    if (held) bk_tip_line(t, "%s is bolting it on: or scrap it, or put it back", name_of(st->seat));
    else {
      bk_tip_line(t, "In the yard: take it on a build turn");
      bk_move mv[BK_MAX_MOVES];
      if (st->phase == BH_P_PICK && !bh_place_options(st, st->seat, d, mv, BK_MAX_MOVES))
        bk_tip_line(t, "It fits nowhere on %s's hull now", name_of(st->seat));
    }
    tile_face(t);
    return true;
  }
  if (id < TG_LOCK) { /* a hull cell */
    int s = (id - TG_CELL) / BH_CELLS, c = (id - TG_CELL) % BH_CELLS;
    if (s >= v->players || !bh_in_frame(st->round, c)) { t->absent = true; return false; }
    const bh_cell *x = &st->s[s].cell[c];
    t->accent = bk_seat_color(s);
    if (x->design != BH_NONE) {
      const bh_design *d = &bh_designs[x->design];
      t->kind = "module";
      bk_tip_title(t, "%s's %s", name_of(s), bh_kind_name(d->kind));
      say_design(t, x->design);
      if ((d->kind == BH_K_COCKPIT || d->kind == BH_K_CABIN) && flying_phase(st)) bk_tip_line(t, "%d crew aboard", x->crew);
      else if (d->kind == BH_K_COCKPIT || d->kind == BH_K_CABIN) bk_tip_line(t, "Its crew boards at launch");
      if (d->kind == BH_K_BATTERY) bk_tip_line(t, "%d of %d charge%s left", x->charge, d->cap, plural(d->cap));
      if (d->kind == BH_K_HOLD) {
        static const char *const GOOD[BH_GOODS] = { "ore", "grain", "fuel", "relics" };
        char what[96] = "";
        int n = 0;
        for (int k = 0; k < d->cap && k < 3; k++)
          if (x->cargo[k]) {
            size_t l = strlen(what);
            snprintf(what + l, sizeof what - l, "%s%s (%d)", n++ ? ", " : "", GOOD[x->cargo[k] - 1], bh_good_value(x->cargo[k] - 1));
          }
        if (n) bk_tip_line(t, "Holds %s", what);
        else bk_tip_line(t, "Empty");
      }
      tile_face(t);
      return true;
    }
    t->kind = "frame cell";
    bool mine = st->phase == BH_P_PLACE && st->seat == s && st->held != BH_NONE;
    if (mine && bk_select_enabled(g->sel, id)) {
      bk_tip_title(t, "Bolt the %s here", bh_kind_name(bh_designs[st->held].kind));
      say_design(t, st->held);
      bk_tip_line(t, "Its clamps must meet the clamps beside it; turn it until they do");
      tile_face(t);
    } else {
      bk_tip_title(t, "Empty frame cell");
      bk_tip_line(t, "%s's hull: a tile bolts on here beside a tile it clamps to", name_of(s));
      if (mine) bk_tip_line(t, "The held tile cannot go here");
    }
    return true;
  }
  if (id < TG_OPT) { /* the build plaques */
    int k = id - TG_LOCK;
    if (!v->plaque_on[k]) { t->absent = true; return false; }
    t->kind = "plaque";
    t->accent = bk_seat_color(st->seat);
    if (k == 0) {
      bk_tip_title(t, "Lock hull");
      bk_tip_line(t, "Stop building: the first hull locked flies first and earns the most");
      bk_tip_line(t, "Needs a thruster and %d tiles, the cockpit counted", bh_lock_tiles(st->round));
    } else if (k == 1) {
      bk_tip_title(t, "Scrap");
      bk_tip_line(t, "The held tile goes on the scrap heap, out of the game");
    } else {
      bk_tip_title(t, "Turn");
      bk_tip_line(t, "Turn the held tile a quarter clockwise to fit its clamps");
    }
    return true;
  }
  if (id < TG_COUNT) { /* a flight choice */
    int i = id - TG_OPT;
    if (i >= g->nopts || !v->opt_on[i]) { t->absent = true; return false; }
    char lab[48];
    bh_option_label(g, i, lab, sizeof lab);
    t->kind = "choice";
    t->accent = bk_seat_color(st->seat);
    bk_tip_title(t, "%s", lab);
    bk_move m = g->opts[i];
    int k = bh_mv_kind(m), a = bk_move_field(m, 1);
    const bh_card *cd = st->card != BH_NONE ? &bh_cards[st->card] : NULL;
    switch (k) {
    case BH_MV_CHARGE:
      if (st->ask == BH_ASK_THRUST) bk_tip_line(t, a ? "Spend %d battery charge%s: each twin thruster charged adds 2 thrust" : "Fly on plain thrust, keep the charges", a, plural(a));
      else bk_tip_line(t, a ? "Spend %d battery charge%s: each twin cannon charged adds 2 firepower" : "Fight with plain cannons, keep the charges", a, plural(a));
      break;
    case BH_MV_YES:
      if (st->ask == BH_ASK_DEFEND) bk_tip_line(t, "Spend a battery charge to stop this hit");
      else if (cd) {
        if (cd->reward) bk_tip_line(t, "Gain %d credits", cd->reward);
        if (cd->days) bk_tip_line(t, "Lose %d day%s on the route", cd->days, plural(cd->days));
        if (cd->type == BH_C_HULK) bk_tip_line(t, "Costs %d crew", cd->strength);
      }
      break;
    case BH_MV_NO:
      if (st->ask == BH_ASK_DEFEND) bk_tip_line(t, "The rock or shot strikes the hull: a tile may come off");
      else bk_tip_line(t, "No reward, no days lost");
      break;
    case BH_MV_MOON:
      bk_tip_line(t, "Land: load its cargo into your holds");
      if (cd && cd->days) bk_tip_line(t, "Lose %d day%s on the route", cd->days, plural(cd->days));
      break;
    default: break;
    }
    return true;
  }
  if (id >= R_PANEL && id < R_CREDITS) {
    int s = id - R_PANEL;
    if (s >= v->players) { t->absent = true; return false; }
    const bh_seat *p = &st->s[s];
    const bk_seat *seat = &g->seat[s];
    bh_stats h;
    bh_hull_stats(p, &h);
    t->kind = "crew panel";
    t->accent = bk_seat_color(s);
    bk_tip_title(t, "%s%s", name_of(s), bh_game_turn(g) == s && !bh_game_over(g) ? ", to play" : "");
    bk_tip_line(t, "%s", seat->kind == BK_SEAT_CPU ? (seat->level == 0 ? "Computer, Easy" : seat->level == 1 ? "Computer, Normal" : "Computer, Hard")
                              : seat->kind == BK_SEAT_HOT ? "A person, sharing a pad" : "A person");
    bk_tip_line(t, "%d credit%s, %d tile%s on the hull", p->credits, plural(p->credits), h.tiles, plural(h.tiles));
    if (flying_phase(st)) {
      if (!p->flying) bk_tip_line(t, "Out of the run: %s", p->out == BH_OUT_THRUST ? "no thrust" : p->out == BH_OUT_COCKPIT ? "the cockpit was lost" : "no crew");
      else bk_tip_line(t, "Flying, %d day%s along", p->pos, plural(p->pos));
    } else if (p->locked) bk_tip_line(t, "Hull locked, %d%s", p->lock_rank + 1, p->lock_rank == 0 ? "st" : p->lock_rank == 1 ? "nd" : p->lock_rank == 2 ? "rd" : "th");
    else if (p->catchup != BH_NONE) bk_tip_line(t, "The last builder: %d turn%s left", p->catchup, plural(p->catchup));
    return true;
  }
  if (id >= R_CREDITS && id < R_FIG) {
    int s = id - R_CREDITS;
    if (s >= v->players) { t->absent = true; return false; }
    t->kind = "credits";
    t->accent = bk_seat_color(s);
    bk_tip_title(t, "%s's credits: %d", name_of(s), st->s[s].credits);
    t->bounds = v->panel[s];
    bk_tip_line(t, "Paid each payday: finish place, the tidiest hull, cargo sold");
    bk_tip_line(t, "Tiles lost cost a credit each; most credits after round 3 wins");
    return true;
  }
  if (id >= R_FIG && id < R_KEY + 5) {
    bool key = id >= R_KEY;
    int s = key ? -1 : (id - R_FIG) / 5, f = key ? id - R_KEY : (id - R_FIG) % 5;
    if (s >= v->players) { t->absent = true; return false; }
    static const char *const FIG[5] = { "Thrust", "Firepower", "Crew", "Cargo space", "Open clamps" };
    static const char *const DOES[5] = {
      "Moves the hauler ahead on clear lanes; no thrust, out of the run",
      "Fights raiders and press gangs; cannons shoot boulders on their line",
      "Bunks and the cockpit hold crew; depots and hulks need hands",
      "Crates of cargo, sold at payday",
      "Clamps on the hull's edge with nothing bolted on: pebbles knock tiles off there",
    };
    t->kind = "figure";
    if (key) {
      bk_tip_title(t, "%s", FIG[f]);
      bk_tip_line(t, "%s", DOES[f]);
      bk_tip_line(t, "Each crew's panel shows its hull's figure by this icon");
      return true;
    }
    const bh_seat *p = &st->s[s];
    bh_stats h;
    bh_hull_stats(p, &h);
    bool fl = flying_phase(st);
    int vals[5] = { h.thrust1 + 2 * h.engines2, (h.fire_half + 4 * h.cannons2) / 2, fl ? h.crew : h.bunks, h.holds, h.exposed };
    t->accent = bk_seat_color(s);
    static const char *const FIG_LOW[5] = { "thrust", "firepower", "crew", "cargo space", "open clamps" };
    bk_tip_title(t, "%s's %s: %d", name_of(s), FIG_LOW[f], vals[f]);
    t->bounds = v->panel[s]; /* the box goes beside the whole panel, never over its other figures */
    bk_tip_line(t, "%s", DOES[f]);
    if (f == 0 && h.engines2) bk_tip_line(t, "Counts each twin thruster as 2: it needs a charge (%d charge%s aboard)", h.charges, plural(h.charges));
    if (f == 1 && h.cannons2) bk_tip_line(t, "Counts twin cannons at full: they need a charge (%d charge%s aboard)", h.charges, plural(h.charges));
    if (f == 2 && !fl) bk_tip_line(t, "The bunks' room: they fill with crew at launch");
    return true;
  }
  if (id == R_ROUND) {
    t->kind = "round";
    bk_tip_title(t, "Round %d of %d: %s", st->round + 1, BH_ROUNDS, flying_phase(st) ? "flight" : "build");
    if (flying_phase(st)) bk_tip_line(t, "%d route card%s to come, then payday", st->cards_left, plural(st->cards_left));
    else bk_tip_line(t, "Take tiles from the yard and bolt them on, then lock the hull");
    bk_tip_line(t, "Each round's frame is bigger than the last");
    return true;
  }
  if (id == R_CARD) {
    if (v->card < 0) { t->absent = true; return false; }
    t->kind = "route card";
    bk_tip_title(t, "%s", bh_cards[v->card].name);
    say_card(t, v->card);
    bk_tip_card(t, BH_FACE_CARD + v->card);
    return true;
  }
  if (id >= R_TOKEN && id < R_END) {
    int s = id - R_TOKEN;
    if (s >= v->players) { t->absent = true; return false; }
    const bh_seat *p = &st->s[s];
    t->kind = "hauler";
    t->accent = bk_seat_color(s);
    bk_tip_title(t, "%s's hauler", name_of(s));
    bk_tip_line(t, "%d day%s along the route, from the start to the market", p->pos, plural(p->pos));
    int place = -1;
    for (int k = 0; k < v->players; k++)
      if (st->order[k] == s) place = k;
    if (flying_phase(st) && !p->flying) bk_tip_line(t, "Out of this run");
    else if (place >= 0 && flying_phase(st)) bk_tip_line(t, "Flying %d%s of %d", place + 1, place == 0 ? "st" : place == 1 ? "nd" : place == 2 ? "rd" : "th", v->players);
    bk_tip_line(t, "The leader meets each route card first");
    return true;
  }
  t->absent = true;
  return false;
}

/* every tile design and route card: its tooltip says what it does (bh_tile_help and bh_card_help, written from the
 * designs' and cards' rules data). A tile's help loses its leading name (the title) and opens with a capital. */
static void rules_audit(void) {
  rule_items = rule_missing = 0;
  for (int d = 0; d < BH_DESIGNS; d++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_design(&x, d);
    char help[112];
    bh_tile_help(d, help, sizeof help);
    const char *w = strstr(help, ": ");
    rule_check(&x, w ? w + 3 : help + 1); /* past the first letter, which the tooltip capitalises */
  }
  for (int c = 0; c < BH_NCARDS; c++) {
    char lines[4][96];
    int n = bh_card_help(c, lines);
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_card(&x, c);
    for (int i = 0; i < n; i++) rule_check(&x, lines[i]);
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!T.v) return false;
  if (thing < BK_TIP_REGION) {
    if (thing >= TG_COUNT || !bk_select_enabled(T.v->g->sel, thing)) { t->absent = true; return false; }
    return say_thing(thing, t);
  }
  return say_thing(thing - BK_TIP_REGION, t);
}

static cw_rect around(t3_vec3 p, float hx, float hz) {
  cw_vec2 a = T.v->to_screen((t3_vec3){ p.x - hx, p.y, p.z - hz }), b = T.v->to_screen((t3_vec3){ p.x + hx, p.y, p.z + hz });
  return (cw_rect){ fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y) };
}

void tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES, .look_bind = "pad:north, key:v" });
  cw_debug_i32("tips.rule_items", &rule_items);
  cw_debug_i32("tips.rule_missing", &rule_missing);
  cw_debug_i32("tips.rules_ok", &rules_ok);
}

void tips_frame(const bh_tips_view *v, float dt) {
  T.v = v;
  const bh_game *g = v->g;
  const bh_state *st = v->shown;
  if (bh_game_over(g)) { bk_tip_hide(T.tip, dt); return; }
  /* the table's things, by their target ids */
  for (int i = 0; i < BH_YARD; i++) {
    t3_vec3 p = bh_yard_pos(i);
    float h = BH_TILE * bh_yard_scale() * 0.5f;
    bk_tip_region(T.tip, TG_YARD + i, around((t3_vec3){ p.x, 0.1f, p.z }, h, h));
  }
  for (int s = 0; s < v->players; s++)
    for (int c = 0; c < BH_CELLS; c++)
      if (bh_in_frame(st->round, c)) bk_tip_region(T.tip, TG_CELL + s * BH_CELLS + c, around(bh_cell_pos(v->players, s, c), BH_CELL * 0.5f, BH_CELL * 0.5f));
  for (int k = 0; k < 3; k++)
    if (v->plaque_on[k]) bk_tip_region(T.tip, TG_LOCK + k, around(v->plaque[k], 0.58f, 0.21f));
  for (int i = 0; i < BH_MAX_OPTS; i++)
    if (v->opt_on[i]) bk_tip_region(T.tip, TG_OPT + i, around(v->opt[i], 1.1f, 0.28f));
  if (v->card >= 0) bk_tip_region(T.tip, R_CARD, around(bh_card_pos(), 2.1f, 1.35f));
  for (int s = 0; s < v->players; s++) bk_tip_region(T.tip, R_TOKEN + s, around(v->token[s], 0.25f, 0.25f));
  /* the HUD */
  for (int s = 0; s < v->players; s++) {
    bk_tip_region(T.tip, R_PANEL + s, v->panel[s]);
    bk_tip_region(T.tip, R_CREDITS + s, v->credits[s]);
    for (int f = 0; f < 5; f++) bk_tip_region(T.tip, R_FIG + s * 5 + f, v->fig[s][f]);
  }
  if (v->key_on)
    for (int f = 0; f < 5; f++) bk_tip_region(T.tip, R_KEY + f, v->key[f]);
  if (v->round_on) bk_tip_region(T.tip, R_ROUND, v->round);
  int turn = bh_game_turn(g);
  bool person = turn >= 0 && !v->busy && !bh_game_is_cpu(g, turn);
  if (person) bk_tip_keepout(T.tip, v->panel[turn]);
  if (v->focus.w > 0) bk_tip_keepout(T.tip, v->focus);
  if (v->prompt.w > 0) bk_tip_keepout(T.tip, v->prompt);
  if (st->phase == BH_P_PICK && bk_tip_focus(T.tip) >= 0 && bk_tip_focus(T.tip) < TG_CELL) { /* the pad on the yard: keep the other tiles in view */
    cw_rect a = around(bh_yard_pos(0), BH_TILE * bh_yard_scale() * 0.5f, BH_TILE * bh_yard_scale() * 0.5f);
    cw_rect b = around(bh_yard_pos(BH_YARD - 1), BH_TILE * bh_yard_scale() * 0.5f, BH_TILE * bh_yard_scale() * 0.5f);
    bk_tip_keepout(T.tip, (cw_rect){ a.x, fminf(a.y, b.y), b.x + b.w - a.x, fmaxf(a.y + a.h, b.y + b.h) - fminf(a.y, b.y) });
  }
  { /* the rules-in-words check, once per frame of a sweep */
    const char *sw = cw_test_env("BK_TIP_SWEEP");
    if (sw && strcmp(sw, "0")) rules_audit(), rules_ok = rule_items > 0 && !rule_missing;
  }

  bk_tip_draw(T.tip, g->sel, person ? turn : -1, dt);
}
