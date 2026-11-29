/* Saltmark match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is a
 * cursor target: a trading post, a claim seal over a route held whole, a town's next office square, a town's ability
 * badge, or a plaque under the board. Everything here runs in fixed_update and reads actions only, so a recording
 * replays the match. */
#ifndef SM_GAME_H
#define SM_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

#define SM_KINDS 13 /* move kinds 1..12 */

typedef struct sm_game {
  bk_match *match;
  bk_cpu *cpu[SM_MAX_P];
  bk_seat seat[SM_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  bk_move tmove[LY_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  t3_vec3 tpos[LY_TARGETS];
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;                 /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;            /* the how-to-play card (people's presses close it) */
  const char *hide;          /* test switch: a move kind the table never offers (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[SM_MAX_P], over_ticks;
  int32_t pad_kinds[SM_KINDS], pointer_kinds[SM_KINDS], last_kind;
} sm_game;

void sm_game_init(sm_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void sm_game_start(sm_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void sm_game_tick(sm_game *g);                           /* one fixed tick of play */
const sm_state *sm_game_state(const sm_game *g);
bool sm_game_is_cpu(const sm_game *g, int seat);
bool sm_game_any_person(const sm_game *g);
int sm_game_target_of(const sm_game *g, bk_move m); /* the target a move stands on now, -1 none */
int sm_target_kind(const sm_game *g, int t);        /* the move kind on target t now, 0 none */

#endif
