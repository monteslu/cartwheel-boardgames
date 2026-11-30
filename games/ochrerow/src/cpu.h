/* Ochre Row CPU: the three levels as search options, tuned for this game (tests/cpu_test.c measures them). */
#ifndef OCHREROW_CPU_H
#define OCHREROW_CPU_H
#include "cartwheel/search.h"
#include "rules.h"
void or_cpu_options(int level, int players, cw_search_options *o);
/* one search from a settled state (not terminal, not chance); stats optional */
bk_move or_cpu_move(const bk_game *g, const or_state *st, int level, uint64_t seed, cw_search_stats *stats);
#endif
