/* Ashlar rules: three to four city-states raise their cities and their wonders over three ages.
 *
 * Setup: each seat is dealt a city-state (chance), which makes one good from the start and has a wonder of three
 * stages. Every seat starts with 3 coins.
 *
 * Each age: every seat is dealt a hand of seven cards (chance; age III's deck holds players + 2 societies drawn from
 * ten). The age is six picks. In a pick every seat, one after another, takes one card from its own hand and either
 *   - builds it into its city: paying its cost in goods (its own, or bought from a neighbour for 2 coins each, 1 with a
 *     trading card) and coins; free when the city holds a card that chains to it; never a second copy of a card;
 *   - sets it under its wonder to raise the next stage, paying that stage's cost the same way; or
 *   - sells it for 3 coins.
 * OPEN HANDS: every hand is face up, and the picks of a round are made one seat at a time, starting with a first
 * picker who moves one seat on after every round (in the original game everyone picks at once, in secret). A pick
 * takes effect at once, so later seats in the round see and can buy from it. After a round the hands pass to the next
 * seat: to the left (seat + 1) in ages I and III, to the right in age II. The seventh card of each hand is discarded.
 *
 * At the end of each age every seat compares its shields with each of its two neighbours: more wins 1, 3 or 5 points
 * (by age), fewer takes a defeat (-1 point); equal, nothing.
 *
 * Final score: battle points, a point per 3 coins, wonder stages, civic cards, trade cards and societies, and learning:
 * for each of the three symbols its count squared, plus 7 for every full set of three (a wild symbol counts as the
 * best choice). The most points wins; a tie goes to more coins, then to the lower seat.
 *
 * A decision is one move: pick a card (a hand slot), then build, raise or sell it (back takes the pick back). */
#ifndef AS_RULES_H
#define AS_RULES_H

#include <stdint.h>

#include "boardkit/bk_game.h"
#include "cards.h"

#define AS_MAX_P 4
#define AS_MIN_P 3
#define AS_HAND 7
#define AS_CITY 24
#define AS_POOL 32
#define AS_DISCARD 64
#define AS_AGES 3

enum { AS_PH_CIV, AS_PH_GUILD, AS_PH_DEAL, AS_PH_PICK, AS_PH_ACT, AS_PH_OVER };

/* moves: field 0 the kind, field 1 the argument */
enum { AS_MV_PICK = 1, AS_MV_BUILD, AS_MV_STAGE, AS_MV_SELL, AS_MV_CIV = 10, AS_MV_GUILD, AS_MV_DEAL };
static inline bk_move as_mv(int kind, int a) { return bk_move_pack(kind, a, 0, 0, 0, 0, 0, 0); }
static inline int as_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int as_mv_a(bk_move m) { return bk_move_field(m, 1); }

typedef struct as_player {
  uint8_t hand[AS_HAND];   /* card instances (cards.h) */
  uint8_t city[AS_CITY];   /* instances built, in order */
  uint8_t stage_card[3];   /* the instance set under each stage */
  int8_t hand_n, city_n, civ, stages;
  int16_t coins;
  int8_t defeats;
  int8_t mil_vp;            /* battle points won (defeats separate) */
  int8_t battle[AS_AGES][2]; /* each age's result against the left [0] and right [1] neighbour: 1, 3, 5, -1 or 0 */
} as_player;

typedef struct as_state {
  int8_t players, age, phase, cur;
  int8_t first, order_i, pick, slot;
  int8_t deal_i, civ_i, guilds_drawn, pool_n;
  uint8_t pool[AS_POOL];
  uint8_t discard[AS_DISCARD];
  int16_t discard_n, decisions;
  as_player p[AS_MAX_P];
  /* the last decision, for the view's words: seat, kind (AS_MV_*), card, coins paid to the left and right, gained */
  int8_t last_seat, last_kind, last_card, last_free;
  int8_t last_pay_l, last_pay_r, last_gain, last_stage;
  uint8_t last_inst, pad_[3];
} as_state;

/* the cheapest way for seat p to pay a cost: coins to each neighbour (goods bought), whether it is possible */
typedef struct as_pay {
  bool ok;
  int8_t to_l, to_r, coins; /* coins: the card's own coin cost */
  int8_t bought;            /* goods bought from neighbours */
} as_pay;

typedef struct as_breakdown { int military, treasury, wonder, civic, trade, guild, science, total; } as_breakdown;

void as_setup(as_state *s, int players);
static inline int as_left(const as_state *s, int p) { return (p + 1) % s->players; }
static inline int as_right(const as_state *s, int p) { return (p + s->players - 1) % s->players; }
int as_turn(const as_state *s);
bool as_has(const as_state *s, int p, int card);
bool as_chain_free(const as_state *s, int p, int card);
as_pay as_price(const as_state *s, int p, const uint8_t cost[AS_RES], int coin_cost);
/* building: legal (not a second copy, paid or chained) and how it is paid */
bool as_can_build(const as_state *s, int p, int card, as_pay *pay, bool *free_chain);
bool as_can_stage(const as_state *s, int p, as_pay *pay);
int as_shields(const as_state *s, int p);
int as_count(const as_state *s, int p, unsigned what, int scope);
void as_production(const as_state *s, int p, int fixed[AS_RES], int *choices, uint8_t masks[AS_CITY + 4], bool trade_only);
int as_sym_count(const as_state *s, int p, int sym);
int as_sym_wild(const as_state *s, int p);
int as_science(const as_state *s, int p);
as_breakdown as_score(const as_state *s, int p);
int as_winner(const as_state *s); /* -1 before the end */
void as_standing(const as_state *s, int8_t order[AS_MAX_P]);
float as_move_value(const as_state *s, bk_move m); /* a quick heuristic (the cursor's suggestion, playouts) */
int as_battle_points(int age);
/* the coins a card's own effect brings when built (0 for most) */
int as_build_coins(const as_state *s, int p, int card);

extern const bk_game AS_RULES[AS_MAX_P + 1]; /* indexed by players (3, 4) */
void as_cpu_options(int level, cw_search_options *o);
void as_move_label(const as_state *s, bk_move m, char *buf, size_t cap);

#endif
