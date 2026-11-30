/* Ashlar's cards and city-states, as data (cards.c). Every name and every effect is our own; the rules that read
 * them are in rules.c.
 *
 * Seven goods: four raw (timber, stone, clay, ore) and three crafted (glass, linen, parchment). A card has a kind
 * (its colour), a cost in goods and coins, and one effect: goods it makes, points, shields, a learning symbol,
 * coins, cheaper trade with a neighbour, or coins and points for things counted in its owner's city and/or the two
 * neighbours'. A card names up to two earlier cards that let it be built for free (a chain).
 *
 * Instances: each age's deck is a list of (card, fewest players); a game of n players uses every instance whose
 * fewest players is n or less. Age III adds n + 2 societies (purple) drawn from the ten. */
#ifndef AS_CARDS_H
#define AS_CARDS_H

#include <stdint.h>

#define AS_RES 7
enum { AS_TIMBER, AS_STONE, AS_CLAY, AS_ORE, AS_GLASS, AS_LINEN, AS_PARCHMENT };
#define AS_RAW_MASK 0x0f
#define AS_CRAFT_MASK 0x70

enum { AS_K_RAW, AS_K_CRAFT, AS_K_CIVIC, AS_K_TRADE, AS_K_MIL, AS_K_SCI, AS_K_GUILD, AS_KINDS };
/* what a counting effect counts (bits of per_what): a kind's cards, wonder stages, defeats in battle */
#define AS_W_KIND(k) (1u << (k))
#define AS_W_STAGES (1u << 7)
#define AS_W_DEFEATS (1u << 8)
#define AS_SCOPE_SELF 1
#define AS_SCOPE_NEIGH 2
/* trade: goods bought for 1 coin instead of 2 */
#define AS_TR_RAW_L 1 /* raw goods from the left neighbour */
#define AS_TR_RAW_R 2 /* raw goods from the right neighbour */
#define AS_TR_CRAFT 4 /* crafted goods from both */

#define AS_SYMS 3 /* learning symbols: healing, gears, writing */

typedef struct as_card {
  const char *name;
  uint8_t kind;
  const char *cost; /* goods letters T S C O G L P, and $ for each coin */
  const char *prod; /* goods made each turn: "TT" two timber, "C/O" one of clay or ore */
  uint8_t vp, shields, sym, coins; /* sym: 1..3 (0 none) */
  uint8_t trade;
  uint16_t per_what;
  uint8_t per_scope, per_coin, per_vp;
  uint8_t sym_wild;  /* counts as any one learning symbol at the end */
  uint8_t from[2];   /* chain: built free when the city holds either card */
} as_card;

/* card ids (0 is none) */
enum {
  AS_NONE,
  /* age I */
  C_WOODCUTTERS, C_ROCKCUT, C_RIVERCLAY, C_COPPERSEAM, C_KILNFIELD, C_HILLCAMP, C_MARLPIT,
  C_GLASSBLOWERS, C_WEAVERS, C_REEDPRESS,
  C_BATHHOUSE, C_SHRINE, C_PLAYHOUSE, C_ALMSHOUSE,
  C_UPRIVER, C_DOWNRIVER, C_BAZAAR, C_INN,
  C_PALISADE, C_MUSTERHALL, C_WATCHTOWER,
  C_HERBALIST, C_TOOLSHOP, C_SCRIBES,
  /* age II */
  C_SAWPIT, C_STONEWORKS, C_BRICKFIELD, C_SMELTER,
  C_CISTERN, C_SUNTEMPLE, C_STATUE, C_LAWCOURT,
  C_AGORA, C_CARAVANYARD, C_ORCHARD, C_SPICEMARKET,
  C_WALLS, C_HORSELINES, C_BOWRANGE, C_DRILLYARD,
  C_INFIRMARY, C_FOUNDRYSCHOOL, C_ARCHIVE, C_SCHOOLHOUSE,
  /* age III */
  C_ALLGODS, C_GARDENS, C_COUNCIL, C_PALACE, C_ASSEMBLY,
  C_HARBOUR, C_BEACONHALL, C_GAMESFIELD, C_COUNTINGHOUSE,
  C_BASTIONS, C_ARMOURY, C_SIEGEYARD, C_CHAMPIONS,
  C_HEALERS, C_STARTOWER, C_SCROLLS, C_LYCEUM, C_STUDYHALL,
  /* societies */
  C_G_MASONS, C_G_ARTISANS, C_G_TRADERS, C_G_SAGES, C_G_WATCHERS, C_G_TACTICIANS, C_G_SHIPWRIGHTS, C_G_SCHOLARS,
  C_G_MAGISTRATES, C_G_ARCHITECTS,
  AS_CARD_TYPES
};
#define AS_FIRST_GUILD C_G_MASONS
#define AS_GUILDS 10

extern const as_card AS_CARDS[AS_CARD_TYPES];

typedef struct as_instance { uint8_t card, age, minp; } as_instance;
extern const as_instance AS_DECK[];
extern const int AS_DECK_N;
/* card instances: hands, cities and piles hold these (each physical card its own id), AS_DECK first, then the ten
 * societies; as_type gives the card */
#define AS_INSTANCES 88
int as_type(int inst);
int as_inst_of(int card); /* the first instance of a card (tests) */

/* city-states and their wonders: three stages each, built by setting a card from hand under it */
enum { AS_P_NONE, AS_P_ANY_RAW, AS_P_SYM_WILD, AS_P_TRADE_RAW, AS_P_TRADE_CRAFT };
typedef struct as_stage { const char *cost; uint8_t vp, shields, coins, power; } as_stage;
typedef struct as_civ {
  const char *name, *wonder;
  uint8_t base; /* the good the city-state makes from the start (neighbours may buy it) */
  as_stage stage[3];
} as_civ;
#define AS_CIVS 7
extern const as_civ AS_CIV[AS_CIVS];

extern const char *const AS_RES_NAMES[AS_RES];
extern const char *const AS_KIND_NAMES[AS_KINDS];
extern const char *const AS_SYM_NAMES[AS_SYMS];

/* parsed costs and products (filled on first use; pure data) */
typedef struct as_parsed {
  uint8_t cost[AS_RES];
  uint8_t coin_cost;
  uint8_t prod_mask; /* one bit: a fixed good (prod_n of it); several: one of them a turn */
  uint8_t prod_n;
} as_parsed;
const as_parsed *as_card_parsed(int card);
void as_parse_cost(const char *s, uint8_t cost[AS_RES], uint8_t *coins);

#endif
