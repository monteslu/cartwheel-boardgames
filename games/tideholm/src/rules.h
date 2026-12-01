/* Tideholm rules: settle a windswept island of hexes, three or four players. Pure (a bk_game); no engine calls but
 * cw_rng and cw_hash.
 *
 * The island: 19 land hexes grown at random inside a 37-cell sea (radius 3) each game: four pinewoods (timber),
 * three clay pits (clay), four kelp shallows (kelp), four salt flats (salt), three basalt cliffs (basalt) and one
 * dune that yields nothing. Number tokens 2 to 12 (no 7) lie on the land, a 6 or 8 never beside another 6 or 8.
 * Nine harbours sit on the coast: four trade any three of a kind for one, five trade two of their own kind for one.
 *
 * Setup: in seat order each places a hamlet on a corner and a path on one of its edges, then again in reverse order;
 * the second hamlet takes one card from each land around it. No two buildings on neighbouring corners, ever.
 *
 * A turn: roll two dice (a Privateer chart may be played first). Every land with that number yields its card to each
 * hamlet on its corners (two to a town), unless the corsair sits on it. A 7 yields nothing: everyone holding more
 * than seven cards gives back half (rounded down, one card at a time), then the roller moves the corsair to another
 * land and takes a random card from one player with a building there. Then, in any order: build a path (timber and
 * clay), a hamlet (timber, clay, kelp, salt; joined to your paths), a town over your hamlet (two salt, three basalt),
 * draw a chart (kelp, salt, basalt); trade with the bank (four of a kind for one, three or two at your harbours);
 * offer a trade to one other player (up to two offers a turn, a player who turns you down is not asked again this
 * turn); play one chart (not one drawn this turn); end the turn.
 *
 * Charts (25): Privateer x14 (move the corsair and take a card), Causeway x2 (two free paths), Bounty x2 (take any two
 * cards from the bank), Levy x2 (name a resource, everyone gives you all of theirs), Landmark x5 (a point).
 * Points: hamlet 1, town 2, Landmark 1, Longest Path 2 (the longest unbroken run of five or more paths), Largest Fleet
 * 2 (three or more Privateers played, the most). The first to 10 points on their own turn wins.
 *
 * Open hands: every card a player holds, resources and charts alike, is shown face up. The corsair's steal is still a
 * random card from the chosen player. */
#ifndef TH_RULES_H
#define TH_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define TH_MAX_PLAYERS 4
#define TH_RADIUS 3
#define TH_CELLS 37
#define TH_LAND 19
#define TH_MAXV 100
#define TH_MAXE 140
#define TH_RES 5
#define TH_CHARTS 5
#define TH_HARBOURS 9
#define TH_WIN 10
#define TH_PATHS 15
#define TH_HAMLETS 5
#define TH_TOWNS 4
#define TH_BANK 19
#define TH_HAND_LIMIT 7
#define TH_MAX_OFFERS 2
#define TH_TURN_CAP 800 /* a safety stop: never reached in tests (the rules test checks every game ends by points) */

enum { TH_R_TIMBER, TH_R_CLAY, TH_R_KELP, TH_R_SALT, TH_R_BASALT };
/* terrain: 0 sea, 1 + resource for the five lands, 6 dunes */
enum { TH_T_SEA = 0, TH_T_DUNES = 6 };
enum { TH_C_PRIVATEER, TH_C_CAUSEWAY, TH_C_BOUNTY, TH_C_LEVY, TH_C_LANDMARK };
enum { TH_B_NONE, TH_B_HAMLET, TH_B_TOWN };

enum {
  TH_PH_SETUP_HAMLET, TH_PH_SETUP_PATH, TH_PH_ROLL, TH_PH_DICE, TH_PH_DISCARD, TH_PH_CORSAIR, TH_PH_STEAL, TH_PH_TAKE,
  TH_PH_MAIN, TH_PH_REPLY, TH_PH_DRAW, TH_PH_FREE_PATH, TH_PH_PICK, TH_PH_OVER,
};

/* move kinds (field 0 of a move) */
enum {
  TH_MV_NONE,
  TH_MV_HAMLET,   /* a: vertex (setup or main) */
  TH_MV_PATH,     /* a: edge (setup, main or a free path) */
  TH_MV_TOWN,     /* a: vertex */
  TH_MV_ROLL,
  TH_MV_END,
  TH_MV_BUY,      /* draw a chart */
  TH_MV_PLAY,     /* a: chart kind */
  TH_MV_BANK,     /* a: resource given, b: resource taken */
  TH_MV_OFFER,    /* a: the seat asked; give and get counts packed above */
  TH_MV_ACCEPT,
  TH_MV_DECLINE,
  TH_MV_DISCARD,  /* a: resource */
  TH_MV_CORSAIR,  /* a: cell */
  TH_MV_STEAL,    /* a: seat */
  TH_MV_PICK,     /* a: resource (Bounty or Levy) */
  TH_MV_KINDS,
  /* chance outcomes */
  TH_MV_DICE = 40, /* a: the sum */
  TH_MV_CARD,      /* a: chart kind drawn */
  TH_MV_TAKEN,     /* a: resource taken by the corsair */
};

static inline bk_move th_mv(int kind, int a, int b) { return bk_move_pack(kind, a, b, 0, 0, 0, 0, 0); }
static inline int th_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int th_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int th_mv_b(bk_move m) { return bk_move_field(m, 2); }
/* an offer: the seat asked, then 4 bits a resource of what is given and what is wanted */
bk_move th_mv_offer(int to, const int8_t give[TH_RES], const int8_t get[TH_RES]);
void th_offer_parts(bk_move m, int8_t give[TH_RES], int8_t get[TH_RES]);

typedef struct th_player {
  int8_t res[TH_RES];
  int8_t charts[TH_CHARTS];  /* held, face up (Landmarks stay held: each is a point) */
  int8_t fresh[TH_CHARTS];   /* drawn this turn (not playable until the next) */
  int8_t played_privateers;
  int8_t paths_left, hamlets_left, towns_left;
  int8_t path_len;           /* the longest unbroken run */
  int8_t discard;            /* cards still to give back after a 7 */
  int8_t pad[2];
} th_player;

typedef struct th_state {
  uint8_t terrain[TH_CELLS];
  uint8_t number[TH_CELLS];
  uint8_t harbour[TH_MAXV];        /* 0 none, 1 any three for one, 2 + r two of resource r for one */
  uint8_t harbour_edge[TH_HARBOURS];
  uint8_t harbour_kind[TH_HARBOURS];
  uint8_t vbuild[TH_MAXV];         /* TH_B_* */
  int8_t vowner[TH_MAXV];
  int8_t eowner[TH_MAXE];
  int8_t bank[TH_RES];
  int8_t deck[TH_CHARTS];
  th_player p[TH_MAX_PLAYERS];
  int8_t players, phase, turn, corsair;
  int8_t setup_step, setup_vertex;  /* the setup's place in its snake order; the hamlet just placed */
  int8_t dice;                      /* the last roll's sum (0 none yet) */
  int8_t roller;                    /* whose roll the discards follow */
  int8_t back_phase;                /* where the corsair returns: ROLL (a Privateer before rolling) or MAIN */
  int8_t steal_from;                /* the seat the corsair takes from */
  int8_t last_taken;                /* the resource last taken by the corsair (-1 none) */
  int8_t chart_played, offers_made, declined; /* this turn: a chart played, offers made, seats that declined (bits) */
  int8_t offer_to;
  int8_t offer_give[TH_RES], offer_get[TH_RES];
  int8_t free_paths, picks, pick_kind;        /* Causeway paths left; Bounty or Levy picks left and which */
  int8_t longest, fleet;            /* the seat holding Longest Path / Largest Fleet (-1 none) */
  int8_t winner;                    /* -1 until over */
  int8_t last_offer_result;         /* 1 accepted, 2 declined (the view's word on the last offer), 0 none */
  int8_t map;                       /* the island's map (TH_MAP_*) */
  int8_t pad[1];
  int32_t turns, moves;
} th_state;

/* ── the island's fixed geometry (the 37-cell sea; land is the state's terrain) ── */
typedef struct th_geo {
  int nv, ne;
  int8_t cell_q[TH_CELLS], cell_r[TH_CELLS];
  int16_t cell_v[TH_CELLS][6], cell_e[TH_CELLS][6];  /* corners and sides, corner i at 60 i - 30 degrees */
  int8_t v_cell[TH_MAXV][3];                         /* cells a corner touches (-1: off the sea) */
  int16_t v_nbr[TH_MAXV][3], v_edge[TH_MAXV][3];      /* neighbouring corners and the edges to them (-1 none) */
  int16_t e_v[TH_MAXE][2];
  int8_t e_cell[TH_MAXE][2];                         /* the cells either side (-1 off the sea) */
  int16_t vx2[TH_MAXV], vz2[TH_MAXV];                 /* corner positions: x in sqrt(3)/2 units, z in half units */
} th_geo;
const th_geo *th_geometry(void);
/* world positions (hex size 1, pointy, centre cell at the origin, z toward the players) */
void th_cell_xz(int cell, float *x, float *z);
void th_vert_xz(int v, float *x, float *z);
void th_edge_xz(int e, float *x, float *z, float *yaw);

extern const char *const TH_RES_NAMES[TH_RES];
extern const char *const TH_TERRAIN_NAMES[7];
extern const char *const TH_CHART_NAMES[TH_CHARTS];
/* What each chart does, as data the rules play it by (and its words are made from, th_chart_rule) */
typedef struct th_chart_def {
  int8_t corsair;    /* sail the corsair and take a card (a Privateer: counts toward the fleet) */
  int8_t free_paths; /* paths laid free */
  int8_t picks;      /* cards taken from the bank */
  int8_t levy;       /* name a kind: every other player hands over all of theirs */
  int8_t points;     /* points while held */
} th_chart_def;
extern const th_chart_def TH_CHART_DEFS[TH_CHARTS];
#define TH_BANK_RATIO 4    /* the bank: four of a kind for one */
#define TH_HARBOUR_ANY 3   /* an any-good harbour: three of a kind for one */
#define TH_HARBOUR_ONE 2   /* a harbour of one good: two of it for one */
#define TH_FLEET_MIN 3     /* Privateers played for Largest Fleet */
#define TH_FLEET_POINTS 2
#define TH_LONGEST_MIN 5   /* paths in a run for Longest Path */
#define TH_LONGEST_POINTS 2
/* a chart's rule in words, every number from TH_CHART_DEFS ("Sail the corsair ...") */
void th_chart_rule(int chart, char *buf, size_t cap);
/* a harbour's trade in words, from the ratio the rules charge (kind 1: any three; 2..6: two of that good) */
void th_harbour_rule(int kind, char *buf, size_t cap);
extern const int8_t TH_COST_PATH[TH_RES], TH_COST_HAMLET[TH_RES], TH_COST_TOWN[TH_RES], TH_COST_CHART[TH_RES];

extern const bk_game TH_RULES[TH_MAX_PLAYERS + 1]; /* by player count (3 and 4) */

/* The maps. A map is data: which of the 37 cells are land (the rest is sea) and the coastal sides its harbours may
 * take, in order; the setup deals the lands, numbers and harbour kinds onto it the same way for every map.
 *   TH_MAP_WILD     a coast grown at random each game (19 land cells inside the 37-cell sea)
 *   TH_MAP_CLASSIC  the large hexagon of 19 land cells in rows of 3-4-5-4-3, nine harbours evenly round its coast */
enum { TH_MAP_WILD, TH_MAP_CLASSIC, TH_MAPS };
#define TH_MAP_DEFAULT TH_MAP_CLASSIC
typedef struct th_map {
  const char *key, *name, *blurb;
  /* mark land cells (terrain 255) in s->terrain; rng for a map dealt at random */
  void (*land)(th_state *s, cw_rng *rng);
  /* the coastal sides harbours may take, best first; count. A slot whose corners touch a harbour already placed is
   * skipped while others remain */
  int (*harbour_slots)(const th_state *s, cw_rng *rng, int *out, int cap);
} th_map;
extern const th_map TH_MAP_DEFS[TH_MAPS];
void th_setup(th_state *s, int players, uint64_t seed, int map);
int th_turn(const th_state *s);       /* the seat to decide, BK_CHANCE, or -1 over */
int th_points(const th_state *s, int seat);
int th_cards(const th_state *s, int seat);
int th_ratio(const th_state *s, int seat, int res); /* the bank trade rate for this seat */
int th_pips(int number);              /* dots on a token: 6 - |7 - n| */
bool th_land(const th_state *s, int cell);
bool th_vertex_land(const th_state *s, int v);
bool th_edge_land(const th_state *s, int e);
bool th_can_afford(const th_state *s, int seat, const int8_t cost[TH_RES]);
bool th_hamlet_ok(const th_state *s, int seat, int v, bool setup); /* the place (not the cost) */
bool th_path_ok(const th_state *s, int seat, int e);               /* the place (not the cost) */
int th_longest_path(const th_state *s, int seat);
/* an offer anyone may make now (the match's legality check for offers outside the listed ones) */
bool th_offer_ok(const th_state *s, bk_move m);
bool th_legal(const void *state, bk_move m, void *user);  /* bk_match_set_legal */
/* the victims the corsair may take from at its cell */
int th_victims(const th_state *s, int seat, int cell, int8_t *out);
/* a move's value for the cursor's start (higher first): the rules' own guess, cheap */
float th_move_value(const th_state *s, bk_move m);
/* the CPU levels: minimax over th's evaluate, deeper and with fewer mistakes as the level rises */
void th_cpu_options(int level, cw_search_options *o);
/* each seat's value (the CPU's evaluate, before the lead term): for tests and the trade check */
float th_seat_value(const th_state *s, int seat);
/* a short description of a move for logs and failures */
void th_move_label(const th_state *s, bk_move m, char *buf, int cap);
/* the newcomer test seat's nudge toward kinds of move it has not made yet (done: kinds made so far) */
float th_newcomer_bonus(const th_state *s, int seat, bk_move m, const bool done[TH_MV_KINDS]);

#endif
