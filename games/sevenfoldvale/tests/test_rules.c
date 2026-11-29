/* Sevenfold Vale rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   sevenfoldvale_test_rules [games-per-count] [cpu-games-per-count]   */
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
static const char *invariant_error(const sv_state *s) {
  const sv_map_def *m = sv_map();
  int cnt[SV_MAX_PLAYERS][SV_B_KINDS];
  memset(cnt, 0, sizeof cnt);
  for (int h = 0; h < m->nhex; h++) {
    if (s->bld[h]) {
      if (s->owner[h] < 0 || s->owner[h] >= s->players) return "a building without an owner";
      if (s->bld[h] >= SV_B_KINDS) return "an unknown building";
      if (s->terrain[h] != s->p[s->owner[h]].folk) return "a building off its owner's home land";
      cnt[s->owner[h]][s->bld[h]]++;
    } else if (s->owner[h] != -1) return "an owner on an empty hex";
    if ((m->terrain[h] == SV_T_RIVER) != (s->terrain[h] == SV_T_RIVER)) return "a river reshaped, or land turned to river";
    if (s->town[h] && !s->bld[h]) return "a town mark on an empty hex";
  }
  for (int i = 0; i < s->players; i++) {
    const sv_player *p = &s->p[i];
    if (p->coins < 0 || p->workers < 0 || p->sages < 0) return "a negative resource";
    if (p->bowl[0] < 0 || p->bowl[1] < 0 || p->bowl[2] < 0 || p->bowl[0] + p->bowl[1] + p->bowl[2] > 12) return "power bowls out of range";
    if (p->ship < 0 || p->ship > 3 || p->dig < 0 || p->dig > 2) return "shipping or digging out of range";
    if (p->keys < 0) return "negative keys";
    for (int t = 0; t < SV_PATHS; t++) {
      if (p->path[t] < 0 || p->path[t] > SV_PATH_TOP) return "a path step out of range";
      if (p->path[t] == SV_PATH_TOP && s->path_top[t] != i) return "a path top without its mark";
    }
    for (int b = 1; b < SV_B_KINDS; b++) {
      if (cnt[i][b] > SV_BUILD_LIMIT[b]) return "more buildings than the supply";
      if (cnt[i][b] != s->count[i][b]) return "the building counts do not match the board";
    }
  }
  int owned[SV_BOONS] = { 0 };
  for (int b = 0; b < SV_BOONS; b++)
    if (s->boon_owner[b] >= 0) {
      if (s->round > 0 && s->p[s->boon_owner[b]].boon != b) return "a boon owner that does not hold it";
      owned[b]++;
    }
  for (int k = 0; k < SV_TOWN_KINDS; k++)
    if (s->town_left[k] > 2) return "town tiles out of range";
  if (s->round > SV_ROUNDS) return "past the last round";
  return NULL;
}

typedef struct result { int winner, moves, towns, leeches, kinds; uint64_t hash; int vp[4]; bool ok; } result;
typedef bk_move (*policy_fn)(const sv_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx);

static bk_move pol_uniform(const sv_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx) {
  (void)s, (void)ctx;
  /* uniform, but pass rarely so games are not all passes */
  for (int tries = 0; tries < 4; tries++) {
    bk_move m = mv[cw_rng_int(rng, 0, n - 1)];
    if (sv_mv_kind(m) != SV_MV_PASS || tries == 3) return m;
  }
  return mv[0];
}
static bk_move pol_playout(const sv_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx) {
  (void)ctx;
  const bk_game *g = &SV_RULES[s->players];
  return g->playout(s, mv, n, rng, g->user);
}
static bk_move pol_cpu(const sv_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx) {
  (void)mv, (void)n, (void)rng;
  const int *lv = ctx;
  int seat = sv_turn(s);
  cw_search_options o;
  sv_cpu_options(lv[seat], &o);
  o.seed = bk_seed_mix(0x5eedu ^ (uint64_t)seat, bk_hash(&SV_RULES[s->players], s));
  cw_search *se = cw_search_new(&SV_RULES[s->players], &o);
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(se, s, &m)) CW_FATAL("search refused a seat's turn");
  cw_search_free(se);
  return m;
}

static result play(int players, uint64_t seed, policy_fn pol, void *ctx, bool check_all) {
  const bk_game *g = &SV_RULES[players];
  sv_state s0;
  sv_setup(&s0, players, seed);
  bk_match *m = bk_match_new(g, &s0, seed);
  cw_rng rng;
  cw_rng_seed(&rng, seed * 31 + 7);
  result r = { .ok = true };
  bool kind_seen[SV_MV_KINDS] = { 0 };
  while (!bk_match_over(m) && r.moves < 4000) {
    const sv_state *s = bk_match_state(m);
    bk_move mv[BK_MAX_MOVES];
    int n = bk_match_moves(m, mv, BK_MAX_MOVES);
    if (n <= 0) { r.ok = false; fprintf(stderr, "no moves in phase %d (seed %llu)\n", s->phase, (unsigned long long)seed); break; }
    bk_move c = pol(s, mv, n, &rng, ctx);
    int towns0 = 0;
    for (int k = 0; k < SV_TOWN_KINDS; k++) towns0 += s->town_left[k];
    int phase0 = s->phase;
    kind_seen[sv_mv_kind(c)] = true;
    if (!bk_match_play(m, c)) { r.ok = false; fprintf(stderr, "a listed move was refused\n"); break; }
    r.moves++;
    s = bk_match_state(m);
    int towns1 = 0;
    for (int k = 0; k < SV_TOWN_KINDS; k++) towns1 += s->town_left[k];
    r.towns += towns0 - towns1;
    r.leeches += phase0 == SV_PH_LEECH && sv_mv_kind(c) == SV_MV_TAKE;
    if (check_all) {
      const char *e = invariant_error(s);
      if (e) { r.ok = false; fprintf(stderr, "invariant: %s (seed %llu, move %d)\n", e, (unsigned long long)seed, r.moves); break; }
    }
  }
  const sv_state *s = bk_match_state(m);
  r.winner = sv_winner(s);
  r.hash = bk_match_hash(m);
  for (int i = 0; i < players; i++) r.vp[i] = s->p[i].vp;
  for (int k = 0; k < SV_MV_KINDS; k++) r.kinds += kind_seen[k];
  if (!bk_match_over(m)) { r.ok = false; fprintf(stderr, "game did not end in %d moves\n", r.moves); }
  bk_match_free(m);
  return r;
}

/* a state after setup with each seat's folk and cottages chosen by the playout policy */
static void after_setup(sv_state *s, int players, uint64_t seed) {
  sv_setup(s, players, seed);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  const bk_game *g = &SV_RULES[players];
  while (s->round == 0) {
    bk_move mv[BK_MAX_MOVES];
    int n = g->moves(s, mv, BK_MAX_MOVES, NULL);
    g->apply(s, g->playout(s, mv, n, &rng, NULL), NULL);
  }
}

static bool listed(const sv_state *s, bk_move m) { return bk_is_legal(&SV_RULES[s->players], s, m); }

static void unit_checks(void) {
  sv_state s;
  sv_setup(&s, 3, 1);
  CHECK(s.phase == SV_PH_FOLK && sv_current(&s) == 0, "setup starts with seat 0 choosing a folk");
  int inplay = 0;
  for (int b = 0; b < SV_BOONS; b++) inplay += s.boon_owner[b] == -1;
  CHECK(inplay == 6, "three players: six boons in play (%d)", inplay);
  sv_state s2;
  sv_setup(&s2, 3, 2);
  CONTROL(memcmp(s.tiles, s2.tiles, sizeof s.tiles) != 0 || memcmp(s.boon_owner, s2.boon_owner, sizeof s.boon_owner) != 0,
          "another seed draws other round tiles or boons");
  /* the cycle */
  s.p[0].folk = SV_F_HAYWARDS;
  CHECK(sv_steps(&s, 0, SV_T_REDROCK) == 1 && sv_steps(&s, 0, SV_T_GROVE) == 1 && sv_steps(&s, 0, SV_T_HEATH) == 3 &&
            sv_steps(&s, 0, SV_T_CRAG) == 3 && sv_steps(&s, 0, SV_T_FEN) == 2 && sv_steps(&s, 0, SV_T_MEADOW) == 0,
        "the land cycle wraps: Meadow is one step from Redrock and Grove, three from Heath and Crag");
  CONTROL(sv_steps(&s, 0, SV_T_REDROCK) != 6, "a cycle without the wrap would put Redrock 6 steps from Meadow");

  /* paying with power, burning when bowl III is short */
  after_setup(&s, 2, 5);
  sv_player *p = &s.p[0];
  p->coins = 0, p->workers = 0, p->sages = 0;
  p->bowl[0] = 4, p->bowl[1] = 6, p->bowl[2] = 2;
  CHECK(sv_power_for(&s, 0, (sv_cost){ 2, 1, 0 }) == 5, "2 coins and a worker short take 5 power");
  CHECK(sv_power_for(&s, 0, (sv_cost){ 0, 0, 2 }) == -1, "2 sages (10 power) are more than 2 + 6/2");
  CONTROL(sv_power_for(&s, 0, (sv_cost){ 0, 2, 0 }) == -1, "two workers short (6 power) with only 5 available is refused");

  /* settling: reachable land only; the cottage after a reshape is a question */
  after_setup(&s, 2, 9);
  int seat = sv_current(&s), home = s.p[seat].folk, near = -1, far = -1;
  s.p[seat].workers = 9;
  for (int h = 0; h < sv_map()->nhex; h++) {
    if (s.bld[h] || s.terrain[h] == SV_T_RIVER) continue;
    bool r = sv_reachable(&s, seat, h);
    if (r && near < 0 && s.terrain[h] != home) near = h;
    if (!r && far < 0) far = h;
  }
  CHECK(near >= 0 && listed(&s, sv_mv(SV_MV_SETTLE, near, 0)), "a reachable hex can be settled");
  CONTROL(far >= 0 && !listed(&s, sv_mv(SV_MV_SETTLE, far, 0)), "a hex out of reach cannot be settled");
  if (near >= 0) {
    sv_state t = s;
    int steps = sv_steps(&t, seat, t.terrain[near]), w0 = t.p[seat].workers;
    t.p[seat].workers = 9, w0 = 9;
    SV_RULES[2].apply(&t, sv_mv(SV_MV_SETTLE, near, 0), NULL);
    CHECK(t.terrain[near] == home && t.p[seat].workers == w0 - steps * sv_step_workers(&t, seat), "reshaping pays %d steps in workers", steps);
    CHECK(t.phase == SV_PH_BUILDQ, "after a reshape the cottage is asked");
  }

  /* power offers: building next to a rival offers power; far from rivals none */
  after_setup(&s, 2, 13);
  {
    int me = sv_current(&s), them = 1 - me, spot = -1, lone = -1;
    for (int h = 0; h < sv_map()->nhex; h++) {
      if (s.bld[h] || s.terrain[h] == SV_T_RIVER) continue;
      if (sv_leech_value(&s, them, h) >= 1 && spot < 0) spot = h;
      if (sv_leech_value(&s, them, h) == 0 && lone < 0) lone = h;
    }
    CHECK(spot >= 0, "a free hex beside a rival exists");
    if (spot >= 0) {
      sv_state t = s;
      t.terrain[spot] = (uint8_t)t.p[me].folk;
      t.p[them].vp = 20;
      for (int d = 0; d < 6; d++) { /* the rival's cottages beside it become markets: an offer worth paying for */
        int k = sv_map()->nb[spot][d];
        if (k >= 0 && t.owner[k] == them && t.bld[k] == SV_B_COTTAGE)
          t.bld[k] = SV_B_MARKET, t.count[them][SV_B_COTTAGE]--, t.count[them][SV_B_MARKET]++;
      }
      t.owner[spot] = -1;
      /* place a cottage of mine next to it so it is reachable, then build there */
      int nb = -1;
      for (int d = 0; d < 6 && nb < 0; d++) {
        int k = sv_map()->nb[spot][d];
        if (k >= 0 && !t.bld[k] && t.terrain[k] != SV_T_RIVER) nb = k;
      }
      if (nb >= 0) {
        t.terrain[nb] = (uint8_t)t.p[me].folk, t.bld[nb] = SV_B_COTTAGE, t.owner[nb] = (int8_t)me, t.count[me][SV_B_COTTAGE]++;
        t.p[me].coins = 10, t.p[me].workers = 5;
        t.p[them].bowl[0] = 6, t.p[them].bowl[1] = 6, t.p[them].bowl[2] = 0;
        CHECK(listed(&t, sv_mv(SV_MV_SETTLE, spot, 0)), "the hex beside the rival can be settled");
        SV_RULES[2].apply(&t, sv_mv(SV_MV_SETTLE, spot, 0), NULL);
        CHECK(t.phase == SV_PH_LEECH && sv_current(&t) == them, "the rival is offered power (phase %d)", t.phase);
        int v = sv_leech_value(&t, them, spot), b1 = t.p[them].bowl[1], vp = t.p[them].vp;
        SV_RULES[2].apply(&t, sv_mv(SV_MV_TAKE, 0, 0), NULL);
        CHECK(t.p[them].bowl[1] == b1 + v && t.p[them].vp == vp - (t.p[them].folk == SV_F_HEATHSEERS ? 0 : v - 1),
              "taking %d power moves %d tokens to bowl II and costs %d points", v, v, v - 1);
        CHECK(t.phase == SV_PH_ACT && sv_current(&t) == them, "then the turn passes on");
      }
    }
    CONTROL(lone >= 0 && sv_leech_value(&s, them, lone) == 0, "a hex with no rival beside it offers nothing");
  }

  /* a town: four joined buildings worth 7 */
  after_setup(&s, 2, 21);
  {
    int me = sv_current(&s), row[4] = { -1, -1, -1, -1 }, n = 0;
    /* a run of four land hexes, each beside the last, all empty */
    for (int h = 0; h < sv_map()->nhex && n < 4; h++) {
      n = 0;
      int at = h;
      while (at >= 0 && n < 4 && !s.bld[at] && s.terrain[at] != SV_T_RIVER) {
        row[n++] = at;
        int nx = sv_map()->nb[at][0];
        at = nx;
      }
    }
    CHECK(n == 4, "a row of four free hexes exists");
    if (n == 4) {
      sv_state t = s;
      static const int B[4] = { SV_B_MARKET, SV_B_MARKET, SV_B_SHRINE, SV_B_COTTAGE };
      for (int i = 0; i < 3; i++) {
        t.terrain[row[i]] = (uint8_t)t.p[me].folk, t.bld[row[i]] = (uint8_t)B[i], t.owner[row[i]] = (int8_t)me;
        t.count[me][B[i]]++;
      }
      t.terrain[row[3]] = (uint8_t)t.p[me].folk;
      t.p[me].coins = 10, t.p[me].workers = 5;
      int vp = t.p[me].vp;
      SV_RULES[2].apply(&t, sv_mv(SV_MV_SETTLE, row[3], 0), NULL);
      CHECK(t.phase == SV_PH_TOWN && sv_current(&t) == me, "four buildings worth 7 found a town (phase %d)", t.phase);
      SV_RULES[2].apply(&t, sv_mv(SV_MV_TOWN, 2, 0), NULL);
      CHECK(t.p[me].keys == 1 && t.p[me].vp >= vp + 9 && t.town[row[0]] && t.town[row[3]], "the town tile pays 9 points and a key");
      sv_state u = s;
      for (int i = 0; i < 2; i++) {
        u.terrain[row[i]] = (uint8_t)u.p[me].folk, u.bld[row[i]] = SV_B_COTTAGE, u.owner[row[i]] = (int8_t)me;
        u.count[me][SV_B_COTTAGE]++;
      }
      u.terrain[row[2]] = (uint8_t)u.p[me].folk;
      u.p[me].coins = 10, u.p[me].workers = 5;
      SV_RULES[2].apply(&u, sv_mv(SV_MV_SETTLE, row[2], 0), NULL);
      CONTROL(u.phase != SV_PH_TOWN, "three cottages (worth 3) found no town");
    }
  }
}

int main(int argc, char **argv) {
  int games = argc > 1 ? atoi(argv[1]) : 12;
  int cpu_games = argc > 2 ? atoi(argv[2]) : 1;
  unit_checks();
  int controls_inv = 0;
  {
    sv_state s;
    after_setup(&s, 2, 3);
    CHECK(invariant_error(&s) == NULL, "the state after setup holds the invariants");
    int h = 0;
    while (sv_map()->terrain[h] != SV_T_RIVER) h++;
    s.bld[h] = SV_B_COTTAGE, s.owner[h] = 0;
    CONTROL(invariant_error(&s) != NULL, "a cottage on a river breaks an invariant (%s)", invariant_error(&s));
    controls_inv++;
  }
  for (int players = 2; players <= 4; players++) {
    int ok = 0, towns = 0, leeches = 0, moves = 0, minkinds = 99;
    for (int i = 0; i < games; i++) {
      result r = play(players, 100 + (uint64_t)i * 17 + (uint64_t)players, i % 2 ? pol_uniform : pol_playout, NULL, true);
      ok += r.ok && r.winner >= 0 && r.winner < players;
      towns += r.towns, leeches += r.leeches, moves += r.moves;
      if (r.kinds < minkinds) minkinds = r.kinds;
    }
    CHECK(ok == games, "%d players: %d of %d random and policy games end with a legal winner", players, ok, games);
    printf("ok   %d players: %d games, %d moves on average, %d towns, %d power taken, at least %d kinds of move a game\n", players,
           games, moves / games, towns, leeches, minkinds);
  }
  /* determinism */
  {
    result a = play(3, 77, pol_playout, NULL, false), b = play(3, 77, pol_playout, NULL, false), c = play(3, 78, pol_playout, NULL, false);
    CHECK(a.hash == b.hash && a.moves == b.moves, "the same seed and policy play the same game");
    CONTROL(a.hash != c.hash, "another seed plays another game");
  }
  /* CPU games through the engine search at every count */
  for (int players = 2; players <= 4; players++)
    for (int i = 0; i < cpu_games; i++) {
      int lv[4] = { 2, 0, 1, 1 };
      result r = play(players, 900 + (uint64_t)players * 3 + (uint64_t)i, pol_cpu, lv, true);
      CHECK(r.ok && r.winner >= 0 && r.winner < players, "%d players: a CPU game ends with a legal winner", players);
      printf("ok   %d-player CPU game: winner seat %d, %d moves, points", players, r.winner, r.moves);
      for (int k = 0; k < players; k++) printf(" %d", r.vp[k]);
      printf("\n");
    }
  if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
  printf("sevenfoldvale rules: all passed\n");
  return 0;
}
