/* Wealdmark CPU seats. See cpu.h. */
#include "cpu.h"

#include <stdlib.h>

struct wm_cpu {
  bk_game g;
  uint64_t seed;
  cw_search_options o;
};

void wm_cpu_options(int players, int level, uint64_t seed, cw_search_options *o) {
  if (level < 0 || level > 2) CW_FATAL("wealdmark cpu: level %d (0..2)", level);
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->seed = seed;
  o->tt_entries = 1 << 12;
  /* a turn is two decisions (lay the tile, then a warden or none). Easy weighs only the decision in front of it and
   * slips often; Normal sees its whole turn (the tile and the warden together) */
  static const int depth[2] = { 1, 2 };
  static const int64_t nodes[2] = { 4000, 60000 };
  static const float mistake[2] = { 0.45f, 0.08f };
  if (level < 2) {
    o->max_depth = depth[level];
    o->max_nodes = nodes[level];
    o->mistake = mistake[level];
    o->mistake_spread = level == 0 ? 5 : 2;
    o->paranoid = players > 2;
    return;
  }
  /* Hard plays tiles forward (Monte Carlo tree search, the draws sampled again each time): playouts a few decisions
   * deep, then the evaluation, rewarded on the margin over the best other seat */
  o->kind = CW_SEARCH_MCTS;
  o->max_nodes = 120000;
  o->max_depth = 64;
  o->playout_depth = 4;
  o->mistake = 0;
  o->reward = CW_SEARCH_REWARD_MARGIN;
  o->reward_scale = 4.0f;
}

wm_cpu *wm_cpu_new(int players, int level, uint64_t seed) {
  wm_cpu *c = calloc(1, sizeof *c);
  wm_game(&c->g, players);
  c->seed = seed;
  wm_cpu_options(players, level, seed, &c->o);
  return c;
}

void wm_cpu_free(wm_cpu *c) { free(c); }
cw_search_options *wm_cpu_opts(wm_cpu *c) { return &c->o; }

bk_move wm_cpu_choose(wm_cpu *c, const wm_state *s) {
  cw_search_options o = c->o;
  o.seed = c->seed ^ wm_hash(s);
  cw_search *se = cw_search_new(&c->g, &o);
  bk_move m = BK_MOVE_NONE;
  if (!se || !cw_search_run(se, s, &m) || m == BK_MOVE_NONE) CW_FATAL("wealdmark cpu: the search gave no move");
  cw_search_free(se);
  return m;
}
