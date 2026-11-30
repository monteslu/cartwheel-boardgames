/* Lampline rules tests: headless, seeded. Exit 0 = all pass. Each part has a control that must fail. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"

#include "rules.h"

static int fails = 0;
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc(10, stderr); } } while (0)
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define OK(...) do { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } while (0)

static int sum9(const uint8_t *c) { int n = 0; for (int i = 0; i < LL_NCOL; i++) n += c[i]; return n; }

/* the state's own rules: every card somewhere (110), trains and stations within bounds, a route's twin never owned
 * by the same company, tickets in a place */
static const char *invariant_error(const ll_state *s) {
  int cards[LL_NCOL] = { 0 };
  for (int c = 0; c < LL_NCOL; c++) {
    cards[c] = s->deck[c] + s->disc[c];
    for (int p = 0; p < s->players; p++) cards[c] += s->hand[p][c];
  }
  for (int k = 0; k < LL_MARKET; k++)
    if (s->market[k] != LL_SLOT_EMPTY) {
      if (s->market[k] >= LL_NCOL) return "a market slot of no colour";
      cards[s->market[k]]++;
    }
  if (s->tun_route >= 0) {
    cards[s->tun_col] += s->tun_paid_col, cards[LL_ENGINE] += s->tun_paid_eng;
    for (int k = 0; k < s->tun_shown; k++) cards[s->tun_card[k]]++;
  }
  if (cards[LL_ENGINE] != LL_ENGINES) return "engines not conserved";
  for (int c = 1; c < LL_NCOL; c++)
    if (cards[c] != LL_PER_COLOUR) return "a colour's cards not conserved";
  int used[LL_MAX_P] = { 0 };
  for (int r = 0; r < LL_MAP->nroute; r++) {
    int o = s->owner[r];
    if (o >= s->players) return "a route owned by no seat";
    if (o >= 0) {
      used[o] += LL_MAP->route[r].len;
      int tw = LL_MAP->route[r].twin;
      if (tw >= 0 && s->owner[tw] == o) return "both tracks of a double owned by one company";
      if (tw >= 0 && s->owner[tw] >= 0 && s->players < 4) return "both tracks of a double taken with fewer than four";
    }
  }
  for (int p = 0; p < s->players; p++) {
    if (s->trains[p] < 0 || s->trains[p] + used[p] != LL_MAP->trains) return "trains not conserved";
    if (s->stations_built[p] < 0 || s->stations_built[p] > LL_STATIONS) return "stations out of bounds";
  }
  for (int t = 0; t < LL_MAP->nticket; t++) {
    int w = s->tk[t];
    bool ok = w == LL_TK_PILE || w == LL_TK_UNDER || w == LL_TK_OUT || (w >= LL_TK_HELD && w < LL_TK_HELD + s->players) || (w >= LL_TK_OFFER && w < LL_TK_OFFER + s->players);
    if (!ok) return "a ticket in no place";
  }
  return NULL;
}

/* one step: chance by outcomes, else the policy */
typedef bk_move (*policy_fn)(const ll_state *s, const bk_move *mv, int n, cw_rng *rng, int *decisions);
static bk_move pol_uniform(const ll_state *s, const bk_move *mv, int n, cw_rng *rng, int *decisions) {
  (void)s, (void)decisions;
  /* claims and draws mostly, so random games still end: tickets and stations seldom */
  for (int tries = 0; tries < 6; tries++) {
    bk_move m = mv[cw_rng_int(rng, 0, n - 1)];
    int k = bk_move_field(m, 0);
    if ((k == LL_M_TICKETS || k == LL_M_STATION) && tries < 5) continue;
    return m;
  }
  return mv[0];
}
static bk_game PLANNER[3];
static int seat_level[LL_MAX_P];
static bk_move pol_cpu(const ll_state *s, const bk_move *mv, int n, cw_rng *rng, int *decisions) {
  (void)mv, (void)n, (void)rng;
  int lv = seat_level[s->cur];
  if (lv < 0) return pol_uniform(s, mv, n, rng, decisions);
  cw_search_options o;
  ll_cpu_options(lv, bk_seed_mix((uint64_t)s->turns, (uint64_t)(*decisions)++), &o);
  cw_search *sr = cw_search_new(&PLANNER[lv], &o);
  bk_move m = BK_MOVE_NONE;
  if (!sr || !cw_search_run(sr, s, &m)) m = BK_MOVE_NONE;
  cw_search_free(sr);
  return m;
}

typedef struct result { int winner, turns, moves, top; uint64_t hash; bool ok; const char *why; int score[LL_MAX_P]; } result;

static result play(int players, int map, uint64_t seed, policy_fn pol) {
  bk_game g;
  ll_game(&g, players);
  for (int l = 0; l < 3; l++) ll_search_game(&PLANNER[l], players, l);
  ll_state s;
  ll_init(&s, players, map, seed);
  cw_rng rng, chance;
  cw_rng_seed(&rng, seed * 31 + 7);
  cw_rng_seed(&chance, bk_seed_mix(seed, 0xc4a));
  result res = { .ok = true };
  int guard = 0, decisions = 0;
  ll_state prev = s;
  bk_move last = 0;
  while (!ll_terminal(&s, NULL)) {
    if (++guard > 20000) { res.ok = false, res.why = "the game does not end"; break; }
    const char *e = invariant_error(&s);
    if (e) { res.ok = false, res.why = e; if (getenv("LL_DEBUG")) { char lb[96]; ll_label(&prev, last, lb, sizeof lb, NULL); fprintf(stderr, "after %s (phase %d ch %d)\n", lb, prev.phase, prev.ch); } break; }
    prev = s;
    if (ll_turn(&s, NULL) == BK_CHANCE) {
      bk_move out[BK_MAX_MOVES];
      uint32_t w[BK_MAX_MOVES];
      int n = ll_outcomes(&s, out, w, BK_MAX_MOVES, NULL);
      if (n <= 0) { res.ok = false, res.why = "a chance node with no outcome"; break; }
      uint32_t tot = 0;
      for (int i = 0; i < n; i++) tot += w[i];
      uint32_t k = cw_rng_u32(&chance) % tot;
      int i = 0;
      while (k >= w[i]) k -= w[i++];
      last = out[i];
      ll_apply(&s, out[i], NULL);
      continue;
    }
    bk_move mv[BK_MAX_MOVES];
    int n = ll_moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { res.ok = false, res.why = "a seat to move with no move"; break; }
    bk_move m = pol(&s, mv, n, &rng, &decisions);
    if (!bk_is_legal(&g, &s, m)) { res.ok = false, res.why = "the policy chose an illegal move"; break; }
    last = m;
    ll_apply(&s, m, NULL);
  }
  if (res.ok && invariant_error(&s)) res.ok = false, res.why = invariant_error(&s);
  res.winner = s.result;
  res.turns = s.turns;
  res.moves = s.moves_played;
  res.hash = ll_hash(&s);
  int top = -9999;
  for (int p = 0; p < players; p++) res.score[p] = s.score[p], top = s.score[p] > top ? s.score[p] : top;
  res.top = top;
  if (res.ok && (res.winner < 0 || res.winner >= players || s.score[res.winner] != top)) res.ok = false, res.why = "the winner has not the top score";
  return res;
}

/* a hand-made state on map 0: two companies, past the opening tickets, empty hands */
static void bare(ll_state *s, int players) {
  ll_init(s, players, 0, 1);
  for (int t = 0; t < LL_MAP->nticket; t++) s->tk[t] = LL_TK_PILE;
  for (int p = 0; p < players; p++)
    for (int c = 0; c < LL_NCOL; c++) s->deck[c] += s->hand[p][c], s->hand[p][c] = 0;
  s->phase = LL_PH_TURN;
  s->cur = 0;
}
static void give(ll_state *s, int p, int c, int n) {
  if (s->deck[c] < n) { fprintf(stderr, "give: deck short\n"); exit(2); }
  s->deck[c] -= (uint8_t)n, s->hand[p][c] += (uint8_t)n;
}
static int find_route(int kind, int colour_is_grey, int min_len, bool twin) {
  for (int r = 0; r < LL_MAP->nroute; r++) {
    const ll_route *x = &LL_MAP->route[r];
    if (x->kind == kind && (colour_is_grey ? x->colour == 0 : x->colour != 0) && x->len >= min_len && (x->twin >= 0) == twin) return r;
  }
  return -1;
}
static bool legal(const ll_state *s, bk_move m) {
  bk_move mv[BK_MAX_MOVES];
  int n = ll_moves(s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}
/* a claim and its payment: legal when both are */
static bool claim_ok(const ll_state *s, int r, int c) {
  if (!legal(s, bk_move_pack(LL_M_CLAIM, r, 0, 0, 0, 0, 0, 0))) return false;
  ll_state t = *s;
  ll_apply(&t, bk_move_pack(LL_M_CLAIM, r, 0, 0, 0, 0, 0, 0), NULL);
  return legal(&t, bk_move_pack(LL_M_PAY, c, 0, 0, 0, 0, 0, 0));
}
static void claim(ll_state *s, int r, int c) {
  ll_apply(s, bk_move_pack(LL_M_CLAIM, r, 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(s, bk_move_pack(LL_M_PAY, c, 0, 0, 0, 0, 0, 0), NULL);
}

static void test_setup(void) {
  for (int map = 0; map < LL_NMAPS; map++)
    for (int pl = 2; pl <= 4; pl++) {
      ll_state s;
      ll_init(&s, pl, map, 42 + (uint64_t)map);
      CHECK(!invariant_error(&s), "setup invariants: %s", invariant_error(&s));
      for (int p = 0; p < pl; p++) {
        CHECK(ll_hand_count(&s, p) == 4, "four cards each");
        int off = 0, longs = 0;
        for (int t = 0; t < LL_MAP->nticket; t++)
          if (s.tk[t] == LL_TK_OFFER + p) off++, longs += LL_MAP->ticket[t].is_long;
        CHECK(off == 4 && longs == 1, "one long and three ordinary tickets offered (%d, %d)", off, longs);
      }
      CHECK(s.phase == LL_PH_KEEP0 && ll_min_keep(&s) == 2, "the opening keeps two");
    }
  ll_state s;
  ll_init(&s, 3, 0, 7);
  /* keep two of four: after two returns no third is offered */
  int off[8], n = ll_offered(&s, off, 8);
  ll_apply(&s, bk_move_pack(LL_M_RETURN, off[0], 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(&s, bk_move_pack(LL_M_RETURN, off[1], 0, 0, 0, 0, 0, 0), NULL);
  CHECK(!legal(&s, bk_move_pack(LL_M_RETURN, off[2], 0, 0, 0, 0, 0, 0)), "a third return is refused at the opening");
  CONTROL(legal(&s, bk_move_pack(LL_M_KEEP, off[2], 0, 0, 0, 0, 0, 0)), "keeping is still allowed there");
  (void)n;
  OK("setup: four cards, one long and three ordinary tickets each, keep at least two, on every map and count");
}

static void test_claims(void) {
  ll_state s;
  bare(&s, 2);
  int r = find_route(LL_ROUTE_PLAIN, 0, 2, false);
  CHECK(r >= 0, "a plain coloured route");
  const ll_route *x = &LL_MAP->route[r];
  give(&s, 0, x->colour, x->len - 1);
  CHECK(!claim_ok(&s, r, x->colour), "one card short cannot claim");
  give(&s, 0, LL_ENGINE, 1);
  CHECK(claim_ok(&s, r, x->colour), "an engine makes up the last card");
  int other = x->colour % 8 + 1;
  give(&s, 0, other, x->len);
  CONTROL(!claim_ok(&s, r, other), "another colour cannot pay a coloured route");
  ll_state t = s;
  claim(&t, r, x->colour);
  CHECK(t.owner[r] == 0 && t.score[0] == ll_route_points(x->len) && t.trains[0] == LL_MAP->trains - x->len, "the claim lays trains and scores");
  CHECK(t.hand[0][x->colour] == 0 && t.hand[0][LL_ENGINE] == 0, "the colour and the engine paid");
  CHECK(t.cur == 1 && t.phase == LL_PH_TURN, "the turn passes");
  /* grey: any one colour */
  int g = find_route(LL_ROUTE_PLAIN, 1, 2, false);
  if (g >= 0) {
    bare(&s, 2);
    give(&s, 0, 5, LL_MAP->route[g].len);
    CHECK(claim_ok(&s, g, 5), "a grey route takes any one colour");
    CONTROL(!claim_ok(&s, g, 4), "a colour not held cannot pay");
  }
  /* doubles: shut with two or three, open with four but never to the same company */
  int d = -1;
  for (int i = 0; i < LL_MAP->nroute; i++)
    if (LL_MAP->route[i].twin >= 0 && LL_MAP->route[i].kind == LL_ROUTE_PLAIN) { d = i; break; }
  CHECK(d >= 0, "a double on the map");
  int tw = LL_MAP->route[d].twin;
  for (int pl = 2; pl <= 4; pl++) {
    bare(&s, pl);
    s.owner[d] = 1;
    s.trains[1] -= LL_MAP->route[d].len;
    give(&s, 0, LL_ENGINE, 6);
    bool open = claim_ok(&s, tw, 0);
    if (pl < 4) CHECK(!open, "a double's second track is shut with %d", pl);
    else CHECK(open, "a double's second track is open with four");
  }
  bare(&s, 4);
  s.owner[d] = 0;
  s.trains[0] -= LL_MAP->route[d].len;
  give(&s, 0, LL_ENGINE, 6);
  CONTROL(!claim_ok(&s, tw, 0), "one company cannot take both tracks of a double, even with four");
  /* a ferry asks its engines */
  int f = find_route(LL_ROUTE_FERRY, 1, 1, false);
  if (f >= 0) {
    bare(&s, 2);
    give(&s, 0, 3, LL_MAP->route[f].len);
    CHECK(!claim_ok(&s, f, 3), "a ferry without its engines is refused");
    give(&s, 0, LL_ENGINE, LL_MAP->route[f].engines);
    CHECK(claim_ok(&s, f, 3), "a ferry with its engines is claimed");
  }
  /* no trains to lay: refused */
  bare(&s, 2);
  give(&s, 0, x->colour, x->len);
  s.trains[0] = (int16_t)(x->len - 1);
  CHECK(!claim_ok(&s, r, x->colour), "too few trains cannot claim");
  OK("claims: colours, engines, grey, doubles at 2, 3 and 4, ferries, trains");
}

static void test_draws(void) {
  ll_state s;
  bare(&s, 2);
  int k = -1;
  for (int i = 0; i < LL_MARKET; i++) if (s.market[i] != LL_ENGINE) { k = i; break; }
  /* an engine face up taken first is the whole draw */
  s.disc[s.market[0]]++;
  s.deck[LL_ENGINE]--;
  s.market[0] = LL_ENGINE;
  for (int i = 1; i < LL_MARKET; i++) if (s.market[i] == LL_ENGINE) { s.disc[LL_ENGINE]++; s.deck[1]--; s.market[i] = 1; }
  ll_state t = s;
  ll_apply(&t, bk_move_pack(LL_M_TAKE, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.hand[0][LL_ENGINE] == 1 && t.cur == 1, "a face-up engine ends the draw");
  CHECK(t.ch == LL_CH_MARKET, "its slot refills by chance");
  /* a colour first, then no engine second */
  t = s;
  k = 1;
  ll_apply(&t, bk_move_pack(LL_M_TAKE, k, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.cur == 0 && t.ch == LL_CH_MARKET, "a colour first: the slot refills and the seat draws again");
  /* refill with a colour (not an engine) */
  t.deck[2] = t.deck[2] ? t.deck[2] : 1;
  ll_apply(&t, bk_move_pack(LL_M_CARD, 2, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.phase == LL_PH_DRAW2 && t.ch == LL_CH_NONE, "the second draw is due");
  CONTROL(!legal(&t, bk_move_pack(LL_M_TAKE, 0, 0, 0, 0, 0, 0, 0)), "the face-up engine cannot be the second card");
  ll_apply(&t, bk_move_pack(LL_M_DECK, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.ch == LL_CH_DRAW, "the deck draw is chance");
  ll_apply(&t, bk_move_pack(LL_M_CARD, 3, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.cur == 1 && t.hand[0][3] >= 1, "two cards and the turn passes");
  /* three engines face up: the five go, five more come */
  bare(&s, 2);
  for (int i = 0; i < LL_MARKET; i++) s.disc[s.market[i]]++, s.market[i] = 1, s.deck[1]--;
  s.market[0] = LL_ENGINE, s.market[1] = LL_ENGINE, s.deck[LL_ENGINE] -= 2, s.deck[1] += 2;
  s.disc[1] += 0;
  t = s;
  ll_apply(&t, bk_move_pack(LL_M_TAKE, 4, 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(&t, bk_move_pack(LL_M_CARD, LL_ENGINE, 0, 0, 0, 0, 0, 0), NULL);
  int empties = 0;
  for (int i = 0; i < LL_MARKET; i++) empties += t.market[i] == LL_SLOT_EMPTY;
  CHECK(empties == 5 && t.ch == LL_CH_MARKET && t.wipes == 1, "three engines face up wipe the market (%d empty)", empties);
  t = s;
  ll_apply(&t, bk_move_pack(LL_M_TAKE, 4, 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(&t, bk_move_pack(LL_M_CARD, 3, 0, 0, 0, 0, 0, 0), NULL);
  CONTROL(t.market[0] == LL_ENGINE && t.ch == LL_CH_NONE, "two engines face up stay");
  CHECK(!invariant_error(&t), "draws keep the cards: %s", invariant_error(&t));
  OK("draws: an engine face up is the whole draw, never the second card, three engines wipe the market");
}

static void test_tunnel(void) {
  int r = find_route(LL_ROUTE_TUNNEL, 0, 1, false);
  if (r < 0) r = find_route(LL_ROUTE_TUNNEL, 1, 1, false);
  CHECK(r >= 0, "a tunnel on the map");
  const ll_route *x = &LL_MAP->route[r];
  int col = x->colour ? x->colour : 4;
  ll_state s;
  bare(&s, 2);
  give(&s, 0, col, x->len + 1);
  claim(&s, r, col);
  CHECK(s.ch == LL_CH_TUNNEL && s.owner[r] < 0, "a tunnel turns cards before it is laid");
  ll_state t = s;
  for (int k = 0; k < 3; k++) ll_apply(&t, bk_move_pack(LL_M_CARD, col % 8 + 1, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.owner[r] == 0 && t.cur == 1, "no match: the tunnel is laid");
  t = s;
  ll_apply(&t, bk_move_pack(LL_M_CARD, col, 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(&t, bk_move_pack(LL_M_CARD, LL_ENGINE, 0, 0, 0, 0, 0, 0), NULL);
  ll_apply(&t, bk_move_pack(LL_M_CARD, col % 8 + 1, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.phase == LL_PH_TUNNEL && t.tun_extra == 2, "a colour and an engine turned ask two more (%d)", t.tun_extra);
  CONTROL(!legal(&t, bk_move_pack(LL_M_TUNNEL_PAY, 0, 0, 0, 0, 0, 0, 0)), "one card left cannot pay two");
  ll_state u = t;
  ll_apply(&u, bk_move_pack(LL_M_TUNNEL_DROP, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(u.owner[r] < 0 && u.hand[0][col] == x->len + 1 && u.cur == 1, "giving up returns the cards and spends the turn");
  CHECK(!invariant_error(&u), "tunnel cards kept: %s", invariant_error(&u));
  give(&t, 0, LL_ENGINE, 1);
  CHECK(legal(&t, bk_move_pack(LL_M_TUNNEL_PAY, 0, 0, 0, 0, 0, 0, 0)), "with an engine more it pays");
  ll_apply(&t, bk_move_pack(LL_M_TUNNEL_PAY, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(t.owner[r] == 0 && !invariant_error(&t), "paid: laid");
  OK("tunnels: three cards turned, each match asks one more, pay or give up");
}

static void test_stations_and_end(void) {
  ll_state s;
  bare(&s, 2);
  /* a ticket p0 holds, joined only by p1's route through a station */
  int r = 0;
  const ll_route *x = &LL_MAP->route[r];
  int t = -1;
  for (int i = 0; i < LL_MAP->nticket; i++) if (!LL_MAP->ticket[i].is_long) { t = i; break; }
  (void)x;
  /* build the ticket's way: p0 owns every route on a shortest way except one, p1 owns that one */
  int a = LL_MAP->ticket[t].a, b = LL_MAP->ticket[t].b, prev[LL_MAX_CITY], q[LL_MAX_CITY], qh = 0, qt = 0;
  for (int c = 0; c < LL_MAP->ncity; c++) prev[c] = -2;
  prev[a] = -1, q[qt++] = a;
  while (qh < qt) {
    int u = q[qh++];
    for (int i = 0; i < LL_MAP->nroute; i++) {
      int v = LL_MAP->route[i].a == u ? LL_MAP->route[i].b : LL_MAP->route[i].b == u ? LL_MAP->route[i].a : -1;
      if (v >= 0 && prev[v] == -2) prev[v] = i, q[qt++] = v;
    }
  }
  int last = prev[b];
  for (int c = b; c != a;) {
    int i = prev[c];
    s.owner[i] = i == last ? 1 : 0;
    s.trains[i == last ? 1 : 0] -= LL_MAP->route[i].len;
    c = LL_MAP->route[i].a == c ? LL_MAP->route[i].b : LL_MAP->route[i].a;
  }
  s.tk[t] = LL_TK_HELD + 0;
  CHECK(!ll_ticket_joined(&s, 0, t), "a rival's route breaks the way");
  give(&s, 0, 6, 1);
  bk_move st = bk_move_pack(LL_M_STATION, b, 0, 0, 0, 0, 0, 0);
  CHECK(legal(&s, st), "a station for one card");
  ll_apply(&s, st, NULL);
  CHECK(legal(&s, bk_move_pack(LL_M_PAY, 6, 0, 0, 0, 0, 0, 0)) && !legal(&s, bk_move_pack(LL_M_PAY, 5, 0, 0, 0, 0, 0, 0)), "paid with the colour held");
  ll_apply(&s, bk_move_pack(LL_M_PAY, 6, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(s.stations_built[0] == 1 && ll_station_at(&s, b) == 0 && ll_station_cost(&s, 0) == 2, "built; the next costs two");
  s.cur = 1, s.phase = LL_PH_TURN;
  give(&s, 1, 6, 3);
  CONTROL(!legal(&s, bk_move_pack(LL_M_STATION, b, 0, 0, 0, 0, 0, 0)), "one station a city");
  /* the end: trigger with two trains left, every company has one more turn */
  ll_state e = s;
  e.cur = 0;
  e.trains[0] = 2;
  e.phase = LL_PH_TURN;
  ll_apply(&e, bk_move_pack(LL_M_PASS, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(e.last_round && e.final_left == 2 && e.phase == LL_PH_TURN && e.cur == 1, "two trains left: the last round begins");
  ll_apply(&e, bk_move_pack(LL_M_PASS, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(e.phase == LL_PH_TURN && e.cur == 0, "the company that ended it plays once more");
  ll_apply(&e, bk_move_pack(LL_M_PASS, 0, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(e.phase == LL_PH_OVER, "then the game ends");
  CHECK(ll_ticket_joined(&e, 0, t) && e.fin_joined[0] == 1, "the station lends the rival's route: the ticket is joined");
  CHECK(e.fin_stations[0] == 2 * LL_STATION_PTS && e.fin_stations[1] == 3 * LL_STATION_PTS, "stations not built score 4 each");
  /* control: the same end without the station */
  ll_state c = e;
  c.station[0][0] = -1;
  c.borrow[0][0] = -1;
  CONTROL(!ll_ticket_joined(&c, 0, t), "without the station the ticket stays apart");
  CHECK(e.fin_line[0] == ll_longest_line(&e, 0) && (e.fin_bonus[0] == 10) == (e.fin_line[0] >= e.fin_line[1]), "the longest line bonus");
  OK("stations: one a city, rising cost, a rival's route lent at the end; the last round and the end scoring");
}

static void test_games(void) {
  int ends = 0;
  for (int map = 0; map < LL_NMAPS; map++)
    for (int pl = 2; pl <= 4; pl++)
      for (int k = 0; k < 4; k++) {
        result r = play(pl, map, 100 + (uint64_t)(map * 13 + pl * 7 + k), pol_uniform);
        CHECK(r.ok, "random game map %d, %d players: %s", map, pl, r.why);
        ends += r.ok;
      }
  OK("random full games: %d on every map at 2, 3 and 4 end with a legal winner", ends);
  result a = play(3, 0, 77, pol_uniform), b = play(3, 0, 77, pol_uniform), c = play(3, 0, 78, pol_uniform);
  CHECK(a.hash == b.hash && a.moves == b.moves, "the same seed plays the same game");
  CONTROL(a.hash != c.hash, "another seed gives another game");
  OK("determinism: one seed, one game");
  /* CPU games at every count, every level, a legal winner */
  for (int pl = 2; pl <= 4; pl++)
    for (int lv = 0; lv < 3; lv++) {
      for (int p = 0; p < LL_MAX_P; p++) seat_level[p] = lv;
      result r = play(pl, (pl + lv) % LL_NMAPS, 500 + (uint64_t)(pl * 3 + lv), pol_cpu);
      CHECK(r.ok, "CPU game %d players level %d: %s", pl, lv, r.why);
      printf("     CPU level %d, %d players, map %d: winner seat %d with %d, %d turns\n", lv, pl, (pl + lv) % LL_NMAPS, r.winner, r.top, r.turns);
    }
  OK("CPU full games at 2, 3 and 4 players and every level end with a legal winner");
  /* the CPU beats random play: Normal against a random seat, two players */
  int wins = 0, games = 12;
  for (int k = 0; k < games; k++) {
    seat_level[0] = k & 1 ? -1 : 1, seat_level[1] = k & 1 ? 1 : -1;
    result r = play(2, k % LL_NMAPS, 900 + (uint64_t)k, pol_cpu);
    CHECK(r.ok, "CPU against random: %s", r.why);
    wins += r.winner == (k & 1 ? 1 : 0);
  }
  CHECK(wins >= games - 1, "the Normal CPU beats random play (%d of %d)", wins, games);
  int rwins = 0;
  for (int k = 0; k < games; k++) {
    seat_level[0] = -1, seat_level[1] = -1;
    result r = play(2, k % LL_NMAPS, 900 + (uint64_t)k, pol_cpu);
    rwins += r.winner == (k & 1 ? 1 : 0);
  }
  CONTROL(rwins < games - 1, "random against random is no such gap (%d of %d)", rwins, games);
  OK("the Normal CPU beats random play %d of %d", wins, games);
}

static void test_invariant_control(void) {
  ll_state s;
  ll_init(&s, 2, 0, 3);
  s.hand[0][1]++;
  CONTROL(invariant_error(&s) != NULL, "a card from nowhere fails the invariants");
}

int main(void) {
  test_setup();
  test_claims();
  test_draws();
  test_tunnel();
  test_stations_and_end();
  test_invariant_control();
  test_games();
  if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
  printf("all passed\n");
  return 0;
}
