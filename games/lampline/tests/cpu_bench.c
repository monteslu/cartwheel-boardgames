/* Lampline CPU bench: CPU levels against each other over seeded games (native only).
 *   lampline_cpu_bench <games> <players> <level seat 0> <level seat 1> [...]   (levels 0 Easy, 1 Normal, 2 Hard)
 *   lampline_cpu_bench seat <players> <seed> [map]   the seat that opens a game of that seed (for tests' seeds)
 * LAMPLINE_BENCH_MAP=<n> plays every game on that map (default: the maps in turn).
 * Seats rotate through the levels game by game so no level always moves first; prints each level's wins and the
 * mean scores. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

int main(int argc, char **argv) {
  if (argc >= 4 && !strcmp(argv[1], "seat")) {
    ll_state s;
    ll_init(&s, atoi(argv[2]), argc > 4 ? atoi(argv[4]) : 0, strtoull(argv[3], NULL, 10));
    printf("%d\n", s.start_seat);
    return 0;
  }
  if (argc < 5) { fprintf(stderr, "usage: lampline_cpu_bench <games> <players> <level>...\n"); return 2; }
  int games = atoi(argv[1]), players = atoi(argv[2]), lv[LL_MAX_P];
  if (argc < 3 + players) { fprintf(stderr, "a level for each seat\n"); return 2; }
  for (int p = 0; p < players; p++) lv[p] = atoi(argv[3 + p]);
  bk_game planner[3], rules;
  for (int l = 0; l < 3; l++) ll_search_game(&planner[l], players, l);
  ll_game(&rules, players);
  const char *bm = getenv("LAMPLINE_BENCH_MAP");
  int only = bm && *bm ? atoi(bm) : -1;
  if (only >= LL_NMAPS) { fprintf(stderr, "no map %d\n", only); return 2; }
  int wins[3] = { 0 }, seats[3] = { 0 };
  double pts[3] = { 0 };
  for (int g = 0; g < games; g++) {
    int map = only >= 0 ? only : g % LL_NMAPS, level[LL_MAX_P];
    for (int p = 0; p < players; p++) level[p] = lv[(p + g) % players];
    ll_state s;
    ll_init(&s, players, map, 7000 + (uint64_t)g);
    cw_rng chance;
    cw_rng_seed(&chance, bk_seed_mix(7000 + (uint64_t)g, 0xbe));
    int dec = 0;
    while (!ll_terminal(&s, NULL)) {
      if (ll_turn(&s, NULL) == BK_CHANCE) { bk_settle(&rules, &s, &chance, NULL); continue; }
      cw_search_options o;
      ll_cpu_options(level[s.cur], bk_seed_mix(7000 + (uint64_t)g, (uint64_t)dec++), &o);
      cw_search *sr = cw_search_new(&planner[level[s.cur]], &o);
      bk_move m;
      if (!cw_search_run(sr, &s, &m)) { fprintf(stderr, "search refused\n"); return 1; }
      cw_search_free(sr);
      ll_apply(&s, m, NULL);
    }
    int w = s.result;
    wins[level[w]]++;
    for (int p = 0; p < players; p++) seats[level[p]]++, pts[level[p]] += s.score[p];
    printf("game %d map %s: ", g, LL_MAPS[map].key);
    for (int p = 0; p < players; p++) printf("%s%d(L%d)", p ? " " : "", s.score[p], level[p]);
    printf(" winner L%d, %d turns\n", level[w], s.turns);
    fflush(stdout);
  }
  for (int l = 0; l < 3; l++)
    if (seats[l]) printf("level %d: %d wins of %d games over %d seats, mean score %.1f\n", l, wins[l], games, seats[l], pts[l] / seats[l]);
  return 0;
}
