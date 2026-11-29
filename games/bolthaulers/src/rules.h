/* Bolt Haulers: the rules, pure and headless (bk_game.h).
 *
 * Two to four salvage crews bolt freighters together from scrap modules, then fly them along the route and sell
 * what is left at the far end. Three rounds, each with a bigger hull frame. Most credits after round three wins.
 *
 * BUILD. Module tiles lie face up in the yard (BH_YARD slots, refilled from the scrap bag by chance). In turn
 * order each crew that is still building takes one tile (a decision) and then bolts it to its hull (a second
 * decision: a frame cell and a quarter turn) or throws it on the scrap heap. A tile must join the hull on at least
 * one side, and every side it shares with a neighbour must agree: smooth meets smooth, a clamp meets the same
 * clamp or a universal port. Thrusters point their nozzles backward, cannons their barrels any way, and the cell
 * past a nozzle or a barrel stays open. A crew whose hull has a thruster and a third of its frame filled may lock it
 * instead of taking a tile; the order crews lock in
 * is the order they launch in (first locked flies first). When only one crew is still building it gets BH_CATCHUP
 * more turns, then it locks too.
 *
 * FLIGHT. Every bunk fills with two crew, every battery with its charges. Route cards come up one at a time
 * (chance) and resolve for the crews in flight order:
 *   Clear lanes     each hauler moves ahead by its thrust (a crew may spend charges on twin thrusters); no thrust
 *                   at all and it drops out of the run.
 *   Rock squalls    rocks fly in from a side down a line rolled on two dice: a pebble glances off a smooth side and
 *                   knocks off a tile with an open clamp unless a charged deflector covers that side; a boulder
 *                   knocks off the first tile it meets unless a cannon on that line points at it (a twin cannon
 *                   needs a charge).
 *   Raiders and     a firepower check in order: beat them and you may take their bounty (and lose days); lose and
 *   press gangs     the raiders shoot at you (rolled lines, as rocks) or the press gang takes crew.
 *   Depots          the first crew with enough hands may strip it for cargo, losing days.
 *   Hulks           the first crew with more hands than it needs may trade crew for credits, losing days.
 *   Moons           each crew in order may land on a free moon, load its cargo and lose days.
 *   Fog             every hauler loses one day per open clamp.
 *   Fever           every crewed module joined to another crewed module loses one crew.
 * A tile knocked off can split the hull: whatever is no longer joined to the cockpit drifts away. A hauler whose
 * cockpit is lost, or whose crew is gone, drops out of the run.
 *
 * PAYDAY at the end of each round: a finish bonus by place (haulers still flying), a bonus for the tidiest hull
 * (fewest open clamps), cargo sold (half for a hauler out of the run), one credit lost per tile lost.
 *
 * Every random event is a chance node (turn() == BK_CHANCE) listed through outcomes(): a yard refill from the
 * bag's counts, a route card from what is left of the round's deck, a line rolled on two dice. */
#ifndef BH_RULES_H
#define BH_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_pieces.h"

#define BH_W 7            /* frame columns */
#define BH_H 5            /* frame rows (row 0 is the bow, the far side of the board) */
#define BH_CELLS (BH_W * BH_H)
#define BH_COCKPIT_CELL (2 * BH_W + 3)
#define BH_YARD 8         /* face-up tiles */
#define BH_ROUNDS 3
#define BH_CATCHUP 3      /* turns the last builder gets */
#define BH_NONE 0xff
#define BH_GOODS 4        /* cargo kinds: 0 ore (1 credit), 1 grain (2), 2 fuel (3), 3 relics (4) */
#define BH_MAX_PLANETS 4
#define BH_MAX_SHOTS 4

/* sides (and the directions rocks come from) */
enum { BH_N = 0, BH_E, BH_S, BH_WEST };
/* clamp kinds on a side */
enum { BH_SMOOTH = 0, BH_ONE, BH_TWO, BH_UNI };

/* tile kinds */
enum {
  BH_K_COCKPIT = 0, BH_K_CABIN, BH_K_ENGINE, BH_K_ENGINE2, BH_K_CANNON, BH_K_CANNON2, BH_K_SHIELD, BH_K_BATTERY,
  BH_K_HOLD, BH_K_GIRDER, BH_KINDS
};

typedef struct bh_design {
  uint8_t kind;
  uint8_t side[4]; /* clamps N, E, S, W at turn 0 (a nozzle or barrel side is smooth) */
  uint8_t cap;     /* crew bunks, battery charges, cargo slots */
  uint8_t count;   /* copies in the bag */
} bh_design;

#define BH_DESIGNS 48
extern const bh_design bh_designs[BH_DESIGNS];
#define BH_D_COCKPIT 0 /* the cockpit every hull starts from (never in the bag) */

/* route cards */
enum { BH_C_CLEAR = 0, BH_C_ROCKS, BH_C_RAIDERS, BH_C_PRESS, BH_C_DEPOT, BH_C_HULK, BH_C_MOONS, BH_C_FOG, BH_C_FEVER, BH_CTYPES };
#define BH_SHOT_BIG 4 /* a shot: bits 0..1 the side it comes from, BH_SHOT_BIG a boulder or a heavy shot */
typedef struct bh_card {
  uint8_t type;
  uint8_t round_mask;  /* bit r: in round r's deck */
  uint8_t strength;    /* raiders / press gang firepower; depot / hulk crew needed */
  uint8_t reward;      /* credits */
  uint8_t days;        /* days lost by a crew that takes the reward, docks or lands */
  uint8_t penalty;     /* press gang: crew taken */
  uint8_t nshots;
  uint8_t shot[BH_MAX_SHOTS];
  uint8_t nmoons;      /* moons; a depot's cargo is moon 0 */
  uint8_t goods[BH_MAX_PLANETS][BH_GOODS]; /* cargo counts per kind */
  const char *name;
} bh_card;
#define BH_NCARDS 30
extern const bh_card bh_cards[BH_NCARDS];

/* phases */
enum {
  BH_P_PICK = 0, /* a builder takes a yard tile or locks */
  BH_P_PLACE,    /* the builder bolts the tile on or scraps it */
  BH_P_REFILL,   /* chance: a yard slot refills */
  BH_P_DRAW,     /* chance: the next route card */
  BH_P_DECIDE,   /* a crew decides about the card (fl_ask) */
  BH_P_ROLL,     /* chance: the line of the next rock or shot */
  BH_P_OVER
};
/* what a BH_P_DECIDE decision is about */
enum { BH_ASK_NONE = 0, BH_ASK_THRUST, BH_ASK_FIRE, BH_ASK_TAKE, BH_ASK_DEFEND, BH_ASK_MOON };

/* moves: field 0 the kind */
enum {
  BH_MV_PICK = 1,  /* f1 yard slot */
  BH_MV_PASS,      /* lock the hull */
  BH_MV_PLACE,     /* f1 cell, f2 quarter turns clockwise 0..3 */
  BH_MV_SCRAP,     /* the held tile goes on the scrap heap */
  BH_MV_CHARGE,    /* f1 how many twin modules to charge */
  BH_MV_YES,       /* take the bounty / dock / raise the deflector or fire the twin cannon */
  BH_MV_NO,
  BH_MV_MOON,      /* f1 moon */
  BH_MV_TILE = 20, /* chance: f1 design to the yard */
  BH_MV_CARD,      /* chance: f1 card */
  BH_MV_LINE,      /* chance: f1 dice total 2..12 */
};
static inline bk_move bh_mv(int kind, int a, int b) { return bk_move_pack(kind, a, b, 0, 0, 0, 0, 0); }
static inline int bh_mv_kind(bk_move m) { return bk_move_field(m, 0); }

typedef struct bh_cell {
  uint8_t design; /* BH_NONE empty */
  uint8_t turn;   /* 0..3 */
  uint8_t crew, charge;
  uint8_t cargo[3]; /* goods kind + 1 per slot, 0 empty */
  uint8_t pad;
} bh_cell;

/* why a hauler left the run */
enum { BH_OUT_NONE = 0, BH_OUT_THRUST, BH_OUT_COCKPIT, BH_OUT_CREW };

typedef struct bh_seat {
  bh_cell cell[BH_CELLS];
  int16_t credits;
  int16_t pos;        /* days along the route */
  uint8_t locked;     /* build: the hull is locked */
  uint8_t lock_rank;  /* the order it locked in (0 first) */
  uint8_t flying;     /* flight: still in the run */
  uint8_t lost;       /* tiles lost this round */
  uint8_t turns;      /* build turns taken this round */
  uint8_t catchup;    /* catch-up turns left, BH_NONE when not granted */
  uint8_t out;        /* BH_OUT_* */
  uint8_t loser;      /* this card: lost the fight (shots to come), or landed on a moon */
  uint8_t hit_kind, hit_cell, hit_serial, pad; /* the last rock or shot at this hull (view): BH_HIT_*, the cell, a count */
  int16_t pay_place, pay_tidy, pay_cargo, pay_lost; /* the last payday, by part (view) */
} bh_seat;

typedef struct bh_state {
  uint8_t players, round, phase, seat;
  uint8_t held, held_slot, refill_slot, nlocked;
  uint8_t yard[BH_YARD];
  uint8_t bag[BH_DESIGNS];
  uint8_t deck[BH_NCARDS];        /* 1: still in this round's deck */
  uint8_t cards_left;             /* route cards still to come this round */
  uint8_t order[BK_MAX_SEATS];    /* flight order, leader first */
  uint8_t card;                   /* the card in play, BH_NONE */
  uint8_t ask, fl_sub, fl_i, fl_shot, fl_line, fl_moons, fl_cell; /* where the card's resolution stands */
  uint8_t opening;                /* the yard is filling at the start of a round */
  uint8_t shot_serial;            /* counts lines rolled (view) */
  uint16_t moves;                 /* decisions played */
  uint16_t knocks;                /* tiles knocked off or drifted away in the game */
  uint16_t scrapped;              /* tiles thrown on the scrap heap this round */
  bh_seat s[BK_MAX_SEATS];
} bh_state;

/* what happened to the last rock or shot (hit_kind) */
enum { BH_HIT_NONE = 0, BH_HIT_MISS, BH_HIT_GLANCE, BH_HIT_DEFLECT, BH_HIT_SHOT_DOWN, BH_HIT_KNOCK };

/* a hull's figures */
typedef struct bh_stats {
  int tiles, crew, bunks, charges, thrust1, engines2, fire_half, cannons2, cannons2_fwd, holds, cargo_value;
  int exposed, shield_mask, engines;
} bh_stats;

/* ── setup and the game ── */
void bh_new(bh_state *st, int players);
extern const bk_game BH_RULES;
/* the same rules with a CPU level's judgement of a hull (0 Easy, 1 Normal, 2 Hard); search uses it */
const bk_game *bh_rules_for_level(int level);

/* ── queries (view, tests, CPU) ── */
bool bh_in_frame(int round, int cell);
int bh_frame_cells(int round);
int bh_side_of(const bh_cell *c, int dir);           /* the clamp facing dir (BH_SMOOTH for an empty cell) */
int bh_barrel_dir(const bh_cell *c);                  /* a cannon's barrel or a thruster's nozzle direction, -1 none */
int bh_shield_covers(const bh_cell *c);               /* bitmask of directions a deflector covers, 0 none */
bool bh_can_place(const bh_state *st, int seat, int design, int cell, int turn);
int bh_place_options(const bh_state *st, int seat, int design, bk_move *out, int cap); /* PLACE moves */
void bh_hull_stats(const bh_seat *p, bh_stats *out);
int bh_exposed(const bh_seat *p);
int bh_open_cells(const bh_state *st, int seat);       /* empty frame cells the hull can still grow into */
bool bh_joined(const bh_seat *p, int a, int dir);     /* cell a and its neighbour in dir are bolted together */
int bh_good_value(int kind);
int bh_place_reward(int round, int place);           /* the finish bonus, place 0 first */
int bh_tidy_reward(int round);
int bh_route_cards(int round);
int bh_max_turns(int round);
int bh_lock_tiles(int round);                         /* tiles (cockpit included) a hull needs before it may lock */
bool bh_can_lock(const bh_state *st, int seat);       /* a thruster and bh_lock_tiles tiles */                          /* build turns a seat gets in a round before its hull locks */
/* winners as a seat bitmask once over (ties share) */
int bh_winners(const bh_state *st);
/* the seat's line for this decision ("charge 2 twin thrusters") */
void bh_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
/* the dice total's line for a side: a column (N/S) or a row (E/W), -1 when it misses the frame */
int bh_line_of(int side, int total);
/* the cell a rock or shot from side down line hits first, -1 none */
int bh_first_hit(const bh_seat *p, int side, int line);

/* the bk_game callbacks (tests) */
int bh_moves(const void *state, bk_move *out, int cap, void *user);
void bh_apply(void *state, bk_move m, void *user);
int bh_turn(const void *state, void *user);
bool bh_terminal(const void *state, void *user);
void bh_evaluate(const void *state, float *score, void *user);
int bh_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user);

#endif
