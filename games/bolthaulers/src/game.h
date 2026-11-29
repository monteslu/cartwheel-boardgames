/* Bolt Haulers: the match (game.c). Holds the rules match (bk_match), the table's selection (which targets the seat
 * to move may stand on, the tile being fitted and its turn), the cursors and the CPU seats. Rules read actions only:
 * people and CPUs press the same actions for their seat (CPUs through cw_input_set_actions), so a recording carries
 * every move.
 *
 * On the pad:
 *   build   hop to a yard tile and pick it; the cursor moves to the hull, where a see-through copy of the tile shows
 *           where it would go. {turn} turns it (only the ways it fits there), pick bolts it on, back puts it back in
 *           the yard. The Scrap plaque throws it away. The Lock plaque (once the hull may lock) ends the build.
 *   flight  the choices of the card in play stand as plaques under it (charge twin modules, take the bounty, raise
 *           a deflector, land on a moon); hop to one and pick it.
 * The pointer taps a target to move the cursor there and taps it again to choose it; the Turn plaque turns the tile. */
#ifndef BH_GAME_H
#define BH_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "cpu.h"
#include "rules.h"

#define BH_MAX_OPTS 6
/* the targets */
enum {
  TG_YARD = 0,                              /* + slot */
  TG_CELL = TG_YARD + BH_YARD,              /* + seat * BH_CELLS + cell */
  TG_LOCK = TG_CELL + BK_MAX_SEATS * BH_CELLS,
  TG_SCRAP,
  TG_TURN,
  TG_OPT,                                   /* + option index (the decision's moves in list order) */
  TG_COUNT = TG_OPT + BH_MAX_OPTS
};

typedef struct bh_actions { cw_action left, right, up, down, ok, back, turn; } bh_actions;

/* what each kind of move counts in the use tallies (bit = BH_MV_* kind) */
typedef struct bh_game {
  bk_match *match;
  int players;
  bk_seat seat[BK_MAX_SEATS];
  bk_cpu *cpu[BK_MAX_SEATS];
  bh_actions act;
  bk_select *sel;
  int ui_cell;          /* PLACE: the hull cell the ghost stands on (-1 none) */
  int ui_turn;          /* PLACE: its quarter turns */
  int nopts;            /* DECIDE: the choices shown */
  bk_move opts[BH_MAX_OPTS];
  bk_move suggest;      /* the move the cursor was started on for a person (a Normal crew's choice) */
  int placed_seat;      /* the seat whose cursor was last placed (-1) */
  int placed_log;       /* the log index it was placed at */
  uint64_t seed;
  bool fast;            /* tests: CPUs think and press at once */
  bool hide_scrap;      /* test control (BOLTHAULERS_TEST_HIDE=scrap): a person is never offered Scrap */
  /* tallies (debug fields, tests) */
  int32_t pad_moves, pointer_moves, cpu_moves, undos, turns_pressed, matches, over_ticks;
  int32_t kinds_pad, kinds_pointer, kinds_cpu; /* bitmasks of BH_MV_* kinds played */
  int32_t wins[BK_MAX_SEATS];
} bh_game;

void bh_game_init(bh_game *g, const bh_actions *act);
/* a match with the shell's seats (bk_lobby_seats) */
void bh_game_start(bh_game *g, uint64_t seed);
/* one fixed tick: CPUs press, then the seat to move's actions and recorded pointer pick drive the selection. True
 * when a decision landed. */
bool bh_game_tick(bh_game *g);
const bh_state *bh_game_state(const bh_game *g);
bool bh_game_over(const bh_game *g);
int bh_game_turn(const bh_game *g);
bool bh_game_is_cpu(const bh_game *g, int seat);
/* the target the seat to move's cursor stands on, -1 none */
int bh_game_cursor(const bh_game *g);
/* the label of decision option i ("Land on moon 2", "Charge 1") */
void bh_option_label(const bh_game *g, int i, char *buf, int cap);
/* CPU: the move being entered (BK_MOVE_NONE while thinking) */
bk_move bh_game_cpu_intent(const bh_game *g);

#endif
