/* Worsted rules (rules.h). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const char *const WO_IND_NAMES[WO_NIND] = { "Mill", "Works", "Pottery", "Colliery", "Ironworks", "Brewery" };
const int8_t WO_LEVELS[WO_NIND] = { 4, 8, 5, 4, 4, 4 };
/* count, cost, coal, iron, beer to sell, points, link points, income steps, cubes, canal era, railway era, can develop */
const wo_tile_def WO_TILES[WO_NIND][WO_MAX_LVL] = {
  { { 3, 12, 0, 0, 1, 5, 1, 5, 0, 1, 0, 1 }, { 2, 14, 1, 0, 1, 5, 2, 4, 0, 1, 1, 1 }, { 3, 16, 1, 1, 1, 9, 1, 3, 0, 1, 1, 1 },
    { 3, 18, 1, 1, 1, 12, 1, 2, 0, 1, 1, 1 } },
  { { 1, 8, 1, 0, 1, 3, 2, 5, 0, 1, 0, 1 }, { 2, 10, 0, 1, 1, 5, 1, 1, 0, 1, 1, 1 }, { 1, 12, 2, 0, 0, 4, 0, 4, 0, 1, 1, 1 },
    { 1, 8, 0, 1, 1, 3, 1, 6, 0, 1, 1, 1 }, { 2, 16, 1, 0, 2, 8, 2, 2, 0, 1, 1, 1 }, { 1, 20, 0, 0, 1, 7, 1, 6, 0, 1, 1, 1 },
    { 1, 16, 1, 1, 0, 9, 0, 4, 0, 1, 1, 1 }, { 2, 20, 0, 2, 1, 11, 1, 1, 0, 1, 1, 1 } },
  { { 1, 17, 0, 1, 1, 10, 1, 5, 0, 1, 1, 0 }, { 1, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1 }, { 1, 22, 2, 0, 2, 11, 1, 5, 0, 1, 1, 0 },
    { 1, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1 }, { 1, 24, 2, 0, 2, 20, 1, 5, 0, 0, 1, 1 } },
  { { 1, 5, 0, 0, 0, 1, 2, 4, 2, 1, 0, 1 }, { 2, 7, 0, 0, 0, 2, 1, 7, 3, 1, 1, 1 }, { 2, 8, 0, 1, 0, 3, 1, 6, 4, 1, 1, 1 },
    { 2, 10, 0, 1, 0, 4, 1, 5, 5, 1, 1, 1 } },
  { { 1, 5, 1, 0, 0, 3, 1, 3, 4, 1, 0, 1 }, { 1, 7, 1, 0, 0, 5, 1, 3, 4, 1, 1, 1 }, { 1, 9, 1, 0, 0, 7, 1, 2, 5, 1, 1, 1 },
    { 1, 12, 1, 0, 0, 9, 1, 1, 6, 1, 1, 1 } },
  { { 2, 5, 0, 1, 0, 4, 2, 4, 1, 1, 0, 1 }, { 2, 7, 0, 1, 0, 5, 2, 5, 1, 1, 1, 1 }, { 2, 9, 0, 1, 0, 7, 2, 5, 1, 1, 1, 1 },
    { 1, 9, 0, 1, 0, 10, 2, 5, 1, 0, 1, 1 } },
};
/* industry cards at 4, 3, 2 players: iron, coal, pottery, brewery, mill-or-works */
static const int8_t IND_CARDS[3][5] = { { 4, 4, 3, 5, 8 }, { 4, 3, 2, 5, 6 }, { 4, 2, 2, 5, 4 } };
/* market tiles at 2 players, then the ones 3 and 4 add */
static const int8_t MT_POOL[3][WO_NMT] = { { 2, 1, 1, 0, 1 }, { 2, 1, 2, 1, 1 }, { 2, 2, 2, 1, 2 } }; /* 2p, 3p, 4p */
static const int MARKET_LINK = 2; /* link value of an outside market */

static inline int pc_index(int players) { return players == 4 ? 0 : players == 3 ? 1 : 2; }
int wo_rounds_for(int players) { return players == 2 ? 10 : players == 3 ? 9 : 8; }

/* ── the board, worked out once ───────────────────────────────────── */
static struct {
  bool ready;
  int8_t place_lines[WO_NPLACE][8], place_nlines[WO_NPLACE];
  int8_t market_of_mslot[WO_NMSLOT];
} B;
static void board_init(void) {
  if (B.ready) return;
  memset(&B, 0, sizeof B);
  for (int l = 0; l < WO_NLINE; l++) {
    int e[2] = { WO_LINES[l].a, WO_LINES[l].b };
    for (int k = 0; k < 2; k++) {
      if (B.place_nlines[e[k]] >= 8) CW_FATAL("worsted: %s has more than 8 lines", WO_PLACES[e[k]].name);
      B.place_lines[e[k]][B.place_nlines[e[k]]++] = (int8_t)l;
    }
  }
  B.ready = true;
}

/* ── income ───────────────────────────────────────────────────────── */
int wo_income_level(int step) {
  if (step <= 10) return step - 10;
  if (step <= 30) return (step - 11) / 2 + 1;
  if (step <= 60) return (step - 31) / 3 + 11;
  int l = (step - 61) / 4 + 21;
  return l > 30 ? 30 : l;
}
int wo_level_top(int level) {
  int best = 0;
  for (int st = 0; st <= 99; st++)
    if (wo_income_level(st) == level) best = st;
  return best;
}
static void add_income(wo_state *s, int seat, int steps) {
  int v = s->p[seat].inc + steps;
  s->p[seat].inc = (int16_t)(v > 99 ? 99 : v);
}

/* ── small queries ────────────────────────────────────────────────── */
int wo_hand_count(const wo_state *s, int seat) {
  int n = 0;
  for (int c = 0; c < WO_NCARD; c++) n += s->p[seat].hand[c];
  return n;
}
int wo_deck_count(const wo_state *s) {
  int n = 0;
  for (int c = 0; c < WO_NCARD; c++) n += s->deck[c];
  return n;
}
int wo_lowest_level(const wo_state *s, int seat, int ind) {
  for (int l = 0; l < WO_LEVELS[ind]; l++)
    if (s->p[seat].tiles[ind][l] > 0) return l;
  return -1;
}
bool wo_line_open(const wo_state *s, int line) {
  return s->link[line] < 0 && (s->era == 0 ? WO_LINES[line].canal : WO_LINES[line].rail);
}
bool wo_has_presence(const wo_state *s, int seat) {
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] == seat) return true;
  for (int l = 0; l < WO_NLINE; l++)
    if (s->link[l] == seat) return true;
  return false;
}
bool wo_in_network(const wo_state *s, int seat, int place) {
  if (WO_PLACES[place].kind != 2)
    for (int k = 0; k < WO_PLACES[place].nslot; k++)
      if (s->slot_owner[WO_PLACES[place].slot0 + k] == seat) return true;
  for (int i = 0; i < B.place_nlines[place]; i++)
    if (s->link[B.place_lines[place][i]] == seat) return true;
  return false;
}
/* links from src to every place over the lines built (any owner); -1 unreachable */
static void distances(const wo_state *s, int src, int8_t *d) {
  int8_t q[WO_NPLACE];
  int h = 0, t = 0;
  memset(d, -1, WO_NPLACE);
  d[src] = 0, q[t++] = (int8_t)src;
  while (h < t) {
    int c = q[h++];
    for (int i = 0; i < B.place_nlines[c]; i++) {
      int l = B.place_lines[c][i];
      if (s->link[l] < 0) continue;
      int o = WO_LINES[l].a == c ? WO_LINES[l].b : WO_LINES[l].a;
      if (d[o] < 0) d[o] = (int8_t)(d[c] + 1), q[t++] = (int8_t)o;
    }
  }
}
bool wo_connected(const wo_state *s, int a, int b) {
  if (a == b) return true;
  int8_t d[WO_NPLACE];
  distances(s, a, d);
  return d[b] >= 0;
}
static bool reaches_market(const int8_t *d) {
  for (int p = 0; p < WO_NPLACE; p++)
    if (WO_PLACES[p].kind == 2 && d[p] >= 0) return true;
  return false;
}
int wo_coal_price(int c) { return c > 0 ? (WO_COAL_SPACES - c) / 2 + 1 : 8; }
int wo_iron_price(int c) { return c > 0 ? (WO_IRON_SPACES - c) / 2 + 1 : 6; }
int wo_coal_total(const wo_state *s) {
  int n = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] >= 0 && s->slot_ind[k] == WO_COAL) n += s->slot_res[k];
  return n;
}
int wo_iron_total(const wo_state *s) {
  int n = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] >= 0 && s->slot_ind[k] == WO_IRON) n += s->slot_res[k];
  return n;
}
int wo_place_link_value(const wo_state *s, int place) {
  if (WO_PLACES[place].kind == 2) return MARKET_LINK;
  int v = 0;
  for (int k = 0; k < WO_PLACES[place].nslot; k++) {
    int sl = WO_PLACES[place].slot0 + k;
    if (s->slot_owner[sl] >= 0 && s->slot_flip[sl]) v += WO_TILES[s->slot_ind[sl]][s->slot_lvl[sl]].link;
  }
  return v;
}
int wo_link_score(const wo_state *s, int seat) {
  int v = 0;
  for (int l = 0; l < WO_NLINE; l++)
    if (s->link[l] == seat) v += wo_place_link_value(s, WO_LINES[l].a) + wo_place_link_value(s, WO_LINES[l].b);
  return v;
}
int wo_tile_score(const wo_state *s, int seat) {
  int v = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] == seat && s->slot_flip[k]) v += WO_TILES[s->slot_ind[k]][s->slot_lvl[k]].vp;
  return v;
}

int wo_score_parts(const wo_state *s, int seat, int out[WO_SC_N]) {
  out[WO_SC_CANAL_LINKS] = s->era_link[0][seat], out[WO_SC_CANAL_TILES] = s->era_vp[0][seat] - s->era_link[0][seat];
  out[WO_SC_RAIL_LINKS] = s->era_link[1][seat], out[WO_SC_RAIL_TILES] = s->era_vp[1][seat] - s->era_link[1][seat];
  out[WO_SC_BONUS] = s->bonus_vp[seat], out[WO_SC_DEBT] = -s->debt_vp[seat];
  return s->p[seat].vp;
}

/* ── flips and resources ──────────────────────────────────────────── */
static void flip(wo_state *s, int k) {
  if (s->slot_flip[k]) return;
  s->slot_flip[k] = 1;
  add_income(s, s->slot_owner[k], WO_TILES[s->slot_ind[k]][s->slot_lvl[k]].income);
}
static void take_cube(wo_state *s, int k) {
  if (s->slot_res[k] <= 0) CW_FATAL("worsted: a cube taken from an empty tile");
  if (--s->slot_res[k] == 0) flip(s, k);
}
static void pay(wo_state *s, int seat, int amount) {
  s->p[seat].money = (int16_t)(s->p[seat].money - amount);
  s->p[seat].spent = (int16_t)(s->p[seat].spent + amount);
}
/* Take n coal for something at `place` (seat pays any market coal). false when it cannot: nothing is changed then only
 * when the caller works on a copy (the move list checks on a scratch state). */
static bool take_coal(wo_state *s, int seat, int place, int n) {
  if (n <= 0) return true;
  int8_t d[WO_NPLACE];
  distances(s, place, d);
  while (n > 0) {
    int best = -1, bd = 99;
    for (int k = 0; k < WO_NSLOT; k++) {
      if (s->slot_owner[k] < 0 || s->slot_ind[k] != WO_COAL || s->slot_res[k] <= 0) continue;
      int dd = d[WO_SLOT_PLACE[k]];
      if (dd < 0) continue;
      /* nearest; among equals your own, then the first */
      int key = dd * 2 + (s->slot_owner[k] != seat);
      if (key < bd) bd = key, best = k;
    }
    if (best < 0) break;
    take_cube(s, best);
    n--;
  }
  if (n == 0) return true;
  if (!reaches_market(d)) return false;
  while (n > 0) {
    int price = wo_coal_price(s->coal_mkt);
    if (s->p[seat].money < price) return false;
    pay(s, seat, price);
    if (s->coal_mkt > 0) s->coal_mkt--;
    n--;
  }
  return true;
}
static bool take_iron(wo_state *s, int seat, int n) {
  while (n > 0) {
    int best = -1;
    for (int k = 0; k < WO_NSLOT && best < 0; k++)
      if (s->slot_owner[k] == seat && s->slot_ind[k] == WO_IRON && s->slot_res[k] > 0) best = k;
    for (int k = 0; k < WO_NSLOT && best < 0; k++)
      if (s->slot_owner[k] >= 0 && s->slot_ind[k] == WO_IRON && s->slot_res[k] > 0) best = k;
    if (best < 0) break;
    take_cube(s, best);
    n--;
  }
  while (n > 0) {
    int price = wo_iron_price(s->iron_mkt);
    if (s->p[seat].money < price) return false;
    pay(s, seat, price);
    if (s->iron_mkt > 0) s->iron_mkt--;
    n--;
  }
  return true;
}
/* beer from breweries: your own anywhere, a rival's joined to `place` (and to `place2` when >= 0, for a railway) */
static bool take_brewery_beer(wo_state *s, int seat, int place, int n) {
  if (n <= 0) return true;
  int8_t d[WO_NPLACE];
  distances(s, place, d);
  while (n > 0) {
    int best = -1;
    for (int k = 0; k < WO_NSLOT && best < 0; k++)
      if (s->slot_owner[k] == seat && s->slot_ind[k] == WO_BREW && s->slot_res[k] > 0) best = k;
    if (best < 0) {
      int bd = 99;
      for (int k = 0; k < WO_NSLOT; k++)
        if (s->slot_owner[k] >= 0 && s->slot_owner[k] != seat && s->slot_ind[k] == WO_BREW && s->slot_res[k] > 0 && d[WO_SLOT_PLACE[k]] >= 0 &&
            d[WO_SLOT_PLACE[k]] < bd)
          bd = d[WO_SLOT_PLACE[k]], best = k;
    }
    if (best < 0) return false;
    take_cube(s, best);
    n--;
  }
  return true;
}
static int beer_available(const wo_state *s, int seat, int place) {
  int8_t d[WO_NPLACE];
  distances(s, place, d);
  int n = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] >= 0 && s->slot_ind[k] == WO_BREW && s->slot_res[k] > 0 && (s->slot_owner[k] == seat || d[WO_SLOT_PLACE[k]] >= 0))
      n += s->slot_res[k];
  return n;
}
/* a new colliery or ironworks sells what fits to its market */
static void to_market(wo_state *s, int k, bool joined) {
  int seat = s->slot_owner[k];
  if (s->slot_ind[k] == WO_COAL) {
    if (!joined) return;
    while (s->slot_res[k] > 0 && s->coal_mkt < WO_COAL_SPACES) {
      s->p[seat].money = (int16_t)(s->p[seat].money + wo_coal_price(s->coal_mkt + 1));
      s->coal_mkt++;
      take_cube(s, k);
    }
  } else if (s->slot_ind[k] == WO_IRON) {
    while (s->slot_res[k] > 0 && s->iron_mkt < WO_IRON_SPACES) {
      s->p[seat].money = (int16_t)(s->p[seat].money + wo_iron_price(s->iron_mkt + 1));
      s->iron_mkt++;
      take_cube(s, k);
    }
  }
}

/* ── build ────────────────────────────────────────────────────────── */
static bool card_allows_build(const wo_state *s, int seat, int place, int ind, int card, bool net) {
  if (s->p[seat].hand[card] <= 0) return false;
  bool town = WO_PLACES[place].kind == 0;
  if (card < WO_NTOWN) return card == place;
  if (card == WO_C_WILDLOC) return town;
  if (!net) return false;
  if (card == WO_C_WILDIND) return true;
  switch (card) {
  case WO_C_IRON: return ind == WO_IRON;
  case WO_C_COAL: return ind == WO_COAL;
  case WO_C_POTTERY: return ind == WO_POTTERY;
  case WO_C_BREW: return ind == WO_BREW;
  case WO_C_MW: return ind == WO_MILL || ind == WO_WORKS;
  default: return false;
  }
}
/* the build of `ind` on space k by the seat to move, done on s. false: not legal (s is then a scratch copy to drop) */
static bool do_build(wo_state *s, int k, int ind, bool *net_out) {
  int seat = s->cur, place = WO_SLOT_PLACE[k];
  if (!(WO_SLOT_MASK[k] & (1 << ind))) return false;
  int lv = wo_lowest_level(s, seat, ind);
  if (lv < 0) return false;
  const wo_tile_def *t = &WO_TILES[ind][lv];
  if (s->era == 0 ? !t->canal : !t->rail) return false;
  int owner = s->slot_owner[k];
  if (owner >= 0) { /* overbuild */
    if (s->slot_ind[k] != ind || s->slot_lvl[k] >= lv) return false;
    if (owner != seat) {
      if (ind == WO_COAL && (wo_coal_total(s) > 0 || s->coal_mkt > 0)) return false;
      if (ind == WO_IRON && (wo_iron_total(s) > 0 || s->iron_mkt > 0)) return false;
      if (ind != WO_COAL && ind != WO_IRON) return false;
    }
  } else if (WO_SLOT_MASK[k] != (1 << ind)) { /* a shared space only when no free space shows this industry alone */
    for (int j = 0; j < WO_PLACES[place].nslot; j++) {
      int o = WO_PLACES[place].slot0 + j;
      if (o != k && s->slot_owner[o] < 0 && WO_SLOT_MASK[o] == (1 << ind)) return false;
    }
  }
  if (s->era == 0)
    for (int j = 0; j < WO_PLACES[place].nslot; j++) {
      int o = WO_PLACES[place].slot0 + j;
      if (o != k && s->slot_owner[o] == seat) return false;
    }
  /* a card that pays for it */
  bool net = wo_in_network(s, seat, place) || !wo_has_presence(s, seat);
  bool card = false;
  for (int c = 0; c < WO_NCARD && !card; c++) card = card_allows_build(s, seat, place, ind, c, net);
  if (!card) return false;
  if (net_out) *net_out = net;
  if (s->p[seat].money < t->cost) return false;
  /* the old tile goes (its cubes back to the supply) */
  if (owner >= 0) s->slot_owner[k] = -1, s->slot_res[k] = 0, s->slot_flip[k] = 0;
  pay(s, seat, t->cost);
  if (!take_coal(s, seat, place, t->coal)) return false;
  if (!take_iron(s, seat, t->iron)) return false;
  s->p[seat].tiles[ind][lv]--;
  s->slot_owner[k] = (int8_t)seat, s->slot_ind[k] = (int8_t)ind, s->slot_lvl[k] = (int8_t)lv, s->slot_flip[k] = 0;
  s->slot_res[k] = (int8_t)(ind == WO_BREW ? (s->era == 0 ? 1 : 2) : t->cubes);
  if (ind == WO_COAL) {
    int8_t d[WO_NPLACE];
    distances(s, place, d);
    to_market(s, k, reaches_market(d));
  } else if (ind == WO_IRON) to_market(s, k, true);
  return true;
}

/* ── links ────────────────────────────────────────────────────────── */
static bool line_reachable(const wo_state *s, int seat, int l) {
  if (!wo_has_presence(s, seat)) return true;
  return wo_in_network(s, seat, WO_LINES[l].a) || wo_in_network(s, seat, WO_LINES[l].b);
}
static bool do_link(wo_state *s, int l, bool second) {
  int seat = s->cur;
  if (!wo_line_open(s, l)) return false;
  if (!line_reachable(s, seat, l)) return false;
  int cost = s->era == 0 ? 3 : second ? 10 : 5;
  if (s->p[seat].money < cost) return false;
  pay(s, seat, cost);
  s->link[l] = (int8_t)seat;
  if (s->era == 1) {
    if (!take_coal(s, seat, WO_LINES[l].a, 1)) return false;
    if (second && !take_brewery_beer(s, seat, WO_LINES[l].a, 1)) return false;
  }
  return true;
}

/* ── sell ─────────────────────────────────────────────────────────── */
static bool buys(int mt, int ind) {
  return mt == WO_MT_ANY || (mt == WO_MT_MILL && ind == WO_MILL) || (mt == WO_MT_WORKS && ind == WO_WORKS) || (mt == WO_MT_POTTERY && ind == WO_POTTERY);
}
static int bonus_rank(int place) {
  const wo_place_def *p = &WO_PLACES[place];
  switch (p->bonus) {
  case WO_BONUS_POINTS: return 10 + p->bonus_n;
  case WO_BONUS_INCOME: return 8;
  case WO_BONUS_MONEY: return 6;
  default: return 4;
  }
}
/* the market space a tile on space k would sell to: one joined that buys it, with a barrel first when beer is needed,
 * the best bonus first; -1 none */
static int sell_market(const wo_state *s, int k) {
  int8_t d[WO_NPLACE];
  distances(s, WO_SLOT_PLACE[k], d);
  int ind = s->slot_ind[k], need = WO_TILES[ind][s->slot_lvl[k]].beer;
  int best = -1, bv = -1;
  for (int m = 0; m < WO_NMSLOT; m++) {
    if (s->mtile[m] < 0 || !buys(s->mtile[m], ind) || d[WO_MSLOT_PLACE[m]] < 0) continue;
    int v = (need > 0 && s->mbeer[m] ? 100 : 0) + bonus_rank(WO_MSLOT_PLACE[m]);
    if (v > bv) bv = v, best = m;
  }
  return best;
}
static bool sellable(int ind) { return ind == WO_MILL || ind == WO_WORKS || ind == WO_POTTERY; }
/* The markets a tile on space k could sell to now, each able to meet its beer: one space per market place (with a
 * barrel when one is left there and the tile needs beer); returns the count. */
static int sell_markets(const wo_state *s, int k, int8_t *out) {
  if (s->slot_owner[k] < 0 || s->slot_flip[k] || !sellable(s->slot_ind[k])) return 0;
  int8_t d[WO_NPLACE];
  int place = WO_SLOT_PLACE[k];
  distances(s, place, d);
  int ind = s->slot_ind[k], need = WO_TILES[ind][s->slot_lvl[k]].beer, avail = beer_available(s, s->slot_owner[k], place), n = 0;
  for (int m = 0; m < WO_NMSLOT; m++) {
    if (s->mtile[m] < 0 || !buys(s->mtile[m], ind) || d[WO_MSLOT_PLACE[m]] < 0) continue;
    bool barrel = need > 0 && s->mbeer[m];
    if (need - (barrel ? 1 : 0) > avail) continue;
    int same = -1;
    for (int j = 0; j < n; j++) if (WO_MSLOT_PLACE[out[j]] == WO_MSLOT_PLACE[m]) same = j;
    if (same < 0) out[n++] = (int8_t)m;
    else if (barrel && !(need > 0 && s->mbeer[out[same]])) out[same] = (int8_t)m; /* the space with the barrel */
  }
  return n;
}
static bool can_develop_any(const wo_state *s, int seat) {
  for (int i = 0; i < WO_NIND; i++) {
    int lv = wo_lowest_level(s, seat, i);
    if (lv >= 0 && WO_TILES[i][lv].dev) return true;
  }
  return false;
}
/* sell the tile on k to market space m; *bonus_dev set when the market's barrel gave a free develop */
static bool do_sell(wo_state *s, int k, int m, bool *bonus_dev) {
  int seat = s->cur;
  *bonus_dev = false;
  if (s->slot_owner[k] != seat || s->slot_flip[k] || !sellable(s->slot_ind[k])) return false;
  int8_t c[WO_NMSLOT];
  int n = sell_markets(s, k, c);
  bool ok = false;
  for (int i = 0; i < n; i++) ok |= c[i] == m;
  if (!ok) return false;
  int need = WO_TILES[s->slot_ind[k]][s->slot_lvl[k]].beer, place = WO_SLOT_PLACE[k];
  int mp = WO_MSLOT_PLACE[m];
  if (need > 0 && s->mbeer[m]) {
    s->mbeer[m] = 0, need--;
    const wo_place_def *pd = &WO_PLACES[mp];
    s->last_bonus = pd->bonus;
    switch (pd->bonus) {
    case WO_BONUS_MONEY: s->p[seat].money = (int16_t)(s->p[seat].money + pd->bonus_n); break;
    case WO_BONUS_INCOME: add_income(s, seat, pd->bonus_n); break;
    case WO_BONUS_POINTS: s->p[seat].vp = (int16_t)(s->p[seat].vp + pd->bonus_n), s->bonus_vp[seat] += pd->bonus_n; break;
    default: *bonus_dev = can_develop_any(s, seat); break;
    }
  }
  if (need > beer_available(s, seat, place)) return false;
  if (!take_brewery_beer(s, seat, place, need)) return false;
  s->last_market = m;
  flip(s, k);
  return true;
}

/* ── develop ──────────────────────────────────────────────────────── */
static bool do_develop(wo_state *s, int ind, bool free) {
  int seat = s->cur, lv = wo_lowest_level(s, seat, ind);
  if (lv < 0 || !WO_TILES[ind][lv].dev) return false;
  if (!free && !take_iron(s, seat, 1)) return false;
  s->p[seat].tiles[ind][lv]--;
  return true;
}

/* ── setup, turns, rounds, eras ───────────────────────────────────── */
static void fill_deck(wo_state *s) {
  int pc = pc_index(s->players);
  memset(s->deck, 0, sizeof s->deck);
  for (int t = 0; t < WO_NTOWN; t++) s->deck[t] = WO_PLACES[t].cards[pc];
  for (int i = 0; i < 5; i++) s->deck[WO_C_IRON + i] = IND_CARDS[pc][i];
}
void wo_setup(wo_state *s, int players) {
  board_init();
  if (players < 2 || players > WO_MAX_P) CW_FATAL("worsted: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->players = players;
  s->phase = WO_PH_SETUP;
  s->round = 1;
  s->link1 = -1;
  s->need_ind = -1;
  for (int p = 0; p < players; p++) {
    wo_player *pl = &s->p[p];
    pl->money = 17;
    pl->inc = 10;
    for (int i = 0; i < WO_NIND; i++)
      for (int l = 0; l < WO_LEVELS[i]; l++) pl->tiles[i][l] = WO_TILES[i][l].count;
  }
  for (int p = 0; p < WO_MAX_P; p++) s->order[p] = -1;
  memset(s->slot_owner, -1, sizeof s->slot_owner);
  memset(s->slot_ind, -1, sizeof s->slot_ind);
  memset(s->link, -1, sizeof s->link);
  int pc = pc_index(players);
  for (int m = 0; m < WO_NMSLOT; m++) {
    const wo_place_def *pd = &WO_PLACES[WO_MSLOT_PLACE[m]];
    int idx = m - pd->slot0;
    s->mtile[m] = (int8_t)(idx < pd->spaces[pc] ? WO_MT_BLANK : WO_MT_NONE); /* in play; drawn below */
  }
  memcpy(s->mpool, MT_POOL[players == 2 ? 0 : players == 3 ? 1 : 2], sizeof s->mpool);
  s->coal_mkt = WO_COAL_SPACES - 1;
  s->iron_mkt = WO_IRON_SPACES - 2;
  s->wild[0] = s->wild[1] = WO_WILDS;
  fill_deck(s);
  s->setup_step = 0;
  s->last_kind = 0, s->last_seat = -1, s->last_market = -1;
}

/* the next chance event: 1 a market tile, 2 a seat in the first turn order, 3 a face-down card, 4 a card drawn */
static int chance_kind(const wo_state *s) {
  if (s->phase == WO_PH_DRAW) return 4;
  if (s->phase != WO_PH_SETUP) return 0;
  for (int m = 0; m < WO_NMSLOT; m++)
    if (s->mtile[m] == WO_MT_BLANK && s->mbeer[m] == 0 && s->setup_step == 0) return 1;
  if (s->setup_step <= 1) return 2;
  if (s->setup_step == 2) return 3;
  return 4;
}

static void next_turn(wo_state *s);
static void start_turn(wo_state *s) {
  s->cur = s->order[s->turn_i];
  s->turn_serial++;
  if (wo_hand_count(s, s->cur) == 0) { next_turn(s); return; } /* (never with the dealt decks: every hand lasts the era) */
  s->acts = s->era == 0 && s->round == 1 ? 1 : 2;
  s->phase = WO_PH_ACT;
  s->link1 = -1;
}
static void end_round(wo_state *s);
static void next_turn(wo_state *s) {
  s->turn_i++;
  if (s->turn_i >= s->players) end_round(s);
  else start_turn(s);
}
static void end_turn(wo_state *s) {
  int want = WO_HAND - wo_hand_count(s, s->cur), have = wo_deck_count(s);
  int n = want < have ? want : have;
  if (n > 0) {
    s->phase = WO_PH_DRAW, s->draw_seat = s->cur, s->draw_left = n;
    return;
  }
  next_turn(s);
}
static void end_action(wo_state *s) {
  s->acts--;
  s->link1 = -1;
  if (s->acts <= 0 || wo_hand_count(s, s->cur) == 0) end_turn(s);
  else s->phase = WO_PH_ACT;
}
static bool hands_empty(const wo_state *s) {
  if (wo_deck_count(s)) return false;
  for (int p = 0; p < s->players; p++)
    if (wo_hand_count(s, p)) return false;
  return true;
}
static void pay_negative(wo_state *s, int seat) {
  wo_player *pl = &s->p[seat];
  while (pl->money < 0) { /* sell your own tiles for part of their cost (WO_DEBT_SELL_DIV), the cheapest first */
    int best = -1;
    for (int k = 0; k < WO_NSLOT; k++)
      if (s->slot_owner[k] == seat && (best < 0 || WO_TILES[s->slot_ind[k]][s->slot_lvl[k]].cost < WO_TILES[s->slot_ind[best]][s->slot_lvl[best]].cost)) best = k;
    if (best < 0) break;
    pl->money = (int16_t)(pl->money + WO_TILES[s->slot_ind[best]][s->slot_lvl[best]].cost / WO_DEBT_SELL_DIV);
    s->slot_owner[best] = -1, s->slot_ind[best] = -1, s->slot_res[best] = 0, s->slot_flip[best] = 0;
  }
  if (pl->money < 0) { /* then points, WO_DEBT_VP_PER_MONEY for each money short (never below none) */
    int before = pl->vp;
    pl->vp = (int16_t)(pl->vp + pl->money * WO_DEBT_VP_PER_MONEY);
    if (pl->vp < 0) pl->vp = 0;
    s->debt_vp[seat] += before - pl->vp;
    pl->money = 0;
  }
}
static void score_era(wo_state *s) {
  for (int p = 0; p < s->players; p++) {
    int lk = wo_link_score(s, p), tl = wo_tile_score(s, p);
    s->era_link[s->era][p] = lk;
    s->era_vp[s->era][p] = lk + tl;
    s->p[p].vp = (int16_t)(s->p[p].vp + lk + tl);
  }
}
static void end_round(wo_state *s) {
  /* turn order: least spent first, ties keep their order */
  int8_t ord[WO_MAX_P];
  memcpy(ord, s->order, sizeof ord);
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0 && s->p[ord[j]].spent < s->p[ord[j - 1]].spent; j--) {
      int8_t t = ord[j];
      ord[j] = ord[j - 1], ord[j - 1] = t;
    }
  memcpy(s->order, ord, sizeof ord);
  for (int p = 0; p < s->players; p++) s->p[p].spent = 0;
  bool era_over = hands_empty(s);
  if (!(era_over && s->era == 1))
    for (int p = 0; p < s->players; p++) {
      s->p[p].money = (int16_t)(s->p[p].money + wo_income_level(s->p[p].inc));
      if (s->p[p].money < 0) pay_negative(s, p);
    }
  s->turn_i = 0;
  if (!era_over) {
    s->round++;
    start_turn(s);
    return;
  }
  score_era(s);
  if (s->era == 1) {
    s->phase = WO_PH_OVER;
    return;
  }
  /* to the railway era: canals and level 1 tiles go, the markets' barrels return, a new deck, new hands */
  memset(s->link, -1, sizeof s->link);
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] >= 0 && s->slot_lvl[k] == 0) s->slot_owner[k] = -1, s->slot_ind[k] = -1, s->slot_res[k] = 0, s->slot_flip[k] = 0;
  for (int m = 0; m < WO_NMSLOT; m++) s->mbeer[m] = s->mtile[m] > WO_MT_BLANK;
  s->era = 1;
  s->round = 1;
  fill_deck(s);
  for (int p = 0; p < s->players; p++)
    for (int c = 0; c < WO_NCARD; c++) s->p[p].hand[c] = 0;
  s->wild[0] = s->wild[1] = WO_WILDS;
  s->phase = WO_PH_SETUP;
  s->setup_step = 3;
  s->draw_seat = s->order[0];
  s->draw_left = WO_HAND;
  s->turn_i = 0;
}

/* ── the bk_game callbacks ────────────────────────────────────────── */
int wo_turn(const wo_state *s) {
  if (s->phase == WO_PH_OVER) return s->cur;
  if (chance_kind(s)) return BK_CHANCE;
  return s->cur;
}
static int turn_cb(const void *st, void *u) { (void)u; return wo_turn(st); }
static bool terminal_cb(const void *st, void *u) { (void)u; return ((const wo_state *)st)->phase == WO_PH_OVER; }

static int outcomes_cb(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u;
  const wo_state *s = st;
  int n = 0;
  switch (chance_kind(s)) {
  case 1:
    for (int t = 0; t < WO_NMT && n < cap; t++)
      if (s->mpool[t] > 0) out[n] = wo_mv(WO_MV_CHANCE, t, 0), w[n++] = (uint32_t)s->mpool[t];
    break;
  case 2:
    for (int p = 0; p < s->players && n < cap; p++) {
      bool used = false;
      for (int i = 0; i < s->players; i++) used |= s->order[i] == p;
      if (!used) out[n] = wo_mv(WO_MV_CHANCE, p, 0), w[n++] = 1;
    }
    break;
  case 3:
  case 4:
    for (int c = 0; c < WO_NCARD && n < cap; c++)
      if (s->deck[c] > 0) out[n] = wo_mv(WO_MV_CHANCE, c, 0), w[n++] = (uint32_t)s->deck[c];
    break;
  default: break;
  }
  return n;
}

static void apply_chance(wo_state *s, int v) {
  switch (chance_kind(s)) {
  case 1:
    for (int m = 0; m < WO_NMSLOT; m++)
      if (s->mtile[m] == WO_MT_BLANK && s->mbeer[m] == 0) {
        s->mtile[m] = (int8_t)v;
        s->mpool[v]--;
        s->mbeer[m] = v > WO_MT_BLANK ? 1 : 2; /* (2: a blank laid, no barrel; cleared below) */
        break;
      }
    {
      bool left = false;
      for (int m = 0; m < WO_NMSLOT; m++) left |= s->mtile[m] == WO_MT_BLANK && s->mbeer[m] == 0;
      if (!left) {
        for (int m = 0; m < WO_NMSLOT; m++) if (s->mbeer[m] == 2) s->mbeer[m] = 0;
        s->setup_step = 1;
      }
    }
    break;
  case 2: {
    int i = 0;
    while (s->order[i] >= 0) i++;
    s->order[i] = (int8_t)v;
    if (i + 1 == s->players) s->setup_step = 2, s->draw_seat = 0;
    break;
  }
  case 3: /* one card per player face down, out of the canal era */
    s->deck[v]--;
    if (++s->draw_seat >= s->players) s->setup_step = 3, s->draw_seat = s->order[0], s->draw_left = WO_HAND;
    break;
  case 4:
    s->deck[v]--;
    s->p[s->draw_seat].hand[v]++;
    if (--s->draw_left > 0) break;
    if (s->phase == WO_PH_DRAW) { next_turn(s); break; }
    { /* the first hands: the next seat in turn order */
      int i = 0;
      while (s->order[i] != s->draw_seat) i++;
      if (i + 1 < s->players) s->draw_seat = s->order[i + 1], s->draw_left = WO_HAND;
      else s->setup_step = 4, s->turn_i = 0, start_turn(s);
    }
    break;
  default: CW_FATAL("worsted: a chance outcome with no chance due");
  }
}

static bool card_ok(const wo_state *s, int c) {
  int seat = s->cur;
  if (c < 0 || c >= WO_NCARD || s->p[seat].hand[c] <= 0) return false;
  if (s->need_ind < 0) return true;
  return card_allows_build(s, seat, s->need_place, s->need_ind, c, s->need_net);
}

static void discard(wo_state *s, int c) {
  s->p[s->cur].hand[c]--;
  if (c == WO_C_WILDLOC) s->wild[0]++;
  if (c == WO_C_WILDIND) s->wild[1]++;
}

static bool rail_second_possible(const wo_state *s) {
  if (s->era != 1 || s->p[s->cur].money < 10) return false;
  /* (beer and coal are checked per line by the move list) */
  return true;
}

/* does a move do anything legal? (on a scratch copy) */
static bool try_move(const wo_state *s0, bk_move m) {
  wo_state t = *s0;
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  bool dev;
  switch (k) {
  case WO_MV_BUILD: return s0->phase == WO_PH_ACT && do_build(&t, a, b, NULL);
  case WO_MV_LINK: return (s0->phase == WO_PH_ACT || s0->phase == WO_PH_NET2) && do_link(&t, a, s0->phase == WO_PH_NET2);
  case WO_MV_SELL: {
    int8_t c[WO_NMSLOT];
    (void)dev, (void)t;
    return (s0->phase == WO_PH_ACT || s0->phase == WO_PH_SELL2) && s0->slot_owner[a] == s0->cur && sell_markets(s0, a, c) > 0;
  }
  case WO_MV_MARKET: return s0->phase == WO_PH_SELLM && do_sell(&t, s0->sell_slot, a, &dev);
  case WO_MV_DEVELOP: return (s0->phase == WO_PH_ACT || s0->phase == WO_PH_DEV2) && do_develop(&t, a, false);
  case WO_MV_FREEDEV: return s0->phase == WO_PH_BONUS && do_develop(&t, a, true);
  default: return false;
  }
}

static int moves_cb(const void *st, bk_move *out, int cap, void *u) {
  (void)u;
  const wo_state *s = st;
  int n = 0, seat = s->cur;
#define ADD(m) do { if (n < cap) out[n++] = (m); } while (0)
  switch (s->phase) {
  case WO_PH_ACT: {
    for (int k = 0; k < WO_NSLOT; k++)
      for (int i = 0; i < WO_NIND; i++)
        if (WO_SLOT_MASK[k] & (1 << i)) {
          bk_move m = wo_mv(WO_MV_BUILD, k, i);
          if (try_move(s, m)) ADD(m);
        }
    for (int l = 0; l < WO_NLINE; l++) {
      bk_move m = wo_mv(WO_MV_LINK, l, 0);
      if (wo_line_open(s, l) && try_move(s, m)) ADD(m);
    }
    for (int k = 0; k < WO_NSLOT; k++)
      if (s->slot_owner[k] == seat && !s->slot_flip[k] && sellable(s->slot_ind[k])) {
        bk_move m = wo_mv(WO_MV_SELL, k, 0);
        if (try_move(s, m)) ADD(m);
      }
    for (int i = 0; i < WO_NIND; i++) {
      bk_move m = wo_mv(WO_MV_DEVELOP, i, 0);
      if (try_move(s, m)) ADD(m);
    }
    if (wo_income_level(s->p[seat].inc) - 3 >= -10) ADD(wo_mv(WO_MV_LOAN, 0, 0));
    if (s->p[seat].hand[WO_C_WILDLOC] == 0 && s->p[seat].hand[WO_C_WILDIND] == 0 && s->wild[0] > 0 && s->wild[1] > 0 &&
        wo_hand_count(s, seat) >= 3)
      ADD(wo_mv(WO_MV_SCOUT, 0, 0));
    ADD(wo_mv(WO_MV_PASS, 0, 0));
    break;
  }
  case WO_PH_CARD:
    for (int c = 0; c < WO_NCARD; c++)
      if (card_ok(s, c)) ADD(wo_mv(WO_MV_CARD, c, 0));
    break;
  case WO_PH_DEV2:
    for (int i = 0; i < WO_NIND; i++) {
      bk_move m = wo_mv(WO_MV_DEVELOP, i, 0);
      if (try_move(s, m)) ADD(m);
    }
    ADD(wo_mv(WO_MV_STOP, 0, 0));
    break;
  case WO_PH_NET2:
    if (rail_second_possible(s))
      for (int l = 0; l < WO_NLINE; l++) {
        bk_move m = wo_mv(WO_MV_LINK, l, 0);
        if (wo_line_open(s, l) && try_move(s, m)) ADD(m);
      }
    ADD(wo_mv(WO_MV_STOP, 0, 0));
    break;
  case WO_PH_SELL2:
    for (int k = 0; k < WO_NSLOT; k++)
      if (s->slot_owner[k] == seat && !s->slot_flip[k] && sellable(s->slot_ind[k])) {
        bk_move m = wo_mv(WO_MV_SELL, k, 0);
        if (try_move(s, m)) ADD(m);
      }
    ADD(wo_mv(WO_MV_STOP, 0, 0));
    break;
  case WO_PH_BONUS:
    for (int i = 0; i < WO_NIND; i++) {
      bk_move m = wo_mv(WO_MV_FREEDEV, i, 0);
      if (try_move(s, m)) ADD(m);
    }
    ADD(wo_mv(WO_MV_STOP, 0, 0));
    break;
  case WO_PH_SELLM: {
    int8_t c[WO_NMSLOT];
    int nc = sell_markets(s, s->sell_slot, c);
    for (int i = 0; i < nc; i++) ADD(wo_mv(WO_MV_MARKET, c[i], 0));
    break;
  }
  default: break;
  }
#undef ADD
  return n;
}

/* after an action's own effect: the card next (the action's continuation after it) */
static void to_card(wo_state *s, int after, int need_place, int need_ind, bool net) {
  s->phase = WO_PH_CARD;
  s->after_card = after;
  s->need_place = need_place, s->need_ind = need_ind, s->need_net = net;
}
static bool any_more_sales(const wo_state *s) {
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] == s->cur && !s->slot_flip[k] && sellable(s->slot_ind[k]) && try_move(s, wo_mv(WO_MV_SELL, k, 0))) return true;
  return false;
}
static bool any_develop(const wo_state *s) {
  for (int i = 0; i < WO_NIND; i++)
    if (try_move(s, wo_mv(WO_MV_DEVELOP, i, 0))) return true;
  return false;
}
static bool any_second_rail(const wo_state *s) {
  if (!rail_second_possible(s)) return false;
  for (int l = 0; l < WO_NLINE; l++)
    if (wo_line_open(s, l) && try_move(s, wo_mv(WO_MV_LINK, l, 0))) return true;
  return false;
}
/* go on after the card or a continuation step */
static void continue_action(wo_state *s, int next) {
  if (next != WO_PH_ACT) {
    s->phase = next; /* (the checks below try moves in that phase) */
    if ((next == WO_PH_SELL2 && !any_more_sales(s)) || (next == WO_PH_DEV2 && !any_develop(s)) || (next == WO_PH_NET2 && !any_second_rail(s)))
      next = WO_PH_ACT;
  }
  if (next == WO_PH_ACT) end_action(s);
}

/* the sale of the tile on sell_slot to market space m, then the card (the action's first sale) or what follows */
static void finish_sale(wo_state *s, int m) {
  bool bonus = false;
  if (!do_sell(s, s->sell_slot, m, &bonus)) CW_FATAL("worsted: an illegal sale was applied");
  if (s->sell_first) to_card(s, bonus ? WO_PH_BONUS : WO_PH_SELL2, -1, -1, false), s->bonus_then = WO_PH_SELL2;
  else if (bonus) s->phase = WO_PH_BONUS, s->bonus_then = WO_PH_SELL2;
  else continue_action(s, WO_PH_SELL2);
}
static void apply_cb(void *st, bk_move m, void *u) {
  (void)u;
  wo_state *s = st;
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  if (k == WO_MV_CHANCE) { apply_chance(s, a); return; }
  int seat = s->cur;
  int16_t money0 = s->p[seat].money;
  s->decisions++;
  s->last_kind = k, s->last_seat = seat, s->last_a = a, s->last_b = b, s->last_paid = 0, s->last_market = -1, s->last_bonus = -1;
  switch (k) {
  case WO_MV_BUILD: {
    bool net = false;
    if (!do_build(s, a, b, &net)) CW_FATAL("worsted: an illegal build was applied");
    to_card(s, WO_PH_ACT, WO_SLOT_PLACE[a], b, net);
    break;
  }
  case WO_MV_LINK:
    if (s->phase == WO_PH_NET2) {
      if (!do_link(s, a, true)) CW_FATAL("worsted: an illegal second railway was applied");
      end_action(s);
    } else {
      if (!do_link(s, a, false)) CW_FATAL("worsted: an illegal link was applied");
      s->link1 = a;
      to_card(s, s->era == 1 ? WO_PH_NET2 : WO_PH_ACT, -1, -1, false);
    }
    break;
  case WO_MV_SELL: {
    int8_t c[WO_NMSLOT];
    int nc = sell_markets(s, a, c);
    s->sell_slot = a, s->sell_first = s->phase == WO_PH_ACT;
    if (nc < 1) CW_FATAL("worsted: an illegal sale was applied");
    s->phase = WO_PH_SELLM; /* the seller names the market, as a merchant is named at the table (one lit when one buys) */
    break;
  }
  case WO_MV_MARKET: finish_sale(s, a); break;
  case WO_MV_DEVELOP:
    if (!do_develop(s, a, false)) CW_FATAL("worsted: an illegal develop was applied");
    if (s->phase == WO_PH_ACT) to_card(s, WO_PH_DEV2, -1, -1, false);
    else end_action(s);
    break;
  case WO_MV_FREEDEV:
    if (!do_develop(s, a, true)) CW_FATAL("worsted: an illegal free develop was applied");
    continue_action(s, s->bonus_then);
    break;
  case WO_MV_LOAN: {
    int lv = wo_income_level(s->p[seat].inc) - 3;
    s->p[seat].inc = (int16_t)wo_level_top(lv);
    s->p[seat].money = (int16_t)(s->p[seat].money + 30);
    s->p[seat].loans++;
    to_card(s, WO_PH_ACT, -1, -1, false);
    break;
  }
  case WO_MV_SCOUT:
    s->scout_left = 3;
    to_card(s, WO_PH_ACT, -1, -1, false);
    break;
  case WO_MV_PASS: to_card(s, WO_PH_ACT, -1, -1, false); break;
  case WO_MV_CARD:
    discard(s, a);
    if (s->scout_left > 0) {
      if (--s->scout_left > 0) break;
      s->p[seat].hand[WO_C_WILDLOC]++, s->wild[0]--;
      s->p[seat].hand[WO_C_WILDIND]++, s->wild[1]--;
    }
    s->need_ind = -1;
    if (s->after_card == WO_PH_BONUS) s->phase = WO_PH_BONUS;
    else continue_action(s, s->after_card);
    break;
  case WO_MV_STOP:
    if (s->phase == WO_PH_BONUS) continue_action(s, s->bonus_then);
    else end_action(s);
    break;
  default: CW_FATAL("worsted: unknown move kind %d", k);
  }
  s->last_paid = money0 - s->p[seat].money;
}

/* ── results ──────────────────────────────────────────────────────── */
static int cmp_seats(const wo_state *s, int a, int b) { /* > 0: a ahead of b */
  if (s->p[a].vp != s->p[b].vp) return s->p[a].vp - s->p[b].vp;
  int ia = wo_income_level(s->p[a].inc), ib = wo_income_level(s->p[b].inc);
  if (ia != ib) return ia - ib;
  if (s->p[a].money != s->p[b].money) return s->p[a].money - s->p[b].money;
  int pa = 0, pb = 0;
  for (int i = 0; i < s->players; i++) { if (s->order[i] == a) pa = i; if (s->order[i] == b) pb = i; }
  return pa - pb; /* the later in turn order */
}
int wo_standing(const wo_state *s, int8_t *out) {
  for (int i = 0; i < s->players; i++) out[i] = (int8_t)i;
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0 && cmp_seats(s, out[j], out[j - 1]) > 0; j--) {
      int8_t t = out[j];
      out[j] = out[j - 1], out[j - 1] = t;
    }
  return s->players;
}
int wo_winner(const wo_state *s) {
  if (s->phase != WO_PH_OVER) return -1;
  int8_t o[WO_MAX_P];
  wo_standing(s, o);
  return o[0];
}
/* the state's hash covers the play, not the final count's bookkeeping after it (bonus_vp, debt_vp: what the points
 * already in the state came from), so the CPU's seeds, its search and every recorded game stay what they were */
#define WO_HASHED offsetof(wo_state, bonus_vp)
uint64_t wo_hash(const wo_state *s) { return cw_hash_bytes(s, WO_HASHED, 0); }
static uint64_t hash_cb(const void *st, void *user) { (void)user; return cw_hash_bytes(st, WO_HASHED, 0); }

/* ── the CPU's evaluation ─────────────────────────────────────────── */
/* An estimate of a seat's final points that plans across the eras: points held; what the era's end will pay for its
 * tiles (flipped, and the unflipped ones by the chance each flips before the era ends: a market joined, beer to hand,
 * cubes left) and again at the railway era's end for tiles that stay; what its links will score from the tiles at their
 * ends (flipped and likely to flip); and the money and income still to come, turned into points by the actions left
 * to spend them. The weights (WO_EVAL_DEFAULT) were tuned by self-play (tools/tune-cpu.mjs). */
const float WO_EVAL_DEFAULT[WO_EVAL_N] = {
  /* 0 carry: a flipped tile that stays */ 1.665f, /* 1 sell chance, market and beer */ 0.9f, /* 2 market, no beer */ 0.54f,
  /* 3 no market */ 0.45f, /* 4 colliery chance, 1 left */ 0.27f, /* 5 per cube more */ 0.072f, /* 6 link future factor */ 1.5f,
  /* 7 points per pound */ 0.195f, /* 8 points an action can make */ 2.7f, /* 9 cash short of 10, per pound */ 0.375f,
  /* 10 reach per place */ 0.18f, /* 11 reach per market */ 0.8f, /* 12 hand */ 0.15f, /* 13 income steps to levels */ 1.013f,
  /* 14 rivals' share */ 0.21f, /* 15 links unbuilt hope */ 2.25f, /* 16 ironworks chance */ 1.125f, /* 17 per cube */ 0.12f,
  /* 18 brewery chance */ 0.9f, /* 19 per barrel */ 0.225f, /* 20 a spare brewery's share of its value */ 0.5f,
  /* 21 income at -6 and below, per level and round left (the pit no one climbs out of) */ 0.5f,
};
static int actions_left(const wo_state *s, int seat) {
  int n = wo_hand_count(s, seat) + wo_deck_count(s) / s->players;
  if (s->era == 0) n += 2 * wo_rounds_for(s->players);
  return n;
}
static int rounds_left(const wo_state *s) {
  int per = wo_rounds_for(s->players), left = per - s->round;
  if (s->era == 0) left += per;
  return left < 0 ? 0 : left;
}
/* what a card in hand is worth keeping: the builds it opens */
static float card_value(const wo_state *s, int seat, int c) {
  if (c == WO_C_WILDLOC || c == WO_C_WILDIND) return 2.0f;
  if (c < WO_NTOWN) {
    float v = 0.3f;
    for (int j = 0; j < WO_PLACES[c].nslot; j++) {
      int k = WO_PLACES[c].slot0 + j;
      if (s->slot_owner[k] >= 0) continue;
      for (int i = 0; i < WO_NIND; i++)
        if ((WO_SLOT_MASK[k] & (1 << i)) && wo_lowest_level(s, seat, i) >= 0) { v += 0.25f; break; }
    }
    return v > 1.2f ? 1.2f : v;
  }
  int ind = c == WO_C_IRON ? WO_IRON : c == WO_C_COAL ? WO_COAL : c == WO_C_POTTERY ? WO_POTTERY : c == WO_C_BREW ? WO_BREW : WO_MILL;
  float v = 0.4f;
  for (int k = 0; k < WO_NSLOT; k++) {
    if (s->slot_owner[k] >= 0) continue;
    bool fits = (WO_SLOT_MASK[k] & (1 << ind)) || (c == WO_C_MW && (WO_SLOT_MASK[k] & (1 << WO_WORKS)));
    if (fits && wo_in_network(s, seat, WO_SLOT_PLACE[k])) { v += 0.3f; if (v > 1.4f) break; }
  }
  return v;
}
/* every tile's chance to flip before its era ends (1 when flipped, 0 for an empty space) */
static void flip_chances(const wo_state *s, const float *w, float *ch) {
  int per = wo_rounds_for(s->players);
  float era_frac = ((float)(s->round - 1) + (float)s->turn_i / (float)s->players) / (float)per, left = 1.0f - era_frac;
  for (int k = 0; k < WO_NSLOT; k++) {
    int o = s->slot_owner[k];
    if (o < 0) { ch[k] = 0; continue; }
    if (s->slot_flip[k]) { ch[k] = 1; continue; }
    int ind = s->slot_ind[k], lv = s->slot_lvl[k];
    const wo_tile_def *t = &WO_TILES[ind][lv];
    float c;
    if (sellable(ind)) {
      int m = sell_market(s, k);
      if (m >= 0) {
        int need = t->beer - (s->mbeer[m] ? 1 : 0);
        c = need <= 0 || beer_available(s, o, WO_SLOT_PLACE[k]) >= need ? w[1] : w[2];
      } else c = w[3];
    } else {
      int b = ind == WO_COAL ? 4 : ind == WO_IRON ? 16 : 18;
      c = w[b] - w[b + 1] * (float)(s->slot_res[k] - 1);
      if (c < 0.15f) c = 0.15f;
    }
    bool stays = s->era == 0 && lv > 0; /* a tile that stays may still flip in the railway era */
    c *= stays ? 0.6f + 0.4f * left : 0.25f + 0.75f * left;
    ch[k] = c;
  }
}
/* e^-x for x >= 0 with + and * only (libm's expf can differ in its last bit between hosts, and a CPU decision that
 * turns on it would differ too): e^-(x/16) by its Taylor series, squared four times */
static float exp_neg(float x) {
  if (x <= 0) return 1.0f;
  if (x > 40.0f) return 0.0f;
  float y = -x * 0.0625f, t = 1.0f + y * (1.0f + y * (0.5f + y * (1.0f / 6.0f + y * (1.0f / 24.0f + y * (1.0f / 120.0f + y * (1.0f / 720.0f))))));
  t *= t, t *= t, t *= t, t *= t;
  return t;
}
static float eval_seat_w(const wo_state *s, int seat, const float *w, const float *ch) {
  const wo_player *pl = &s->p[seat];
  if (s->phase == WO_PH_OVER) return pl->vp;
  int per = wo_rounds_for(s->players);
  float era_frac = ((float)(s->round - 1) + (float)s->turn_i / (float)s->players) / (float)per;
  int rl = rounds_left(s), al = actions_left(s, seat);
  float v = pl->vp, income_gain = 0;
  /* a brewery is drunk by goods sold: past one more than the seat's own unsold goods, more breweries of its own wait for
   * other people's thirst (w[20] of the value) */
  int goods = 0, brews = 0;
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] == seat && !s->slot_flip[k] && sellable(s->slot_ind[k])) goods++;
  for (int k = 0; k < WO_NSLOT; k++) {
    if (s->slot_owner[k] != seat) continue;
    int lv = s->slot_lvl[k];
    const wo_tile_def *t = &WO_TILES[s->slot_ind[k]][lv];
    bool stays = s->era == 0 && lv > 0;
    float c = ch[k];
    if (!s->slot_flip[k] && s->slot_ind[k] == WO_BREW && ++brews > goods + 1) c *= w[20];
    v += c * t->vp * (stays ? w[0] : 1.0f);
    if (!s->slot_flip[k]) income_gain += c * (float)t->income;
  }
  /* links: the link value expected at their ends when the era ends */
  for (int l = 0; l < WO_NLINE; l++) {
    if (s->link[l] != seat) continue;
    for (int e = 0; e < 2; e++) {
      int p = e ? WO_LINES[l].b : WO_LINES[l].a;
      if (WO_PLACES[p].kind == 2) { v += 2; continue; }
      for (int j = 0; j < WO_PLACES[p].nslot; j++) {
        int k = WO_PLACES[p].slot0 + j;
        if (s->slot_owner[k] >= 0) v += (ch[k] >= 1 ? 1.0f : w[6] * ch[k]) * WO_TILES[s->slot_ind[k]][s->slot_lvl[k]].link;
        else v += w[15] * 0.4f * (1.0f - era_frac); /* a free space: someone may build there yet */
      }
    }
  }
  /* money and income to come, spent by the actions left */
  float future = (float)pl->money + ((float)wo_income_level(pl->inc) + income_gain * w[13]) * (float)rl;
  float cap = (float)al * w[8];
  if (future < 0) v += future * w[7];
  else if (cap > 0) v += cap * (1.0f - exp_neg(future * w[7] / cap));
  if (pl->money < 10 && al > 0) v -= (float)(10 - pl->money) * w[9];
  int deep = -5 - wo_income_level(pl->inc);
  if (deep > 0) v -= w[21] * (float)deep * (float)rl;
  v += 0.05f * (float)wo_income_level(pl->inc); /* (the first tie-break: a loan for nothing at the very end is no gain) */
  int reach = 0, markets = 0;
  for (int p = 0; p < WO_NPLACE; p++)
    if (wo_in_network(s, seat, p)) reach++, markets += WO_PLACES[p].kind == 2;
  v += (w[10] * (float)reach + w[11] * (float)markets) * (1.0f - era_frac);
  float hv = 0;
  for (int c = 0; c < WO_NCARD; c++)
    if (pl->hand[c]) hv += card_value(s, seat, c) * pl->hand[c];
  v += w[12] * hv;
  return v;
}
float wo_eval_seat(const wo_state *s, int seat) {
  float ch[WO_NSLOT];
  flip_chances(s, WO_EVAL_DEFAULT, ch);
  return eval_seat_w(s, seat, WO_EVAL_DEFAULT, ch);
}
static void evaluate_w(const wo_state *s, const float *w, float score[CW_SEARCH_MAX_PLAYERS]) {
  float raw[WO_MAX_P], ch[WO_NSLOT];
  flip_chances(s, w, ch);
  for (int p = 0; p < s->players; p++) raw[p] = eval_seat_w(s, p, w, ch);
  if (s->phase == WO_PH_OVER) {
    int win = wo_winner(s);
    for (int p = 0; p < s->players; p++) score[p] = p == win ? BK_WIN - (float)s->decisions : BK_LOSS + raw[p];
    return;
  }
  /* each seat by its lead over the best of the others (a gain that feeds a rival is worth less) */
  for (int p = 0; p < s->players; p++) {
    float best = -1e9f;
    for (int q = 0; q < s->players; q++)
      if (q != p && raw[q] > best) best = raw[q];
    score[p] = raw[p] - w[14] * best;
  }
}
static const float *weights_of(void *u) { return u ? ((const wo_cpu_cfg *)u)->w : WO_EVAL_DEFAULT; }
static void evaluate_cb(const void *st, float score[CW_SEARCH_MAX_PLAYERS], void *u) { evaluate_w(st, weights_of(u), score); }
static float move_value_w(const wo_state *s, bk_move m, const float *w) {
  wo_state t = *s;
  apply_cb(&t, m, NULL);
  float sc[CW_SEARCH_MAX_PLAYERS];
  evaluate_w(&t, w, sc);
  return sc[s->cur];
}
float wo_move_value(const wo_state *s, bk_move m) {
  if (wo_mv_kind(m) == WO_MV_CHANCE) return 0;
  return move_value_w(s, m, WO_EVAL_DEFAULT);
}
int wo_move_cost(const wo_state *s, bk_move m) {
  wo_state t = *s;
  apply_cb(&t, m, NULL);
  return s->p[s->cur].money - t.p[s->cur].money;
}

/* The CPU's rules: the same game, but a search plans the mover's own turn to its end (plan_end: the turn passed, a
 * draw is due or the game is over), looking at the best few actions only (by their value one step ahead) and the two
 * cards least worth keeping. */
static void cpu_apply(void *st, bk_move m, void *u) {
  wo_state *s = st;
  int mover = s->cur, ser = s->turn_serial;
  apply_cb(st, m, u);
  if (wo_mv_kind(m) != WO_MV_CHANCE && (s->phase == WO_PH_DRAW || s->phase == WO_PH_OVER || s->cur != mover || s->turn_serial != ser)) s->plan_end = 1;
}
static bool cpu_terminal(const void *st, void *u) {
  (void)u;
  const wo_state *s = st;
  return s->phase == WO_PH_OVER || s->plan_end;
}
static int cpu_moves(const void *st, bk_move *out, int cap, void *u) {
  const wo_state *s = st;
  const wo_cpu_cfg *cfg = u;
  bk_move all[BK_MAX_MOVES];
  int n = moves_cb(st, all, BK_MAX_MOVES, NULL);
  int keep = s->phase == WO_PH_CARD ? 2 : cfg->keep;
  if (keep <= 0 || n <= keep) {
    for (int i = 0; i < n && i < cap; i++) out[i] = all[i];
    return n < cap ? n : cap;
  }
  float val[BK_MAX_MOVES];
  for (int i = 0; i < n; i++) val[i] = s->phase == WO_PH_CARD ? -card_value(s, s->cur, wo_mv_a(all[i])) : move_value_w(s, all[i], cfg->w);
  /* the best `keep`, in list order (the search's tie order stays the list's) */
  bool take[BK_MAX_MOVES] = { 0 };
  for (int r = 0; r < keep; r++) {
    int b = -1;
    for (int i = 0; i < n; i++)
      if (!take[i] && (b < 0 || val[i] > val[b])) b = i;
    take[b] = true;
  }
  int c = 0;
  for (int i = 0; i < n && c < cap; i++)
    if (take[i]) out[c++] = all[i];
  return c;
}
static float cpu_priority(const void *st, bk_move m, void *u) {
  const wo_state *s = st;
  if (s->phase == WO_PH_CARD) return -card_value(s, s->cur, wo_mv_a(m));
  return move_value_w(s, m, weights_of(u));
}
void wo_cpu_options(int level, int players, cw_search_options *o) {
  (void)players;
  if (level <= 0) { /* Easy: the action to its end over the best four, and now and then the second or third best */
    cw_search_level_options(0, CW_SEARCH_MINIMAX, o);
    o->max_depth = 3;
    o->max_nodes = 8000;
    o->mistake = 0.3f;
    o->mistake_spread = 3;
  } else if (level == 1) { /* Normal: the action to its end (its card and what follows), the best six actions */
    cw_search_level_options(1, CW_SEARCH_MINIMAX, o);
    o->mistake = 0;
    o->max_depth = 3;
    o->max_nodes = 20000;
  } else { /* Hard: the whole turn, both actions, the best twelve each */
    cw_search_level_options(2, CW_SEARCH_MINIMAX, o);
    o->max_depth = 8;
    o->max_nodes = 60000;
  }
  o->tt_entries = 1 << 14;
}

static const char *const KIND_WORDS[WO_MV_KINDS] = { "", "build", "link", "sell", "develop", "loan", "scout", "pass", "card", "stop", "free develop", "market" };
void wo_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const wo_state *s = state;
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  switch (k) {
  case WO_MV_BUILD: snprintf(buf, cap, "build %s %d at %s", WO_IND_NAMES[b], wo_lowest_level(s, s->cur, b) + 1, WO_PLACES[WO_SLOT_PLACE[a]].name); break;
  case WO_MV_LINK: snprintf(buf, cap, "%s %s-%s", s->era ? "rail" : "canal", WO_PLACES[WO_LINES[a].a].name, WO_PLACES[WO_LINES[a].b].name); break;
  case WO_MV_SELL: snprintf(buf, cap, "sell %s %d at %s", WO_IND_NAMES[s->slot_ind[a]], s->slot_lvl[a] + 1, WO_PLACES[WO_SLOT_PLACE[a]].name); break;
  case WO_MV_DEVELOP: snprintf(buf, cap, "develop %s", WO_IND_NAMES[a]); break;
  case WO_MV_FREEDEV: snprintf(buf, cap, "free develop %s", WO_IND_NAMES[a]); break;
  case WO_MV_CARD: snprintf(buf, cap, "card %s", a < WO_NTOWN ? WO_PLACES[a].name : (const char *[]){ "Iron", "Coal", "Pottery", "Brewery", "Mill/Works", "Wild town", "Wild industry" }[a - WO_NTOWN]); break;
  case WO_MV_CHANCE: snprintf(buf, cap, "chance %d", a); break;
  case WO_MV_MARKET: snprintf(buf, cap, "to %s", WO_PLACES[WO_MSLOT_PLACE[a]].name); break;
  default: snprintf(buf, cap, "%s", k < WO_MV_KINDS ? KIND_WORDS[k] : "?"); break;
  }
}

#define RULES_FOR(n)                                                                                                         \
  { .players = n, .state_size = sizeof(wo_state), .moves = moves_cb, .apply = apply_cb, .turn = turn_cb, .terminal = terminal_cb, \
    .evaluate = evaluate_cb, .outcomes = outcomes_cb, .hash = hash_cb }
const bk_game WO_RULES[WO_MAX_P + 1] = { { 0 }, { 0 }, RULES_FOR(2), RULES_FOR(3), RULES_FOR(4) };

/* the CPU levels: how many actions each choice keeps */
static const int KEEP[3] = { 6, 6, 12 };
static wo_cpu_cfg CFG[3] = { { 6, WO_EVAL_DEFAULT }, { 6, WO_EVAL_DEFAULT }, { 12, WO_EVAL_DEFAULT } };
static bk_game CPU_GAMES[3][WO_MAX_P + 1];
void wo_cpu_game_make(bk_game *g, wo_cpu_cfg *cfg, int level, int players, const float *w) {
  cfg->keep = KEEP[level < 0 ? 0 : level > 2 ? 2 : level];
  cfg->w = w ? w : WO_EVAL_DEFAULT;
  *g = (bk_game){ .players = players, .state_size = sizeof(wo_state), .moves = cpu_moves, .apply = cpu_apply, .turn = turn_cb,
                  .terminal = cpu_terminal, .evaluate = evaluate_cb, .outcomes = outcomes_cb, .priority = cpu_priority, .hash = hash_cb, .user = cfg };
}
const bk_game *wo_cpu_rules(int level, int players) {
  int l = level < 0 ? 0 : level > 2 ? 2 : level;
  bk_game *g = &CPU_GAMES[l][players];
  if (!g->players) wo_cpu_game_make(g, &CFG[l], l, players, NULL);
  return g;
}
