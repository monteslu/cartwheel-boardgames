/* Ashlar CPU levels against each other over seeded games, as the game runs them (as_cpu_options, the search seeded
 * per decision from the match seed, the seat and the state hash). Level A sits in one seat, level B in the others;
 * the seat of A rotates each game so no level keeps the first seat.
 *
 *   ashlar_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and of B (B: any of its seats). */
#include <stdio.h>
#include <stdlib.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: ashlar_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 3;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  int wa = 0, wb = 0;
  long sa = 0, sb = 0;
  double lvms[3] = { 0 };
  long lvnodes[3] = { 0 }, lvn[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int aseat = gi % players, lv[AS_MAX_P];
    for (int i = 0; i < players; i++) lv[i] = i == aseat ? la : lb;
    as_state s0;
    as_setup(&s0, players);
    uint64_t seed = seed0 + (uint64_t)gi;
    bk_match *m = bk_match_new(&AS_RULES[players], &s0, seed);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      as_cpu_options(lv[seat], &o);
      o.seed = bk_seed_mix(bk_seed_mix(seed, (uint64_t)seat), bk_match_hash(m));
      cw_search *se = cw_search_new(&AS_RULES[players], &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      cw_search_stats st;
      cw_search_get_stats(se, &st);
      lvnodes[lv[seat]] += st.nodes, lvms[lv[seat]] += st.elapsed_ms, lvn[lv[seat]]++;
      cw_search_free(se);
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
    }
    const as_state *st = bk_match_state(m);
    int w = as_winner(st);
    if (w == aseat) wa++;
    else wb++;
    fprintf(stderr, "game %d: winner seat %d (level %d) |", gi, w, lv[w]);
    for (int i = 0; i < players; i++) {
      as_breakdown b = as_score(st, i);
      if (i == aseat) sa += b.total;
      else sb += b.total;
      fprintf(stderr, " L%d %d (mil %d coin %d won %d civ %d tr %d soc %d sci %d)", lv[i], b.total, b.military, b.treasury, b.wonder, b.civic,
              b.trade, b.guild, b.science);
    }
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  for (int l = 0; l < 3; l++)
    if (lvn[l]) fprintf(stderr, "level %d: %ld decisions, %.0f nodes and %.2f ms each\n", l, lvn[l], (double)lvnodes[l] / lvn[l], lvms[l] / lvn[l]);
  printf("level %d (one seat) vs level %d, %d players, %d games: A won %d, B won %d (A mean %.1f, B mean %.1f)\n", la, lb, players, games, wa,
         wb, (double)sa / games, (double)sb / games / (players - 1));
  return 0;
}
