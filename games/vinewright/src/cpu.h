/* Vinewright CPU seats: the engine's Monte Carlo tree search over the rules at Easy / Normal / Hard. */
#ifndef VINEWRIGHT_CPU_H
#define VINEWRIGHT_CPU_H

#include "cartwheel/search.h"
#include "rules.h"

typedef struct vw_cpu vw_cpu;

/* the search options of a level (0 Easy, 1 Normal, 2 Hard) */
void vw_cpu_options(int players, int level, uint64_t seed, cw_search_options *o);
/* a headless CPU (tests): the move it plays at a decision */
vw_cpu *vw_cpu_new(int players, int level, uint64_t seed);
void vw_cpu_free(vw_cpu *c);
bk_move vw_cpu_choose(vw_cpu *c, const vw_state *s);
/* the benchmark (tests/rules_test.c bench): another MCTS reward and scale than the level's */
void vw_cpu_set_reward(vw_cpu *c, cw_search_reward reward, float scale);

#endif
