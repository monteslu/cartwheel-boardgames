/* Larchmere: the tooltips (boardkit bk_tip.h). Whatever the pad cursor is on, or the pointer rests on, says in words
 * what it is and what choosing it does; a tile shows its face big. The tooltip is the game's one focus panel: the
 * choice under the cursor (take, build, sell, hire, buy, a quay, end the turn) says what it does and costs here.
 *
 * The inventory (TIP_KINDS):
 *   tile       a tile in a stall, in the market or in a store (face: the tile), and taking, buying or building it
 *   built      a tile built on an estate (face: the tile)
 *   space      an empty estate space: its land, number and region, and building there
 *   slot       an empty stall, market or store place
 *   crates     a cellar's crates of one number, and selling them
 *   quay       a quay's waiting crates, and bringing them with a barge
 *   farmhands  a seat's farmhands, and hiring two
 *   silver     a seat's silver
 *   die        a die in the tray (or the keep's free die), choosing it or putting it back
 *   sign       end the turn, or leave an effect unused
 *   seat       a seat's name strip: who plays it, points now and at the end
 *   season     the season track
 * Face kinds: tile, built. */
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

static const char *const TIP_KINDS[] = { "tile", "built", "space", "slot", "crates", "quay", "farmhands", "silver", "die", "sign", "seat", "season", NULL };
static const char *const TIP_FACES[] = { "tile", "built", NULL };

/* HUD region ids: per seat 48 (0 strip, 1 farmhands, 2 silver, 3..5 store, 6..11 cellar, 12..45 spaces); then the
 * middle: stall slots, quays, market, dice, the sign, the season track */
enum {
  R_SEAT_N = 48, R_STRIP = 0, R_HANDS = 1, R_SILVER = 2, R_STORE = 3, R_CELLAR = 6, R_SPACE = 12,
  R_STALL = BK_MAX_SEATS * R_SEAT_N,               /* 192 + depot * 4 + slot */
  R_QUAY = R_STALL + LM_DEPOTS * LM_DEPOT_SLOTS,   /* 216 */
  R_MARKET = R_QUAY + LM_DEPOTS,                   /* 222 */
  R_DIE = R_MARKET + LM_MARKET,                    /* 226 */
  R_SIGN = R_DIE + 3,                              /* 229 */
  R_SEASON = R_SIGN + 1,                           /* 230 */
};

static struct {
  const mg_game *g;
  bk_tip *tip;
  bool sign; /* the sign is on the table this frame */
} T;

static const char *plural(int n) { return n == 1 ? "" : "s"; }

/* ── the rules in words: a tile's (card's) face is iconography for a rule, so its tooltip and look closer say that
 * rule in words, from the same data the rules read. The check (the kit's: BK_TIP_RULES=1, bk.tip_rules_ok) builds every
 * such item's words and expects its rule in them; the control BK_TIP_DROP_RULE=<item> leaves one item's words out. */
static const char *rule_words(const char *kind, int n, const char *words) {
  char item[32];
  snprintf(item, sizeof item, "%s%d", kind, n);
  return bk_tip_rule_dropped(item) ? "" : words;
}
static void rule_check(const bk_tip_text *t, const char *kind, int n, const char *words) {
  char item[32];
  snprintf(item, sizeof item, "%s%d", kind, n);
  bk_tip_rule_expect(t, item, words[0] ? words : "(no rule words)");
}

static void tile_face(bk_tip_text *t, int tile) {
  bk_tip_card(t, view_tile_face(tile));
  t->face_aspect = 1;
}

/* a tile's name and effect */
static void say_tile(bk_tip_text *t, int tile, const char *fmt_title) {
  bk_tip_title(t, fmt_title, lm_tile_name(tile));
  bk_tip_line(t, "%s land. %s", lm_kind_name[lm_tile_kind(tile)], rule_words("tile", tile, lm_tile_effect(tile)));
  tile_face(t, tile);
}

/* ── a choice on the table: what choosing it does (the person's turn) ── */
static bool say_target(const mg_target *tg, bk_tip_text *t) {
  const mg_game *g = T.g;
  const lm_state *s = &g->shown;
  const lm_player *pl = &s->p[s->seat];
  t->accent = bk_seat_color(s->seat);
  if (tg->kind == TG_DIE) {
    t->kind = "die";
    if (tg->die == LM_DIE_FREE) {
      bk_tip_title(t, "The keep's free die");
      bk_tip_line(t, "Any number you like, at no cost: take, build, sell or hire with it");
    } else {
      int v = s->dice[tg->die];
      bk_tip_title(t, "Use the %d", v);
      bk_tip_line(t, "Take a tile from stall %d, build on a space showing %d, sell your crates of %d, or hire two farmhands", v, v, v);
      bk_tip_line(t, "You have %d farmhand%s: each turns the die up or down by one", pl->workers, plural(pl->workers));
    }
    return true;
  }
  if (tg->kind == TG_BACK) {
    if (tg->slot >= 0 && pl->store[tg->slot] != LM_NONE) {
      t->kind = "tile";
      say_tile(t, pl->store[tg->slot], "The %s, in hand");
    } else {
      t->kind = "die";
      bk_tip_title(t, "The die in hand");
    }
    bk_tip_line(t, "Choose it again to put it back and choose something else");
    return true;
  }
  if (tg->kind == TG_STORE) {
    int tile = pl->store[tg->slot];
    if (tile == LM_NONE) return false;
    t->kind = "tile";
    say_tile(t, tile, "Build the %s");
    bk_tip_line(t, "Then choose one of the highlighted spaces");
    return true;
  }
  bk_move m = tg->move;
  int a = lm_move_a(m), b = lm_move_b(m), c = lm_move_c(m), region = -1;
  int cost = a < 2 ? lm_die_cost(s, a, lm_move_type(m) == M_BUILD ? lm_map[c].number : b + 1) : 0;
  char costs[48] = "";
  if (cost > 0 && lm_move_type(m) != M_HIRE) snprintf(costs, sizeof costs, ", costs %d farmhand%s", cost, plural(cost));
  switch (lm_move_type(m)) {
  case M_TAKE: {
    int tile = s->depot[b][c];
    if (tile == LM_NONE) return false;
    t->kind = "tile";
    say_tile(t, tile, "Take the %s");
    if (pl->store[0] != LM_NONE && pl->store[1] != LM_NONE && pl->store[LM_STORE - 1] != LM_NONE)
      bk_tip_line(t, "Your store is full: the %s goes back%s", lm_tile_name(pl->store[0]), costs);
    else bk_tip_line(t, "Into your store%s", costs);
    return true;
  }
  case M_BUY: {
    int tile = s->market[b];
    if (tile == LM_NONE) return false;
    t->kind = "tile";
    say_tile(t, tile, "Buy the %s");
    bk_tip_line(t, "2 silver, into your store (you have %d)", pl->silver);
    return true;
  }
  case M_BUILD: {
    int tile = pl->store[b];
    int pts = lm_move_points(s, m, &region);
    t->kind = "space";
    bk_tip_title(t, "Build the %s here", lm_tile_name(tile));
    bk_tip_line(t, "%s", rule_words("tile", tile, lm_tile_effect(tile)));
    bk_tip_line(t, "%s space, number %d", lm_kind_name[lm_map[c].kind], lm_map[c].number);
    if (region >= 0) bk_tip_line(t, "Fills this %s region: +%d now%s", lm_kind_name[lm_region_kind[region]], pts, costs);
    else if (pts) bk_tip_line(t, "+%d points now%s", pts, costs);
    else {
      int filled = 0, r = lm_map[c].region;
      for (int i = 0; i < LM_SPACES; i++) filled += lm_map[i].region == r && pl->estate[i] != LM_NONE;
      bk_tip_line(t, "%d of %d spaces of this region after it%s", filled + 1, lm_region_size[r], costs);
    }
    tile_face(t, tile);
    return true;
  }
  case M_SELL:
    t->kind = "crates";
    bk_tip_title(t, "Sell %d crate%s of %d", pl->goods[b], plural(pl->goods[b]), b + 1);
    bk_tip_line(t, "%d points each, and one silver", lm_crate_points(s->players));
    bk_tip_line(t, "+%d points%s", pl->goods[b] * lm_crate_points(s->players), costs);
    return true;
  case M_HIRE:
    t->kind = "farmhands";
    bk_tip_title(t, "Hire two farmhands");
    bk_tip_line(t, "Farmhands turn later dice up or down by one");
    bk_tip_line(t, "Every two left at the end are a point (you have %d)", pl->workers);
    return true;
  case M_QUAY:
    t->kind = "quay";
    bk_tip_title(t, "Bring the crates of quay %d", b + 1);
    bk_tip_line(t, "%d crate%s of %d into your cellar, to sell with a %d later", s->quay[b], plural(s->quay[b]), b + 1, b + 1);
    return true;
  case M_SKIP:
    t->kind = "sign";
    bk_tip_title(t, "Leave it");
    bk_tip_line(t, "Do not use this effect");
    return true;
  case M_DONE:
    t->kind = "sign";
    bk_tip_title(t, "End your turn");
    bk_tip_line(t, "Keep your silver and pass the dice on");
    return true;
  default: return false;
  }
}

/* the choice on the table at a region's thing now (a person's turn), -1 none: its words are the choice's */
static int target_at(int id) {
  const mg_game *g = T.g;
  const lm_state *s = &g->shown;
  if (g->targets_dirty || mg_busy(g) || g->over || mg_seat_is_cpu(g, g->turn)) return -1;
  for (int i = 0; i < g->ntargets; i++) {
    const mg_target *tg = &g->target[i];
    bk_move m = tg->move;
    int type = tg->kind == TG_MOVE ? lm_move_type(m) : -1;
    if (id >= R_DIE && id < R_DIE + 3) {
      if ((tg->kind == TG_DIE || (tg->kind == TG_BACK && tg->slot < 0)) && tg->die == id - R_DIE) return i;
    } else if (id >= R_STALL && id < R_QUAY) {
      int d = (id - R_STALL) / LM_DEPOT_SLOTS, k = (id - R_STALL) % LM_DEPOT_SLOTS;
      if (type == M_TAKE && lm_move_b(m) == d && lm_move_c(m) == k) return i;
    } else if (id >= R_QUAY && id < R_MARKET) {
      if (type == M_QUAY && lm_move_b(m) == id - R_QUAY) return i;
    } else if (id >= R_MARKET && id < R_DIE) {
      if (type == M_BUY && lm_move_b(m) == id - R_MARKET) return i;
    } else if (id == R_SIGN) {
      if (type == M_DONE || type == M_SKIP) return i;
    } else if (id < R_STALL && id / R_SEAT_N == s->seat) {
      int k = id % R_SEAT_N;
      if (k == R_HANDS && type == M_HIRE) return i;
      if (k >= R_STORE && k < R_CELLAR && (tg->kind == TG_STORE || (tg->kind == TG_BACK && tg->slot >= 0)) && tg->slot == k - R_STORE) return i;
      if (k >= R_CELLAR && k < R_SPACE && type == M_SELL && lm_move_b(m) == k - R_CELLAR) return i;
      if (k >= R_SPACE && type == M_BUILD && lm_move_c(m) == k - R_SPACE) return i;
    }
  }
  return -1;
}

/* ── things on the table, whatever is legal now ── */
static bool say_region(int id, bk_tip_text *t) {
  const mg_game *g = T.g;
  const lm_state *s = &g->shown;
  int season = s->season < LM_SEASONS ? s->season : LM_SEASONS - 1;
  if (id < R_STALL) {
    int seat = id / R_SEAT_N, k = id % R_SEAT_N;
    if (seat >= s->players) { t->absent = true; return false; }
    const lm_player *pl = &s->p[seat];
    const char *who = mg_seat_name(seat);
    t->accent = bk_seat_color(seat);
    if (k == R_STRIP) {
      t->kind = "seat";
      bk_tip_title(t, "%s%s", who, seat == s->seat && !g->over ? ", to play" : "");
      if (mg_seat_is_cpu(g, seat)) bk_tip_line(t, "Computer, %s", cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[seat]));
      else bk_tip_line(t, "A person");
      bk_tip_line(t, "%d point%s now, %d with the end scoring", pl->points, plural(pl->points), lm_score(pl));
      bk_tip_line(t, "%d of %d spaces built", lm_filled(pl), LM_SPACES);
      return true;
    }
    if (k == R_HANDS) {
      t->kind = "farmhands";
      bk_tip_title(t, "%s's farmhands: %d", who, pl->workers);
      bk_tip_line(t, "Each turns a die up or down by one (six wraps to one)");
      bk_tip_line(t, "A die spent on hiring brings two; every two left at the end are a point");
      return true;
    }
    if (k == R_SILVER) {
      t->kind = "silver";
      bk_tip_title(t, "%s's silver: %d", who, pl->silver);
      bk_tip_line(t, "Two buy a market tile, once a turn");
      bk_tip_line(t, "Each piece left at the end is a point");
      return true;
    }
    if (k < R_CELLAR) {
      int tile = pl->store[k - R_STORE];
      if (tile == LM_NONE) {
        t->kind = "slot";
        bk_tip_title(t, "%s's store: empty place", who);
        bk_tip_line(t, "The store holds %d tiles; a fourth sends the oldest back", LM_STORE);
        return true;
      }
      t->kind = "tile";
      say_tile(t, tile, "%s, in store");
      bk_tip_line(t, "Built with a die showing the number of an empty %s space touching the estate", lm_kind_name[lm_tile_kind(tile)]);
      return true;
    }
    if (k < R_SPACE) {
      int n = k - R_CELLAR + 1, have = pl->goods[n - 1];
      t->kind = "crates";
      bk_tip_title(t, "%s's crates of %d: %d", who, n, have);
      bk_tip_line(t, "Sell them all with a %d: %d points each and one silver", n, lm_crate_points(s->players));
      bk_tip_line(t, "Every two unsold at the end are a point");
      return true;
    }
    int sp = k - R_SPACE;
    if (sp >= LM_SPACES) { t->absent = true; return false; }
    const lm_space *m = &lm_map[sp];
    int filled = 0;
    for (int i = 0; i < LM_SPACES; i++) filled += lm_map[i].region == m->region && pl->estate[i] != LM_NONE;
    int tile = pl->estate[sp];
    if (tile != LM_NONE) {
      t->kind = "built";
      say_tile(t, tile, "%s");
      bk_tip_line(t, "On %s's estate: %s space, number %d", who, lm_kind_name[m->kind], m->number);
    } else {
      t->kind = "space";
      bk_tip_title(t, "%s space, number %d", lm_kind_name[m->kind], m->number);
      bk_tip_line(t, "%s's estate, empty", who);
      bk_tip_line(t, "Build a %s tile here with a %d, touching a built tile", lm_kind_name[m->kind], m->number);
    }
    if (lm_region_size[m->region] > 1 || tile == LM_NONE)
      bk_tip_line(t, "Its region: %d of %d built; filling it now scores %d", filled, lm_region_size[m->region], lm_region_points(m->region, season));
    return true;
  }
  if (id < R_QUAY) {
    int d = (id - R_STALL) / LM_DEPOT_SLOTS, k = (id - R_STALL) % LM_DEPOT_SLOTS, tile = s->depot[d][k];
    if (tile == LM_NONE) {
      t->kind = "slot";
      bk_tip_title(t, "Stall %d: empty place", d + 1);
      bk_tip_line(t, "The stalls fill again at the start of each season");
      return true;
    }
    t->kind = "tile";
    say_tile(t, tile, "%s");
    bk_tip_line(t, "At stall %d: taken with a die showing %d", d + 1, d + 1);
    return true;
  }
  if (id < R_MARKET) {
    int q = id - R_QUAY;
    t->kind = "quay";
    bk_tip_title(t, "Quay %d: %d crate%s waiting", q + 1, s->quay[q], plural(s->quay[q]));
    bk_tip_line(t, "Building a barge brings every crate of one quay into your cellar");
    bk_tip_line(t, "A crate arrives at a quay each round");
    return true;
  }
  if (id < R_DIE) {
    int k = id - R_MARKET, tile = s->market[k];
    if (tile == LM_NONE) {
      t->kind = "slot";
      bk_tip_title(t, "Market: empty place");
      bk_tip_line(t, "The market fills again at the start of each season");
      return true;
    }
    t->kind = "tile";
    say_tile(t, tile, "%s, in the market");
    bk_tip_line(t, "Two silver buy it, once a turn, with no die");
    return true;
  }
  if (id < R_SIGN) {
    int d = id - R_DIE;
    t->kind = "die";
    if (d == LM_DIE_FREE) {
      bk_tip_title(t, "The keep's free die");
      bk_tip_line(t, "Any number, at no cost; building a keep gives one");
    } else if (s->dice[d]) {
      bk_tip_title(t, "A die showing %d", s->dice[d]);
      bk_tip_line(t, "%s uses it to take, build, sell or hire", mg_seat_name(s->seat));
    } else {
      bk_tip_title(t, "A die, used or not yet rolled");
      bk_tip_line(t, "Two dice are rolled at the start of each turn");
    }
    return true;
  }
  if (id == R_SIGN) {
    t->kind = "sign";
    bk_tip_title(t, s->phase == ST_ACT ? "End the turn" : "Leave it");
    bk_tip_line(t, s->phase == ST_ACT ? "Pass the dice on; silver is kept" : "Leave the effect unused");
    return true;
  }
  if (id == R_SEASON) {
    t->kind = "season";
    bk_tip_title(t, "Season %d of %d, round %d of %d", season + 1, LM_SEASONS, (s->round < LM_ROUNDS ? s->round : LM_ROUNDS - 1) + 1, LM_ROUNDS);
    bk_tip_line(t, "Filling a region scores its size points plus this season's bonus");
    bk_tip_line(t, "The bonus now: %d (it shrinks each season: 10, 8, 6, 4, 2)", lm_region_points(0, season) - lm_region_size[0] * (lm_region_size[0] + 1) / 2);
    return true;
  }
  t->absent = true;
  return false;
}

/* every tile kind: its tooltip says its effect (lm_tile_effect, what the rules do) */
static void rules_audit(void) {
  bk_tip_rules_reset();
  for (int tile = 0; tile < LM_TILES; tile++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_tile(&x, tile, "%s");
    rule_check(&x, "tile", tile, lm_tile_effect(tile));
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  const mg_game *g = T.g;
  if (!g || !g->match) return false;
  if (thing < BK_TIP_REGION) {
    if (g->targets_dirty || thing >= g->ntargets) { t->absent = true; return false; }
    if (say_target(&g->target[thing], t)) return true;
    t->absent = true;
    return false;
  }
  int id = thing - BK_TIP_REGION, tg = target_at(id);
  if (tg >= 0) {
    memset(t, 0, sizeof *t);
    if (say_target(&g->target[tg], t)) return true;
    memset(t, 0, sizeof *t);
  }
  return say_region(id, t);
}

static cw_rect box(ly_point c, float hx, float hz) {
  cw_vec2 a = view_project((t3_vec3){ c.x - hx, VIEW_BOARD_TOP, c.z - hz }), b = view_project((t3_vec3){ c.x + hx, VIEW_BOARD_TOP, c.z + hz });
  float x0 = fminf(a.x, b.x), y0 = fminf(a.y, b.y);
  return (cw_rect){ x0, y0, fabsf(b.x - a.x), fabsf(b.y - a.y) };
}

/* the seat whose estate a thing is on (its spaces, store, cellar, plate), -1 for the shared table; a choice on a person's
 * estate (a build, a store place, crates to sell, farmhands to hire) is the seat playing */
static int seat_of(int thing, void *user) {
  (void)user;
  const mg_game *g = T.g;
  if (!g) return -1;
  if (thing >= BK_TIP_REGION) return thing - BK_TIP_REGION < R_STALL ? (thing - BK_TIP_REGION) / R_SEAT_N : -1;
  if (thing < 0 || thing >= g->ntargets) return -1;
  const mg_target *tg = &g->target[thing];
  int type = tg->kind == TG_MOVE ? lm_move_type(tg->move) : -1;
  if (tg->kind == TG_STORE || (tg->kind == TG_BACK && tg->slot >= 0) || type == M_BUILD || type == M_SELL || type == M_HIRE) return g->shown.seat;
  return -1;
}

void tips_init(const mg_game *g) {
  T.g = g;
  /* at most 440 wide: the middle column between the four estates is about 488 at 1080 high, so a box there (a stall's
   * tile, the market) never reaches another seat's plate */
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES, .max_width = 440, .seat_of = seat_of });
}

void tips_frame(const mg_game *g, float dt) {
  T.g = g;
  if (g->help || g->over) { bk_tip_hide(T.tip, dt); return; }
  const lm_state *s = &g->shown;
  const ly_table *ly = view_layout();
  cw_rect strip_of_turn = { 0 };
  for (int p = 0; p < s->players; p++) {
    int base = p * R_SEAT_N;
    for (int sp = 0; sp < LM_SPACES; sp++) bk_tip_region(T.tip, base + R_SPACE + sp, box(ly_space(ly, p, sp), 0.8f, 0.72f));
    for (int k = 0; k < LM_STORE; k++) bk_tip_region(T.tip, base + R_STORE + k, box(ly_store(ly, p, k), 0.85f, 0.8f));
    for (int k = 0; k < 6; k++) bk_tip_region(T.tip, base + R_CELLAR + k, box(ly_cellar(ly, p, k), 0.6f, 0.8f));
    ly_point o = ly_plate(ly, p);
    cw_rect strip = box((ly_point){ o.x + 4.6f, o.z }, 4.6f, 0.62f);
    bk_tip_region(T.tip, base + R_STRIP, strip);
    if (p == s->seat) strip_of_turn = strip;
    ly_point w = ly_workers(ly, p), sv = ly_silver(ly, p);
    bk_tip_region(T.tip, base + R_HANDS, box((ly_point){ w.x - 0.1f, w.z }, 0.9f, 0.62f));
    bk_tip_region(T.tip, base + R_SILVER, box((ly_point){ sv.x - 0.3f, sv.z }, 0.9f, 0.62f));
  }
  for (int d = 0; d < LM_DEPOTS; d++) {
    for (int k = 0; k < LM_DEPOT_SLOTS; k++) bk_tip_region(T.tip, R_STALL + d * LM_DEPOT_SLOTS + k, box(ly_stall_slot(d, k), 0.8f, 0.72f));
    bk_tip_region(T.tip, R_QUAY + d, box(ly_quay(d), 0.65f, 0.6f));
  }
  for (int k = 0; k < LM_MARKET; k++) bk_tip_region(T.tip, R_MARKET + k, box(ly_market(k), 0.85f, 0.8f));
  for (int d = 0; d < 3; d++)
    if (d < 2 || s->dice[2]) bk_tip_region(T.tip, R_DIE + d, box(ly_die(d), 0.7f, 0.7f));
  bool sign = false;
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].kind == TG_MOVE && (lm_move_type(g->target[i].move) == M_DONE || lm_move_type(g->target[i].move) == M_SKIP)) sign = true;
  if (sign && !mg_busy(g)) bk_tip_region(T.tip, R_SIGN, box(ly_sign(), 1.1f, 0.5f));
  ly_point tr = ly_track();
  bk_tip_region(T.tip, R_SEASON, box(tr, 6.2f, 1.3f));
  /* keep the box off the prompt line, and off the dice while one is being chosen (the other choices) */
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  bk_tip_keepout(T.tip, (cw_rect){ sz.x * 0.5f - 470 * u, sz.y - 46 * u, 940 * u, 38 * u });
  if (g->mode == UI_DIE && bk_tip_focus(T.tip) >= 0 && bk_tip_focus(T.tip) < BK_TIP_REGION) { /* the pad on a die */
    ly_point a = ly_die(0), b = ly_die(2);
    bk_tip_keepout(T.tip, box((ly_point){ (a.x + b.x) * 0.5f, a.z }, (b.x - a.x) * 0.5f + 0.8f, 0.9f));
  }
  bool person = !mg_seat_is_cpu(g, g->turn) && !mg_busy(g);
  if (person && strip_of_turn.w > 0) bk_tip_keepout(T.tip, strip_of_turn);
  /* every other seat's plate, a rectangle a group of its words: the box covers the table before another seat's words.
   * With four estates each one is boxed in by plates above and below, and a tall box beside a thing on an estate may not
   * fit between them: it may then cover the plate of the estate the thing is on (its own seat's words, seat_of), never
   * another seat's */
  for (int p = 0; p < s->players; p++)
    if (!(person && p == g->turn))
      for (int k = 0; k < VIEW_PLATE_PARTS; k++) bk_tip_avoid_seat(T.tip, view_plate_part(p, k), p);
  if (bk_tip_rules_on()) rules_audit(); /* the rules-in-words check (BK_TIP_RULES=1), each frame */

  bk_tip_draw(T.tip, g->sel, person ? g->turn : -1, dt);
}
