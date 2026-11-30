/* Worsted match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is a
 * cursor target: a build space (each industry it takes), a tile of yours to sell, a line, an industry on your board, a
 * card in your hand, or a plaque. Everything here runs in fixed_update and reads actions only, so a recording replays
 * the match. */
#ifndef WO_GAME_H
#define WO_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

#define WO_KINDS WO_MV_KINDS /* move kinds 1..11 */

typedef struct wo_game {
  bk_match *match;
  bk_cpu *cpu[WO_MAX_P];
  bk_seat seat[WO_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  bk_move tmove[LY_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  t3_vec3 tpos[LY_TARGETS];
  int hand_slot[WO_NCARD];   /* where each kind of card of the seat to move lies in the hand row (-1 not held) */
  int hand_seat;             /* whose hand the row shows */
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;                 /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;            /* the how-to-play card (people's presses close it) */
  const char *hide;          /* test switch: a move kind the table never offers (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[WO_MAX_P], over_ticks;
  int32_t pad_kinds[WO_KINDS], pointer_kinds[WO_KINDS], last_kind;
} wo_game;

void wo_game_init(wo_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void wo_game_start(wo_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void wo_game_tick(wo_game *g);                           /* one fixed tick of play */
const wo_state *wo_game_state(const wo_game *g);
bool wo_game_is_cpu(const wo_game *g, int seat);
bool wo_game_any_person(const wo_game *g);
int wo_game_target_of(const wo_game *g, bk_move m); /* the target a move stands on now, -1 none */
int wo_target_kind(const wo_game *g, int t);        /* the move kind on target t now, 0 none */
extern const char *const WO_KIND_KEYS[WO_KINDS];

#endif
