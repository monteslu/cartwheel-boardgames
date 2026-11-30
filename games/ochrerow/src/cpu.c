/* Ochre Row CPU (cpu.h). Levels measured by tests/cpu_test.c (seeded games, seats rotated). */
#include "cpu.h"

void or_cpu_options(int level, int players, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->paranoid = players > 2; /* three or four seats: me against the best of the others */
  switch (level) {
  case 0: /* Easy: its own turn only, and often settles for a lesser move */
    o->max_depth = 1; o->mistake = 0.4f; o->mistake_spread = 5; o->max_nodes = 20000; break;
  case 1: /* Normal: sees the next trader's answer, sometimes slips */
    o->max_depth = 2; o->mistake = 0.1f; o->mistake_spread = 2; o->max_nodes = 80000; break;
  default: /* Hard: deeper, no slips */
    o->max_depth = 3; o->mistake = 0.0f; o->max_nodes = 400000; break;
  }
}

bk_move or_cpu_move(const bk_game *g, const or_state *st, int level, uint64_t seed, cw_search_stats *stats) {
  cw_search_options o;
  or_cpu_options(level, st->players, &o);
  o.seed = seed;
  cw_search *s = cw_search_new(g, &o);
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(s, st, &m)) CW_FATAL("ochrerow cpu: search refused the state");
  if (stats) cw_search_get_stats(s, stats);
  cw_search_free(s);
  return m;
}
