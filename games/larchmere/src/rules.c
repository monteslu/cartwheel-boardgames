/* Larchmere: the rules. See rules.h. */
#include "rules.h"

#include <stdio.h>
#include <string.h>

/* ── the estate ─────────────────────────────────────────────────────── */

/* five rows of 6, 7, 8, 7 and 6 spaces; x counts half hexes (rows 0 and 4 start at 2, rows 1 and 3 at 1) */
enum { P = K_PASTURE, L = K_LAKE, C = K_CRAFT, A = K_ARCHIVE, Q = K_QUARRY, K = K_KEEP };
static const uint8_t ROW_LEN[LM_ROWS] = { 6, 7, 8, 7, 6 };
static const uint8_t ROW_X0[LM_ROWS] = { 2, 1, 0, 1, 2 };
static const uint8_t KINDS[LM_SPACES] = {
  P, P, L, L, C, C,
  P, P, A, L, K, C, Q,
  Q, A, C, C, K, L, A, A,
  Q, P, P, C, C, L, A,
  P, A, C, K, L, C,
};
static const uint8_t NUMBERS[LM_SPACES] = {
  3, 5, 1, 6, 2, 4,
  6, 2, 4, 3, 5, 1, 3,
  1, 4, 6, 2, 3, 5, 6, 2,
  5, 1, 3, 4, 6, 2, 4,
  2, 6, 5, 1, 3, 5,
};

static lm_space MAP[LM_SPACES];
static uint8_t REGION_SIZE[LM_REGIONS], REGION_KIND[LM_REGIONS];
const lm_space *const lm_map = MAP;
const uint8_t *const lm_region_size = REGION_SIZE;
const uint8_t *const lm_region_kind = REGION_KIND;
static uint8_t KIND_SPACES[LM_KINDS];
static int8_t NEIGH[LM_SPACES][6];
static uint8_t NNEIGH[LM_SPACES];
int lm_nregions;
static bool map_ready;

static void map_init(void) {
  if (map_ready) return;
  int i = 0;
  for (int r = 0; r < LM_ROWS; r++)
    for (int c = 0; c < ROW_LEN[r]; c++, i++)
      MAP[i] = (lm_space){ KINDS[i], NUMBERS[i], 0xff, (uint8_t)r, (uint8_t)c, (int8_t)(ROW_X0[r] + 2 * c) };
  if (i != LM_SPACES) CW_FATAL("larchmere: the map has %d spaces", i);
  for (int a = 0; a < LM_SPACES; a++) {
    NNEIGH[a] = 0;
    for (int b = 0; b < LM_SPACES; b++) {
      int dr = MAP[a].row - MAP[b].row, dx = MAP[a].x - MAP[b].x;
      if (a != b && ((dr == 0 && (dx == 2 || dx == -2)) || ((dr == 1 || dr == -1) && (dx == 1 || dx == -1)))) NEIGH[a][NNEIGH[a]++] = (int8_t)b;
    }
  }
  int n = 0;
  memset(KIND_SPACES, 0, sizeof KIND_SPACES);
  for (int a = 0; a < LM_SPACES; a++) {
    KIND_SPACES[MAP[a].kind]++;
    if (MAP[a].region != 0xff) continue;
    if (n >= LM_REGIONS) CW_FATAL("larchmere: more than %d regions", LM_REGIONS);
    int stack[LM_SPACES], top = 0, size = 0;
    stack[top++] = a;
    MAP[a].region = (uint8_t)n;
    while (top) {
      int s = stack[--top];
      size++;
      for (int k = 0; k < NNEIGH[s]; k++) {
        int b = NEIGH[s][k];
        if (MAP[b].region == 0xff && MAP[b].kind == MAP[a].kind) MAP[b].region = (uint8_t)n, stack[top++] = b;
      }
    }
    REGION_SIZE[n] = (uint8_t)size;
    REGION_KIND[n] = MAP[a].kind;
    n++;
  }
  lm_nregions = n;
  map_ready = true;
}

int lm_kind_spaces(int kind) { map_init(); return KIND_SPACES[kind]; }

int lm_neighbours(int space, int out[6]) {
  map_init();
  for (int k = 0; k < NNEIGH[space]; k++) out[k] = NEIGH[space][k];
  return NNEIGH[space];
}

/* ── tiles ──────────────────────────────────────────────────────────── */

const char *const lm_kind_name[LM_KINDS] = { "Keep", "Workshop", "Lake", "Pasture", "Quarry", "Archive" };
const char *const lm_kind_plural[LM_KINDS] = { "keeps", "workshops", "lakes", "pastures", "quarries", "archives" };
static const char *const WORKSHOP[LM_WORKSHOPS] = { "Wharf", "Joinery", "Chapel", "Drovers' Yard", "Hostel", "Mint", "Bell Tower", "Moot Hall" };
static const char *const WORKSHOP_DO[LM_WORKSHOPS] = {
  "Sell every crate of one number, any number, at once.",
  "Take a workshop from any stall into your store.",
  "Take a keep, a quarry or a scroll from any stall into your store.",
  "Take a flock or a barge from any stall into your store.",
  "Three more farmhands.",
  "Two silver.",
  "Four points at once.",
  "Build a tile from your store on any space of its kind, whatever its number.",
};
static const char *const ANIMAL[LM_ANIMALS] = { "Sheep", "Goats", "Cattle", "Geese" };
static const char *const SCROLL[LM_SCROLLS] = { "Keep Annals", "Guild Roll", "Herd Book", "River Chart", "Mason's Notes", "Trade Ledger", "Library" };
static const char *const SCROLL_DO[LM_SCROLLS] = {
  "At the end: 3 points for each keep on your estate.",
  "At the end: 2 points for each different workshop you built.",
  "At the end: 2 points for each flock on your estate.",
  "At the end: 2 points for each barge on your estate.",
  "At the end: 3 points for each quarry on your estate.",
  "At the end: 1 point for each crate you sold.",
  "At the end: 2 points for each scroll on your estate, this one too.",
};

int lm_tile_kind(int t) {
  if (t == T_KEEP) return K_KEEP;
  if (t < T_FLOCK0) return K_CRAFT;
  if (t < T_BARGE) return K_PASTURE;
  if (t == T_BARGE) return K_LAKE;
  if (t == T_QUARRY) return K_QUARRY;
  if (t < LM_TILES) return K_ARCHIVE;
  CW_FATAL("larchmere: tile %d", t);
}
int lm_tile_workshop(int t) { return t >= T_CRAFT0 && t < T_FLOCK0 ? t - T_CRAFT0 : -1; }
int lm_tile_animal(int t) { return t >= T_FLOCK0 && t < T_BARGE ? (t - T_FLOCK0) / 3 : -1; }
int lm_tile_animals(int t) { return t >= T_FLOCK0 && t < T_BARGE ? (t - T_FLOCK0) % 3 + 2 : 0; }
int lm_tile_scroll(int t) { return t >= T_SCROLL0 && t < LM_TILES ? t - T_SCROLL0 : -1; }

const char *lm_tile_name(int t) {
  static char buf[LM_TILES][32];
  if (t < 0 || t >= LM_TILES) return "?";
  if (!buf[t][0]) {
    if (t == T_KEEP) snprintf(buf[t], sizeof buf[t], "Keep");
    else if (lm_tile_workshop(t) >= 0) snprintf(buf[t], sizeof buf[t], "%s", WORKSHOP[lm_tile_workshop(t)]);
    else if (lm_tile_animal(t) >= 0) snprintf(buf[t], sizeof buf[t], "%d %s", lm_tile_animals(t), ANIMAL[lm_tile_animal(t)]);
    else if (t == T_BARGE) snprintf(buf[t], sizeof buf[t], "Barge");
    else if (t == T_QUARRY) snprintf(buf[t], sizeof buf[t], "Quarry");
    else snprintf(buf[t], sizeof buf[t], "%s", SCROLL[lm_tile_scroll(t)]);
  }
  return buf[t];
}

const char *lm_tile_effect(int t) {
  if (t == T_KEEP) return "A free die: one more action, with any number you like.";
  if (lm_tile_workshop(t) >= 0) return WORKSHOP_DO[lm_tile_workshop(t)];
  if (lm_tile_animal(t) >= 0) return "Scores its animals, plus every animal of the same kind already in that pasture.";
  if (t == T_BARGE) return "Brings every crate waiting at one quay into your cellar.";
  if (t == T_QUARRY) return "One silver at the end of every season.";
  if (lm_tile_scroll(t) >= 0) return SCROLL_DO[lm_tile_scroll(t)];
  return "";
}

/* the bag: one set a unit, three units for up to three players, four for four */
static void fill_bag(lm_state *s) {
  int units = s->players < 4 ? 3 : 4;
  static const uint8_t CRAFTS[LM_WORKSHOPS] = { 2, 1, 1, 1, 1, 2, 1, 1 };
  memset(s->bag, 0, sizeof s->bag);
  s->bag[T_KEEP] = (uint8_t)(3 * units);
  for (int w = 0; w < LM_WORKSHOPS; w++) s->bag[T_CRAFT0 + w] = (uint8_t)(CRAFTS[w] * units);
  for (int a = 0; a < LM_ANIMALS; a++) {
    s->bag[T_FLOCK0 + a * 3 + 0] = (uint8_t)units;                   /* two animals */
    s->bag[T_FLOCK0 + a * 3 + (a < 2 ? 1 : 2)] = (uint8_t)units;     /* three (sheep, goats) or four (cattle, geese) */
  }
  s->bag[T_BARGE] = (uint8_t)(7 * units);
  s->bag[T_QUARRY] = (uint8_t)(4 * units);
  for (int k = 0; k < LM_SCROLLS; k++) s->bag[T_SCROLL0 + k] = (uint8_t)units;
}

static int bag_count(const lm_state *s) {
  int n = 0;
  for (int t = 0; t < LM_TILES; t++) n += s->bag[t];
  return n;
}

static int bag_draw(lm_state *s, cw_rng *rng) {
  int n = bag_count(s);
  if (n == 0) return LM_NONE;
  int r = cw_rng_int(rng, 0, n - 1);
  for (int t = 0; t < LM_TILES; t++) {
    if (r < s->bag[t]) { s->bag[t]--; return t; }
    r -= s->bag[t];
  }
  CW_FATAL("larchmere: the bag draw ran past its tiles");
}

static int depot_slots(const lm_state *s) { return s->players < 2 ? 2 : s->players; }

/* ── setup ──────────────────────────────────────────────────────────── */

void lm_init(lm_state *s, int players, uint64_t seed) {
  map_init();
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("larchmere: %d players (2..4)", players);
  memset(s, 0, sizeof *s);
  cw_rng_seed(&s->rng, seed);
  s->players = (uint8_t)players;
  s->phase = ST_REFILL;
  memset(s->depot, LM_NONE, sizeof s->depot);
  memset(s->market, LM_NONE, sizeof s->market);
  fill_bag(s);
  for (int i = 0; i < players; i++) {
    lm_player *pl = &s->p[i];
    memset(pl->estate, LM_NONE, sizeof pl->estate);
    memset(pl->store, LM_NONE, sizeof pl->store);
    pl->estate[LM_START] = T_KEEP;
    s->bag[T_KEEP]--;
    pl->workers = 2;
    pl->silver = 1;
    pl->goods[cw_rng_int(&s->rng, 0, 5)]++;
  }
}

/* ── helpers ────────────────────────────────────────────────────────── */

int lm_cost(int die, int target) {
  int d = die - target;
  if (d < 0) d = -d;
  return d > 3 ? 6 - d : d;
}

int lm_die_cost(const lm_state *s, int die, int number) {
  if (die == LM_DIE_EFFECT) return 0;
  if (die < 0 || die > 2 || !s->dice[die]) return -1;
  if (die == LM_DIE_FREE) return 0;
  int c = lm_cost(s->dice[die], number);
  return c <= s->p[s->seat].workers ? c : -1;
}

static bool touches(const lm_player *pl, int space) {
  for (int k = 0; k < NNEIGH[space]; k++)
    if (pl->estate[NEIGH[space][k]] != LM_NONE) return true;
  return false;
}

/* a region of workshops holds each workshop once */
static bool craft_clash(const lm_player *pl, int tile, int space) {
  int w = lm_tile_workshop(tile);
  if (w < 0) return false;
  int r = MAP[space].region;
  for (int i = 0; i < LM_SPACES; i++)
    if (MAP[i].region == r && pl->estate[i] == tile) return true;
  return false;
}

bool lm_can_place(const lm_state *s, int seat, int tile, int space, bool any_number, int number) {
  map_init();
  const lm_player *pl = &s->p[seat];
  if (tile == LM_NONE || space < 0 || space >= LM_SPACES || pl->estate[space] != LM_NONE) return false;
  if (MAP[space].kind != lm_tile_kind(tile)) return false;
  if (!any_number && MAP[space].number != number) return false;
  return touches(pl, space) && !craft_clash(pl, tile, space);
}

int lm_open_spaces(const lm_player *pl, int kind) {
  map_init();
  int n = 0;
  for (int i = 0; i < LM_SPACES; i++) n += MAP[i].kind == kind && pl->estate[i] == LM_NONE && touches(pl, i);
  return n;
}

bool lm_region_full(const lm_player *pl, int region) {
  for (int i = 0; i < LM_SPACES; i++)
    if (MAP[i].region == region && pl->estate[i] == LM_NONE) return false;
  return true;
}

int lm_region_points(int region, int season) {
  static const int BONUS[LM_SEASONS] = { 10, 8, 6, 4, 2 };
  int n = lm_region_size[region];
  return n * (n + 1) / 2 + BONUS[season < LM_SEASONS ? season : LM_SEASONS - 1];
}

int lm_crate_points(int players) { return players <= 2 ? 3 : players == 3 ? 4 : 5; }

static int count_kind(const lm_player *pl, int kind) {
  int n = 0;
  for (int i = 0; i < LM_SPACES; i++) n += pl->estate[i] != LM_NONE && lm_tile_kind(pl->estate[i]) == kind;
  return n;
}

int lm_scroll_points(const lm_player *pl, int scroll) {
  switch (scroll) {
  case S_KEEPS: return 3 * count_kind(pl, K_KEEP);
  case S_CRAFTS: {
    int n = 0;
    for (int w = 0; w < LM_WORKSHOPS; w++)
      for (int i = 0; i < LM_SPACES; i++)
        if (pl->estate[i] == T_CRAFT0 + w) { n++; break; }
    return 2 * n;
  }
  case S_FLOCKS: return 2 * count_kind(pl, K_PASTURE);
  case S_BARGES: return 2 * count_kind(pl, K_LAKE);
  case S_QUARRIES: return 3 * count_kind(pl, K_QUARRY);
  case S_TRADE: return pl->sold;
  case S_SCROLLS: return 2 * count_kind(pl, K_ARCHIVE);
  default: return 0;
  }
}

int lm_end_points(const lm_player *pl) {
  int n = 0;
  for (int i = 0; i < LM_SPACES; i++)
    if (pl->estate[i] != LM_NONE && lm_tile_scroll(pl->estate[i]) >= 0) n += lm_scroll_points(pl, lm_tile_scroll(pl->estate[i]));
  int crates = 0;
  for (int g = 0; g < 6; g++) crates += pl->goods[g];
  return n + pl->silver + pl->workers / 2 + crates / 2;
}

int lm_score(const lm_player *pl) { return pl->points + lm_end_points(pl); }
int lm_tiebreak(const lm_player *pl) { return pl->silver * 4 + pl->workers; }

unsigned lm_winners(const lm_state *s) {
  int best = -1, tb = -1;
  unsigned w = 0;
  for (int i = 0; i < s->players; i++) {
    int sc = lm_score(&s->p[i]), t = lm_tiebreak(&s->p[i]);
    if (sc > best || (sc == best && t > tb)) best = sc, tb = t, w = 1u << i;
    else if (sc == best && t == tb) w |= 1u << i;
  }
  return w;
}

int lm_filled(const lm_player *pl) {
  int n = 0;
  for (int i = 0; i < LM_SPACES; i++) n += pl->estate[i] != LM_NONE;
  return n;
}

int lm_tiles_total(const lm_state *s) {
  int n = bag_count(s);
  for (int d = 0; d < LM_DEPOTS; d++)
    for (int k = 0; k < LM_DEPOT_SLOTS; k++) n += s->depot[d][k] != LM_NONE;
  for (int k = 0; k < LM_MARKET; k++) n += s->market[k] != LM_NONE;
  for (int i = 0; i < s->players; i++) {
    n += lm_filled(&s->p[i]);
    for (int k = 0; k < LM_STORE; k++) n += s->p[i].store[k] != LM_NONE;
  }
  return n;
}

static int store_free(const lm_player *pl) {
  for (int k = 0; k < LM_STORE; k++)
    if (pl->store[k] == LM_NONE) return k;
  return -1;
}

/* room in the store for a new tile: a free slot, or, when all three are full, the oldest (slot 0) goes back to the
 * bag and the others move down */
static int store_make_room(lm_state *s, lm_player *pl) {
  int k = store_free(pl);
  if (k >= 0) return k;
  s->bag[pl->store[0]]++;
  for (int i = 0; i + 1 < LM_STORE; i++) pl->store[i] = pl->store[i + 1];
  pl->store[LM_STORE - 1] = LM_NONE;
  return LM_STORE - 1;
}

/* ── moves ──────────────────────────────────────────────────────────── */

static int push(bk_move *out, int n, int cap, bk_move m) {
  if (n >= cap) CW_FATAL("larchmere: more than %d moves", cap);
  out[n] = m;
  return n + 1;
}

/* a die whose value another live die already has (the same moves) */
static bool die_repeats(const lm_state *s, int d) { return d == 1 && s->dice[0] && s->dice[0] == s->dice[1]; }

static int take_moves(const lm_state *s, int die, int mask, bk_move *out, int n, int cap) {
  for (int k = 0; k < LM_DEPOTS; k++) {
    if (die != LM_DIE_EFFECT && lm_die_cost(s, die, k + 1) < 0) continue;
    for (int j = 0; j < LM_DEPOT_SLOTS; j++) {
      int t = s->depot[k][j];
      if (t == LM_NONE || !(mask >> lm_tile_kind(t) & 1)) continue;
      bool seen = false;
      for (int i = 0; i < j; i++) seen |= s->depot[k][i] == t;
      if (!seen) n = push(out, n, cap, lm_move(M_TAKE, die, k, j));
    }
  }
  return n;
}

static int build_moves(const lm_state *s, int die, bk_move *out, int n, int cap) {
  const lm_player *pl = &s->p[s->seat];
  for (int k = 0; k < LM_STORE; k++) {
    int t = pl->store[k];
    if (t == LM_NONE) continue;
    bool seen = false;
    for (int i = 0; i < k; i++) seen |= pl->store[i] == t;
    if (seen) continue;
    for (int sp = 0; sp < LM_SPACES; sp++) {
      if (pl->estate[sp] != LM_NONE || MAP[sp].kind != lm_tile_kind(t)) continue;
      bool any = die == LM_DIE_EFFECT || die == LM_DIE_FREE;
      if (!any && lm_die_cost(s, die, MAP[sp].number) < 0) continue;
      if (lm_can_place(s, s->seat, t, sp, true, 0)) n = push(out, n, cap, lm_move(M_BUILD, die, k, sp));
    }
  }
  return n;
}

static int sell_moves(const lm_state *s, int die, bk_move *out, int n, int cap) {
  const lm_player *pl = &s->p[s->seat];
  for (int g = 0; g < 6; g++)
    if (pl->goods[g] && (die == LM_DIE_EFFECT || lm_die_cost(s, die, g + 1) >= 0)) n = push(out, n, cap, lm_move(M_SELL, die, g, 0));
  return n;
}

static int buy_moves(const lm_state *s, bk_move *out, int n, int cap) {
  const lm_player *pl = &s->p[s->seat];
  if (s->bought || pl->silver < 2) return n;
  for (int k = 0; k < LM_MARKET; k++) {
    int t = s->market[k];
    if (t == LM_NONE) continue;
    bool seen = false;
    for (int i = 0; i < k; i++) seen |= s->market[i] == t;
    if (!seen) n = push(out, n, cap, lm_move(M_BUY, 0, k, 0));
  }
  return n;
}

#define ALL_KINDS ((1 << LM_KINDS) - 1)

int lm_moves(const lm_state *s, bk_move *out, int cap) {
  int n = 0;
  switch (s->phase) {
  case ST_ACT:
    for (int d = 0; d < 3; d++) {
      if (!s->dice[d] || die_repeats(s, d)) continue;
      n = take_moves(s, d, ALL_KINDS, out, n, cap);
      n = build_moves(s, d, out, n, cap);
      n = sell_moves(s, d, out, n, cap);
      n = push(out, n, cap, lm_move(M_HIRE, d, 0, 0));
    }
    n = buy_moves(s, out, n, cap);
    if (!s->dice[0] && !s->dice[1] && !s->dice[2]) n = push(out, n, cap, lm_move(M_DONE, 0, 0, 0));
    break;
  case ST_BARGE:
    for (int q = 0; q < 6; q++)
      if (s->quay[q]) n = push(out, n, cap, lm_move(M_QUAY, 0, q, 0));
    break;
  case ST_FREE_TAKE:
    n = take_moves(s, LM_DIE_EFFECT, s->effect, out, n, cap);
    n = push(out, n, cap, lm_move(M_SKIP, 0, 0, 0));
    break;
  case ST_FREE_SELL:
    n = sell_moves(s, LM_DIE_EFFECT, out, n, cap);
    n = push(out, n, cap, lm_move(M_SKIP, 0, 0, 0));
    break;
  case ST_FREE_BUILD:
    n = build_moves(s, LM_DIE_EFFECT, out, n, cap);
    n = push(out, n, cap, lm_move(M_SKIP, 0, 0, 0));
    break;
  default: break;
  }
  return n;
}

/* ── playing ────────────────────────────────────────────────────────── */

static void spend(lm_state *s, int die, int number) {
  if (die == LM_DIE_EFFECT) return;
  int c = lm_die_cost(s, die, number);
  if (c < 0) CW_FATAL("larchmere: die %d cannot reach %d", die, number);
  s->p[s->seat].workers = (uint8_t)(s->p[s->seat].workers - c);
  s->dice[die] = 0;
}

static void end_turn(lm_state *s) {
  memset(s->dice, 0, sizeof s->dice);
  s->bought = 0;
  s->turns++;
  if (s->turns < s->players) {
    s->seat = (uint8_t)((s->seat + 1) % s->players);
    s->phase = ST_ROLL;
    return;
  }
  s->turns = 0;
  s->round++;
  if (s->round >= LM_ROUNDS) { /* the season ends: quarries pay */
    for (int i = 0; i < s->players; i++) s->p[i].silver = (uint8_t)(s->p[i].silver + count_kind(&s->p[i], K_QUARRY));
    s->round = 0;
    s->season++;
    if (s->season >= LM_SEASONS) { s->phase = ST_OVER; return; }
    s->phase = ST_REFILL;
  } else {
    s->phase = ST_GOODS;
  }
  s->first = (uint8_t)((s->season * LM_ROUNDS + s->round) % s->players);
  s->seat = s->first;
}

/* back to the turn after an action or an effect; the turn ends once its dice are spent and nothing is left to buy */
static void resume(lm_state *s) {
  s->phase = s->after;
  if (s->phase != ST_ACT) return;
  if (s->dice[0] || s->dice[1] || s->dice[2]) return;
  bk_move tmp[LM_MARKET];
  if (buy_moves(s, tmp, 0, LM_MARKET) == 0) end_turn(s);
}

static bool effect_possible(const lm_state *s) {
  bk_move tmp[BK_MAX_MOVES];
  return lm_moves(s, tmp, BK_MAX_MOVES) > 1; /* more than the skip */
}

static void built(lm_state *s, int tile, int space) {
  lm_player *pl = &s->p[s->seat];
  int r = MAP[space].region, kind = lm_tile_kind(tile);
  if (lm_region_full(pl, r)) pl->points = (uint16_t)(pl->points + lm_region_points(r, s->season));
  if (count_kind(pl, kind) == KIND_SPACES[kind]) {
    static const int KIND_BONUS[2] = { 6, 3 };
    if (s->kind_done[kind] < 2) pl->points = (uint16_t)(pl->points + KIND_BONUS[s->kind_done[kind]]);
    s->kind_done[kind]++;
  }
  s->after = ST_ACT;
  s->phase = ST_ACT;
  int w = lm_tile_workshop(tile);
  if (tile == T_KEEP) s->dice[LM_DIE_FREE] = 7;
  else if (lm_tile_animal(tile) >= 0) {
    int a = lm_tile_animal(tile), pts = 0;
    for (int i = 0; i < LM_SPACES; i++)
      if (MAP[i].region == r && pl->estate[i] != LM_NONE && lm_tile_animal(pl->estate[i]) == a) pts += lm_tile_animals(pl->estate[i]);
    pl->points = (uint16_t)(pl->points + pts);
  } else if (tile == T_BARGE) {
    s->phase = ST_BARGE;
    bk_move tmp[8];
    if (lm_moves(s, tmp, 8) == 0) s->phase = ST_ACT;
  } else if (w >= 0) {
    switch (w) {
    case W_WHARF: s->phase = ST_FREE_SELL; break;
    case W_JOINERY: s->phase = ST_FREE_TAKE, s->effect = 1 << K_CRAFT; break;
    case W_CHAPEL: s->phase = ST_FREE_TAKE, s->effect = 1 << K_KEEP | 1 << K_QUARRY | 1 << K_ARCHIVE; break;
    case W_DROVERS: s->phase = ST_FREE_TAKE, s->effect = 1 << K_PASTURE | 1 << K_LAKE; break;
    case W_INN: pl->workers = (uint8_t)(pl->workers + 3); break;
    case W_MINT: pl->silver = (uint8_t)(pl->silver + 2); break;
    case W_BELLTOWER: pl->points = (uint16_t)(pl->points + 4); break;
    case W_MOOT: s->phase = ST_FREE_BUILD; break;
    default: break;
    }
    if (s->phase != ST_ACT && !effect_possible(s)) s->phase = ST_ACT;
  }
  if (s->phase == ST_ACT) resume(s);
}

void lm_apply(lm_state *s, bk_move m) {
  int a = lm_move_a(m), b = lm_move_b(m), c = lm_move_c(m);
  lm_player *pl = &s->p[s->seat];
  if (s->phase == ST_REFILL || s->phase == ST_GOODS || s->phase == ST_ROLL) CW_FATAL("larchmere: a move at a chance node");
  s->moves_played++;
  switch (lm_move_type(m)) {
  case M_TAKE: {
    spend(s, a, b + 1);
    int t = s->depot[b][c];
    if (t == LM_NONE) CW_FATAL("larchmere: an empty take");
    int k = store_make_room(s, pl);
    pl->store[k] = (uint8_t)t;
    s->depot[b][c] = LM_NONE;
    resume(s);
    break;
  }
  case M_BUILD: {
    int t = pl->store[b];
    if (a != LM_DIE_FREE) spend(s, a, lm_map[c].number);
    else s->dice[LM_DIE_FREE] = 0;
    if (!lm_can_place(s, s->seat, t, c, true, 0)) CW_FATAL("larchmere: an illegal build");
    pl->estate[c] = (uint8_t)t;
    pl->store[b] = LM_NONE;
    built(s, t, c);
    break;
  }
  case M_SELL: {
    if (a == LM_DIE_FREE) s->dice[LM_DIE_FREE] = 0;
    else spend(s, a, b + 1);
    int n = pl->goods[b];
    if (!n) CW_FATAL("larchmere: selling nothing");
    pl->points = (uint16_t)(pl->points + n * lm_crate_points(s->players));
    pl->sold = (uint8_t)(pl->sold + n);
    pl->goods[b] = 0;
    pl->silver++;
    resume(s);
    break;
  }
  case M_HIRE:
    s->dice[a] = 0;
    pl->workers = (uint8_t)(pl->workers + 2);
    resume(s);
    break;
  case M_BUY: {
    if (s->bought || pl->silver < 2 || s->market[b] == LM_NONE) CW_FATAL("larchmere: an illegal purchase");
    int k = store_make_room(s, pl);
    pl->silver = (uint8_t)(pl->silver - 2);
    pl->store[k] = s->market[b];
    s->market[b] = LM_NONE;
    s->bought = 1;
    resume(s);
    break;
  }
  case M_QUAY:
    pl->goods[b] = (uint8_t)(pl->goods[b] + s->quay[b]);
    s->quay[b] = 0;
    resume(s);
    break;
  case M_SKIP: resume(s); break;
  case M_DONE: end_turn(s); break;
  default: CW_FATAL("larchmere: move type %d", lm_move_type(m));
  }
}

void lm_chance(lm_state *s, cw_rng *rng) {
  switch (s->phase) {
  case ST_REFILL:
    for (int d = 0; d < LM_DEPOTS; d++)
      for (int k = 0; k < LM_DEPOT_SLOTS; k++)
        if (s->depot[d][k] != LM_NONE) s->bag[s->depot[d][k]]++, s->depot[d][k] = LM_NONE;
    for (int k = 0; k < LM_MARKET; k++)
      if (s->market[k] != LM_NONE) s->bag[s->market[k]]++, s->market[k] = LM_NONE;
    for (int d = 0; d < LM_DEPOTS; d++)
      for (int k = 0; k < depot_slots(s); k++) s->depot[d][k] = (uint8_t)bag_draw(s, rng);
    for (int k = 0; k < LM_MARKET; k++) s->market[k] = (uint8_t)bag_draw(s, rng);
    s->phase = ST_GOODS;
    break;
  case ST_GOODS:
    s->quay[cw_rng_int(rng, 0, 5)]++;
    s->phase = ST_ROLL;
    break;
  case ST_ROLL:
    s->dice[0] = (uint8_t)cw_rng_int(rng, 1, 6);
    s->dice[1] = (uint8_t)cw_rng_int(rng, 1, 6);
    s->dice[2] = 0;
    s->phase = ST_ACT;
    s->after = ST_ACT;
    break;
  default: CW_FATAL("larchmere: chance at phase %d", s->phase);
  }
}

int lm_outcomes(const lm_state *s, bk_move *out, uint32_t *weight, int cap) {
  (void)s, (void)out, (void)weight, (void)cap;
  return 0;
}

int lm_turn(const lm_state *s) { return s->phase <= ST_ROLL ? BK_CHANCE : s->seat; }
bool lm_terminal(const lm_state *s) { return s->phase == ST_OVER; }

/* a seat's worth before the end: its points so far and what its estate, store and cellar promise */
static float seat_value(const lm_state *s, int seat) {
  const lm_player *pl = &s->p[seat];
  float v = (float)lm_score(pl);
  int left = (LM_SEASONS - s->season) * LM_ROUNDS - s->round; /* rounds still to play */
  float later = left > 0 ? 1.0f : 0.0f;
  for (int k = 0; k < LM_STORE; k++) v += later * (pl->store[k] != LM_NONE ? 1.6f : 0);
  int crates = 0;
  for (int g = 0; g < 6; g++) crates += pl->goods[g];
  v += later * 0.9f * (float)crates * (float)lm_crate_points(s->players) * 0.5f;
  v += later * 0.35f * (float)pl->workers;
  for (int r = 0; r < lm_nregions; r++) {
    int filled = 0, size = lm_region_size[r];
    for (int i = 0; i < LM_SPACES; i++) filled += MAP[i].region == r && pl->estate[i] != LM_NONE;
    if (filled < size && filled > 0) v += later * 0.45f * (float)filled / (float)size * (float)lm_region_points(r, s->season);
  }
  return v;
}

void lm_evaluate(const lm_state *s, float score[BK_MAX_SEATS]) {
  for (int i = 0; i < BK_MAX_SEATS; i++) score[i] = 0;
  if (s->phase == ST_OVER) {
    unsigned w = lm_winners(s);
    for (int i = 0; i < s->players; i++) {
      int best_other = -1000;
      for (int j = 0; j < s->players; j++)
        if (j != i && lm_score(&s->p[j]) > best_other) best_other = lm_score(&s->p[j]);
      float margin = (float)(lm_score(&s->p[i]) - best_other);
      score[i] = ((w >> i) & 1u) ? BK_WIN + margin - (float)s->moves_played * 0.001f : BK_LOSS + margin;
    }
    return;
  }
  for (int i = 0; i < s->players; i++) score[i] = seat_value(s, i);
}

uint64_t lm_hash(const lm_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

/* ── previews and labels ────────────────────────────────────────────── */

int lm_move_points(const lm_state *s, bk_move m, int *region) {
  if (region) *region = -1;
  if (lm_terminal(s) || lm_turn(s) < 0) return 0;
  lm_state t = *s;
  int seat = s->seat;
  lm_apply(&t, m);
  if (region && lm_move_type(m) == M_BUILD) {
    int sp = lm_move_c(m), r = lm_map[sp].region;
    if (lm_region_full(&t.p[seat], r)) *region = r;
  }
  return (int)t.p[seat].points - (int)s->p[seat].points;
}

void lm_move_label(const lm_state *s, bk_move m, char *buf, int cap) {
  int a = lm_move_a(m), b = lm_move_b(m), c = lm_move_c(m);
  const lm_player *pl = &s->p[s->seat];
  switch (lm_move_type(m)) {
  case M_TAKE: snprintf(buf, (size_t)cap, "take the %s from stall %d", lm_tile_name(s->depot[b][c]), b + 1); break;
  case M_BUILD: snprintf(buf, (size_t)cap, "build the %s", lm_tile_name(pl->store[b])); break;
  case M_SELL: snprintf(buf, (size_t)cap, "sell %d crate%s of %d", pl->goods[b], pl->goods[b] == 1 ? "" : "s", b + 1); break;
  case M_HIRE: snprintf(buf, (size_t)cap, "hire two farmhands"); break;
  case M_BUY: snprintf(buf, (size_t)cap, "buy the %s", lm_tile_name(s->market[b])); break;
  case M_QUAY: snprintf(buf, (size_t)cap, "bring the crates of quay %d", b + 1); break;
  case M_SKIP: snprintf(buf, (size_t)cap, "leave it"); break;
  case M_DONE: snprintf(buf, (size_t)cap, "end the turn"); break;
  default: snprintf(buf, (size_t)cap, "?");
  }
  (void)a;
}

float lm_move_worth(const lm_state *s, bk_move m) {
  int a = lm_move_a(m), b = lm_move_b(m), c = lm_move_c(m);
  const lm_player *pl = &s->p[s->seat];
  float cost = 0;
  switch (lm_move_type(m)) {
  case M_TAKE: {
    int t = s->depot[b][c], kind = lm_tile_kind(t);
    if (a < 2) cost = (float)lm_die_cost(s, a, b + 1);
    int open = lm_open_spaces(pl, kind);
    return (open ? 1.6f : 0.2f) + (kind == K_KEEP ? 0.6f : 0) - 0.4f * cost;
  }
  case M_BUILD: {
    if (a < 2) cost = (float)lm_die_cost(s, a, lm_map[c].number);
    int pts = lm_move_points(s, m, NULL);
    return 3.0f + 0.35f * (float)pts - 0.4f * cost;
  }
  case M_SELL: if (a < 2) cost = (float)lm_die_cost(s, a, b + 1); return 0.8f + 0.6f * (float)pl->goods[b] - 0.4f * cost;
  case M_HIRE: return pl->workers < 2 ? 0.9f : 0.35f;
  case M_BUY: return 1.4f;
  case M_QUAY: return 0.5f + (float)s->quay[b];
  case M_SKIP: return 0.05f;
  case M_DONE: return 0.4f;
  default: return 0.1f;
  }
}

/* ── the bk_game ────────────────────────────────────────────────────── */

static int g_moves(const void *st, bk_move *out, int cap, void *u) { (void)u; return lm_moves(st, out, cap); }
static void g_apply(void *st, bk_move m, void *u) { (void)u; lm_apply(st, m); }
static int g_turn(const void *st, void *u) { (void)u; return lm_turn(st); }
static bool g_terminal(const void *st, void *u) { (void)u; return lm_terminal(st); }
static void g_evaluate(const void *st, float sc[BK_MAX_SEATS], void *u) { (void)u; lm_evaluate(st, sc); }
static uint64_t g_hash(const void *st, void *u) { (void)u; return lm_hash(st); }
static void g_chance(void *st, cw_rng *rng, void *u) { (void)u; lm_chance(st, rng); }
static float g_priority(const void *st, bk_move m, void *u) { (void)u; return lm_move_worth(st, m); }
static bk_move g_playout(const void *st, const bk_move *moves, int n, cw_rng *rng, void *u) {
  (void)u;
  float w[BK_MAX_MOVES], total = 0;
  for (int i = 0; i < n; i++) {
    float x = lm_move_worth(st, moves[i]);
    if (x < 0.05f) x = 0.05f;
    w[i] = x * x;
    total += w[i];
  }
  float r = cw_rng_float(rng) * total;
  for (int i = 0; i < n; i++) {
    if (r < w[i]) return moves[i];
    r -= w[i];
  }
  return moves[n - 1];
}

void lm_game(bk_game *g, int players) {
  map_init();
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(lm_state);
  g->moves = g_moves;
  g->apply = g_apply;
  g->turn = g_turn;
  g->terminal = g_terminal;
  g->evaluate = g_evaluate;
  g->hash = g_hash;
  g->chance = g_chance;
  g->priority = g_priority;
  g->playout = g_playout;
}
