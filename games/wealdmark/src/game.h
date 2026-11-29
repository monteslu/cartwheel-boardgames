/* Wealdmark: the match. The kit's bk_match plays the rules; this file adds the seats (people on pads, hot seats,
 * CPUs through bk_cpu), the one cursor every seat drives with the same actions, and the pointer (recorded picks).
 *
 * A decision is a short path of choices on the table:
 *   - laying the tile: a lit spot, then (when more than one way round fits there) one of the lit turns around it;
 *     a spot with one way round lays the tile at once;
 *   - the warden: a lit place on the tile just laid (a lane, a town, a chapel, a meadow), or "no warden" beside it.
 * Each step offers only choices some legal move continues with. Back steps out of a choice, and in the warden step
 * takes the tile back up. The CPU walks the same path pressing the same actions. Everything runs in fixed_update and
 * reads actions only, so a replay of the input recording plays the same match. */
#ifndef WEALDMARK_GAME_H
#define WEALDMARK_GAME_H

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/render3d.h"
#include "cpu.h"
#include "rules.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_OK, A_BACK, A_HELP, A_TURN_L, A_TURN_R, A_COUNT };

/* what a choice on the table is */
enum { TG_CELL = 1, TG_TURN, TG_SEG, TG_HOME, TG_BACK };
static inline int tg_id(int kind, int index) { return kind << 12 | index; }
static inline int tg_kind(int id) { return id >> 12; }
static inline int tg_index(int id) { return id & 0xfff; }

#define MG_MAX_TARGETS 200
#define MG_STEPS 2

typedef struct mg_game {
  int players;
  int cpu_level[BK_MAX_SEATS]; /* -1 a person */
  uint64_t seed;
  bool fast;
  bk_game rules;
  bk_match *match;
  int turn;                    /* the seat to move */
  int path[MG_STEPS], plen;    /* the choices made toward this decision */
  int target[MG_MAX_TARGETS];  /* the choices offered now (tg ids) */
  t3_vec3 target_at[MG_MAX_TARGETS];
  int ntargets;
  bool targets_dirty;
  bk_select *sel;
  cw_node logic_cam;           /* the camera the cursor hops by: set from the state each tick (the shown one eases to it) */
  int log_seen;
  int wait;                    /* ticks before anyone may choose (a tile landing, features scoring) */
  bk_cpu *cpu[BK_MAX_SEATS];
  int resume_id;               /* a choice stepped back out of: the cursor returns to it */
  float win_cx, win_cy;        /* the middle of the window of land the camera shows (tiles), when the land outgrows it */
  t3_vec3 cam_eye, cam_at;
  int pref_rot;                /* the turn the ghost shows on a spot (the last one chosen, else the first that fits) */
  bool help;
  bool over;
  int ticks;
  cw_action act[A_COUNT];
  char caption[112];           /* what just happened, in words */
  int caption_age;
  int32_t moves_by[BK_MAX_SEATS], cpu_moves, pointer_picks, undos;
  int32_t person_kinds[6];     /* moves people made: 0 a tile laid at once, 1 a tile laid after turning it, 2 a warden,
                                * 3 no warden, 4 a tile taken back, 5 a turn by the shoulder buttons */
  int32_t person_wardens;      /* warden places people used (bit per WM_SEG_*) */
} mg_game;

void mg_actions_init(mg_game *g);
/* a new match: players 2..4, each seat's CPU level (-1 a person), the game seed */
void mg_start(mg_game *g, int players, const int *cpu_level, uint64_t seed, bool fast, cw_node logic_cam);
void mg_free(mg_game *g);
void mg_tick(mg_game *g);
/* once per rendered frame: the pointer's hover for the seat to move (a person) */
void mg_pointer(mg_game *g, cw_tree *t);
const wm_state *mg_state(const mg_game *g);
bool mg_busy(const mg_game *g);
bool mg_seat_is_cpu(const mg_game *g, int seat);
/* the choice under the cursor (tg id), -1 none */
int mg_cursor_id(const mg_game *g);
/* the tile the ghost shows: a spot and a turn (false: none now) */
bool mg_ghost_tile(const mg_game *g, int *x, int *y, int *rot);
/* the warden spot the ghost shows (segment of the tile just laid, -1 none) */
int mg_ghost_seg(const mg_game *g);
const char *mg_seat_name(int seat);
/* where a choice stands on the table */
t3_vec3 mg_target_point(const mg_game *g, int id);
/* the camera pose that frames the land in the window (x0, y0, w, h) in table cells: w, h of 0 frame all of it */
void mg_frame_pose(const wm_state *s, float wx0, float wy0, float ww, float wh, t3_vec3 *eye, t3_vec3 *at);
/* the pose the match frames now (it follows the cursor over a large land); both cameras use it */
void mg_camera_pose(const mg_game *g, t3_vec3 *eye, t3_vec3 *at);
#define MG_VIEW_W 9.0f /* the most land shown across, and down, in tiles (beyond it the camera follows the play) */
#define MG_VIEW_H 6.2f
/* how many turns fit at a spot (a bit per turn) */
unsigned mg_turns_at(const mg_game *g, int x, int y);

/* table units: a tile is 1 across; cell (x, y) spans x..x+1 by y..y+1 on the table's x/z plane, centred on the
 * middle cell */
static inline t3_vec3 mg_table(float x, float y, float h) { return (t3_vec3){ x - (WM_GW / 2 + 0.5f), h, y - (WM_GW / 2 + 0.5f) }; }
#define MG_TILE_H 0.14f

#endif
