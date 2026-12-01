/* Lantern Harbor: the tooltips (boardkit bk_tip.h). Whatever the pad cursor is on, or the pointer rests on, says in
 * words what it is and, on a person's turn, what choosing it does; a job card, a plot or a building shows its face
 * big. The tooltip is the game's one focus panel.
 *
 * The inventory (TIP_KINDS):
 *   job        a job card in the row: what everyone does, the taker's extra, coins waiting (face)
 *   plot       an open plot, the stone pits, a plot on a hillside (face)
 *   pile       the hidden plots
 *   building   a building in the market or in a town: effect, cost, worth, worker places (face)
 *   goods      a seat's pile of one good: how many, the stall's price, what the artisan makes
 *   coins      a seat's coins
 *   quay       a seat's townsfolk waiting to be placed
 *   seat       a seat's name plate: who plays it, points, lanterns, the governor
 *   boat       a cargo boat: its load and room
 *   ferry      the ferry and its townsfolk
 *   stall      the market stall
 *   lanterns   the lanterns along the quay (the supply left)
 *   sign       pass
 *   round      the round and the supplies on the top line
 * Face kinds: job, plot, building.
 *
 * Every thing is a HUD region projected each frame from where the table has it. On a person's turn a region with a
 * choice on it (a target at the same spot) says what choosing it does, as the pad's cursor there does. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/platform.h"

#include "boardkit/bk_shell.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "job", "plot", "pile", "building", "goods", "coins", "quay", "seat", "boat", "ferry",
                                         "stall", "lanterns", "sign", "round", NULL };
static const char *const TIP_FACES[] = { "job", "plot", "building", NULL };

/* HUD region ids: per seat 32 (0 plate, 1 coins, 2 quay, 3..7 goods, 8..19 plots, 20..31 town lots); then the middle */
enum {
  R_SEAT_N = 32, R_PLATE = 0, R_COINS = 1, R_QUAY = 2, R_GOODS = 3, R_PLOT = 8, R_LOT = 20,
  R_ROLE = BK_MAX_SEATS * R_SEAT_N,        /* 128 */
  R_ROW = R_ROLE + HB_ROLES,               /* 135 */
  R_STONE = R_ROW + HB_ROW,                /* 140 */
  R_PILE, R_PASS,
  R_MARKET,                                /* 143 + building */
  R_BOAT = R_MARKET + HB_BUILDINGS,        /* 166 + boat */
  R_FERRY = R_BOAT + HB_SHIPS,             /* 169 */
  R_STALL, R_LANTERNS, R_ROUND, R_END
};
_Static_assert(R_END <= BK_TIP_REGIONS_MAX, "every region fits");

static struct {
  const mg_game *g;
  bk_tip *tip;
  ly_point anchor[R_END]; /* where each region's thing is on the table (a choice there speaks for it) */
  bool has_anchor[R_END];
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

static const char *plot_does(int k) {
  if (k == HB_STONE) return "A staffed stone pit takes a coin off each building (more off bigger ones)";
  if (k == G_RICE) return "Grows rice with a worker on it; no workshop needed";
  return "Grows a crop with a worker on it; a staffed workshop turns it into goods";
}

/* a job: what everyone does and the taker's extra, in the rules' words */
static void say_role_rule(bk_tip_text *t, int r) { bk_tip_line(t, "%s", rule_words(r, hb_role_effect[r])); }

static void say_building(bk_tip_text *t, int b) {
  t->kind = "building";
  bk_tip_card(t, view_building_face(b));
  bk_tip_line(t, "%s", rule_words(100 + b, hb_bld_effect[b]));
}

/* ── a choice: what choosing it does (the words of the old focus panel) ── */
static bool say_target(const mg_target *tg, bk_tip_text *t) {
  const hb_state *s = &T.g->shown;
  const hb_player *pl = &s->p[s->actor];
  t->accent = bk_seat_color(s->actor);
  if (tg->kind == TG_GOOD) {
    t->kind = "goods";
    bk_tip_title(t, "Load %s", hb_good_name[tg->good]);
    bk_tip_line(t, "You have %d. Choose it, then the boat", pl->goods[tg->good]);
    bk_tip_line(t, "A boat holds one good, and a good sails on one boat");
    return true;
  }
  if (tg->kind == TG_PUTBACK) {
    t->kind = "goods";
    bk_tip_title(t, "%s, in hand", hb_good_name[tg->good]);
    bk_tip_line(t, "Choose it again to put it back and load another good");
    return true;
  }
  bk_move m = tg->move;
  int a = hb_move_a(m), b = hb_move_b(m);
  switch (hb_move_type(m)) {
  case M_ROLE:
    t->kind = "job";
    bk_tip_title(t, "Take the %s", hb_role_name[a]);
    say_role_rule(t, a);
    if (s->role_coins[a]) bk_tip_line(t, "%d coin%s waiting on it: yours", s->role_coins[a], plural(s->role_coins[a]));
    bk_tip_card(t, view_role_face(a));
    return true;
  case M_BUILD: case M_PLACE_BLD: case M_JETTY: {
    int bb = hb_move_type(m) == M_JETTY ? B_JETTY : a;
    bk_tip_title(t, "%s%s", hb_move_type(m) == M_BUILD ? "Raise the " : "", hb_bld[bb].name);
    say_building(t, bb);
    if (hb_move_type(m) == M_BUILD)
      bk_tip_line(t, "You pay %d of your %d coins; worth %d lantern%s, %d worker place%s", hb_build_cost(s, s->actor, bb), pl->coins,
                  hb_bld[bb].value, plural(hb_bld[bb].value), hb_bld[bb].slots, plural(hb_bld[bb].slots));
    else if (hb_move_type(m) == M_PLACE_BLD) bk_tip_line(t, "A worker goes here (%d waiting)", pl->dock);
    else bk_tip_line(t, "Ship every %s you have off your own jetty", hb_good_name[a]);
    return true;
  }
  case M_TAKE:
    t->kind = "plot";
    bk_tip_title(t, "Claim a %s", hb_plot_name[a]);
    bk_tip_line(t, "%s", plot_does(a));
    bk_tip_card(t, view_plot_face(a));
    return true;
  case M_STONE:
    t->kind = "plot";
    bk_tip_title(t, "Open a stone pit");
    bk_tip_line(t, "%s", plot_does(HB_STONE));
    bk_tip_line(t, "%d left", s->stones);
    bk_tip_card(t, view_plot_face(HB_STONE));
    return true;
  case M_SEED:
    t->kind = "pile";
    bk_tip_title(t, "Draw a hidden plot");
    bk_tip_line(t, "Your seed shed: a plot from the face-down pile, then claim as usual");
    return true;
  case M_PASS:
    t->kind = "sign";
    bk_tip_title(t, "Pass");
    bk_tip_line(t, "Do nothing this time");
    return true;
  case M_REARRANGE:
    t->kind = "quay";
    bk_tip_title(t, "Call everyone back");
    bk_tip_line(t, "Take every worker off your plots and buildings to place them all again");
    return true;
  case M_PLACE_PLOT:
    t->kind = "plot";
    bk_tip_title(t, "Work a %s", hb_plot_name[a]);
    bk_tip_line(t, "A worker goes to this plot (%d waiting)", pl->dock);
    bk_tip_card(t, view_plot_face(a));
    return true;
  case M_EXTRA:
    t->kind = "goods";
    bk_tip_title(t, "One extra %s", hb_good_name[a]);
    bk_tip_line(t, "The artisan's bonus: one more of a good you made");
    return true;
  case M_SELL:
    t->kind = "goods";
    bk_tip_title(t, "Sell %s", hb_good_name[a]);
    bk_tip_line(t, "The stall pays %d coin%s for it", hb_sale_price(s, s->actor, a), plural(hb_sale_price(s, s->actor, a)));
    return true;
  case M_LOAD:
    t->kind = "boat";
    bk_tip_title(t, "Boat %d", b + 1);
    bk_tip_line(t, "Load %d %s here: a lantern each", hb_load_amount(s, s->actor, a, b), hb_good_name[a]);
    return true;
  default: return false;
  }
}

/* the choice at a region's thing now (a person's turn), -1 none */
static int target_at(int id) {
  const mg_game *g = T.g;
  if (!T.has_anchor[id] || g->targets_dirty || mg_busy(g) || g->over || mg_seat_is_cpu(g, g->turn)) return -1;
  ly_point p = T.anchor[id];
  for (int i = 0; i < g->ntargets; i++) {
    float dx = g->target[i].at.x - p.x, dz = g->target[i].at.z - p.z;
    if (dx * dx + dz * dz < 0.01f) return i;
  }
  return -1;
}

/* ── things on the table, whatever is legal now ── */
static bool say_region(int id, bk_tip_text *t) {
  const mg_game *g = T.g;
  const hb_state *s = &g->shown;
  if (id < R_ROLE) {
    int seat = id / R_SEAT_N, k = id % R_SEAT_N;
    if (seat >= s->players) { t->absent = true; return false; }
    const hb_player *pl = &s->p[seat];
    const char *who = mg_seat_name(seat);
    t->accent = bk_seat_color(seat);
    if (k == R_PLATE) {
      t->kind = "seat";
      bk_tip_title(t, "%s%s", who, seat == g->turn && !g->over ? ", to play" : "");
      if (mg_seat_is_cpu(g, seat)) bk_tip_line(t, "Computer, %s", cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[seat]));
      else bk_tip_line(t, "A person");
      bk_tip_line(t, "%d point%s: %d lantern%s, buildings and grand bonuses", hb_score(pl), plural(hb_score(pl)), pl->lanterns, plural(pl->lanterns));
      if (seat == s->governor) bk_tip_line(t, "Governor: takes the first job this round");
      return true;
    }
    if (k == R_COINS) {
      t->kind = "coins";
      bk_tip_title(t, "%s's coins: %d", who, pl->coins);
      bk_tip_line(t, "Pay for buildings; ties go to more goods and coins");
      return true;
    }
    if (k == R_QUAY) {
      t->kind = "quay";
      bk_tip_title(t, "%s's quay: %d waiting", who, pl->dock);
      bk_tip_line(t, "Townsfolk off the ferry wait here until they are placed");
      bk_tip_line(t, "On plots and in buildings they work; %d empty place%s now", hb_empty_slots(pl), plural(hb_empty_slots(pl)));
      return true;
    }
    if (k < R_PLOT) {
      int gd = k - R_GOODS;
      t->kind = "goods";
      bk_tip_title(t, "%s's %s: %d", who, hb_good_name[gd], pl->goods[gd]);
      bk_tip_line(t, "The stall pays %d coin%s for one", hb_sale_price(s, seat, gd), plural(hb_sale_price(s, seat, gd)));
      bk_tip_line(t, "The artisan makes %d here now", hb_production(pl, gd));
      return true;
    }
    if (k < R_LOT) {
      int i = k - R_PLOT;
      if (i >= pl->nplots) { t->absent = true; return false; }
      int kind = pl->plot[i];
      t->kind = "plot";
      bk_tip_title(t, "%s's %s", who, hb_plot_name[kind]);
      bk_tip_line(t, "%s", plot_does(kind));
      bk_tip_line(t, pl->plot_staffed[i] ? "A worker is on it" : "No worker on it yet");
      bk_tip_card(t, view_plot_face(kind));
      return true;
    }
    int i = k - R_LOT;
    if (i >= pl->nbld) { t->absent = true; return false; }
    int b = pl->bld[i];
    bk_tip_title(t, "%s's %s", who, hb_bld[b].name);
    say_building(t, b);
    bk_tip_line(t, "%d of %d worker place%s filled; worth %d lantern%s", pl->staff[b], hb_bld[b].slots, plural(hb_bld[b].slots), hb_bld[b].value,
                plural(hb_bld[b].value));
    if (hb_bld[b].lots == 2) bk_tip_line(t, hb_staffed(pl, b) ? "Its end bonus now: %d" : "Staffed, its end bonus would be %d", hb_bonus(pl, b));
    return true;
  }
  if (id < R_ROW) {
    int r = id - R_ROLE;
    if (r >= s->roles_in_play) { t->absent = true; return false; }
    t->kind = "job";
    bk_tip_title(t, "%s", hb_role_name[r]);
    say_role_rule(t, r);
    if (s->role_taken[r]) bk_tip_line(t, "Taken this round");
    else if (s->role_coins[r]) bk_tip_line(t, "%d coin%s waiting for whoever takes it", s->role_coins[r], plural(s->role_coins[r]));
    bk_tip_card(t, view_role_face(r));
    return true;
  }
  if (id < R_STONE) {
    int i = id - R_ROW, kind = s->row[i];
    if (kind == HB_NONE) { t->absent = true; return false; }
    t->kind = "plot";
    bk_tip_title(t, "%s, in the open row", hb_plot_name[kind]);
    bk_tip_line(t, "%s", plot_does(kind));
    bk_tip_line(t, "The surveyor and everyone after claim one");
    bk_tip_card(t, view_plot_face(kind));
    return true;
  }
  if (id == R_STONE) {
    t->kind = "plot";
    bk_tip_title(t, "Stone pits: %d left", s->stones);
    bk_tip_line(t, "%s", plot_does(HB_STONE));
    bk_tip_line(t, "Only the surveyor's taker may open one");
    bk_tip_card(t, view_plot_face(HB_STONE));
    return true;
  }
  if (id == R_PILE) {
    int n = 0;
    for (int k = 0; k < HB_GOODS; k++) n += s->plot_pile[k];
    t->kind = "pile";
    bk_tip_title(t, "Hidden plots: %d", n);
    bk_tip_line(t, "They fill the open row; a seed shed draws one face down");
    return true;
  }
  if (id == R_PASS) {
    t->kind = "sign";
    bk_tip_title(t, "Pass");
    bk_tip_line(t, "Leave a job's action unused");
    return true;
  }
  if (id < R_BOAT) {
    int b = id - R_MARKET;
    if (!s->bld_supply[b]) { t->absent = true; return false; }
    bk_tip_title(t, "%s", hb_bld[b].name);
    say_building(t, b);
    int cost = s->phase == PH_BUILD ? hb_build_cost(s, s->actor, b) : hb_bld[b].cost;
    bk_tip_line(t, "Costs %d coin%s%s; worth %d lantern%s; %d worker place%s", cost, plural(cost), s->phase == PH_BUILD ? " for the mason now" : "",
                hb_bld[b].value, plural(hb_bld[b].value), hb_bld[b].slots, plural(hb_bld[b].slots));
    bk_tip_line(t, "%d left in the market%s", s->bld_supply[b], hb_bld[b].lots == 2 ? "; takes two lots" : "");
    return true;
  }
  if (id < R_FERRY) {
    int k = id - R_BOAT;
    if (k >= s->nships) { t->absent = true; return false; }
    t->kind = "boat";
    bk_tip_title(t, "Boat %d: holds %d", k + 1, s->ship_cap[k]);
    if (s->ship_load[k]) bk_tip_line(t, "%d of %d %s loaded", s->ship_load[k], s->ship_cap[k], hb_good_name[s->ship_good[k]]);
    else bk_tip_line(t, "Empty: the first good loaded is the only one it takes");
    bk_tip_line(t, "Each good loaded is a lantern; a full boat sails after the skipper");
    return true;
  }
  if (id == R_FERRY) {
    t->kind = "ferry";
    bk_tip_title(t, "The ferry: %d aboard", s->ferry);
    bk_tip_line(t, "The ferryman lands them, the taker one more");
    bk_tip_line(t, "%d townsfolk still to come", s->folk_supply);
    return true;
  }
  if (id == R_STALL) {
    t->kind = "stall";
    bk_tip_title(t, "Market stall: %d of %d", s->nmarket, HB_MARKET);
    bk_tip_line(t, "The merchant sells here, each good once until it is full");
    char what[96] = "";
    for (int k = 0; k < s->nmarket; k++) {
      size_t l = strlen(what);
      snprintf(what + l, sizeof what - l, "%s%s", k ? ", " : "", hb_good_name[s->market[k]]);
    }
    if (s->nmarket) bk_tip_line(t, "Holds %s", what);
    return true;
  }
  if (id == R_LANTERNS) {
    t->kind = "lanterns";
    bk_tip_title(t, "Lanterns left: %d", s->lantern_supply > 0 ? s->lantern_supply : 0);
    bk_tip_line(t, "Lanterns are points, won by shipping goods");
    bk_tip_line(t, "When they run out, the game ends after the round");
    return true;
  }
  if (id == R_ROUND) {
    t->kind = "round";
    bk_tip_title(t, "Round %d", s->round);
    bk_tip_line(t, "%d lantern%s and %d townsfolk left", s->lantern_supply > 0 ? s->lantern_supply : 0, plural(s->lantern_supply), s->folk_supply);
    bk_tip_line(t, "The game ends after the round when either runs out or a town fills its twelve lots");
    return true;
  }
  t->absent = true;
  return false;
}

/* every job and building: its tooltip says what it does (hb_role_effect, hb_bld_effect: the rules' words). The job
 * card's own words in the open row (say_region) and as a choice (say_target) both come from rule_words. */
static void rules_audit(void) {
  rule_items = rule_missing = 0;
  for (int r = 0; r < HB_ROLES; r++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_role_rule(&x, r);
    rule_check(&x, hb_role_effect[r]);
  }
  for (int b = 0; b < HB_BUILDINGS; b++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_building(&x, b);
    rule_check(&x, hb_bld_effect[b]);
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  const mg_game *g = T.g;
  if (!g || !g->match) return false;
  if (thing < BK_TIP_REGION) {
    if (g->targets_dirty || thing >= g->ntargets || !say_target(&g->target[thing], t)) { t->absent = true; return false; }
    return true;
  }
  int id = thing - BK_TIP_REGION;
  if (id < 0 || id >= R_END) { t->absent = true; return false; }
  int tg = target_at(id);
  if (tg >= 0) {
    if (say_target(&g->target[tg], t)) return true;
    memset(t, 0, sizeof *t);
  }
  return say_region(id, t);
}

/* a region: the projected box of a table rectangle; its anchor is where a choice on it stands */
static void region(int id, ly_point anchor, ly_point c, float hx, float hz, float y) {
  cw_vec2 a = view_project((t3_vec3){ c.x - hx, y, c.z - hz }), b = view_project((t3_vec3){ c.x + hx, y, c.z + hz });
  bk_tip_region(T.tip, id, (cw_rect){ fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y) });
  T.anchor[id] = anchor, T.has_anchor[id] = true;
}
static void region_at(int id, ly_point c, float hx, float hz, float y) { region(id, c, c, hx, hz, y); }

void tips_init(const mg_game *g) {
  T.g = g;
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
  cw_debug_i32("tips.rule_items", &rule_items);
  cw_debug_i32("tips.rule_missing", &rule_missing);
  cw_debug_i32("tips.rules_ok", &rules_ok);
}

void tips_frame(const mg_game *g, float dt) {
  T.g = g;
  memset(T.has_anchor, 0, sizeof T.has_anchor);
  if (g->help || g->over) { bk_tip_hide(T.tip, dt); return; }
  const hb_state *s = &g->shown;
  const ly_table *ly = view_layout();
  const float top = VIEW_BOARD_TOP, half = VIEW_SMALL_W * 0.5f;
  for (int p = 0; p < s->players; p++) {
    const hb_player *pl = &s->p[p];
    int base = p * R_SEAT_N;
    region_at(base + R_COINS, ly_coins(ly, p), 0.5f, 0.55f, top);
    ly_point d0 = ly_dock(ly, p, 0), d8 = ly_dock(ly, p, 8);
    region(base + R_QUAY, ly_dock(ly, p, 1), (ly_point){ (d0.x + d8.x) * 0.5f, (d0.z + d8.z) * 0.5f }, (d8.x - d0.x) * 0.5f + 0.3f, (d8.z - d0.z) * 0.5f + 0.3f, top);
    for (int gd = 0; gd < HB_GOODS; gd++) region_at(base + R_GOODS + gd, ly_goods(ly, p, gd), 0.5f, 0.6f, top);
    for (int i = 0; i < pl->nplots; i++) region_at(base + R_PLOT + i, ly_plot(ly, p, i), half, half, top);
    ly_point town[HB_BUILDINGS];
    ly_town(ly, p, pl, town);
    for (int i = 0; i < pl->nbld; i++) {
      int b = pl->bld[i];
      region_at(base + R_LOT + i, town[b], hb_bld[b].lots == 2 ? VIEW_GRAND_W * 0.5f : half, half, top);
    }
    bk_tip_region(T.tip, base + R_PLATE, view_plate(p)); /* last of the seat's: over the board's corner */
  }
  for (int r = 0; r < s->roles_in_play; r++) region_at(R_ROLE + r, ly_role(r), VIEW_ROLE_W * 0.5f, VIEW_ROLE_H * 0.5f, 0.1f);
  for (int i = 0; i < HB_ROW; i++)
    if (s->row[i] != HB_NONE) region_at(R_ROW + i, ly_row(i), half, half, 0.1f);
  region_at(R_STONE, ly_stone_pile(), half, half, 0.1f);
  region_at(R_PILE, ly_plot_pile(), half, half, 0.1f);
  region_at(R_PASS, ly_pass(), 0.8f, 0.45f, 0.1f);
  for (int b = 0; b < HB_BUILDINGS; b++)
    if (s->bld_supply[b]) {
      bool grand = hb_bld[b].lots == 2;
      float w = grand ? VIEW_MARKET_GW : VIEW_MARKET_W, h = grand ? VIEW_MARKET_GW * VIEW_SMALL_W / VIEW_GRAND_W : VIEW_MARKET_W;
      region_at(R_MARKET + b, ly_market(b), w * 0.5f, h * 0.5f, 0.1f);
    }
  for (int k = 0; k < s->nships; k++) {
    ly_point c = ly_ship(s->nships, k);
    float x = view_boat_x(k);
    if (fabsf(x) < 6) region(R_BOAT + k, c, (ly_point){ c.x + x, c.z }, 2.4f, 0.9f, 0.4f);
  }
  region_at(R_FERRY, ly_ferry(), 2.6f, 0.9f, 0.4f);
  {
    ly_point a = ly_stall(0), b = ly_stall(HB_MARKET - 1);
    region_at(R_STALL, (ly_point){ (a.x + b.x) * 0.5f, a.z }, (b.x - a.x) * 0.5f + 0.6f, 0.6f, 0.1f);
    ly_point l0 = ly_lantern(0), l1 = ly_lantern(LY_LANTERNS - 1);
    region_at(R_LANTERNS, (ly_point){ (l0.x + l1.x) * 0.5f, l0.z }, (l1.x - l0.x) * 0.5f + 0.4f, 0.35f, 0.3f);
  }
  cw_rect top_line = view_top_line();
  if (top_line.w > 0) bk_tip_region(T.tip, R_ROUND, top_line);
  /* keep the box off the prompt line, and off the job row while a job is being chosen (the other choices) */
  {
    cw_vec2 sz = cw_r2d_canvas_size();
    float u = sz.y / 720.0f;
    bk_tip_keepout(T.tip, (cw_rect){ 0, sz.y - 50 * u, sz.x, 50 * u });
  }
  if (s->phase == PH_PICK && s->roles_in_play > 0 && bk_tip_focus(T.tip) >= 0 && bk_tip_focus(T.tip) < BK_TIP_REGION) { /* the pad on a job */
    ly_point a = ly_role(0), b = ly_role(s->roles_in_play - 1);
    cw_vec2 p = view_project((t3_vec3){ a.x - VIEW_ROLE_W * 0.5f, 0.1f, a.z - VIEW_ROLE_H * 0.5f }), q = view_project((t3_vec3){ b.x + VIEW_ROLE_W * 0.5f, 0.1f, b.z + VIEW_ROLE_H * 0.5f });
    bk_tip_keepout(T.tip, (cw_rect){ fminf(p.x, q.x), fminf(p.y, q.y), fabsf(q.x - p.x), fabsf(q.y - p.y) });
  }
  bool person = !mg_seat_is_cpu(g, g->turn) && !mg_busy(g);
  if (person) bk_tip_keepout(T.tip, view_plate(g->turn));
  { /* the rules-in-words check, once per frame of a sweep */
    const char *sw = cw_test_env("BK_TIP_SWEEP");
    if (sw && strcmp(sw, "0")) rules_audit(), rules_ok = rule_items > 0 && !rule_missing;
  }

  bk_tip_draw(T.tip, g->sel, person ? g->turn : -1, dt);
}
