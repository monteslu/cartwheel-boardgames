/* Cupola: the rules, pure and headless.
 *
 * A five by five stone terrace on an island hill. Every side has two builders. On a turn you move one of your
 * builders one step to any of the eight spaces around it (up at most one level, down any number), then that
 * builder builds one level on a space next to where it now stands. Levels go 1, 2, 3, and a cupola (a dome) caps a
 * level-3 tower; nobody may stand on a cupola. Step up onto level 3 and you win at once. A side that cannot make a
 * whole turn (a step and a build) when its turn comes is out.
 *
 * Players: 2 (one side each), 3 (one side each; a side that is out leaves the terrace and the last side standing
 * wins), or 4 in two teams (seats 0 and 2 against 1 and 3, each team sharing its two builders; seats take turns
 * 0, 1, 2, 3, and on your turn you move either of your team's builders).
 *
 * Setting out: each side's builders are placed one at a time on empty spaces (2 and 3 players: a seat places both
 * of its builders; 4 players: each seat places one), then the first seat moves.
 *
 * Gifts (an optional rule set, off for a first game): each seat may hold one gift that bends a rule on its own
 * turn, dealt from the match seed so everyone sees them before the first step:
 *   Gull     may take a second step, never back to the space the builder started from.
 *   Mason    may build a second level on the same space (never a cupola).
 *   Potter   may build a second time, on a different space.
 *   Diver    also wins by stepping down two or more levels in one step.
 *   Tide     may step onto a rival builder's space; the rival moves to the space just left.
 *   Surf     may step onto a rival builder's space when the space straight beyond it is open; the rival is pushed
 *            there (a push never wins for the one pushed).
 *   Reef     may build a cupola on any level.
 *   Rigger   may build before stepping as well as after, with the builder that will step; that step may not go up.
 *   Keeper   may build under its own builder (not on level 3; rising this way never wins).
 *   Sirocco  when one of its builders steps up, rival builders may not step up until its next turn.
 *
 * Every rule here is restated in our own words; the names, the island and the gifts are this game's. The state is
 * flat and fixed size; cells are 0..24, row by row (cell = row * 5 + column, row 0 the far edge). */
#ifndef CUPOLA_RULES_H
#define CUPOLA_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "cartwheel/search.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CU_N 5
#define CU_CELLS 25
#define CU_DOME 4 /* h[] value of a capped tower */
#define CU_MAX_SEATS 4
#define CU_MAX_SIDES 3
#define CU_MAX_MOVES 160
#define CU_NO_CELL 31

enum { CU_GIFT_NONE, CU_GULL, CU_MASON, CU_POTTER, CU_DIVER, CU_TIDE, CU_SURF, CU_REEF, CU_RIGGER, CU_KEEPER, CU_SIROCCO, CU_GIFTS };
enum { CU_PH_PLACE = 1, CU_PH_MOVE, CU_PH_MOVE2, CU_PH_BUILD, CU_PH_BUILD2, CU_PH_OVER };
/* move kinds */
enum { CU_MK_PLACE = 1, CU_MK_MOVE, CU_MK_BUILD, CU_MK_DOME, CU_MK_SKIP, CU_MK_PREBUILD };
/* how a game was won */
enum { CU_WIN_NONE, CU_WIN_CLIMB, CU_WIN_DIVE, CU_WIN_BLOCKED, CU_WIN_LAST };

typedef struct cu_state {
  uint8_t h[CU_CELLS];      /* 0..3 levels, CU_DOME capped */
  uint8_t under[CU_CELLS];  /* a capped space: the level its cupola sits on (3, or lower with Reef) */
  int8_t at[CU_MAX_SIDES][2]; /* each side's builders' cells, -1 not placed (or gone: the side is out) */
  uint8_t players;          /* seats: 2, 3 or 4 */
  uint8_t nsides;           /* 2 (2 players, 4 in teams) or 3 */
  uint8_t seat;             /* the seat to decide */
  uint8_t phase;            /* CU_PH_* */
  uint8_t gift[CU_MAX_SEATS];
  uint8_t alive;            /* sides still on the terrace (bits) */
  uint8_t winner;           /* side + 1 once over */
  uint8_t win_how;          /* CU_WIN_* */
  int8_t mover;             /* the builder (0 or 1) that moved this turn, or that must (Rigger), -1 none */
  int8_t start_cell;        /* where the mover stood when the turn began (Gull: no way back) */
  int8_t first_build;       /* this turn's first build (Mason, Potter), -1 none */
  uint8_t no_up;            /* Rigger built first: this turn's step may not go up */
  uint8_t moved_up;         /* the mover went up this turn */
  uint8_t up_blocked;       /* sides that may not step up (Sirocco), bits */
  int8_t blocker;           /* the seat whose Sirocco set it, -1 none */
  uint8_t first;            /* the seat that moved first */
  uint8_t out_order;        /* sides out so far (3 players) */
  uint16_t ply;             /* decisions so far */
  uint16_t turns;           /* whole turns so far */
} cu_state;

/* A move: kind (4 bits), builder (4), from cell (8), to cell (8). Never BK_MOVE_NONE. */
typedef uint64_t cu_move;
static inline cu_move cu_move_make(int kind, int b, int from, int to) {
  return (uint64_t)(kind & 15) | (uint64_t)(b & 15) << 4 | (uint64_t)(from & 255) << 8 | (uint64_t)(to & 255) << 16;
}
static inline int cu_mk(cu_move m) { return (int)(m & 15); }
static inline int cu_mb(cu_move m) { return (int)((m >> 4) & 15); }
static inline int cu_mfrom(cu_move m) { return (int)((m >> 8) & 255); }
static inline int cu_mto(cu_move m) { return (int)((m >> 16) & 255); }

static inline int cu_side_of(const cu_state *s, int seat) { return s->players == 4 ? (seat & 1) : seat; }
static inline bool cu_terminal(const cu_state *s) { return s->phase == CU_PH_OVER; }

/* a new match: players 2..4, gifts per seat (NULL: none) */
void cu_init(cu_state *s, int players, const uint8_t *gifts, int first_seat);
/* the gifts for a match dealt from a seed: distinct, one per seat */
void cu_deal_gifts(uint64_t seed, int players, uint8_t out[CU_MAX_SEATS]);
int cu_moves(const cu_state *s, cu_move *out, int cap);
void cu_apply(cu_state *s, cu_move m);
bool cu_is_legal(const cu_state *s, cu_move m);

/* queries */
int cu_builder_at(const cu_state *s, int cell, int *side); /* builder index 0/1 at the cell, -1 none */
static inline int cu_gift_of(const cu_state *s, int seat) { return s->gift[seat]; }
static inline int cu_turn_gift(const cu_state *s) { return s->gift[s->seat]; }
bool cu_adjacent(int a, int b);
/* the side's builders that could step up onto level 3 next turn (a threat), 0..2 */
int cu_threats(const cu_state *s, int side);

/* the evaluation each seat sees; terminal states give the win/loss bands minus the plies */
void cu_evaluate(const cu_state *s, float score[CU_MAX_SEATS]);
float cu_priority(const cu_state *s, cu_move m);

const char *cu_gift_name(int gift);
const char *cu_gift_text(int gift); /* one short line */
void cu_move_label(const cu_state *s, cu_move m, char *buf, size_t cap);

const bk_game *cupola_bk_game(int players);
/* the CPU levels (0 Easy, 1 Normal, 2 Hard) as search options; the caller sets the seed */
void cupola_level_options(int level, int players, cw_search_options *o);

#ifdef __cplusplus
}
#endif
#endif
