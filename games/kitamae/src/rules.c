/* Kitamae rules (rules.h). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"

const char *const KI_GOOD_NAMES[KI_GOODS] = { "timber", "rice", "iron", "sake", "silk" };
const char *const KI_PATRON_NAMES[KI_PATRONS] = { "Coin", "Town", "Province", "Trade", "Road", "Craft" };
const char *const KI_CTYPE_NAMES[KI_CTYPES] = { "Builder", "Steward", "Merchant", "Envoy", "Broker", "Agent", "Magistrate",
                                                "Settler", "Forester", "Farmer", "Smith", "Brewer", "Weaver" };
const int KI_PRICE[KI_GOODS] = { 3, 4, 5, 6, 7 };
const int KI_BASE[KI_GOODS] = { 1, 2, 3, 4, 5 };
const int KI_SLOT_EXTRA[KI_MARKET] = { -1, KI_RICE, KI_IRON, KI_IRON, KI_SAKE, KI_SILK, KI_SILK };
const ki_rule_numbers KI_RULE = {
  .merchant_coins = { 3, 5 }, .trade_kinds = 2, .buys_broker = 2, .buys_agent = 1, .magistrate_free = 3, .magistrate_hires = 1,
  .settler_coins = 5, .steward_take = 1, .chief_take = 2, .seal_coins = { 1, 1, 2, 2, 2 }, .coin_per_point = 10, .trade_pts = 2,
  .road_pts = 2, .craft_pts = { 3, 3, 2, 2, 2 },
};
#define PROV_COINS KI_RULE.seal_coins
#define CRAFT_PTS KI_RULE.craft_pts
/* the goods each grade of town draws from (grade 0 nearest Osaka): timber, rice, iron, sake, silk */
static const int8_t POOL[4][KI_GOODS] = { { 2, 2, 1, 1, 1 }, { 2, 1, 2, 1, 1 }, { 1, 2, 1, 2, 1 }, { 1, 1, 2, 1, 2 } };

#define C(t, p, tier, a, b, c, d, e) { KI_C_##t, KI_P_##p, tier, { a, b, c, d, e } }
#define START_HAND C(MAGISTRATE, ROAD, 0, 0, 0, 0, 0, 0), C(BUILDER, TOWN, 0, 0, 0, 0, 0, 0), C(STEWARD, PROVINCE, 0, 0, 0, 0, 0, 0), \
                   C(STEWARD, PROVINCE, 0, 0, 0, 0, 0, 0), C(MERCHANT, TRADE, 0, 0, 0, 0, 0, 0), C(BROKER, COIN, 0, 0, 0, 0, 0, 0), \
                   C(ENVOY, TOWN, 0, 0, 0, 0, 0, 0)
/* costs: timber, rice, iron, sake, silk */
const ki_card_def KI_CARD[KI_NCARD] = {
  START_HAND, START_HAND, START_HAND, START_HAND,
  /* the market cost one good each (a maker two: its own and timber); decks of 8, 7, 6 and 5 cards */
  /* tier 1 */
  C(BUILDER, TOWN, 1, 0, 0, 1, 0, 0), C(STEWARD, PROVINCE, 1, 0, 0, 0, 1, 0), C(MERCHANT, TRADE, 1, 0, 0, 0, 1, 0),
  C(SETTLER, ROAD, 1, 0, 1, 0, 0, 0), C(ENVOY, PROVINCE, 1, 0, 0, 1, 0, 0), C(FORESTER, CRAFT, 1, 0, 1, 0, 0, 0),
  C(FARMER, CRAFT, 1, 1, 1, 0, 0, 0), C(SMITH, CRAFT, 1, 1, 0, 1, 0, 0),
  /* tier 2 */
  C(BUILDER, TOWN, 2, 0, 0, 1, 0, 0), C(STEWARD, PROVINCE, 2, 0, 0, 0, 1, 0), C(MERCHANT, TRADE, 2, 0, 0, 0, 1, 0),
  C(SETTLER, ROAD, 2, 0, 1, 0, 0, 0), C(AGENT, TOWN, 2, 0, 0, 0, 0, 1), C(BREWER, CRAFT, 2, 1, 0, 0, 1, 0),
  C(WEAVER, CRAFT, 2, 1, 0, 0, 0, 1),
  /* tier 3 */
  C(BUILDER, TOWN, 3, 0, 0, 1, 0, 0), C(STEWARD, PROVINCE, 3, 0, 0, 0, 1, 0), C(MERCHANT, COIN, 3, 0, 0, 0, 1, 0),
  C(SETTLER, ROAD, 3, 0, 1, 0, 0, 0), C(ENVOY, PROVINCE, 3, 0, 1, 0, 0, 0), C(AGENT, TOWN, 3, 0, 0, 0, 0, 1),
  /* tier 4 */
  C(BUILDER, TRADE, 4, 0, 0, 1, 0, 0), C(STEWARD, COIN, 4, 0, 0, 0, 1, 0), C(SETTLER, ROAD, 4, 0, 1, 0, 0, 0),
  C(ENVOY, TRADE, 4, 0, 0, 1, 0, 0), C(AGENT, TOWN, 4, 0, 0, 0, 0, 1),
};
#undef C

/* ── the board, worked out once ───────────────────────────────────── */
static struct {
  bool ready;
  int8_t links_of[KI_NTOWN][12];
  int8_t nlinks[KI_NTOWN];
  int8_t grade[KI_NTOWN];
  int8_t prov_towns[KI_NPROV][4];
  int8_t prov_n[KI_NPROV];
} B;
static void board_init(void) {
  if (B.ready) return;
  for (int l = 0; l < KI_NLINK; l++)
    for (int e = 0; e < 2; e++) {
      int t = e ? KI_LINKS[l].b : KI_LINKS[l].a;
      if (B.nlinks[t] >= 12) CW_FATAL("kitamae: town %d has too many links", t);
      B.links_of[t][B.nlinks[t]++] = (int8_t)l;
    }
  /* grades: the towns by distance from the capital, a quarter each */
  int order[KI_NTOWN], n = 0;
  for (int t = 1; t < KI_NTOWN; t++) order[n++] = t;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0; j--) {
      float dj = hypotf(KI_TOWNS[order[j]].x - KI_TOWNS[0].x, KI_TOWNS[order[j]].z - KI_TOWNS[0].z);
      float dk = hypotf(KI_TOWNS[order[j - 1]].x - KI_TOWNS[0].x, KI_TOWNS[order[j - 1]].z - KI_TOWNS[0].z);
      if (dj < dk) { int x = order[j]; order[j] = order[j - 1]; order[j - 1] = x; } else break;
    }
  B.grade[0] = -1;
  for (int i = 0; i < n; i++) B.grade[order[i]] = (int8_t)(i * 4 / n);
  for (int t = 1; t < KI_NTOWN; t++) {
    int p = KI_TOWNS[t].prov;
    if (p < 0 || p >= KI_NPROV || B.prov_n[p] >= 4) CW_FATAL("kitamae: town %d has a bad province", t);
    B.prov_towns[p][B.prov_n[p]++] = (int8_t)t;
  }
  B.ready = true;
}
int ki_town_prov(int t) { return KI_TOWNS[t].prov; }
int ki_links_of(int t, int *out) {
  board_init();
  for (int i = 0; i < B.nlinks[t]; i++) out[i] = B.links_of[t][i];
  return B.nlinks[t];
}
bool ki_town_has_kind(int t, int sea) {
  board_init();
  for (int i = 0; i < B.nlinks[t]; i++)
    if (KI_LINKS[B.links_of[t][i]].sea == sea) return true;
  return false;
}
int ki_town_grade(int t) { board_init(); return B.grade[t]; }

/* ── players ───────────────────────────────────────────────────────── */
static int goods_total(const ki_player *p) {
  int n = 0;
  for (int g = 0; g < KI_GOODS; g++) n += p->goods[g];
  return n;
}
static int in_store(const ki_player *p) {
  int n = 0;
  for (int i = 0; i < KI_TRAVELLERS; i++) n += p->loc[i] == KI_LOC_STORE;
  return n;
}
int ki_store_used(const ki_state *s, int seat) { return goods_total(&s->p[seat]) + in_store(&s->p[seat]); }
int ki_store_room(const ki_state *s, int seat) { return KI_STORE - ki_store_used(s, seat); }
int ki_on_board(const ki_state *s, int seat) { return KI_TRAVELLERS - in_store(&s->p[seat]); }
int ki_traveller_on(const ki_state *s, int link) {
  for (int q = 0; q < s->players; q++)
    for (int i = 0; i < KI_TRAVELLERS; i++)
      if (s->p[q].loc[i] == link) return q * KI_TRAVELLERS + i;
  return -1;
}
int ki_link_owner(const ki_state *s, int link) { int k = ki_traveller_on(s, link); return k < 0 ? -1 : k / KI_TRAVELLERS; }
bool ki_has_house(const ki_state *s, int town, int seat) { return (s->house[town] >> seat) & 1; }
int ki_houses_in(const ki_state *s, int town) {
  int n = 0;
  for (int q = 0; q < s->players; q++) n += ki_has_house(s, town, q);
  return n;
}
static void add_good(ki_state *s, int seat, int g, int n) {
  for (int i = 0; i < n; i++)
    if (ki_store_room(s, seat) > 0) s->p[seat].goods[g]++;
}
int ki_build_cost(const ki_state *s, int town, int goods[KI_GOODS]) {
  int g = s->good[town];
  memset(goods, 0, sizeof(int) * KI_GOODS);
  goods[KI_TIMBER]++;
  goods[g == KI_TIMBER ? KI_RICE : g]++;
  return KI_BASE[g] * (1 + ki_houses_in(s, town));
}
int ki_card_cost(const ki_state *s, int slot, bool surcharge, int goods[KI_GOODS]) {
  int c = s->market[slot];
  for (int g = 0; g < KI_GOODS; g++) goods[g] = c >= 0 ? KI_CARD[c].cost[g] : 0;
  if (surcharge && KI_SLOT_EXTRA[slot] >= 0) goods[KI_SLOT_EXTRA[slot]]++;
  return 0;
}
static bool has_goods(const ki_player *p, const int goods[KI_GOODS]) {
  for (int g = 0; g < KI_GOODS; g++)
    if (p->goods[g] < goods[g]) return false;
  return true;
}
static void pay_goods(ki_player *p, const int goods[KI_GOODS]) {
  for (int g = 0; g < KI_GOODS; g++) p->goods[g] = (int8_t)(p->goods[g] - goods[g]);
}
int ki_hand(const ki_state *s, int seat, int8_t *out) {
  int n = 0;
  for (int c = 0; c < KI_NCARD; c++)
    if (s->where[c] == KI_W_HAND + seat) out[n++] = (int8_t)c;
  return n;
}
int ki_discard(const ki_state *s, int seat, int8_t *out) {
  int n = 0;
  for (int c = 0; c < KI_NCARD; c++)
    if (s->where[c] == KI_W_DISCARD + seat) out[n++] = (int8_t)c;
  for (int i = 1; i < n; i++) /* by order, bottom first */
    for (int j = i; j > 0 && s->order[out[j]] < s->order[out[j - 1]]; j--) { int8_t x = out[j]; out[j] = out[j - 1]; out[j - 1] = x; }
  return n;
}
int ki_discard_top(const ki_state *s, int seat) {
  int best = -1;
  for (int c = 0; c < KI_NCARD; c++)
    if (s->where[c] == KI_W_DISCARD + seat && (best < 0 || s->order[c] > s->order[best])) best = c;
  return best;
}
static int lowest_tier(const ki_state *s) {
  int lo = 99;
  for (int c = KI_MAX_P * KI_START_CARDS; c < KI_NCARD; c++)
    if (s->where[c] == KI_W_DECK && KI_CARD[c].tier < lo) lo = KI_CARD[c].tier;
  return lo;
}
int ki_deck_left(const ki_state *s) {
  int n = 0;
  for (int c = 0; c < KI_NCARD; c++) n += s->where[c] == KI_W_DECK;
  return n;
}
int ki_prov_coins(const ki_state *s) {
  int n = 0;
  for (int p = 0; p < KI_NPROV; p++)
    if (!s->prov_up[p]) n += PROV_COINS[s->prov_bonus[p]];
  return n;
}
int ki_merchant_coins(int card) { return KI_RULE.merchant_coins[KI_CARD[card].tier == 0 ? 0 : 1]; }
int ki_produced_kinds(const ki_state *s, int seat) {
  int mask = 0;
  for (int t = 1; t < KI_NTOWN; t++)
    if (ki_has_house(s, t, seat) && s->good[t] >= 0) mask |= 1 << s->good[t];
  int n = 0;
  for (int g = 0; g < KI_GOODS; g++) n += (mask >> g) & 1;
  return n;
}

/* ── travel: the cheapest steps to every link, for a traveller of a seat ── */
/* dist[l]: steps to stand on link l, -1 unreachable or not a place to stop (taken, the same kind only) */
static void travel(const ki_state *s, int seat, int traveller, int *dist) {
  board_init();
  int from = s->p[seat].loc[traveller];
  int sea = traveller >= 3;
  int d[KI_NLINK];
  for (int l = 0; l < KI_NLINK; l++) d[l] = 1 << 20;
  /* 0-1 search over links: entering a free link costs 1, a taken one 0 (passed over) */
  int queue[KI_NLINK * 8], head = KI_NLINK * 4, tail = KI_NLINK * 4;
  bool taken[KI_NLINK];
  for (int l = 0; l < KI_NLINK; l++) taken[l] = ki_traveller_on(s, l) >= 0;
  int start_towns[2], ns = 0;
  if (from >= KI_LOC_TOWN) start_towns[ns++] = from - KI_LOC_TOWN;
  else if (from >= 0) { start_towns[ns++] = KI_LINKS[from].a; start_towns[ns++] = KI_LINKS[from].b; d[from] = 0; }
  else { for (int l = 0; l < KI_NLINK; l++) dist[l] = -1; return; }
  for (int i = 0; i < ns; i++) {
    int t = start_towns[i];
    for (int k = 0; k < B.nlinks[t]; k++) {
      int l = B.links_of[t][k];
      if (KI_LINKS[l].sea != sea || l == from) continue;
      int c = taken[l] ? 0 : 1;
      if (c < d[l]) { d[l] = c; if (c == 0) queue[--head] = l; else queue[tail++] = l; }
    }
  }
  while (head < tail) {
    int l = queue[head++];
    int ends[2] = { KI_LINKS[l].a, KI_LINKS[l].b };
    for (int e = 0; e < 2; e++)
      for (int k = 0; k < B.nlinks[ends[e]]; k++) {
        int m = B.links_of[ends[e]][k];
        if (KI_LINKS[m].sea != sea || m == from) continue;
        int c = d[l] + (taken[m] ? 0 : 1);
        if (c < d[m]) {
          d[m] = c;
          if (taken[m]) { if (head <= 0) CW_FATAL("kitamae: travel queue"); queue[--head] = m; }
          else { if (tail >= KI_NLINK * 8) CW_FATAL("kitamae: travel queue"); queue[tail++] = m; }
        }
      }
  }
  for (int l = 0; l < KI_NLINK; l++) dist[l] = (l != from && !taken[l] && KI_LINKS[l].sea == sea && d[l] < (1 << 20)) ? d[l] : -1;
}
int ki_steps_to(const ki_state *s, int seat, int traveller, int link) {
  int dist[KI_NLINK];
  travel(s, seat, traveller, dist);
  return dist[link];
}

/* ── setup ─────────────────────────────────────────────────────────── */
void ki_setup(ki_state *s, int players) {
  board_init();
  if (players < 2 || players > KI_MAX_P) CW_FATAL("kitamae: %d players", players);
  memset(s, 0, sizeof *s);
  s->players = players;
  s->tiers = players;
  s->rounds = ki_rounds_for(players);
  s->phase = KI_PH_SETUP;
  s->cur = 0;
  s->card = s->action = -1;
  s->lifted = -1;
  s->end_by = -1;
  s->bonus = -1;
  s->chief = players - 1;
  s->setup_next = 1;
  for (int q = 0; q < players; q++) {
    ki_player *p = &s->p[q];
    p->money = (int16_t)(5 + q);
    p->goods[KI_TIMBER] = 1, p->goods[KI_RICE] = 2, p->goods[KI_IRON] = 1, p->goods[KI_SAKE] = 1, p->goods[KI_SILK] = 1;
    for (int i = 0; i < KI_TRAVELLERS; i++) p->loc[i] = KI_LOC_STORE;
    p->loc[0] = p->loc[3] = KI_LOC_TOWN + KI_CAPITAL;
  }
  for (int c = 0; c < KI_NCARD; c++) {
    if (c < KI_MAX_P * KI_START_CARDS) s->where[c] = (int8_t)(c / KI_START_CARDS < players ? KI_W_HAND + c / KI_START_CARDS : KI_W_GONE);
    else s->where[c] = (int8_t)(KI_CARD[c].tier <= s->tiers ? KI_W_DECK : KI_W_GONE);
  }
  for (int t = 0; t < KI_NTOWN; t++) s->good[t] = -1;
  for (int i = 0; i < KI_MARKET; i++) s->market[i] = -1;
  s->last_kind = 0, s->last_seat = -1;
}

/* a safety cap far above any real game (the measured CPU games end on their own well before it) */
int ki_rounds_for(int players) { (void)players; return 100; }
int ki_round(const ki_state *s) { return s->turns / s->players + 1; }
int ki_turn(const ki_state *s) {
  if (s->phase == KI_PH_OVER) return -1;
  if (s->setup_next > 0 || s->refill > 0) return BK_CHANCE;
  return s->cur;
}

/* ── score ─────────────────────────────────────────────────────────── */
static int patron_base(const ki_state *s, int seat, int patron) {
  const ki_player *p = &s->p[seat];
  switch (patron) {
  case KI_P_COIN: {
    int v = p->money;
    for (int g = 0; g < KI_GOODS; g++) v += p->goods[g] * KI_PRICE[g];
    return v / KI_RULE.coin_per_point;
  }
  case KI_P_TOWN: {
    int n = 0;
    for (int t = 1; t < KI_NTOWN; t++) n += ki_has_house(s, t, seat) && s->good[t] != KI_TIMBER;
    return n;
  }
  case KI_P_PROVINCE: {
    int n = 0;
    for (int pr = 0; pr < KI_NPROV; pr++) {
      bool any = false;
      for (int i = 0; i < B.prov_n[pr]; i++) any |= ki_has_house(s, B.prov_towns[pr][i], seat);
      n += any;
    }
    return n;
  }
  case KI_P_TRADE: return KI_RULE.trade_pts * ki_produced_kinds(s, seat);
  case KI_P_ROAD: return KI_RULE.road_pts * ki_on_board(s, seat);
  default: return 0;
  }
}
int ki_patron_value(const ki_state *s, int seat, int patron, int card) {
  board_init();
  if (patron != KI_P_CRAFT) return patron_base(s, seat, patron);
  int g = KI_CARD[card].type - KI_C_FORESTER, n = 0;
  for (int t = 1; t < KI_NTOWN; t++) n += ki_has_house(s, t, seat) && s->good[t] == g;
  return CRAFT_PTS[g] * n;
}
ki_breakdown ki_score(const ki_state *s, int seat) {
  board_init();
  ki_breakdown b;
  memset(&b, 0, sizeof b);
  int base[KI_PATRONS];
  for (int k = 0; k < KI_PATRONS; k++) base[k] = patron_base(s, seat, k);
  for (int c = 0; c < KI_NCARD; c++) {
    if (s->where[c] != KI_W_HAND + seat && s->where[c] != KI_W_DISCARD + seat) continue;
    int pt = KI_CARD[c].patron;
    b.patron[pt] += pt == KI_P_CRAFT ? ki_patron_value(s, seat, pt, c) : base[pt];
  }
  b.bonus = s->bonus == seat ? KI_BONUS_POINTS : 0;
  b.total = b.bonus;
  for (int k = 0; k < KI_PATRONS; k++) b.total += b.patron[k];
  return b;
}
int ki_final_score(const ki_state *s, int seat) { return ki_score(s, seat).total; }

/* better: more points, then more coins, then the later seat */
static bool ahead(const ki_state *s, int a, int b) {
  int sa = ki_final_score(s, a), sb = ki_final_score(s, b);
  if (sa != sb) return sa > sb;
  if (s->p[a].money != s->p[b].money) return s->p[a].money > s->p[b].money;
  return a > b;
}
int ki_standing(const ki_state *s, int8_t *out) {
  for (int i = 0; i < s->players; i++) out[i] = (int8_t)i;
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0 && ahead(s, out[j], out[j - 1]); j--) { int8_t x = out[j]; out[j] = out[j - 1]; out[j - 1] = x; }
  return s->players;
}
int ki_winner(const ki_state *s) {
  if (s->phase != KI_PH_OVER) return -1;
  int8_t o[KI_MAX_P];
  ki_standing(s, o);
  return o[0];
}

/* ── legality helpers ──────────────────────────────────────────────── */
static bool can_build(const ki_state *s, int seat, int t) {
  const ki_player *p = &s->p[seat];
  if (t == KI_CAPITAL || s->good[t] < 0 || ki_has_house(s, t, seat) || p->houses >= KI_MAX_HOUSES) return false;
  bool near = false;
  for (int i = 0; i < KI_TRAVELLERS && !near; i++) {
    int l = p->loc[i];
    if (l >= 0 && l < KI_NLINK) near = KI_LINKS[l].a == t || KI_LINKS[l].b == t;
  }
  if (!near) return false;
  int goods[KI_GOODS];
  int coins = ki_build_cost(s, t, goods);
  return p->money >= coins && has_goods(p, goods);
}
static bool can_hire(const ki_state *s, int seat, int t, int sea) {
  const ki_player *p = &s->p[seat];
  if (p->goods[KI_RICE] < 1 || p->goods[KI_IRON] < 1) return false;
  if (t != KI_CAPITAL && !ki_has_house(s, t, seat)) return false;
  if (!ki_town_has_kind(t, sea)) return false;
  for (int i = sea ? 3 : 0; i < (sea ? 6 : 3); i++)
    if (p->loc[i] == KI_LOC_STORE) return true;
  return false;
}
static bool can_buy_card(const ki_state *s, int seat, int slot) {
  if (s->market[slot] < 0) return false;
  int goods[KI_GOODS];
  ki_card_cost(s, slot, s->surcharge, goods);
  return has_goods(&s->p[seat], goods);
}
static bool trade_kind_ok(const ki_state *s, int g) { return ((s->traded >> g) & 1) || __builtin_popcount((unsigned)s->traded) < KI_RULE.trade_kinds; }
static bool can_buy_good(const ki_state *s, int seat, int g) {
  return trade_kind_ok(s, g) && !((s->sold >> g) & 1) && s->p[seat].money >= KI_PRICE[g] && ki_store_room(s, seat) > 0;
}
static bool can_sell_good(const ki_state *s, int seat, int g) {
  return trade_kind_ok(s, g) && !((s->bought >> g) & 1) && s->p[seat].goods[g] > 0;
}
static bool copy_target(const ki_state *s, int seat, int other) {
  if (other == seat || other >= s->players) return false;
  int top = ki_discard_top(s, other);
  return top >= 0 && KI_CARD[top].type != KI_C_ENVOY;
}
static bool can_lift(const ki_state *s, int seat, int i) {
  int l = s->p[seat].loc[i];
  if (l == KI_LOC_STORE) return false;
  int dist[KI_NLINK];
  travel(s, seat, i, dist);
  for (int k = 0; k < KI_NLINK; k++)
    if (dist[k] >= 1 && dist[k] <= s->mp) return true;
  return false;
}
static bool any_build(const ki_state *s) {
  for (int t = 1; t < KI_NTOWN; t++)
    if (can_build(s, s->cur, t)) return true;
  return false;
}
static bool any_hire(const ki_state *s) {
  for (int t = 0; t < KI_NTOWN; t++)
    for (int sea = 0; sea < 2; sea++)
      if (can_hire(s, s->cur, t, sea)) return true;
  return false;
}
static bool any_card(const ki_state *s) {
  for (int k = 0; k < KI_MARKET; k++)
    if (can_buy_card(s, s->cur, k)) return true;
  return false;
}
static bool any_trade(const ki_state *s) {
  for (int g = 0; g < KI_GOODS; g++)
    if (can_buy_good(s, s->cur, g) || can_sell_good(s, s->cur, g)) return true;
  return false;
}
static bool any_lift(const ki_state *s) {
  if (s->mp <= 0) return false;
  for (int i = 0; i < KI_TRAVELLERS; i++)
    if (can_lift(s, s->cur, i)) return true;
  return false;
}

/* ── moves ─────────────────────────────────────────────────────────── */
static int moves_cb(const void *st, bk_move *out, int cap, void *u) {
  (void)u;
  const ki_state *s = st;
  int n = 0, me = s->cur;
#define PUSH(m) do { if (n >= cap) CW_FATAL("kitamae: too many moves"); out[n++] = (m); } while (0)
  switch (s->phase) {
  case KI_PH_PLAY: {
    bool envoy_ok = false;
    for (int q = 0; q < s->players; q++) envoy_ok |= copy_target(s, me, q);
    for (int c = 0; c < KI_NCARD; c++)
      if (s->where[c] == KI_W_HAND + me && (KI_CARD[c].type != KI_C_ENVOY || envoy_ok)) PUSH(ki_mv(KI_MV_PLAY, c, 0));
    break;
  }
  case KI_PH_MOVE:
    for (int i = 0; i < KI_TRAVELLERS; i++)
      if (s->mp > 0 && can_lift(s, me, i)) PUSH(ki_mv(KI_MV_LIFT, i, 0));
    PUSH(ki_mv(KI_MV_BUILDNOW, 0, 0));
    break;
  case KI_PH_DROP: {
    int dist[KI_NLINK];
    travel(s, me, s->lifted, dist);
    for (int l = 0; l < KI_NLINK; l++)
      if (dist[l] >= 1 && dist[l] <= s->mp) PUSH(ki_mv(KI_MV_DROP, l, 0));
    break;
  }
  case KI_PH_BUILD:
    for (int t = 1; t < KI_NTOWN; t++)
      if (can_build(s, me, t)) PUSH(ki_mv(KI_MV_BUILD, t, 0));
    PUSH(ki_mv(KI_MV_DONE, 0, 0));
    break;
  case KI_PH_STEWARD:
    for (int p = 0; p < KI_NPROV; p++)
      if (s->prov_up[p]) PUSH(ki_mv(KI_MV_PROD, p, 0));
    PUSH(ki_mv(KI_MV_COINS, 0, 0));
    break;
  case KI_PH_TRADE:
    for (int g = 0; g < KI_GOODS; g++) {
      if (can_buy_good(s, me, g)) PUSH(ki_mv(KI_MV_BUY, g, 0));
      if (can_sell_good(s, me, g)) PUSH(ki_mv(KI_MV_SELL, g, 0));
    }
    PUSH(ki_mv(KI_MV_DONE, 0, 0));
    break;
  case KI_PH_ENVOY:
    for (int q = 0; q < s->players; q++)
      if (copy_target(s, me, q)) PUSH(ki_mv(KI_MV_COPY, q, 0));
    break;
  case KI_PH_BUYCARD:
    for (int k = 0; k < KI_MARKET; k++)
      if (can_buy_card(s, me, k)) PUSH(ki_mv(KI_MV_CARD, k, 0));
    PUSH(ki_mv(KI_MV_DONE, 0, 0));
    break;
  case KI_PH_HIRE:
  case KI_PH_SETTLER:
    for (int t = 0; t < KI_NTOWN; t++)
      for (int sea = 0; sea < 2; sea++)
        if (can_hire(s, me, t, sea)) PUSH(ki_mv(KI_MV_HIRE, t, sea));
    if (s->phase == KI_PH_SETTLER && s->hired == 0) PUSH(ki_mv(KI_MV_COINS, 0, 0));
    PUSH(ki_mv(KI_MV_DONE, 0, 0));
    break;
  default: break;
  }
#undef PUSH
  return n;
}

static int outcomes_cb(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u;
  const ki_state *s = st;
  int n = 0;
  if (s->setup_next > 0) {
    int gr = ki_town_grade(s->setup_next), used[KI_GOODS] = { 0 };
    for (int t = 1; t < KI_NTOWN; t++)
      if (s->good[t] >= 0 && ki_town_grade(t) == gr) used[s->good[t]]++;
    for (int g = 0; g < KI_GOODS; g++)
      if (POOL[gr][g] - used[g] > 0) {
        if (n >= cap) CW_FATAL("kitamae: outcomes");
        out[n] = ki_mv(KI_MV_GOOD, g, 0), w[n] = (uint32_t)(POOL[gr][g] - used[g]), n++;
      }
    if (!n) CW_FATAL("kitamae: grade %d's pool is empty", gr);
    return n;
  }
  if (s->refill > 0) {
    int lo = lowest_tier(s);
    for (int c = 0; c < KI_NCARD; c++)
      if (s->where[c] == KI_W_DECK && KI_CARD[c].tier == lo) {
        if (n >= cap) CW_FATAL("kitamae: outcomes");
        out[n] = ki_mv(KI_MV_DRAW, c, 0), w[n] = 1, n++;
      }
    return n;
  }
  return 0;
}

static void after_setup(ki_state *s) {
  for (int p = 0; p < KI_NPROV; p++) {
    int best = 0;
    for (int i = 0; i < B.prov_n[p]; i++)
      if (s->good[B.prov_towns[p][i]] > best) best = s->good[B.prov_towns[p][i]];
    s->prov_bonus[p] = (int8_t)best;
    s->prov_up[p] = 1;
  }
}
static int market_count(const ki_state *s) {
  int n = 0;
  for (int k = 0; k < KI_MARKET; k++) n += s->market[k] >= 0;
  return n;
}
static void set_refill(ki_state *s) {
  int room = KI_MARKET - market_count(s), left = ki_deck_left(s);
  s->refill = room < left ? room : left;
}

static void begin_turn(ki_state *s) {
  s->phase = KI_PH_PLAY;
  s->card = s->action = -1;
  s->mp = 0, s->lifted = -1, s->buys = 0, s->surcharge = 0, s->traded = s->bought = s->sold = 0, s->hired = 0;
}
static void end_turn(ki_state *s) {
  int me = s->cur;
  bool trigger = s->end_by < 0 && (s->p[me].houses >= KI_MAX_HOUSES || (market_count(s) == 0 && ki_deck_left(s) == 0));
  if (trigger) s->end_by = me, s->bonus = me, s->final_left = s->players - 1;
  else if (s->end_by >= 0) s->final_left--;
  s->turns++;
  if ((s->end_by >= 0 && s->final_left <= 0) || (s->end_by < 0 && s->turns >= s->rounds * s->players)) {
    s->phase = KI_PH_OVER;
    s->card = s->action = -1;
    return;
  }
  s->cur = (me + 1) % s->players;
  begin_turn(s);
}

/* an action begins: the card played (or the card an Envoy copies) */
static void begin_action(ki_state *s, int type, int card) {
  ki_player *p = &s->p[s->cur];
  s->action = type;
  switch (type) {
  case KI_C_BUILDER:
    s->mp = ki_on_board(s, s->cur);
    s->phase = KI_PH_MOVE;
    if (!any_lift(s)) { s->phase = KI_PH_BUILD; if (!any_build(s)) end_turn(s); }
    break;
  case KI_C_STEWARD: s->phase = KI_PH_STEWARD; break;
  case KI_C_MERCHANT:
    p->money = (int16_t)(p->money + ki_merchant_coins(card));
    s->traded = s->bought = s->sold = 0;
    s->phase = KI_PH_TRADE;
    if (!any_trade(s)) end_turn(s);
    break;
  case KI_C_ENVOY: s->phase = KI_PH_ENVOY; break;
  case KI_C_BROKER:
  case KI_C_AGENT:
    s->buys = type == KI_C_BROKER ? KI_RULE.buys_broker : KI_RULE.buys_agent;
    s->surcharge = type == KI_C_BROKER;
    s->phase = KI_PH_BUYCARD;
    if (!any_card(s)) end_turn(s);
    break;
  case KI_C_MAGISTRATE: {
    int n = 0;
    for (int c = 0; c < KI_NCARD; c++)
      if (s->where[c] == KI_W_DISCARD + s->cur) s->where[c] = (int8_t)(KI_W_HAND + s->cur), s->order[c] = 0, n++;
    if (n > KI_RULE.magistrate_free) p->money = (int16_t)(p->money + n - KI_RULE.magistrate_free);
    s->last_v = n;
    s->hired = 0;
    s->phase = KI_PH_HIRE;
    if (!any_hire(s)) end_turn(s);
    break;
  }
  case KI_C_SETTLER: s->hired = 0, s->phase = KI_PH_SETTLER; break;
  default: { /* a maker: each house in a town of its good makes one more */
    int g = type - KI_C_FORESTER, n = 0;
    for (int t = 1; t < KI_NTOWN; t++)
      if (ki_has_house(s, t, s->cur) && s->good[t] == g) n++;
    add_good(s, s->cur, g, n);
    s->last_v = n;
    end_turn(s);
    break;
  }
  }
}

static void apply_cb(void *st, bk_move m, void *u) {
  (void)u;
  board_init();
  ki_state *s = st;
  int k = ki_mv_kind(m), a = ki_mv_a(m), b = ki_mv_b(m);
  if (k == KI_MV_GOOD) {
    s->good[s->setup_next] = (int8_t)a;
    if (++s->setup_next >= KI_NTOWN) {
      s->setup_next = 0;
      after_setup(s);
      set_refill(s);
    }
    return;
  }
  if (k == KI_MV_DRAW) {
    int slot = -1;
    for (int i = 0; i < KI_MARKET && slot < 0; i++)
      if (s->market[i] < 0) slot = i;
    if (slot < 0 || s->where[a] != KI_W_DECK) CW_FATAL("kitamae: a draw with no room or no card");
    s->market[slot] = (int8_t)a;
    s->where[a] = (int8_t)(KI_W_MARKET + slot);
    s->refill--;
    if (s->phase == KI_PH_SETUP && s->refill == 0) begin_turn(s);
    return;
  }
  int me = s->cur;
  ki_player *p = &s->p[me];
  s->decisions++;
  s->last_kind = k, s->last_seat = me, s->last_a = a, s->last_b = b, s->last_v = 0;
  switch (k) {
  case KI_MV_PLAY:
    s->where[a] = (int8_t)(KI_W_DISCARD + me);
    s->order[a] = (int16_t)(++s->discard_seq);
    s->card = a;
    begin_action(s, KI_CARD[a].type, a);
    break;
  case KI_MV_LIFT: s->lifted = a, s->phase = KI_PH_DROP; break;
  case KI_MV_DROP: {
    int d = ki_steps_to(s, me, s->lifted, a);
    if (d < 1 || d > s->mp) CW_FATAL("kitamae: a drop out of reach");
    s->last_b = p->loc[s->lifted];
    s->last_v = d;
    p->loc[s->lifted] = (int8_t)a;
    s->mp -= d;
    s->lifted = -1;
    s->phase = KI_PH_MOVE;
    if (!any_lift(s)) { s->phase = KI_PH_BUILD; if (!any_build(s)) end_turn(s); }
    break;
  }
  case KI_MV_BUILDNOW:
    s->phase = KI_PH_BUILD;
    if (!any_build(s)) end_turn(s);
    break;
  case KI_MV_BUILD: {
    int goods[KI_GOODS];
    int coins = ki_build_cost(s, a, goods);
    p->money = (int16_t)(p->money - coins);
    pay_goods(p, goods);
    s->house[a] |= (uint8_t)(1u << me);
    p->houses++;
    s->last_v = coins;
    if (p->houses >= KI_MAX_HOUSES || !any_build(s)) end_turn(s);
    break;
  }
  case KI_MV_DONE: end_turn(s); break;
  case KI_MV_PROD: {
    for (int i = 0; i < B.prov_n[a]; i++) {
      int t = B.prov_towns[a][i];
      for (int q = 0; q < s->players; q++)
        if (ki_has_house(s, t, q)) add_good(s, q, s->good[t], 1);
    }
    int bonus = s->chief == me ? KI_RULE.chief_take : KI_RULE.steward_take;
    add_good(s, me, s->prov_bonus[a], bonus);
    s->last_v = bonus;
    if (s->chief == me) s->chief = (me + s->players - 1) % s->players;
    s->prov_up[a] = 0;
    end_turn(s);
    break;
  }
  case KI_MV_COINS:
    if (s->phase == KI_PH_STEWARD) {
      int c = ki_prov_coins(s);
      p->money = (int16_t)(p->money + c);
      s->last_v = c;
      for (int q = 0; q < KI_NPROV; q++) s->prov_up[q] = 1;
    } else {
      int c = KI_RULE.settler_coins + ki_on_board(s, me);
      p->money = (int16_t)(p->money + c);
      s->last_v = c;
    }
    end_turn(s);
    break;
  case KI_MV_BUY:
    p->money = (int16_t)(p->money - KI_PRICE[a]);
    p->goods[a]++;
    s->traded |= 1 << a, s->bought |= 1 << a;
    if (!any_trade(s)) end_turn(s);
    break;
  case KI_MV_SELL:
    p->money = (int16_t)(p->money + KI_PRICE[a]);
    p->goods[a]--;
    s->traded |= 1 << a, s->sold |= 1 << a;
    if (!any_trade(s)) end_turn(s);
    break;
  case KI_MV_COPY: {
    int top = ki_discard_top(s, a);
    s->last_b = top;
    begin_action(s, KI_CARD[top].type, top);
    break;
  }
  case KI_MV_CARD: {
    int goods[KI_GOODS];
    ki_card_cost(s, a, s->surcharge, goods);
    pay_goods(p, goods);
    int c = s->market[a];
    s->last_b = c;
    s->where[c] = (int8_t)(KI_W_HAND + me);
    for (int i = a; i < KI_MARKET - 1; i++) {
      s->market[i] = s->market[i + 1];
      if (s->market[i] >= 0) s->where[s->market[i]] = (int8_t)(KI_W_MARKET + i);
    }
    s->market[KI_MARKET - 1] = -1;
    set_refill(s);
    if (--s->buys <= 0 || !any_card(s)) end_turn(s);
    break;
  }
  case KI_MV_HIRE: {
    for (int i = b ? 3 : 0; i < (b ? 6 : 3); i++)
      if (p->loc[i] == KI_LOC_STORE) { p->loc[i] = (int8_t)(KI_LOC_TOWN + a); s->last_v = i; break; }
    p->goods[KI_RICE]--, p->goods[KI_IRON]--;
    s->hired++;
    if ((s->phase == KI_PH_HIRE && s->hired >= KI_RULE.magistrate_hires) || !any_hire(s)) end_turn(s);
    break;
  }
  default: CW_FATAL("kitamae: move kind %d", k);
  }
}

/* ── the words for a card's rule, from the numbers above (the tooltips and the close look read these) ── */
void ki_card_words(int card, char *buf, size_t cap) {
  const ki_rule_numbers *r = &KI_RULE;
  int type = KI_CARD[card].type;
  switch (type) {
  case KI_C_BUILDER:
    snprintf(buf, cap, "Move your travellers: as many steps in all as you have travellers on the map, porters on roads and boats on sea lanes (a road or lane someone stands on is passed for free). Then build houses in the towns at either end of where they stand, one a town: its good's coins (timber %d, rice %d, iron %d, sake %d, silk %d) times one more than the houses already there, a timber and one of its good (a timber town takes a rice instead).",
             KI_BASE[0], KI_BASE[1], KI_BASE[2], KI_BASE[3], KI_BASE[4]);
    break;
  case KI_C_STEWARD:
    snprintf(buf, cap, "Choose a province whose seal is up: each house there makes one of its town's good for its owner, you take %d of the province's best good (%d while you hold the chief's seal) and the seal turns down. Or take coins for every seal that is down (%d for timber or rice, %d for the rest) and turn them all up.",
             r->steward_take, r->chief_take, r->seal_coins[KI_TIMBER], r->seal_coins[KI_SILK]);
    break;
  case KI_C_MERCHANT:
    snprintf(buf, cap, "Take %d coins, then buy and sell up to %d kinds of goods at the market's prices (timber %d, rice %d, iron %d, sake %d, silk %d).",
             ki_merchant_coins(card), r->trade_kinds, KI_PRICE[0], KI_PRICE[1], KI_PRICE[2], KI_PRICE[3], KI_PRICE[4]);
    break;
  case KI_C_ENVOY: snprintf(buf, cap, "Do what the top card of another player's discard pile does (not another Envoy)."); break;
  case KI_C_BROKER: snprintf(buf, cap, "Buy up to %d market cards, each for its goods plus the extra good of its slot.", r->buys_broker); break;
  case KI_C_AGENT: snprintf(buf, cap, "Buy %d market card for its goods alone, without the slot's extra good.", r->buys_agent); break;
  case KI_C_MAGISTRATE:
    snprintf(buf, cap, "Take every card of your discard pile back into your hand, and 1 coin for each card past %d. Then you may hire %d traveller for a rice and an iron.",
             r->magistrate_free, r->magistrate_hires);
    break;
  case KI_C_SETTLER:
    snprintf(buf, cap, "Hire travellers, a rice and an iron each, into Osaka or towns where you have a house. Or take %d coins and 1 more for each traveller you have on the map.",
             r->settler_coins);
    break;
  default: {
    const char *g = KI_GOOD_NAMES[type - KI_C_FORESTER];
    snprintf(buf, cap, "Each of your houses in a %s town makes 1 %s now.", g, g);
    break;
  }
  }
}
void ki_patron_words(int card, char *buf, size_t cap) {
  const ki_rule_numbers *r = &KI_RULE;
  switch (KI_CARD[card].patron) {
  case KI_P_COIN: snprintf(buf, cap, "1 point for every %d coins you have, goods counted at their market price", r->coin_per_point); break;
  case KI_P_TOWN: snprintf(buf, cap, "1 point for each of your houses outside timber towns"); break;
  case KI_P_PROVINCE: snprintf(buf, cap, "1 point for each province where you have a house"); break;
  case KI_P_TRADE: snprintf(buf, cap, "%d points for each kind of good your houses make", r->trade_pts); break;
  case KI_P_ROAD: snprintf(buf, cap, "%d points for each of your travellers on the map", r->road_pts); break;
  default: {
    int g = KI_CARD[card].type - KI_C_FORESTER;
    snprintf(buf, cap, "%d points for each %s town where you have a house", r->craft_pts[g], KI_GOOD_NAMES[g]);
    break;
  }
  }
}

static int turn_cb(const void *st, void *u) { (void)u; return ki_turn(st); }
static bool terminal(const void *st, void *u) { (void)u; return ((const ki_state *)st)->phase == KI_PH_OVER; }

/* towns next to a traveller of the seat where it has no house yet */
static int reachable_towns(const ki_state *s, int i, int8_t *out) {
  int n = 0;
  for (int t = 1; t < KI_NTOWN; t++) {
    if (ki_has_house(s, t, i)) continue;
    for (int k = 0; k < KI_TRAVELLERS; k++) {
      int l = s->p[i].loc[k];
      if (l >= 0 && l < KI_NLINK && (KI_LINKS[l].a == t || KI_LINKS[l].b == t)) { out[n++] = (int8_t)t; break; }
    }
  }
  return n;
}
/* ── evaluation ────────────────────────────────────────────────────── */
/* how far the game has run, 0..1: cards bought out of the market's and the houses toward fifteen */
static float progress(const ki_state *s) {
  int total = 0, left = ki_deck_left(s) + market_count(s);
  for (int c = KI_MAX_P * KI_START_CARDS; c < KI_NCARD; c++) total += KI_CARD[c].tier <= s->tiers;
  float f = 1.0f - (float)left / (float)(total ? total : 1);
  for (int q = 0; q < s->players; q++) f = fmaxf(f, (float)s->p[q].houses / KI_MAX_HOUSES);
  return fmaxf(f, (float)s->turns / (float)(s->rounds * s->players));
}
/* a seat's expected final score: the count now, and what its means are worth while the game lasts. Houses are the
 * engine (each makes goods every time its province works, and every card's patron grows with them); coins and goods
 * are worth what they build or buy, and at the end only what the Coin patron counts. */
/* the evaluation's weights (a constant table; the CPU bench may try others) */
ki_eval_weights KI_EVAL = { .coin = 0.08f, .timber = 0.3f, .house = 4.0f, .card = 6.0f, .reach = 0.4f };
static float seat_value(const ki_state *s, int i, float left) {
  const ki_player *p = &s->p[i];
  ki_breakdown b = ki_score(s, i);
  float v = (float)b.total;
  /* (a house is worth more than the coins and goods it takes, so building always gains) */
  float means = KI_EVAL.coin * (float)p->money;
  for (int g = 0; g < KI_GOODS; g++) means += (float)p->goods[g] * (KI_EVAL.coin * (float)KI_PRICE[g] + (g == KI_TIMBER ? KI_EVAL.timber : 0.0f));
  v += left * means;
  v += (0.5f + KI_EVAL.house * left) * (float)p->houses;
  int cards = 0;
  for (int c = 0; c < KI_NCARD; c++) cards += s->where[c] == KI_W_HAND + i || s->where[c] == KI_W_DISCARD + i;
  v += (0.5f + KI_EVAL.card * left) * (float)(cards - KI_START_CARDS);
  int8_t towns[KI_NTOWN];
  int reach = reachable_towns(s, i, towns);
  v += left * KI_EVAL.reach * (float)(reach < 8 ? reach : 8);
  return v;
}
static void evaluate(const void *st, float *score, void *u) {
  (void)u;
  const ki_state *s = st;
  if (s->phase == KI_PH_OVER) {
    int w = ki_winner(s);
    for (int i = 0; i < s->players; i++) score[i] = (i == w ? BK_WIN : BK_LOSS) - (float)s->decisions + (float)ki_final_score(s, i);
    return;
  }
  float left = 1.0f - progress(s);
  for (int i = 0; i < s->players; i++) score[i] = seat_value(s, i, left);
}

/* ── a quick heuristic for the cursor start and the playouts ────────── */
static float build_value(const ki_state *s, int me, int t) {
  int g = s->good[t];
  float v = 3.0f + 0.4f * (float)g;
  int pr = KI_TOWNS[t].prov;
  bool newprov = true;
  for (int i = 0; i < B.prov_n[pr]; i++) newprov &= !ki_has_house(s, B.prov_towns[pr][i], me);
  if (newprov) v += 1.0f;
  if (g >= 0) {
    bool newkind = true;
    for (int q = 1; q < KI_NTOWN; q++) newkind &= !(ki_has_house(s, q, me) && s->good[q] == g);
    if (newkind) v += 1.5f;
  }
  return v - 0.4f * (float)ki_houses_in(s, t);
}
/* the towns a seat could build in on its next Builder (next to a link its travellers can reach with the steps it
 * would have), and the goods those houses take, cheapest towns first (at most three) */
static int build_targets(const ki_state *s, int seat, int8_t *out, int need[KI_GOODS]) {
  bool near[KI_NTOWN] = { false };
  int steps = ki_on_board(s, seat);
  for (int i = 0; i < KI_TRAVELLERS; i++) {
    int l = s->p[seat].loc[i];
    if (l == KI_LOC_STORE) continue;
    if (l >= 0 && l < KI_NLINK) near[KI_LINKS[l].a] = near[KI_LINKS[l].b] = true;
    int dist[KI_NLINK];
    travel(s, seat, i, dist);
    for (int k = 0; k < KI_NLINK; k++)
      if (dist[k] >= 1 && dist[k] <= steps) near[KI_LINKS[k].a] = near[KI_LINKS[k].b] = true;
  }
  int n = 0, cost[KI_NTOWN];
  for (int t = 1; t < KI_NTOWN; t++) {
    if (!near[t] || ki_has_house(s, t, seat) || s->good[t] < 0) continue;
    int g[KI_GOODS];
    int c = ki_build_cost(s, t, g), k = n++;
    while (k > 0 && cost[k - 1] > c) cost[k] = cost[k - 1], out[k] = out[k - 1], k--;
    cost[k] = c, out[k] = (int8_t)t;
  }
  if (n > 3) n = 3;
  if (n > KI_MAX_HOUSES - s->p[seat].houses) n = KI_MAX_HOUSES - s->p[seat].houses;
  for (int g = 0; g < KI_GOODS; g++) need[g] = 0;
  for (int k = 0; k < n; k++) {
    int g[KI_GOODS];
    ki_build_cost(s, out[k], g);
    for (int q = 0; q < KI_GOODS; q++) need[q] += g[q];
  }
  /* the market's cheapest card too, without its slot's extra (an Agent's price) and with it (a Broker's) */
  int best = -1, bn = 99;
  for (int k = 0; k < KI_MARKET; k++) {
    if (s->market[k] < 0) continue;
    int g[KI_GOODS], t = 0;
    ki_card_cost(s, k, true, g);
    for (int q = 0; q < KI_GOODS; q++) t += g[q];
    if (t < bn) bn = t, best = k;
  }
  if (best >= 0) {
    int g[KI_GOODS];
    ki_card_cost(s, best, true, g);
    for (int q = 0; q < KI_GOODS; q++) need[q] += g[q];
  }
  return n;
}
static int affordable_now(const ki_state *s, int seat, const int8_t *towns, int n) {
  int money = s->p[seat].money, goods[KI_GOODS], built = 0;
  for (int g = 0; g < KI_GOODS; g++) goods[g] = s->p[seat].goods[g];
  for (int k = 0; k < n; k++) {
    int need[KI_GOODS];
    int c = ki_build_cost(s, towns[k], need);
    bool ok = c <= money;
    for (int g = 0; g < KI_GOODS; g++) ok &= goods[g] >= need[g];
    if (!ok) continue;
    money -= c, built++;
    for (int g = 0; g < KI_GOODS; g++) goods[g] -= need[g];
  }
  return built;
}

float ki_move_value(const ki_state *s, bk_move m) {
  board_init();
  int k = ki_mv_kind(m), a = ki_mv_a(m), me = ki_turn(s);
  if (me < 0) return 0;
  const ki_player *p = &s->p[me];
  switch (k) {
  case KI_MV_PLAY: {
    int type = KI_CARD[a].type;
    int disc = 0;
    for (int c = 0; c < KI_NCARD; c++) disc += s->where[c] == KI_W_DISCARD + me;
    switch (type) {
    case KI_C_BUILDER: {
      /* worth it when houses within reach can be paid for */
      int8_t towns[KI_NTOWN];
      int need[KI_GOODS], n = build_targets(s, me, towns, need), ok = affordable_now(s, me, towns, n);
      return ok ? 3.0f + 0.8f * (float)ok : 0.3f;
    }
    case KI_C_STEWARD: {
      float best = 0;
      for (int pr = 0; pr < KI_NPROV; pr++) {
        if (!s->prov_up[pr]) continue;
        float v = 0.5f + 0.4f * (float)s->prov_bonus[pr];
        for (int i = 0; i < B.prov_n[pr]; i++) v += ki_has_house(s, B.prov_towns[pr][i], me) ? 1.0f + 0.3f * (float)s->good[B.prov_towns[pr][i]] : 0;
        best = fmaxf(best, v);
      }
      return fmaxf(best, 0.3f * (float)ki_prov_coins(s));
    }
    case KI_C_MERCHANT: {
      int8_t towns[KI_NTOWN];
      int need[KI_GOODS], n = build_targets(s, me, towns, need), short_ = 0;
      for (int g = 0; g < KI_GOODS; g++) short_ += need[g] > p->goods[g] ? need[g] - p->goods[g] : 0;
      (void)n;
      return short_ && p->money >= 3 ? 2.6f + 0.3f * (float)short_ : p->money < 4 ? 2.0f : 1.0f;
    }
    case KI_C_ENVOY: {
      float best = 0;
      for (int q = 0; q < s->players; q++) {
        int top = q == me ? -1 : ki_discard_top(s, q);
        if (top >= 0 && KI_CARD[top].type != KI_C_ENVOY) best = fmaxf(best, ki_move_value(s, ki_mv(KI_MV_PLAY, top, 0)));
      }
      return best - 0.2f;
    }
    case KI_C_BROKER:
    case KI_C_AGENT: {
      int n = 0;
      for (int sl = 0; sl < KI_MARKET; sl++) {
        if (s->market[sl] < 0) continue;
        int goods[KI_GOODS];
        ki_card_cost(s, sl, type == KI_C_BROKER, goods);
        n += has_goods(p, goods);
      }
      return n ? 3.4f + 0.4f * (float)(n < 4 ? n : 4) : 0.2f;
    }
    case KI_C_MAGISTRATE: {
      /* back when the cards that build and buy are spent */
      bool spent = false, held = false;
      for (int c = 0; c < KI_NCARD; c++) {
        int t = KI_CARD[c].type;
        if (t != KI_C_BUILDER && t != KI_C_BROKER) continue;
        if (s->where[c] == KI_W_DISCARD + me) spent = true;
        if (s->where[c] == KI_W_HAND + me) held = true;
      }
      return spent && !held ? 3.2f + 0.1f * (float)disc : disc >= 5 ? 1.5f : 0.1f;
    }
    case KI_C_SETTLER: return p->goods[KI_RICE] && p->goods[KI_IRON] ? 2.0f : 1.4f;
    default: {
      int g = type - KI_C_FORESTER, n = 0;
      for (int t = 1; t < KI_NTOWN; t++) n += ki_has_house(s, t, me) && s->good[t] == g;
      return 0.5f + (float)n * (0.6f + 0.2f * (float)g);
    }
    }
  }
  case KI_MV_LIFT: {
    int l = p->loc[a];
    if (l >= KI_LOC_TOWN) return 2.0f; /* off a town and onto the map */
    if (l >= 0 && l < KI_NLINK) {
      int ends[2] = { KI_LINKS[l].a, KI_LINKS[l].b };
      float v = 1.0f;
      for (int e = 0; e < 2; e++) if (ends[e] != KI_CAPITAL && !ki_has_house(s, ends[e], me)) v -= 0.5f;
      return v;
    }
    return 0;
  }
  case KI_MV_DROP: {
    int ends[2] = { KI_LINKS[a].a, KI_LINKS[a].b };
    float v = 0;
    for (int e = 0; e < 2; e++) {
      int t = ends[e];
      if (t == KI_CAPITAL || ki_has_house(s, t, me)) continue;
      int g[KI_GOODS];
      int c = ki_build_cost(s, t, g);
      bool can = c <= p->money && has_goods(p, g);
      v += 1.0f + (can ? 1.5f : 0.0f) + 0.15f * (float)s->good[t] - 0.3f * (float)ki_houses_in(s, t);
    }
    return v - 0.3f * (float)ki_steps_to(s, me, s->lifted, a);
  }
  case KI_MV_BUILDNOW: return 0.5f;
  case KI_MV_BUILD: return 4.0f + build_value(s, me, a);
  case KI_MV_DONE: return 0.0f;
  case KI_MV_PROD: {
    float v = 0.4f * (float)(s->prov_bonus[a] + 1) * (float)(s->chief == me ? KI_RULE.chief_take : KI_RULE.steward_take);
    for (int i = 0; i < B.prov_n[a]; i++) {
      int t = B.prov_towns[a][i];
      for (int q = 0; q < s->players; q++)
        if (ki_has_house(s, t, q)) v += q == me ? 1.0f + 0.25f * (float)s->good[t] : -0.3f;
    }
    return v;
  }
  case KI_MV_COINS: return s->phase == KI_PH_STEWARD ? 0.35f * (float)ki_prov_coins(s) : 0.3f * (float)(KI_RULE.settler_coins + ki_on_board(s, me));
  case KI_MV_BUY: { /* what the next houses take */
    int8_t towns[KI_NTOWN];
    int need[KI_GOODS];
    build_targets(s, me, towns, need);
    return p->goods[a] < need[a] ? 2.6f - 0.1f * (float)a : -1.0f;
  }
  case KI_MV_SELL: { /* what they do not take, when coins are short */
    int8_t towns[KI_NTOWN];
    int need[KI_GOODS];
    build_targets(s, me, towns, need);
    return p->goods[a] > need[a] && (p->money < 10 || p->goods[a] > need[a] + 1) ? 1.0f + 0.1f * (float)a : -1.0f;
  }
  case KI_MV_COPY: { /* worth what playing that card would be */
    int top = ki_discard_top(s, a);
    return top >= 0 ? ki_move_value(s, ki_mv(KI_MV_PLAY, top, 0)) : 0.0f;
  }
  case KI_MV_CARD: {
    int c = s->market[a], left_n = ki_deck_left(s);
    for (int k = 0; k < KI_MARKET; k++) left_n += s->market[k] >= 0;
    float v = 2.5f - 0.1f * (float)a + (left_n <= 4 ? 1.5f : 0.0f);
    if (c >= 0) {
      int pt = KI_CARD[c].patron;
      v += 0.25f * (float)ki_patron_value(s, me, pt, c);
    }
    return v;
  }
  case KI_MV_HIRE: return 1.5f + (a == KI_CAPITAL ? 0 : 0.3f);
  default: return 0;
  }
}

static float priority(const void *st, bk_move m, void *u) { (void)u; return ki_move_value(st, m); }
static bk_move playout(const void *st, const bk_move *mv, int n, cw_rng *rng, void *u) {
  (void)u;
  if (cw_rng_int(rng, 0, 99) < 15) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    float v = ki_move_value(st, mv[i]) + cw_rng_float(rng) * 1.2f;
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

uint64_t ki_hash(const ki_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

/* the CPU's list: the cards to play (and which province, card or pile: its best two) are searched; the steps of an
 * action (moving, building, trading, hiring) follow the rules' own heuristic, one move each, so the search looks
 * further ahead over whole turns */
static int moves_cpu(const void *st, bk_move *out, int cap, void *u) {
  const ki_state *s = st;
  int n = moves_cb(st, out, cap, u);
  int keep = s->phase == KI_PH_PLAY ? n : s->phase == KI_PH_BUYCARD || s->phase == KI_PH_STEWARD || s->phase == KI_PH_ENVOY ? 2 : 1;
  if (n <= keep) return n;
  float v[BK_MAX_MOVES];
  for (int i = 0; i < n; i++) v[i] = ki_move_value(s, out[i]);
  for (int k = 0; k < keep; k++) { /* the best ones to the front, in order */
    int b = k;
    for (int i = k + 1; i < n; i++) if (v[i] > v[b]) b = i;
    bk_move tm = out[k]; out[k] = out[b]; out[b] = tm;
    float tv = v[k]; v[k] = v[b]; v[b] = tv;
  }
  return keep;
}

#define KI_GAME(n) { .players = n, .state_size = sizeof(ki_state), .moves = moves_cb, .apply = apply_cb, .turn = turn_cb, \
                     .terminal = terminal, .evaluate = evaluate, .priority = priority, .playout = playout, .outcomes = outcomes_cb }
const bk_game KI_RULES[KI_MAX_P + 1] = { KI_GAME(2), KI_GAME(2), KI_GAME(2), KI_GAME(3), KI_GAME(4) };
#undef KI_GAME
#define KI_GAME(n) { .players = n, .state_size = sizeof(ki_state), .moves = moves_cpu, .apply = apply_cb, .turn = turn_cb, \
                     .terminal = terminal, .evaluate = evaluate, .priority = priority, .playout = playout, .outcomes = outcomes_cb }
const bk_game KI_CPU_RULES[KI_MAX_P + 1] = { KI_GAME(2), KI_GAME(2), KI_GAME(2), KI_GAME(3), KI_GAME(4) };

void ki_move_label(const void *st, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const ki_state *s = st;
  int k = ki_mv_kind(m), a = ki_mv_a(m), b = ki_mv_b(m);
  switch (k) {
  case KI_MV_PLAY: snprintf(buf, cap, "play %s", KI_CTYPE_NAMES[KI_CARD[a].type]); break;
  case KI_MV_LIFT: snprintf(buf, cap, "pick up %s %d", a >= 3 ? "boat" : "porter", a % 3); break;
  case KI_MV_DROP: snprintf(buf, cap, "move to %s-%s", KI_TOWNS[KI_LINKS[a].a].name, KI_TOWNS[KI_LINKS[a].b].name); break;
  case KI_MV_BUILDNOW: snprintf(buf, cap, "start building"); break;
  case KI_MV_BUILD: snprintf(buf, cap, "build in %s", KI_TOWNS[a].name); break;
  case KI_MV_DONE: snprintf(buf, cap, "end the turn"); break;
  case KI_MV_PROD: snprintf(buf, cap, "goods of %s", KI_PROVS[a].name); break;
  case KI_MV_COINS: snprintf(buf, cap, "take coins"); break;
  case KI_MV_BUY: snprintf(buf, cap, "buy %s", KI_GOOD_NAMES[a]); break;
  case KI_MV_SELL: snprintf(buf, cap, "sell %s", KI_GOOD_NAMES[a]); break;
  case KI_MV_COPY: snprintf(buf, cap, "copy seat %d", a); break;
  case KI_MV_CARD: snprintf(buf, cap, "buy the card in slot %d", a + 1); break;
  case KI_MV_HIRE: snprintf(buf, cap, "hire a %s in %s", b ? "boat" : "porter", KI_TOWNS[a].name); break;
  case KI_MV_GOOD: snprintf(buf, cap, "%s makes %s", KI_TOWNS[s->setup_next].name, KI_GOOD_NAMES[a]); break;
  case KI_MV_DRAW: snprintf(buf, cap, "draw a %s", KI_CTYPE_NAMES[KI_CARD[a].type]); break;
  default: snprintf(buf, cap, "?"); break;
  }
}

void ki_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->playout_depth = 24;
  o->reward_scale = 4.0f;
}
