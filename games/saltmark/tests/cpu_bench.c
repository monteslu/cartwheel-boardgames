/* Saltmark CPU levels against each other over seeded games, as the game runs them (sm_cpu_options, the search seeded
 * per decision from the state hash). Seats rotate each game so no level keeps the first seat.
 *
 *   saltmark_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and B. With players > 2, A sits in one seat and B in the others. */
#include <stdio.h>
#include <stdlib.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: saltmark_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  int wa = 0, wb = 0;
  long sa = 0, sb = 0, rounds = 0;
  long kinds[16] = { 0 };
  double lvms[3] = { 0 }; long lvnodes[3] = { 0 }, lvn[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int aseat = gi % players, lv[SM_MAX_P];
    for (int i = 0; i < players; i++) lv[i] = i == aseat ? la : lb;
    sm_state s0;
    sm_setup(&s0, players);
    const bk_game *g = &SM_CPU_RULES[players];
    bk_match *m = bk_match_new(&SM_RULES[players], &s0, seed0 + (uint64_t)gi);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      sm_cpu_options(lv[seat], &o);
      o.seed = bk_seed_mix(bk_seed_mix(seed0 + (uint64_t)gi, (uint64_t)seat), bk_match_hash(m));
      cw_search *se = cw_search_new(g, &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      { cw_search_stats st; cw_search_get_stats(se, &st); lvnodes[lv[seat]] += st.nodes; lvms[lv[seat]] += st.elapsed_ms; lvn[lv[seat]]++; }
      cw_search_free(se);
      { int k = sm_mv_kind(mv); if (k >= SM_MV_END && k <= SM_MV_BUMP) kinds[k]++; }
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
    }
    const sm_state *st = bk_match_state(m);
    int w = sm_winner(st);
    if (w == aseat) wa++;
    else wb++;
    rounds += st->round;
    for (int i = 0; i < players; i++) {
      if (i == aseat) sa += sm_final_score(st, i);
      else sb += sm_final_score(st, i);
    }
    fprintf(stderr, "game %d: winner seat %d (level %d) round %d |", gi, w, lv[w], st->round);
    for (int i = 0; i < players; i++) {
      sm_breakdown b = sm_score_breakdown(st, i);
      fprintf(stderr, " L%d %d=%d+%d+%d+%d ab%d%d%d%d%d", lv[i], b.total, b.points, b.abilities, b.towns, b.network, st->p[i].ab[0], st->p[i].ab[1],
              st->p[i].ab[2], st->p[i].ab[3], st->p[i].ab[4]);
    }
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  for (int l = 0; l < 3; l++) if (lvn[l]) fprintf(stderr, "level %d: %ld decisions, %.0f nodes and %.2f ms each\n", l, lvn[l], (double)lvnodes[l] / lvn[l], lvms[l] / lvn[l]);
  fprintf(stderr, "moves: end %ld income %ld place %ld push %ld lift %ld drop %ld stop %ld claim %ld office %ld learn %ld point %ld bump %ld\n", kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], kinds[6], kinds[7], kinds[8], kinds[9], kinds[10], kinds[11], kinds[12]);
  printf("level %d (one seat) vs level %d, %d players, %d games: A won %d, B won %d (A mean %.1f, B mean %.1f, %.1f rounds)\n", la, lb,
         players, games, wa, wb, (double)sa / games, (double)sb / games / (players - 1), (double)rounds / games);
  return 0;
}
