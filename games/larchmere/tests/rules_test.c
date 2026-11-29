/* Larchmere rules tests: the estate map, dice and farmhands, building, region and flock scores, every tile's
 * effect, selling, the season's end, conservation of every tile, determinism, random and CPU full games at 2, 3
 * and 4 seats, and the CPU levels' strength. Every check has a control that must fail.
 *
 *   larchmere_rules_test             all tests
 *   larchmere_rules_test strength N  also Easy / Normal / Hard win rates over N seeded games per pairing
 *   larchmere_rules_test bench P N S [scale X]
 *                                    N seeded CPU games at P seats from seed S, the levels seated in turn, one line each */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "cpu.h"
#include "rules.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(caught, name) do { if (caught) printf("CONTROL %s caught\n", name); else { failures++; fprintf(stderr, "FAIL control %s was not caught\n", name); } } while (0)

static bk_game G[5];

static bool listed(const lm_state *s, bk_move m) {
  bk_move mv[BK_MAX_MOVES];
  int n = lm_moves(s, mv, BK_MAX_MOVES);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}

/* a state ready for seat 0 to act with the given dice, an empty table */
static void act_state(lm_state *s, int d0, int d1) {
  lm_init(s, 2, 9);
  memset(s->depot, LM_NONE, sizeof s->depot);
  memset(s->market, LM_NONE, sizeof s->market);
  memset(s->quay, 0, sizeof s->quay);
  for (int i = 0; i < 2; i++) memset(s->p[i].goods, 0, sizeof s->p[i].goods);
  s->phase = ST_ACT;
  s->after = ST_ACT;
  s->seat = 0;
  s->dice[0] = (uint8_t)d0, s->dice[1] = (uint8_t)d1, s->dice[2] = 0;
}

static int space_of(int kind, int number, bool touching_start) {
  int nb[6];
  int n = lm_neighbours(LM_START, nb);
  for (int i = 0; i < LM_SPACES; i++) {
    if (lm_map[i].kind != kind || lm_map[i].number != number) continue;
    bool t = false;
    for (int k = 0; k < n; k++) t |= nb[k] == i;
    if (t == touching_start) return i;
  }
  return -1;
}

static const char *invariants(const lm_state *s, int tiles) {
  if (lm_tiles_total(s) != tiles) return "tiles are not all accounted for";
  for (int i = 0; i < s->players; i++) {
    const lm_player *pl = &s->p[i];
    if (pl->estate[LM_START] != T_KEEP) return "the starting keep moved";
    for (int sp = 0; sp < LM_SPACES; sp++)
      if (pl->estate[sp] != LM_NONE && lm_tile_kind(pl->estate[sp]) != lm_map[sp].kind) return "a tile on a space of another kind";
    if (pl->workers > 200 || pl->silver > 200) return "farmhands or silver ran below zero";
  }
  if (s->phase == ST_ACT && s->turns >= s->players) return "a turn past the round";
  return NULL;
}

static void test_units(void) {
  /* the map: 34 spaces, every kind's count, regions, neighbours */
  lm_state s;
  lm_init(&s, 2, 1);
  int kinds[LM_KINDS] = { 0 }, regions = 0;
  for (int i = 0; i < LM_SPACES; i++) kinds[lm_map[i].kind]++;
  for (int r = 0; r < lm_nregions; r++) regions += lm_region_size[r];
  CHECK(kinds[K_KEEP] == 3 && kinds[K_CRAFT] == 9 && kinds[K_LAKE] == 6 && kinds[K_PASTURE] == 7 && kinds[K_QUARRY] == 3 && kinds[K_ARCHIVE] == 6,
        "the map's kinds %d %d %d %d %d %d", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5]);
  CHECK(regions == LM_SPACES && lm_nregions == 15, "%d regions covering %d spaces", lm_nregions, regions);
  int nb[6];
  CHECK(lm_neighbours(LM_START, nb) == 6, "the start has %d neighbours", lm_neighbours(LM_START, nb));
  CHECK(lm_neighbours(0, nb) == 3, "a corner has %d neighbours", lm_neighbours(0, nb));
  printf("map: %d regions\n", lm_nregions);
  /* farmhands: one a step, six wraps to one */
  CHECK(lm_cost(6, 1) == 1 && lm_cost(1, 6) == 1 && lm_cost(2, 5) == 3 && lm_cost(4, 4) == 0 && lm_cost(3, 5) == 2, "die costs");
  /* building: only the die's number, its kind, touching the estate */
  act_state(&s, 3, 3);
  int lake = -1;
  for (int i = 0; i < LM_SPACES; i++)
    if (lm_map[i].kind == K_LAKE && lm_map[i].number == 5) lake = i;
  s.p[0].store[0] = T_BARGE;
  s.p[0].workers = 0;
  bool near = false;
  { int n = lm_neighbours(LM_START, nb); for (int k = 0; k < n; k++) near |= nb[k] == lake; }
  CHECK(lake >= 0 && near, "the lake by the keep numbered 5 (%d)", lake);
  CHECK(!listed(&s, lm_move(M_BUILD, 0, 0, lake)), "a barge on a 5 with a 3 and no farmhands");
  s.p[0].workers = 2;
  CHECK(listed(&s, lm_move(M_BUILD, 0, 0, lake)), "a barge on a 5 with a 3 and two farmhands");
  CONTROL(!listed(&s, lm_move(M_BUILD, 1, 0, lake)), "the second die of a double lists no moves of its own");
  int far = -1;
  for (int i = 0; i < LM_SPACES; i++)
    if (lm_map[i].kind == K_LAKE && lm_map[i].number == 3) {
      bool t = false;
      int n = lm_neighbours(LM_START, nb);
      for (int k = 0; k < n; k++) t |= nb[k] == i;
      if (!t) far = i;
    }
  CHECK(far >= 0 && !listed(&s, lm_move(M_BUILD, 0, 0, far)), "a barge away from the estate");
  lm_apply(&s, lm_move(M_BUILD, 0, 0, lake));
  CHECK(s.p[0].workers == 0 && s.p[0].estate[lake] == T_BARGE && s.dice[0] == 0, "the build spent two farmhands and the die");
  /* a barge with crates at a quay: choose the quay */
  act_state(&s, 5, 1);
  s.quay[3] = 2;
  s.p[0].store[0] = T_BARGE;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, lake));
  CHECK(s.phase == ST_BARGE && listed(&s, lm_move(M_QUAY, 0, 3, 0)) && !listed(&s, lm_move(M_QUAY, 0, 2, 0)), "the barge asks for a quay with crates");
  lm_apply(&s, lm_move(M_QUAY, 0, 3, 0));
  CHECK(s.p[0].goods[3] == 2 && s.quay[3] == 0 && s.phase == ST_ACT, "the barge brought two crates");
  /* selling: crates of the die's number, points by seats, a silver */
  int sv = s.p[0].silver, pts = s.p[0].points;
  CHECK(!listed(&s, lm_move(M_SELL, 1, 3, 0)), "a 1 cannot sell crates of 4 without farmhands");
  s.p[0].workers = 3;
  CHECK(listed(&s, lm_move(M_SELL, 1, 3, 0)), "a 1 with three farmhands sells 4");
  lm_apply(&s, lm_move(M_SELL, 1, 3, 0));
  CHECK(s.p[0].points == pts + 6 && s.p[0].silver == sv + 1 && s.p[0].goods[3] == 0 && s.p[0].sold == 2, "selling two crates at two seats");
  /* a keep: a free die of any number */
  act_state(&s, 5, 2);
  int keep = -1;
  { int n = lm_neighbours(LM_START, nb); for (int k = 0; k < n; k++) if (lm_map[nb[k]].kind == K_KEEP) keep = nb[k]; }
  CHECK(keep >= 0 && lm_map[keep].number == 5, "the keep beside the start (%d)", keep);
  s.p[0].store[0] = T_KEEP;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, keep));
  CHECK(s.dice[LM_DIE_FREE] != 0, "the keep gave a free die");
  int pts0 = s.p[0].points;
  CHECK(pts0 == lm_region_points(lm_map[keep].region, 0), "filling the two-keep region scored %d (want %d)", pts0, lm_region_points(lm_map[keep].region, 0));
  CHECK(lm_region_points(lm_map[keep].region, 0) == 3 + 10 && lm_region_points(lm_map[keep].region, 4) == 3 + 2, "region points shrink with the seasons");
  s.p[0].store[1] = T_BARGE;
  s.p[0].workers = 0;
  int lake2 = -1;
  { int n = lm_neighbours(keep, nb); for (int k = 0; k < n; k++) if (lm_map[nb[k]].kind == K_LAKE && s.p[0].estate[nb[k]] == LM_NONE) lake2 = nb[k]; }
  CHECK(lake2 >= 0 && listed(&s, lm_move(M_BUILD, LM_DIE_FREE, 1, lake2)), "the free die builds on any number");
  /* flocks: their animals plus the same kind already in the pasture */
  act_state(&s, 1, 1);
  int past[3], np = 0;
  for (int i = 0; i < LM_SPACES && np < 3; i++)
    if (lm_map[i].kind == K_PASTURE && lm_region_size[lm_map[i].region] == 3) past[np++] = i;
  CHECK(np == 3, "a three-space pasture");
  s.p[0].estate[past[0]] = T_FLOCK0 + A_SHEEP * 3 + 1; /* three sheep */
  s.p[0].store[0] = T_FLOCK0 + A_SHEEP * 3 + 0;        /* two sheep */
  int spot = -1;
  for (int k = 1; k < 3; k++)
    if (lm_can_place(&s, 0, s.p[0].store[0], past[k], true, 0)) spot = past[k];
  CHECK(spot >= 0, "a place beside the sheep");
  s.dice[0] = (uint8_t)lm_map[spot].number;
  int before = s.p[0].points;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, spot));
  CHECK(s.p[0].points == before + 5, "two sheep beside three score 5 (got %d)", s.p[0].points - before);
  /* workshops: a region holds each once; the mint, the hostel, the bell tower */
  act_state(&s, 6, 6);
  int craft[2] = { -1, -1 };
  for (int i = 0; i < LM_SPACES; i++)
    if (lm_map[i].kind == K_CRAFT && lm_region_size[lm_map[i].region] == 5) { if (craft[0] < 0) craft[0] = i; }
  for (int i = 0; i < LM_SPACES; i++)
    if (lm_map[i].kind == K_CRAFT && i != craft[0] && lm_map[i].region == lm_map[craft[0]].region) { int n = lm_neighbours(i, nb); for (int k = 0; k < n; k++) if (nb[k] == craft[0]) craft[1] = i; }
  CHECK(craft[1] >= 0, "two touching workshop spaces");
  s.p[0].estate[craft[0]] = T_CRAFT0 + W_MINT;
  CHECK(!lm_can_place(&s, 0, T_CRAFT0 + W_MINT, craft[1], true, 0), "a second mint in one region");
  CHECK(lm_can_place(&s, 0, T_CRAFT0 + W_INN, craft[1], true, 0), "a hostel beside the mint");
  int w0 = s.p[0].workers;
  s.p[0].store[0] = T_CRAFT0 + W_INN;
  s.dice[0] = (uint8_t)lm_map[craft[1]].number;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, craft[1]));
  CHECK(s.p[0].workers == w0 + 3, "the hostel: three farmhands");
  /* the joinery: a workshop from any stall */
  act_state(&s, 4, 4);
  int c0 = space_of(K_CRAFT, 6, true);
  CHECK(c0 >= 0, "a workshop space of 6 beside the start");
  s.dice[0] = 6;
  s.p[0].store[0] = T_CRAFT0 + W_JOINERY;
  s.depot[2][0] = T_CRAFT0 + W_MINT;
  s.depot[4][1] = T_BARGE;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, c0));
  CHECK(s.phase == ST_FREE_TAKE && listed(&s, lm_move(M_TAKE, LM_DIE_EFFECT, 2, 0)) && !listed(&s, lm_move(M_TAKE, LM_DIE_EFFECT, 4, 1)), "the joinery offers the mint, not the barge");
  lm_apply(&s, lm_move(M_TAKE, LM_DIE_EFFECT, 2, 0));
  CHECK(s.p[0].store[0] == T_CRAFT0 + W_MINT && s.phase == ST_ACT, "the joinery took the mint");
  /* the moot hall: any number */
  act_state(&s, 1, 1);
  s.dice[0] = (uint8_t)lm_map[c0].number;
  s.p[0].store[0] = T_CRAFT0 + W_MOOT;
  s.p[0].store[1] = T_BARGE;
  lm_apply(&s, lm_move(M_BUILD, 0, 0, c0));
  CHECK(s.phase == ST_FREE_BUILD && listed(&s, lm_move(M_BUILD, LM_DIE_EFFECT, 1, lake)), "the moot hall builds the barge on a 5 with no die");
  /* the turn ends once the dice are spent and nothing can be bought */
  act_state(&s, 2, 4);
  lm_apply(&s, lm_move(M_HIRE, 0, 0, 0));
  CHECK(s.phase == ST_ACT && s.seat == 0, "one die left");
  lm_apply(&s, lm_move(M_HIRE, 1, 0, 0));
  CHECK(s.phase == ST_ROLL && s.seat == 1, "both dice spent: the next seat rolls");
  act_state(&s, 2, 4);
  s.market[1] = T_QUARRY;
  s.p[0].silver = 2;
  lm_apply(&s, lm_move(M_HIRE, 0, 0, 0));
  lm_apply(&s, lm_move(M_HIRE, 1, 0, 0));
  CHECK(s.phase == ST_ACT && listed(&s, lm_move(M_BUY, 0, 1, 0)) && listed(&s, lm_move(M_DONE, 0, 0, 0)), "silver to spend: buy or end");
  lm_apply(&s, lm_move(M_BUY, 0, 1, 0));
  CHECK(s.phase == ST_ROLL && s.p[0].silver == 0 && s.p[0].store[0] == T_QUARRY, "bought, and the turn ended");
  /* the season ends: quarries pay */
  act_state(&s, 1, 1);
  s.round = LM_ROUNDS - 1;
  s.turns = 1;
  s.seat = 1;
  int qs = -1;
  for (int i = 0; i < LM_SPACES; i++) if (lm_map[i].kind == K_QUARRY) qs = i;
  s.p[1].estate[qs] = T_QUARRY;
  int silver = s.p[1].silver;
  lm_apply(&s, lm_move(M_HIRE, 0, 0, 0));
  lm_apply(&s, lm_move(M_HIRE, 1, 0, 0));
  CHECK(s.season == 1 && s.round == 0 && s.phase == ST_REFILL && s.p[1].silver == silver + 1, "the season ended and the quarry paid");
  /* scrolls at the end */
  lm_player pl;
  memset(&pl, 0, sizeof pl);
  memset(pl.estate, LM_NONE, sizeof pl.estate);
  memset(pl.store, LM_NONE, sizeof pl.store);
  pl.estate[LM_START] = T_KEEP;
  pl.estate[keep] = T_KEEP;
  pl.estate[0] = T_SCROLL0 + S_KEEPS;
  CHECK(lm_scroll_points(&pl, S_KEEPS) == 6 && lm_end_points(&pl) == 6, "the keep annals with two keeps");
  pl.silver = 3, pl.workers = 5, pl.goods[0] = 3;
  CHECK(lm_end_points(&pl) == 6 + 3 + 2 + 1, "silver, farmhands and crates at the end");
  /* CONTROL: the tile count catches a tile that vanished */
  lm_init(&s, 3, 4);
  bk_settle(&G[3], &s, &s.rng, NULL);
  int tiles = lm_tiles_total(&s);
  CHECK(invariants(&s, tiles) == NULL, "a fresh table");
  lm_state bad = s;
  bad.depot[0][0] = LM_NONE;
  CONTROL(invariants(&bad, tiles) != NULL, "a tile taken off the table is missed");
}

/* ── full games ────────────────────────────────────────────────────── */

typedef bk_move (*chooser)(const lm_state *s, int seat, void *user);

static bk_move choose_random(const lm_state *s, int seat, void *user) {
  (void)seat;
  cw_rng *r = user;
  bk_move mv[BK_MAX_MOVES];
  int n = lm_moves(s, mv, BK_MAX_MOVES);
  if (n <= 0) CW_FATAL("rules_test: no moves");
  return mv[cw_rng_int(r, 0, n - 1)];
}

/* plays to the end; returns the winners; fails on any broken invariant */
static unsigned play(int players, uint64_t seed, chooser choose[BK_MAX_SEATS], void *user[BK_MAX_SEATS], int *decisions, uint64_t *hash, int *scores) {
  lm_state s;
  lm_init(&s, players, seed);
  cw_rng chance;
  cw_rng_seed(&chance, seed * 77 + 1);
  bk_settle(&G[players], &s, &chance, NULL);
  int tiles = lm_tiles_total(&s), n = 0;
  while (!lm_terminal(&s)) {
    int seat = lm_turn(&s);
    bk_move m = choose[seat](&s, seat, user[seat]);
    if (!bk_is_legal(&G[players], &s, m)) { CHECK(false, "an illegal move chosen"); break; }
    lm_apply(&s, m);
    bk_settle(&G[players], &s, &chance, NULL);
    const char *why = invariants(&s, tiles);
    if (why) { CHECK(false, "%s (seed %llu, decision %d)", why, (unsigned long long)seed, n); break; }
    if (++n > 4000) { CHECK(false, "a game of more than 4000 decisions"); break; }
  }
  if (decisions) *decisions = n;
  if (hash) *hash = lm_hash(&s);
  if (scores)
    for (int i = 0; i < players; i++) scores[i] = lm_score(&s.p[i]);
  CHECK(s.season == LM_SEASONS, "the game ended in season %d", s.season);
  unsigned w = lm_winners(&s);
  CHECK(w != 0 && w < (1u << players), "a legal winner (%u)", w);
  return w;
}

static void test_random_games(void) {
  for (int players = 2; players <= 4; players++) {
    int total = 0;
    for (uint64_t seed = 1; seed <= 30; seed++) {
      cw_rng r[4];
      chooser ch[4];
      void *u[4];
      for (int i = 0; i < 4; i++) cw_rng_seed(&r[i], seed * 10 + (uint64_t)i), ch[i] = choose_random, u[i] = &r[i];
      int d = 0;
      play(players, seed, ch, u, &d, NULL, NULL);
      total += d;
    }
    printf("random games, %d seats: 30 played to a legal winner (%d decisions a game)\n", players, total / 30);
  }
  /* determinism, and its control */
  uint64_t h[3];
  for (int k = 0; k < 3; k++) {
    cw_rng r[4];
    chooser ch[4];
    void *u[4];
    for (int i = 0; i < 4; i++) cw_rng_seed(&r[i], 500 + (uint64_t)i), ch[i] = choose_random, u[i] = &r[i];
    play(3, k < 2 ? 42 : 43, ch, u, NULL, &h[k], NULL);
  }
  CHECK(h[0] == h[1], "the same seed and choices give the same game");
  CONTROL(h[0] != h[2], "another seed gives another game");
  /* CONTROL: bk_is_legal refuses a move nobody listed */
  lm_state s;
  lm_init(&s, 2, 3);
  bk_settle(&G[2], &s, &s.rng, NULL);
  CONTROL(!bk_is_legal(&G[2], &s, lm_move(M_BUILD, 0, 0, 0)), "a build onto the far corner is refused");
}

static bk_move choose_cpu(const lm_state *s, int seat, void *user) {
  (void)seat;
  return lm_cpu_choose(user, s);
}

static unsigned cpu_game(int players, uint64_t seed, const int *levels, int *decisions, int *scores) {
  lm_cpu *c[4];
  chooser ch[4];
  void *u[4];
  for (int i = 0; i < players; i++) c[i] = lm_cpu_new(players, levels[i], seed * 131 + (uint64_t)i), ch[i] = choose_cpu, u[i] = c[i];
  unsigned w = play(players, seed, ch, u, decisions, NULL, scores);
  for (int i = 0; i < players; i++) lm_cpu_free(c[i]);
  return w;
}

static void test_cpu_games(void) {
  for (int players = 2; players <= 4; players++) {
    int lv[4] = { 2, 1, 0, 1 }, sc[4] = { 0 }, d = 0;
    unsigned w = cpu_game(players, 7, lv, &d, sc);
    printf("cpu game, %d seats (Hard, Normal, Easy, Normal): scores", players);
    for (int i = 0; i < players; i++) printf(" %d", sc[i]);
    printf(", winners %u, %d decisions\n", w, d);
  }
}

static float duel(int players, int a, int b, int n, float *avg_a, float *avg_b) {
  float wins = 0;
  int sa = 0, sb = 0, games = 0;
  for (int i = 0; i < n; i++)
    for (int swap = 0; swap < players; swap++) {
      int levels[4] = { b, b, b, b };
      levels[swap] = a;
      int sc[4];
      unsigned w = cpu_game(players, 5000 + (uint64_t)i, levels, NULL, sc);
      sa += sc[swap];
      for (int k = 0; k < players; k++)
        if (k != swap) sb += sc[k];
      int nw = 0;
      for (int k = 0; k < players; k++) nw += (w >> k) & 1u;
      if ((w >> swap) & 1u) wins += 1.0f / (float)nw;
      games++;
      if (swap == 1 && players > 2) break;
    }
  *avg_a = (float)sa / (float)games;
  *avg_b = (float)sb / (float)(games * (players - 1));
  return wins / (float)games;
}

static int bench(int players, int n, uint64_t seed0, int argc, char **argv) {
  float scale = 0;
  if (argc > 1 && !strcmp(argv[0], "scale")) scale = (float)atof(argv[1]);
  static const int PAIRS[6][2] = { { 0, 1 }, { 1, 0 }, { 0, 2 }, { 2, 0 }, { 1, 2 }, { 2, 1 } };
  static const int THREE[6][3] = { { 0, 1, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 0, 2, 1 }, { 2, 1, 0 }, { 1, 0, 2 } };
  static const int FOUR[4] = { 2, 1, 1, 0 };
  for (int i = 0; i < n; i++) {
    int lv[4];
    for (int k = 0; k < players; k++) lv[k] = players == 2 ? PAIRS[i % 6][k] : players == 3 ? THREE[i % 6][k] : FOUR[(k + i) % 4];
    uint64_t seed = seed0 + (uint64_t)i;
    lm_cpu *cpus[4];
    chooser ch[4];
    void *u[4];
    for (int k = 0; k < players; k++) {
      cpus[k] = lm_cpu_new(players, lv[k], seed * 131 + (uint64_t)k);
      if (scale > 0) lm_cpu_set_scale(cpus[k], scale);
      ch[k] = choose_cpu, u[k] = cpus[k];
    }
    int sc[4] = { 0 }, d = 0;
    unsigned w = play(players, seed, ch, u, &d, NULL, sc);
    for (int k = 0; k < players; k++) lm_cpu_free(cpus[k]);
    int best = -1000, next = -1000;
    for (int k = 0; k < players; k++) {
      if (sc[k] > best) next = best, best = sc[k];
      else if (sc[k] > next) next = sc[k];
    }
    printf("game seed %llu players %d levels", (unsigned long long)seed, players);
    for (int k = 0; k < players; k++) printf(" %d", lv[k]);
    printf(" scores");
    for (int k = 0; k < players; k++) printf(" %d", sc[k]);
    printf(" winners %u margin %d decisions %d\n", w, best - next, d);
    fflush(stdout);
  }
  return failures ? 1 : 0;
}

int main(int argc, char **argv) {
  for (int p = 2; p <= 4; p++) lm_game(&G[p], p);
  if (argc > 4 && !strcmp(argv[1], "bench")) return bench(atoi(argv[2]), atoi(argv[3]), strtoull(argv[4], NULL, 10), argc - 5, argv + 5);
  test_units();
  test_random_games();
  test_cpu_games();
  if (argc > 2 && !strcmp(argv[1], "strength")) {
    int n = atoi(argv[2]);
    float x[6];
    float ne = duel(2, 1, 0, n, &x[0], &x[1]), he = duel(2, 2, 0, n, &x[2], &x[3]), hn = duel(2, 2, 1, n, &x[4], &x[5]);
    printf("strength, two seats, %d seeds x2 seats (win rate, mean scores):\n  Normal vs Easy %.2f (%.1f vs %.1f)\n  Hard vs Easy %.2f (%.1f vs %.1f)\n  Hard vs Normal %.2f (%.1f vs %.1f)\n",
           n, ne, x[0], x[1], he, x[2], x[3], hn, x[4], x[5]);
    CHECK(ne > 0.55f && he > 0.65f && hn > 0.52f, "levels are not ordered");
    float h4 = duel(4, 2, 0, (n + 1) / 2, &x[0], &x[1]);
    printf("  four seats, Hard against three Easy: Hard wins %.2f (an even share is 0.25; %.1f vs %.1f)\n", h4, x[0], x[1]);
    CHECK(h4 > 0.4f, "Hard does not lead a four-seat table of Easy");
    float ee = duel(2, 1, 1, n, &x[0], &x[1]);
    printf("  Normal vs Normal %.2f (the control: one level against itself is even)\n", ee);
    CONTROL(!(ee > 0.55f), "the ordering check fails a level against itself");
  }
  if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
  printf("larchmere rules: ok\n");
  return 0;
}
