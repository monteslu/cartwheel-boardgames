/* Ashlar match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is a
 * cursor target: a card of the lifted hand, then one of three plaques (build, raise a wonder stage, sell). Everything
 * here runs in fixed_update and reads actions only, so a recording replays the match. */
#ifndef AS_GAME_H
#define AS_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "layout.h"
#include "rules.h"

/* kinds of move a person makes (counted per input for the every-move test): a pick, a build paid with its own goods
 * or coins, a stage, a sale, a free chain build, a build that buys goods from a neighbour; at two players also the
 * marker holder's pick of the neutral city's card and what the neutral city does with it (build, raise or sell) */
enum { AS_KIND_PICK = 1, AS_KIND_BUILD, AS_KIND_STAGE, AS_KIND_SELL, AS_KIND_CHAIN, AS_KIND_TRADE, AS_KIND_NPICK, AS_KIND_NPLAY, AS_KINDS_N };
#define AS_KINDS_3P AS_KIND_NPICK /* kinds below this one exist at every count */
extern const char *const AS_KIND_KEYS[AS_KINDS_N];

typedef struct as_game {
  bk_match *match;
  bk_cpu *cpu[AS_MAX_P];
  bk_seat seat[AS_MAX_P];
  int players;
  bk_select *sel;
  cw_node target[LY_TARGETS];
  bk_move tmove[LY_TARGETS]; /* the move each target stands for now (BK_MOVE_NONE: off) */
  int targets_for;           /* the log index the targets were laid out for */
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  bool fast;      /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool newcomer;  /* test switch: a person's cursor starts on a kind of move not made yet */
  bool help_open; /* the how-to-play card (people's presses close it) */
  const char *hide; /* test switch: a kind of move the table never offers a person (the every-move control) */
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[AS_MAX_P], over_ticks;
  int32_t pad_kinds[AS_KINDS_N], pointer_kinds[AS_KINDS_N], last_kind;
} as_game;

void as_game_init(as_game *g, cw_node parent);
void as_game_start(as_game *g, uint64_t seed, bool fast);
void as_game_tick(as_game *g);
const as_state *as_game_state(const as_game *g);
bool as_game_is_cpu(const as_game *g, int seat);
bool as_game_any_person(const as_game *g);
/* the seat given the near side of the table at three cities or fewer: the first person's (seat 0 when none) */
int as_game_near_seat(const as_game *g);
int as_game_target_of(const as_game *g, bk_move m);
/* the enabled targets set again where they lie now (the view moved the lifted hand) */
void as_game_move_targets(as_game *g);
/* the person-move kind a target's move would count as now (0 none) */
int as_target_kind(const as_game *g, int t);
/* where the targets stand: the lifted hand and the plaques (the view moves the cards to the same places) */
t3_vec3 as_target_pos(const as_game *g, int t);
/* the kinds of play a card in the deciding seat's hand offers now (bits of AS_KIND_*) */
unsigned as_card_kinds(const as_state *s, int slot);

#endif
