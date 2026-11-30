/* Lampline: the CPU's planner (see ll_search_game in rules.h). Pure, like the rules. */
#include <math.h>
#include <string.h>

#include "rules.h"

#define R(i) (LL_MAP->route[i])
#define NROUTE (LL_MAP->nroute)
#define NCITY (LL_MAP->ncity)
#define NTICKET (LL_MAP->nticket)
#define TICKET(i) (LL_MAP->ticket[i])

/* a company's plan: for each ticket it holds, the cheapest way to join it (in cars still to lay; a rival's route
 * counts as a station's borrowing while stations remain), and the cards those ways ask for */
typedef struct plan {
  float cost[LL_MAX_TICKET];
  uint8_t edges[LL_MAX_TICKET]; /* routes still to claim on the way */
  uint8_t on_path[LL_MAX_ROUTE];  /* 1 a free route on some way, 2 a rival's route a station would lend */
  uint8_t demand[LL_NCOL];        /* cars by colour still to pay (0: engines a ferry asks) */
  uint8_t grey;                   /* cars of grey routes */
} plan;

#define CACHE 2048
static struct { uint64_t key; int map; plan pl; } cache[CACHE];

static float edge_cost(const ll_state *s, int p, int r, bool *rival) {
  *rival = false;
  int o = s->owner[r], tw = R(r).twin;
  if (o == p || (tw >= 0 && s->owner[tw] == p)) return 0;
  if (ll_route_open(s, p, r)) return (float)R(r).len + (R(r).kind == LL_ROUTE_TUNNEL ? 0.6f : 0) + 0.4f * (float)R(r).engines;
  if (o < 0) return -1; /* shut by its twin; the twin is tried on its own */
  /* a rival's: a station at either end lends it (once built), or one still to build */
  for (int k = 0; k < LL_STATIONS; k++)
    if (s->station[p][k] >= 0 && (s->station[p][k] == R(r).a || s->station[p][k] == R(r).b)) { *rival = true; return 0.5f; }
  if (s->stations_built[p] < LL_STATIONS) { *rival = true; return 4.0f + (float)s->stations_built[p]; }
  return -1;
}

static void make_plan(const ll_state *s, int p, plan *pl) {
  uint8_t key_buf[LL_MAX_ROUTE + LL_MAX_P * LL_STATIONS + LL_MAX_TICKET + 4];
  memcpy(key_buf, s->owner, LL_MAX_ROUTE);
  memcpy(key_buf + LL_MAX_ROUTE, s->station, sizeof s->station);
  for (int t = 0; t < LL_MAX_TICKET; t++) key_buf[LL_MAX_ROUTE + sizeof s->station + t] = s->tk[t] == LL_TK_HELD + p;
  key_buf[sizeof key_buf - 4] = (uint8_t)p;
  key_buf[sizeof key_buf - 3] = (uint8_t)s->stations_built[p];
  key_buf[sizeof key_buf - 2] = (uint8_t)s->players;
  key_buf[sizeof key_buf - 1] = (uint8_t)s->map;
  uint64_t key = cw_hash_bytes(key_buf, sizeof key_buf, 0x1a3b) | 1;
  int slot = (int)(key % CACHE);
  if (cache[slot].key == key && cache[slot].map == s->map) {
    *pl = cache[slot].pl;
    return;
  }
  memset(pl, 0, sizeof *pl);
  float w[LL_MAX_ROUTE];
  bool riv[LL_MAX_ROUTE];
  for (int r = 0; r < NROUTE; r++) w[r] = edge_cost(s, p, r, &riv[r]);
  uint8_t claimed[LL_MAX_ROUTE] = { 0 }; /* routes some earlier ticket's way already counts */
  for (int t = 0; t < NTICKET; t++) {
    if (s->tk[t] != LL_TK_HELD + p) continue;
    float d[LL_MAX_CITY];
    int via[LL_MAX_CITY];
    bool done[LL_MAX_CITY] = { false };
    for (int c = 0; c < NCITY; c++) d[c] = 1e9f, via[c] = -1;
    d[TICKET(t).a] = 0;
    for (;;) {
      int u = -1;
      for (int c = 0; c < NCITY; c++)
        if (!done[c] && d[c] < 1e8f && (u < 0 || d[c] < d[u])) u = c;
      if (u < 0 || u == TICKET(t).b) break;
      done[u] = true;
      for (int r = 0; r < NROUTE; r++) {
        if (w[r] < 0) continue;
        int v = R(r).a == u ? R(r).b : R(r).b == u ? R(r).a : -1;
        if (v < 0 || done[v]) continue;
        float c = w[r] * (claimed[r] ? 0 : 1);
        if (d[u] + c < d[v]) d[v] = d[u] + c, via[v] = r;
      }
    }
    if (d[TICKET(t).b] >= 1e8f) {
      pl->cost[t] = 99;
      continue;
    }
    pl->cost[t] = d[TICKET(t).b];
    int edges = 0;
    for (int c = TICKET(t).b; c != TICKET(t).a && via[c] >= 0;) {
      int r = via[c];
      if (w[r] > 0 && !claimed[r]) {
        claimed[r] = 1;
        edges++;
        if (riv[r]) pl->on_path[r] = 2;
        else {
          pl->on_path[r] = 1;
          if (R(r).colour) pl->demand[R(r).colour] += (uint8_t)(R(r).len - R(r).engines);
          else pl->grey += (uint8_t)(R(r).len - R(r).engines);
          pl->demand[LL_ENGINE] += (uint8_t)R(r).engines;
        }
      }
      c = R(r).a == c ? R(r).b : R(r).a;
    }
    pl->edges[t] = (uint8_t)edges;
  }
  cache[slot].key = key, cache[slot].map = s->map, cache[slot].pl = *pl;
}

/* turns p still has, about */
static float turns_left(const ll_state *s, int p) {
  if (s->phase == LL_PH_OVER) return 0;
  if (s->last_round) {
    /* the next final_left turns, from the seat to move */
    int k = (p - s->cur + s->players) % s->players;
    return k < s->final_left ? 1.0f : 0.0f;
  }
  int mint = 99;
  for (int q = 0; q < s->players; q++) mint = s->trains[q] < mint ? s->trains[q] : mint;
  return 1.0f + (float)(mint - 2 > 0 ? mint - 2 : 0) / 1.7f;
}

static float sigmoid(float x) { return 1.0f / (1.0f + expf(-x)); }

/* the cards in hand that pay the plan's ways, and the rest */
static void card_use(const ll_state *s, int p, const plan *pl, int *useful, int *spare) {
  int u = 0, left[LL_NCOL];
  for (int c = 1; c < LL_NCOL; c++) {
    int k = s->hand[p][c] < pl->demand[c] ? s->hand[p][c] : pl->demand[c];
    u += k;
    left[c] = s->hand[p][c] - k;
  }
  /* grey cars: the biggest leftover piles first */
  int g = pl->grey;
  while (g > 0) {
    int best = -1;
    for (int c = 1; c < LL_NCOL; c++)
      if (left[c] > 0 && (best < 0 || left[c] > left[best])) best = c;
    if (best < 0) break;
    int k = left[best] < g ? left[best] : g;
    u += k, g -= k, left[best] -= k;
  }
  int sp = 0;
  for (int c = 1; c < LL_NCOL; c++) sp += left[c];
  *useful = u + s->hand[p][LL_ENGINE];
  *spare = sp;
}

float ll_outlook(const ll_state *s, int p) {
  plan pl;
  make_plan(s, p, &pl);
  float H = turns_left(s, p);
  int useful, spare;
  card_use(s, p, &pl, &useful, &spare);
  float v = (float)s->score[p];
  /* tickets, cheapest first: each one's chance to be joined in the turns and trains left */
  int order[LL_MAX_TICKET], n = 0;
  for (int t = 0; t < NTICKET; t++)
    if (s->tk[t] == LL_TK_HELD + p) order[n++] = t;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && pl.cost[order[j]] < pl.cost[order[j - 1]]; j--) {
      int x = order[j];
      order[j] = order[j - 1], order[j - 1] = x;
    }
  float cars = 0, turns = 0;
  int cards = useful;
  for (int i = 0; i < n; i++) {
    int t = order[i];
    float val = (float)TICKET(t).value;
    if (pl.cost[t] <= 0.01f) { v += val; continue; }
    if (pl.cost[t] >= 98) { v -= val; continue; }
    cars += pl.cost[t];
    int need = (int)ceilf(pl.cost[t]);
    int from_hand = cards < need ? cards : need;
    cards -= from_hand;
    turns += (float)(need - from_hand) / 2.0f + (float)pl.edges[t];
    float pj = sigmoid((H - turns) / 1.6f);
    if (cars > (float)s->trains[p] + 0.5f) pj *= 0.1f;
    v += val * (2.0f * pj - 1.0f);
  }
  /* cards: those that pay a way are nearly cars on the board; the rest are worth less, less still near the end */
  v += (float)useful * 0.9f + (float)spare * (H > 4 ? 0.4f : 0.15f);
  /* stations not built are worth 4 at the end */
  v += (float)(LL_STATIONS - s->stations_built[p]) * LL_STATION_PTS;
  /* a second card still to draw */
  if (s->phase == LL_PH_DRAW2 && s->cur == p && s->ch == LL_CH_NONE) v += 0.75f;
  if (s->ch == LL_CH_DRAW && s->cur == p) v += 0.75f;
  return v;
}

/* ── the planner ───────────────────────────────────────────────────── */

typedef struct level_cfg { int level; float rival; } level_cfg;
static level_cfg LEVELS[3] = { { 0, 0.0f }, { 1, 0.0f }, { 2, 0.3f } };

static bool plan_terminal(const void *state, void *user) {
  (void)user;
  const ll_state *s = state;
  return s->phase == LL_PH_OVER || s->ch == LL_CH_OFFER || s->ch == LL_CH_TUNNEL;
}

/* a draw of tickets, before they show: worth taking with turns and trains to spare */
static float ticket_draw_value(const ll_state *s, int p) {
  plan pl;
  make_plan(s, p, &pl);
  float need = 0, turns = 0;
  for (int t = 0; t < NTICKET; t++)
    if (s->tk[t] == LL_TK_HELD + p && pl.cost[t] > 0.01f && pl.cost[t] < 98) need += pl.cost[t], turns += pl.cost[t] / 2.0f + pl.edges[t];
  float spare_turns = turns_left(s, p) - turns, spare_trains = (float)s->trains[p] - need;
  if (spare_turns > 5 && spare_trains > 10) return fminf(8.0f, (spare_turns - 5) * 0.8f) - 1.0f;
  return -3.0f;
}

static float value(const ll_state *s, int p) {
  if (s->phase == LL_PH_PAY && s->cur == p && s->ch == LL_CH_NONE) { /* a payment still to choose: the best one */
    bk_move mv[BK_MAX_MOVES];
    int n = ll_moves(s, mv, BK_MAX_MOVES, NULL);
    float best = -1e9f;
    for (int i = 0; i < n; i++) {
      if (bk_move_field(mv[i], 0) != LL_M_PAY) continue;
      ll_state t = *s;
      ll_apply(&t, mv[i], NULL);
      float v = value(&t, p);
      if (v > best) best = v;
    }
    return best;
  }
  if (s->ch == LL_CH_OFFER && s->cur == p) return ll_outlook(s, p) + ticket_draw_value(s, p);
  if (s->ch == LL_CH_TUNNEL && s->cur == p && s->tun_route >= 0) {
    ll_state t = *s;
    t.owner[s->tun_route] = (int8_t)p;
    t.trains[p] -= R(s->tun_route).len;
    t.score[p] += (int16_t)ll_route_points(R(s->tun_route).len);
    t.ch = LL_CH_NONE;
    t.phase = LL_PH_TURN;
    int tot = ll_deck_count(s);
    float m = tot ? (float)(s->deck[LL_ENGINE] + (s->tun_col ? s->deck[s->tun_col] : 0)) / (float)tot : 0;
    return ll_outlook(&t, p) - 3.0f * m * 1.0f - 0.5f;
  }
  return ll_outlook(s, p);
}

static void plan_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) {
  const ll_state *s = state;
  const level_cfg *lc = user;
  if (s->phase == LL_PH_OVER) {
    ll_evaluate(state, score, NULL);
    return;
  }
  float v[LL_MAX_P];
  for (int p = 0; p < s->players; p++) v[p] = value(s, p);
  for (int p = 0; p < BK_MAX_SEATS; p++) score[p] = 0;
  for (int p = 0; p < s->players; p++) {
    float best = -1e9f;
    for (int q = 0; q < s->players; q++)
      if (q != p && v[q] > best) best = v[q];
    score[p] = v[p] - lc->rival * best;
  }
}

/* the moves worth searching: every draw, every claim, tickets, stations only where a way needs one, every payment,
 * ticket choice and tunnel answer (never a step back from a payment) */
static int plan_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  const ll_state *s = state;
  bk_move all[BK_MAX_MOVES];
  int n = ll_moves(state, all, BK_MAX_MOVES, NULL), k = 0;
  if (s->phase != LL_PH_TURN) { /* never back out of a payment: the search would go round in circles */
    for (int i = 0; i < n && k < cap; i++)
      if (bk_move_field(all[i], 0) != LL_M_CANCEL) out[k++] = all[i];
    return k;
  }
  int p = s->cur;
  plan pl;
  make_plan(s, p, &pl);
  bool wanted[LL_MAX_CITY] = { false };
  for (int r = 0; r < NROUTE; r++)
    if (pl.on_path[r] == 2) wanted[R(r).a] = wanted[R(r).b] = true;
  for (int i = 0; i < n && k < cap; i++) {
    int kind = bk_move_field(all[i], 0), a = bk_move_field(all[i], 1);
    if (kind == LL_M_STATION && !wanted[a]) continue;
    out[k++] = all[i];
  }
  return k;
}

void ll_search_game(bk_game *g, int players, int level) {
  ll_game(g, players);
  if (level < 0) level = 0;
  if (level > 2) level = 2;
  g->terminal = plan_terminal;
  g->evaluate = plan_evaluate;
  g->moves = plan_moves;
  g->user = &LEVELS[level];
}

void ll_cpu_options(int level, uint64_t seed, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->seed = seed;
  o->paranoid = false;
  o->tt_entries = -1;
  switch (level) {
  case 0: o->max_depth = 1, o->max_nodes = 20000, o->mistake = 0.45f, o->mistake_spread = 6; break;
  case 1: o->max_depth = 1, o->max_nodes = 40000, o->mistake = 0.04f, o->mistake_spread = 2; break;
  default: o->max_depth = 2, o->max_nodes = 150000, o->mistake = 0; break;
  }
}
