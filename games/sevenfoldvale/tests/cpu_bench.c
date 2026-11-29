/* Sevenfold Vale CPU levels against each other over seeded games, as the game runs them (sv_cpu_options, the
 * search seeded per decision from the state hash). Seats rotate each game so no level keeps the first seat.
 *
 *   sevenfoldvale_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and B; with three or four players A sits on the even seats. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

/* tuning experiments: SV_TUNE_LEVEL (default 2) gets SV_TUNE_NODES, SV_TUNE_DEPTH (playouts), SV_TUNE_UCT, SV_TUNE_SCALE */
static void tune(int level, cw_search_options *o) {
  const char *lv = getenv("SV_TUNE_LEVEL");
  if ((lv ? atoi(lv) : 2) != level) return;
  const char *v;
  if ((v = getenv("SV_TUNE_NODES"))) o->max_nodes = atoll(v);
  if ((v = getenv("SV_TUNE_DEPTH"))) o->playout_depth = atoi(v);
  if ((v = getenv("SV_TUNE_UCT"))) o->uct_c = (float)atof(v);
  if ((v = getenv("SV_TUNE_SCALE"))) o->reward_scale = (float)atof(v);
}

/* the newcomer test seat as the game plays it (game.c start_value): the cursor starts on the rules' favourite, a
 * kind of move not made yet first (passing last, the boon with a free step while that step is untried), ties to the
 * first target in the layout's order (plaques, paths, power actions, boons, hexes) */
static bool is_option(bk_move m) {
  int k = sv_mv_kind(m);
  return k == SV_MV_FOLK || k == SV_MV_SHIP || k == SV_MV_DIG || k == SV_MV_SPECIAL || k == SV_MV_PASS || k == SV_MV_BUILD ||
         k == SV_MV_LEAVE || k == SV_MV_SHRINE || k == SV_MV_KEEP || k == SV_MV_TOWN || k == SV_MV_TAKE || k == SV_MV_DECLINE;
}
static int order_of(bk_move m) {
  int k = sv_mv_kind(m);
  if (is_option(m)) return 0;
  if (k == SV_MV_PATH) return 1;
  if (k == SV_MV_POWER) return 2;
  if (k == SV_MV_BOON) return 3;
  return 4;
}
static int newcomer_sim(int games, int players, uint64_t seed0) {
  for (int gi = 0; gi < games; gi++) {
    sv_state s0;
    uint64_t seed = seed0 + (uint64_t)gi;
    sv_setup(&s0, players, seed);
    const bk_game *g = &SV_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed);
    bool done[SV_MV_KINDS] = { 0 };
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      const sv_state *s = bk_match_state(m);
      bk_move mv[BK_MAX_MOVES], pick = BK_MOVE_NONE;
      int n = bk_match_moves(m, mv, BK_MAX_MOVES);
      if (seat == 0) {
        float bv = -1e30f;
        for (int pass = 0; pass <= 4; pass++)
          for (int i = 0; i < n; i++) {
            if (order_of(mv[i]) != pass) continue;
            int k = sv_mv_kind(mv[i]);
            float v = sv_move_value(s, mv[i]) + (!done[k] && k != SV_MV_PASS ? 100.0f : 0.0f) +
                      (k == SV_MV_BOON && sv_mv_a(mv[i]) == 0 && !done[SV_MV_SPECIAL] ? 50.0f : 0.0f) +
                      (k == SV_MV_SETTLE ? sv_newcomer_bias(s, 0, sv_mv_a(mv[i])) : 0.0f) +
                      (k == SV_MV_UPGRADE && sv_mv_b(mv[i]) == 0 && (!done[SV_MV_SHRINE] || !done[SV_MV_KEEP]) ? 60.0f : 0.0f) + (k == SV_MV_KEEP ? 5.0f : 0.0f);
            if (v > bv) bv = v, pick = mv[i];
          }
        done[sv_mv_kind(pick)] = true;
      } else {
        cw_search_options o;
        sv_cpu_options(0, &o);
        o.seed = bk_seed_mix(seed ^ (uint64_t)seat, bk_match_hash(m));
        cw_search *se = cw_search_new(g, &o);
        if (!cw_search_run(se, s, &pick)) CW_FATAL("bench: search refused");
        cw_search_free(se);
      }
      if (!bk_match_play(m, pick)) CW_FATAL("bench: refused");
    }
    int missing = 0;
    printf("seed %llu: newcomer %d pts vs", (unsigned long long)seed, ((const sv_state *)bk_match_state(m))->p[0].vp);
    for (int i = 1; i < players; i++) printf(" %d", ((const sv_state *)bk_match_state(m))->p[i].vp);
    printf(", missing:");
    for (int k = 1; k < SV_MV_KINDS; k++)
      if (!done[k]) { printf(" %d", k); missing++; }
    printf(" (%d)\n", missing);
    bk_match_free(m);
  }
  return 0;
}

/* a mixed table: Easy, Normal and Hard (and a second Normal at four) on every seat in turn; wins per level */
static int table_bench(int games, int players, uint64_t seed0) {
  static const int LV[4] = { 0, 1, 2, 1 };
  int wins[3] = { 0 }, seats[3] = { 0 };
  double pts[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int lv[4];
    for (int i = 0; i < players; i++) lv[i] = LV[(i + gi) % players];
    sv_state s0;
    sv_setup(&s0, players, seed0 + (uint64_t)gi);
    const bk_game *g = &SV_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed0 + (uint64_t)gi);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      sv_cpu_options(lv[seat], &o);
      tune(lv[seat], &o);
      o.seed = bk_seed_mix(0x7ab1eu ^ (uint64_t)seat ^ (uint64_t)gi << 8, bk_match_hash(m));
      cw_search *se = cw_search_new(g, &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      cw_search_free(se);
      if (!bk_match_play(m, mv)) CW_FATAL("bench: refused");
    }
    const sv_state *st = bk_match_state(m);
    int w = sv_winner(st);
    wins[lv[w]]++;
    for (int i = 0; i < players; i++) seats[lv[i]]++, pts[lv[i]] += st->p[i].vp;
    fprintf(stderr, "game %d: winner seat %d (level %d)\n", gi, w, lv[w]);
    bk_match_free(m);
  }
  printf("mixed table, %d players, %d games: wins Easy %d, Normal %d, Hard %d (mean points %.1f, %.1f, %.1f)\n", players, games, wins[0], wins[1],
         wins[2], pts[0] / (seats[0] ? seats[0] : 1), pts[1] / (seats[1] ? seats[1] : 1), pts[2] / (seats[2] ? seats[2] : 1));
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 2 && !strcmp(argv[1], "table"))
    return table_bench(argc > 2 ? atoi(argv[2]) : 30, argc > 3 ? atoi(argv[3]) : 3, argc > 4 ? strtoull(argv[4], NULL, 10) : 7000);
  if (argc >= 2 && !strcmp(argv[1], "newcomer"))
    return newcomer_sim(argc > 2 ? atoi(argv[2]) : 10, argc > 3 ? atoi(argv[3]) : 2, argc > 4 ? strtoull(argv[4], NULL, 10) : 11);
  if (argc < 4) { fprintf(stderr, "usage: sevenfoldvale_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  int wa = 0, wb = 0;
  double sa = 0, sb = 0;
  int sn_a = 0, sn_b = 0;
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
      tune(lv[seat], &o);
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
    for (int i = 0; i < players; i++) (((i + gi) % 2) == 0 ? (sa += st->p[i].vp, sn_a++) : (sb += st->p[i].vp, sn_b++));
    fprintf(stderr, "game %d: winner seat %d (level %d)", gi, w, lv[w]);
    for (int i = 0; i < players; i++)
      fprintf(stderr, " | L%d %s %d pts", lv[i], SV_FOLK[st->p[i].folk].name, st->p[i].vp);
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  printf("level %d vs level %d, %d players, %d games: %d to %d (mean score %.1f vs %.1f, %.1f s a game)\n", la, lb, players, games, wa, wb,
         sa / (sn_a ? sn_a : 1), sb / (sn_b ? sn_b : 1), (double)(clock() - t0) / CLOCKS_PER_SEC / games);
  return 0;
}
