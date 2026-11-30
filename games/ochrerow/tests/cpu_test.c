/* Ochre Row CPU tests: full games of computer traders at every level and seat count end with a legal winner, the same
 * seed plays the same game (and another seed another: the control). With an argument N > 0, the levels' strength:
 * two-seat games, N per pairing with the seats swapped every other game, must be ordered (Normal beats Easy, Hard beats
 * Normal, Hard beats Easy, each more than half), and Hard against two Easy seats at three players.
 *
 *   ochrerow_cpu_test [N]      (tests/ochrerow-rules.mjs runs it) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_match.h"
#include "cpu.h"
#include "rules.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(cond, ...) do { CHECK(cond, __VA_ARGS__); if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } } while (0)

static bk_game G[5];

/* one game, levels per seat; returns the winner (-1 on a failure); hash and turns out */
static int game(int players, const int *level, uint64_t seed, uint64_t *hash, int *turns, int *score) {
  or_state s0;
  or_new(&s0, players);
  bk_match *m = bk_match_new(&G[players], &s0, seed);
  bk_match_set_legal(m, or_legal, NULL);
  int decisions = 0;
  while (!bk_match_over(m)) {
    const or_state *st = bk_match_state(m);
    bk_move mv = or_cpu_move(&G[players], st, level[st->seat], bk_seed_mix(seed, bk_match_hash(m)), NULL);
    if (!bk_match_play(m, mv)) { fprintf(stderr, "the match refused a CPU move\n"); bk_match_free(m); return -1; }
    if (++decisions > 3000) { fprintf(stderr, "no end\n"); bk_match_free(m); return -1; }
  }
  const or_state *st = bk_match_state(m);
  int w = or_winner(st);
  if (hash) *hash = bk_match_hash(m);
  if (turns) *turns = st->turns;
  if (score)
    for (int s = 0; s < players; s++) score[s] = or_score(st, s);
  bk_match_free(m);
  return w;
}

int main(int argc, char **argv) {
  int n = argc > 1 ? atoi(argv[1]) : 0;
  for (int p = 2; p <= 4; p++) or_rules(&G[p], p);
  /* a full game at every level and seat count */
  for (int p = 2; p <= 4; p++)
    for (int lv = 0; lv < 3; lv++) {
      int level[4] = {lv, lv, lv, lv}, turns = 0, score[4] = {0};
      uint64_t h;
      int w = game(p, level, 500 + (uint64_t)(p * 3 + lv), &h, &turns, score);
      CHECK(w >= 0 && w < p && turns < OR_MAX_TURNS, "%d players, all level %d: a legal winner (%d) in %d turns", p, lv, w, turns);
      printf("all level %d, %d players: seat %d wins in %d turns, scores %d %d %d %d\n", lv, p, w, turns, score[0], score[1], score[2], score[3]);
    }
  {
    int level[3] = {2, 1, 0};
    uint64_t a, b, c;
    game(3, level, 77, &a, NULL, NULL);
    game(3, level, 77, &b, NULL, NULL);
    game(3, level, 78, &c, NULL, NULL);
    CHECK(a == b, "the same seed plays the same CPU game");
    CONTROL(a != c, "another seed plays another CPU game");
  }
  if (n > 0) {
    static const int PAIRS[3][2] = {{1, 0}, {2, 1}, {2, 0}};
    static const char *NAMES[3] = {"Easy", "Normal", "Hard"};
    for (int i = 0; i < 3; i++) {
      int hi = PAIRS[i][0], lo = PAIRS[i][1], won = 0, played = 0;
      for (int g = 0; g < n; g++) {
        int level[2];
        int seat_hi = g & 1;
        level[seat_hi] = hi, level[seat_hi ^ 1] = lo;
        int w = game(2, level, 9000 + (uint64_t)g * 13 + (uint64_t)i * 1000, NULL, NULL, NULL);
        if (w < 0) continue;
        played++;
        won += w == seat_hi;
      }
      printf("%s vs %s: %d of %d (%.0f%%)\n", NAMES[hi], NAMES[lo], won, played, played ? 100.0 * won / played : 0);
      CHECK(played == n && won * 2 > played, "%s should beat %s more than half the time (%d of %d)", NAMES[hi], NAMES[lo], won, played);
    }
    int won = 0;
    for (int g = 0; g < n; g++) {
      int level[3] = {0, 0, 0}, hs = g % 3;
      level[hs] = 2;
      int w = game(3, level, 20000 + (uint64_t)g, NULL, NULL, NULL);
      won += w == hs;
    }
    printf("Hard vs two Easy (3 players): %d of %d (%.0f%%)\n", won, n, 100.0 * won / n);
    CHECK(won * 3 > n, "Hard should win more than a third of three-seat games against Easy (%d of %d)", won, n);
  }
  printf("%s\n", fails ? "FAILED" : "ok");
  return fails ? 1 : 0;
}
