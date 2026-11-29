/* Larchmere CPU seats: the engine's Monte Carlo tree search over the rules at Easy / Normal / Hard. */
#ifndef LARCHMERE_CPU_H
#define LARCHMERE_CPU_H

#include "cartwheel/search.h"
#include "rules.h"

/* the MCTS margin reward's scale: about a fifth of a typical winning margin (measured by rules_test bench) */
#define LM_REWARD_SCALE 6.0f

typedef struct lm_cpu lm_cpu;

/* the search options of a level (0 Easy, 1 Normal, 2 Hard) */
void lm_cpu_options(int players, int level, uint64_t seed, cw_search_options *o);
/* a headless CPU (tests): the move it plays at a decision */
lm_cpu *lm_cpu_new(int players, int level, uint64_t seed);
void lm_cpu_free(lm_cpu *c);
bk_move lm_cpu_choose(lm_cpu *c, const lm_state *s);
/* the benchmark (tests/rules_test.c bench): another MCTS reward scale than the level's */
void lm_cpu_set_scale(lm_cpu *c, float scale);

#endif
