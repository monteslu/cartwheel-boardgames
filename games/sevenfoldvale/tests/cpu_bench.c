/* Sevenfold Vale CPU levels against each other over seeded games, as the game runs them (sv_cpu_options, the
 * search seeded per decision from the state hash). Seats rotate each game so no level keeps the first seat.
 *
 *   sevenfoldvale_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and B; with three or four players A sits on the even seats. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: sevenfoldvale_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  int wa = 0, wb = 0;
  double sa = 0, sb = 0;
  clock_t t0 = clock();
  for (int gi = 0; gi < games; gi++) {
    int lv[4];
    for (int i = 0; i < players; i++) lv[i] = ((i + gi) % 2 == 0) ? la : lb;
    sv_state s0;
    sv_setup(&s0, players, seed0 + (uint64_t)gi);
    const bk_game *g = &SV_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed0 + (uint64_t)gi);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      sv_cpu_options(lv[seat], &o);
      o.seed = bk_seed_mix(0xbe5cu ^ (uint64_t)seat ^ (uint64_t)gi << 8, bk_match_hash(m));
      cw_search *se = cw_search_new(g, &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      cw_search_free(se);
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
    }
    const sv_state *st = bk_match_state(m);
    int w = sv_winner(st);
    if (((w + gi) % 2) == 0) wa++;
    else wb++;
    int na = 0, nb = 0;
    for (int i = 0; i < players; i++) (((i + gi) % 2) == 0 ? (sa += st->p[i].vp, na++) : (sb += st->p[i].vp, nb++));
    fprintf(stderr, "game %d: winner seat %d (level %d)", gi, w, lv[w]);
    for (int i = 0; i < players; i++)
      fprintf(stderr, " | L%d %s %d pts", lv[i], SV_FOLK[st->p[i].folk].name, st->p[i].vp);
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  int na = (players + 1) / 2, nb = players / 2;
  printf("level %d vs level %d, %d players, %d games: %d to %d (mean score %.1f vs %.1f, %.1f s a game)\n", la, lb, players, games, wa, wb,
         sa / games / na, sb / games / nb, (double)(clock() - t0) / CLOCKS_PER_SEC / games);
  return 0;
}
