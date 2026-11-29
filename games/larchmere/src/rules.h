/* Larchmere: the rules, pure and headless.
 *
 * Each player keeps a lakeside estate of 34 hex spaces, every space a land kind (keep, workshop, lake, pasture,
 * quarry, archive) and a die number. Five seasons of five rounds; each round every player takes one turn:
 *   roll two dice, then use each die for one action:
 *     take   a tile from the stall whose number the die shows, into your three-slot store (a full store sends its
 *            oldest tile back to the bag)
 *     build  a tile from your store onto an empty space of its kind that shows the die's number and touches a
 *            tile already on your estate
 *     sell   every crate of goods whose number the die shows (points, and one silver)
 *     hire   two farmhands
 *   a farmhand turns a die up or down by one (six wraps to one); once a turn two silver buy a tile from the market.
 * Tiles act when built: a keep gives a free die of any number, a barge brings the goods waiting at one quay, a
 * flock scores its animals and the same kind already in that pasture, a quarry pays a silver each season, an
 * archive scroll scores at the end, and each workshop has its own effect. Filling a whole region scores its size
 * (1, 3, 6, 10, 15 ...) plus a season bonus that shrinks (10, 8, 6, 4, 2); the first to fill every space of a kind
 * gains 6, the second 3. At the end: scrolls, then a point per silver and per two farmhands or two unsold crates.
 *
 * The state is flat and fixed size (bk_game rules). Randomness is a chance node (turn() == BK_CHANCE): a season's
 * refill of the stalls and the market (drawn from an unordered bag), a round's crate of goods, a turn's dice. */
#ifndef LARCHMERE_RULES_H
#define LARCHMERE_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

/* land kinds (the estate's colours) */
enum { K_KEEP, K_CRAFT, K_LAKE, K_PASTURE, K_QUARRY, K_ARCHIVE, LM_KINDS };

/* workshops */
enum { W_WHARF, W_JOINERY, W_CHAPEL, W_DROVERS, W_INN, W_MINT, W_BELLTOWER, W_MOOT, LM_WORKSHOPS };
/* flocks */
enum { A_SHEEP, A_GOATS, A_CATTLE, A_GEESE, LM_ANIMALS };
/* archive scrolls (each scores at the end) */
enum { S_KEEPS, S_CRAFTS, S_FLOCKS, S_BARGES, S_QUARRIES, S_TRADE, S_SCROLLS, LM_SCROLLS };

/* tile ids: one byte; LM_NONE empty */
enum {
  T_KEEP = 0,
  T_CRAFT0 = 1,                         /* + workshop */
  T_FLOCK0 = T_CRAFT0 + LM_WORKSHOPS,   /* + animal * 3 + (size - 2), sizes 2..4 */
  T_BARGE = T_FLOCK0 + LM_ANIMALS * 3,
  T_QUARRY,
  T_SCROLL0,                            /* + scroll */
  LM_TILES = T_SCROLL0 + LM_SCROLLS
};
#define LM_NONE 0xff

#define LM_SPACES 34
#define LM_ROWS 5
#define LM_START 17    /* the keep every estate starts with (row 3, the middle) */
#define LM_STORE 3
#define LM_DEPOTS 6    /* the stalls, numbered 1..6 */
#define LM_DEPOT_SLOTS 4
#define LM_MARKET 4
#define LM_SEASONS 5
#define LM_ROUNDS 5    /* rounds a season */
#define LM_REGIONS 20

/* the estate map (rules.c): kind, die number and region of each space; neighbours */
typedef struct lm_space { uint8_t kind, number, region, row, col; int8_t x; } lm_space; /* x: half-hex columns */
extern const lm_space *const lm_map;          /* filled by lm_game / lm_init */
extern const uint8_t *const lm_region_size;
extern const uint8_t *const lm_region_kind;
extern int lm_nregions;
int lm_kind_spaces(int kind);
int lm_neighbours(int space, int out[6]);

enum {
  ST_REFILL,     /* chance: a season's stalls and market */
  ST_GOODS,      /* chance: a round's crate of goods onto a quay */
  ST_ROLL,       /* chance: the seat's two dice */
  ST_ACT,        /* the seat uses its dice */
  ST_BARGE,      /* a barge was built: choose the quay whose goods it brings */
  ST_FREE_TAKE,  /* a workshop: take a tile of some kinds from any stall */
  ST_FREE_SELL,  /* the wharf: sell goods of any number */
  ST_FREE_BUILD, /* the moot hall: build a stored tile on any matching space, whatever its number */
  ST_OVER
};

/* moves: bk_move_pack(type, a, b, c) */
enum {
  M_TAKE,    /* a die (0, 1, 2 the keep's free die, 3 an effect), b stall (0..5), c slot */
  M_BUILD,   /* a die, b store slot, c space */
  M_SELL,    /* a die, b goods number - 1 */
  M_HIRE,    /* a die */
  M_BUY,     /* b market slot */
  M_QUAY,    /* b quay (0..5) */
  M_SKIP,    /* an effect left unused */
  M_DONE,    /* end the turn (dice spent, a purchase still possible) */
  LM_MOVE_TYPES
};
#define LM_DIE_FREE 2
#define LM_DIE_EFFECT 3

typedef struct lm_player {
  uint8_t estate[LM_SPACES];   /* tile ids, LM_NONE empty */
  uint8_t store[LM_STORE];
  uint8_t goods[6];            /* crates by number */
  uint8_t workers, silver;
  uint16_t points;             /* points won during play (end scoring is added by lm_score) */
  uint8_t sold;                /* crates sold */
  uint8_t pad0;
} lm_player;

typedef struct lm_state {
  cw_rng rng;
  uint8_t players, phase, season, round;
  uint8_t first, seat, turns;  /* the round's first seat, the seat to act, turns played this round */
  uint8_t dice[3];             /* die values (1..6), 0 spent or absent; dice[2] the keep's free die (any number) */
  uint8_t bought;              /* the market used this turn */
  uint8_t effect;              /* ST_FREE_TAKE: a mask of land kinds that may be taken */
  uint8_t after;               /* the phase to go back to once an effect is done (ST_ACT) */
  uint8_t depot[LM_DEPOTS][LM_DEPOT_SLOTS];
  uint8_t market[LM_MARKET];
  uint8_t quay[6];             /* crates waiting at each quay */
  uint8_t bag[LM_TILES];       /* tiles still in the bag */
  uint8_t crates_left;         /* crates still to come */
  uint8_t kind_done[LM_KINDS]; /* players who have filled every space of a kind */
  uint8_t pad0[3];
  uint16_t moves_played;
  uint16_t pad1;
  lm_player p[BK_MAX_SEATS];
} lm_state;

static inline bk_move lm_move(int type, int a, int b, int c) { return bk_move_pack(type, a, b, c, 0, 0, 0, 0); }
static inline int lm_move_type(bk_move m) { return bk_move_field(m, 0); }
static inline int lm_move_a(bk_move m) { return bk_move_field(m, 1); }
static inline int lm_move_b(bk_move m) { return bk_move_field(m, 2); }
static inline int lm_move_c(bk_move m) { return bk_move_field(m, 3); }

void lm_init(lm_state *s, int players, uint64_t seed);
void lm_game(bk_game *g, int players);
int lm_moves(const lm_state *s, bk_move *out, int cap);
void lm_apply(lm_state *s, bk_move m);
int lm_turn(const lm_state *s);
bool lm_terminal(const lm_state *s);
void lm_chance(lm_state *s, cw_rng *rng);
int lm_outcomes(const lm_state *s, bk_move *out, uint32_t *weight, int cap);
void lm_evaluate(const lm_state *s, float score[BK_MAX_SEATS]);
uint64_t lm_hash(const lm_state *s);

/* tiles */
int lm_tile_kind(int tile);
int lm_tile_workshop(int tile); /* -1 when not one */
int lm_tile_animal(int tile);
int lm_tile_animals(int tile);  /* animals on a flock tile */
int lm_tile_scroll(int tile);
const char *lm_tile_name(int tile);
const char *lm_tile_effect(int tile);
extern const char *const lm_kind_name[LM_KINDS];
extern const char *const lm_kind_plural[LM_KINDS];

/* helpers the view, the match and the tests read */
int lm_cost(int die, int target);             /* farmhands to turn a die to the target number (0..3) */
int lm_die_cost(const lm_state *s, int die, int number); /* -1: that die cannot reach it */
bool lm_can_place(const lm_state *s, int seat, int tile, int space, bool any_number, int number);
int lm_region_points(int region, int season); /* filling it now */
bool lm_region_full(const lm_player *pl, int region);
int lm_open_spaces(const lm_player *pl, int kind); /* empty spaces of a kind that touch the estate */
int lm_scroll_points(const lm_player *pl, int scroll);
int lm_end_points(const lm_player *pl);       /* scrolls, silver, farmhands, crates */
int lm_score(const lm_player *pl);            /* points + end points */
int lm_tiebreak(const lm_player *pl);
unsigned lm_winners(const lm_state *s);
int lm_crate_points(int players);
int lm_filled(const lm_player *pl);
int lm_tiles_total(const lm_state *s);        /* every tile: bag, stalls, market, stores, estates */
void lm_move_label(const lm_state *s, bk_move m, char *buf, int cap);
float lm_move_worth(const lm_state *s, bk_move m);
/* the points a move would score at once (the preview); fills *region with a region it completes or -1 */
int lm_move_points(const lm_state *s, bk_move m, int *region);

#endif
