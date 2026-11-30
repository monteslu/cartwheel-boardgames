/* Lampline: the rules. See rules.h. */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

int ll_map_active = 0;
void ll_use_map(int map) {
  if (map < 0 || map >= LL_NMAPS) CW_FATAL("lampline: no map %d", map);
  ll_map_active = map;
}

static const char *const COLOUR_NAMES[LL_NCOL] = { "engine", "red", "orange", "yellow", "green", "blue", "violet", "black", "white" };
const char *ll_colour_name(int c) { return c >= 0 && c < LL_NCOL ? COLOUR_NAMES[c] : "grey"; }

int ll_route_points(int len) {
  static const int P[9] = { 0, 1, 2, 4, 7, 10, 15, 18, 21 };
  return len >= 0 && len <= 8 ? P[len] : 0;
}

#define R(i) (LL_MAP->route[i])
#define NROUTE (LL_MAP->nroute)
#define NCITY (LL_MAP->ncity)
#define NTICKET (LL_MAP->nticket)
#define TICKET(i) (LL_MAP->ticket[i])

static int sum9(const uint8_t *c) {
  int n = 0;
  for (int i = 0; i < LL_NCOL; i++) n += c[i];
  return n;
}
int ll_hand_count(const ll_state *s, int p) { return sum9(s->hand[p]); }
int ll_deck_count(const ll_state *s) { return sum9(s->deck); }
int ll_disc_count(const ll_state *s) { return sum9(s->disc); }
int ll_tickets_left(const ll_state *s) {
  int n = 0;
  for (int t = 0; t < NTICKET; t++) n += s->tk[t] == LL_TK_PILE || s->tk[t] == LL_TK_UNDER;
  return n;
}
int ll_offered(const ll_state *s, int *t, int cap) {
  int n = 0;
  for (int i = 0; i < NTICKET; i++)
    if (s->tk[i] == LL_TK_OFFER + s->cur && n < cap) t[n++] = i;
  return n;
}
int ll_min_keep(const ll_state *s) { return s->phase == LL_PH_KEEP0 ? 2 : 1; }
int ll_station_cost(const ll_state *s, int p) { return s->stations_built[p] >= LL_STATIONS ? 0 : s->stations_built[p] + 1; }
int ll_station_at(const ll_state *s, int city) {
  for (int p = 0; p < s->players; p++)
    for (int k = 0; k < LL_STATIONS; k++)
      if (s->station[p][k] == city) return p;
  return -1;
}
uint64_t ll_hash(const ll_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

/* the deck runs out: the discards become the deck (an unordered pile: nothing to shuffle) */
static void restock(ll_state *s) {
  if (sum9(s->deck) == 0)
    for (int c = 0; c < LL_NCOL; c++) s->deck[c] = s->disc[c], s->disc[c] = 0;
}
static int market_engines(const ll_state *s) {
  int n = 0;
  for (int k = 0; k < LL_MARKET; k++) n += s->market[k] == LL_ENGINE;
  return n;
}
static int market_empty(const ll_state *s) {
  for (int k = 0; k < LL_MARKET; k++)
    if (s->market[k] == LL_SLOT_EMPTY) return k;
  return -1;
}
/* after the market changed: refill an empty slot by chance, or wipe three engines */
static void market_settle(ll_state *s) {
  restock(s);
  if (market_empty(s) >= 0 && sum9(s->deck) > 0) {
    s->ch = LL_CH_MARKET;
    return;
  }
  if (market_engines(s) >= 3 && s->wipes < 3 && sum9(s->deck) + sum9(s->disc) >= 5) {
    for (int k = 0; k < LL_MARKET; k++) s->disc[s->market[k]]++, s->market[k] = LL_SLOT_EMPTY;
    s->wipes++;
    s->ev[0] = LL_EV_WIPE;
    restock(s);
    s->ch = LL_CH_MARKET;
    return;
  }
  s->ch = LL_CH_NONE;
}

/* ── setup ─────────────────────────────────────────────────────────── */

static int rng_pick(cw_rng *r, const uint8_t *counts) {
  int n = sum9(counts);
  if (n <= 0) CW_FATAL("lampline: a draw from an empty pile in setup");
  int k = cw_rng_int(r, 0, n - 1);
  for (int c = 0; c < LL_NCOL; c++) {
    if (k < counts[c]) return c;
    k -= counts[c];
  }
  return LL_NCOL - 1;
}

void ll_init(ll_state *s, int players, int map, uint64_t seed) {
  if (players < 2 || players > LL_MAX_P) CW_FATAL("lampline: %d players (2..4)", players);
  ll_use_map(map);
  memset(s, 0, sizeof *s);
  s->players = (int16_t)players;
  s->map = (int16_t)map;
  cw_rng r;
  cw_rng_seed(&r, seed);
  s->start_seat = (int16_t)cw_rng_int(&r, 0, players - 1);
  s->deck[LL_ENGINE] = LL_ENGINES;
  for (int c = 1; c < LL_NCOL; c++) s->deck[c] = LL_PER_COLOUR;
  for (int i = 0; i < LL_MAX_ROUTE; i++) s->owner[i] = -1;
  for (int p = 0; p < LL_MAX_P; p++)
    for (int k = 0; k < LL_STATIONS; k++) s->station[p][k] = -1, s->borrow[p][k] = -1;
  for (int k = 0; k < 3; k++) s->tun_card[k] = -1;
  s->tun_route = -1;
  for (int p = 0; p < players; p++) {
    s->trains[p] = (int16_t)LL_MAP->trains;
    for (int k = 0; k < LL_HAND_START; k++) {
      int c = rng_pick(&r, s->deck);
      s->deck[c]--, s->hand[p][c]++;
    }
  }
  for (int k = 0; k < LL_MARKET; k++) {
    int c = rng_pick(&r, s->deck);
    s->deck[c]--, s->market[k] = (uint8_t)c;
  }
  /* three engines face up at the start: lay out again (at most three times) */
  for (int w = 0; w < 3 && market_engines(s) >= 3; w++)
    for (int k = 0; k < LL_MARKET; k++) {
      s->disc[s->market[k]]++;
      int c = rng_pick(&r, s->deck);
      s->deck[c]--, s->market[k] = (uint8_t)c;
    }
  /* opening tickets: one long and three ordinary each; the long ones not dealt leave the game */
  int longs[LL_MAX_TICKET], nl = 0, norms[LL_MAX_TICKET], nn = 0;
  for (int t = 0; t < NTICKET; t++) {
    if (TICKET(t).is_long) longs[nl++] = t;
    else norms[nn++] = t;
  }
  for (int t = 0; t < NTICKET; t++) s->tk[t] = TICKET(t).is_long ? LL_TK_OUT : LL_TK_PILE;
  for (int i = 0; i < players; i++) {
    int p = (s->start_seat + i) % players;
    int k = cw_rng_int(&r, 0, nl - 1);
    s->tk[longs[k]] = (uint8_t)(LL_TK_OFFER + p);
    longs[k] = longs[--nl];
    for (int j = 0; j < 3; j++) {
      k = cw_rng_int(&r, 0, nn - 1);
      s->tk[norms[k]] = (uint8_t)(LL_TK_OFFER + p);
      norms[k] = norms[--nn];
    }
  }
  s->phase = LL_PH_KEEP0;
  s->cur = s->start_seat;
  s->ch = LL_CH_NONE;
}

/* ── claims ────────────────────────────────────────────────────────── */

bool ll_route_open(const ll_state *s, int p, int route) {
  if (route < 0 || route >= NROUTE || s->owner[route] >= 0) return false;
  int tw = R(route).twin;
  if (tw >= 0 && s->owner[tw] >= 0 && (s->players < 4 || s->owner[tw] == p)) return false;
  return true;
}

bool ll_claim_pay(const ll_state *s, int p, int route, int colour, int *col_cards, int *engines) {
  if (!ll_route_open(s, p, route) || colour < 0 || colour >= LL_NCOL) return false;
  const ll_route *r = &R(route);
  if (s->trains[p] < r->len) return false;
  if (r->colour != 0 && colour != 0 && colour != r->colour) return false;
  int need = r->len, e = r->engines, cc = 0, en;
  if (colour == 0) {
    en = need;
  } else {
    cc = s->hand[p][colour] < need - e ? s->hand[p][colour] : need - e;
    if (cc <= 0) return false; /* paying all engines is colour 0 */
    en = need - cc;
  }
  if (s->hand[p][LL_ENGINE] < en) return false;
  if (col_cards) *col_cards = cc;
  if (engines) *engines = en;
  return true;
}

bool ll_station_pay(const ll_state *s, int p, int colour, int *col_cards, int *engines) {
  int cost = ll_station_cost(s, p), cc, en;
  if (cost <= 0 || colour < 0 || colour >= LL_NCOL) return false;
  if (colour == 0) {
    if (s->hand[p][LL_ENGINE] < cost) return false;
    cc = 0, en = cost;
  } else {
    cc = s->hand[p][colour] < cost ? s->hand[p][colour] : cost;
    if (cc <= 0 || s->hand[p][LL_ENGINE] < cost - cc) return false;
    en = cost - cc;
  }
  if (col_cards) *col_cards = cc;
  if (engines) *engines = en;
  return true;
}

static void complete_claim(ll_state *s, int p, int route) {
  s->owner[route] = (int8_t)p;
  s->trains[p] -= R(route).len;
  s->score[p] += (int16_t)ll_route_points(R(route).len);
}

/* ── the end ───────────────────────────────────────────────────────── */

static int uf_find(int *u, int x) {
  while (u[x] != x) x = u[x] = u[u[x]];
  return x;
}
/* tickets joined by p's routes plus the given borrowed routes: points and count */
static int tickets_with(const ll_state *s, int p, const int8_t *borrow, int *joined) {
  int u[LL_MAX_CITY];
  for (int i = 0; i < NCITY; i++) u[i] = i;
  for (int r = 0; r < NROUTE; r++)
    if (s->owner[r] == p) u[uf_find(u, R(r).a)] = uf_find(u, R(r).b);
  if (borrow)
    for (int k = 0; k < LL_STATIONS; k++)
      if (borrow[k] >= 0) u[uf_find(u, R(borrow[k]).a)] = uf_find(u, R(borrow[k]).b);
  int pts = 0, n = 0;
  for (int t = 0; t < NTICKET; t++) {
    if (s->tk[t] != LL_TK_HELD + p) continue;
    bool ok = uf_find(u, TICKET(t).a) == uf_find(u, TICKET(t).b);
    pts += ok ? TICKET(t).value : -TICKET(t).value;
    n += ok;
  }
  if (joined) *joined = n;
  return pts;
}
bool ll_ticket_joined(const ll_state *s, int p, int t) {
  int u[LL_MAX_CITY];
  for (int i = 0; i < NCITY; i++) u[i] = i;
  for (int r = 0; r < NROUTE; r++)
    if (s->owner[r] == p) u[uf_find(u, R(r).a)] = uf_find(u, R(r).b);
  for (int k = 0; k < LL_STATIONS; k++)
    if (s->borrow[p][k] >= 0) u[uf_find(u, R(s->borrow[p][k]).a)] = uf_find(u, R(s->borrow[p][k]).b);
  return uf_find(u, TICKET(t).a) == uf_find(u, TICKET(t).b);
}

/* the longest trail (no route twice) over p's routes */
static int trail(const ll_state *s, int p, int city, uint8_t *used) {
  int best = 0;
  for (int r = 0; r < NROUTE; r++) {
    if (s->owner[r] != p || used[r]) continue;
    int o = R(r).a == city ? R(r).b : R(r).b == city ? R(r).a : -1;
    if (o < 0) continue;
    used[r] = 1;
    int v = R(r).len + trail(s, p, o, used);
    used[r] = 0;
    if (v > best) best = v;
  }
  return best;
}
int ll_longest_line(const ll_state *s, int p) {
  uint8_t used[LL_MAX_ROUTE] = { 0 };
  int best = 0;
  for (int c = 0; c < NCITY; c++) {
    int v = trail(s, p, c, used);
    if (v > best) best = v;
  }
  return best;
}

/* each station lends one route of another company at its city: the choice that scores p's tickets best */
static void best_borrow(const ll_state *s, int p, int8_t *out) {
  int opts[LL_STATIONS][16], no[LL_STATIONS] = { 0 };
  for (int k = 0; k < LL_STATIONS; k++) {
    out[k] = -1;
    int c = s->station[p][k];
    if (c < 0) continue;
    for (int r = 0; r < NROUTE && no[k] < 15; r++)
      if (s->owner[r] >= 0 && s->owner[r] != p && (R(r).a == c || R(r).b == c)) opts[k][no[k]++] = r;
  }
  int best = -1000000, idx[LL_STATIONS] = { 0 };
  int8_t pick[LL_STATIONS];
  for (;;) {
    for (int k = 0; k < LL_STATIONS; k++) pick[k] = (int8_t)(idx[k] < no[k] ? opts[k][idx[k]] : -1);
    int v = tickets_with(s, p, pick, NULL);
    if (v > best) best = v, memcpy(out, pick, LL_STATIONS);
    int k = 0;
    while (k < LL_STATIONS) { /* each station: one of its routes or none (index no[k]) */
      if (++idx[k] <= no[k]) break;
      idx[k] = 0;
      k++;
    }
    if (k == LL_STATIONS) break;
  }
}

static void finish(ll_state *s) {
  int line[LL_MAX_P], top = 0;
  for (int p = 0; p < s->players; p++) {
    line[p] = ll_longest_line(s, p);
    if (line[p] > top) top = line[p];
  }
  for (int p = 0; p < s->players; p++) {
    best_borrow(s, p, s->borrow[p]);
    int joined = 0;
    s->fin_tickets[p] = (int16_t)tickets_with(s, p, s->borrow[p], &joined);
    s->fin_joined[p] = (int16_t)joined;
    s->fin_line[p] = (int16_t)line[p];
    s->fin_bonus[p] = (int16_t)(top > 0 && line[p] == top ? LL_LONG_BONUS : 0);
    s->fin_stations[p] = (int16_t)((LL_STATIONS - s->stations_built[p]) * LL_STATION_PTS);
    s->score[p] += s->fin_tickets[p] + s->fin_bonus[p] + s->fin_stations[p];
  }
  s->phase = LL_PH_OVER;
  s->ch = LL_CH_NONE;
  s->result = (int16_t)ll_winner(s);
}

int ll_winner(const ll_state *s) {
  int w = 0;
  for (int p = 1; p < s->players; p++) {
    int a = s->score[p], b = s->score[w];
    if (a != b ? a > b : s->fin_joined[p] != s->fin_joined[w] ? s->fin_joined[p] > s->fin_joined[w] : s->fin_line[p] > s->fin_line[w]) w = p;
  }
  return w;
}

static void end_turn(ll_state *s) {
  s->draws = 0;
  s->wipes = 0;
  s->turns++;
  if (s->last_round) {
    if (--s->final_left <= 0) {
      finish(s);
      return;
    }
  } else if (s->trains[s->cur] <= 2) {
    s->last_round = 1;
    s->final_left = s->players;
  }
  s->cur = (int16_t)((s->cur + 1) % s->players);
  s->phase = LL_PH_TURN;
}

/* ── moves ─────────────────────────────────────────────────────────── */

int ll_turn(const void *state, void *user) {
  (void)user;
  const ll_state *s = state;
  if (s->phase == LL_PH_OVER) return s->cur;
  if (s->ch != LL_CH_NONE) return BK_CHANCE;
  return s->cur;
}
bool ll_terminal(const void *state, void *user) {
  (void)user;
  return ((const ll_state *)state)->phase == LL_PH_OVER;
}

static bool can_second(const ll_state *s) {
  if (sum9(s->deck) + sum9(s->disc) > 0) return true;
  for (int k = 0; k < LL_MARKET; k++)
    if (s->market[k] != LL_SLOT_EMPTY && s->market[k] != LL_ENGINE) return true;
  return false;
}
static bool pay_cards(const ll_state *s, int p, int n, int colour, int *cc, int *en) {
  if (colour == 0) {
    if (s->hand[p][LL_ENGINE] < n) return false;
    *cc = 0, *en = n;
    return true;
  }
  int c = s->hand[p][colour] < n ? s->hand[p][colour] : n;
  if (c <= 0 || s->hand[p][LL_ENGINE] < n - c) return false;
  *cc = c, *en = n - c;
  return true;
}

static int list_moves(const ll_state *s, bk_move *out, int cap) {
  int n = 0, p = s->cur;
#define ADD(m) do { if (n >= cap) CW_FATAL("lampline: more than %d moves", cap); out[n++] = (m); } while (0)
  if (s->phase == LL_PH_OVER || s->ch != LL_CH_NONE) return 0;
  if (s->phase == LL_PH_KEEP0 || s->phase == LL_PH_KEEP) {
    int off[LL_MAX_TICKET], k = ll_offered(s, off, LL_MAX_TICKET);
    for (int i = 0; i < k; i++) ADD(bk_move_pack(LL_M_KEEP, off[i], 0, 0, 0, 0, 0, 0));
    if (k - 1 + s->kept_now >= ll_min_keep(s))
      for (int i = 0; i < k; i++) ADD(bk_move_pack(LL_M_RETURN, off[i], 0, 0, 0, 0, 0, 0));
    return n;
  }
  if (s->phase == LL_PH_PAY) {
    for (int c = 0; c < LL_NCOL; c++)
      if (s->pay_kind == LL_PAY_CLAIM ? ll_claim_pay(s, p, s->pay_target, c, NULL, NULL) : ll_station_pay(s, p, c, NULL, NULL))
        ADD(bk_move_pack(LL_M_PAY, c, 0, 0, 0, 0, 0, 0));
    ADD(bk_move_pack(LL_M_CANCEL, 0, 0, 0, 0, 0, 0, 0));
    return n;
  }
  if (s->phase == LL_PH_TUNNEL) {
    int cc, en;
    if (pay_cards(s, p, s->tun_extra, s->tun_col, &cc, &en)) ADD(bk_move_pack(LL_M_TUNNEL_PAY, 0, 0, 0, 0, 0, 0, 0));
    ADD(bk_move_pack(LL_M_TUNNEL_DROP, 0, 0, 0, 0, 0, 0, 0));
    return n;
  }
  bool first = s->phase == LL_PH_TURN;
  for (int k = 0; k < LL_MARKET; k++)
    if (s->market[k] != LL_SLOT_EMPTY && (first || s->market[k] != LL_ENGINE)) ADD(bk_move_pack(LL_M_TAKE, k, 0, 0, 0, 0, 0, 0));
  if (sum9(s->deck) + sum9(s->disc) > 0) ADD(bk_move_pack(LL_M_DECK, 0, 0, 0, 0, 0, 0, 0));
  if (!first) return n;
  for (int r = 0; r < NROUTE; r++) {
    if (!ll_route_open(s, p, r)) continue;
    for (int c = 0; c < LL_NCOL; c++)
      if (ll_claim_pay(s, p, r, c, NULL, NULL)) {
        ADD(bk_move_pack(LL_M_CLAIM, r, 0, 0, 0, 0, 0, 0));
        break;
      }
  }
  if (ll_tickets_left(s) > 0) ADD(bk_move_pack(LL_M_TICKETS, 0, 0, 0, 0, 0, 0, 0));
  bool can_station = false;
  for (int c = 0; c < LL_NCOL && !can_station; c++) can_station = ll_station_pay(s, p, c, NULL, NULL);
  if (can_station)
    for (int city = 0; city < NCITY; city++)
      if (ll_station_at(s, city) < 0) ADD(bk_move_pack(LL_M_STATION, city, 0, 0, 0, 0, 0, 0));
  if (n == 0) ADD(bk_move_pack(LL_M_PASS, 0, 0, 0, 0, 0, 0, 0));
  return n;
#undef ADD
}
int ll_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  return list_moves(state, out, cap);
}

int ll_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user) {
  (void)user;
  const ll_state *s = state;
  int n = 0;
  if (s->ch == LL_CH_DRAW || s->ch == LL_CH_MARKET || s->ch == LL_CH_TUNNEL) {
    for (int c = 0; c < LL_NCOL && n < cap; c++)
      if (s->deck[c]) out[n] = bk_move_pack(LL_M_CARD, c, 0, 0, 0, 0, 0, 0), weight[n] = s->deck[c], n++;
  } else if (s->ch == LL_CH_OFFER) {
    bool pile = false;
    for (int t = 0; t < NTICKET; t++) pile |= s->tk[t] == LL_TK_PILE;
    for (int t = 0; t < NTICKET && n < cap; t++)
      if (s->tk[t] == (pile ? LL_TK_PILE : LL_TK_UNDER)) out[n] = bk_move_pack(LL_M_TICKET, t, 0, 0, 0, 0, 0, 0), weight[n] = 1, n++;
  }
  return n;
}

static void tunnel_resolve(ll_state *s) {
  s->ch = LL_CH_NONE;
  /* the turned cards that ask one more: the colour paid (any colour paid with engines only: engines only) or an engine */
  int extra = 0;
  for (int k = 0; k < s->tun_shown; k++) {
    int c = s->tun_card[k];
    extra += c == LL_ENGINE || (s->tun_col != 0 && c == s->tun_col);
  }
  s->tun_extra = (int16_t)extra;
  if (extra == 0) {
    s->disc[s->tun_col] += (uint8_t)s->tun_paid_col, s->disc[LL_ENGINE] += (uint8_t)s->tun_paid_eng;
    for (int k = 0; k < s->tun_shown; k++) s->disc[s->tun_card[k]]++;
    complete_claim(s, s->cur, s->tun_route);
    s->ev[0] = LL_EV_CLAIM, s->ev[1] = s->tun_route, s->ev[2] = s->tun_col, s->ev[3] = 0;
    s->tun_route = -1;
    end_turn(s);
  } else {
    s->phase = LL_PH_TUNNEL;
    s->ch = LL_CH_NONE;
  }
}

void ll_apply(void *state, bk_move m, void *user) {
  (void)user;
  ll_state *s = state;
  if (s->map != ll_map_active) CW_FATAL("lampline: a state of map %d with map %d active", s->map, ll_map_active);
  int kind = bk_move_field(m, 0), a = bk_move_field(m, 1), b = bk_move_field(m, 2), p = s->cur;
  if (kind >= LL_M_CARD) {
    if (s->ch == LL_CH_OFFER) {
      if (kind != LL_M_TICKET || a >= NTICKET || (s->tk[a] != LL_TK_PILE && s->tk[a] != LL_TK_UNDER)) CW_FATAL("lampline: a bad ticket outcome");
      s->tk[a] = (uint8_t)(LL_TK_OFFER + p);
      if (--s->offer_left <= 0 || ll_tickets_left(s) == 0) s->ch = LL_CH_NONE, s->offer_left = 0;
      return;
    }
    if (kind != LL_M_CARD || a >= LL_NCOL || !s->deck[a]) CW_FATAL("lampline: a card outcome of an empty colour (%d)", a);
    s->deck[a]--;
    if (s->ch == LL_CH_DRAW) {
      s->hand[p][a]++;
      s->ev[0] = LL_EV_DRAW, s->ev[1] = a, s->ev[2] = s->draws, s->ev[3] = 0;
      restock(s);
      s->ch = LL_CH_NONE;
      if (s->draws >= 2 || !can_second(s)) end_turn(s);
      else s->phase = LL_PH_DRAW2;
    } else if (s->ch == LL_CH_MARKET) {
      int k = market_empty(s);
      if (k < 0) CW_FATAL("lampline: a market card with no empty slot");
      s->market[k] = (uint8_t)a;
      market_settle(s);
      if (s->ch == LL_CH_NONE && s->phase == LL_PH_DRAW2 && !can_second(s)) end_turn(s);
    } else if (s->ch == LL_CH_TUNNEL) {
      s->tun_card[s->tun_shown++] = (int8_t)a;
      restock(s);
      if (s->tun_shown >= 3 || sum9(s->deck) == 0) tunnel_resolve(s);
    } else {
      CW_FATAL("lampline: a card outcome with no chance pending");
    }
    return;
  }
  s->moves_played++;
  switch (kind) {
  case LL_M_TAKE: {
    int c = s->market[a];
    if (a >= LL_MARKET || c == LL_SLOT_EMPTY || (s->phase == LL_PH_DRAW2 && c == LL_ENGINE)) CW_FATAL("lampline: an illegal take");
    s->hand[p][c]++;
    s->market[a] = LL_SLOT_EMPTY;
    s->draws += (s->phase == LL_PH_TURN && c == LL_ENGINE) ? 2 : 1;
    s->ev[0] = LL_EV_TAKE, s->ev[1] = c, s->ev[2] = a, s->ev[3] = 0;
    s->wipes = 0;
    if (s->draws >= 2) {
      market_settle(s); /* the refill is chance; the turn ends after it */
      end_turn(s);       /* (the phase moves on; the refill still resolves before the next seat thinks) */
    } else {
      s->phase = LL_PH_DRAW2;
      market_settle(s);
      if (s->ch == LL_CH_NONE && !can_second(s)) end_turn(s);
    }
    break;
  }
  case LL_M_DECK:
    restock(s);
    s->draws++;
    s->ch = LL_CH_DRAW;
    break;
  case LL_M_CLAIM:
  case LL_M_STATION:
    if (s->phase != LL_PH_TURN) CW_FATAL("lampline: a claim or station outside the turn's choice");
    s->phase = LL_PH_PAY;
    s->pay_kind = kind == LL_M_CLAIM ? LL_PAY_CLAIM : LL_PAY_STATION;
    s->pay_target = (int16_t)a;
    break;
  case LL_M_CANCEL:
    if (s->phase != LL_PH_PAY) CW_FATAL("lampline: nothing to go back from");
    s->phase = LL_PH_TURN, s->pay_kind = 0, s->pay_target = 0;
    break;
  case LL_M_PAY:
    if (s->phase != LL_PH_PAY) CW_FATAL("lampline: a payment with nothing to pay");
    b = a, a = s->pay_target;
    s->phase = LL_PH_TURN;
    if (s->pay_kind == LL_PAY_STATION) {
      s->pay_kind = 0, s->pay_target = 0;
      int cc, en;
      if (ll_station_at(s, a) >= 0 || !ll_station_pay(s, p, b, &cc, &en)) CW_FATAL("lampline: an illegal station");
      s->hand[p][b] -= (uint8_t)cc, s->hand[p][LL_ENGINE] -= (uint8_t)en;
      s->disc[b] += (uint8_t)cc, s->disc[LL_ENGINE] += (uint8_t)en;
      s->station[p][s->stations_built[p]++] = (int8_t)a;
      s->ev[0] = LL_EV_STATION, s->ev[1] = a, s->ev[2] = b, s->ev[3] = 0;
      end_turn(s);
      break;
    }
    s->pay_kind = 0, s->pay_target = 0;
    {
    int cc, en;
    if (!ll_claim_pay(s, p, a, b, &cc, &en)) CW_FATAL("lampline: an illegal claim");
    s->hand[p][b] -= (uint8_t)cc, s->hand[p][LL_ENGINE] -= (uint8_t)en;
    if (R(a).kind == LL_ROUTE_TUNNEL) {
      s->tun_route = (int16_t)a, s->tun_col = (int16_t)b, s->tun_paid_col = (int16_t)cc, s->tun_paid_eng = (int16_t)en;
      s->tun_shown = 0, s->tun_extra = 0;
      for (int k = 0; k < 3; k++) s->tun_card[k] = -1;
      restock(s);
      if (sum9(s->deck) == 0) tunnel_resolve(s);
      else s->ch = LL_CH_TUNNEL;
    } else {
      s->disc[b] += (uint8_t)cc, s->disc[LL_ENGINE] += (uint8_t)en;
      complete_claim(s, p, a);
      s->ev[0] = LL_EV_CLAIM, s->ev[1] = a, s->ev[2] = b, s->ev[3] = 0;
      end_turn(s);
    }
    break;
  }
  case LL_M_TUNNEL_PAY: {
    int cc, en;
    if (s->phase != LL_PH_TUNNEL || !pay_cards(s, p, s->tun_extra, s->tun_col, &cc, &en)) CW_FATAL("lampline: an illegal tunnel payment");
    s->hand[p][s->tun_col] -= (uint8_t)cc, s->hand[p][LL_ENGINE] -= (uint8_t)en;
    s->disc[s->tun_col] += (uint8_t)(cc + s->tun_paid_col), s->disc[LL_ENGINE] += (uint8_t)(en + s->tun_paid_eng);
    for (int k = 0; k < s->tun_shown; k++) s->disc[s->tun_card[k]]++;
    complete_claim(s, p, s->tun_route);
    s->ev[0] = LL_EV_CLAIM, s->ev[1] = s->tun_route, s->ev[2] = s->tun_col, s->ev[3] = s->tun_extra;
    s->tun_route = -1;
    end_turn(s);
    break;
  }
  case LL_M_TUNNEL_DROP:
    if (s->phase != LL_PH_TUNNEL) CW_FATAL("lampline: no tunnel to give up");
    s->hand[p][s->tun_col] += (uint8_t)s->tun_paid_col, s->hand[p][LL_ENGINE] += (uint8_t)s->tun_paid_eng;
    for (int k = 0; k < s->tun_shown; k++) s->disc[s->tun_card[k]]++;
    s->ev[0] = LL_EV_TUNNEL_FAIL, s->ev[1] = s->tun_route, s->ev[2] = s->tun_extra, s->ev[3] = 0;
    s->tun_route = -1;
    end_turn(s);
    break;
  case LL_M_TICKETS:
    s->phase = LL_PH_KEEP;
    s->kept_now = 0;
    s->offer_left = 3;
    s->ch = LL_CH_OFFER;
    s->ev[0] = LL_EV_TICKETS, s->ev[1] = s->ev[2] = s->ev[3] = 0;
    break;
  case LL_M_KEEP:
  case LL_M_RETURN: {
    if (a >= NTICKET || s->tk[a] != LL_TK_OFFER + p) CW_FATAL("lampline: ticket %d is not on offer", a);
    if (kind == LL_M_KEEP) {
      s->tk[a] = (uint8_t)(LL_TK_HELD + p);
      s->kept_now++;
    } else {
      s->tk[a] = s->phase == LL_PH_KEEP0 && TICKET(a).is_long ? LL_TK_OUT : LL_TK_UNDER;
    }
    s->ev[0] = LL_EV_KEEP, s->ev[1] = a, s->ev[2] = kind == LL_M_KEEP, s->ev[3] = 0;
    int off[LL_MAX_TICKET];
    if (ll_offered(s, off, LL_MAX_TICKET) == 0) {
      s->kept_now = 0;
      if (s->phase == LL_PH_KEEP0) {
        s->cur = (int16_t)((s->cur + 1) % s->players);
        if (s->cur == s->start_seat) s->phase = LL_PH_TURN;
      } else {
        end_turn(s);
      }
    }
    break;
  }
  case LL_M_PASS:
    s->ev[0] = LL_EV_PASS, s->ev[1] = s->ev[2] = s->ev[3] = 0;
    end_turn(s);
    break;
  default: CW_FATAL("lampline: move kind %d", kind);
  }
}

void ll_label(const void *state, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const ll_state *s = state;
  int kind = bk_move_field(m, 0), a = bk_move_field(m, 1), b = bk_move_field(m, 2);
  switch (kind) {
  case LL_M_TAKE: snprintf(buf, cap, "take the %s card", s->market[a] == LL_SLOT_EMPTY ? "?" : ll_colour_name(s->market[a])); break;
  case LL_M_DECK: snprintf(buf, cap, "draw from the deck"); break;
  case LL_M_CLAIM: snprintf(buf, cap, "claim %s to %s", LL_MAP->city[R(a).a].name, LL_MAP->city[R(a).b].name); break;
  case LL_M_PAY: snprintf(buf, cap, "pay with %s", a ? ll_colour_name(a) : "engines only"); break;
  case LL_M_CANCEL: snprintf(buf, cap, "back"); break;
  case LL_M_TICKETS: snprintf(buf, cap, "draw tickets"); break;
  case LL_M_KEEP: snprintf(buf, cap, "keep %s to %s", LL_MAP->city[TICKET(a).a].name, LL_MAP->city[TICKET(a).b].name); break;
  case LL_M_RETURN: snprintf(buf, cap, "send back %s to %s", LL_MAP->city[TICKET(a).a].name, LL_MAP->city[TICKET(a).b].name); break;
  case LL_M_STATION: snprintf(buf, cap, "station in %s", LL_MAP->city[a].name); break;
  case LL_M_TUNNEL_PAY: snprintf(buf, cap, "pay the tunnel"); break;
  case LL_M_TUNNEL_DROP: snprintf(buf, cap, "give the tunnel up"); break;
  case LL_M_PASS: snprintf(buf, cap, "pass"); break;
  case LL_M_CARD: snprintf(buf, cap, "a %s card", ll_colour_name(a)); break;
  case LL_M_TICKET: snprintf(buf, cap, "ticket %s to %s", LL_MAP->city[TICKET(a).a].name, LL_MAP->city[TICKET(a).b].name); break;
  default: snprintf(buf, cap, "move %d", kind);
  }
}

/* ── evaluation ────────────────────────────────────────────────────── */

void ll_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) {
  (void)user;
  const ll_state *s = state;
  for (int p = 0; p < BK_MAX_SEATS; p++) score[p] = 0;
  if (s->phase == LL_PH_OVER) {
    int w = ll_winner(s);
    for (int p = 0; p < s->players; p++) score[p] = p == w ? BK_WIN - (float)s->moves_played : BK_LOSS + (float)s->score[p];
    return;
  }
  for (int p = 0; p < s->players; p++) score[p] = ll_outlook(s, p);
}

void ll_game(bk_game *g, int players) {
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(ll_state);
  g->moves = ll_moves;
  g->apply = ll_apply;
  g->turn = ll_turn;
  g->terminal = ll_terminal;
  g->evaluate = ll_evaluate;
  g->outcomes = ll_outcomes;
}
