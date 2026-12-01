/* Sevenfold Vale rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <stdio.h>
#include <string.h>

#include "map_data.h"

const char *const SV_LAND_NAMES[SV_LANDS + 1] = { "Meadow", "Grove", "Fen", "Heath", "Crag", "Dune", "Redrock", "River" };
const char *const SV_BUILD_NAMES[SV_B_KINDS] = { "", "Cottage", "Market", "Shrine", "Keep", "Sanctum" };
const char *const SV_PATH_NAMES[SV_PATHS] = { "Sun", "Rain", "Root", "Wind" };
const int SV_BUILD_LIMIT[SV_B_KINDS] = { 0, 8, 4, 3, 1, 1 };

const sv_folk_def SV_FOLK[SV_FOLKS] = {
  { "Haywards", "Cottages cost 1 coin less", "Each cottage after it: 2 points", { 1, 0, 1, 0 } },
  { "Thornkin", "Reshaping costs 2 workers a step from the start", "2 more workers each round", { 0, 0, 2, 0 } },
  { "Reedfolk", "Start with shipping 1; shipping needs no sage", "Shipping 1 higher at once; 2 more coins each round", { 0, 2, 0, 0 } },
  { "Heathseers", "Power from a neighbour's building costs no points", "4 more power each round", { 0, 0, 0, 2 } },
  { "Cragwrights", "Each market pays 1 more coin", "2 sages at once; the sanctum needs 2 fewer workers", { 0, 0, 1, 1 } },
  { "Dunewalkers", "A sage moves 3 steps up a path, not 2", "1 more sage each round", { 2, 0, 0, 0 } },
  { "Kilnfolk", "Power actions cost 1 power less", "Once a round: one free reshaping step", { 1, 1, 0, 0 } },
};

/* build: SV_B_* scores while up (0 reshaping steps, -1 towns, -2 sages sent up a path) */
const sv_round_tile SV_ROUND_TILE[SV_ROUND_TILES] = {
  { SV_B_COTTAGE, 2, SV_P_SUN, 4, 0, 1 },  { SV_B_MARKET, 3, SV_P_RAIN, 4, 0, 1 }, { SV_B_KEEP, 5, SV_P_ROOT, 2, 1, 1 },
  { 0, 2, SV_P_WIND, 4, 3, 4 },            { -1, 5, SV_P_ROOT, 4, 0, 1 },          { SV_B_COTTAGE, 2, SV_P_RAIN, 4, 3, 4 },
  { SV_B_MARKET, 3, SV_P_WIND, 4, 0, 1 },  { -2, 2, SV_P_SUN, 2, 2, 2 },
};
const char *const SV_POWER_NAMES[SV_POWER_ACTS] = { "1 sage", "2 workers", "7 coins", "1 step", "2 steps" };
const int SV_POWER_COST[SV_POWER_ACTS] = { 3, 3, 4, 4, 6 };
const char *const SV_BOON_NAMES[SV_BOONS] = {
  "+2 coins, a free step", "+1 worker, +3 power", "+1 sage", "+4 coins", "+2 coins, pass: 1 a cottage", "+1 worker, pass: 2 a market",
  "+3 power, shipping +1",
};
const char *const SV_TOWN_NAMES[SV_TOWN_KINDS] = { "5 points, 6 coins", "7 points, 2 workers", "9 points, 1 sage", "6 points, 8 power" };
const sv_gain SV_POWER_GAIN[SV_POWER_ACTS] = { { .sages = 1 }, { .workers = 2 }, { .coins = 7 }, { .steps = 1 }, { .steps = 2 } };
const sv_boon_def SV_BOON[SV_BOONS] = {
  { .income = { .coins = 2 }, .free_step = 1 },
  { .income = { .workers = 1, .power = 3 } },
  { .income = { .sages = 1 } },
  { .income = { .coins = 4 } },
  { .income = { .coins = 2 }, .pass_build = SV_B_COTTAGE, .pass_vp = 1 },
  { .income = { .workers = 1 }, .pass_build = SV_B_MARKET, .pass_vp = 2 },
  { .income = { .power = 3 }, .ship = 1 },
};
const sv_gain SV_TOWN_GIFT[SV_TOWN_KINDS] = { { .vp = 5, .coins = 6 }, { .vp = 7, .workers = 2 }, { .vp = 9, .sages = 1 }, { .vp = 6, .power = 8 } };
const int SV_PATH_AT[SV_PATH_PAYS] = { 3, 5, 7, 10 }, SV_PATH_POWER[SV_PATH_PAYS] = { 1, 2, 2, 3 };
const int SV_PATH_END_VP[3] = { 8, 4, 2 }, SV_NET_END_VP[3] = { 18, 12, 6 };

#define START_COINS 15
#define START_WORKERS 3
#define START_VP 20
#define MAX_RES 99

const sv_map_def *sv_map(void) { return &SV_MAP_DEF; }
static const sv_map_def *M(void) { return &SV_MAP_DEF; }

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

int sv_home(const sv_state *s, int seat) { return s->p[seat].folk; }
int sv_steps(const sv_state *s, int seat, int t) {
  if (t >= SV_LANDS) return 99;
  int d = t - sv_home(s, seat);
  if (d < 0) d = -d;
  return imin(d, SV_LANDS - d);
}
int sv_step_workers(const sv_state *s, int seat) { return 3 - s->p[seat].dig; }
int sv_power_value(int b) {
  static const int PV[SV_B_KINDS] = { 0, 1, 2, 2, 3, 3 };
  return PV[b];
}
int sv_count(const sv_state *s, int seat, int b) { return s->count[seat][b]; }
static int ship_range(const sv_state *s, int seat) { return s->p[seat].ship + (s->p[seat].boon >= 0 ? SV_BOON[s->p[seat].boon].ship : 0); }

/* river distance from the source hexes (src[h] != 0): dist[h] for river hexes, 0 none */
static void river_reach(const sv_state *s, const uint8_t *srcmask, int range, uint8_t *dist) {
  const sv_map_def *m = M();
  memset(dist, 0, SV_MAX_HEX);
  int queue[SV_MAX_HEX], qn = 0;
  for (int h = 0; h < m->nhex; h++) {
    if (!srcmask[h]) continue;
    for (int d = 0; d < 6; d++) {
      int k = m->nb[h][d];
      if (k >= 0 && s->terrain[k] == SV_T_RIVER && !dist[k] && range >= 1) dist[k] = 1, queue[qn++] = k;
    }
  }
  for (int i = 0; i < qn; i++) {
    int h = queue[i];
    if (dist[h] >= range) continue;
    for (int d = 0; d < 6; d++) {
      int k = m->nb[h][d];
      if (k >= 0 && s->terrain[k] == SV_T_RIVER && !dist[k]) dist[k] = (uint8_t)(dist[h] + 1), queue[qn++] = k;
    }
  }
}

static void reach_mask(const sv_state *s, int seat, uint8_t *out) {
  const sv_map_def *m = M();
  memset(out, 0, SV_MAX_HEX);
  for (int h = 0; h < m->nhex; h++)
    if (s->owner[h] == seat && s->bld[h])
      for (int d = 0; d < 6; d++) {
        int k = m->nb[h][d];
        if (k >= 0 && s->terrain[k] < SV_LANDS) out[k] = 1;
      }
  int range = ship_range(s, seat);
  if (range <= 0) return;
  uint8_t dist[SV_MAX_HEX], src[SV_MAX_HEX];
  for (int h = 0; h < m->nhex; h++) src[h] = s->owner[h] == seat && s->bld[h];
  river_reach(s, src, range, dist);
  for (int h = 0; h < m->nhex; h++)
    if (dist[h])
      for (int d = 0; d < 6; d++) {
        int k = m->nb[h][d];
        if (k >= 0 && s->terrain[k] < SV_LANDS) out[k] = 1;
      }
}
bool sv_reachable(const sv_state *s, int seat, int hex) {
  uint8_t r[SV_MAX_HEX];
  reach_mask(s, seat, r);
  return r[hex] != 0;
}

/* ── paying ── */
static int power_avail(const sv_player *p) { return p->bowl[2] + p->bowl[1] / 2; }
int sv_power_for(const sv_state *s, int seat, sv_cost c) {
  const sv_player *p = &s->p[seat];
  int need = imax(0, c.coins - p->coins) + 3 * imax(0, c.workers - p->workers) + 5 * imax(0, c.sages - p->sages);
  return need <= power_avail(p) ? need : -1;
}
static bool can_pay(const sv_state *s, int seat, sv_cost c) { return sv_power_for(s, seat, c) >= 0; }
static void spend_power(sv_player *p, int n) {
  if (n <= 0) return;
  while (p->bowl[2] < n) {
    if (p->bowl[1] < 2) CW_FATAL("sevenfoldvale: spent power that was not there");
    p->bowl[1] = (int16_t)(p->bowl[1] - 2), p->bowl[2]++;
  }
  p->bowl[2] = (int16_t)(p->bowl[2] - n), p->bowl[0] = (int16_t)(p->bowl[0] + n);
}
static void pay(sv_state *s, int seat, sv_cost c) {
  int need = sv_power_for(s, seat, c);
  if (need < 0) CW_FATAL("sevenfoldvale: seat %d paid a cost it could not", seat);
  sv_player *p = &s->p[seat];
  spend_power(p, need);
  p->coins = (int16_t)imax(0, p->coins - c.coins);
  p->workers = (int16_t)imax(0, p->workers - c.workers);
  p->sages = (int16_t)imax(0, p->sages - c.sages);
}
static void gain_power(sv_player *p, int n) {
  for (; n > 0; n--) {
    if (p->bowl[0] > 0) p->bowl[0]--, p->bowl[1]++;
    else if (p->bowl[1] > 0) p->bowl[1]--, p->bowl[2]++;
    else break;
  }
}
static int power_room(const sv_player *p) { return 2 * p->bowl[0] + p->bowl[1]; }
static void add_res(int16_t *v, int n) { *v = (int16_t)imin(MAX_RES, *v + n); }

sv_cost sv_build_cost(const sv_state *s, int seat, int b, int hex) {
  const sv_map_def *m = M();
  int folk = s->p[seat].folk;
  switch (b) {
  case SV_B_COTTAGE: return (sv_cost){ folk == SV_F_HAYWARDS ? 1 : 2, 1, 0 };
  case SV_B_MARKET: {
    bool rival = false;
    for (int d = 0; d < 6 && hex >= 0; d++) {
      int k = m->nb[hex][d];
      rival |= k >= 0 && s->bld[k] && s->owner[k] != seat;
    }
    return (sv_cost){ rival ? 3 : 6, 2, 0 };
  }
  case SV_B_SHRINE: return (sv_cost){ 5, 2, 0 };
  case SV_B_KEEP: return (sv_cost){ 6, 4, 0 };
  case SV_B_SANCTUM: return (sv_cost){ 6, folk == SV_F_CRAGWRIGHTS ? 2 : 4, 0 };
  default: return (sv_cost){ 0, 0, 0 };
  }
}
static sv_cost ship_cost(const sv_state *s, int seat) { return (sv_cost){ 4, 0, s->p[seat].folk == SV_F_REEDFOLK ? 0 : 1 }; }
static const sv_cost DIG_COST = { 5, 2, 1 };
int sv_power_act_cost(const sv_state *s, int seat, int a) { return SV_POWER_COST[a] - (s->p[seat].folk == SV_F_KILNFOLK); }

static sv_income income_counts(const sv_state *s, int seat, const int *cnt) {
  const sv_player *p = &s->p[seat];
  sv_income in = { 0, 1 + imin(cnt[SV_B_COTTAGE], 7), 0, 0 };
  in.coins = cnt[SV_B_MARKET] * (p->folk == SV_F_CRAGWRIGHTS ? 3 : 2);
  in.power = cnt[SV_B_MARKET];
  in.sages = cnt[SV_B_SHRINE] + cnt[SV_B_SANCTUM];
  if (cnt[SV_B_KEEP]) switch (p->folk) {
    case SV_F_THORNKIN: in.workers += 2; break;
    case SV_F_REEDFOLK: in.coins += 2; break;
    case SV_F_HEATHSEERS: in.power += 4; break;
    case SV_F_DUNEWALKERS: in.sages += 1; break;
    default: break;
    }
  if (p->boon >= 0) {
    const sv_gain *b = &SV_BOON[p->boon].income;
    in.coins += b->coins, in.workers += b->workers, in.sages += b->sages, in.power += b->power;
  }
  return in;
}
static void counts_of(const sv_state *s, int seat, int *cnt) {
  for (int b = 0; b < SV_B_KINDS; b++) cnt[b] = s->count[seat][b];
}
sv_income sv_income_of(const sv_state *s, int seat) {
  int cnt[SV_B_KINDS];
  counts_of(s, seat, cnt);
  return income_counts(s, seat, cnt);
}
sv_income sv_income_with(const sv_state *s, int seat, int b, int from) {
  int cnt[SV_B_KINDS];
  counts_of(s, seat, cnt);
  cnt[b]++;
  if (from > 0) cnt[from]--;
  return income_counts(s, seat, cnt);
}

/* ── who moves ── */
int sv_current(const sv_state *s) {
  switch (s->phase) {
  case SV_PH_FOLK: return s->at;
  case SV_PH_PLACE: return s->setup_i < s->players ? s->setup_i : 2 * s->players - 1 - s->setup_i;
  case SV_PH_START_BOON: return s->players - 1 - s->at;
  case SV_PH_ACT:
  case SV_PH_BUILDQ:
  case SV_PH_UPG2:
  case SV_PH_SPADE:
  case SV_PH_BOON: return s->order[s->at];
  case SV_PH_TOWN: return s->actor;
  case SV_PH_LEECH: return s->lq_seat[s->lq_at];
  default: return -1;
  }
}
int sv_turn(const sv_state *s) { return sv_current(s); }

/* ── setup ── */
void sv_setup(sv_state *s, int players, uint64_t seed) {
  if (players < 2 || players > SV_MAX_PLAYERS) CW_FATAL("sevenfoldvale: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->players = players;
  s->phase = SV_PH_FOLK;
  const sv_map_def *m = M();
  for (int h = 0; h < m->nhex; h++) s->terrain[h] = m->terrain[h], s->owner[h] = -1;
  cw_rng r;
  cw_rng_seed(&r, seed ^ 0x5e7e2f01d7a1e5ull);
  int tiles[SV_ROUND_TILES];
  for (int i = 0; i < SV_ROUND_TILES; i++) tiles[i] = i;
  for (int i = SV_ROUND_TILES - 1; i > 0; i--) {
    int j = cw_rng_int(&r, 0, i), t = tiles[i];
    tiles[i] = tiles[j], tiles[j] = t;
  }
  for (int i = 0; i < SV_ROUNDS; i++) s->tiles[i] = (uint8_t)tiles[i];
  int boons[SV_BOONS];
  for (int i = 0; i < SV_BOONS; i++) boons[i] = i;
  for (int i = SV_BOONS - 1; i > 0; i--) {
    int j = cw_rng_int(&r, 0, i), t = boons[i];
    boons[i] = boons[j], boons[j] = t;
  }
  for (int i = 0; i < SV_BOONS; i++) s->boon_owner[boons[i]] = (int8_t)(i < players + 3 ? -1 : -2);
  for (int k = 0; k < SV_TOWN_KINDS; k++) s->town_left[k] = 2;
  for (int t = 0; t < SV_PATHS; t++) s->path_top[t] = -1;
  for (int i = 0; i < players; i++) {
    sv_player *p = &s->p[i];
    p->coins = START_COINS, p->workers = START_WORKERS, p->vp = START_VP;
    p->bowl[0] = 5, p->bowl[1] = 7, p->bowl[2] = 0;
    p->folk = -1, p->boon = -1;
    s->order[i] = (int8_t)i;
  }
  s->actor = -1, s->pick_hex = -1, s->last_seat = -1;
}

/* ── towns ── */
static void check_town(sv_state *s, int seat, int hex) {
  const sv_map_def *m = M();
  for (int d = 0; d < 6; d++) { /* joining an old town: the new building is part of it */
    int k = m->nb[hex][d];
    if (k >= 0 && s->owner[k] == seat && s->bld[k] && s->town[k]) { s->town[hex] = 1; return; }
  }
  bool seen[SV_MAX_HEX] = { 0 };
  int queue[SV_MAX_HEX], qn = 0, count = 0, value = 0;
  queue[qn++] = hex, seen[hex] = true;
  for (int i = 0; i < qn; i++) {
    int h = queue[i];
    count += s->bld[h] == SV_B_SANCTUM ? 2 : 1;
    value += sv_power_value(s->bld[h]);
    for (int d = 0; d < 6; d++) {
      int k = m->nb[h][d];
      if (k >= 0 && !seen[k] && s->owner[k] == seat && s->bld[k] && !s->town[k]) seen[k] = true, queue[qn++] = k;
    }
  }
  if (count < 4 || value < 7) return;
  int left = 0;
  for (int k = 0; k < SV_TOWN_KINDS; k++) left += s->town_left[k];
  if (left <= s->towns_pending) return;
  for (int i = 0; i < qn; i++) s->town[queue[i]] = 1;
  s->towns_pending++;
}

int sv_leech_value(const sv_state *s, int seat, int hex) {
  const sv_map_def *m = M();
  int v = 0;
  for (int d = 0; d < 6; d++) {
    int k = m->nb[hex][d];
    if (k >= 0 && s->owner[k] == seat && s->bld[k]) v += sv_power_value(s->bld[k]);
  }
  return v;
}

static void offer_power(sv_state *s, int builder, int hex) {
  for (int i = 1; i < s->players; i++) {
    int q = (builder + i) % s->players;
    sv_player *p = &s->p[q];
    int amt = imin(sv_leech_value(s, q, hex), power_room(p));
    if (amt <= 0) continue;
    int cost = p->folk == SV_F_HEATHSEERS ? 0 : amt - 1;
    if (cost > p->vp) amt = p->vp + 1, cost = amt - 1;
    if (cost == 0) { gain_power(p, amt); continue; } /* free power is always taken */
    s->lq_seat[s->lq_n] = (int8_t)q, s->lq_amt[s->lq_n] = (int8_t)amt;
    s->lq_n++;
  }
}

static int tile_now(const sv_state *s) { return s->round >= 1 && s->round <= SV_ROUNDS ? s->tiles[s->round - 1] : -1; }
static void tile_points(sv_state *s, int seat, int what, int times) {
  int t = tile_now(s);
  if (t < 0 || times <= 0) return;
  const sv_round_tile *rt = &SV_ROUND_TILE[t];
  bool hit = rt->build == what || (what == SV_B_SANCTUM && rt->build == SV_B_KEEP);
  if (hit) s->p[seat].vp = (int16_t)(s->p[seat].vp + rt->vp * times);
}

static void build_at(sv_state *s, int seat, int hex, int b) {
  sv_player *p = &s->p[seat];
  int from = s->bld[hex];
  pay(s, seat, sv_build_cost(s, seat, b, hex));
  if (from) s->count[seat][from]--;
  s->count[seat][b]++;
  s->bld[hex] = (uint8_t)b, s->owner[hex] = (int8_t)seat;
  tile_points(s, seat, b, 1);
  if (b == SV_B_COTTAGE && p->folk == SV_F_HAYWARDS && sv_count(s, seat, SV_B_KEEP)) p->vp = (int16_t)(p->vp + 2);
  if (b == SV_B_KEEP) {
    if (p->folk == SV_F_CRAGWRIGHTS) add_res(&p->sages, 2);
    if (p->folk == SV_F_REEDFOLK && p->ship < 3) p->ship++;
  }
  s->last_kind = from ? SV_MV_UPGRADE : SV_MV_BUILD, s->last_seat = seat, s->last_a = hex, s->last_b = b;
  s->actor = seat;
  offer_power(s, seat, hex);
  check_town(s, seat, hex);
}

static void reshape(sv_state *s, int seat, int hex, int free_steps) {
  int steps = sv_steps(s, seat, s->terrain[hex]);
  int paid = imax(0, steps - free_steps);
  pay(s, seat, (sv_cost){ 0, paid * sv_step_workers(s, seat), 0 });
  s->terrain[hex] = (uint8_t)sv_home(s, seat);
  tile_points(s, seat, 0, steps);
  s->last_kind = SV_MV_SETTLE, s->last_seat = seat, s->last_a = hex, s->last_b = steps;
}

static bool path_gain(const sv_state *s, int seat, int t, int *to) {
  const sv_player *p = &s->p[seat];
  int steps = SV_SAGE_STEPS + (p->folk == SV_F_DUNEWALKERS);
  int cap = p->keys > 0 && s->path_top[t] < 0 ? SV_PATH_TOP : SV_PATH_TOP - 1;
  int n = imin(p->path[t] + steps, cap);
  if (to) *to = n;
  return n > p->path[t];
}
static void advance_path(sv_state *s, int seat, int t, int to) {
  sv_player *p = &s->p[seat];
  for (int i = 0; i < SV_PATH_PAYS; i++)
    if (p->path[t] < SV_PATH_AT[i] && to >= SV_PATH_AT[i]) gain_power(p, SV_PATH_POWER[i]);
  if (to == SV_PATH_TOP) s->path_top[t] = (int8_t)seat, p->keys--;
  p->path[t] = (int8_t)to;
}

/* ── the final count ── */
static void share_prizes(const int *val, int n, const int *prize, int nprize, int *out) {
  /* val[i] <= 0 gets nothing; ties share the prizes of the places they span */
  int ord[SV_MAX_PLAYERS];
  for (int i = 0; i < n; i++) ord[i] = i, out[i] = 0;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && val[ord[j]] > val[ord[j - 1]]; j--) {
      int t = ord[j];
      ord[j] = ord[j - 1], ord[j - 1] = t;
    }
  for (int i = 0; i < n;) {
    int j = i;
    while (j + 1 < n && val[ord[j + 1]] == val[ord[i]]) j++;
    if (val[ord[i]] > 0) {
      int sum = 0;
      for (int k = i; k <= j; k++) sum += k < nprize ? prize[k] : 0;
      for (int k = i; k <= j; k++) out[ord[k]] = sum / (j - i + 1);
    }
    i = j + 1;
  }
}

int sv_network_size(const sv_state *s, int seat) {
  const sv_map_def *m = M();
  int range = ship_range(s, seat), best = 0;
  uint8_t done[SV_MAX_HEX] = { 0 };
  for (int h0 = 0; h0 < m->nhex; h0++) {
    if (done[h0] || s->owner[h0] != seat || !s->bld[h0]) continue;
    /* grow the group: neighbours, then whatever its rivers reach, until nothing joins */
    uint8_t in[SV_MAX_HEX] = { 0 };
    in[h0] = 1;
    int size = 1;
    for (bool grew = true; grew;) {
      grew = false;
      uint8_t dist[SV_MAX_HEX] = { 0 };
      if (range > 0) river_reach(s, in, range, dist);
      for (int h = 0; h < m->nhex; h++) {
        if (in[h] || s->owner[h] != seat || !s->bld[h]) continue;
        bool join = false;
        for (int d = 0; d < 6 && !join; d++) {
          int k = m->nb[h][d];
          join = k >= 0 && (in[k] || dist[k]);
        }
        if (join) in[h] = 1, size++, grew = true;
      }
    }
    for (int h = 0; h < m->nhex; h++) done[h] |= in[h];
    if (size > best) best = size;
  }
  return best;
}

static void final_all(const sv_state *s, sv_final *out) {
  int n = s->players, val[SV_MAX_PLAYERS], got[SV_MAX_PLAYERS];
  const int *NET = SV_NET_END_VP, *PATH = SV_PATH_END_VP;
  memset(out, 0, sizeof(sv_final) * SV_MAX_PLAYERS);
  for (int i = 0; i < n; i++) val[i] = out[i].network_size = sv_network_size(s, i);
  share_prizes(val, n, NET, 3, got);
  for (int i = 0; i < n; i++) out[i].network = got[i];
  for (int t = 0; t < SV_PATHS; t++) {
    for (int i = 0; i < n; i++) val[i] = s->p[i].path[t];
    share_prizes(val, n, PATH, 3, got);
    for (int i = 0; i < n; i++) out[i].paths += got[i];
  }
  for (int i = 0; i < n; i++) {
    const sv_player *p = &s->p[i];
    out[i].resources = (p->coins + p->workers + p->sages + p->bowl[2] + p->bowl[1] / 2) / 3;
  }
}
sv_final sv_final_parts(const sv_state *s, int seat) {
  sv_final f[SV_MAX_PLAYERS];
  final_all(s, f);
  return f[seat];
}

int sv_standing(const sv_state *s, int8_t *out) {
  int n = s->players > SV_MAX_PLAYERS ? SV_MAX_PLAYERS : s->players;
  for (int i = 0; i < n; i++) out[i] = (int8_t)i;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0; j--) {
      const sv_player *a = &s->p[out[j - 1]], *b = &s->p[out[j]];
      if (b->vp > a->vp || (b->vp == a->vp && b->coins > a->coins)) {
        int8_t t = out[j];
        out[j] = out[j - 1], out[j - 1] = t;
      } else break;
    }
  return n;
}
int sv_winner(const sv_state *s) {
  if (s->phase != SV_PH_OVER) return -1;
  int8_t o[SV_MAX_PLAYERS];
  sv_standing(s, o);
  return o[0];
}

/* ── rounds ── */
static void begin_round(sv_state *s) {
  s->npassed = 0, s->power_used = 0, s->at = 0;
  for (int i = 0; i < s->players; i++) {
    sv_player *p = &s->p[i];
    p->passed = 0, p->keep_used = 0, p->boon_used = 0;
    sv_income in = sv_income_of(s, i);
    add_res(&p->coins, in.coins), add_res(&p->workers, in.workers), add_res(&p->sages, in.sages);
    gain_power(p, in.power);
  }
  s->phase = SV_PH_ACT;
}

static void end_game(sv_state *s) {
  sv_final f[SV_MAX_PLAYERS];
  final_all(s, f);
  for (int i = 0; i < s->players; i++) s->p[i].vp = (int16_t)(s->p[i].vp + f[i].network + f[i].paths + f[i].resources);
  s->phase = SV_PH_OVER;
}

static void end_round(sv_state *s) {
  if (s->round < SV_ROUNDS) {
    const sv_round_tile *rt = &SV_ROUND_TILE[s->tiles[s->round - 1]];
    for (int i = 0; i < s->players; i++) {
      sv_player *p = &s->p[i];
      int k = (p->path[rt->path] / rt->per) * rt->amount;
      if (k <= 0) continue;
      switch (rt->reward) {
      case 0: add_res(&p->sages, k); break;
      case 1: add_res(&p->workers, k); break;
      case 2: add_res(&p->coins, k); break;
      default: gain_power(p, k); break;
      }
    }
    for (int b = 0; b < SV_BOONS; b++)
      if (s->boon_owner[b] == -1 && s->boon_coins[b] < 9) s->boon_coins[b]++;
    memcpy(s->order, s->next_order, sizeof s->order);
    s->round++;
    begin_round(s);
  } else end_game(s);
}

static void next_turn(sv_state *s) {
  s->actor = -1, s->lq_n = s->lq_at = 0;
  if (s->npassed >= s->players) { end_round(s); return; }
  s->phase = SV_PH_ACT;
  do s->at = (s->at + 1) % s->players; while (s->p[s->order[s->at]].passed);
}

/* an action resolved: towns first, then the power offers, then the next turn */
static void finish(sv_state *s) {
  if (s->towns_pending > 0) { s->phase = SV_PH_TOWN; return; }
  if (s->lq_at < s->lq_n) { s->phase = SV_PH_LEECH; return; }
  if (s->round == 0) return;
  next_turn(s);
}

/* ── moves ── */
static bool cottage_ok(const sv_state *s, int seat, int hex) {
  return sv_count(s, seat, SV_B_COTTAGE) < SV_BUILD_LIMIT[SV_B_COTTAGE] && can_pay(s, seat, sv_build_cost(s, seat, SV_B_COTTAGE, hex));
}
/* can the seat settle hex (free steps given) */
static bool settle_ok(const sv_state *s, int seat, int hex, int free_steps, const uint8_t *reach) {
  if (s->terrain[hex] >= SV_LANDS || s->bld[hex] || !reach[hex]) return false;
  int steps = sv_steps(s, seat, s->terrain[hex]);
  if (steps == 0) return free_steps == 0 && cottage_ok(s, seat, hex);
  return can_pay(s, seat, (sv_cost){ 0, imax(0, steps - free_steps) * sv_step_workers(s, seat), 0 });
}
static bool any_spade_hex(const sv_state *s, int seat, int free_steps) {
  uint8_t reach[SV_MAX_HEX];
  reach_mask(s, seat, reach);
  for (int h = 0; h < M()->nhex; h++)
    if (settle_ok(s, seat, h, free_steps, reach)) return true;
  return false;
}
int sv_upgrade_to(int b) {
  switch (b) {
  case SV_B_COTTAGE: return SV_B_MARKET;
  case SV_B_MARKET: return 0;
  case SV_B_SHRINE: return SV_B_SANCTUM;
  default: return -1;
  }
}
static bool upg_ok(const sv_state *s, int seat, int hex, int to) {
  return sv_count(s, seat, to) < SV_BUILD_LIMIT[to] && can_pay(s, seat, sv_build_cost(s, seat, to, hex));
}
static bool power_ok(const sv_state *s, int seat, int a) {
  if (s->power_used & (1u << a)) return false;
  if (power_avail(&s->p[seat]) < sv_power_act_cost(s, seat, a)) return false;
  if (a >= 3) { /* steps: there must be a hex to use them on after paying */
    sv_state t = *s;
    spend_power(&t.p[seat], sv_power_act_cost(s, seat, a));
    return any_spade_hex(&t, seat, a == 3 ? 1 : 2);
  }
  return true;
}
static bool special_ok(const sv_state *s, int seat, int which) {
  const sv_player *p = &s->p[seat];
  if (which == 0 && (p->folk != SV_F_KILNFOLK || p->keep_used || !sv_count(s, seat, SV_B_KEEP))) return false;
  if (which == 1 && (p->boon < 0 || !SV_BOON[p->boon].free_step || p->boon_used)) return false;
  return any_spade_hex(s, seat, 1);
}

static int list_moves(const sv_state *s, bk_move *out) {
  int seat = sv_current(s), n = 0;
  if (seat < 0) return 0;
  const sv_map_def *m = M();
  const sv_player *p = &s->p[seat];
  switch (s->phase) {
  case SV_PH_FOLK:
    for (int f = 0; f < SV_FOLKS; f++)
      if (!(s->folk_taken & (1u << f))) out[n++] = sv_mv(SV_MV_FOLK, f, 0);
    break;
  case SV_PH_PLACE:
    for (int h = 0; h < m->nhex; h++)
      if (s->terrain[h] == p->folk && !s->bld[h]) out[n++] = sv_mv(SV_MV_PLACE, h, 0);
    break;
  case SV_PH_START_BOON:
  case SV_PH_BOON:
    for (int b = 0; b < SV_BOONS; b++)
      if (s->boon_owner[b] == -1 && b != p->boon) out[n++] = sv_mv(SV_MV_BOON, b, 0);
    break;
  case SV_PH_ACT: {
    uint8_t reach[SV_MAX_HEX];
    reach_mask(s, seat, reach);
    for (int h = 0; h < m->nhex; h++) {
      if (settle_ok(s, seat, h, 0, reach)) out[n++] = sv_mv(SV_MV_SETTLE, h, 0);
      else if (s->owner[h] == seat) {
        int to = sv_upgrade_to(s->bld[h]);
        if (to > 0 && upg_ok(s, seat, h, to)) out[n++] = sv_mv(SV_MV_UPGRADE, h, to);
        else if (to == 0) {
          bool a = upg_ok(s, seat, h, SV_B_SHRINE), b = upg_ok(s, seat, h, SV_B_KEEP);
          if (a || b) out[n++] = sv_mv(SV_MV_UPGRADE, h, 0); /* which one: the next decision */
        }
      }
    }
    if (can_pay(s, seat, (sv_cost){ 0, 0, 1 }))
      for (int t = 0; t < SV_PATHS; t++)
        if (path_gain(s, seat, t, NULL)) out[n++] = sv_mv(SV_MV_PATH, t, 0);
    for (int a = 0; a < SV_POWER_ACTS; a++)
      if (power_ok(s, seat, a)) out[n++] = sv_mv(SV_MV_POWER, a, 0);
    if (p->ship < 3 && can_pay(s, seat, ship_cost(s, seat))) out[n++] = sv_mv(SV_MV_SHIP, 0, 0);
    if (p->dig < 2 && can_pay(s, seat, DIG_COST)) out[n++] = sv_mv(SV_MV_DIG, 0, 0);
    for (int w = 0; w < 2; w++)
      if (special_ok(s, seat, w)) out[n++] = sv_mv(SV_MV_SPECIAL, w, 0);
    out[n++] = sv_mv(SV_MV_PASS, 0, 0);
    break;
  }
  case SV_PH_BUILDQ:
    out[n++] = sv_mv(SV_MV_BUILD, 0, 0);
    out[n++] = sv_mv(SV_MV_LEAVE, 0, 0);
    break;
  case SV_PH_UPG2:
    if (upg_ok(s, seat, s->pick_hex, SV_B_SHRINE)) out[n++] = sv_mv(SV_MV_SHRINE, 0, 0);
    if (upg_ok(s, seat, s->pick_hex, SV_B_KEEP)) out[n++] = sv_mv(SV_MV_KEEP, 0, 0);
    break;
  case SV_PH_SPADE: {
    uint8_t reach[SV_MAX_HEX];
    reach_mask(s, seat, reach);
    for (int h = 0; h < m->nhex; h++)
      if (settle_ok(s, seat, h, s->spades, reach)) out[n++] = sv_mv(SV_MV_SETTLE, h, 0);
    break;
  }
  case SV_PH_TOWN:
    for (int k = 0; k < SV_TOWN_KINDS; k++)
      if (s->town_left[k]) out[n++] = sv_mv(SV_MV_TOWN, k, 0);
    break;
  case SV_PH_LEECH:
    out[n++] = sv_mv(SV_MV_TAKE, 0, 0);
    out[n++] = sv_mv(SV_MV_DECLINE, 0, 0);
    break;
  default: break;
  }
  return n;
}
static int moves(const void *st, bk_move *out, int cap, void *u) {
  (void)u, (void)cap;
  return list_moves(st, out);
}
static int turn(const void *st, void *u) { (void)u; return sv_turn(st); }
static bool terminal(const void *st, void *u) { (void)u; return ((const sv_state *)st)->phase == SV_PH_OVER; }

/* after a reshape: ask about the cottage when one can be built there */
static void after_reshape(sv_state *s, int seat, int hex) {
  if (cottage_ok(s, seat, hex)) { s->phase = SV_PH_BUILDQ, s->pick_hex = hex; return; }
  s->actor = seat;
  finish(s);
}

static void apply_move(sv_state *s, bk_move mv) {
  int k = sv_mv_kind(mv), a = sv_mv_a(mv), b = sv_mv_b(mv);
  int seat = sv_current(s);
  if (seat < 0) CW_FATAL("sevenfoldvale: a move with nobody to move");
  sv_player *p = &s->p[seat];
  s->moves++;
  s->last_kind = k, s->last_seat = seat, s->last_a = a, s->last_b = b, s->last_gain = 0;
  switch (s->phase) {
  case SV_PH_FOLK:
    p->folk = (int8_t)a;
    s->folk_taken |= (uint8_t)(1u << a);
    memcpy(p->path, SV_FOLK[a].path, sizeof p->path);
    if (a == SV_F_REEDFOLK) p->ship = 1;
    if (a == SV_F_THORNKIN) p->dig = 1;
    if (++s->at >= s->players) s->phase = SV_PH_PLACE, s->at = 0, s->setup_i = 0;
    return;
  case SV_PH_PLACE:
    s->bld[a] = SV_B_COTTAGE, s->owner[a] = (int8_t)seat;
    s->count[seat][SV_B_COTTAGE]++;
    if (++s->setup_i >= 2 * s->players) s->phase = SV_PH_START_BOON, s->at = 0;
    return;
  case SV_PH_START_BOON:
    s->boon_owner[a] = (int8_t)seat, p->boon = (int8_t)a;
    if (++s->at >= s->players) {
      for (int i = 0; i < s->players; i++) s->order[i] = (int8_t)i;
      s->round = 1;
      begin_round(s);
    }
    return;
  case SV_PH_ACT:
    switch (k) {
    case SV_MV_SETTLE:
      if (sv_steps(s, seat, s->terrain[a]) == 0) {
        build_at(s, seat, a, SV_B_COTTAGE);
        finish(s);
      } else {
        reshape(s, seat, a, 0);
        after_reshape(s, seat, a);
      }
      return;
    case SV_MV_UPGRADE:
      if (b == 0) { s->phase = SV_PH_UPG2, s->pick_hex = a; return; }
      build_at(s, seat, a, b);
      finish(s);
      return;
    case SV_MV_PATH: {
      int to;
      if (!path_gain(s, seat, a, &to)) CW_FATAL("sevenfoldvale: a path move that gains nothing");
      pay(s, seat, (sv_cost){ 0, 0, 1 });
      s->last_gain = to - p->path[a];
      advance_path(s, seat, a, to);
      tile_points(s, seat, -2, 1);
      break;
    }
    case SV_MV_SHIP:
      pay(s, seat, ship_cost(s, seat));
      p->ship++;
      p->vp = (int16_t)(p->vp + 1 + p->ship + (p->folk == SV_F_REEDFOLK));
      break;
    case SV_MV_DIG:
      pay(s, seat, DIG_COST);
      p->dig++;
      p->vp = (int16_t)(p->vp + 6);
      break;
    case SV_MV_POWER:
      spend_power(p, sv_power_act_cost(s, seat, a));
      s->power_used |= (uint8_t)(1u << a);
      add_res(&p->sages, SV_POWER_GAIN[a].sages), add_res(&p->workers, SV_POWER_GAIN[a].workers), add_res(&p->coins, SV_POWER_GAIN[a].coins);
      if (SV_POWER_GAIN[a].steps) { s->phase = SV_PH_SPADE, s->spades = SV_POWER_GAIN[a].steps; return; }
      break;
    case SV_MV_SPECIAL:
      if (a == 0) p->keep_used = 1;
      else p->boon_used = 1;
      s->phase = SV_PH_SPADE, s->spades = 1;
      return;
    case SV_MV_PASS:
      p->passed = 1;
      s->next_order[s->npassed++] = (int8_t)seat;
      if (p->boon >= 0 && SV_BOON[p->boon].pass_vp) p->vp = (int16_t)(p->vp + SV_BOON[p->boon].pass_vp * sv_count(s, seat, SV_BOON[p->boon].pass_build));
      if (s->round < SV_ROUNDS) { s->phase = SV_PH_BOON; return; }
      break;
    default: CW_FATAL("sevenfoldvale: move %d in the action phase", k);
    }
    s->actor = seat;
    finish(s);
    return;
  case SV_PH_BUILDQ:
    if (k == SV_MV_BUILD) build_at(s, seat, s->pick_hex, SV_B_COTTAGE);
    s->pick_hex = -1;
    s->actor = seat;
    finish(s);
    return;
  case SV_PH_UPG2:
    build_at(s, seat, s->pick_hex, k == SV_MV_SHRINE ? SV_B_SHRINE : SV_B_KEEP);
    s->pick_hex = -1;
    finish(s);
    return;
  case SV_PH_SPADE:
    reshape(s, seat, a, s->spades);
    s->spades = 0;
    after_reshape(s, seat, a);
    return;
  case SV_PH_BOON:
    if (p->boon >= 0) s->boon_owner[p->boon] = -1;
    s->boon_owner[a] = (int8_t)seat, p->boon = (int8_t)a;
    s->last_gain = s->boon_coins[a];
    add_res(&p->coins, s->boon_coins[a]);
    s->boon_coins[a] = 0;
    s->actor = seat;
    finish(s);
    return;
  case SV_PH_TOWN:
    s->town_left[a]--;
    p->vp = (int16_t)(p->vp + SV_TOWN_GIFT[a].vp);
    add_res(&p->coins, SV_TOWN_GIFT[a].coins), add_res(&p->workers, SV_TOWN_GIFT[a].workers), add_res(&p->sages, SV_TOWN_GIFT[a].sages);
    if (SV_TOWN_GIFT[a].power) gain_power(p, SV_TOWN_GIFT[a].power);
    p->keys++;
    tile_points(s, seat, -1, 1);
    s->towns_pending--;
    finish(s);
    return;
  case SV_PH_LEECH: {
    int amt = s->lq_amt[s->lq_at];
    if (k == SV_MV_TAKE) {
      amt = imin(amt, power_room(p)); /* a town's power may have filled the bowls since */
      gain_power(p, amt);
      if (p->folk != SV_F_HEATHSEERS && amt > 1) p->vp = (int16_t)(p->vp - (amt - 1));
      s->last_gain = amt;
    }
    s->lq_at++;
    finish(s);
    return;
  }
  default: CW_FATAL("sevenfoldvale: a move in phase %d", s->phase);
  }
}
static void apply(void *st, bk_move m, void *u) { (void)u; apply_move(st, m); }

/* ── evaluation ── */
static float seat_value(const sv_state *s, int i, const sv_final *f) {
  const sv_player *p = &s->p[i];
  int left = s->round == 0 ? SV_ROUNDS : SV_ROUNDS - s->round; /* whole rounds of income still to come */
  float late = s->round <= 0 ? 0.3f : (float)s->round / SV_ROUNDS;
  float v = (float)p->vp;
  v += late * (float)f->network * 0.8f + (0.5f + 0.5f * late) * (float)f->paths;
  v += 0.33f * (float)p->coins + 0.7f * (float)p->workers + 1.1f * (float)p->sages + 0.3f * (float)p->bowl[2] + 0.15f * (float)p->bowl[1];
  sv_income in = sv_income_of(s, i);
  v += (float)left * (0.6f * (float)in.workers + 0.33f * (float)in.coins + 1.0f * (float)in.sages + 0.12f * (float)in.power);
  static const float BV[SV_B_KINDS] = { 0, 1.2f, 2.6f, 3.2f, 5.0f, 5.0f };
  for (int b = 1; b < SV_B_KINDS; b++) v += BV[b] * (float)s->count[i][b];
  v += (float)left * (0.5f * (float)p->ship + 0.8f * (float)p->dig);
  return v;
}

static void evaluate(const void *st, float *score, void *u) {
  (void)u;
  const sv_state *s = st;
  if (s->phase == SV_PH_OVER) {
    int8_t o[SV_MAX_PLAYERS];
    sv_standing(s, o);
    for (int k = 0; k < s->players; k++) {
      int i = o[k];
      score[i] = k == 0 ? BK_WIN - (float)s->moves : BK_LOSS + (float)s->p[i].vp + 200.0f * (float)(s->players - k);
    }
    return;
  }
  sv_final f[SV_MAX_PLAYERS];
  final_all(s, f);
  float v[SV_MAX_PLAYERS];
  for (int i = 0; i < s->players; i++) v[i] = seat_value(s, i, &f[i]);
  for (int i = 0; i < s->players; i++) {
    float best = -1e9f;
    for (int j = 0; j < s->players; j++)
      if (j != i && v[j] > best) best = v[j];
    score[i] = v[i] - best;
  }
}

/* ── a heuristic for playouts, move ordering and the cursor's first suggestion ── */
static int neighbours_of(const sv_state *s, int hex, int seat) {
  int n = 0;
  for (int d = 0; d < 6; d++) {
    int k = M()->nb[hex][d];
    n += k >= 0 && s->owner[k] == seat && s->bld[k];
  }
  return n;
}
static int rivals_near(const sv_state *s, int hex, int seat) {
  int n = 0;
  for (int d = 0; d < 6; d++) {
    int k = M()->nb[hex][d];
    n += k >= 0 && s->bld[k] && s->owner[k] != seat;
  }
  return n;
}

float sv_move_value(const sv_state *s, bk_move mv) {
  int seat = sv_current(s), k = sv_mv_kind(mv), a = sv_mv_a(mv), b = sv_mv_b(mv);
  if (seat < 0) return 0;
  const sv_player *p = &s->p[seat];
  int t = tile_now(s);
  const sv_round_tile *rt = t >= 0 ? &SV_ROUND_TILE[t] : NULL;
  switch (k) {
  case SV_MV_FOLK: return (float)(SV_FOLKS - a) * 0.01f;
  case SV_MV_PLACE: {
    float v = 0;
    for (int d = 0; d < 6; d++) {
      int n = M()->nb[a][d];
      if (n < 0) continue;
      if (s->terrain[n] == SV_T_RIVER) v += 0.4f;
      else if (!s->bld[n]) v += 1.0f / (1 + (float)sv_steps(s, seat, s->terrain[n]));
      else if (s->owner[n] != seat) v += 0.3f;
      else v -= 1.0f;
    }
    return v;
  }
  case SV_MV_BOON: {
    static const float BV[SV_BOONS] = { 2.0f, 2.2f, 2.4f, 1.8f, 1.6f, 1.5f, 1.5f };
    return BV[a] + 0.4f * (float)s->boon_coins[a];
  }
  case SV_MV_SETTLE: {
    int steps = sv_steps(s, seat, s->terrain[a]);
    if (s->phase == SV_PH_SPADE) steps = imax(0, steps - s->spades);
    float v = 3.0f - 0.7f * (float)steps * (float)sv_step_workers(s, seat) / 3.0f;
    v += 0.35f * (float)rivals_near(s, a, seat) + 0.2f * (float)neighbours_of(s, a, seat);
    if (rt && (rt->build == SV_B_COTTAGE || rt->build == 0)) v += 0.8f;
    if (p->workers < 2 && steps > 0) v -= 1.0f;
    return v;
  }
  case SV_MV_UPGRADE: {
    int to = b ? b : SV_B_KEEP;
    float v = to == SV_B_MARKET ? 2.6f + 0.6f * (float)(rivals_near(s, a, seat) > 0) : to == SV_B_KEEP ? 2.8f : to == SV_B_SHRINE ? 2.2f : 2.4f;
    if (rt && rt->build == to) v += 1.0f;
    if (s->round >= SV_ROUNDS && to != SV_B_MARKET) v -= 0.8f;
    return v;
  }
  case SV_MV_PATH: {
    int to;
    path_gain(s, seat, a, &to);
    float v = 1.0f + 0.25f * (float)(to - p->path[a]);
    if (p->path[a] < 3 && to >= 3) v += 0.3f;
    if (p->path[a] < 5 && to >= 5) v += 0.5f;
    if (p->path[a] < 7 && to >= 7) v += 0.5f;
    if (rt && rt->build == -2) v += 0.8f;
    return v;
  }
  case SV_MV_SHIP: return s->round <= 3 ? 1.2f : 0.6f;
  case SV_MV_DIG: return s->round <= 2 ? 1.6f : s->round <= 4 ? 1.0f : 0.5f;
  case SV_MV_POWER: return a >= 3 ? 2.4f : a == 0 ? 2.0f : 1.8f;
  case SV_MV_SPECIAL: return 3.2f;
  case SV_MV_PASS: return p->workers + p->coins / 2 < 2 ? 0.8f : -1.5f;
  case SV_MV_BUILD: return 3.0f;
  case SV_MV_LEAVE: return 0.0f;
  case SV_MV_SHRINE: return s->round >= 4 ? 1.0f : 0.6f;
  case SV_MV_KEEP: return s->round <= 3 ? 1.0f : 0.5f;
  case SV_MV_TOWN: return (float)SV_TOWN_GIFT[a].vp * 0.1f;
  case SV_MV_TAKE: return s->lq_amt[s->lq_at] >= 2 && s->round < SV_ROUNDS ? 1.0f : 0.2f;
  case SV_MV_DECLINE: return 0.5f;
  default: return 0;
  }
}

float sv_newcomer_bias(const sv_state *s, int seat, int hex) {
  return 1.0f * (float)neighbours_of(s, hex, seat) + 1.2f * (float)(rivals_near(s, hex, seat) > 0);
}

static float priority(const void *st, bk_move m, void *u) { (void)u; return sv_move_value(st, m); }

static bk_move playout(const void *st, const bk_move *mv, int n, cw_rng *rng, void *u) {
  (void)u;
  if (cw_rng_int(rng, 0, 99) < 15) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e9f;
  for (int i = 0; i < n; i++) {
    float v = sv_move_value(st, mv[i]) + 0.08f * (float)cw_rng_int(rng, 0, 9);
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

#define SV_GAME(n) { .players = n, .state_size = sizeof(sv_state), .moves = moves, .apply = apply, .turn = turn, \
                     .terminal = terminal, .evaluate = evaluate, .priority = priority, .playout = playout }
const bk_game SV_RULES[SV_MAX_PLAYERS + 1] = { SV_GAME(2), SV_GAME(2), SV_GAME(2), SV_GAME(3), SV_GAME(4) };

void sv_move_label(const void *st, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const sv_state *s = st;
  int k = sv_mv_kind(m), a = sv_mv_a(m), b = sv_mv_b(m);
  switch (k) {
  case SV_MV_FOLK: snprintf(buf, cap, "play the %s", SV_FOLK[a].name); break;
  case SV_MV_PLACE: snprintf(buf, cap, "a starting cottage on %s", SV_LAND_NAMES[s->terrain[a]]); break;
  case SV_MV_BOON: snprintf(buf, cap, "take the boon %s", SV_BOON_NAMES[a]); break;
  case SV_MV_SETTLE: snprintf(buf, cap, "settle a %s hex", SV_LAND_NAMES[s->terrain[a]]); break;
  case SV_MV_UPGRADE: snprintf(buf, cap, "upgrade a %s%s%s", SV_BUILD_NAMES[s->bld[a]], b ? " to a " : "", b ? SV_BUILD_NAMES[b] : ""); break;
  case SV_MV_PATH: snprintf(buf, cap, "a sage up the %s path", SV_PATH_NAMES[a]); break;
  case SV_MV_SHIP: snprintf(buf, cap, "better shipping"); break;
  case SV_MV_DIG: snprintf(buf, cap, "better digging"); break;
  case SV_MV_POWER: snprintf(buf, cap, "power for %s", SV_POWER_NAMES[a]); break;
  case SV_MV_SPECIAL: snprintf(buf, cap, a ? "the boon's free step" : "the keep's free step"); break;
  case SV_MV_PASS: snprintf(buf, cap, "pass"); break;
  case SV_MV_BUILD: snprintf(buf, cap, "build a cottage"); break;
  case SV_MV_LEAVE: snprintf(buf, cap, "leave it bare"); break;
  case SV_MV_SHRINE: snprintf(buf, cap, "a shrine"); break;
  case SV_MV_KEEP: snprintf(buf, cap, "the keep"); break;
  case SV_MV_TOWN: snprintf(buf, cap, "town: %s", SV_TOWN_NAMES[a]); break;
  case SV_MV_TAKE: snprintf(buf, cap, "take the power"); break;
  case SV_MV_DECLINE: snprintf(buf, cap, "decline the power"); break;
  default: snprintf(buf, cap, "move %d", k); break;
  }
}

void sv_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->playout_depth = 30;
  /* the margin reward (a lead of reward_scale points is worth 0.73): CPU games between the levels end about 10 points
   * apart, so a fifth of that. Normal searches half the engine's Normal budget: with the engine's, Normal and Hard
   * played level at three seats (tests/cpu_bench.c table) */
  o->reward_scale = 2.0f;
  if (level == 1) o->max_nodes = 50000;
}

/* ── the effect tables in words (the tooltips, the choice words) ── */
void sv_gain_words(const sv_gain *g, char *out, size_t cap) {
  size_t n = 0;
  out[0] = 0;
#define ADDW(cond, ...) \
  if (cond && n < cap) n += (size_t)snprintf(out + n, cap - n, n ? ", " : ""), n += (size_t)snprintf(out + n, cap - n, __VA_ARGS__)
  ADDW(g->vp, "%d point%s", g->vp, g->vp == 1 ? "" : "s");
  ADDW(g->coins, "%d coin%s", g->coins, g->coins == 1 ? "" : "s");
  ADDW(g->workers, "%d worker%s", g->workers, g->workers == 1 ? "" : "s");
  ADDW(g->sages, "%d sage%s", g->sages, g->sages == 1 ? "" : "s");
  ADDW(g->power, "%d power", g->power);
  ADDW(g->steps, "%d free reshaping step%s", g->steps, g->steps == 1 ? "" : "s");
#undef ADDW
}
/* "Steps 3, 5, 7 and 10 pay 1, 2, 2 and 3 power" from SV_PATH_AT and SV_PATH_POWER */
void sv_path_pay_words(char *out, size_t cap) {
  size_t n = (size_t)snprintf(out, cap, "Steps ");
  for (int i = 0; i < SV_PATH_PAYS && n < cap; i++) n += (size_t)snprintf(out + n, cap - n, "%s%d", i == 0 ? "" : i == SV_PATH_PAYS - 1 ? " and " : ", ", SV_PATH_AT[i]);
  if (n < cap) n += (size_t)snprintf(out + n, cap - n, " pay ");
  for (int i = 0; i < SV_PATH_PAYS && n < cap; i++) n += (size_t)snprintf(out + n, cap - n, "%s%d", i == 0 ? "" : i == SV_PATH_PAYS - 1 ? " and " : ", ", SV_PATH_POWER[i]);
  if (n < cap) snprintf(out + n, cap - n, " power");
}
