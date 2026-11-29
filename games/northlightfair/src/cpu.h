/* Northlight Fair CPU levels: the engine's search (MCTS) tuned for the fair, Easy / Normal / Hard. */
#ifndef NF_CPU_H
#define NF_CPU_H

#include "boardkit/bk_game.h"
#include "rules.h"

/* the search options for a level (0 Easy, 1 Normal, 2 Hard) */
void nf_cpu_options(int level, cw_search_options *o);
/* a whole decision at once (tests, headless matches): the move the level plays from s */
bk_move nf_cpu_move(const nf_state *s, int level, uint64_t seed, cw_search_stats *stats);

#endif
