/* Northlight Fair: the match (game.c). The rules match (bk_match), the CPU seats (bk_cpu), and the selection on the
 * table (bk_select): the bag (draw a good), the bell (put the row up for sale), the seat's own seal stones (a bid)
 * and the Pass plaque. Rules read actions only: people and CPUs press the same actions for their seat (CPUs through
 * cw_input_set_actions), and a click or tap goes into the recording through the pointer channel, so a recording
 * replays the whole match. Every move is one decision: confirm on a lit target plays it at once (the ghost preview
 * shows what it would do while the cursor stands there). */
#ifndef NF_GAME_H
#define NF_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "rules.h"

/* targets on the table */
enum { TG_BAG = 0, TG_BELL, TG_PASS, TG_STONE0, TG_COUNT = TG_STONE0 + NF_MAX_SEATS * NF_TOKENS };
static inline int tg_stone(int seat, int slot) { return TG_STONE0 + seat * NF_TOKENS + slot; }

/* move kinds, for the counts the tests read */
enum { NF_KIND_DRAW, NF_KIND_CALL, NF_KIND_BID, NF_KIND_PASS, NF_KIND_N };
enum { NF_BY_PAD, NF_BY_POINTER, NF_BY_CPU, NF_BY_N };
int nf_move_kind(bk_move m);

typedef struct nf_game {
  bk_match *match;
  int players;
  bk_seat seat[NF_MAX_SEATS];
  bk_cpu *cpu[NF_MAX_SEATS];
  cw_search_options cpu_opt[NF_MAX_SEATS];
  bk_select *sel;
  cw_action left, right, up, down, ok, back;
  uint64_t seed;
  int hide_kind; /* a test control: the table never offers this move kind (NF_KIND_*), -1 none; set before nf_game_start */
  bool fast; /* computer seats think and press without pauses (tests); set before nf_game_start */
  int moves_by[NF_BY_N][NF_KIND_N]; /* moves that landed, by who entered them and their kind */
  int presses_ignored;              /* confirms from a seat that was not to move (an idle seat's pad) */
  bk_move last_move;
  int last_mover, last_by;
} nf_game;

/* layout: where things sit on the table (world units, y up, the table top at y = 0, z toward the players) */
t3_vec3 nf_slot_pos(int i);              /* a stall on the row */
t3_vec3 nf_light_pos(int i);             /* a light's place on the season's sky board */
t3_vec3 nf_mat_pos(int players, int seat);
/* a mat's scale: 1 at four seats; fewer seats' mats (and the stones, the Pass plaque and the ledger on them) grow into
 * the room the missing mats used (bk_seat_areas), down to the screen's foot */
float nf_mat_scale(int players, int seat);
/* a piece's scale where it lies: its mat's on a mat, 1 elsewhere on the table, eased between */
float nf_scale_at(int players, t3_vec3 p);
t3_vec3 nf_stone_home(int players, int seat, int slot);
t3_vec3 nf_bid_pos(int players, int seat);  /* where a seat's bid stone sits during a sale */
t3_vec3 nf_pass_pos(int players, int seat);
t3_vec3 nf_target_pos(const nf_state *s, int t);
#define NF_BAG_POS ((t3_vec3){ -6.75f, 0.0f, -0.55f })
#define NF_BELL_POS ((t3_vec3){ 6.75f, 0.0f, -0.55f })
#define NF_CENTRE_POS ((t3_vec3){ -3.6f, 0.0f, -2.35f })
#define NF_SKY_X 1.25f
#define NF_TILE 1.12f
#define NF_MAT_W 3.85f
#define NF_MAT_D 2.8f

void nf_game_init(nf_game *g);
/* a new match: seats as the lobby gave them (2..4) */
void nf_game_start(nf_game *g, int players, const bk_seat *seats, uint64_t seed);
void nf_game_end(nf_game *g);
/* one fixed tick of play: CPU seats press, then the seat to move's event; true when a move landed */
bool nf_game_tick(nf_game *g);
const nf_state *nf_game_state(const nf_game *g);
int nf_game_turn(const nf_game *g);
bool nf_game_is_cpu(const nf_game *g, int seat);
/* the move confirming the target would play now (BK_MOVE_NONE: none), for the ghost preview and the caption */
bk_move nf_target_move(const nf_game *g, int target);
/* the move the CPU to move is entering (BK_MOVE_NONE while thinking) */
bk_move nf_game_cpu_intent(const nf_game *g);

#endif
