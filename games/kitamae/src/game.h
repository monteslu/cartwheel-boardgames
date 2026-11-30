/* Kitamae match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is a
 * cursor target: a card of the hand, a market slot, a discard pile, a road or lane's spot, a traveller, a town, a hire
 * spot, a province's seal, a trade plaque or a plaque in the sea. Everything here runs in fixed_update and reads
 * actions only, so a recording replays the match. */
#ifndef KI_GAME_H
#define KI_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

typedef struct ki_game {
  bk_match *match;
  bk_cpu *cpu[KI_MAX_P];
  bk_seat seat[KI_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  bk_move tmove[LY_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  t3_vec3 tpos[LY_TARGETS];
  int8_t hand_card[LY_HAND_MAX]; /* the card each hand target shows (-1) */
  int hand_n, hand_seat;
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;                 /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;            /* the how-to-play card (people's presses close it) */
  const char *hide;          /* test switch: a move kind the table never offers (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[KI_MAX_P], over_ticks;
  int32_t pad_kinds[KI_KINDS], pointer_kinds[KI_KINDS], last_kind;
} ki_game;

void ki_game_init(ki_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void ki_game_start(ki_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void ki_game_tick(ki_game *g);                           /* one fixed tick of play */
const ki_state *ki_game_state(const ki_game *g);
bool ki_game_is_cpu(const ki_game *g, int seat);
bool ki_game_any_person(const ki_game *g);
int ki_game_target_of(const ki_game *g, bk_move m); /* the target a move stands on now, -1 none */
int ki_target_kind(const ki_game *g, int t);        /* the move kind on target t now, 0 none */
t3_vec3 ki_traveller_pos(const ki_state *s, int seat, int i); /* where a traveller stands on the table */
extern const char *const KI_KIND_KEYS[KI_KINDS];

#endif
