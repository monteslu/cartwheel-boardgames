/* Cupola: the match on the terrace. Holds the kit's match (bk_match), the CPU seats (bk_cpu), the cursors
 * (bk_select: the 25 spaces and the choice plates; a second one for the setup card) and the choice in progress.
 * Every seat is read through actions alone, so a recording replays the whole match, the CPUs' and the pointer's
 * choices included.
 *
 * A turn through the cursor: choose one of your builders (its space lights), then the space it steps to (a ghost
 * builder shows where it lands), then the space to build on (a ghost level shows what rises). Back steps out of
 * each choice, and takes a step or a build back while the turn is still yours. Gifts add choice plates beside the
 * terrace: Skip (a second step or a second build left out), Build first (Rigger), and Level or Cupola (Reef, when a
 * space could take either). */
#ifndef CUPOLA_GAME_H
#define CUPOLA_GAME_H

#include <stdbool.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/input.h"
#include "rules.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_NEXT, A_PREV, A_COUNT };
/* the board's targets: the 25 spaces, then the plates */
enum { T_SKIP = CU_CELLS, T_BLOCK, T_DOME, T_FIRST, T_TARGETS };
/* the setup card's targets */
enum { S_PLAIN, S_GIFTS, S_BEGIN, S_TARGETS };
/* what a confirm on a target does now */
enum { OP_NONE, OP_PLAY, OP_PICK, OP_FIRST, OP_CAP };
/* the kinds of decision people make (tests drive each through the pad and the pointer) */
enum { MT_PLACE, MT_STEP, MT_ONTO, MT_BUILD, MT_CUPOLA, MT_SKIP, MT_FIRST, MT_COUNT };

typedef struct cg_game {
  bk_match *match;
  bk_cpu *cpu[CU_MAX_SEATS];
  int level[CU_MAX_SEATS]; /* -1 a person, else the CPU's level */
  int players;
  bool gifts;
  uint8_t gift[CU_MAX_SEATS];
  uint64_t seed;
  int first;
  bool fast;  /* a self-playing cart: short pauses */
  bool setup; /* the setup card is up (no match yet) */
  bk_select *sel, *setup_sel;
  cw_action act[A_COUNT];
  /* the choice in progress (a person's or a CPU's: the same cursor) */
  int picked;      /* the builder chosen to step, -1 */
  bool first_mode; /* Rigger: Build first chosen */
  int cap_cell;    /* the space waiting for Level or Cupola, -1 */
  int op[T_TARGETS];
  bk_move opmove[T_TARGETS];
  bk_move turn_moves[8]; /* this turn's decisions so far (for back) */
  int nturn;
  bool help;
  /* the last decision, in words, and who made it */
  char last[120];
  int last_seat;
  bk_move last_move;
  cu_state last_before;
  int last_serial;
  /* counts */
  int over_ticks, matches, wins[3], cpu_moves, person_moves, pointer_picks, undos, ticks, stray;
  int pad_kinds[MT_COUNT], pointer_kinds[MT_COUNT];
  bool counted;
  bool start_help;  /* the card was open when this match began (a replay begins the same way) */
  bool just_began;  /* the setup card began the match this tick (the view starts its recording) */
} cg_game;

void cg_init(cg_game *g);
/* a match with these seats (level[i] -1 a person); with `setup` and a person seated the setup card comes first */
void cg_start(cg_game *g, int players, const int *level, uint64_t seed, int gifts, bool fast, bool setup);
void cg_free(cg_game *g);
/* the same match again from its start (the replay check) */
void cg_restart(cg_game *g);
/* every fixed tick, before anything reads input; canvas: the canvas size (the setup card's buttons sit in it) */
void cg_tick(cg_game *g);
const cu_state *cg_state(const cg_game *g);
bool cg_seat_cpu(const cg_game *g, int seat);
int cg_turn(const cg_game *g);
/* the cursor's target for the seat to move (-1 none), and what the decision under it would be */
int cg_cursor(const cg_game *g);
/* the setup card's buttons (canvas px; the view draws them there) */
void cg_setup_rect(int i, float *x, float *y, float *w, float *h);
int cg_setup_cursor(const cg_game *g);
int cg_setup_seat(const cg_game *g);
int cg_move_type(const cu_state *before, bk_move m);
/* names */
const char *cg_side_name(int side);
const char *cg_seat_label(const cg_game *g, int seat); /* a computer's level ("Hard"), "" for a person */
/* a test position for the seat to move (debug command `setup`): false for an unknown name */
bool cg_setup_position(cg_game *g, const char *name);

#endif
