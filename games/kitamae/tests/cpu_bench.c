/* Kitamae CPU levels against each other over seeded games, as the game runs them (ki_cpu_options, the search seeded
 * per decision from the state hash). Seats rotate each game so no level keeps the first seat.
 *
 *   kitamae_cpu_bench <levelA> <levelB> <games> [players] [first-seed]
 * prints the wins of A and B. With players > 2, A sits in one seat and B in the others. */
#include <stdio.h>
#include <stdlib.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: kitamae_cpu_bench <levelA> <levelB> <games> [players] [first-seed]\n"); return 2; }
  int la = atoi(argv[1]), lb = atoi(argv[2]), games = atoi(argv[3]), players = argc > 4 ? atoi(argv[4]) : 2;
  uint64_t seed0 = argc > 5 ? strtoull(argv[5], NULL, 10) : 5000;
  const char *kw = getenv("KI_EVAL_W"); /* coin,timber,house,card,reach */
  if (kw) sscanf(kw, "%f,%f,%f,%f,%f", &KI_EVAL.coin, &KI_EVAL.timber, &KI_EVAL.house, &KI_EVAL.card, &KI_EVAL.reach);
  int wa = 0, wb = 0;
  long sa = 0, sb = 0, turns = 0;
  long kinds[KI_KINDS] = { 0 };
  int per_seat[1000], natural = 0, by_house = 0, by_market = 0;
  long houses_sum = 0, buys = 0;
  double lvms[3] = { 0 };
  long lvnodes[3] = { 0 }, lvn[3] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    int aseat = gi % players, lv[KI_MAX_P];
    for (int i = 0; i < players; i++) lv[i] = i == aseat ? la : lb;
    ki_state s0;
    ki_setup(&s0, players);
    const bk_game *g = &KI_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed0 + (uint64_t)gi);
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      if (lv[seat] < 0) { /* level -1: the heuristic alone, greedily (a probe of the pace) */
        bk_move mvs[BK_MAX_MOVES];
        int nm = bk_match_moves(m, mvs, BK_MAX_MOVES), bi = 0;
        float bv = -1e30f;
        for (int q = 0; q < nm; q++) { float v = ki_move_value(bk_match_state(m), mvs[q]); if (v > bv) bv = v, bi = q; }
        { int k = ki_mv_kind(mvs[bi]); if (k > 0 && k < KI_KINDS) kinds[k]++; if (k == KI_MV_CARD) buys++; }
        if (!bk_match_play(m, mvs[bi])) CW_FATAL("bench: refused");
        continue;
      }
      cw_search_options o;
      ki_cpu_options(lv[seat], &o);
      o.seed = bk_seed_mix(bk_seed_mix(seed0 + (uint64_t)gi, (uint64_t)seat), bk_match_hash(m));
      cw_search *se = cw_search_new(&KI_CPU_RULES[players], &o);
      bk_move mv;
      if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("bench: search refused");
      {
        cw_search_stats st;
        cw_search_get_stats(se, &st);
        lvnodes[lv[seat]] += st.nodes, lvms[lv[seat]] += st.elapsed_ms, lvn[lv[seat]]++;
      }
      cw_search_free(se);
      { int k = ki_mv_kind(mv); if (k > 0 && k < KI_KINDS) kinds[k]++; if (k == KI_MV_CARD) buys++; }
      if (!bk_match_play(m, mv)) CW_FATAL("bench: the search's move was refused");
    }
    const ki_state *st = bk_match_state(m);
    int w = ki_winner(st);
    if (w == aseat) wa++;
    else wb++;
    turns += st->turns;
    per_seat[gi < 1000 ? gi : 999] = st->turns / players;
    bool capped = st->bonus < 0;
    if (capped) { /* why it stalled: the market and the seats' means */
      fprintf(stderr, "  capped: market");
      for (int k = 0; k < KI_MARKET; k++) if (st->market[k] >= 0) { const ki_card_def *d = &KI_CARD[st->market[k]]; fprintf(stderr, " [%s %d%d%d%d%d]", KI_CTYPE_NAMES[d->type], d->cost[0], d->cost[1], d->cost[2], d->cost[3], d->cost[4]); }
      fprintf(stderr, " deck %d |", ki_deck_left(st));
      for (int i = 0; i < players; i++) { int8_t h[KI_NCARD]; int n = ki_hand(st, i, h); fprintf(stderr, " seat %d: coins %d goods %d%d%d%d%d houses %d hand %d (", i, st->p[i].money, st->p[i].goods[0], st->p[i].goods[1], st->p[i].goods[2], st->p[i].goods[3], st->p[i].goods[4], st->p[i].houses, n); for (int k = 0; k < n; k++) fprintf(stderr, "%s ", KI_CTYPE_NAMES[KI_CARD[h[k]].type]); fprintf(stderr, ")"); }
      fprintf(stderr, "\n");
    }
    if (!capped) { natural++; bool h = false; for (int i = 0; i < players; i++) h |= st->p[i].houses >= KI_MAX_HOUSES; if (h) by_house++; else by_market++; }
    for (int i = 0; i < players; i++) houses_sum += st->p[i].houses;
    for (int i = 0; i < players; i++) {
      if (i == aseat) sa += ki_final_score(st, i);
      else sb += ki_final_score(st, i);
    }
    fprintf(stderr, "game %d: winner seat %d (level %d) turn %d |", gi, w, lv[w], st->turns);
    for (int i = 0; i < players; i++) {
      ki_breakdown b = ki_score(st, i);
      fprintf(stderr, " L%d %d=c%d t%d p%d m%d r%d k%d b%d h%d", lv[i], b.total, b.patron[0], b.patron[1], b.patron[2], b.patron[3], b.patron[4], b.patron[5], b.bonus, st->p[i].houses);
    }
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  for (int l = 0; l < 3; l++)
    if (lvn[l]) fprintf(stderr, "level %d: %ld decisions, %.0f nodes and %.2f ms each\n", l, lvn[l], (double)lvnodes[l] / lvn[l], lvms[l] / lvn[l]);
  fprintf(stderr, "moves:");
  for (int k = 1; k < KI_KINDS; k++) fprintf(stderr, " %d:%ld", k, kinds[k]);
  fprintf(stderr, "\n");
  for (int i = 1; i < games; i++) for (int j = i; j > 0 && per_seat[j] < per_seat[j - 1]; j--) { int x = per_seat[j]; per_seat[j] = per_seat[j - 1]; per_seat[j - 1] = x; }
  printf("pace: median %d turns a seat, %d of %d games end on their own (%d on a 15th house, %d on the last card), %.1f houses a seat, %.1f cards bought a game\n",
         per_seat[games / 2], natural, games, by_house, by_market, (double)houses_sum / games / players, (double)buys / games);
  printf("level %d (one seat) vs level %d, %d players, %d games: A won %d, B won %d (A mean %.1f, B mean %.1f, %.1f turns)\n", la, lb, players,
         games, wa, wb, (double)sa / games, (double)sb / games / (players - 1), (double)turns / games);
  return 0;
}
