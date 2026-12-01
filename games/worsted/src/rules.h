/* Worsted rules: an industrial-revolution economic game in the West Riding of Yorkshire, for two to four players (people
 * or CPUs). Pure: a bk_game (the engine's cw_search_game), no engine calls but cw_hash.
 *
 * The board (map_data.h, made by tools/gen-map.mjs): twenty towns and two brewing villages with build spaces, five
 * outside markets, and the lines between them (canals, railways, or both).
 *
 * Two eras: the canal era, then the railway era. Each era is played in rounds until the deck and every hand are spent
 * (10 rounds with two players, 9 with three, 8 with four). In a round each player takes a turn in turn order: two
 * actions (one each in the very first round), each paid for by discarding a card from a hand of eight; then the hand is
 * refilled from the deck. Hands are face up: everyone sees every card.
 *
 * Actions:
 *   - Build: put your lowest industry tile of a kind on a free space for it (or replace your own lower tile of that kind,
 *     or a rival's colliery or ironworks when no coal or iron is left anywhere). A town card builds in that town; an
 *     industry card builds that industry in a town of your network. Pay the tile's money and its coal (from the nearest
 *     connected colliery, else bought from the market through a line to an outside market) and iron (from any
 *     ironworks, else the market). A new colliery or ironworks gets its cubes; one joined to a market (any ironworks)
 *     sells what fits to the market at once. A brewery gets one barrel (two in the railway era). In the canal era you
 *     may have one tile per town.
 *   - Network: lay a canal (3, canal era) or a railway (5 and a coal, railway era) next to your network; in the railway
 *     era a second railway in the same action costs 10 more and a barrel from a brewery.
 *   - Develop: take one or two tiles off your board for an iron each, to reach better levels.
 *   - Sell: flip mills, works and potteries joined to an outside market that buys them (you name the market), paying their
 *     beer (your own breweries, a rival's joined to the tile, or the market's own barrel, which
 *     also pays its bonus).
 *   - Loan: take 30, your income drops three levels.
 *   - Scout: discard two more cards to take a wild town card and a wild industry card.
 *   - Pass.
 * Flipped tiles raise income; collieries, ironworks and breweries flip when their last cube or barrel is used. After
 * each round turn order goes to whoever spent least, and everyone takes their income. At the end of an era every link
 * scores the link value of the places at its ends (flipped tiles' link points, two at a market) and every flipped tile
 * scores its points. Canals and level 1 tiles are then cleared. Most points wins; ties go to higher income, then money.
 *
 * Chance: the deck is unordered and drawn at random; the market tiles and the first turn order are drawn at the start.
 * The state is flat and memcpy-able. */
#ifndef WO_RULES_H
#define WO_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "map_data.h"

#define WO_MAX_P 4
#define WO_NIND 6
#define WO_MAX_LVL 8
#define WO_HAND 8
#define WO_COAL_SPACES 14
#define WO_IRON_SPACES 10
#define WO_WILDS 4
/* debt: a seat left under 0 money by its income sells its own tiles, the cheapest first, each for its cost divided by
 * WO_DEBT_SELL_DIV (rounded down), and then loses WO_DEBT_VP_PER_MONEY points for each money still short (never below
 * none); the how-to-play card says so from these */
#define WO_DEBT_SELL_DIV 2
#define WO_DEBT_VP_PER_MONEY 1

enum { WO_MILL, WO_WORKS, WO_POTTERY, WO_COAL, WO_IRON, WO_BREW };
/* cards: a town card per town (0 .. WO_NTOWN-1), then the industry cards and the wilds */
enum {
  WO_C_IRON = WO_NTOWN, WO_C_COAL, WO_C_POTTERY, WO_C_BREW, WO_C_MW, /* WO_C_MW: a mill or works */
  WO_C_WILDLOC, WO_C_WILDIND, WO_NCARD
};
/* market tiles */
enum { WO_MT_NONE = -1, WO_MT_BLANK = 0, WO_MT_MILL, WO_MT_WORKS, WO_MT_POTTERY, WO_MT_ANY, WO_NMT };

typedef struct wo_tile_def {
  int8_t count, cost, coal, iron, beer, vp, link, income, cubes, canal, rail, dev;
} wo_tile_def;
extern const wo_tile_def WO_TILES[WO_NIND][WO_MAX_LVL];
extern const int8_t WO_LEVELS[WO_NIND];
extern const char *const WO_IND_NAMES[WO_NIND];

enum {
  WO_PH_SETUP,   /* chance: market tiles, turn order, the face-down cards, the first hands */
  WO_PH_ACT,     /* choose an action */
  WO_PH_CARD,    /* discard a card for it */
  WO_PH_DEV2,    /* develop: a second tile, or stop */
  WO_PH_NET2,    /* railway era: a second railway, or stop */
  WO_PH_SELL2,   /* sell another, or stop */
  WO_PH_BONUS,   /* a market's free develop: choose the industry, or skip */
  WO_PH_SELLM,   /* a sale: choose the market it goes to */
  WO_PH_DRAW,    /* chance: the hand refilled */
  WO_PH_OVER,
};
enum {
  WO_MV_BUILD = 1, /* a: space, b: industry */
  WO_MV_LINK,      /* a: line */
  WO_MV_SELL,      /* a: space (your tile) */
  WO_MV_DEVELOP,   /* a: industry */
  WO_MV_LOAN,
  WO_MV_SCOUT,
  WO_MV_PASS,
  WO_MV_CARD,      /* a: card type */
  WO_MV_STOP,
  WO_MV_FREEDEV,   /* a: industry */
  WO_MV_MARKET,    /* a: market space (the market a sale goes to) */
  WO_MV_KINDS,
  WO_MV_CHANCE = 20, /* a: outcome */
};
static inline bk_move wo_mv(int kind, int a, int b) { return bk_move_pack(kind, a, b, 0, 0, 0, 0, 0); }
static inline int wo_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int wo_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int wo_mv_b(bk_move m) { return bk_move_field(m, 2); }

typedef struct wo_player {
  int16_t money, inc, vp, spent; /* inc: the income track's step, 0..99 (level 0 at step 10) */
  int16_t loans, pad;
  int8_t tiles[WO_NIND][WO_MAX_LVL]; /* left on the player's board */
  int8_t hand[WO_NCARD];
  int8_t pad2[(32 - WO_NCARD % 32) % 32];
} wo_player;

typedef struct wo_state {
  int32_t players, era, round, phase, cur, turn_i, acts, decisions;
  int32_t draw_left;            /* WO_PH_DRAW / SETUP: cards still to draw for draw_seat */
  int32_t draw_seat, setup_step;
  int32_t need_place, need_ind; /* WO_PH_CARD after a build: what the card must allow (need_ind -1: any card) */
  int32_t need_net;             /* the build's place was in the network (an industry card may pay) */
  int32_t scout_left;           /* WO_PH_CARD for a scout: cards still to discard */
  int32_t after_card;           /* the phase that follows the card (WO_PH_DEV2, NET2, SELL2, BONUS or ACT) */
  int32_t link1;                /* the first railway of this action (-1) */
  int32_t bonus_then;           /* the phase after a free develop */
  int32_t sell_slot, sell_first; /* WO_PH_SELLM: the tile being sold, and whether it is the action's first sale */
  int32_t turn_serial;          /* turns begun (the CPU's plan ends when it moves on) */
  int32_t plan_end;             /* set only by the CPU's own copy of the rules: the planned turn is over */
  wo_player p[WO_MAX_P];
  int8_t order[WO_MAX_P];
  int8_t deck[WO_NCARD];
  int8_t wild[2];               /* wild town and wild industry cards in the supply */
  int8_t mpool[WO_NMT];         /* market tiles still to lay at the start */
  int8_t coal_mkt, iron_mkt;
  int8_t slot_owner[WO_NSLOT], slot_ind[WO_NSLOT], slot_lvl[WO_NSLOT], slot_flip[WO_NSLOT], slot_res[WO_NSLOT];
  int8_t link[WO_NLINE];        /* -1 empty, else the owner */
  int8_t mtile[WO_NMSLOT], mbeer[WO_NMSLOT];
  int8_t pad[2];
  /* the last thing that happened (for the view): WO_MV_* kind, seat, two arguments, money paid, and the market sold to */
  int32_t last_kind, last_seat, last_a, last_b, last_paid, last_market, last_bonus;
  int32_t era_vp[2][WO_MAX_P];  /* points scored at each era's end (links, tiles) */
  int32_t era_link[2][WO_MAX_P];
  int32_t bonus_vp[WO_MAX_P];    /* points from markets' point bonuses */
  int32_t debt_vp[WO_MAX_P];     /* points lost to money a seat could not pay (after selling its tiles) */
} wo_state;

extern const bk_game WO_RULES[WO_MAX_P + 1];     /* by player count (2..4) */
/* the rules a CPU of a level searches: its own turn, over the best few actions (Easy: all of them, one step ahead) */
const bk_game *wo_cpu_rules(int level, int players);
/* the evaluation's weights (rules.c says what each is), and a CPU game with other weights (the tuner) */
#define WO_EVAL_N 22
extern const float WO_EVAL_DEFAULT[WO_EVAL_N];
typedef struct wo_cpu_cfg { int keep; const float *w; } wo_cpu_cfg;
void wo_cpu_game_make(bk_game *g, wo_cpu_cfg *cfg, int level, int players, const float *w);

void wo_setup(wo_state *s, int players);
int wo_rounds_for(int players);
int wo_turn(const wo_state *s);
int wo_winner(const wo_state *s); /* -1 not over */
int wo_standing(const wo_state *s, int8_t *out); /* seats best first; returns players */

/* income */
int wo_income_level(int step);
int wo_level_top(int level); /* the highest step of a level */

/* queries for the view and the CPU */
int wo_lowest_level(const wo_state *s, int seat, int ind); /* -1: none left */
bool wo_in_network(const wo_state *s, int seat, int place);
bool wo_has_presence(const wo_state *s, int seat);
bool wo_connected(const wo_state *s, int a, int b);
int wo_hand_count(const wo_state *s, int seat);
int wo_deck_count(const wo_state *s);
int wo_place_link_value(const wo_state *s, int place);
int wo_link_score(const wo_state *s, int seat);   /* what this seat's links would score now */
int wo_tile_score(const wo_state *s, int seat);   /* what its flipped tiles would score now */
/* where a seat's points came from, the final count's columns: canal links, canal tiles, rail links, rail tiles,
 * market bonuses, and points lost to debt (zero or less); they always add up to the seat's points, which it returns */
enum { WO_SC_CANAL_LINKS, WO_SC_CANAL_TILES, WO_SC_RAIL_LINKS, WO_SC_RAIL_TILES, WO_SC_BONUS, WO_SC_DEBT, WO_SC_N };
int wo_score_parts(const wo_state *s, int seat, int out[WO_SC_N]);
int wo_coal_price(int in_market);  /* the price of the next cube bought (8 when empty) */
int wo_iron_price(int in_market);
int wo_coal_total(const wo_state *s);  /* cubes on the board */
int wo_iron_total(const wo_state *s);
bool wo_line_open(const wo_state *s, int line); /* buildable in this era (and free) */
/* the money a legal move would cost now (for the HUD's preview) */
int wo_move_cost(const wo_state *s, bk_move m);
/* a heuristic value of a move for the mover (cursor start, playouts) */
float wo_move_value(const wo_state *s, bk_move m);
void wo_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
/* the CPU level 0..2 as search options (and the kind of search) */
void wo_cpu_options(int level, int players, cw_search_options *o);
uint64_t wo_hash(const wo_state *s);
/* the CPU's evaluation of a seat's position (estimated final points) */
float wo_eval_seat(const wo_state *s, int seat);

#endif
