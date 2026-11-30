/* Atlas March match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice
 * is a cursor target: a region's army, a card in the hand of the player to move, or a plaque in the row under the
 * map. A move of several parts (an attack: from where, into where, how many dice; a count of troops) is chosen a
 * part at a time on the table and played as one move when the last part is confirmed. Everything here runs in
 * fixed_update and reads actions only (a CPU presses the same actions), so a recording replays the match. */
#ifndef AM_GAME_H
#define AM_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

#define AM_KINDS AM_MV_KINDS

/* the part of a move being chosen */
enum { ST_BASE, ST_AIM, ST_ROLL, ST_COUNT, ST_BONUS };
/* what a target does when confirmed */
enum { A_NONE, A_PLAY, A_FROM, A_TO, A_CARD, A_BONUS, A_BACK, A_MINUS, A_PLUS };
/* the plaques' jobs */
enum {
  BR_NONE, BR_WORLD, BR_CAPITALS, BR_TRADE, BR_KEEP, BR_STOP, BR_END, BR_BACK, BR_MINUS, BR_COUNT, BR_PLUS, BR_HALF, BR_ALL,
  BR_ROLL1, BR_ROLL2, BR_ROLL3, BR_BLITZ, BR_ROLES
};

typedef struct am_act { int type, arg; bk_move move; } am_act;

typedef struct am_game {
  bk_match *match;
  bk_cpu *cpu[AM_MAX_P];
  bk_game cpu_rules[AM_MAX_P];
  bk_seat seat[AM_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  am_act act[LY_TARGETS];     /* what each target does now (A_NONE: off) */
  t3_vec3 tpos[LY_TARGETS];
  int btn_role[LY_BTNS], btn_n; /* the plaques shown, left to right */
  int hand_card[LY_HAND];       /* the card in each hand place (-1) */
  int hand_n;                   /* cards shown (at most LY_HAND) */
  int targets_for;              /* the log index the targets were laid out for */
  bool relayout;                /* a part of a move was chosen: lay the targets out again */
  bool recursor;                /* ...and the cursor goes on to the suggested next part */
  /* the move being put together */
  int stage, from, to, count, cmin, cmax, chalf;
  uint64_t picked;              /* cards picked for a trade */
  int sticky_from, sticky_to;   /* the last attack: offered again while it can go on */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  int goal;                     /* the goal of a match with no person in it (a test switch) */
  bool fast;                    /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;               /* the how-to-play card (people's presses close it) */
  const char *hide;             /* test switch: a move kind the table never offers (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[AM_MAX_P], over_ticks;
  int32_t pad_kinds[AM_KINDS], pointer_kinds[AM_KINDS], last_kind, steps;
} am_game;

void am_game_init(am_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void am_game_start(am_game *g, uint64_t seed, bool fast); /* a match with the shell's seats */
void am_game_tick(am_game *g);                           /* one fixed tick of play */
const am_state *am_game_state(const am_game *g);
bool am_game_is_cpu(const am_game *g, int seat);
bool am_game_any_person(const am_game *g);
int am_target_kind(const am_game *g, int t);  /* the move kind a target leads to now (0 none) */
const char *am_button_label(const am_game *g, int role, char *buf, size_t cap);
extern const char *const AM_KIND_KEYS[AM_KINDS];

#endif
