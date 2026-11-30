/* Ashlar rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_pieces.h"

int as_battle_points(int age) { return age == 1 ? 1 : age == 2 ? 3 : 5; }

void as_setup(as_state *s, int players) {
  if (players < AS_MIN_P || players > AS_MAX_P) CW_FATAL("ashlar: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->people = (int8_t)players;
  s->neutral = -1;
  if (players == 2) players = 3, s->neutral = 2; /* the neutral city is the third */
  s->players = (int8_t)players;
  s->phase = AS_PH_CIV;
  s->age = 0;
  s->slot = -1;
  s->last_seat = -1;
  for (int p = 0; p < players; p++) s->p[p].civ = -1, s->p[p].coins = 3;
}

int as_turn(const as_state *s) {
  switch (s->phase) {
  case AS_PH_CIV:
  case AS_PH_GUILD:
  case AS_PH_DEAL: return BK_CHANCE;
  case AS_PH_PICK:
  case AS_PH_ACT: return as_decider(s);
  default: return -1;
  }
}

int as_decider(const as_state *s) { return as_neutral_turn(s) ? s->first : s->cur; }

int as_round_seat(const as_state *s, int k) {
  if (s->neutral < 0) return (s->first + k) % s->players;
  return k == 0 ? s->first : k == 1 ? s->neutral : 1 - s->first; /* the holder, the holder's pick for the neutral city, the other */
}

unsigned as_acts(const as_state *s, int slot) {
  int p = s->cur, card = as_type(s->p[as_decider(s)].hand[slot]);
  bool fr;
  unsigned a = 0;
  if (as_can_build(s, p, card, NULL, &fr)) a |= 1u << AS_MV_BUILD;
  if (as_neutral_turn(s) && fr) return a; /* the neutral city builds what a chain makes free */
  if (as_can_stage(s, p, NULL)) a |= 1u << AS_MV_STAGE;
  if (!as_neutral_turn(s) || !a) a |= 1u << AS_MV_SELL; /* it sells only what it can do nothing else with */
  return a;
}

bool as_has(const as_state *s, int p, int card) {
  for (int i = 0; i < s->p[p].city_n; i++)
    if (as_type(s->p[p].city[i]) == card) return true;
  return false;
}

bool as_chain_free(const as_state *s, int p, int card) {
  const as_card *c = &AS_CARDS[card];
  for (int k = 0; k < 2; k++)
    if (c->from[k] && as_has(s, p, c->from[k])) return true;
  return false;
}

static int power_of(const as_state *s, int p, int power) {
  const as_player *pl = &s->p[p];
  if (pl->civ < 0) return 0;
  int n = 0;
  for (int k = 0; k < pl->stages; k++) n += AS_CIV[pl->civ].stage[k].power == power;
  return n;
}

void as_production(const as_state *s, int p, int fixed[AS_RES], int *choices, uint8_t masks[AS_CITY + 4], bool trade_only) {
  const as_player *pl = &s->p[p];
  memset(fixed, 0, sizeof(int) * AS_RES);
  int nc = 0;
  if (pl->civ >= 0) fixed[AS_CIV[pl->civ].base]++;
  for (int i = 0; i < pl->city_n; i++) {
    int c = as_type(pl->city[i]);
    const as_parsed *pc = as_card_parsed(c);
    if (!pc->prod_mask) continue;
    int kind = AS_CARDS[c].kind;
    if (trade_only && kind != AS_K_RAW && kind != AS_K_CRAFT) continue;
    if ((pc->prod_mask & (pc->prod_mask - 1)) == 0) {
      for (int r = 0; r < AS_RES; r++)
        if (pc->prod_mask & (1u << r)) fixed[r] += pc->prod_n;
    } else masks[nc++] = pc->prod_mask;
  }
  if (!trade_only && power_of(s, p, AS_P_ANY_RAW)) masks[nc++] = AS_RAW_MASK;
  *choices = nc;
}

static unsigned trade_flags(const as_state *s, int p) {
  unsigned f = 0;
  const as_player *pl = &s->p[p];
  for (int i = 0; i < pl->city_n; i++) f |= AS_CARDS[as_type(pl->city[i])].trade;
  if (power_of(s, p, AS_P_TRADE_RAW)) f |= AS_TR_RAW_L | AS_TR_RAW_R;
  if (power_of(s, p, AS_P_TRADE_CRAFT)) f |= AS_TR_CRAFT;
  return f;
}

/* ── paying: the cheapest assignment of the goods still needed to producers ── */
typedef struct pgroup { uint8_t mask, count, price, side; } pgroup; /* side 0 own, 1 left, 2 right */
typedef struct psearch {
  pgroup g[48];
  int ng;
  uint8_t unit[16];
  int nu;
  int best, best_l, best_r, best_nb;
  int used_l, used_r, used_nb;
  uint8_t last_g[16];
} psearch;

static void pdfs(psearch *ps, int i, int cost) {
  if (cost >= ps->best) return;
  if (i == ps->nu) {
    ps->best = cost, ps->best_l = ps->used_l, ps->best_r = ps->used_r, ps->best_nb = ps->used_nb;
    return;
  }
  int r = ps->unit[i];
  int g0 = i > 0 && ps->unit[i - 1] == r ? ps->last_g[i - 1] : 0; /* equal units take groups in order: no permutations */
  for (int k = g0; k < ps->ng; k++) {
    pgroup *g = &ps->g[k];
    if (!g->count || !(g->mask & (1u << r))) continue;
    g->count--;
    ps->last_g[i] = (uint8_t)k;
    if (g->side == 1) ps->used_l += g->price;
    if (g->side == 2) ps->used_r += g->price;
    ps->used_nb += g->side != 0;
    pdfs(ps, i + 1, cost + g->price);
    ps->used_nb -= g->side != 0;
    if (g->side == 1) ps->used_l -= g->price;
    if (g->side == 2) ps->used_r -= g->price;
    g->count++;
  }
}

static void add_group(psearch *ps, uint8_t mask, int count, int price, int side) {
  if (count <= 0) return;
  for (int k = 0; k < ps->ng; k++)
    if (ps->g[k].mask == mask && ps->g[k].price == price && ps->g[k].side == side) { ps->g[k].count = (uint8_t)(ps->g[k].count + count); return; }
  if (ps->ng >= 48) CW_FATAL("ashlar: too many producer groups");
  ps->g[ps->ng++] = (pgroup){ mask, (uint8_t)count, (uint8_t)price, (uint8_t)side };
}

as_pay as_price(const as_state *s, int p, const uint8_t cost[AS_RES], int coin_cost) {
  as_pay pay = { .coins = (int8_t)coin_cost };
  int fixed[AS_RES], nc;
  uint8_t masks[AS_CITY + 4];
  as_production(s, p, fixed, &nc, masks, false);
  psearch ps;
  ps.nu = 0, ps.ng = 0;
  for (int r = 0; r < AS_RES; r++) {
    int need = cost[r] - fixed[r];
    for (int k = 0; k < need; k++) {
      if (ps.nu >= 16) CW_FATAL("ashlar: a cost too large");
      ps.unit[ps.nu++] = (uint8_t)r;
    }
  }
  if (ps.nu == 0) {
    pay.ok = s->p[p].coins >= coin_cost;
    return pay;
  }
  unsigned tf = trade_flags(s, p);
  for (int i = 0; i < nc; i++) add_group(&ps, masks[i], 1, 0, 0);
  for (int side = 1; side <= 2; side++) {
    int q = side == 1 ? as_left(s, p) : as_right(s, p);
    int qf[AS_RES], qn;
    uint8_t qm[AS_CITY + 4];
    as_production(s, q, qf, &qn, qm, true);
    int raw_price = (tf & (side == 1 ? AS_TR_RAW_L : AS_TR_RAW_R)) ? 1 : 2, craft_price = (tf & AS_TR_CRAFT) ? 1 : 2;
    for (int r = 0; r < AS_RES; r++) add_group(&ps, (uint8_t)(1u << r), qf[r], r < 4 ? raw_price : craft_price, side);
    for (int i = 0; i < qn; i++) add_group(&ps, qm[i], 1, (qm[i] & AS_RAW_MASK) ? raw_price : craft_price, side);
  }
  /* own choices first, then the cheaper sellers, the left before the right (a fixed order: ties keep the first) */
  for (int a = 1; a < ps.ng; a++)
    for (int b = a; b > 0; b--) {
      pgroup x = ps.g[b - 1], y = ps.g[b];
      bool swap = y.price < x.price || (y.price == x.price && y.side < x.side);
      if (!swap) break;
      ps.g[b - 1] = y, ps.g[b] = x;
    }
  ps.best = 1 << 20, ps.used_l = ps.used_r = ps.used_nb = 0, ps.best_nb = 0;
  memset(ps.last_g, 0, sizeof ps.last_g);
  pdfs(&ps, 0, 0);
  if (ps.best >= 1 << 20) return pay;
  pay.to_l = (int8_t)ps.best_l, pay.to_r = (int8_t)ps.best_r;
  pay.bought = (int8_t)ps.best_nb;
  pay.ok = s->p[p].coins >= coin_cost + ps.best;
  return pay;
}

bool as_can_build(const as_state *s, int p, int card, as_pay *pay, bool *free_chain) {
  as_pay none = { 0 };
  if (pay) *pay = none;
  if (free_chain) *free_chain = false;
  if (as_has(s, p, card)) return false;
  if (s->p[p].city_n >= AS_CITY) return false;
  if (as_chain_free(s, p, card)) {
    if (free_chain) *free_chain = true;
    if (pay) pay->ok = true;
    return true;
  }
  const as_parsed *pc = as_card_parsed(card);
  as_pay pp = as_price(s, p, pc->cost, pc->coin_cost);
  if (pay) *pay = pp;
  return pp.ok;
}

bool as_can_stage(const as_state *s, int p, as_pay *pay) {
  as_pay none = { 0 };
  if (pay) *pay = none;
  const as_player *pl = &s->p[p];
  if (pl->civ < 0 || pl->stages >= 3) return false;
  uint8_t cost[AS_RES], cc;
  as_parse_cost(AS_CIV[pl->civ].stage[pl->stages].cost, cost, &cc);
  as_pay pp = as_price(s, p, cost, cc);
  if (pay) *pay = pp;
  return pp.ok;
}

int as_shields(const as_state *s, int p) {
  const as_player *pl = &s->p[p];
  int n = 0;
  for (int i = 0; i < pl->city_n; i++) n += AS_CARDS[as_type(pl->city[i])].shields;
  if (pl->civ >= 0)
    for (int k = 0; k < pl->stages; k++) n += AS_CIV[pl->civ].stage[k].shields;
  return n;
}

static int count_one(const as_state *s, int q, unsigned what) {
  const as_player *pl = &s->p[q];
  int n = 0;
  for (int i = 0; i < pl->city_n; i++)
    if (what & AS_W_KIND(AS_CARDS[as_type(pl->city[i])].kind)) n++;
  if (what & AS_W_STAGES) n += pl->stages;
  if (what & AS_W_DEFEATS) n += pl->defeats;
  return n;
}

int as_count(const as_state *s, int p, unsigned what, int scope) {
  int n = 0;
  if (scope & AS_SCOPE_SELF) n += count_one(s, p, what);
  if (scope & AS_SCOPE_NEIGH) n += count_one(s, as_left(s, p), what) + count_one(s, as_right(s, p), what);
  return n;
}

int as_sym_count(const as_state *s, int p, int sym) {
  const as_player *pl = &s->p[p];
  int n = 0;
  for (int i = 0; i < pl->city_n; i++) n += AS_CARDS[as_type(pl->city[i])].sym == sym + 1;
  return n;
}
int as_sym_wild(const as_state *s, int p) {
  const as_player *pl = &s->p[p];
  int n = power_of(s, p, AS_P_SYM_WILD);
  for (int i = 0; i < pl->city_n; i++) n += AS_CARDS[as_type(pl->city[i])].sym_wild;
  return n;
}
static int sci_value(int a, int b, int c) {
  int m = a < b ? a : b;
  if (c < m) m = c;
  return a * a + b * b + c * c + 7 * m;
}
static int sci_best(int c[3], int wild) {
  if (wild == 0) return sci_value(c[0], c[1], c[2]);
  int best = 0;
  for (int k = 0; k < 3; k++) {
    c[k]++;
    int v = sci_best(c, wild - 1);
    c[k]--;
    if (v > best) best = v;
  }
  return best;
}
int as_science(const as_state *s, int p) {
  int c[3] = { as_sym_count(s, p, 0), as_sym_count(s, p, 1), as_sym_count(s, p, 2) };
  return sci_best(c, as_sym_wild(s, p));
}

as_breakdown as_score(const as_state *s, int p) {
  as_breakdown b = { 0 };
  const as_player *pl = &s->p[p];
  b.military = pl->mil_vp - pl->defeats;
  b.treasury = pl->coins / 3;
  if (pl->civ >= 0)
    for (int k = 0; k < pl->stages; k++) b.wonder += AS_CIV[pl->civ].stage[k].vp;
  for (int i = 0; i < pl->city_n; i++) {
    const as_card *c = &AS_CARDS[as_type(pl->city[i])];
    if (c->kind == AS_K_CIVIC) b.civic += c->vp;
    int per = c->per_vp ? c->per_vp * as_count(s, p, c->per_what, c->per_scope) : 0;
    if (c->kind == AS_K_TRADE) b.trade += per;
    if (c->kind == AS_K_GUILD) b.guild += per;
  }
  b.science = as_science(s, p);
  b.total = b.military + b.treasury + b.wonder + b.civic + b.trade + b.guild + b.science;
  return b;
}

void as_standing(const as_state *s, int8_t order[AS_MAX_P]) {
  int n = s->players, tot[AS_MAX_P];
  for (int i = 0; i < n; i++) order[i] = (int8_t)i, tot[i] = as_score(s, i).total;
  for (int a = 1; a < n; a++)
    for (int b = a; b > 0; b--) {
      int x = order[b - 1], y = order[b];
      bool better = tot[y] > tot[x] || (tot[y] == tot[x] && s->p[y].coins > s->p[x].coins);
      if (!better) break;
      order[b - 1] = (int8_t)y, order[b] = (int8_t)x;
    }
}

int as_winner(const as_state *s) {
  if (s->phase != AS_PH_OVER) return -1;
  int8_t o[AS_MAX_P];
  as_standing(s, o);
  for (int k = 0; k < s->players; k++)
    if (o[k] != s->neutral) return o[k]; /* the neutral city cannot win */
  return -1;
}

int as_build_coins(const as_state *s, int p, int card) {
  const as_card *c = &AS_CARDS[card];
  return c->coins + (c->per_coin ? c->per_coin * as_count(s, p, c->per_what, c->per_scope) : 0);
}

/* ── the flow ── */
static void start_age(as_state *s, int age) {
  s->age = (int8_t)age;
  s->pool_n = 0;
  for (int i = 0; i < AS_DECK_N; i++)
    if (AS_DECK[i].age == age && AS_DECK[i].minp <= s->players) {
      if (s->pool_n >= AS_POOL) CW_FATAL("ashlar: the age %d deck overflows", age);
      s->pool[s->pool_n++] = (uint8_t)i;
    }
  s->deal_i = 0;
  s->guilds_drawn = 0;
  if (s->neutral >= 0) s->first = (int8_t)(age == 2 ? 1 : 0); /* the marker starts each age with the other player */
  s->phase = age == 3 ? AS_PH_GUILD : AS_PH_DEAL;
}

static void battles(as_state *s) {
  int a = s->age;
  int sh[AS_MAX_P];
  for (int p = 0; p < s->players; p++) sh[p] = as_shields(s, p);
  for (int p = 0; p < s->players; p++) {
    as_player *pl = &s->p[p];
    for (int side = 0; side < 2; side++) {
      int q = side == 0 ? as_left(s, p) : as_right(s, p);
      int r = sh[p] > sh[q] ? as_battle_points(a) : sh[p] < sh[q] ? -1 : 0;
      pl->battle[a - 1][side] = (int8_t)r;
      if (r > 0) pl->mil_vp = (int8_t)(pl->mil_vp + r);
      if (r < 0) pl->defeats++;
    }
  }
}

static void to_discard(as_state *s, uint8_t card) {
  if (s->discard_n >= AS_DISCARD) CW_FATAL("ashlar: the discard pile overflows");
  s->discard[s->discard_n++] = card;
}

/* a round begins: the neutral city's marker holder takes the top card of its pile */
static void start_round(as_state *s) {
  s->order_i = 0;
  s->cur = (int8_t)as_round_seat(s, 0);
  s->phase = AS_PH_PICK;
  if (s->neutral < 0) return;
  as_player *pile = &s->p[s->neutral], *h = &s->p[s->first];
  if (pile->hand_n < 1 || h->hand_n >= AS_HAND_CAP) CW_FATAL("ashlar: the neutral city's pile is empty at a round's start");
  h->hand[h->hand_n++] = pile->hand[0];
  for (int i = 0; i + 1 < pile->hand_n; i++) pile->hand[i] = pile->hand[i + 1];
  pile->hand[--pile->hand_n] = 0;
}

static void next_seat(as_state *s) {
  s->order_i++;
  s->slot = -1;
  if (s->order_i < s->players) {
    s->cur = (int8_t)as_round_seat(s, s->order_i);
    s->phase = AS_PH_PICK;
    return;
  }
  s->first = (int8_t)(s->neutral >= 0 ? 1 - s->first : (s->first + 1) % s->players);
  s->order_i = 0;
  s->pick++;
  if (s->p[0].hand_n <= 1) { /* the age ends: the last cards are discarded, then the battles */
    for (int p = 0; p < s->players; p++) {
      for (int i = 0; i < s->p[p].hand_n; i++) to_discard(s, s->p[p].hand[i]);
      s->p[p].hand_n = 0;
    }
    battles(s);
    if (s->age >= AS_AGES) { s->phase = AS_PH_OVER; return; }
    s->pick = 0;
    start_age(s, s->age + 1);
    return;
  }
  /* the hands pass: to the left in ages I and III, to the right in age II (two players swap; the pile stays) */
  uint8_t h[AS_MAX_P][AS_HAND_CAP];
  int8_t hn[AS_MAX_P];
  for (int p = 0; p < s->players; p++) memcpy(h[p], s->p[p].hand, AS_HAND_CAP), hn[p] = s->p[p].hand_n;
  for (int p = 0; p < s->players; p++) {
    if (p == s->neutral) continue;
    int to = s->neutral >= 0 ? 1 - p : s->age == 2 ? as_right(s, p) : as_left(s, p);
    memcpy(s->p[to].hand, h[p], AS_HAND_CAP);
    s->p[to].hand_n = hn[p];
  }
  start_round(s);
}

static void take_from_hand(as_player *pl, int slot) {
  for (int i = slot; i + 1 < pl->hand_n; i++) pl->hand[i] = pl->hand[i + 1];
  pl->hand_n--;
  pl->hand[pl->hand_n] = 0;
}

static void pay_out(as_state *s, int p, const as_pay *pay) {
  s->p[p].coins = (int16_t)(s->p[p].coins - pay->to_l - pay->to_r - pay->coins);
  s->p[as_left(s, p)].coins = (int16_t)(s->p[as_left(s, p)].coins + pay->to_l);
  s->p[as_right(s, p)].coins = (int16_t)(s->p[as_right(s, p)].coins + pay->to_r);
  s->last_pay_l = pay->to_l, s->last_pay_r = pay->to_r;
}

static void apply(void *st, bk_move m, void *u) {
  (void)u;
  as_state *s = st;
  int k = as_mv_kind(m), a = as_mv_a(m);
  switch (s->phase) {
  case AS_PH_CIV:
    if (k != AS_MV_CIV) CW_FATAL("ashlar: move %d while dealing city-states", k);
    s->p[s->civ_i].civ = (int8_t)a;
    if (++s->civ_i >= s->players) start_age(s, 1);
    return;
  case AS_PH_GUILD:
    if (k != AS_MV_GUILD) CW_FATAL("ashlar: move %d while drawing societies", k);
    if (s->pool_n >= AS_POOL) CW_FATAL("ashlar: the age III deck overflows");
    s->pool[s->pool_n++] = (uint8_t)a;
    if (++s->guilds_drawn >= s->players + 2) s->phase = AS_PH_DEAL;
    return;
  case AS_PH_DEAL: {
    if (k != AS_MV_DEAL) CW_FATAL("ashlar: move %d while dealing", k);
    int at = -1;
    for (int i = 0; i < s->pool_n && at < 0; i++)
      if (s->pool[i] == a) at = i;
    if (at < 0) CW_FATAL("ashlar: card %d dealt is not in the deck", a);
    s->pool[at] = s->pool[--s->pool_n];
    s->pool[s->pool_n] = 0;
    as_player *pl = &s->p[s->deal_i / AS_HAND];
    pl->hand[pl->hand_n++] = (uint8_t)a;
    if (++s->deal_i >= AS_HAND * s->players) start_round(s);
    return;
  }
  case AS_PH_PICK:
    if (k != AS_MV_PICK || a >= s->p[as_decider(s)].hand_n) CW_FATAL("ashlar: a pick that is not a hand slot");
    s->slot = (int8_t)a;
    s->phase = AS_PH_ACT;
    return;
  case AS_PH_ACT: {
    int p = s->cur;
    as_player *pl = &s->p[p], *hp = &s->p[as_decider(s)]; /* the city acting, the hand the card comes from */
    int inst = hp->hand[s->slot], card = as_type(inst);
    if (!(as_acts(s, s->slot) >> k & 1)) CW_FATAL("ashlar: act %d is not legal here", k);
    s->last_seat = (int8_t)p, s->last_kind = (int8_t)k, s->last_card = (int8_t)card, s->last_inst = (uint8_t)inst;
    s->last_free = 0, s->last_pay_l = s->last_pay_r = 0, s->last_gain = 0, s->last_stage = -1;
    if (k == AS_MV_BUILD) {
      as_pay pay;
      bool fr;
      if (!as_can_build(s, p, card, &pay, &fr)) CW_FATAL("ashlar: building %s is not legal", AS_CARDS[card].name);
      if (!fr) pay_out(s, p, &pay);
      s->last_free = fr;
      take_from_hand(hp, s->slot);
      pl->city[pl->city_n++] = (uint8_t)inst;
      int g = as_build_coins(s, p, card);
      pl->coins = (int16_t)(pl->coins + g);
      s->last_gain = (int8_t)g;
    } else if (k == AS_MV_STAGE) {
      as_pay pay;
      if (!as_can_stage(s, p, &pay)) CW_FATAL("ashlar: raising a stage is not legal");
      pay_out(s, p, &pay);
      take_from_hand(hp, s->slot);
      pl->stage_card[pl->stages] = (uint8_t)inst;
      const as_stage *sg = &AS_CIV[pl->civ].stage[pl->stages];
      s->last_stage = pl->stages;
      pl->stages++;
      pl->coins = (int16_t)(pl->coins + sg->coins);
      s->last_gain = (int8_t)sg->coins;
    } else if (k == AS_MV_SELL) {
      take_from_hand(hp, s->slot);
      to_discard(s, (uint8_t)inst);
      pl->coins = (int16_t)(pl->coins + 3);
      s->last_gain = 3;
    } else CW_FATAL("ashlar: move %d after a pick", k);
    s->decisions++;
    next_seat(s);
    return;
  }
  default: CW_FATAL("ashlar: a move in phase %d", s->phase);
  }
}

static int turn_cb(const void *st, void *u) { (void)u; return as_turn(st); }
static bool terminal(const void *st, void *u) { (void)u; return ((const as_state *)st)->phase == AS_PH_OVER; }

static int moves(const void *st, bk_move *out, int cap, void *u) {
  (void)u, (void)cap;
  const as_state *s = st;
  int n = 0;
  if (s->phase == AS_PH_PICK) {
    for (int i = 0; i < s->p[as_decider(s)].hand_n; i++) out[n++] = as_mv(AS_MV_PICK, i);
  } else if (s->phase == AS_PH_ACT) {
    unsigned a = as_acts(s, s->slot);
    for (int k = AS_MV_BUILD; k <= AS_MV_SELL; k++)
      if (a >> k & 1) out[n++] = as_mv(k, 0);
  }
  return n;
}

static bk_move deal_code(uint16_t c) { return as_mv(AS_MV_DEAL, c); }

static int outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u;
  const as_state *s = st;
  int n = 0;
  if (s->phase == AS_PH_CIV) {
    for (int c = 0; c < AS_CIVS; c++) {
      bool taken = false;
      for (int p = 0; p < s->civ_i; p++) taken |= s->p[p].civ == c;
      if (!taken && n < cap) out[n] = as_mv(AS_MV_CIV, c), w[n++] = 1;
    }
  } else if (s->phase == AS_PH_GUILD) {
    for (int g = AS_DECK_N; g < AS_DECK_N + AS_GUILDS; g++) {
      bool in = false;
      for (int i = 0; i < s->pool_n; i++) in |= s->pool[i] == g;
      if (!in && n < cap) out[n] = as_mv(AS_MV_GUILD, g), w[n++] = 1;
    }
  } else if (s->phase == AS_PH_DEAL) {
    uint16_t pool[AS_POOL];
    for (int i = 0; i < s->pool_n; i++) pool[i] = s->pool[i];
    n = bk_deck_outcomes(pool, s->pool_n, out, w, cap, deal_code);
  }
  return n;
}

/* ── values ── */
static float rest_of_game(const as_state *s) {
  float w = (float)(AS_AGES - s->age) + (float)(6 - s->pick) / 6.0f;
  return w < 0 ? 0 : w;
}

static int goods_known(const as_state *s, int p) {
  int fixed[AS_RES], nc;
  uint8_t masks[AS_CITY + 4];
  as_production(s, p, fixed, &nc, masks, false);
  unsigned have = 0;
  for (int r = 0; r < AS_RES; r++)
    if (fixed[r]) have |= 1u << r;
  for (int i = 0; i < nc; i++) have |= masks[i];
  int n = 0;
  for (int r = 0; r < AS_RES; r++) n += (have >> r) & 1;
  int extra = 0;
  for (int r = 0; r < AS_RES; r++)
    if (fixed[r] > 1) extra += fixed[r] - 1;
  return n * 2 + (extra > 4 ? 4 : extra);
}

static float seat_value(const as_state *s, int p) {
  float v = (float)as_score(s, p).total;
  if (s->phase == AS_PH_OVER) return v;
  float w = rest_of_game(s);
  v += 0.22f * (float)goods_known(s, p) * w;
  unsigned tf = trade_flags(s, p);
  v += 0.25f * (float)(((tf & 1) != 0) + ((tf & 2) != 0) + ((tf & 4) != 0)) * w;
  /* this age's battles, as they stand */
  int me = as_shields(s, p);
  for (int side = 0; side < 2; side++) {
    int q = side ? as_right(s, p) : as_left(s, p), them = as_shields(s, q);
    if (me > them) v += 0.75f * (float)as_battle_points(s->age > 0 ? s->age : 1);
    else if (me < them) v -= 0.75f;
  }
  /* coins left over (beyond a point per three) still buy goods */
  v += 0.12f * (float)(s->p[p].coins % 3) + (s->p[p].coins > 12 ? 0 : 0.08f * (float)s->p[p].coins) * (w > 1 ? 1.0f : w);
  return v;
}

static void evaluate(const void *st, float *score, void *u) {
  (void)u;
  const as_state *s = st;
  if (s->phase == AS_PH_OVER) {
    int w = as_winner(s);
    for (int i = 0; i < s->people; i++) score[i] = (i == w ? BK_WIN : BK_LOSS) - (float)s->decisions + (float)as_score(s, i).total;
    return;
  }
  for (int i = 0; i < s->people; i++) score[i] = seat_value(s, i);
}

static bool chain_source(int card) {
  for (int c = 1; c < AS_CARD_TYPES; c++)
    if (AS_CARDS[c].from[0] == card || AS_CARDS[c].from[1] == card) return true;
  return false;
}

static float build_value(const as_state *s, int p, int card) {
  as_pay pay;
  bool fr;
  if (!as_can_build(s, p, card, &pay, &fr)) return -1e9f;
  const as_card *c = &AS_CARDS[card];
  const as_parsed *pc = as_card_parsed(card);
  float w = rest_of_game(s), v = 0;
  switch (c->kind) {
  case AS_K_RAW:
  case AS_K_CRAFT:
  case AS_K_TRADE: {
    if (pc->prod_mask) {
      int fixed[AS_RES], nc;
      uint8_t masks[AS_CITY + 4];
      as_production(s, p, fixed, &nc, masks, false);
      unsigned have = 0;
      for (int r = 0; r < AS_RES; r++)
        if (fixed[r]) have |= 1u << r;
      bool fresh = (pc->prod_mask & ~have) != 0;
      v += (fresh ? 1.1f : 0.45f) * (float)pc->prod_n * w * (c->kind == AS_K_TRADE ? 0.8f : 1.0f);
    }
    if (c->trade) v += 0.55f * w;
    v += (float)as_build_coins(s, p, card) / 3.0f;
    if (c->per_vp) v += (float)(c->per_vp * as_count(s, p, c->per_what, c->per_scope));
    break;
  }
  case AS_K_CIVIC: v += (float)c->vp; break;
  case AS_K_MIL: {
    int me = as_shields(s, p), add = c->shields;
    for (int side = 0; side < 2; side++) {
      int q = side ? as_right(s, p) : as_left(s, p), them = as_shields(s, q);
      int before = me > them ? 1 : me < them ? -1 : 0, after = me + add > them ? 1 : me + add < them ? -1 : 0;
      v += (float)(after - before) * (0.5f * (float)as_battle_points(s->age) + 0.5f);
    }
    v += 0.3f * (float)add;
    break;
  }
  case AS_K_SCI: {
    int before = as_science(s, p);
    as_state t = *s;
    t.p[p].city[t.p[p].city_n++] = (uint8_t)as_inst_of(card);
    v += (float)(as_science(&t, p) - before) + 0.6f * w;
    break;
  }
  case AS_K_GUILD: {
    if (c->per_vp) v += (float)(c->per_vp * as_count(s, p, c->per_what, c->per_scope)) + 0.5f;
    if (c->sym_wild) {
      int before = as_science(s, p);
      as_state t = *s;
      t.p[p].city[t.p[p].city_n++] = (uint8_t)as_inst_of(card);
      v += (float)(as_science(&t, p) - before);
    }
    break;
  }
  default: break;
  }
  if (chain_source(card) && s->age < 3) v += 0.7f;
  if (fr) v += 0.6f;
  else v -= (float)(pay.to_l + pay.to_r + pay.coins) / 3.0f;
  return v;
}

static float stage_value(const as_state *s, int p) {
  as_pay pay;
  if (!as_can_stage(s, p, &pay)) return -1e9f;
  const as_player *pl = &s->p[p];
  const as_stage *sg = &AS_CIV[pl->civ].stage[pl->stages];
  float w = rest_of_game(s);
  float v = (float)sg->vp + (float)sg->coins / 3.0f + (float)sg->shields * (0.5f * (float)as_battle_points(s->age) + 0.5f) + 0.4f;
  if (sg->power == AS_P_ANY_RAW) v += 1.3f * w;
  if (sg->power == AS_P_TRADE_RAW || sg->power == AS_P_TRADE_CRAFT) v += 0.8f * w;
  if (sg->power == AS_P_SYM_WILD) v += 3.0f;
  v -= (float)(pay.to_l + pay.to_r + pay.coins) / 3.0f;
  return v;
}

static float act_value(const as_state *s, int p, int card, int kind) {
  if (kind == AS_MV_BUILD) return build_value(s, p, card);
  if (kind == AS_MV_STAGE) return stage_value(s, p);
  return 0.9f;
}

static float best_act(const as_state *s, int p, int card) {
  float v = act_value(s, p, card, AS_MV_SELL);
  float b = act_value(s, p, card, AS_MV_BUILD), st = act_value(s, p, card, AS_MV_STAGE);
  if (b > v) v = b;
  if (st > v) v = st;
  return v;
}

float as_move_value(const as_state *s, bk_move m) {
  int k = as_mv_kind(m), a = as_mv_a(m), p = s->cur, d = as_decider(s);
  if (s->phase == AS_PH_PICK && k == AS_MV_PICK) {
    int card = as_type(s->p[d].hand[a]);
    /* for the neutral city: the card the other player would want most (what stays in this hand passes to them) */
    if (as_neutral_turn(s)) return best_act(s, 1 - d, card) - 0.25f * best_act(s, p, card);
    return best_act(s, p, card);
  }
  if (s->phase == AS_PH_ACT) return act_value(s, p, as_type(s->p[d].hand[s->slot]), k);
  return 0;
}

static float priority(const void *st, bk_move m, void *u) { (void)u; return as_move_value(st, m); }

static bk_move playout(const void *st, const bk_move *mv, int n, cw_rng *rng, void *u) {
  (void)u;
  if (cw_rng_int(rng, 0, 99) < 12) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    float v = as_move_value(st, mv[i]) + cw_rng_float(rng) * 1.2f;
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

#define AS_GAME(n) { .players = n, .state_size = sizeof(as_state), .moves = moves, .apply = apply, .turn = turn_cb, \
                     .terminal = terminal, .evaluate = evaluate, .outcomes = outcomes, .priority = priority, .playout = playout }
const bk_game AS_RULES[AS_MAX_P + 1] = { AS_GAME(2), AS_GAME(2), AS_GAME(2), AS_GAME(3), AS_GAME(4) };

void as_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->playout_depth = 16;
  o->reward_scale = 3.0f;
  if (level == 0) o->max_nodes = 3000, o->mistake = 0.4f, o->mistake_spread = 4;
  else if (level == 1) o->max_nodes = 20000, o->mistake = 0.08f;
  else o->max_nodes = 60000, o->mistake = 0;
}

void as_move_label(const as_state *s, bk_move m, char *buf, size_t cap) {
  int k = as_mv_kind(m), a = as_mv_a(m);
  switch (k) {
  case AS_MV_PICK: snprintf(buf, cap, "pick %s%s", AS_CARDS[as_type(s->p[as_decider(s)].hand[a])].name, as_neutral_turn(s) ? " for the neutral city" : ""); break;
  case AS_MV_BUILD: snprintf(buf, cap, "build"); break;
  case AS_MV_STAGE: snprintf(buf, cap, "raise a wonder stage"); break;
  case AS_MV_SELL: snprintf(buf, cap, "sell for 3 coins"); break;
  case AS_MV_CIV: snprintf(buf, cap, "city-state %s", AS_CIV[a].name); break;
  case AS_MV_GUILD: snprintf(buf, cap, "society %s", AS_CARDS[as_type(a)].name); break;
  case AS_MV_DEAL: snprintf(buf, cap, "deal %s", AS_CARDS[as_type(a)].name); break;
  default: snprintf(buf, cap, "?"); break;
  }
}
