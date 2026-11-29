/* Larchmere: the match. The kit's bk_match plays the rules; this file adds the seats (people on pads, hot seats,
 * CPUs through bk_cpu), the cursor every seat drives with the same actions (the pointer walks it by pressing them,
 * so a recording carries every pick), and the table as shown: a copy of the state that follows the match one
 * decision at a time, with a wait after each so the view can animate it and nobody moves while it does. All of it
 * runs in fixed_update and reads actions only, so a replay of the input recording plays the same match.
 *
 * A decision takes one to three cursor picks: first a die, then what it does (a tile at the stall of its number,
 * the crates of its number, two farmhands, or a tile in the store to build), and for a build the space. */
#ifndef LARCHMERE_GAME_H
#define LARCHMERE_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/cursor.h"
#include "cpu.h"
#include "layout.h"
#include "rules.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_COUNT };
typedef enum { UI_DIE, UI_ACTION, UI_SPACE } ui_mode;

typedef enum { EV_MOVE, EV_TURN, EV_OVER, EV_START } ev_kind;
typedef struct mg_event {
  ev_kind kind;
  int seat;
  bk_move move;
  int index;
  lm_state before; /* EV_MOVE: the table before the move */
} mg_event;
#define MG_EVENTS 16

typedef enum { TG_MOVE, TG_DIE, TG_STORE, TG_BACK } tg_kind;
#define MG_MAX_TARGETS 96
typedef struct mg_target {
  tg_kind kind;
  bk_move move; /* TG_MOVE */
  int die;      /* TG_DIE, TG_STORE, TG_BACK */
  int slot;     /* TG_STORE */
  ly_point at;
  float y;
} mg_target;

typedef struct mg_game {
  int players;
  int cpu_level[BK_MAX_SEATS]; /* -1 a person */
  uint64_t seed;
  bool fast;                   /* self-playing: short waits */
  bk_game rules;
  bk_match *match;
  lm_state shown;              /* the table as shown (follows the match decision by decision) */
  ly_table lay;
  int wait;                    /* ticks until the next input */
  bool ending;                 /* the match is over; the results show once the last wait ends */
  int turn;
  ui_mode mode;
  int die;                     /* the chosen die (-1 none; 3 an effect's build) */
  int slot;                    /* UI_SPACE: the store slot */
  mg_target target[MG_MAX_TARGETS];
  int ntargets;
  bool targets_dirty;
  bk_select *sel;
  cw_view3d view;
  bk_cpu *cpu[BK_MAX_SEATS];
  bool help;
  bool over;
  int ticks;
  mg_event ev[MG_EVENTS];
  int ev_next;
  cw_action act[A_COUNT];
  int32_t moves_by[BK_MAX_SEATS], cpu_moves, pointer_picks;
  int32_t ui_types[2][LM_MOVE_TYPES]; /* a person's moves by type (M_TAKE..M_DONE), entered on the pad [0] or by the pointer [1] */
  int32_t free_die_moves[2];          /* a person's moves made with the keep's free die, pad [0] and pointer [1] */
} mg_game;

void mg_actions_init(mg_game *g);
void mg_start(mg_game *g, int players, const int *cpu_level, uint64_t seed, bool fast);
void mg_free(mg_game *g);
void mg_tick(mg_game *g);
void mg_set_view(mg_game *g, cw_view3d view);
void mg_pointer(mg_game *g, cw_tree *t);
const lm_state *mg_state(const mg_game *g);
bool mg_busy(const mg_game *g);
bool mg_seat_is_cpu(const mg_game *g, int seat);
/* the move the cursor would play now (the ghost and the points preview), BK_MOVE_NONE when it is on a die, a store
 * tile or nothing */
bk_move mg_preview(const mg_game *g);
int mg_cursor(const mg_game *g);
const mg_target *mg_cursor_target(const mg_game *g);
const char *mg_seat_name(int seat);
/* the die a move uses as a person sees it (the second of a double plays as the first) */
int mg_live_die(const mg_game *g, int die);
/* the legal moves now that use a die (and a store slot, or -1 for any) */
int mg_moves_with(const mg_game *g, int die, int slot, bk_move *out, int cap);

#endif
