/* Sevenfold Vale match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every
 * choice is a cursor target: a hex on the board, a path's foot, a power action, a boon, or an option plaque along
 * the near edge. Everything here runs in fixed_update and reads actions only, so a recording replays the match. */
#ifndef SV_GAME_H
#define SV_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

typedef struct sv_game {
  bk_match *match;
  bk_cpu *cpu[SV_MAX_PLAYERS];
  bk_seat seat[SV_MAX_PLAYERS];
  int players;
  bk_select *sel;
  cw_node target[SV_TARGETS];
  bk_move tmove[SV_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  t3_vec3 tpos[SV_TARGETS];
  int nopts;                 /* option plaques laid out now */
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back, help;
  uint64_t seed;
  bool fast;                 /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;            /* the how-to-play card (people's presses close it) */
  bool newcomer;             /* test switch: the cursor starts on a kind of move this seat has not made yet */
  bool kinds_done[SV_MAX_PLAYERS][SV_MV_KINDS];
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[SV_MAX_PLAYERS], over_ticks;
  int32_t pad_kinds[SV_MV_KINDS], pointer_kinds[SV_MV_KINDS]; /* moves made by people this match, by kind and input */
  int32_t kinds_ever[SV_MV_KINDS]; /* moves made by people since the cart started, by kind (never reset) */
} sv_game;

void sv_game_init(sv_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void sv_game_start(sv_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void sv_game_tick(sv_game *g);                           /* one fixed tick of play */
const sv_state *sv_game_state(const sv_game *g);
bool sv_game_is_cpu(const sv_game *g, int seat);
bool sv_game_any_person(const sv_game *g);
int sv_game_target_of(const sv_game *g, bk_move m);      /* the target a move stands on now, -1 none */

#endif
