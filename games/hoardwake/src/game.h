/* Hoardwake: the match on the table. Holds the setup card's choices, the kit's match (bk_match), the CPU burglars
 * (bk_cpu over the turn planner, hw_search_game), the cursor (bk_select) and what the table shows: the rules run ahead
 * and the table follows one logged step at a time, each held for a beat so people can follow it. Every burglar is read
 * through actions alone, so a recording replays the whole match, the CPUs' presses and the pointer's picks included.
 *
 * Choosing, for a person (and the same presses for a CPU): a card in the deep row or the reserve (buy, fight or use
 * it), a room next to you on the board (walk or rune step there; a ghost burglar shows where), or a plate: take the
 * treasure, a shop's goods, end the turn. When a card lets you remove one: a card from your played cards and
 * discards, or Done. The camera stays on the whole board, so the targets' places on screen are the same on every
 * host and in a replay. */
#ifndef HG_GAME_H
#define HG_GAME_H

#include <stdbool.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/input.h"
#include "cartwheel/scene.h"
#include "rules.h"
#include "three.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_COUNT };
enum { UI_SETUP, UI_ACT, UI_TRASH };
enum { TG_ROW, TG_RES, TG_ROOM, TG_PLATE, TG_TRASH, TG_SETUP };
enum { PL_END, PL_TAKE, PL_KEY, PL_SATCHEL, PL_CROWN, PL_DONE, PL_RIVALS, PL_LEVEL, PL_BEGIN };
#define HG_MAX_TARGETS 64

typedef struct hg_target {
  int kind;     /* TG_* */
  int value;    /* row slot, card type, room, plate (PL_*) */
  int extra;    /* a setup plate's value */
  bk_move move; /* the move a confirm plays, BK_MOVE_NONE for none */
  bool on;      /* legal now */
  bool map;     /* a place on the board (its canvas point comes from the camera) */
  t3_vec3 world;
  cw_vec2 at;   /* canvas point */
} hg_target;

typedef struct hg_beat {
  hw_state before, after;
  bk_move move;
  int seat;
  int serial;
  bool chance;
} hg_beat;

typedef struct hg_game {
  bk_game rules;
  bk_game plan[3];
  bk_match *match;
  bk_cpu *cpu[HW_MAX_P];
  int level[HW_MAX_P]; /* each burglar: -1 a person, else a CPU level */
  int ctl[HW_MAX_P];   /* the input seat that plays each burglar */
  int players, seats, seat_level[HW_MAX_P];
  uint64_t seed;
  bool fast;
  bk_select *sel;
  cw_action act[A_COUNT];
  int mode, turn;
  hg_target target[HG_MAX_TARGETS];
  int ntargets;
  bool dirty;
  bk_move hint;
  int setup_rivals, setup_level;
  hw_state shown;
  int log_seen, wait;
  hg_beat beat;
  bool help, over, started;
  int ticks, cpu_moves, decisions, over_ticks;
  uint32_t kinds_played; /* move kinds a person played (bit per M_*), for the newcomer gate */
  uint64_t final_hash;
  cw_node camera;
  /* the HUD stage: 1280 x 720 units scaled by st_u and moved by (st_x, st_y) onto a canvas of cw x ch */
  float st_u, st_x, st_y, cw, ch;
} hg_game;

void hg_actions_init(hg_game *g);
/* After the lobby: seats (1..4), each -1 a person or a CPU level. One person alone sees the setup card first (unless
 * skip_setup) and plays against `rivals` CPUs of `rival_level`. */
void hg_begin(hg_game *g, int seats, const int *seat_level, int rivals, int rival_level, uint64_t seed, bool fast, bool skip_setup);
void hg_free(hg_game *g);
void hg_tick(hg_game *g);
bool hg_busy(const hg_game *g);
bool hg_cpu(const hg_game *g, int p);
int hg_cursor(const hg_game *g);
const hg_target *hg_cursor_target(const hg_game *g);
int hg_input_seat(const hg_game *g);
bk_move hg_preview(const hg_game *g);
cw_vec2 hg_project(const hg_game *g, t3_vec3 p);
cw_vec2 hg_stage(const hg_game *g, float x, float y);
cw_vec2 hg_unstage(const hg_game *g, cw_vec2 p);
void hg_set_canvas(hg_game *g, cw_vec2 canvas);
const char *hg_level_name(int level);
/* test switches: the test kit (hw_test_kit) and a table that never offers the shops (a play test's control) */
void hg_test_switches(bool kit, bool hide_shop);
bool hg_ready(const hg_game *g);
/* the camera's resting place over the whole board (the view and the game agree on it) */
void hg_camera_pose(t3_vec3 *at, t3_vec3 *look);

#endif
