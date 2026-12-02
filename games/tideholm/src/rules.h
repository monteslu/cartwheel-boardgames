/* Tideholm rules: settle a windswept island of hexes, three or four players. Pure (a bk_game); no engine calls but
 * cw_rng and cw_hash.
 *
 * The island (the two home maps): 19 land hexes inside a 37-cell sea (radius 3) each game: four pinewoods (timber),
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
 * The sea maps (TH_MAP_DEFS with .sea): a home island and outer islands across open water, on a 45-cell board of
 * seven rows. Everything above holds, and:
 *   Ships: a ship (timber and kelp, fifteen each) lies on a side with sea on at least one hand (between two seas, or
 *   on a coast). It joins your hamlet or town on that side's corner, or another of your ships; a line of ships is a
 *   shipping line. Ships and paths join each other only at your own hamlet or town. A coastal side takes a path or a
 *   ship, never both. A hamlet may be built at the end of a ship line (on any coast, any island).
 *   Sailing: once a turn you may move one ship at the open end of a line (an end with none of your hamlets, towns or
 *   other ships) to another place a ship could be built now; never a ship built this turn, never one beside the
 *   pirate. A ship joining two of your buildings has no open end, so it never sails.
 *   The pirate: a 7 or a Privateer sails the corsair to a land OR the pirate to a sea cell; the pirate's sailor takes a
 *   random card from a player with a ship on that cell's sides. No ship is built on, or sails onto or away from, a
 *   side of the pirate's cell.
 *   Longest Path counts paths and ships together: one unbroken run, where a path and a ship meet only at the owner's
 *   hamlet or town; five or more, the longest, two points.
 *   Islands: your first hamlets' islands are home; the first hamlet you build on an island foreign to you scores a
 *   bonus (the map says how much: one point once in all, or one for the first foreign island and two for each after).
 *   Causeway: two free paths or ships, in any mix. The setup may lay a ship instead of a path beside a coastal hamlet.
 *   Each sea map has its own point target.
 *
 * Open hands: every card a player holds, resources and charts alike, is shown face up. The corsair's and the pirate's
 * steal is still a random card from the chosen player. */
#ifndef TH_RULES_H
#define TH_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define TH_MAX_PLAYERS 4
#define TH_RADIUS 4      /* the geometry's reach; the home maps play inside radius 3, the sea maps in seven rows */
#define TH_CELLS 61
#define TH_LAND 19       /* land on the home maps */
#define TH_LAND_MAX 40
#define TH_MAXV 150
#define TH_MAXE 210
#define TH_RES 5
#define TH_CHARTS 5
#define TH_HARBOURS 9
#define TH_WIN 10        /* the home maps' target; a sea map sets its own (th_win) */
#define TH_PATHS 15
#define TH_SHIPS 15
#define TH_HAMLETS 5
#define TH_TOWNS 4
#define TH_BANK 19
#define TH_HAND_LIMIT 7
#define TH_MAX_OFFERS 2
#define TH_ISLES 8       /* island ids 0..7 (bit masks in a byte) */
#define TH_TURN_CAP 800 /* a safety stop: never reached in tests (the rules test checks every game ends by points) */

enum { TH_R_TIMBER, TH_R_CLAY, TH_R_KELP, TH_R_SALT, TH_R_BASALT };
/* terrain: 0 sea, 1 + resource for the five lands, 6 dunes, 7 off the board (neither land nor sea: no piece goes there) */
enum { TH_T_SEA = 0, TH_T_DUNES = 6, TH_T_OFF = 7 };
enum { TH_C_PRIVATEER, TH_C_CAUSEWAY, TH_C_BOUNTY, TH_C_LEVY, TH_C_LANDMARK };
enum { TH_B_NONE, TH_B_HAMLET, TH_B_TOWN };
/* a sea map's island bonus */
enum { TH_BONUS_NONE, TH_BONUS_ONCE /* one point for the first foreign island, once in all */,
       TH_BONUS_GROW /* one for the first foreign island, two for each after */ };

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
  TH_MV_SHIP,     /* a: edge (setup, main or a free ship) */
  TH_MV_SAIL,     /* a: the ship's edge, b: the edge it sails to */
  TH_MV_PIRATE,   /* a: sea cell */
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
  int8_t paths_left, hamlets_left, towns_left, ships_left;
  int8_t path_len;           /* the longest unbroken run (paths and ships) */
  int8_t discard;            /* cards still to give back after a 7 */
  int8_t bonus;              /* island bonus points */
  uint8_t home, isles;       /* island bits: home (the setup hamlets'), foreign islands settled since */
  int8_t pad[3];
} th_player;

typedef struct th_state {
  uint8_t terrain[TH_CELLS];
  uint8_t number[TH_CELLS];
  int8_t isle[TH_CELLS];           /* a land cell's island (-1: sea, off the board, or dunes of no island) */
  uint8_t harbour[TH_MAXV];        /* 0 none, 1 any three for one, 2 + r two of resource r for one */
  uint8_t harbour_edge[TH_HARBOURS];
  uint8_t harbour_kind[TH_HARBOURS];
  uint8_t vbuild[TH_MAXV];         /* TH_B_* */
  int8_t vowner[TH_MAXV];
  int8_t eowner[TH_MAXE];
  uint8_t ship[TH_MAXE];           /* on an owned side: 0 a path, 1 a ship, 2 a ship built this turn */
  int8_t bank[TH_RES];
  int8_t deck[TH_CHARTS];
  th_player p[TH_MAX_PLAYERS];
  int8_t players, phase, turn, corsair;
  int8_t pirate;                    /* the pirate's sea cell (-1: a home map, no pirate) */
  int8_t by_pirate;                 /* the steal now follows the pirate (1) or the corsair (0) */
  int8_t sailed;                    /* a ship sailed this turn */
  int8_t setup_step;                /* the setup's place in its snake order */
  int16_t setup_vertex;             /* the hamlet just placed in the setup */
  int8_t dice;                      /* the last roll's sum (0 none yet) */
  int8_t roller;                    /* whose roll the discards follow */
  int8_t back_phase;                /* where the corsair returns: ROLL (a Privateer before rolling) or MAIN */
  int8_t steal_from;                /* the seat the corsair takes from */
  int8_t last_taken;                /* the resource last taken by the corsair (-1 none) */
  int8_t chart_played, offers_made, declined; /* this turn: a chart played, offers made, seats that declined (bits) */
  int8_t offer_to;
  int8_t offer_give[TH_RES], offer_get[TH_RES];
  int8_t free_paths, picks, pick_kind;        /* Causeway paths (or ships) left; Bounty or Levy picks left and which */
  int8_t longest, fleet;            /* the seat holding Longest Path / Largest Fleet (-1 none) */
  int8_t winner;                    /* -1 until over */
  int8_t last_offer_result;         /* 1 accepted, 2 declined (the view's word on the last offer), 0 none */
  int8_t map;                       /* the island's map (TH_MAP_*) */
  int8_t isles;                     /* islands on the map */
  int8_t pad[2];
  int32_t turns, moves;
} th_state;

/* ── the board's fixed geometry (a radius-4 hexagon of cells; land, sea and off-board are the state's terrain) ── */
typedef struct th_geo {
  int nv, ne;
  int8_t cell_q[TH_CELLS], cell_r[TH_CELLS];
  int16_t cell_v[TH_CELLS][6], cell_e[TH_CELLS][6];  /* corners and sides, corner i at 60 i - 30 degrees */
  int8_t v_cell[TH_MAXV][3];                         /* cells a corner touches (-1: off the geometry) */
  int16_t v_nbr[TH_MAXV][3], v_edge[TH_MAXV][3];      /* neighbouring corners and the edges to them (-1 none) */
  int16_t e_v[TH_MAXE][2];
  int8_t e_cell[TH_MAXE][2];                         /* the cells either side (-1 off the geometry) */
  int16_t vx2[TH_MAXV], vz2[TH_MAXV];                 /* corner positions: x in sqrt(3)/2 units, z in half units */
} th_geo;
const th_geo *th_geometry(void);
/* world positions (hex size 1, pointy, centre cell at the origin, z toward the players) */
void th_cell_xz(int cell, float *x, float *z);
void th_vert_xz(int v, float *x, float *z);
void th_edge_xz(int e, float *x, float *z, float *yaw);
/* where a ship on side e lies: on a coast, out on the sea side of the line; between two seas, on its middle */
void th_ship_xz(const struct th_state *s, int e, float *x, float *z, float *yaw);
int th_cell_at(int q, int r); /* -1 off the geometry */

extern const char *const TH_RES_NAMES[TH_RES];
extern const char *const TH_TERRAIN_NAMES[8];
extern const char *const TH_CHART_NAMES[TH_CHARTS];
/* What each chart does, as data the rules play it by (and its words are made from, th_chart_rule) */
typedef struct th_chart_def {
  int8_t corsair;    /* sail the corsair and take a card (a Privateer: counts toward the fleet) */
  int8_t free_paths; /* paths laid free (paths or ships on a sea map) */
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
#define TH_LONGEST_MIN 5   /* paths (and ships) in a run for Longest Path */
#define TH_LONGEST_POINTS 2
/* a chart's rule in words, every number from TH_CHART_DEFS ("Sail the corsair ..."); sea: the sea maps' wording */
void th_chart_rule(int chart, bool sea, char *buf, size_t cap);
/* a harbour's trade in words, from the ratio the rules charge (kind 1: any three; 2..6: two of that good) */
void th_harbour_rule(int kind, char *buf, size_t cap);
/* a sea map's island bonus in words, from its data ("The first hamlet on an island foreign to you: ...") */
void th_bonus_rule(int map, char *buf, size_t cap);
extern const int8_t TH_COST_PATH[TH_RES], TH_COST_HAMLET[TH_RES], TH_COST_TOWN[TH_RES], TH_COST_CHART[TH_RES], TH_COST_SHIP[TH_RES];

extern const bk_game TH_RULES[TH_MAX_PLAYERS + 1]; /* by player count (3 and 4) */

/* The maps. A map is data: which cells are on the board, which are land and of which island, the terrain and number
 * pools dealt onto each island, the coastal sides its harbours may take, and its rules flags. The two home maps grow
 * or lay their land by function; the sea maps are laid out in seven rows of text (rows[r + 3], the cell at column
 * x + 6 where x = 2q + r runs -6..6):
 *   '~' sea, 'P' sea where the pirate starts, '0'..'7' land of that island, 'D' dunes of no island (a waste between
 *   two parts of one coast: either side counts as its own island)
 * Each island draws its terrain from pool pool_of[island] (letters t c k s b d: timber, clay, kelp, salt, basalt,
 * dunes) and its numbers from that pool's token list; a pool's lists are shuffled over its cells in board order.
 *   TH_MAP_WILD       a coast grown at random each game (19 land cells inside the 37-cell sea)
 *   TH_MAP_CLASSIC    the large hexagon of 19 land cells in rows of 3-4-5-4-3, nine harbours evenly round its coast
 *   TH_MAP_OUTER      a home island of 19 and three small outer islands; 13 points
 *   TH_MAP_CROSS      four islands round a cross of open water, start on any one or two; 12 points
 *   TH_MAP_SALTWASTE  a big island cut by a belt of dunes, a far coast past it and two islets; 12 points
 *   TH_MAP_SCATTERED  islands scattered at random each game, start on any; 12 points */
enum { TH_MAP_WILD, TH_MAP_CLASSIC, TH_MAP_OUTER, TH_MAP_CROSS, TH_MAP_SALTWASTE, TH_MAP_SCATTERED, TH_MAPS };
#define TH_MAP_DEFAULT TH_MAP_CLASSIC
#define TH_POOLS 4
typedef struct th_slot { int8_t r, x; char side[3]; } th_slot; /* a land cell (row r, column x) and its side toward the sea: E SE SW W NW NE */
typedef struct th_map {
  const char *key, *name, *blurb;
  /* the land: mark land cells (terrain 255), their islands and any fixed dunes; NULL: laid out from rows */
  void (*land)(th_state *s, cw_rng *rng);
  /* the coastal sides harbours may take, best first; count. A slot whose corners touch a harbour already placed is
   * skipped while others remain. NULL: the slots below */
  int (*harbour_slots)(const th_state *s, cw_rng *rng, int *out, int cap);
  const char *rows[7];
  const char *pool[TH_POOLS], *tokens[TH_POOLS]; /* terrain letters; numbers separated by spaces */
  int8_t pool_of[TH_ISLES];
  const th_slot *slots;
  int8_t nslots;
  /* rules */
  bool sea;          /* ships, sailing, the pirate, islands */
  int8_t win;        /* points to win */
  int8_t bonus;      /* TH_BONUS_* */
  bool home_only;    /* the setup hamlets go on island 0 only (else any island: those become each seat's home) */
} th_map;
extern const th_map TH_MAP_DEFS[TH_MAPS];
void th_setup(th_state *s, int players, uint64_t seed, int map);
int th_turn(const th_state *s);       /* the seat to decide, BK_CHANCE, or -1 over */
int th_win(const th_state *s);        /* the map's point target */
bool th_sea_map(const th_state *s);   /* ships, the pirate and islands are in play */
int th_points(const th_state *s, int seat);
int th_cards(const th_state *s, int seat);
int th_ratio(const th_state *s, int seat, int res); /* the bank trade rate for this seat */
int th_pips(int number);              /* dots on a token: 6 - |7 - n| */
bool th_land(const th_state *s, int cell);
bool th_sea(const th_state *s, int cell);           /* a sea cell on the board */
bool th_vertex_land(const th_state *s, int v);
bool th_edge_land(const th_state *s, int e);
bool th_edge_sea(const th_state *s, int e);         /* a side a ship may lie on: sea on a hand, the board on both */
int th_vertex_isle(const th_state *s, int v);       /* the island a corner is on (-1 none) */
bool th_can_afford(const th_state *s, int seat, const int8_t cost[TH_RES]);
bool th_hamlet_ok(const th_state *s, int seat, int v, bool setup); /* the place (not the cost) */
bool th_path_ok(const th_state *s, int seat, int e);               /* the place (not the cost) */
/* the place for a ship (not the cost); skip: a side to treat as empty (the ship sailing away), -1 none */
bool th_ship_ok(const th_state *s, int seat, int e, int skip);
bool th_ship_movable(const th_state *s, int seat, int e);          /* at an open end, not new, not beside the pirate */
int th_longest_path(const th_state *s, int seat);
/* the island bonus a hamlet at v would score now for seat (0 none) */
int th_bonus_at(const th_state *s, int seat, int v);
/* an offer anyone may make now (the match's legality check for offers outside the listed ones) */
bool th_offer_ok(const th_state *s, bk_move m);
bool th_legal(const void *state, bk_move m, void *user);  /* bk_match_set_legal */
/* the victims at a cell: players with a building on its corners (the corsair, a land) or a ship on its sides (the
 * pirate, a sea cell) */
int th_victims(const th_state *s, int seat, int cell, int8_t *out);
/* a move's value for the cursor's start (higher first): the rules' own guess, cheap */
float th_move_value(const th_state *s, bk_move m);
/* the CPU levels: minimax over th's evaluate, deeper and with fewer mistakes as the level rises */
void th_cpu_options(int level, cw_search_options *o);
/* each seat's value (the CPU's evaluate, before the lead term): for tests and the trade check */
float th_seat_value(const th_state *s, int seat);
/* test switch: the sea maps' room-to-grow walk before 2026-12-02, which took th_hamlet_ok's setup rule for an open corner
 * and so never saw a foreign island on the home-only maps (Outer Isles, Saltwaste) */
extern bool th_sea_room_setup_rule;
/* a short description of a move for logs and failures */
void th_move_label(const th_state *s, bk_move m, char *buf, int cap);
/* the newcomer test seat's nudge toward kinds of move it has not made yet (done: kinds made so far) */
float th_newcomer_bonus(const th_state *s, int seat, bk_move m, const bool done[TH_MV_KINDS]);
/* is this kind of move part of this map's game (ships, sailing and the pirate only on a sea map) */
bool th_kind_in_play(const th_state *s, int kind);

#endif
