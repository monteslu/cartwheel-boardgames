/* Northlight Fair CPU levels: full CPU-vs-CPU games at every player count and level end after three seasons with a
 * legal winner, the same seed plays the same game, and the levels are ordered: over N seeded two-seat games per
 * pairing (seats swapped every game) Normal beats Easy, Hard beats Normal and Hard beats Easy; and in four-seat games
 * of one Hard, one Normal and two Easy traders (seats rotated) Hard wins most. Prints the win rates.
 *
 *   northlightfair_cpu_test [N]   (N 0: the full games and determinism only) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "cpu.h"
#include "rules.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(cond, ...) do { CHECK(cond, __VA_ARGS__); if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } } while (0)

typedef struct { int winners, moves, seasons; uint64_t hash; long long nodes; int score[4]; } result;

/* level < 0: a seat that plays uniformly at random (the control's baseline) */
static result play(int players, uint64_t seed, const int level[4]) {
  const bk_game *g = nf_rules(players);
  nf_state s;
  nf_setup(&s, players);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  result r = { 0 };
  int steps = 0, season = 0;
  while (!nf_terminal(&s)) {
    bk_settle(g, &s, &rng, NULL);
    if (s.season != season) season = s.season, r.seasons++;
    if (nf_terminal(&s)) break;
    int seat = nf_turn(&s);
    bk_move m;
    if (level[seat] < 0) {
      bk_move mv[BK_MAX_MOVES];
      int n = nf_moves(&s, mv, BK_MAX_MOVES);
      m = mv[cw_rng_u32(&rng) % (uint32_t)n];
    } else {
      cw_search_stats st;
      m = nf_cpu_move(&s, level[seat], seed * 1000003u + (uint64_t)steps, &st);
      r.nodes += st.nodes;
    }
    if (!bk_is_legal(g, &s, m)) { CHECK(0, "the CPU picked an illegal move"); break; }
    nf_apply(&s, m);
    if (s.season != season) season = s.season, r.seasons++;
    if (++steps > 5000) { CHECK(0, "the game did not end"); break; }
  }
  r.seasons += nf_terminal(&s);
  r.winners = nf_winners(&s);
  r.moves = s.moves;
  r.hash = bk_hash(g, &s);
  for (int p = 0; p < players; p++) r.score[p] = s.score[p];
  return r;
}

int main(int argc, char **argv) {
  int n = argc > 1 ? atoi(argv[1]) : 20;
  for (int players = 2; players <= 4; players++)
    for (int lv = 0; lv < 3; lv++) {
      int levels[4] = { lv, lv, lv, lv };
      result r = play(players, 1000 + (uint64_t)players * 10 + (uint64_t)lv, levels);
      CHECK(r.winners && r.winners < (1 << players) && r.seasons == 3, "%dp level %d: winners %d seasons %d", players, lv, r.winners, r.seasons);
      printf("%dp all level %d: winners %d, %d moves, %lld nodes, scores %d %d %d %d\n", players, lv, r.winners, r.moves, r.nodes,
             r.score[0], r.score[1], r.score[2], r.score[3]);
    }
  int lv[4] = { 1, 1, 1, 1 };
  result a = play(3, 42, lv), b = play(3, 42, lv);
  CHECK(a.hash == b.hash, "the same seed plays the same CPU game");
  /* control: an Easy trader against random play must win most; random against random gives no such edge */
  if (n > 0) {
    float easy = 0, rnd = 0;
    for (int i = 0; i < n; i++) {
      int s = i & 1, l1[4], l2[4] = { -1, -1, -1, -1 };
      l1[s] = 0, l1[1 - s] = -1;
      result r = play(2, 9000 + (uint64_t)i, l1);
      easy += (r.winners >> s & 1) ? ((r.winners == 3) ? 0.5f : 1.0f) : 0;
      result q = play(2, 9000 + (uint64_t)i, l2);
      rnd += (q.winners >> s & 1) ? ((q.winners == 3) ? 0.5f : 1.0f) : 0;
    }
    printf("Easy vs random: %.1f of %d; random vs random (seat as Easy's): %.1f of %d\n", easy, n, rnd, n);
    CHECK(easy > 0.6f * (float)n, "Easy beats random play (%.1f of %d)", easy, n);
    CONTROL(rnd < 0.6f * (float)n, "random play beating random play as often as Easy does (%.1f of %d)", rnd, n);
  }
  static const int pairs[3][2] = { { 1, 0 }, { 2, 1 }, { 2, 0 } };
  static const char *names[3] = { "Easy", "Normal", "Hard" };
  for (int k = 0; k < 3 && n > 0; k++) {
    float wins = 0;
    for (int i = 0; i < n; i++) {
      int s = i & 1, levels[4];
      levels[s] = pairs[k][0], levels[1 - s] = pairs[k][1];
      result r = play(2, 5000 + (uint64_t)(k * 1000 + i), levels);
      wins += (r.winners >> s & 1) ? (r.winners == 3 ? 0.5f : 1.0f) : 0;
    }
    printf("%s vs %s (2 seats): %.1f of %d (%.0f%%)\n", names[pairs[k][0]], names[pairs[k][1]], wins, n, 100.0f * wins / (float)n);
    CHECK(wins > 0.5f * (float)n, "%s beats %s (%.1f of %d)", names[pairs[k][0]], names[pairs[k][1]], wins, n);
  }
  if (n > 0) {
    float w[3] = { 0, 0, 0 };
    int games = n / 2 > 4 ? n / 2 : 4;
    for (int i = 0; i < games; i++) {
      int levels[4];
      for (int p = 0; p < 4; p++) levels[(p + i) % 4] = p == 0 ? 2 : p == 1 ? 1 : 0;
      result r = play(4, 7000 + (uint64_t)i, levels);
      int nw = __builtin_popcount((unsigned)r.winners);
      for (int p = 0; p < 4; p++)
        if (r.winners >> p & 1) w[levels[p]] += 1.0f / (float)nw;
    }
    printf("4 seats (Hard, Normal, Easy, Easy; rotated) over %d games: Hard %.1f, Normal %.1f, each Easy %.1f\n", games, w[2], w[1], w[0] / 2);
    CHECK(w[2] > w[1] && w[1] > w[0] / 2, "four seats: Hard wins more than Normal, Normal more than an Easy");
  }
  if (fails) { printf("%d failed\n", fails); return 1; }
  printf("northlightfair cpu: all passed\n");
  return 0;
}
