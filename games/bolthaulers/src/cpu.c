/* Bolt Haulers CPU (cpu.h). Each level judges a hull with its own weights (bh_rules_for_level) and searches its own
 * depth; Easy and Normal slip now and then. */
#include "cpu.h"

void bh_cpu_options(int level, int players, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->paranoid = players > 2; /* three or four crews: me against the best of the others */
  switch (level) {
  case 0: o->max_depth = 1; o->mistake = 0.35f; o->mistake_spread = 5; o->max_nodes = 20000; break;
  case 1: o->max_depth = 2; o->mistake = 0.15f; o->mistake_spread = 3; o->max_nodes = 40000; break;
  default: o->max_depth = 3; o->mistake = 0.0f; o->max_nodes = 120000; break;
  }
}

bk_move bh_cpu_move(const bh_state *st, int level, uint64_t seed, cw_search_stats *stats) {
  cw_search_options o;
  bh_cpu_options(level, st->players, &o);
  o.seed = seed;
  cw_search *s = cw_search_new(bh_rules_for_level(level), &o);
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(s, st, &m)) CW_FATAL("bolthaulers cpu: search refused the state");
  if (stats) cw_search_get_stats(s, stats);
  cw_search_free(s);
  return m;
}
