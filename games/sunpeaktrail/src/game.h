/* Sunpeak Trail: the match on the table. Holds the setup card's choices, the kit's match (bk_match), the CPU
 * explorers (bk_cpu over the turn planner, sp_search_game), the cursor (bk_select) and what the table shows: the
 * rules run ahead and the table follows one logged step at a time, each held for a beat so people can follow it.
 * Every explorer is read through actions alone, so a recording replays the whole match, the CPUs' presses and the
 * pointer's picks included.
 *
 * Choosing, for a person (and the same presses for a CPU):
 *   the hand: a card (its reach glows on the map), a market or reserve card to buy, a rubble or camp hex next to
 *     you, a rockfall barrier, or one of the two end-of-turn plates;
 *   a card picked: the hexes it reaches (a ghost explorer and the path show where it goes), a barrier it opens,
 *     or Back;
 *   paying for rubble, a camp or a rockfall: a card from the hand; removing after an action: a card, or Done.
 * The camera follows the explorer to move, eased tick by tick from the table's state, so the map targets' places on
 * screen are the same on every host and in a replay. */
#ifndef SP_GAME_H
#define SP_GAME_H

#include <stdbool.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/input.h"
#include "cartwheel/scene.h"
#include "rules.h"
#include "three.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_COUNT };
enum { UI_SETUP, UI_HAND, UI_DEST, UI_PAY, UI_TRASH };
enum { TG_CARD, TG_MARKET, TG_RESERVE, TG_HEX, TG_BARRIER, TG_PLATE, TG_SETUP };
enum { PL_END, PL_KEEP, PL_BACK, PL_DONE, PL_ROUTE, PL_RIVALS, PL_LEVEL, PL_BEGIN };
#define TG_MAX_TARGETS 96

typedef struct tg_target {
  int kind;     /* TG_* */
  int value;    /* card type, hex, barrier, market place, plate (PL_*) */
  int extra;    /* a card: 1 a find beside the hand; a setup plate: its value */
  bk_move move; /* the move a confirm plays at once, BK_MOVE_NONE (a card picked for its reach, Back) */
  bool on;      /* legal now */
  bool map;     /* a place on the map (its canvas point follows the camera) */
  t3_vec3 world;
  cw_vec2 at;   /* canvas point */
} tg_target;

typedef struct tg_beat {
  sp_state before, after;
  bk_move move;
  int seat;
  int serial;
} tg_beat;

typedef struct tg_game {
  bk_game rules;
  bk_game plan[3];
  bk_match *match;
  bk_cpu *cpu[SP_MAX_P];
  int level[SP_MAX_P]; /* each explorer: -1 a person, else a CPU level */
  int ctl[SP_MAX_P];   /* the input seat that plays each explorer */
  int players, seats, seat_level[SP_MAX_P];
  uint64_t seed;
  bool fast;
  bk_select *sel;
  cw_action act[A_COUNT];
  int mode, turn;
  int chosen, chosen_tray; /* the card picked (UI_DEST) */
  tg_target target[TG_MAX_TARGETS];
  int ntargets;
  bool dirty;
  bk_move hint;
  int setup_route, setup_rivals, setup_level, route;
  sp_state shown;
  int log_seen, wait;
  tg_beat beat;
  bool help, over, started;
  int ticks, cpu_moves, decisions, over_ticks;
  uint32_t kinds_played; /* move kinds a person played (bit per M_*), for the newcomer gate */
  uint64_t final_hash;
  /* the camera, eased per tick */
  cw_node camera;
  t3_vec3 cam_at, cam_look;
  bool cam_placed;
  /* the HUD stage: 1280 x 720 units scaled by st_u and moved by (st_x, st_y) onto a canvas of cw x ch (main.c sets it
   * every frame); targets keep canvas points, so the pointer picks them where they are drawn */
  float st_u, st_x, st_y, cw, ch;
} tg_game;

void tg_actions_init(tg_game *g);
/* After the lobby: seats (1..4), each -1 a person or a CPU level. With a person the setup card shows first (unless
 * skip_setup); CPUs alone start at once on `route`. One seat alone plays against `rivals` CPUs of `rival_level`. */
void tg_begin(tg_game *g, int seats, const int *seat_level, int route, int rivals, int rival_level, uint64_t seed, bool fast,
              bool skip_setup);
void tg_free(tg_game *g);
void tg_tick(tg_game *g);
bool tg_busy(const tg_game *g);
bool tg_cpu(const tg_game *g, int p);
const sp_state *tg_state(const tg_game *g);
int tg_cursor(const tg_game *g);
const tg_target *tg_cursor_target(const tg_game *g);
int tg_input_seat(const tg_game *g);
/* the move a confirm would play now, or for a card the first it would offer (BK_MOVE_NONE) */
bk_move tg_preview(const tg_game *g);
/* the canvas point of a world point through the camera */
cw_vec2 tg_project(const tg_game *g, t3_vec3 p);
/* a HUD point (1280 x 720 units) on the canvas, and back */
cw_vec2 tg_stage(const tg_game *g, float x, float y);
cw_vec2 tg_unstage(const tg_game *g, cw_vec2 p);
void tg_set_canvas(tg_game *g, cw_vec2 canvas);
const char *tg_level_name(int level);
/* test switches: the test kit (sp_test_kit) and a table that never offers keeping the hand (a play test's control) */
void tg_test_switches(bool kit, bool hide_keep);
void tg_test_no_help(bool no_help); /* the how-to-play card starts closed */
/* a person may choose now (nothing animating, the card closed) */
bool tg_ready(const tg_game *g);

#endif
