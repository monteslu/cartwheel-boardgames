/* Cinder Run rules: pure, a bk_game (the engine's cw_search_game). Two to four crews race three cars each down a
 * black-sand road through the ash badlands, one road section at a time.
 *
 * The road: nine lanes across (the outer two are loose cinder, the seven between them packed road) and three
 * sections of six rows in view. When a round ends with a car in the front section, the rear section falls away
 * behind (any car still on it is lost to the ash) and a new section is laid ahead (a chance draw from the section
 * layouts, some of them mirrored). The course is CR_COURSE sections; its last is the finish. Once the finish is
 * laid, the rear section falls away at the end of every round, whether anyone is near the front or not, until the
 * finish section is all that is left of the road.
 *
 * A turn: roll three movement dice (a chance node), then for each die in turn: choose the die, choose one of your
 * running cars that has not moved, choose a way (veer left, straight on, veer right: the veer is the first step).
 * The car drives that many rows forward (a Dart one more). Then you may fire: pick an enemy car in range of one of
 * your cars, roll the damage die (a chance node): 1-3 miss, 4-5 one hit, 6 two hits. Or hold fire.
 *
 * On the way a car meets: another car straight ahead (a ram: the car ahead takes the rammer's ram damage, the
 * rammer one unless it is a Hammer, and the rammer stops behind it); a car in the cell it veers into (a sideswipe:
 * that car is shoved one more lane over and takes a hit; shoved off the road's edge it is wrecked; with no room it
 * takes a second hit instead and the rammer stays where it was); a boulder or a burning wreck (a crash: one hit,
 * and the car stops before it); an ash slick (the car spins and stops on it); a lava vent (one hit, and on it goes);
 * loose cinder (each step there costs two). A car with no hull left is wrecked and burns where it stopped, a wall
 * for everyone behind.
 *
 * Points: a car across the finish line scores 10, 8, 6, 5, 4, 3 in the order cars cross, 2 after that; wrecking a rival
 * car scores 3. A crew with every car wrecked or lost is knocked out; when only one crew is left in the race it
 * scores 5 for being the last crew standing and the race ends. The race also ends when no car is left running.
 * Most points wins; then most cars across the line; then it is a draw.
 *
 * A crew with no car running (knocked out, or every car home) still takes its turns from the ridge: it rolls a
 * boulder down onto one lane of the road three rows ahead of the race's leading car (or passes). A car that hits
 * that boulder gives the crew 1 point (3 if the crash wrecks it).
 *
 * The state is flat and memcpy-able; layouts are drawn when a section is laid, never decided early. */
#ifndef CR_RULES_H
#define CR_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define CR_LANES 9        /* 0 and 8 loose cinder, 1..7 road */
#define CR_SEC_ROWS 6
#define CR_SECS 3         /* sections in view */
#define CR_ROWS (CR_SEC_ROWS * CR_SECS)
#define CR_COURSE 6       /* sections in the whole course: the start, four drawn, the finish */
#define CR_CARS_PER 3
#define CR_MAX_TEAMS 4
#define CR_MAX_CARS (CR_CARS_PER * CR_MAX_TEAMS)
#define CR_DICE 3
#define CR_LAYOUTS 10     /* drawn section layouts (each also mirrored) */
#define CR_MAX_ROUNDS 40
#define CR_PATH_MAX 12
#define CR_TAILWIND 2     /* the ash wind at the back: a car starting in the rear section drives this much further */

/* terrain cells */
enum { CR_T_ROAD, CR_T_CINDER, CR_T_ROCK, CR_T_SLICK, CR_T_VENT, CR_T_WRECK, CR_T_VOID, CR_T_FINISH };
/* a terrain byte: the kind in the low 4 bits, a boulder's dropper + 1 in the high 4 */
#define CR_TKIND(b) ((b) & 15)
#define CR_TOWNER(b) (((b) >> 4) - 1)

/* car kinds: the slot in a crew */
enum { CR_DART, CR_HAMMER, CR_STING };
/* car states */
enum { CR_RUN, CR_WRECKED, CR_LOST, CR_HOME };

/* phases */
enum { CR_P_SETUP, CR_P_ROLL, CR_P_DIE, CR_P_CAR, CR_P_PATH, CR_P_ATTACK, CR_P_DAMAGE, CR_P_ROCK, CR_P_SECTION, CR_P_OVER };

/* move kinds (field 0 of a move) */
enum { CR_M_DIE = 1, CR_M_CAR, CR_M_PATH, CR_M_TARGET, CR_M_HOLD, CR_M_ROCK, CR_M_PASS,
       CR_M_ROLL = 10, CR_M_DAMAGE, CR_M_SECTION };
#define CR_MV(kind, a, b, c) bk_move_pack((kind), (a), (b), (c), 0, 0, 0, 0)
#define CR_MV_KIND(m) bk_move_field((m), 0)
#define CR_MV_A(m) bk_move_field((m), 1)
#define CR_MV_B(m) bk_move_field((m), 2)
#define CR_MV_C(m) bk_move_field((m), 3)

/* a cell of a drive: what happened there (the view animates it) */
enum { CR_E_NONE, CR_E_SLICK, CR_E_VENT, CR_E_HOME };
/* what stopped a drive against something: the bump */
enum { CR_B_NONE, CR_B_RAM, CR_B_SWIPE, CR_B_PINNED, CR_B_SHOVED_OFF, CR_B_CRASH, CR_B_EDGE, CR_B_STUCK };

typedef struct cr_car {
  int8_t row, lane;   /* row 0 is the rear of the road in view */
  int8_t hull, state; /* state: CR_RUN .. */
  int8_t moved, kind, team, by; /* by: the crew that wrecked it (-1 none); for a car home, its place in the finish order */
} cr_car;

/* a drive (the last one, for the view; or a preview): the cells the car occupies in turn (the first its start, the
 * last where it stops; a car home ends one row past the road) and what stopped it */
typedef struct cr_drive {
  int8_t car, n, steer, value;
  int8_t row[CR_PATH_MAX], lane[CR_PATH_MAX], event[CR_PATH_MAX];
  int8_t bump, bump_row, bump_lane;          /* CR_B_*; the cell it bumped */
  int8_t hit_car, hit_to_lane, hit_damage;   /* the car it rammed or shoved (-1 none), shoved to this lane */
  int8_t self_damage, home, wrecked_self, wrecked_hit, rock_owner, pad;
} cr_drive;

typedef struct cr_state {
  uint8_t terrain[CR_ROWS][CR_LANES];
  cr_car car[CR_MAX_CARS];
  cr_drive drive;
  int32_t points[CR_MAX_TEAMS];
  int32_t wrecks[CR_MAX_TEAMS], home_n[CR_MAX_TEAMS], rock_hits[CR_MAX_TEAMS];
  int8_t dice[CR_DICE], die_used[CR_DICE];
  int8_t teams, phase, round, order_i;   /* order_i: 0..teams-1 within the round */
  int8_t team;                           /* the crew to move */
  int8_t die, pick_car;                  /* the die and car chosen this step (-1 none) */
  int8_t target, shooter;                /* the attack chosen */
  int8_t placed;                         /* sections of the course laid so far */
  int8_t finish_laid, front_row;         /* front_row: the last row of road (17 until the finish starts falling away) */
  int8_t homes;                          /* cars home so far (the finish order) */
  int8_t last_face, last_rock_row, last_rock_lane, last_standing;
  int8_t section_layout[CR_SECS];        /* each slot's layout (for the view's dressing): -1 start, -2 finish, else id*2+mirror */
  int8_t scrolls, pending_scroll;           /* pending_scroll: the round is over and the road falls away at the next draw */
  int32_t moves;                         /* decisions played */
  int32_t events;                        /* a running count the view watches */
} cr_state;

extern const bk_game CR_RULES2, CR_RULES3, CR_RULES4;
const bk_game *cr_rules(int teams);
void cr_setup(cr_state *s, int teams);

int cr_turn(const cr_state *s);
bool cr_over(const cr_state *s);
/* the winning crew, CR_DRAW for a draw, -1 while not over */
#define CR_DRAW 9
int cr_winner(const cr_state *s);
int cr_hull_max(int kind);
int cr_range(int kind);
int cr_running(const cr_state *s, int team);
/* the dice faces this die value moves a car of this kind */
int cr_reach(int kind, int value);
/* the hits a ram deals and the rammer takes, the steps a cell costs, the hits a damage die face does; a crash into a
 * boulder or a wreck, and crossing a lava vent, cost the car these hits */
int cr_ram_damage(int kind);
int cr_ram_self(int kind);
int cr_step_cost(int terrain);
int cr_shot_hits(int face);
#define CR_CRASH_HITS 1
#define CR_VENT_HITS 1
/* points: a car across the line by its place in the finish order (0 first), a rival car wrecked, the last crew
 * standing, a boulder from the ridge that a car hits (a wreck it causes scores as a wreck) */
int cr_home_points(int place);
#define CR_WRECK_POINTS 3
#define CR_LAST_POINTS 5
#define CR_ROCK_POINTS 1
/* the outcome of driving car c with value v and steer s from state s (nothing changed): fills *d; returns false when
 * the veer would leave the road's edge (illegal) */
bool cr_simulate(const cr_state *s, int car, int value, int steer, cr_drive *d);
/* the cell a crew's boulder in this lane would land on (-1: none, the lane is full) */
int cr_rock_row(const cr_state *s, int lane);
/* the car a crew would fire with at target t (-1: out of range) */
int cr_shooter(const cr_state *s, int team, int target);
uint64_t cr_hash(const cr_state *s);
/* the CPU's search options for a level (0 Easy .. 2 Hard), seeded */
void cr_cpu_options(int level, uint64_t seed, cw_search_options *o);
/* a short label for a move (logs, tests) */
void cr_move_label(const cr_state *s, bk_move m, char *buf, int cap);

/* the section layouts (rows x road lanes 1..7), for the rules and the view's legend */
extern const char *const CR_LAYOUT[CR_LAYOUTS][CR_SEC_ROWS];

#endif
