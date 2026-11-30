/* Atlas March CPU levels against each other over seeded games, as the game runs them (am_cpu_options, each level's
 * own evaluation, the search seeded per decision from the state hash). Seats rotate each game so no level keeps the
 * first seat.
 *
 *   atlasmarch_cpu_bench <levelA> <levelB> <games> [players] [goal 0 world | 1 capitals] [first-seed]
 * prints the wins of A and B. With players > 2, A sits in one seat and B in the others. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: atlasmarch_cpu_bench <levelA> <levelB> <games> [players] [goal] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2, goal = argc > 5 ? atoi(argv[5]) : 0;
  uint64_t seed0 = argc > 6 ? strtoull(argv[6], NULL, 10) : 5000;
  int wa = 0, wb = 0;
  long rounds = 0, decisions = 0, kinds[AM_MV_KINDS] = { 0 };
  double lvms[3] = { 0 };
  long lvnodes[3] = { 0 }, lvn[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int aseat = gi % players, lv[AM_MAX_P];
    for (int i = 0; i < players; i++) lv[i] = i == aseat ? la : lb;
    am_state s0;
    am_setup(&s0, players, goal, 0);
    uint64_t seed = seed0 + (uint64_t)gi;
    bk_match *m = bk_match_new(&AM_RULES[players], &s0, seed);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      bk_game g;
      am_rules_for(players, lv[seat], &g);
      cw_search_options o;
      am_cpu_options(lv[seat], &o);
      o.seed = bk_seed_mix(bk_seed_mix(seed, (uint64_t)seat), bk_match_hash(m));
      cw_search *se = cw_search_new(&g, &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      { cw_search_stats st; cw_search_get_stats(se, &st); lvnodes[lv[seat]] += st.nodes; lvms[lv[seat]] += st.elapsed_ms; lvn[lv[seat]]++; }
      if (getenv("AM_ROOT")) {
        const am_state *t = bk_match_state(m);
        static int shown = 0;
        if ((t->phase == AM_PH_CAPITAL || (t->phase == AM_PH_ATTACK && t->round >= atoi(getenv("AM_ROOT")))) && shown < 8) {
          shown++;
          cw_search_root_move rm[16];
          int nr = cw_search_root_moves(se, rm, 16);
          char lab[96];
          fprintf(stderr, "root (round %d seat %d):\n", t->round, seat);
          for (int i = 0; i < nr; i++) {
            am_move_label(t, rm[i].move, lab, sizeof lab, NULL);
            int a = am_mv_a(rm[i].move), b = am_mv_b(rm[i].move);
            fprintf(stderr, "   %8.2f %s (%d vs %d)\n", rm[i].value, lab, am_mv_kind(rm[i].move) == AM_MV_STOP ? 0 : t->troops[a], am_mv_kind(rm[i].move) == AM_MV_STOP ? 0 : t->troops[b]);
          }
        }
      }
      cw_search_free(se);
      int k = am_mv_kind(mv);
      if (k > 0 && k < AM_MV_KINDS) kinds[k]++;
      decisions++;
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
      if (getenv("AM_TRACE")) {
        static int last_round = -1;
        const am_state *t = bk_match_state(m);
        if (getenv("AM_CAPS") && t->phase == AM_PH_PLACE && t->round < 3) {
          static int last_turn = -1;
          if (t->turns != last_turn) {
            last_turn = t->turns;
            fprintf(stderr, "  turn %d seat %d:", t->turns, t->cur);
            for (int q = 0; q < players; q++) fprintf(stderr, " cap%d %s %d", q, t->capital[q] >= 0 ? AM_TERRS[t->capital[q]].name : "-", t->capital[q] >= 0 ? t->troops[t->capital[q]] : 0);
            fprintf(stderr, "\n");
          }
        }
        if (t->round % 10 == 0 && t->round != last_round && t->phase == AM_PH_PLACE) {
          last_round = t->round;
          fprintf(stderr, "  round %d sets %d:", t->round, t->sets_traded);
          for (int q = 0; q < players; q++) fprintf(stderr, " [p%d L%d reg %d troops %d cards %d%s]", q, lv[q], am_regions_of(t, q), am_troops_of(t, q), am_hand_count(t->hand[q]), t->out[q] ? " out" : "");
          fprintf(stderr, "\n");
        }
      }
    }
    const am_state *st = bk_match_state(m);
    int w = st->winner;
    if (w == aseat) wa++;
    else wb++;
    rounds += st->round;
    fprintf(stderr, "game %d: winner seat %d (level %d) round %d\n", gi, w, lv[w], st->round);
    if (getenv("AM_CAPS"))
      for (int q = 0; q < players; q++)
        fprintf(stderr, "   seat %d capital %s owner %d troops %d, regions %d\n", q, st->capital[q] >= 0 ? AM_TERRS[st->capital[q]].name : "-",
                st->capital[q] >= 0 ? st->owner[st->capital[q]] : -1, st->capital[q] >= 0 ? st->troops[st->capital[q]] : 0, am_regions_of(st, q));
    bk_match_free(m);
  }
  for (int l = 0; l < 3; l++)
    if (lvn[l]) fprintf(stderr, "level %d: %ld decisions, %.0f nodes and %.2f ms each\n", l, lvn[l], (double)lvnodes[l] / lvn[l], lvms[l] / lvn[l]);
  fprintf(stderr, "moves:");
  static const char *const K[AM_MV_KINDS] = { "", "mode", "setup", "capital", "trade", "keep", "place", "attack", "blitz", "stop", "occupy", "fortify", "end" };
  for (int k = 1; k < AM_MV_KINDS; k++) fprintf(stderr, " %s %ld", K[k], kinds[k]);
  fprintf(stderr, "\n");
  printf("level %d (one seat) vs level %d, %d players, %s, %d games: A won %d, B won %d (%.1f rounds, %.0f decisions a game)\n", la, lb, players,
         goal ? "capitals" : "world", games, wa, wb, (double)rounds / games, (double)decisions / games);
  return 0;
}
