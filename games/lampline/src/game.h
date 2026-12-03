/* Lampline: the match on the table. Holds the setup choice, the kit's match (bk_match), the CPU companies (bk_cpu),
 * the cursor (bk_select) and what the table shows: the rules run ahead and the table follows one logged step at a
 * time (a move, a card drawn, a ticket offered), each held for a beat so people can follow it. Every company is read
 * through actions alone, so a recording replays the whole match, the CPUs' and the pointer's choices included.
 *
 * Seats: each lobby seat plays one company (two to four). One person alone picks one to three CPU rivals and their
 * level on the setup card. A CPU company presses its own seat's actions. */
#ifndef LAMPLINE_GAME_H
#define LAMPLINE_GAME_H

#include <stdbool.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/input.h"
#include "rules.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_COUNT };
/* what the table offers now */
enum { UI_SETUP, UI_MAIN, UI_STATION, UI_PAY, UI_KEEP, UI_TUNNEL, UI_DRAW2 };
/* target kinds (also the move kinds the moves test counts: tests/lampline-moves.mjs) */
enum {
  TG_NONE, TG_ROUTE, TG_MARKET, TG_DECK, TG_TICKETS, TG_STAND, TG_CITY, TG_PAY, TG_BACK, TG_KEEP, TG_RETURN,
  TG_TUNNEL_PAY, TG_TUNNEL_DROP, TG_PASS, TG_SETUP,
};
enum { SU_MAP, SU_RIVALS, SU_LEVEL, SU_GO };
#define TG_MAX_TARGETS 160

typedef struct tg_target {
  int kind;     /* TG_* */
  int value;    /* a route, a slot, a city, a colour, a ticket, a setup value */
  int setup;    /* SU_* for a setup target */
  bk_move move; /* the move it plays, BK_MOVE_NONE (opens a step) */
  t3_vec3 at;   /* its point on the table */
} tg_target;

/* one step the table shows: the state before and after a logged decision or chance outcome */
typedef struct tg_beat {
  ll_state before, after;
  bk_move move;
  int seat;   /* who decided (BK_CHANCE for a chance outcome) */
  int serial; /* counts up */
} tg_beat;

typedef struct tg_game {
  bk_game rules;
  bk_game search[3]; /* the planner per CPU level */
  bk_match *match;
  bk_cpu *cpu[LL_MAX_P];
  int level[LL_MAX_P]; /* each company: -1 a person, else a CPU level */
  int ctl[LL_MAX_P];   /* the input seat that plays each company */
  int players, seats;
  int seat_level[LL_MAX_P]; /* each lobby seat */
  uint64_t seed;
  bool fast;
  bk_select *sel;
  cw_action act[A_COUNT];
  int mode, turn;
  tg_target target[TG_MAX_TARGETS];
  int ntargets;
  bool dirty;
  bk_move hint;
  int setup_map, setup_rivals, setup_level, map;
  ll_state shown;
  int log_seen, wait;
  tg_beat beat;
  bool help, over, started;
  int ticks, cpu_moves, decisions, over_ticks;
  int last_kind;            /* the target kind of the last move a person played (tests) */
  int pad_kinds[16], pointer_kinds[16]; /* moves played by a person, per target kind, by pad and by pointer (tests) */
  int hide_kind;            /* LAMPLINE_TEST_HIDE: a target kind the table leaves out (the moves test's control) */
} tg_game;

void tg_actions_init(tg_game *g);
/* After the lobby: seats (1..4), each -1 a person or a CPU level. With a person among them the setup card shows
 * first (unless skip_setup); else the match starts at once. One seat alone plays `rivals` CPUs at `rival_level`. */
void tg_begin(tg_game *g, int seats, const int *seat_level, int map, int rivals, int rival_level, uint64_t seed, bool fast, bool skip_setup);
void tg_free(tg_game *g);
void tg_tick(tg_game *g);
bool tg_busy(const tg_game *g);
bool tg_cpu(const tg_game *g, int p);
const ll_state *tg_state(const tg_game *g);
int tg_cursor(const tg_game *g);
bk_move tg_preview(const tg_game *g); /* the move a confirm would play now (BK_MOVE_NONE) */
int tg_input_seat(const tg_game *g);
void tg_target_label(const tg_game *g, const tg_target *t, char *buf, size_t cap);
const char *tg_level_name(int level);
extern const char *const TG_SEAT_NAMES[LL_MAX_P];
const char *tg_seat_name(int p); /* the company's name on every screen (the lobby's seat names too) */

#endif
