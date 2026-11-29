/* Northlight Fair CPU levels (cpu.h). */
#include "cpu.h"

#include <string.h>

void nf_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  /* a winning margin is about ten to fifteen points: a fifth of it is worth 0.73 */
  o->reward_scale = 3.0f;
  o->playout_depth = 16;
  if (level == 0) o->max_nodes = 3000, o->mistake = 0.4f;
  else if (level == 1) o->max_nodes = 20000, o->mistake = 0.1f;
  else o->max_nodes = 120000, o->mistake = 0;
}

bk_move nf_cpu_move(const nf_state *s, int level, uint64_t seed, cw_search_stats *stats) {
  cw_search_options o;
  nf_cpu_options(level, &o);
  o.seed = seed;
  cw_search *sr = cw_search_new(nf_rules(s->players), &o);
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(sr, s, &m)) CW_FATAL("northlightfair: the CPU was asked to move in phase %d", s->phase);
  if (stats) cw_search_get_stats(sr, stats);
  cw_search_free(sr);
  return m;
}
