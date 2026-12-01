/* Saltmark rules: a trading game on the North Sea and the Baltic, for two to four players (people or CPUs). Pure: a
 * bk_game (the engine's cw_search_game), no engine calls but cw_hash.
 *
 * The board (map_data.h, made by tools/gen-map.mjs) has 26 real towns at their real places joined by 43 trade
 * routes; every route has two to four trading posts. Each town has a row of office squares, each needing a rank
 * (1 to 4), filled left to right; five towns also teach an ability.
 *
 * Every player keeps traders in a supply (ready to use) and a reserve (back home). A turn is as many actions as the
 * player's Actions ability allows (2 at first, up to 5). An action is one of:
 *   - Income: bring traders from the reserve into the supply (3 at first, then 5, 7, then all of them).
 *   - Place: put a trader from the supply on an empty post.
 *   - Push: put a trader on a rival's post. It costs one more trader from the supply, which goes back to the reserve.
 *     The rival then sets the pushed trader, plus one more from their reserve as compensation, on empty posts of the
 *     routes next to that route (further out when those are full).
 *   - Move: pick up your own traders, as many as your Moves ability (2 at first, up to 5), and set each on an empty
 *     post.
 *   - Claim: when you hold every post of a route, claim it. Take ONE reward: open an office in one of its two towns (the
 *     next square, if your Rank reaches the rank it needs; one trader from the route stays there for good), or learn the
 *     ability of one of its towns, or take 1 point. Then each of the two towns scores 1 point for whoever controls it
 *     (most offices; a tie goes to the one holding the square furthest right). The route's other traders go back to the
 *     reserve.
 *   - End the turn early.
 * Abilities: Actions 2 3 3 4 4 5, Income 3 5 7 all, Rank 1 2 3 4, Moves 2 3 4 5, Network x1 x2 x2 x3 x4.
 * The game lasts 15 rounds with two players, 13 with three and 12 with four; it ends sooner, after the round in which
 * someone reaches 20 points or ten towns are full.
 * Final score: points, + 4 for each ability learnt to its top, + 2 for each town you control, + your largest network
 * (towns with an office of yours joined by routes, each town of it holding one) times your Network ability. Most wins;
 * ties go to more points, then more offices, then the later seat in turn order.
 *
 * Nothing is hidden and nothing is random. The state is flat and memcpy-able. */
#ifndef SM_RULES_H
#define SM_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "map_data.h"

#define SM_MAX_P 4
#define SM_TRADERS 30
#define SM_ABILITIES 5
#define SM_WIN_POINTS 20
#define SM_FULL_TOWNS 10
#define SM_MAX_ROUTE_POSTS 4
#define SM_PUSH_COST 2      /* traders from the supply a push costs (one stays, one goes home) */
#define SM_AB_TOP_POINTS 4  /* an ability at its top step at the end */
#define SM_TOWN_POINTS 2    /* each town controlled at the end */
#define SM_CLAIM_POINTS 1   /* a claim: to each end town's controller, and the point plaque's reward */

enum { SM_AB_ACTIONS, SM_AB_INCOME, SM_AB_RANK, SM_AB_MOVES, SM_AB_NETWORK };
enum {
  SM_PH_ACT,    /* the player picks an action */
  SM_PH_DROP,   /* moving: where the trader picked up goes */
  SM_PH_MOVEON, /* moving: pick up another, or stop */
  SM_PH_REWARD, /* a route claimed: office, ability or a point */
  SM_PH_BUMP,   /* a pushed player sets their traders down */
  SM_PH_OVER,
};
/* moves: field 0 the kind, field 1 its argument (bk_move_pack) */
enum {
  SM_MV_END = 1, /* end the turn now */
  SM_MV_INCOME,
  SM_MV_PLACE,   /* f1: the post */
  SM_MV_PUSH,    /* f1: the post */
  SM_MV_LIFT,    /* f1: the post (one of yours) */
  SM_MV_DROP,    /* f1: the post */
  SM_MV_STOP,    /* stop moving */
  SM_MV_CLAIM,   /* f1: the route */
  SM_MV_OFFICE,  /* f1: the town */
  SM_MV_LEARN,   /* f1: the town */
  SM_MV_POINT,
  SM_MV_BUMP,    /* f1: the post */
};
static inline bk_move sm_mv(int kind, int a) { return bk_move_pack(kind, a, 0, 0, 0, 0, 0, 0); }
static inline int sm_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int sm_mv_a(bk_move m) { return bk_move_field(m, 1); }

typedef struct sm_player {
  int16_t points, supply, reserve, pad;
  int8_t ab[SM_ABILITIES]; /* levels from 0 */
  int8_t pad2[3];
} sm_player;

typedef struct sm_state {
  int32_t players, phase, cur, acts, round, rounds, decisions;
  int32_t moves_left, lifted;    /* moving: picks left, the post picked up (-1) */
  int32_t claim;                 /* SM_PH_REWARD: the route */
  int32_t bumped, bump_n, bump_route, bump_ring; /* SM_PH_BUMP: who, traders left to set, the route pushed from, how far out */
  sm_player p[SM_MAX_P];
  int8_t post[SM_NPOST];     /* -1 empty, else the owner */
  int8_t slot[SM_NSLOT];     /* -1 empty, else the owner */
  int8_t pad[4];
  /* the last thing that happened (for the view): SM_MV_* kind, seat, argument, and a second value */
  int32_t last_kind, last_seat, last_a, last_b;
} sm_state;

extern const bk_game SM_RULES[SM_MAX_P + 1];     /* by player count (2..4): every legal move */
extern const bk_game SM_CPU_RULES[SM_MAX_P + 1]; /* the same rules with interchangeable posts listed once (search) */

void sm_setup(sm_state *s, int players);
int sm_rounds_for(int players);
int sm_turn(const sm_state *s);
int sm_winner(const sm_state *s); /* -1 not over */
int sm_final_score(const sm_state *s, int seat);
int sm_standing(const sm_state *s, int8_t *out); /* seats best first; returns players */
/* ability values */
int sm_ab_value(int ability, int level);
int sm_ab_levels(int ability); /* how many levels (the top is levels - 1) */
int sm_actions(const sm_state *s, int seat);
/* towns */
int sm_town_controller(const sm_state *s, int town); /* -1 none */
int sm_town_offices(const sm_state *s, int town, int seat);
int sm_town_next_slot(const sm_state *s, int town); /* the global slot index, -1 full */
bool sm_town_full(const sm_state *s, int town);
int sm_full_towns(const sm_state *s);
int sm_network(const sm_state *s, int seat);   /* the largest network, in towns */
int sm_controlled(const sm_state *s, int seat); /* towns controlled */
int sm_offices(const sm_state *s, int seat);
int sm_traders_on_board(const sm_state *s, int seat);
bool sm_route_claimable(const sm_state *s, int route, int seat);
/* where a push from `route` may set traders now (ring: routes this many steps away; 1 = the routes next to it) */
bool sm_bump_ok(const sm_state *s, int post);
/* score breakdown for the HUD and the end card */
typedef struct sm_breakdown { int points, abilities, towns, network, total; } sm_breakdown;
sm_breakdown sm_score_breakdown(const sm_state *s, int seat);

/* a heuristic value of a move for the mover (cursor start, playouts) */
float sm_move_value(const sm_state *s, bk_move m);
void sm_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
/* the CPU level 0..2 as search options */
void sm_cpu_options(int level, cw_search_options *o);
extern const char *const SM_AB_NAMES[SM_ABILITIES];
uint64_t sm_hash(const sm_state *s);

#endif
