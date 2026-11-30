/* Bottleworks rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   bottleworks_test_rules [games-per-count]   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const bw_state *s) {
  int seen[BW_NTILE_MAX] = { 0 };
  for (int i = 0; i < s->nmarket; i++) {
    int t = s->market[i];
    if (t < 0 || t >= BW_NTILE || s->loc[t] != BW_L_MARKET) return "a market tile not marked as in the market";
    seen[t]++;
  }
  for (int p = 0; p < s->players; p++) {
    const bw_player *q = &s->p[p];
    if (q->cash < 0) return "negative cash";
    if (q->temps < 0 || q->temps > BW_TEMPS) return "temps out of range";
    if (bw_total_crew(s, p) - q->crew_in - q->bid - q->used < 0) return "more crew busy than the works has";
    for (int b = 0; b < BW_BAYS; b++) {
      int t = q->bay[b];
      if (t < 0) continue;
      if (s->loc[t] != BW_L_OWNED) return "a placed tile not marked as owned";
      int bk = bw_bay_kind(b), k = BW_TILE[t].kind;
      if (bk >= 0 ? k != bk : (k == BW_DESK || k == BW_SAVER)) return "a tile in a bay of the wrong kind";
      seen[t]++;
    }
    for (int k = 0; k < BW_KEEP; k++)
      if (q->kept[k] >= 0) {
        if (s->loc[(int)q->kept[k]] != BW_L_OWNED) return "a kept tile not marked as owned";
        seen[(int)q->kept[k]]++;
      }
    if (s->phase == BW_PH_RUN || s->phase == BW_PH_POWER || s->phase == BW_PH_DRAW || s->phase == BW_PH_PICK) {
      if (bw_free_crew(s, p) < 1 && s->phase != BW_PH_RUN) return "a seat without a free crew";
    }
    /* robots run only beside running bottlers */
    int bot = 0, rob = 0;
    for (int b = 0; b < BW_FLOOR; b++)
      if (q->bay[b] >= 0 && (q->run_mask & (1 << b))) {
        int k = BW_TILE[(int)q->bay[b]].kind;
        bot += k == BW_BOTTLER, rob += k == BW_ARM || k == BW_CREWBOT;
      }
    if (rob > bot) return "more robots running than bottlers";
    if (s->phase == BW_PH_POWER || s->phase == BW_PH_PICK || s->phase == BW_PH_BID || s->phase == BW_PH_MARKET) {
      int cr;
      bw_meters(s, p, q->run_mask, NULL, NULL, NULL, &cr);
      if (cr != q->crew_in) return "the canteen does not hold the crew the running machines need";
    }
  }
  if (s->phase == BW_PH_PLACE) {
    if (s->to_place < 0) return "placing with no tile in hand";
    seen[s->to_place]++;
  }
  for (int t = 0; t < BW_NTILE; t++) {
    int want = s->loc[t] == BW_L_MARKET || s->loc[t] == BW_L_OWNED;
    if (seen[t] != want) return "a tile in two places, or owned and nowhere";
  }
  if (s->price < 1 || s->price > 1 + 2 * BW_ROUNDS) return "power price out of range";
  if (s->round < 1 || s->round > BW_ROUNDS) return "round out of range";
  return NULL;
}

static void settle(const bk_game *g, bw_state *s, cw_rng *rng) { bk_settle(g, s, rng, NULL); }

/* one game: every move from the full list, at random (policy: by the heuristic half the time) */
static bool play_random(int players, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, const char **err, int kinds[BW_MV_KINDS]) {
  bw_state s;
  bw_setup(&s, players);
  const bk_game *g = &BW_RULES[players];
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  bk_move mv[BK_MAX_MOVES];
  settle(g, &s, &rng);
  for (int step = 0; step < 5000; step++) {
    if (s.phase == BW_PH_OVER) break;
    if ((*err = invariant_error(&s))) return false;
    int n = g->moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { *err = "no moves at a live state"; return false; }
    int pick = cw_rng_int(&rng, 0, n - 1);
    if (policy && cw_rng_int(&rng, 0, 1)) {
      float bv = -1e30f;
      for (int i = 0; i < n; i++) {
        float v = bw_move_value(&s, mv[i]);
        if (v > bv) bv = v, pick = i;
      }
    }
    if (kinds) kinds[bw_mv_kind(mv[pick])]++;
    g->apply(&s, mv[pick], NULL);
    settle(g, &s, &rng);
  }
  if (s.phase != BW_PH_OVER) { *err = "the game did not end"; return false; }
  if ((*err = invariant_error(&s))) return false;
  *hash_out = bw_hash(&s);
  *winner = bw_winner(&s);
  return true;
}

static bool legal(const bw_state *s, bk_move m) { return bk_is_legal(&BW_RULES[s->players], s, m); }
static void play(bw_state *s, bk_move m) {
  if (!legal(s, m)) { char b[80]; bw_move_label(s, m, b, sizeof b, NULL); fprintf(stderr, "test move not legal: %s (phase %d)\n", b, s->phase); exit(1); }
  BW_RULES[s->players].apply(s, m, NULL);
}
/* a state through setup with a fixed deal: start tiles in seat order, spares the first three kinds */
static void dealt(bw_state *s, int players) {
  bw_setup(s, players);
  static const int START[5][4] = { { 0 }, { 0 }, { 2, 10 }, { 5, 7, 8 }, { 7, 8, 9, 10 } };
  for (int p = 0; p < players; p++) BW_RULES[players].apply(s, bw_mv(BW_MV_DEAL, START[players][p]), NULL);
  for (int k = 0; k < 3; k++) BW_RULES[players].apply(s, bw_mv(BW_MV_SPARE, k), NULL);
}

int main(int argc, char **argv) {
  int games = argc > 1 ? atoi(argv[1]) : 20;

  /* ── setup ── */
  {
    bw_state s;
    bw_setup(&s, 3);
    int b, st, pw, cr;
    bw_meters(&s, 0, s.p[0].run_mask, &b, &st, &pw, &cr);
    CHECK(s.p[0].cash == 18 && b == 2 && st == 3 && pw == 4 && cr == 4 && bw_free_crew(&s, 0) == 3,
          "a new works: cash 18, bottles 2, stores 3, draws 4, 4 crew in, 3 free (got %d %d %d %d %d %d)", s.p[0].cash, b, st, pw, cr, bw_free_crew(&s, 0));
    CHECK(bw_turn(&s) == BK_CHANCE, "setup starts with the deal");
    CHECK(invariant_error(&s) == NULL, "setup holds the invariants: %s", invariant_error(&s));
    bw_state c = s;
    c.p[1].bay[7] = c.p[0].bay[0]; /* one tile in two works */
    CONTROL(invariant_error(&c) != NULL, "a tile in two works breaks the tile count");
    printf("ok   setup\n");
  }

  /* ── pay: 10 per batch both bottled and stored, less power times price, doubled in round 5 ── */
  {
    bw_state s;
    dealt(&s, 2);
    bw_plan pl = { 0, 0, 3, 8, 5, 0 };
    s.price = 2;
    s.round = 3;
    int pay = bw_round_pay(&s, 0, &pl);
    CHECK(pay == 30 - 10, "bottle 3 store 8 power 5 at price 2 pays 20 (got %d)", pay);
    s.round = 5;
    CHECK(bw_round_pay(&s, 0, &pl) == 40, "round 5 doubles it (got %d)", bw_round_pay(&s, 0, &pl));
    bw_plan wrong = { 0, 0, 8, 3, 5, 0 }; /* bottle and store swapped: the same min, so the same pay */
    CHECK(bw_round_pay(&s, 0, &wrong) == 40, "the lower meter counts, whichever it is");
    bw_plan big = { 0, 0, 8, 8, 5, 0 };
    CONTROL(bw_round_pay(&s, 0, &big) != 40, "more of both meters pays more than the lower one did");
    printf("ok   pay\n");
  }

  /* ── plans: robots only beside running bottlers, one crew always free, crew bots cut crew ── */
  {
    bw_state s;
    dealt(&s, 2);
    bw_player *q = &s.p[0];
    /* two start bottlers, a robot arm (2 batches) and a crew bot (cuts 1): find them in the tile table */
    int arm = -1, cb = -1, rack = -1;
    for (int t = 0; t < BW_NTILE; t++) {
      if (arm < 0 && BW_TILE[t].kind == BW_ARM && BW_TILE[t].bottle == 2 && !(BW_TILE[t].flags & BW_TF_SPARE)) arm = t;
      if (cb < 0 && BW_TILE[t].kind == BW_CREWBOT && BW_TILE[t].crew == 1 && !(BW_TILE[t].flags & BW_TF_SPARE)) cb = t;
      if (rack < 0 && BW_TILE[t].kind == BW_RACK && BW_TILE[t].store == 4 && !(BW_TILE[t].flags & BW_TF_SPARE)) rack = t;
    }
    q->bay[5] = (int8_t)arm, q->bay[6] = (int8_t)cb, q->bay[7] = (int8_t)rack;
    s.loc[arm] = s.loc[cb] = s.loc[rack] = BW_L_OWNED;
    bw_plan pl[BW_PLAN_MAX];
    int n = bw_plans(&s, 0, 1, pl, BW_PLAN_MAX);
    const bw_plan *best = &pl[n - 1];
    /* both bottlers and the arm: bottles 1+1+2 = 4, stores 3+4 = 7, power 2+2+2 = 6, crew 4: pays 34; the crew bot too
     * cuts a crew for one more power (crew 3, pays 33) */
    CHECK(best->bottle == 4 && best->crew == 4 && best->store == 7 && best->pay == 34, "the best plan runs both bottlers and the arm (bottle %d crew %d store %d pay %d)",
          best->bottle, best->crew, best->store, best->pay);
    CHECK(n >= 2 && pl[n - 2].crew == 3 && pl[n - 2].pay == 33, "the crew bot plan: one crew fewer for one power more");
    bool robots_ok = true;
    for (int i = 0; i < n; i++) {
      int bot = 0, rob = 0;
      for (int b = 0; b < BW_FLOOR; b++)
        if (pl[i].mask & (1 << b)) {
          int k = BW_TILE[(int)q->bay[b]].kind;
          bot += k == BW_BOTTLER, rob += k == BW_ARM || k == BW_CREWBOT;
        }
      robots_ok = robots_ok && rob <= bot && pl[i].crew <= bw_total_crew(&s, 0) - 1;
      if (i > 0) robots_ok = robots_ok && pl[i].crew > pl[i - 1].crew && pl[i].pay > pl[i - 1].pay;
    }
    CHECK(robots_ok && n >= 2, "every plan has no more robots than bottlers, a free crew, and more crew buys more pay (%d plans)", n);
    /* control: a works of one bottler and two robots may not run both robots */
    bw_state c = s;
    c.p[0].bay[3] = -1;
    c.loc[3] = BW_L_BOX;
    n = bw_plans(&c, 0, 1, pl, BW_PLAN_MAX);
    int maxrob = 0;
    for (int i = 0; i < n; i++) {
      int rob = 0;
      for (int b = 0; b < BW_FLOOR; b++)
        if ((pl[i].mask & (1 << b)) && c.p[0].bay[b] >= 0) rob += BW_TILE[(int)c.p[0].bay[b]].kind == BW_ARM || BW_TILE[(int)c.p[0].bay[b]].kind == BW_CREWBOT;
      if (rob > maxrob) maxrob = rob;
    }
    CHECK(maxrob == 1, "one bottler runs one robot at most (%d)", maxrob);
    c.p[0].run_mask = (int16_t)((1 << 4) | (1 << 5) | (1 << 6));
    CONTROL(invariant_error(&c) != NULL, "two robots running beside one bottler break the robot rule");
    printf("ok   plans\n");
  }

  /* ── the order auction ── */
  {
    bw_state s;
    dealt(&s, 3); /* seat 0 holds 5, seat 1 7, seat 2 8 */
    CHECK(s.phase == BW_PH_DRAW, "after the deal the round draws order tiles");
    BW_RULES[3].apply(&s, bw_mv(BW_MV_DRAW, 6), NULL);
    BW_RULES[3].apply(&s, bw_mv(BW_MV_DRAW, 1), NULL);
    BW_RULES[3].apply(&s, bw_mv(BW_MV_DRAW, 3), NULL);
    CHECK(s.phase == BW_PH_PICK && s.cur == 2, "the highest old tile (seat 2 with 8) picks first (cur %d)", s.cur);
    CHECK(s.drawn[0] == 1 && s.drawn[1] == 3 && s.drawn[2] == 6, "the drawn tiles lie in order");
    play(&s, bw_mv(BW_MV_PICK, 0));           /* tile 1 */
    play(&s, bw_mv(BW_MV_BID, 0));            /* seat 2 opens at 0 */
    CHECK(s.cur == 0, "bidding goes round from the picker (cur %d)", s.cur);
    play(&s, bw_mv(BW_MV_BID, 1));            /* seat 0 raises to 1 */
    play(&s, bw_mv(BW_MV_PASS, 0));           /* seat 1 out */
    play(&s, bw_mv(BW_MV_PASS, 0));           /* seat 2 out: seat 0 wins tile 1 for 1 crew */
    CHECK(s.p[0].tile == 1 && s.p[0].bid == 1, "the last bidder takes the tile and leaves the crew on it");
    CHECK(s.phase == BW_PH_PICK && s.cur == 2, "the picker lost, so it picks again (cur %d)", s.cur);
    CHECK(!legal(&s, bw_mv(BW_MV_BID, 3)) || bw_max_bid(&s, 2) >= 3, "nobody bids its last free crew");
    play(&s, bw_mv(BW_MV_PICK, 2));            /* tile 6 */
    play(&s, bw_mv(BW_MV_BID, 0));
    play(&s, bw_mv(BW_MV_PASS, 0));            /* seat 1 out: seat 2 wins tile 6 for nothing */
    CHECK(s.p[2].tile == 6, "seat 2 takes tile 6");
    /* seat 1 is last: tile 3, and may leave crew on it */
    CHECK(s.phase == BW_PH_PLEDGE && s.cur == 1 && s.p[1].tile == 3, "the last seat takes the last tile (phase %d)", s.phase);
    CONTROL(!legal(&s, bw_mv(BW_MV_PLEDGE, bw_free_crew(&s, 1))), "leaving every free crew on the last tile is refused");
    play(&s, bw_mv(BW_MV_PLEDGE, 0));
    CHECK(s.phase == BW_PH_MARKET && s.order[0] == 0 && s.order[1] == 1 && s.order[2] == 2, "the order is by the new tiles, lowest first");
    CHECK((s.in_stack & ((1 << 5) | (1 << 7) | (1 << 8))) == ((1 << 5) | (1 << 7) | (1 << 8)) && !(s.in_stack & (1 << 1)),
          "the old tiles go back to the stack, the new ones do not");
    printf("ok   order auction\n");

    /* ── the market: the cheapest of the chosen column, one per free crew ── */
    int top = bw_column_top(&s, BW_BOTTLER);
    int picks = bw_free_crew(&s, 0);
    play(&s, bw_mv(BW_MV_COLUMN, BW_BOTTLER));
    CHECK(s.market[s.nmarket - 1] == top, "a column gives its cheapest tile");
    CHECK(s.picks_left == picks - 1, "one pick per free crew");
    int next = bw_column_top(&s, BW_BOTTLER);
    CONTROL(next != top && BW_TILE[next].cost >= BW_TILE[top].cost, "the column's next tile is not the one taken, and no cheaper");
    while (s.phase == BW_PH_MARKET) play(&s, bw_mv(BW_MV_COLUMN, BW_RACK));
    CHECK(s.phase == BW_PH_EXTRA && s.cur == 2, "the last in order adds the extra tile (3 players: 1)");
    play(&s, bw_mv(BW_MV_COLUMN, BW_ARM));
    CHECK(s.phase == BW_PH_BUILD && s.cur == 0, "then building starts with the first in order");
    printf("ok   market\n");

    /* ── building: buy and place, the paid bays, keep, tear down, temps ── */
    int slot = -1;
    for (int i = 0; i < s.nmarket; i++)
      if (BW_TILE[(int)s.market[i]].kind == BW_BOTTLER && (slot < 0 || BW_TILE[(int)s.market[i]].cost < BW_TILE[(int)s.market[slot]].cost)) slot = i;
    s.p[0].cash = 40;
    int t = s.market[slot], cash = s.p[0].cash, price = bw_price(&s, 0, t);
    CHECK(price == BW_TILE[t].cost - bw_discount(1), "order tile 1 gives no discount");
    play(&s, bw_mv(BW_MV_BUY, slot));
    CHECK(s.p[0].cash == cash - price && s.phase == BW_PH_PLACE, "a buy pays the price and puts the tile in hand");
    CHECK(!legal(&s, bw_mv(BW_MV_PLACE, BW_BAY_DESK)), "a bottler does not go in the desk bay");
    CHECK(!legal(&s, bw_mv(BW_MV_PLACE, 0)), "a bottler does not go in a full bay");
    bw_state paid = s;
    play(&paid, bw_mv(BW_MV_PLACE, 10));
    CHECK(paid.p[0].cash == s.p[0].cash - BW_BAY_COST && (paid.p[0].opened & 1), "bay 11 costs 10 to open");
    CONTROL(paid.p[0].cash != s.p[0].cash, "the paid bay is not free");
    play(&s, bw_mv(BW_MV_KEEP, 0));
    CHECK(s.p[0].kept[0] == t && s.phase == BW_PH_BUILD, "a tile may wait beside the works");
    int used = s.p[0].used;
    play(&s, bw_mv(BW_MV_SETKEPT, 0));
    play(&s, bw_mv(BW_MV_PLACE, 5));
    CHECK(s.p[0].bay[5] == t && s.p[0].used == used, "a kept tile goes in with no crew");
    int free_before = bw_free_crew(&s, 0);
    play(&s, bw_mv(BW_MV_TEAR, 0));
    CHECK(s.p[0].bay[0] < 0 && bw_free_crew(&s, 0) == free_before - 1 && s.loc[0] == BW_L_BOX, "tearing down takes a crew and the tile leaves the game");
    CHECK(s.phase == BW_PH_HIRE, "with no crew left and nothing kept, building ends by itself and hiring follows");
    cash = s.p[0].cash;
    play(&s, bw_mv(BW_MV_HIRE, 2));
    CHECK(s.p[0].temps == 2 && s.p[0].cash == cash - 2 * BW_TEMP_COST, "two temps at 7 each");
    printf("ok   building\n");
  }

  /* ── whole games at random and by the heuristic, at every count ── */
  {
    int kinds[BW_MV_KINDS] = { 0 };
    for (int players = 2; players <= BW_MAX_P; players++) {
      int ok = 0;
      for (int gi = 0; gi < games; gi++) {
        uint64_t h;
        int w;
        const char *err = NULL;
        if (play_random(players, 1000 + (uint64_t)gi * 7 + (uint64_t)players, gi % 2, &h, &w, &err, kinds)) {
          if (w >= 0 && w < players) ok++;
          else CHECK(0, "%d players game %d: winner %d", players, gi, w);
        } else
          CHECK(0, "%d players game %d: %s", players, gi, err);
      }
      CHECK(ok == games, "%d players: %d of %d random games end with a legal winner", players, ok, games);
      printf("ok   %d random games at %d players\n", ok, players);
    }
    for (int k = 1; k < BW_MV_KINDS; k++) CHECK(kinds[k] > 0, "move kind %d was never played in the random games", k);
    /* control: a state with a tile missing from its works breaks the count */
    bw_state c;
    bw_setup(&c, 2);
    c.p[0].bay[0] = -1;
    CONTROL(invariant_error(&c) != NULL, "a tile owned and nowhere breaks the tile count");
  }

  /* ── determinism ── */
  {
    uint64_t ha, hb, hc;
    int w;
    const char *err;
    play_random(3, 77, true, &ha, &w, &err, NULL);
    play_random(3, 77, true, &hb, &w, &err, NULL);
    play_random(3, 78, true, &hc, &w, &err, NULL);
    CHECK(ha == hb, "the same seed plays the same game");
    CONTROL(ha != hc, "two seeds give two different games");
  }

  /* ── the end: five rounds, most cash, a tie to the bigger last pay ── */
  {
    bw_state s;
    bw_setup(&s, 2);
    s.phase = BW_PH_OVER;
    s.p[0].cash = 50, s.p[1].cash = 50, s.p[0].last_pay = 10, s.p[1].last_pay = 20;
    CHECK(bw_winner(&s) == 1, "a tie on cash goes to the bigger last pay");
    s.p[0].cash = 51;
    CONTROL(bw_winner(&s) != 1, "more cash beats a bigger last pay");
  }

  /* ── CPU games through the engine's search: a legal winner at every count ── */
  for (int players = 2; players <= BW_MAX_P; players++) {
    bw_state s0;
    bw_setup(&s0, players);
    bk_match *m = bk_match_new(&BW_RULES[players], &s0, 9 + (uint64_t)players);
    int decisions = 0;
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      bw_cpu_options(seat % 3, &o);
      o.seed = bk_seed_mix(bk_seed_mix(9, (uint64_t)seat), bk_match_hash(m));
      o.max_nodes = o.max_nodes > 20000 ? 20000 : o.max_nodes;
      cw_search *se = cw_search_new(&BW_CPU_RULES[players], &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("search refused");
      cw_search_free(se);
      if (!bk_match_play(m, mv)) CW_FATAL("the search's move was refused");
      decisions++;
    }
    const bw_state *st = bk_match_state(m);
    int w = bw_winner(st);
    CHECK(w >= 0 && w < players && invariant_error(st) == NULL, "%d CPUs: a legal winner (%d)", players, w);
    printf("ok   %d CPUs: seat %d wins with %d (%d decisions; cash", players, w, st->p[w].cash, decisions);
    for (int p = 0; p < players; p++) printf(" %d", st->p[p].cash);
    printf(")\n");
    bk_match_free(m);
  }

  if (fails) { fprintf(stderr, "%d failures\n", fails); return 1; }
  printf("all bottleworks rules tests pass\n");
  return 0;
}
