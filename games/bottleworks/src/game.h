/* Bottleworks match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is
 * a cursor target: a drawn order tile, a supply column, a market tile, a bay or kept tile of the works whose turn it
 * is, or an option plate (bids, drop out, temps, run plans, done, keep for later, add no more). Everything here runs
 * in fixed_update and reads actions only, so a recording replays the match. */
#ifndef BW_GAME_H
#define BW_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

typedef struct bw_game {
  bk_match *match;
  bk_cpu *cpu[BW_MAX_P];
  bk_seat seat[BW_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  bk_move tmove[LY_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  t3_vec3 tpos[LY_TARGETS];
  int nopts;                 /* option plates in use */
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;                 /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;            /* the how-to-play card (people's presses close it) */
  const char *hide;          /* test switch: a move kind the table never offers (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[BW_MAX_P], over_ticks;
  int32_t pad_kinds[BW_MV_KINDS], pointer_kinds[BW_MV_KINDS], last_kind;
} bw_game;

void bw_game_init(bw_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void bw_game_start(bw_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void bw_game_tick(bw_game *g);                           /* one fixed tick of play */
const bw_state *bw_game_state(const bw_game *g);
bool bw_game_is_cpu(const bw_game *g, int seat);
bool bw_game_any_person(const bw_game *g);
int bw_game_target_of(const bw_game *g, bk_move m); /* the target a move stands on now, -1 none */
int bw_target_kind(const bw_game *g, int t);        /* the move kind on target t now, 0 none */
extern const char *const BW_KIND_KEYS[BW_MV_KINDS];

#endif
