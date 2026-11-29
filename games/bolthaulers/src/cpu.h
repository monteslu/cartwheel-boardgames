/* Bolt Haulers CPU: the three levels as search options (tests/cpu_test.c measures them by win rate). */
#ifndef BH_CPU_H
#define BH_CPU_H
#include "cartwheel/search.h"
#include "rules.h"
void bh_cpu_options(int level, int players, cw_search_options *o);
/* one search from a settled state (not terminal, not chance); stats optional */
bk_move bh_cpu_move(const bh_state *st, int level, uint64_t seed, cw_search_stats *stats);
#endif
