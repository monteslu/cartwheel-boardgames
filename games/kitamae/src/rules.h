/* Kitamae rules: a trading game of Edo-period Japan for two to four players (people or CPUs). Pure: a bk_game (the
 * engine's cw_search_game), no engine calls but cw_hash.
 *
 * The board (map_data.h, made by tools/gen-map.mjs) has 29 real towns joined by land roads and sea lanes; Osaka is the
 * capital, every other town lies in one of 13 provinces and makes one good. The goods, cheapest first: timber, rice,
 * iron, sake, silk. Each road or lane holds one traveller: porters walk the roads, boats sail the lanes.
 *
 * Every player has a hand of cards, all of it face up on the shared screen, and plays one card a turn onto their own
 * discard pile, then does what it says:
 *   - Builder: move travellers, as many steps in all as you have travellers on the board (a step goes to the next road
 *     or lane of the traveller's kind; one already taken by anyone is passed over for free but never stopped on), then
 *     build houses in towns at either end of a road or lane you stand on: one house a player a town, paid in coins (the
 *     town's good's base 1 to 5, times one more than the houses already there) and goods (timber and the town's good;
 *     a timber town takes timber and rice).
 *   - Steward: a province whose seal is up makes goods: each house there gives its owner one of its town's good, and
 *     you take one of the province's best good (two while you hold the chief's seal, which then passes to the player
 *     before you); the seal turns down. Or take coins for every seal that is down (1 for timber or rice, 2 for the
 *     rest) and turn them all up.
 *   - Merchant: take 3 coins (5 from a bought Merchant), then buy and sell up to two kinds of goods at the market's
 *     prices (timber 3, rice 4, iron 5, sake 6, silk 7).
 *   - Envoy: do what the top card of another player's discard pile does (not another Envoy).
 *   - Broker: buy up to two cards from the market row, paying each card's goods plus the extra good of its slot.
 *     Agent: buy one card, without the slot's extra.
 *   - Magistrate: take every card of your discard pile back into your hand, and a coin for each past three; then you
 *     may hire one traveller (one rice and one iron) into Osaka or a town where you have a house.
 *   - Settler: hire travellers (one rice and one iron each) into Osaka or towns where you have a house, or take 5 coins
 *     and one for each traveller you have on the board.
 *   - Forester, Farmer, Smith, Brewer, Weaver: every house of yours in a town of that good makes one more.
 * A storehouse holds twelve things: goods and the travellers not yet hired. What does not fit is lost.
 * The game ends when someone builds their fifteenth house or buys the market's last card: they take the bonus card
 * (7 points) and everyone else has one more turn. A safety cap of ours ends it, with no bonus card, after round
 * 100, far beyond any real game (the measured CPU games all end on their own long before it).
 *
 * Final score: every card you own (hand and discard) scores for its patron:
 *   Coin: one point per 10 coins of coins and goods (goods at their price); Town: one per house outside timber towns;
 *   Province: one per province with a house of yours; Trade: two per kind of good your houses make; Road: two per
 *   traveller on the board; Craft (the five makers): 3 (timber, rice) or 2 (iron, sake, silk) per town of that good
 *   where you have a house.
 * Most points wins; a tie goes to more coins, then to the later seat.
 *
 * The market holds 15 cards with two players, 21 with three and 26 with four (decks of 8, 7, 6 and 5 cards, the lowest
 * first), each costing one good (a maker two: its own and timber).
 *
 * Chance: the goods of the towns at setup (each town's good drawn from a pool by its distance from Osaka), and each
 * market card drawn from the deck of the lowest tier left. Both are chance nodes; nothing is hidden. Flat state. */
#ifndef KI_RULES_H
#define KI_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "map_data.h"

#define KI_MAX_P 4
#define KI_GOODS 5
#define KI_TRAVELLERS 6 /* 0..2 porters (roads), 3..5 boats (lanes) */
#define KI_MAX_HOUSES 15
#define KI_STORE 12
#define KI_MARKET 7
#define KI_START_CARDS 7
#define KI_MARKET_CARDS 26
#define KI_NCARD (KI_MAX_P * KI_START_CARDS + KI_MARKET_CARDS)
#define KI_TIERS 4
#define KI_BONUS_POINTS 7
#define KI_CAPITAL 0

enum { KI_TIMBER, KI_RICE, KI_IRON, KI_SAKE, KI_SILK };
enum { KI_P_COIN, KI_P_TOWN, KI_P_PROVINCE, KI_P_TRADE, KI_P_ROAD, KI_P_CRAFT, KI_PATRONS };
enum {
  KI_C_BUILDER, KI_C_STEWARD, KI_C_MERCHANT, KI_C_ENVOY, KI_C_BROKER, KI_C_AGENT, KI_C_MAGISTRATE, KI_C_SETTLER,
  KI_C_FORESTER, KI_C_FARMER, KI_C_SMITH, KI_C_BREWER, KI_C_WEAVER, KI_CTYPES
};
/* where a card is */
enum { KI_W_GONE = -2, KI_W_DECK = -1, KI_W_MARKET = 10, KI_W_HAND = 20, KI_W_DISCARD = 30 };
/* where a traveller is: in the storehouse, on link l (0..KI_NLINK-1), or in town t (KI_LOC_TOWN + t) */
#define KI_LOC_STORE (-1)
#define KI_LOC_TOWN 64

enum {
  KI_PH_SETUP,   /* chance: the towns' goods and the first market */
  KI_PH_PLAY,    /* play a card */
  KI_PH_MOVE,    /* Builder: pick up a traveller, or start building */
  KI_PH_DROP,    /* Builder: where the traveller goes */
  KI_PH_BUILD,   /* Builder: build houses */
  KI_PH_STEWARD, /* a province's goods, or the coins */
  KI_PH_TRADE,   /* Merchant: buy and sell */
  KI_PH_ENVOY,   /* whose card to copy */
  KI_PH_BUYCARD, /* Broker / Agent */
  KI_PH_HIRE,    /* Magistrate: hire one traveller, or not */
  KI_PH_SETTLER, /* Settler: hire travellers, or take coins */
  KI_PH_OVER,
};
/* moves: field 0 the kind, fields 1 and 2 its arguments */
enum {
  KI_MV_PLAY = 1, /* a: the card */
  KI_MV_LIFT,     /* a: the traveller (0..5) */
  KI_MV_DROP,     /* a: the link */
  KI_MV_BUILDNOW, /* stop moving, start building */
  KI_MV_BUILD,    /* a: the town */
  KI_MV_DONE,     /* end the turn */
  KI_MV_PROD,     /* a: the province */
  KI_MV_COINS,    /* Steward's or Settler's coins */
  KI_MV_BUY,      /* a: the good */
  KI_MV_SELL,     /* a: the good */
  KI_MV_COPY,     /* a: the seat */
  KI_MV_CARD,     /* a: the market slot */
  KI_MV_HIRE,     /* a: the town, b: 1 a boat */
  KI_MV_GOOD,     /* chance: a: the good the next town makes */
  KI_MV_DRAW,     /* chance: a: the card drawn */
};
#define KI_KINDS 16
static inline bk_move ki_mv(int kind, int a, int b) { return bk_move_pack(kind, a, b, 0, 0, 0, 0, 0); }
static inline int ki_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int ki_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int ki_mv_b(bk_move m) { return bk_move_field(m, 2); }

typedef struct ki_card_def {
  int8_t type, patron, tier; /* tier 0: a starting card */
  int8_t cost[KI_GOODS];
} ki_card_def;
extern const ki_card_def KI_CARD[KI_NCARD];

typedef struct ki_player {
  int16_t money, houses;
  int8_t goods[KI_GOODS];
  int8_t loc[KI_TRAVELLERS];
  int8_t pad[5];
} ki_player;

typedef struct ki_state {
  int32_t players, phase, cur, decisions, turns, tiers, rounds; /* rounds: the most the game lasts */
  int32_t card, action;  /* the card being carried out, and the action (an Envoy's copy differs from its card) */
  int32_t mp, lifted;    /* Builder: steps left, the traveller picked up (-1) */
  int32_t buys, surcharge, traded, bought, sold, hired; /* this action's counters and masks */
  int32_t end_by, final_left, chief, bonus;              /* the game's end, the chief's seal, the bonus card's owner */
  int32_t setup_next, refill, discard_seq;
  ki_player p[KI_MAX_P];
  int8_t good[KI_NTOWN];       /* -1 the capital, or not drawn yet */
  int8_t prov_up[KI_NPROV];
  int8_t prov_bonus[KI_NPROV];
  uint8_t house[KI_NTOWN];     /* a bit per seat */
  int8_t market[KI_MARKET];    /* card ids, -1 empty */
  int8_t where[KI_NCARD];
  int16_t order[KI_NCARD];     /* discard order (higher is on top) */
  int8_t pad[3];
  /* the last thing that happened (for the view): KI_MV_* kind, seat, two arguments and a value */
  int32_t last_kind, last_seat, last_a, last_b, last_v;
} ki_state;

extern const bk_game KI_RULES[KI_MAX_P + 1]; /* by player count (2..4) */
extern const bk_game KI_CPU_RULES[KI_MAX_P + 1]; /* the same, the steps inside an action left to the heuristic (search) */

extern const char *const KI_GOOD_NAMES[KI_GOODS];
extern const char *const KI_PATRON_NAMES[KI_PATRONS];
extern const char *const KI_CTYPE_NAMES[KI_CTYPES];
extern const int KI_PRICE[KI_GOODS];      /* market price */
extern const int KI_BASE[KI_GOODS];       /* a house's base cost in coins */
extern const int KI_SLOT_EXTRA[KI_MARKET]; /* the extra good each market slot costs (-1 none) */

void ki_setup(ki_state *s, int players);
int ki_turn(const ki_state *s);
int ki_rounds_for(int players);
int ki_round(const ki_state *s); /* 1.. */
int ki_winner(const ki_state *s); /* -1 not over */
int ki_standing(const ki_state *s, int8_t *out); /* seats best first; returns players */
uint64_t ki_hash(const ki_state *s);

/* the board */
int ki_town_prov(int t);
int ki_links_of(int t, int *out); /* links at a town */
bool ki_town_has_kind(int t, int sea);
int ki_town_grade(int t); /* 0..3, by distance from Osaka */
/* players */
int ki_store_used(const ki_state *s, int seat);   /* goods + travellers in the storehouse */
int ki_store_room(const ki_state *s, int seat);   /* free spaces */
int ki_on_board(const ki_state *s, int seat);     /* travellers on the board */
int ki_link_owner(const ki_state *s, int link);   /* -1 empty, else the seat */
int ki_traveller_on(const ki_state *s, int link); /* -1, else seat * KI_TRAVELLERS + index */
bool ki_has_house(const ki_state *s, int town, int seat);
int ki_houses_in(const ki_state *s, int town);
int ki_build_cost(const ki_state *s, int town, int goods[KI_GOODS]); /* coins; goods filled */
int ki_card_cost(const ki_state *s, int slot, bool surcharge, int goods[KI_GOODS]);
int ki_hand(const ki_state *s, int seat, int8_t *out);     /* card ids in a fixed order; returns the count */
int ki_discard(const ki_state *s, int seat, int8_t *out);  /* bottom first; returns the count */
int ki_discard_top(const ki_state *s, int seat);           /* -1 none */
int ki_deck_left(const ki_state *s);
int ki_steps_to(const ki_state *s, int seat, int traveller, int link); /* steps a move costs, -1 cannot stop there */
int ki_prov_coins(const ki_state *s);                       /* what a Steward's coins give now */
int ki_merchant_coins(int card);
/* the rules' numbers: the rules read them, and so do the words that explain each card (ki_card_words, ki_patron_words) */
typedef struct ki_rule_numbers {
  int merchant_coins[2];        /* a starting Merchant, a bought one */
  int trade_kinds;              /* kinds of goods a Merchant may trade */
  int buys_broker, buys_agent;  /* market cards a Broker, an Agent buys */
  int magistrate_free;          /* a Magistrate pays a coin for each card past this many */
  int magistrate_hires;         /* travellers a Magistrate may hire after */
  int settler_coins;            /* a Settler's coins, plus one for each traveller on the map */
  int steward_take, chief_take; /* a Steward's extra of a province's best good, with the chief's seal */
  int seal_coins[KI_GOODS];     /* a face-down seal's coins, by the province's best good */
  int coin_per_point;           /* Coin patron: coins and goods' worth for a point */
  int trade_pts, road_pts;      /* Trade patron: a kind of good made; Road patron: a traveller on the map */
  int craft_pts[KI_GOODS];      /* Craft patron: a town of that good with your house */
} ki_rule_numbers;
extern const ki_rule_numbers KI_RULE;
void ki_card_words(int card, char *buf, size_t cap);   /* what a card does, with every number */
void ki_patron_words(int card, char *buf, size_t cap); /* how a card's patron scores, with every number */
int ki_produced_kinds(const ki_state *s, int seat);
/* score */
typedef struct ki_breakdown { int patron[KI_PATRONS]; int bonus, total; } ki_breakdown;
ki_breakdown ki_score(const ki_state *s, int seat);
int ki_patron_value(const ki_state *s, int seat, int patron, int card); /* one card's points (card: a Craft card's good) */
int ki_final_score(const ki_state *s, int seat);

/* a heuristic value of a move for the mover (cursor start, playouts) */
float ki_move_value(const ki_state *s, bk_move m);
void ki_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
typedef struct ki_eval_weights { float coin, timber, house, card, reach; } ki_eval_weights;
extern ki_eval_weights KI_EVAL;
/* the CPU level 0..2 as search options */
void ki_cpu_options(int level, cw_search_options *o);

#endif
