/* Cinder Run's match: seats, the kit's match sequencer, CPU seats and the input that turns presses into moves.
 * Everything here runs in fixed_update and reads actions only (and the recorded pointer), so a recording replays the
 * match.
 *
 * Every choice is a target on the table, picked with the kit's select cursor (pad, mouse or finger):
 *   the three dice on the dash   choose a die
 *   the crew's cars              choose the car to drive
 *   three marks on the road      where it ends veering left, straight on, veering right
 *   a rival car / Hold fire      fire the Sting at it, or not
 *   a mark on each lane / Pass   from the ridge: roll a boulder down there, or not
 * Back takes the last choice of this turn back (never past a roll of the dice).
 *
 * A person who leaves their turn alone for IDLE_TICKS has it played by a stand-in CPU (Normal) until they touch
 * the pad again, so the other seats are never stuck. */
#ifndef CR_GAME_H
#define CR_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "rules.h"

/* the select targets */
enum {
  CR_T_DIE0 = 0,
  CR_T_CAR0 = CR_T_DIE0 + CR_DICE,
  CR_T_PATH0 = CR_T_CAR0 + CR_MAX_CARS,
  CR_T_HOLD = CR_T_PATH0 + 3,
  CR_T_LANE0 = CR_T_HOLD + 1, /* + lane (1..7) - 1 */
  CR_T_PASS = CR_T_LANE0 + CR_LANES - 2,
  CR_TARGETS
};

/* the kinds of move a person makes (tests count them) */
enum { CR_K_NONE, CR_K_DIE, CR_K_CAR, CR_K_STRAIGHT, CR_K_VEER, CR_K_FIRE, CR_K_HOLD, CR_K_ROCK, CR_K_PASS, CR_K_COUNT };

#define CR_IDLE_TICKS (45 * 60)

typedef struct cr_game {
  bk_match *match;
  bk_cpu *cpu[CR_MAX_TEAMS], *standin;
  bk_seat seat[CR_MAX_TEAMS];
  int teams;
  bk_select *sel;
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;            /* short beats: CPUs think and press quickly (the self-playing cart, tests) */
  bool busy;            /* the view is still showing the last thing that happened: nobody moves */
  int idle_t, idle_limit, standin_seat; /* standin_seat: the idle person's seat the stand-in plays (-1 none) */
  int hide_kind;        /* a test control: this kind of move is never offered (CR_K_NONE: none hidden) */
  /* counters (debug fields) */
  int32_t decisions, pad_moves, pointer_picks, cpu_moves, standin_moves, standin_turns, undos, games_done, over_ticks;
  int32_t kinds_used, last_kind, pad_kinds[CR_K_COUNT], pointer_kinds[CR_K_COUNT];
  int32_t wins[CR_MAX_TEAMS + 1];
} cr_game;

void cr_game_init(cr_game *g);                /* actions and the select cursor (targets set by the view) */
void cr_game_start(cr_game *g, uint64_t seed); /* a match with the shell's seats */
void cr_game_tick(cr_game *g);                 /* one fixed tick of play */
const cr_state *cr_game_state(const cr_game *g);
bool cr_game_is_cpu(const cr_game *g, int seat);
/* is this target on now (a legal choice for the seat to move) */
bool cr_game_target_on(const cr_game *g, int target);
/* the kind of move a target makes now (CR_K_NONE: not a move now) */
int cr_game_target_kind(const cr_game *g, int target);
/* the move a target stands for now */
bk_move cr_game_move_of(const cr_game *g, int target);
int cr_game_target_of(const cr_state *s, bk_move m);
/* the CPU (or the stand-in) is entering this move (BK_MOVE_NONE: none) */
bk_move cr_game_cpu_intent(const cr_game *g);

#endif
