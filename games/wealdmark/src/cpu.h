/* Wealdmark CPU seats: the search options per level (the kit's bk_cpu runs them in the cart), and a whole-decision
 * chooser for the headless tests. */
#ifndef WEALDMARK_CPU_H
#define WEALDMARK_CPU_H

#include "rules.h"

typedef struct wm_cpu wm_cpu;

/* level 0 Easy, 1 Normal, 2 Hard */
void wm_cpu_options(int players, int level, uint64_t seed, cw_search_options *o);
wm_cpu *wm_cpu_new(int players, int level, uint64_t seed);
void wm_cpu_free(wm_cpu *c);
bk_move wm_cpu_choose(wm_cpu *c, const wm_state *s);
/* the headless bench only: change one option of this CPU (nodes, playout depth, reward scale) */
cw_search_options *wm_cpu_opts(wm_cpu *c);

#endif
