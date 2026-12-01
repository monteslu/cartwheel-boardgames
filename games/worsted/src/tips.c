/* Worsted tooltips (bk_tip.h): whatever the pad cursor is on or the pointer rests on, in words beside it, with the face
 * of a card or a tile big above the words, and the held look closer.
 *
 * The inventory (TIP_KINDS):
 *   space         an empty build space: its town, the industries it takes, a build there now
 *   tile          a built industry tile: whose, its level, flipped or not, cubes or barrels left, points, income and
 *                 link points, a sale now (close-up: the tile's face)
 *   line          a canal or railway line: its ends, whose (or open), what it would score, laying it now
 *   market        an outside market space with a market tile: what it buys, its barrel and bonus (close-up: the tile)
 *   market space  an outside market space without a buyer: blank, or closed at this many players
 *   board         an industry on the player's board: the next tile, how many are left, developing it now (close-up)
 *   card          a card in the hand row: what it builds, how many held, whose (close-up: the card)
 *   plaque        take a loan, scout, pass, done
 *   coal market   the price board's coal: cubes left, the next price
 *   iron market   the price board's iron: cubes left, the next price
 *   seat          a seat panel: who, points, money, income, spending, cards and tiles
 *   era           the era bar: era, round, cards left to draw
 * Things: the select targets while their move is legal (a parked target is absent), and a HUD region per table thing
 * (projected each frame) so the pointer reaches every space, line, market, board tile, card and plaque whatever is
 * legal; a target and the region at its spot give the same words. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "view_internal.h"

static const char *const TIP_KINDS[] = { "space", "tile", "line", "market", "market space", "board", "card", "plaque", "coal market", "iron market", "seat", "era", NULL };
static const char *const TIP_FACES[] = { "tile", "market", "board", "card", NULL };

/* HUD region ids */
enum {
  R_LINE0 = 0,
  R_SLOT0 = R_LINE0 + WO_NLINE,
  R_MKT0 = R_SLOT0 + WO_NSLOT,
  R_MAT0 = R_MKT0 + WO_NMSLOT,
  R_BTN0 = R_MAT0 + WO_NIND,
  R_HAND0 = R_BTN0 + LY_BTNS,
  R_COAL = R_HAND0 + LY_HAND_SLOTS,
  R_IRON,
  R_SEAT0,
  R_ERA = R_SEAT0 + WO_MAX_P,
  R_COUNT
};

static bk_tip *TIP;
static const char *const IND_LOW[WO_NIND] = { "mill", "works", "pottery", "colliery", "ironworks", "brewery" };

static cw_color seat_col(int p) { return cw_hex((WO_SEAT_RGB[p] << 8) | 0xff); }
static cw_color ind_col(int i) { return cw_hex((WO_IND_RGB[i] << 8) | 0xff); }
static const char *who_of(int p) { return WO_SEAT_NAMES[p]; }
static int to_move(void) { return bk_match_over(WV.g->match) ? -1 : bk_match_turn(WV.g->match); }
static int shown_seat(void) { /* whose board and hand the right column shows */
  const wo_state *s = wo_game_state(WV.g);
  return bk_match_over(WV.g->match) ? s->cur : bk_match_turn(WV.g->match);
}

/* the legal move on a target now (BK_MOVE_NONE: none) */
static bk_move move_on(int target) { return target >= 0 && target < LY_TARGETS ? WV.g->tmove[target] : BK_MOVE_NONE; }

/* ── the words of each table thing ── */
/* a tile's rule check item: its industry and level ("mill 1"), the name BK_TIP_DROP_RULE takes */
static const char *tile_item(int ind, int lv) {
  static char buf[48];
  snprintf(buf, sizeof buf, "%s %d", IND_LOW[ind], lv + 1);
  return buf;
}
/* a tile's rule in words, every number from WO_TILES (the table the rules read): what it costs, what it scores once
 * flipped and what flips it. BK_TIP_DROP_RULE=<industry level> (bk_tip.h) leaves that tile's out (the rule words
 * check's control). */
static void def_lines(bk_tip_text *t, int ind, int lv) {
  if (bk_tip_rule_dropped(tile_item(ind, lv))) return;
  const wo_tile_def *d = &WO_TILES[ind][lv];
  char need[48] = "";
  if (d->coal || d->iron) snprintf(need, sizeof need, " plus %d coal and %d iron", d->coal, d->iron);
  bk_tip_line(t, "Costs %d%s%s", d->cost, need, !d->canal ? "; railway era only" : !d->rail ? "; canal era only" : "");
  bk_tip_line(t, "Once flipped: %d points, %+d income, %d link point%s", d->vp, d->income, d->link, d->link == 1 ? "" : "s");
  if (ind == WO_COAL || ind == WO_IRON) bk_tip_line(t, "Comes with %d %s; flips when the last is used", d->cubes, ind == WO_COAL ? "coal" : "iron");
  else if (ind == WO_BREW) bk_tip_line(t, "Brews 1 barrel (2 in the railway era); flips when the last is drunk");
  else bk_tip_line(t, "Flips when sold; selling it takes %d beer", d->beer);
}
static void tile_words(const wo_state *s, int k, bk_tip_text *t) {
  int o = s->slot_owner[k], ind = s->slot_ind[k], lv = s->slot_lvl[k];
  const wo_tile_def *d = &WO_TILES[ind][lv];
  t->kind = "tile";
  t->accent = seat_col(o);
  bk_tip_title(t, "%s's %s, level %d", who_of(o), IND_LOW[ind], lv + 1);
  (void)d;
  bk_tip_line(t, "In %s, %s", WO_PLACES[WO_SLOT_PLACE[k]].name, s->slot_flip[k] ? "flipped: scores at the era's end" : "not flipped yet");
  def_lines(t, ind, lv);
  if (!s->slot_flip[k] && (ind == WO_COAL || ind == WO_IRON)) bk_tip_line(t, "%d %s cube%s left on it", s->slot_res[k], ind == WO_COAL ? "coal" : "iron", s->slot_res[k] == 1 ? "" : "s");
  else if (!s->slot_flip[k] && ind == WO_BREW) bk_tip_line(t, "%d barrel%s left on it", s->slot_res[k], s->slot_res[k] == 1 ? "" : "s");
  bk_tip_card(t, WO_FACE_TILE0 + ind * 8 + lv);
}
static void space_words(const wo_state *s, int k, bk_tip_text *t) {
  t->kind = "space";
  bk_tip_title(t, "Build space in %s", WO_PLACES[WO_SLOT_PLACE[k]].name);
  char takes[96] = "";
  for (int i = 0, n = 0; i < WO_NIND; i++)
    if (WO_SLOT_MASK[k] & (1 << i)) {
      size_t L = strlen(takes);
      snprintf(takes + L, sizeof takes - L, "%s%s", n++ ? " or " : "", IND_LOW[i]);
    }
  bk_tip_line(t, "Empty; takes a %s", takes);
}
static void slot_words(const wo_state *s, int k, int target, bk_tip_text *t) {
  if (s->slot_owner[k] >= 0) tile_words(s, k, t);
  else space_words(s, k, t);
  int turn = to_move();
  /* a move here now: the targets on this space */
  for (int h = 0; h < 3; h++) {
    int tg = h < 2 ? LY_T_BUILD0 + k * 2 + h : LY_T_SELL0 + k;
    if (target >= 0 && tg != target) continue;
    bk_move m = move_on(tg);
    if (m == BK_MOVE_NONE || turn < 0) continue;
    if (wo_mv_kind(m) == WO_MV_BUILD) {
      int b = wo_mv_b(m), lv = wo_lowest_level(s, turn, b);
      bk_tip_line(t, "%s may build a %s, level %d, here for %d", who_of(turn), IND_LOW[b], lv + 1, wo_move_cost(s, m));
      if (s->slot_owner[k] < 0) { /* the tile it would get, big, and its rule */
        bk_tip_card(t, WO_FACE_TILE0 + b * 8 + lv);
        def_lines(t, b, lv);
      }
    } else if (wo_mv_kind(m) == WO_MV_SELL) bk_tip_line(t, "%s may sell it now", who_of(turn));
  }
}
static void line_words(const wo_state *s, int l, bk_tip_text *t) {
  const wo_line_def *d = &WO_LINES[l];
  int o = s->link[l];
  t->kind = "line";
  const char *what = d->canal && d->rail ? "Canal or railway" : d->canal ? "Canal" : "Railway";
  if (o >= 0) {
    t->accent = seat_col(o);
    bk_tip_title(t, "%s's %s", who_of(o), s->era ? "railway" : "canal");
  } else bk_tip_title(t, "%s line", what);
  bk_tip_line(t, "%s to %s", WO_PLACES[d->a].name, WO_PLACES[d->b].name);
  int v = wo_place_link_value(s, d->a) + wo_place_link_value(s, d->b);
  bk_tip_line(t, "Scores %d point%s at the era's end (link points at both ends)", v, v == 1 ? "" : "s");
  if (o < 0) {
    if (!(s->era ? d->rail : d->canal)) bk_tip_line(t, "No %s can be laid here", s->era ? "railway" : "canal");
    else bk_tip_line(t, "Open: a %s costs %s", s->era ? "railway" : "canal", s->era ? "5 and a coal" : "3");
  }
  bk_move m = move_on(LY_T_LINK0 + l);
  int turn = to_move();
  if (m != BK_MOVE_NONE && turn >= 0) bk_tip_line(t, "%s may lay it now for %d", who_of(turn), wo_move_cost(s, m));
}
static const char *const BUYS[WO_NMT] = { "", "mills", "works", "potteries", "mills, works and potteries" };
static void market_words(const wo_state *s, int m, bk_tip_text *t) {
  const wo_place_def *pd = &WO_PLACES[WO_MSLOT_PLACE[m]];
  int tile = s->mtile[m];
  if (tile <= WO_MT_BLANK) {
    t->kind = "market space";
    bk_tip_title(t, "%s", pd->name);
    bk_tip_line(t, tile == WO_MT_BLANK ? "This space buys nothing" : "Closed: opens only with more players");
    bk_tip_line(t, "Lines to it still score 2 link points");
    return;
  }
  t->kind = "market";
  bk_tip_title(t, "%s buys %s", pd->name, BUYS[tile]);
  static const char *const PAYS[4] = { "5 money", "a free develop", "%d points", "2 income" };
  char bon[48];
  snprintf(bon, sizeof bon, PAYS[pd->bonus], pd->bonus_n);
  if (s->mbeer[m]) bk_tip_line(t, "Its barrel: a sale may drink it and earn %s", bon);
  else bk_tip_line(t, "Its barrel is gone (it paid %s)", bon);
  bk_tip_line(t, "Lines to it score 2 link points");
  bk_move mv = move_on(LY_T_MKT0 + m);
  int turn = to_move();
  if (mv != BK_MOVE_NONE && turn >= 0) bk_tip_line(t, "%s may sell to it now", who_of(turn));
  bk_tip_card(t, WO_FACE_MT0 + tile);
}
static void board_words(const wo_state *s, int i, bk_tip_text *t) {
  int seat = shown_seat();
  if (seat < 0) seat = s->cur;
  int lv = wo_lowest_level(s, seat, i), left = 0;
  for (int l = 0; l < WO_LEVELS[i]; l++) left += s->p[seat].tiles[i][l];
  t->kind = "board";
  t->accent = ind_col(i);
  if (lv < 0) {
    bk_tip_title(t, "%s: no %s tiles left", who_of(seat), IND_LOW[i]);
    bk_tip_line(t, "Every %s tile is built or developed", IND_LOW[i]);
    bk_tip_card(t, WO_FACE_GONE0 + i);
    return;
  }
  bk_tip_title(t, "%s's next %s, level %d", who_of(seat), IND_LOW[i], lv + 1);
  def_lines(t, i, lv);
  bk_tip_line(t, "%d %s tile%s left on the board", left, IND_LOW[i], left == 1 ? "" : "s");
  bk_move m = move_on(LY_T_MAT0 + i);
  if (m != BK_MOVE_NONE) bk_tip_line(t, wo_mv_kind(m) == WO_MV_FREEDEV ? "May develop it now, free" : "May develop it now for an iron (%d)", wo_move_cost(s, m));
  bk_tip_card(t, WO_FACE_TILE0 + i * 8 + lv);
}
static void card_words(const wo_state *s, int c, bk_tip_text *t) {
  int seat = WV.g->hand_seat;
  t->kind = "card";
  if (c < WO_NTOWN) {
    bk_tip_title(t, "Town card: %s", WO_PLACES[c].name);
    bk_tip_line(t, "Builds any industry on a free space in %s", WO_PLACES[c].name);
  } else if (c == WO_C_WILDLOC) {
    bk_tip_title(t, "Any town card");
    bk_tip_line(t, "Builds in any town, as a town card would");
  } else if (c == WO_C_WILDIND) {
    bk_tip_title(t, "Any industry card");
    bk_tip_line(t, "Builds any industry in a town of your network");
  } else {
    static const char *const W[5] = { "an ironworks", "a colliery", "a pottery", "a brewery", "a mill or a works" };
    bk_tip_title(t, "Industry card: %s", wo_card_name(c));
    bk_tip_line(t, "Builds %s in a town of your network", W[c - WO_C_IRON]);
  }
  bk_tip_line(t, "Every action is paid for with a card");
  if (seat >= 0) {
    t->accent = seat_col(seat);
    bk_tip_line(t, "%s holds %d", who_of(seat), s->p[seat].hand[c]);
  }
  bk_move m = move_on(LY_T_CARD0 + c);
  if (m != BK_MOVE_NONE) bk_tip_line(t, "%s", s->scout_left > 0 ? "May be discarded to scout now" : "May pay for the action now");
  bk_tip_card(t, wo_card_face(c));
}
static void plaque_words(const wo_state *s, int b, bk_tip_text *t) {
  t->kind = "plaque";
  int turn = to_move();
  switch (b) {
  case LY_BTN_LOAN:
    bk_tip_title(t, "Take a loan");
    bk_tip_line(t, "Take 30 money now; your income drops three levels");
    if (turn >= 0) bk_tip_line(t, "%s's income would become %+d", who_of(turn), wo_income_level(wo_level_top(wo_income_level(s->p[turn].inc) - 3)));
    break;
  case LY_BTN_SCOUT:
    bk_tip_title(t, "Scout");
    bk_tip_line(t, "Discard three cards for an any-town and an any-industry card");
    break;
  case LY_BTN_PASS:
    bk_tip_title(t, "Pass");
    bk_tip_line(t, "Spend the action doing nothing; a card is still discarded");
    break;
  default:
    bk_tip_title(t, "Done");
    bk_tip_line(t, "Stop: no more selling, developing or railways this action");
    break;
  }
  bk_tip_line(t, move_on(LY_T_BTN0 + b) != BK_MOVE_NONE ? "Can be chosen now" : "Not open right now");
}
static void price_words(const wo_state *s, bool coal, bk_tip_text *t) {
  int n = coal ? s->coal_mkt : s->iron_mkt, cap = coal ? WO_COAL_SPACES : WO_IRON_SPACES;
  t->kind = coal ? "coal market" : "iron market";
  bk_tip_title(t, "%s market", coal ? "Coal" : "Iron");
  bk_tip_line(t, "%d of %d cubes left", n, cap);
  bk_tip_line(t, "The next cube bought costs %d", coal ? wo_coal_price(n) : wo_iron_price(n));
  bk_tip_line(t, coal ? "Coal comes from the nearest joined colliery first; bought here through a line to a market"
                      : "Iron comes from any ironworks first, else it is bought here");
  bk_tip_line(t, "%d %s cubes on the board's tiles", coal ? wo_coal_total(s) : wo_iron_total(s), coal ? "coal" : "iron");
}
static void seat_words(const wo_state *s, int p, bk_tip_text *t) {
  const wo_player *pl = &s->p[p];
  const bk_seat *st = &WV.g->seat[p];
  t->kind = "seat";
  t->accent = seat_col(p);
  bk_tip_title(t, "%s%s", who_of(p), to_move() == p ? ", to play" : "");
  bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
  bk_tip_line(t, "%d points, %d money, income %+d%s", pl->vp, pl->money, wo_income_level(pl->inc), pl->loans ? " (after loans)" : "");
  bk_tip_line(t, "Spent %d this round (least spent goes first next round)", pl->spent);
  int tiles = 0, flipped = 0, links = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] == p) tiles++, flipped += s->slot_flip[k] != 0;
  for (int l = 0; l < WO_NLINE; l++) links += s->link[l] == p;
  bk_tip_line(t, "%d tiles built (%d flipped), %d lines", tiles, flipped, links);
  bk_tip_line(t, "%d cards in hand, shown in the panel", wo_hand_count(s, p));
}
static void era_words(const wo_state *s, bk_tip_text *t) {
  int rounds = wo_rounds_for(s->players);
  t->kind = "era";
  bk_tip_title(t, "%s, round %d of %d", s->era ? "Railway era" : "Canal era", s->round > rounds ? rounds : s->round, rounds);
  bk_tip_line(t, "%d cards left to draw", wo_deck_count(s));
  bk_tip_line(t, s->era ? "The last era: railways cost 5 and a coal" : "Canals cost 3; one tile per town each; canals and level 1 tiles go at the end");
  bk_tip_line(t, "At the era's end lines score their link points, then flipped tiles score");
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!WV.g->match) return false;
  const wo_state *s = wo_game_state(WV.g);
  if (thing >= BK_TIP_REGION) {
    int id = thing - BK_TIP_REGION;
    if (id >= R_LINE0 && id < R_SLOT0) line_words(s, id - R_LINE0, t);
    else if (id < R_MKT0) slot_words(s, id - R_SLOT0, -1, t);
    else if (id < R_MAT0) market_words(s, id - R_MKT0, t);
    else if (id < R_BTN0) board_words(s, id - R_MAT0, t);
    else if (id < R_HAND0) plaque_words(s, id - R_BTN0, t);
    else if (id < R_COAL) {
      int j = id - R_HAND0, card = -1;
      for (int c = 0; c < WO_NCARD; c++)
        if (WV.g->hand_slot[c] == j) card = c;
      if (card < 0) return t->absent = true, false;
      card_words(s, card, t);
    } else if (id == R_COAL || id == R_IRON) price_words(s, id == R_COAL, t);
    else if (id < R_ERA) {
      if (id - R_SEAT0 >= s->players) return t->absent = true, false;
      seat_words(s, id - R_SEAT0, t);
    } else if (id == R_ERA) era_words(s, t);
    else return false;
    return true;
  }
  if (thing < 0 || thing >= LY_TARGETS || WV.g->tmove[thing] == BK_MOVE_NONE) return t->absent = true, false; /* parked */
  if (thing < LY_T_SELL0) slot_words(s, (thing - LY_T_BUILD0) / 2, thing, t);
  else if (thing < LY_T_LINK0) slot_words(s, thing - LY_T_SELL0, thing, t);
  else if (thing < LY_T_MKT0) line_words(s, thing - LY_T_LINK0, t);
  else if (thing < LY_T_MAT0) market_words(s, thing - LY_T_MKT0, t);
  else if (thing < LY_T_CARD0) board_words(s, thing - LY_T_MAT0, t);
  else if (thing < LY_T_BTN0) card_words(s, thing - LY_T_CARD0, t);
  else plaque_words(s, thing - LY_T_BTN0, t);
  return true;
}

/* the rule words check (bk_tip.h, run with BK_TIP_RULES=1): every tile of every industry and level says its rule in words,
 * with the numbers the rules read (cost, coal, iron, points, income, link points, and its beer, cubes or barrels); every
 * market tile names what it buys and what its barrel pays; every card says what it builds. Fields bk.tip_rules,
 * bk.tip_rules_missing, bk.tip_rules_ok; control BK_TIP_DROP_RULE=<industry level> ("mill 1") */
static void rule_words_check(const wo_state *s) {
  bk_tip_rules_reset();
  char w[96];
  for (int ind = 0; ind < WO_NIND; ind++)
    for (int lv = 0; lv < WO_LEVELS[ind]; lv++) {
      const wo_tile_def *d = &WO_TILES[ind][lv];
      const char *item = tile_item(ind, lv);
      bk_tip_text t;
      memset(&t, 0, sizeof t);
      def_lines(&t, ind, lv);
      if (d->coal || d->iron) snprintf(w, sizeof w, "Costs %d plus %d coal and %d iron", d->cost, d->coal, d->iron);
      else snprintf(w, sizeof w, "Costs %d", d->cost);
      bk_tip_rule_expect(&t, item, w);
      snprintf(w, sizeof w, "%d points, %+d income, %d link", d->vp, d->income, d->link);
      bk_tip_rule_expect(&t, item, w);
      if (ind == WO_COAL || ind == WO_IRON) snprintf(w, sizeof w, "Comes with %d %s", d->cubes, ind == WO_COAL ? "coal" : "iron");
      else if (ind == WO_BREW) snprintf(w, sizeof w, "Brews 1 barrel");
      else snprintf(w, sizeof w, "takes %d beer", d->beer);
      bk_tip_rule_expect(&t, item, w);
    }
  for (int m = 0; m < WO_NMSLOT; m++) {
    if (s->mtile[m] <= WO_MT_BLANK) continue;
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    market_words(s, m, &t);
    snprintf(w, sizeof w, "buys %s", BUYS[s->mtile[m]]);
    bk_tip_rule_expect(&t, "market", w);
    static const char *const PAYS[4] = { "5 money", "a free develop", "%d points", "2 income" };
    const wo_place_def *pd = &WO_PLACES[WO_MSLOT_PLACE[m]];
    char bon[48];
    snprintf(bon, sizeof bon, PAYS[pd->bonus], pd->bonus_n);
    bk_tip_rule_expect(&t, "market", bon);
  }
  for (int c = 0; c < WO_NCARD; c++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    card_words(s, c, &t);
    bk_tip_rule_expect(&t, "card", "Builds");
  }
}

void wo_tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

/* a table rectangle (centre, half sizes along x and z, tilted about x by tilt) projected to the canvas */
static cw_rect proj(t3_vec3 c, float hx, float hz, float tilt) {
  float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
  for (int i = 0; i < 4; i++) {
    float sx = i & 1 ? hx : -hx, sz = i & 2 ? hz : -hz;
    t3_vec3 p = { c.x + sx, c.y - sz * sinf(tilt), c.z + sz * cosf(tilt) };
    cw_vec2 q = wo_view_screen(p);
    minx = fminf(minx, q.x), miny = fminf(miny, q.y), maxx = fmaxf(maxx, q.x), maxy = fmaxf(maxy, q.y);
  }
  return cw_rect_make(minx, miny, maxx - minx, maxy - miny);
}

void wo_tips_draw(float dt, bool covered) {
  if (bk_tip_rules_on() && WV.g->match) rule_words_check(wo_game_state(WV.g));
  if (covered || !WV.g->match || bk_match_over(WV.g->match)) {
    bk_tip_hide(TIP, dt);
    return;
  }
  const wo_state *s = wo_game_state(WV.g);
  /* lines first: a space drawn over a line's end wins the pointer */
  for (int l = 0; l < WO_NLINE; l++) bk_tip_region(TIP, R_LINE0 + l, proj(ly_line(l), 0.2f, 0.2f, 0));
  for (int k = 0; k < WO_NSLOT; k++) bk_tip_region(TIP, R_SLOT0 + k, proj(ly_slot(k), LY_SLOT * 0.5f, LY_SLOT * 0.5f, 0));
  for (int m = 0; m < WO_NMSLOT; m++)
    if (WO_PLACES[WO_MSLOT_PLACE[m]].kind == 2) bk_tip_region(TIP, R_MKT0 + m, proj(ly_mslot(m), 0.3f, 0.3f, 0));
  for (int i = 0; i < WO_NIND; i++) bk_tip_region(TIP, R_MAT0 + i, proj(ly_mat(i), 0.69f, 0.83f, -0.25f));
  for (int b = 0; b < LY_BTNS; b++) bk_tip_region(TIP, R_BTN0 + b, proj(ly_button(b), 1.07f, 0.45f, 0));
  for (int j = 0; j < LY_HAND_SLOTS; j++) {
    bool held = false;
    for (int c = 0; c < WO_NCARD; c++) held |= WV.g->hand_slot[c] == j;
    if (held && WV.g->hand_seat >= 0) bk_tip_region(TIP, R_HAND0 + j, proj(ly_hand(j), LY_CARD_W * 0.5f, LY_CARD_H * 0.5f, -0.55f));
  }
  t3_vec3 c0 = ly_coal(0), c1 = ly_coal(WO_COAL_SPACES - 1), i0 = ly_iron(0), i1 = ly_iron(WO_IRON_SPACES - 1);
  bk_tip_region(TIP, R_COAL, proj((t3_vec3){ (c0.x + c1.x) * 0.5f, c0.y, (c0.z + c1.z) * 0.5f }, (c1.x - c0.x) * 0.5f + 0.3f, (c1.z - c0.z) * 0.5f + 0.2f, 0));
  bk_tip_region(TIP, R_IRON, proj((t3_vec3){ (i0.x + i1.x) * 0.5f, i0.y, (i0.z + i1.z) * 0.5f }, (i1.x - i0.x) * 0.5f + 0.3f, (i1.z - i0.z) * 0.5f + 0.2f, 0));
  for (int p = 0; p < s->players; p++) bk_tip_region(TIP, R_SEAT0 + p, wo_hud_panel_rect(p));
  bk_tip_region(TIP, R_ERA, WV.era_rect);
  int turn = to_move();
  bool person = turn >= 0 && !wo_game_is_cpu(WV.g, turn);
  if (person) bk_tip_keepout(TIP, wo_hud_panel_rect(turn));
  cw_vec2 sz = cw_r2d_canvas_size();
  bk_tip_keepout(TIP, cw_rect_make(sz.x * 0.33f, sz.y * 0.872f, sz.x * 0.66f, sz.y * 0.128f)); /* the prompt band */
  bk_tip_draw(TIP, WV.g->sel, person ? turn : -1, dt);
  if (bk_tip_focus(TIP) >= 0) WV.stats.focus_shown++;
}
