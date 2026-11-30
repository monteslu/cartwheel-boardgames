/* Worsted CPU levels against each other over seeded games, as the game runs them (wo_cpu_options, the search seeded per
 * decision from the state hash). Seats rotate each game so no level keeps the first seat.
 *
 *   worsted_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and B. With players > 2, A sits in one seat and B in the others. WO_W_A="i=v,i=v" sets A's
 * evaluation weights and WO_W_B the others' (tools/tune-cpu.mjs). */
#include <stdio.h>
#include <stdlib.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: worsted_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  float wA[WO_EVAL_N], wB[WO_EVAL_N];
  for (int i = 0; i < WO_EVAL_N; i++) wA[i] = wB[i] = WO_EVAL_DEFAULT[i];
  for (int side = 0; side < 2; side++)
    for (const char *p = getenv(side ? "WO_W_B" : "WO_W_A"); p && *p;) {
      int i, used = 0;
      float v;
      if (sscanf(p, "%d=%f%n", &i, &v, &used) != 2 || i < 0 || i >= WO_EVAL_N) { fprintf(stderr, "bad WO_W_A / WO_W_B\n"); return 2; }
      (side ? wB : wA)[i] = v;
      p += used;
      if (*p == ',') p++;
    }
  bk_game gA, gB;
  wo_cpu_cfg cfgA, cfgB;
  wo_cpu_game_make(&gA, &cfgA, la, players, wA);
  wo_cpu_game_make(&gB, &cfgB, lb, players, wB);
  if (getenv("WO_KEEP_A")) cfgA.keep = atoi(getenv("WO_KEEP_A")); /* (experiments: A's actions kept per choice, nodes, depth) */
  int nodesA = getenv("WO_NODES_A") ? atoi(getenv("WO_NODES_A")) : 0, depthA = getenv("WO_DEPTH_A") ? atoi(getenv("WO_DEPTH_A")) : 0;
  int quiet = getenv("WO_QUIET") != NULL;
  int wa = 0, wb = 0;
  long sa = 0, sb = 0;
  long kinds[WO_MV_KINDS] = { 0 };
  double lvms[3] = { 0 };
  long lvnodes[3] = { 0 }, lvn[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int aseat = gi % players, lv[WO_MAX_P];
    for (int i = 0; i < players; i++) lv[i] = i == aseat ? la : lb;
    wo_state s0;
    wo_setup(&s0, players);
    bk_match *m = bk_match_new(&WO_RULES[players], &s0, seed0 + (uint64_t)gi);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      cw_search_options o;
      wo_cpu_options(lv[seat], players, &o);
      o.seed = bk_seed_mix(bk_seed_mix(seed0 + (uint64_t)gi, (uint64_t)seat), bk_match_hash(m));
      if (seat == aseat && nodesA) o.max_nodes = nodesA;
      if (seat == aseat && depthA) o.max_depth = depthA;
      cw_search *se = cw_search_new(seat == aseat ? &gA : &gB, &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      {
        cw_search_stats st;
        cw_search_get_stats(se, &st);
        lvnodes[lv[seat]] += st.nodes, lvms[lv[seat]] += st.elapsed_ms, lvn[lv[seat]]++;
      }
      cw_search_free(se);
      if (getenv("WO_LOG_GAME") && atoi(getenv("WO_LOG_GAME")) == gi && wo_mv_kind(mv) != WO_MV_CARD) {
        const wo_state *ls = bk_match_state(m);
        char lb[96];
        wo_move_label(ls, mv, lb, sizeof lb, NULL);
        fprintf(stderr, "  era %d round %d seat %d money %d income %d points %d: %s\n", ls->era, ls->round, seat, ls->p[seat].money, wo_income_level(ls->p[seat].inc), ls->p[seat].vp, lb);
      }
      int k = wo_mv_kind(mv);
      if (k > 0 && k < WO_MV_KINDS) kinds[k]++;
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
    }
    const wo_state *st = bk_match_state(m);
    int w = wo_winner(st);
    if (w == aseat) wa++;
    else wb++;
    for (int i = 0; i < players; i++) {
      if (i == aseat) sa += st->p[i].vp;
      else sb += st->p[i].vp;
    }
    if (!quiet) fprintf(stderr, "game %d: winner seat %d (level %d) |", gi, w, lv[w]);
    for (int i = 0; i < players && !quiet; i++)
      fprintf(stderr, " L%d %d pts (canal %d+%d rail %d+%d) inc %d money %d loans %d", lv[i], st->p[i].vp, st->era_link[0][i], st->era_vp[0][i] - st->era_link[0][i],
              st->era_link[1][i], st->era_vp[1][i] - st->era_link[1][i], wo_income_level(st->p[i].inc), st->p[i].money, st->p[i].loans);
    if (!quiet) fprintf(stderr, "\n");
    bk_match_free(m);
  }
  for (int l = 0; l < 3; l++)
    if (lvn[l]) fprintf(stderr, "level %d: %ld decisions, %.0f nodes and %.2f ms each\n", l, lvn[l], (double)lvnodes[l] / lvn[l], lvms[l] / lvn[l]);
  fprintf(stderr, "moves: build %ld link %ld sell %ld develop %ld loan %ld scout %ld pass %ld card %ld stop %ld freedev %ld\n", kinds[1], kinds[2], kinds[3],
          kinds[4], kinds[5], kinds[6], kinds[7], kinds[8], kinds[9], kinds[10]);
  printf("level %d (one seat) vs level %d, %d players, %d games: A won %d, B won %d (A mean %.1f, B mean %.1f)\n", la, lb, players, games, wa, wb,
         (double)sa / games, (double)sb / games / (players - 1));
  return 0;
}
