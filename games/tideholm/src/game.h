/* Tideholm match: seats, the match sequencer, CPU seats and the input that turns presses into moves. Every choice is a
 * cursor target: a land hex (the corsair) or a sea cell (the pirate), a corner (a hamlet or a town), a side (a path), a
 * ship's place on a side (a ship to build, a ship to sail and where it sails to), or a plaque on the right of
 * the table (roll, draw a chart, play a chart, trade, end the turn, answer an offer, give back or pick a card). The
 * trade plaques build an offer card by card (what you give, what you want) before it goes to a player or the bank;
 * that composing is the table's own state, driven by presses only, so a recording replays it. Everything here runs in
 * fixed_update and reads actions only. */
#ifndef TH_GAME_H
#define TH_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "rules.h"

#define TH_OPTS 16
enum {
  TH_T_CELL0 = 0,
  TH_T_VERT0 = TH_T_CELL0 + TH_CELLS,
  TH_T_EDGE0 = TH_T_VERT0 + TH_MAXV,
  TH_T_SHIP0 = TH_T_EDGE0 + TH_MAXE, /* a ship's place on a side: on a coast it lies out on the water, apart from the path's */
  TH_T_OPT0 = TH_T_SHIP0 + TH_MAXE,
  TH_TARGETS = TH_T_OPT0 + TH_OPTS,
};

/* the plaques' own codes (not rules moves): the trade composer's steps */
enum { TH_UI_TRADE = 100, TH_UI_GIVE, TH_UI_GET, TH_UI_CLEAR, TH_UI_CLOSE, TH_UI_MAP /* a: the map, on the setup card */,
       TH_UI_SAIL /* a: the ship picked to sail (its side) */, TH_UI_UNSAIL /* leave it where it is */ };

typedef struct th_game {
  bk_match *match;
  bk_cpu *cpu[TH_MAX_PLAYERS];
  bk_seat seat[TH_MAX_PLAYERS];
  int players;
  bk_select *sel;
  cw_node target[TH_TARGETS];
  bk_move tmove[TH_TARGETS];  /* what each target stands for now (BK_MOVE_NONE: not shown) */
  bool ton[TH_TARGETS];        /* shown and choosable now (a shown plaque may be dimmed) */
  t3_vec3 tpos[TH_TARGETS];
  int nopts, opt_cols;         /* plaques laid out now, in one or two columns */
  int targets_for;             /* the log index the targets were laid out for */
  int ui_ver, ui_for;          /* the composer's change count, and the one the targets show */
  /* the trade composer (the seat to move's, in its main phase) */
  bool trade_open;
  int sail_from;               /* the ship picked to sail (its side), -1 none: its places to go are lit */
  /* the setup card: the island's map is chosen before the match (a new match is dealt on the map chosen) */
  int map;
  bool setup_open;
  int32_t map_picks, island_ver;
  int8_t give[TH_RES], get[TH_RES];
  bk_move suggest;             /* the trade the cursor walks a person toward when the composer opens */
  cw_action left, right, up, down, ok, back, help;
  uint64_t seed;
  bool fast;                   /* CPUs think and press without pauses (the self-playing cart, tests) */
  bool help_open;              /* the how-to-play card (people's presses close it) */
  bool newcomer;               /* test switch: the cursor starts on a kind of move this seat has not made yet */
  bool kinds_done[TH_MAX_PLAYERS][TH_MV_KINDS];
  int32_t undos, pointer_picks, pad_moves, cpu_moves, decisions, matches, games_done, wins[TH_MAX_PLAYERS], over_ticks;
  int32_t ui_presses;          /* composer steps confirmed (people and CPUs) */
  int32_t pad_kinds[TH_MV_KINDS], pointer_kinds[TH_MV_KINDS]; /* moves made by people this match, by kind and input */
  int32_t kinds_ever[TH_MV_KINDS]; /* moves made by people since the cart started, by kind (never reset) */
  int32_t offers_cpu, offers_cpu_to_people; /* offers made by CPUs this match (to people) */
} th_game;

void th_game_init(th_game *g, cw_node parent);           /* actions, the select cursor and its target nodes */
void th_game_start(th_game *g, uint64_t seed, bool fast, int map, bool setup); /* a match with the shell's seats on map; setup: the setup card first */
void th_game_tick(th_game *g);                           /* one fixed tick of play */
const th_state *th_game_state(const th_game *g);
bool th_game_is_cpu(const th_game *g, int seat);
bool th_game_any_person(const th_game *g);
int th_game_target_of(const th_game *g, bk_move m);      /* the target a move or plaque code stands on now, -1 none */
/* the plaque layout: where plaque i of n sits (the right of the table, one or two columns) */
t3_vec3 th_opt_at(int i, int n, int cols);

#endif
