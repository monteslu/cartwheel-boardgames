/* Sevenfold Vale rules: reshape a valley of seven kinds of land into your own and build on it, for two to four
 * players (people or CPUs). Pure: a bk_game (the engine's cw_search_game), no engine calls but cw_rng / cw_hash.
 *
 * The land kinds sit on a cycle: Meadow, Grove, Fen, Heath, Crag, Dune, Redrock (and back to Meadow). Each folk
 * (faction) has a home land; reshaping a hex to your home land takes as many steps as the two kinds are apart on the
 * cycle (1 to 3), and every step costs workers (3, or 2 or 1 after better digging). Rivers cannot be built on.
 *
 * Setup: each player chooses a folk (seat order), places two cottages on home-land hexes (in order, then back), and
 * takes a starting boon (last seat first). Then six rounds:
 *   1. Income: workers (1 plus one per cottage), coins and power from markets, sages from shrines and the sanctum,
 *      the keep's gift, the boon's gift.
 *   2. Actions, one each in turn until everyone has passed:
 *      - Settle a hex next to your buildings (or across rivers within your shipping): reshape it to your home land
 *        (unless it already is), then build a cottage (1 worker, 2 coins) or leave it bare.
 *      - Upgrade: cottage to market (2 workers, 6 coins; 3 coins with a rival's building next door), market to shrine
 *        (2 workers, 5 coins) or to the keep (4 workers, 6 coins), shrine to the sanctum (4 workers, 6 coins).
 *      - Send a sage up one of four paths (Sun, Rain, Root, Wind): 2 steps. Steps 3, 5, 7 and 10 pay power; step 10
 *        needs a key (from a town) and only one player reaches it on each path.
 *      - Improve shipping (1 sage, 4 coins: 2, 3, 4 points) or digging (2 workers, 5 coins, 1 sage: 6 points).
 *      - A power action from the shared row (once a round each): a sage, 2 workers, 7 coins, 1 or 2 reshaping steps.
 *      - A special: the keep's (Kilnfolk) or the boon's free reshaping step, once a round.
 *      - Pass: the first to pass leads the next round; trade your boon for a free one (coins left on it come too).
 *      Anything short in coins, workers or sages is paid with power from bowl III (1, 3 and 5 power each), burning
 *      power from bowl II when needed (two tokens leave bowl II, one reaches bowl III, one is gone).
 *   3. The round's tile pays its path reward (not after the last round).
 *   Building or upgrading next to a rival offers that rival power: the sum of their buildings next to it (cottage 1,
 *   market and shrine 2, keep and sanctum 3), at a cost of that much less one in points. They take it or decline.
 *   A group of four or more of your buildings joined edge to edge (the sanctum counts twice) worth 7 power or more
 *   becomes a town: points and a gift from a town tile you choose, and a key.
 * Power: tokens move from bowl I to II, then II to III when gained; spent power goes from III back to I.
 * The end: the round tiles' building points through the game; then the biggest joined network (with shipping) 18,
 * 12 and 6 points; each path 8, 4 and 2 points (ties share); every 3 coins, workers, sages and power left 1 point.
 * Most points wins (then most coins).
 *
 * Nothing is hidden: every resource, building and tile is on the table. The round tiles and boons in play are drawn
 * at setup from the seed (open from the start). The state is flat and memcpy-able. */
#ifndef SV_RULES_H
#define SV_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define SV_MAX_HEX 96
#define SV_LANDS 7
#define SV_T_RIVER 7
#define SV_FOLKS 7
#define SV_PATHS 4
#define SV_ROUNDS 6
#define SV_ROUND_TILES 8
#define SV_POWER_ACTS 5
#define SV_BOONS 7
#define SV_TOWN_KINDS 4
#define SV_MAX_PLAYERS 4
#define SV_PATH_TOP 10

enum { SV_T_MEADOW, SV_T_GROVE, SV_T_FEN, SV_T_HEATH, SV_T_CRAG, SV_T_DUNE, SV_T_REDROCK };
/* buildings */
enum { SV_B_NONE, SV_B_COTTAGE, SV_B_MARKET, SV_B_SHRINE, SV_B_KEEP, SV_B_SANCTUM, SV_B_KINDS };
/* folks: folk f's home land is land f */
enum { SV_F_HAYWARDS, SV_F_THORNKIN, SV_F_REEDFOLK, SV_F_HEATHSEERS, SV_F_CRAGWRIGHTS, SV_F_DUNEWALKERS, SV_F_KILNFOLK };
enum { SV_P_SUN, SV_P_RAIN, SV_P_ROOT, SV_P_WIND };

enum {
  SV_PH_FOLK,      /* choose a folk */
  SV_PH_PLACE,     /* place a starting cottage */
  SV_PH_START_BOON,/* take a starting boon */
  SV_PH_ACT,       /* the main choice of a turn */
  SV_PH_BUILDQ,    /* after reshaping: build a cottage there or leave it */
  SV_PH_UPG2,      /* a market: shrine or keep */
  SV_PH_SPADE,     /* free reshaping steps (a power action or a special): which hex */
  SV_PH_BOON,      /* after passing: the boon for next round */
  SV_PH_TOWN,      /* a town was founded: its tile */
  SV_PH_LEECH,     /* a rival built next to you: take the power or decline */
  SV_PH_OVER,
};

/* moves: field 0 the kind, then its arguments (bk_move_pack) */
enum {
  SV_MV_FOLK = 1,  /* a: the folk */
  SV_MV_PLACE,     /* a: the hex */
  SV_MV_BOON,      /* a: the boon */
  SV_MV_SETTLE,    /* a: the hex (reshape if needed, then the cottage or the question) */
  SV_MV_UPGRADE,   /* a: the hex, b: the building it becomes (0 for a market: shrine or keep is the next decision) */
  SV_MV_PATH,      /* a: the path */
  SV_MV_SHIP,
  SV_MV_DIG,
  SV_MV_POWER,     /* a: the power action */
  SV_MV_SPECIAL,   /* a: 0 the keep's step, 1 the boon's step */
  SV_MV_PASS,
  SV_MV_BUILD,     /* SV_PH_BUILDQ: build the cottage */
  SV_MV_LEAVE,     /* SV_PH_BUILDQ: leave the hex bare */
  SV_MV_SHRINE,    /* SV_PH_UPG2 */
  SV_MV_KEEP,      /* SV_PH_UPG2 */
  SV_MV_TOWN,      /* a: the town tile kind */
  SV_MV_TAKE,      /* SV_PH_LEECH: take the power */
  SV_MV_DECLINE,
  SV_MV_KINDS,
};
static inline bk_move sv_mv(int kind, int a, int b) { return bk_move_pack(kind, a, b, 0, 0, 0, 0, 0); }
static inline int sv_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int sv_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int sv_mv_b(bk_move m) { return bk_move_field(m, 2); }

typedef struct sv_map_def {
  int nhex, cols, rows;
  int8_t q[SV_MAX_HEX], r[SV_MAX_HEX];
  uint8_t terrain[SV_MAX_HEX];
  int8_t nb[SV_MAX_HEX][6]; /* neighbour in each cw_hex direction, -1 off the map */
} sv_map_def;
const sv_map_def *sv_map(void);

typedef struct sv_player {
  int16_t coins, workers, sages, vp;
  int16_t bowl[3];
  int8_t folk, ship, dig, keys;
  int8_t path[SV_PATHS];
  int8_t passed, boon, keep_used, boon_used;
} sv_player;

typedef struct sv_state {
  int32_t players, round, phase, at, moves;
  sv_player p[SV_MAX_PLAYERS];
  int8_t order[SV_MAX_PLAYERS];      /* this round's turn order (seats) */
  int8_t next_order[SV_MAX_PLAYERS]; /* the pass order: next round's */
  int32_t npassed;
  uint8_t terrain[SV_MAX_HEX];
  uint8_t bld[SV_MAX_HEX];
  int8_t owner[SV_MAX_HEX];
  uint8_t town[SV_MAX_HEX];
  uint8_t count[SV_MAX_PLAYERS][SV_B_KINDS]; /* buildings of each kind each seat has on the board */
  uint8_t power_used;                /* power actions taken this round (bits) */
  uint8_t folk_taken;                /* bits */
  int8_t boon_owner[SV_BOONS];       /* -1 free, -2 not in this game */
  uint8_t boon_coins[SV_BOONS];
  uint8_t tiles[SV_ROUNDS];          /* the round tile of each round */
  uint8_t town_left[SV_TOWN_KINDS];
  int8_t path_top[SV_PATHS];         /* who reached step 10 (-1) */
  /* pending */
  int32_t actor;                     /* the seat whose action is resolving (towns, leeches) */
  int32_t spades;                    /* free reshaping steps for SV_PH_SPADE */
  int32_t pick_hex;                  /* SV_PH_BUILDQ / SV_PH_UPG2: the hex */
  int32_t towns_pending;
  int8_t lq_seat[SV_MAX_PLAYERS], lq_amt[SV_MAX_PLAYERS];
  int32_t lq_n, lq_at;
  int32_t setup_i;                   /* index into the setup order */
  /* the last thing that happened (for the view and its words) */
  int32_t last_kind, last_seat, last_a, last_b, last_gain;
} sv_state;

typedef struct sv_folk_def {
  const char *name, *ability, *keep;
  int8_t path[SV_PATHS];
} sv_folk_def;
typedef struct sv_round_tile {
  int build;            /* the building that scores while this tile is up (SV_B_*; 0 steps, -1 towns, -2 sages on paths) */
  int vp;               /* its points */
  int path, per;        /* the end-of-round reward: per `per` steps on `path` */
  int reward, amount;   /* 0 sage, 1 worker, 2 coins, 3 power */
} sv_round_tile;
typedef struct sv_cost { int coins, workers, sages; } sv_cost;

extern const char *const SV_LAND_NAMES[SV_LANDS + 1];
extern const char *const SV_BUILD_NAMES[SV_B_KINDS];
extern const char *const SV_PATH_NAMES[SV_PATHS];
extern const sv_folk_def SV_FOLK[SV_FOLKS];
extern const sv_round_tile SV_ROUND_TILE[SV_ROUND_TILES];
extern const char *const SV_POWER_NAMES[SV_POWER_ACTS];
extern const int SV_POWER_COST[SV_POWER_ACTS];
extern const char *const SV_BOON_NAMES[SV_BOONS];
extern const char *const SV_TOWN_NAMES[SV_TOWN_KINDS];
extern const int SV_BUILD_LIMIT[SV_B_KINDS];

extern const bk_game SV_RULES[SV_MAX_PLAYERS + 1]; /* by player count (2..4) */
void sv_setup(sv_state *s, int players, uint64_t seed);
int sv_turn(const sv_state *s);
int sv_current(const sv_state *s);   /* the seat to decide now, -1 none */
int sv_winner(const sv_state *s);    /* -1 not over */
int sv_standing(const sv_state *s, int8_t *out); /* places best first (points, then coins, then seat) */
int sv_home(const sv_state *s, int seat);
/* steps to reshape land t to the seat's home (0 when it is home) */
int sv_steps(const sv_state *s, int seat, int t);
int sv_step_workers(const sv_state *s, int seat); /* workers a step costs the seat */
bool sv_reachable(const sv_state *s, int seat, int hex);
int sv_count(const sv_state *s, int seat, int bld);
int sv_power_value(int bld);
/* the cost of a building on hex (for the seat; a market's discount looks at the neighbours) */
sv_cost sv_build_cost(const sv_state *s, int seat, int bld, int hex);
/* the power a cost would take from bowl III when the seat pays it (-1: cannot pay) */
int sv_power_for(const sv_state *s, int seat, sv_cost c);
/* the seat's income next round */
typedef struct sv_income { int coins, workers, sages, power; } sv_income;
/* the effect tables the rules read (and the tooltips say in words) */
typedef struct sv_gain { int coins, workers, sages, power, steps, vp; } sv_gain;
typedef struct sv_boon_def {
  sv_gain income;       /* each round */
  int free_step;        /* once a round: a free reshaping step */
  int pass_build, pass_vp; /* on passing: pass_vp points for each of your buildings of this kind */
  int ship;             /* shipping this much higher while held */
} sv_boon_def;
extern const sv_gain SV_POWER_GAIN[SV_POWER_ACTS];
extern const sv_boon_def SV_BOON[SV_BOONS];
extern const sv_gain SV_TOWN_GIFT[SV_TOWN_KINDS];
#define SV_PATH_PAYS 4
extern const int SV_PATH_AT[SV_PATH_PAYS], SV_PATH_POWER[SV_PATH_PAYS]; /* steps that pay power, and how much */
extern const int SV_PATH_END_VP[3], SV_NET_END_VP[3]; /* the end: the top three on each path, the biggest networks */
#define SV_SAGE_STEPS 2      /* a sage sent up a path (Dunewalkers: one more) */
void sv_gain_words(const sv_gain *g, char *out, size_t cap); /* "2 coins, 1 sage" */
void sv_path_pay_words(char *out, size_t cap);              /* "Steps 3, 5, 7 and 10 pay 1, 2, 2 and 3 power" */
sv_income sv_income_of(const sv_state *s, int seat);
/* the income with one more building of kind bld (and one fewer of kind from) */
sv_income sv_income_with(const sv_state *s, int seat, int bld, int from);
/* the final count's parts for a seat, as the game ends now */
typedef struct sv_final { int network, paths, resources, network_size; } sv_final;
sv_final sv_final_parts(const sv_state *s, int seat);
int sv_network_size(const sv_state *s, int seat);
int sv_power_act_cost(const sv_state *s, int seat, int a);
/* the leech offer a seat would get from a building on hex by another seat */
int sv_leech_value(const sv_state *s, int seat, int hex);
void sv_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
float sv_move_value(const sv_state *s, bk_move m);
void sv_cpu_options(int level, cw_search_options *o);
/* the newcomer test seat's lean when settling: beside its own buildings and its rivals' */
float sv_newcomer_bias(const sv_state *s, int seat, int hex);
/* the building a hex upgrades to when there is one way only (0 when it asks, -1 none) */
int sv_upgrade_to(int bld);

#endif
