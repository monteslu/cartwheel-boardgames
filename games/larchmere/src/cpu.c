/* Larchmere CPU seats. See cpu.h. */
#include "cpu.h"

#include <stdlib.h>

struct lm_cpu {
  bk_game g;
  uint64_t seed;
  cw_search_options o;
};

void lm_cpu_options(int players, int level, uint64_t seed, cw_search_options *o) {
  (void)players;
  if (level < 0 || level > 2) CW_FATAL("larchmere cpu: level %d (0..2)", level);
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->seed = seed;
  /* MCTS whose playouts favour building and taking what the estate can use (rules.c g_playout) for a few turns'
   * worth of decisions, then the evaluation. Easy thinks little and slips often, Normal thinks more and slips now
   * and then, Hard thinks most and never slips */
  static const int64_t nodes[3] = { 1500, 12000, 50000 };
  static const float mistake[3] = { 0.35f, 0.08f, 0 };
  static const int depth[3] = { 8, 16, 24 };
  o->max_nodes = nodes[level];
  o->mistake = mistake[level];
  o->mistake_spread = 4;
  o->playout_depth = depth[level];
  o->uct_c = 1.0f;
  o->tree_nodes = 1 << 14;
  o->reward = CW_SEARCH_REWARD_MARGIN;
  o->reward_scale = LM_REWARD_SCALE;
}

lm_cpu *lm_cpu_new(int players, int level, uint64_t seed) {
  lm_cpu *c = calloc(1, sizeof *c);
  lm_game(&c->g, players);
  c->seed = seed;
  lm_cpu_options(players, level, seed, &c->o);
  return c;
}

void lm_cpu_free(lm_cpu *c) { free(c); }
void lm_cpu_set_scale(lm_cpu *c, float scale) { c->o.reward_scale = scale; }

bk_move lm_cpu_choose(lm_cpu *c, const lm_state *s) {
  cw_search_options o = c->o;
  o.seed = c->seed ^ lm_hash(s);
  cw_search *se = cw_search_new(&c->g, &o);
  if (!se) CW_FATAL("larchmere cpu: no search");
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(se, s, &m) || m == BK_MOVE_NONE) CW_FATAL("larchmere cpu: the search gave no move");
  cw_search_free(se);
  return m;
}
