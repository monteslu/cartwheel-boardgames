/* Bottleworks rules: run a soda bottling works for five rounds and finish with the most cash. Two to four players,
 * people or CPUs. Pure: a bk_game (the engine's cw_search_game), no engine calls but cw_hash.
 *
 * The rules in our words:
 *   Every works starts with 18 cash, seven crew, three crate racks (room for 1 crate each) and two bottlers (each
 *   bottles 1 batch, draws 2 power and needs 2 crew), so it bottles 2, stores 3 and draws 4. A works has twelve
 *   floor bays (the last two cost 10 cash to open the first time something goes in them), a control-desk bay and a
 *   power-saver bay. Crew standing beside the works are free; crew in the canteen run the machines.
 *   A round has five parts.
 *   1. Order. As many order tiles as players are drawn from the face-down stack. The player holding the highest old
 *      tile picks one and bids free crew for it (0 or more); going round the table each other player without a new
 *      tile raises or drops out. The last one in takes the tile and leaves the bid crew on it until part 4. If the
 *      picker won, the next highest old tile picks next; otherwise the picker picks again. The last player takes the
 *      last tile for nothing (or may leave crew on it). Everyone always keeps one free crew back from a bid. The new
 *      tiles set the order for the rest of the round, lowest first. Tiles 4 and up give a discount on every buy and
 *      every temp hired.
 *   2. Market. In order, each player moves one tile into the market for every free crew: the cheapest tile of any
 *      of the six supply columns (racks, bottlers, robot arms, crew bots, control desks, power savers). The last
 *      player in order may add up to 0, 1 or 2 more (2, 3 or 4 players). In the first round three spare tiles of
 *      three kinds are in the market too.
 *   3. Build. In order, each player spends free crew: one buys a market tile (its price less the discount) and sets
 *      it in an empty bay or keeps it beside the works for later (up to three), one tears a placed tile down (it
 *      leaves the game). A kept tile goes into a bay for no crew. Then the player hires up to two temps for the next
 *      round, 7 cash less the discount each (temps already working leave unless hired again). Unbought market tiles
 *      go back to their columns.
 *   4. Shift. Every player's crew come home, then the player chooses which machines run: each running bottler needs
 *      its crew in the canteen; a robot arm or crew bot runs only beside a running bottler (one robot per bottler);
 *      crew bots and the control desk cut the crew needed; one crew must stay free. The power price then rises by the
 *      next face-down power tile (0, 1 or 2; eight tiles, five used, three never seen).
 *   5. Pay. Each works earns 10 for each batch it can both bottle and store (the lower of the two), less the power it
 *      draws times the power price. The fifth round pays double.
 *   After five rounds the most cash wins; a tie goes to the bigger last pay.
 *
 * Open hand: every player's cash, crew, temps, kept tiles and the three meters are on the table for all to see. The
 * only unknowns are the draws (order tiles, power tiles), drawn at random when drawn.
 *
 * The state is flat and memcpy-able. */
#ifndef BW_RULES_H
#define BW_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define BW_MAX_P 4
#define BW_ROUNDS 5
#define BW_FLOOR 12     /* floor bays 0..11 */
#define BW_PAID_BAY 10  /* bays 10 and 11 cost BW_BAY_COST the first time */
#define BW_BAY_COST 10
#define BW_BAY_DESK 12
#define BW_BAY_SAVER 13
#define BW_BAYS 14
#define BW_KEEP 3
#define BW_CREW 7
#define BW_TEMPS 2
#define BW_TEMP_COST 7
#define BW_START_CASH 18
#define BW_MARKET 32
#define BW_ORDER_TILES 10  /* order tile numbers 1..10 */
#define BW_PLAN_MAX 8      /* run plans offered */

enum { BW_RACK, BW_BOTTLER, BW_ARM, BW_CREWBOT, BW_DESK, BW_SAVER, BW_KINDS };

typedef struct bw_tile_def {
  int8_t kind;
  int8_t cost;
  int8_t bottle;  /* batches bottled (a bottler, an arm, a desk) */
  int8_t store;   /* crates stored (a rack) */
  int8_t power;   /* power drawn; a saver's power saved (positive) */
  int8_t crew;    /* crew needed (a bottler); crew cut (a crew bot, a desk) */
  int8_t players; /* in the game from this many players */
  int8_t flags;   /* BW_TF_* */
} bw_tile_def;
enum { BW_TF_START = 1, BW_TF_SPARE = 2 };

extern const bw_tile_def BW_TILE[];
extern const int BW_NTILE;
#define BW_NTILE_MAX 96

/* phases */
enum {
  BW_PH_SETUP,    /* chance: deal the start order tiles, then the three spare tiles */
  BW_PH_DRAW,     /* chance: draw the round's order tiles */
  BW_PH_PICK,     /* the picker picks a drawn order tile */
  BW_PH_BID,      /* bidding on it */
  BW_PH_PLEDGE,   /* the last player may leave crew on the last tile */
  BW_PH_MARKET,   /* each player moves tiles into the market, one per free crew */
  BW_PH_EXTRA,    /* the last player may add more */
  BW_PH_BUILD,    /* buy, tear down, set kept tiles, or done */
  BW_PH_PLACE,    /* where the tile in hand goes */
  BW_PH_HIRE,     /* temps for next round */
  BW_PH_RUN,      /* which machines run */
  BW_PH_POWER,    /* chance: the power tile */
  BW_PH_OVER,
};

/* moves: field 0 the kind, field 1 its argument */
enum {
  BW_MV_PICK = 1, /* a: drawn slot */
  BW_MV_BID,      /* a: crew bid */
  BW_MV_PASS,
  BW_MV_PLEDGE,   /* a: crew left on the last tile */
  BW_MV_COLUMN,   /* a: kind */
  BW_MV_ENOUGH,   /* stop adding to the market */
  BW_MV_BUY,      /* a: market slot */
  BW_MV_PLACE,    /* a: bay */
  BW_MV_KEEP,     /* keep the tile in hand beside the works */
  BW_MV_SETKEPT,  /* a: kept slot */
  BW_MV_TEAR,     /* a: bay */
  BW_MV_DONE,     /* stop building */
  BW_MV_HIRE,     /* a: temps */
  BW_MV_RUN,      /* a: plan */
  BW_MV_KINDS,
  /* chance outcomes */
  BW_MV_DEAL = 40, /* a: order tile dealt at the start */
  BW_MV_SPARE,     /* a: the kind of a spare tile */
  BW_MV_DRAW,      /* a: order tile drawn */
  BW_MV_POWERUP,   /* a: 0, 1 or 2 */
};
static inline bk_move bw_mv(int kind, int a) { return bk_move_pack(kind, a, 0, 0, 0, 0, 0, 0); }
static inline int bw_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int bw_mv_a(bk_move m) { return bk_move_field(m, 1); }

/* a run plan: which placed tiles run (bit per bay) and what the works then does */
typedef struct bw_plan {
  int16_t mask, crew, bottle, store, power, pay; /* pay at the price now, before doubling */
} bw_plan;

typedef struct bw_player {
  int16_t cash, temps, crew_in, bid, used; /* crew_in: in the canteen; bid: on the order tile; used: spent building */
  int16_t tile, old_tile;                  /* order tiles (0 none) */
  int16_t last_pay, opened;                /* opened: bit 0 bay 10, bit 1 bay 11 */
  int16_t run_mask;                        /* the bays running this round (bit per bay) */
  int16_t nplan;
  int8_t bay[BW_BAYS];                     /* tile ids, -1 empty */
  int8_t kept[BW_KEEP];                    /* tile ids, -1 none */
  int8_t pad[3];
  bw_plan plan[BW_PLAN_MAX];
} bw_player;

typedef struct bw_state {
  int16_t players, phase, round, price, cur, oi, decisions;
  int16_t order[BW_MAX_P];        /* seats in this round's order (by tile, lowest first) */
  int16_t drawn[BW_MAX_P];        /* order tiles drawn this round, 0 taken */
  int16_t ndrawn;
  int16_t picker, auc_slot, auc_high, auc_leader, auc_in; /* auc_in: bit per seat still bidding */
  int16_t to_place, place_from;   /* the tile in hand (-1) and where from: -1 bought, else its kept slot */
  int16_t picks_left, extra_left;
  int16_t power_left[3];          /* power tiles left of +0, +1, +2 */
  int16_t power_drawn, spares_dealt, last_power;
  int16_t nmarket;
  int8_t market[BW_MARKET];
  int8_t loc[BW_NTILE_MAX];       /* BW_L_* */
  int16_t in_stack;               /* bit per order tile number: in the face-down stack */
  int16_t last_kind, last_seat, last_a, last_b;
  bw_player p[BW_MAX_P];
} bw_state;
enum { BW_L_BOX, BW_L_SUPPLY, BW_L_MARKET, BW_L_OWNED };

extern const bk_game BW_RULES[BW_MAX_P + 1];     /* by player count: every legal move */
extern const bk_game BW_CPU_RULES[BW_MAX_P + 1]; /* the same with interchangeable bays listed once (search) */

void bw_setup(bw_state *s, int players);
int bw_turn(const bw_state *s);
int bw_winner(const bw_state *s); /* -1 before the end */
int bw_discount(int order_tile);
int bw_price(const bw_state *s, int seat, int tile); /* what the seat pays for a market tile */
int bw_temp_price(const bw_state *s, int seat);
int bw_free_crew(const bw_state *s, int seat);   /* free crew now */
int bw_total_crew(const bw_state *s, int seat);  /* own crew and temps */
int bw_max_bid(const bw_state *s, int seat);
int bw_column_top(const bw_state *s, int kind);  /* the cheapest tile in a supply column, -1 empty */
int bw_column_count(const bw_state *s, int kind);
bool bw_bay_ok(const bw_state *s, int seat, int tile, int bay); /* the tile may go in that bay now */
int bw_bay_kind(int bay); /* -1 a floor bay, else the kind the special bay takes */
/* the works as it would run now (the run mask chosen), and the plans: the best pay for each crew budget */
void bw_meters(const bw_state *s, int seat, int mask, int *bottle, int *store, int *power, int *crew);
int bw_plans(const bw_state *s, int seat, int price, bw_plan *out, int cap);
int bw_best_pay(const bw_state *s, int seat, int price);
int bw_best_pay_with(const bw_state *s, int seat, int tile, int price);  /* with the tile in the first bay it fits */
int bw_best_pay_without(const bw_state *s, int seat, int bay, int price); /* with that bay emptied */
int bw_round_pay(const bw_state *s, int seat, const bw_plan *pl); /* what the plan pays at this round's end */
int bw_pay_mult(int round);
int bw_extra_tiles(int players);
const char *bw_kind_name(int kind);
const char *bw_kind_plural(int kind);

/* a quick value of a move for the mover (the cursor's suggestion, playouts) */
float bw_move_value(const bw_state *s, bk_move m);
void bw_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
void bw_cpu_options(int level, cw_search_options *o);
uint64_t bw_hash(const bw_state *s);

#endif
