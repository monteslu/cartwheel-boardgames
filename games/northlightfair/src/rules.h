/* Northlight Fair: the rules, pure (a bk_game: the engine's cw_search_game). No engine calls but cw_rng / cw_hash.
 *
 * A trading fair in the far north over three seasons, for two to four traders. Goods come out of a cloth bag one at
 * a time onto the fair's row of eight stalls. On your turn you either draw a good from the bag onto the row, or ring
 * the bell to put the whole row up for sale. Everyone then bids once, in turn, starting on the bell ringer's left
 * and ending with the ringer: a bid is one of your face-up seal stones, and it must beat the best bid so far. The
 * best bid takes the whole row, and that stone goes to the middle of the table; the winner takes the stone that was
 * in the middle, face down (it is theirs again next season). A ringer whose bell nobody answered must bid.
 *
 * Drawing a northern light (the special good) also starts a sale, and the drawer may pass like anyone. The fourth
 * light of a season ends it at once, and so does the last face-up stone being spent. Hazards in a lot cost the winner
 * two goods of the kind they strike.
 *
 * Scoring at each season's end (everyone starts on 10 points):
 *   amber          3 each, then spent
 *   banners        the most banners +5, the fewest -2 (kept; nothing when everyone has the same)
 *   fields, rain   with at least one rain this season: 1 for every field and every rain (fields kept, rain spent)
 *   crafts         by kinds held: none -5, three +5, four +10, all five +15 (then spent)
 * and at the end of the third season:
 *   landmarks      1 a kind up to six, seven kinds 10, all eight 15; plus 5 / 10 / 15 for three / four / five of a kind
 *   seal stones    the highest total of stone numbers +5, the lowest -5
 * The highest score wins; a tie shares the win.
 *
 * The state is flat and memcpy-able; the bag is a count per kind and a draw is a chance node over it, so the next
 * good is never known in advance. */
#ifndef NF_RULES_H
#define NF_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define NF_MAX_SEATS 4
#define NF_TRACK 8   /* stalls on the row */
#define NF_TOKENS 4  /* seal stones a seat holds at most (3 with four traders) */
#define NF_SEASONS 3
#define NF_LIGHTS 4  /* the light that ends a season */
#define NF_START_SCORE 10

/* goods (tile kinds) */
enum {
  NF_AMBER = 0,
  NF_BANNER,
  NF_FIELD,
  NF_RAIN,
  NF_CRAFT0, /* five crafts: weaving, smithing, pottery, carving, brewing */
  NF_LAND0 = NF_CRAFT0 + 5, /* eight landmarks: hall, stone, bridge, tower, mill, pier, cairn, beacon */
  NF_LIGHT = NF_LAND0 + 8,
  NF_FEUD,  /* lose two banners */
  NF_FROST, /* lose two rains, then fields */
  NF_RAID,  /* lose two crafts */
  NF_STORM, /* lose two landmarks */
  NF_KINDS
};
#define NF_CRAFTS 5
#define NF_LANDS 8
static inline bool nf_is_craft(int k) { return k >= NF_CRAFT0 && k < NF_CRAFT0 + NF_CRAFTS; }
static inline bool nf_is_land(int k) { return k >= NF_LAND0 && k < NF_LAND0 + NF_LANDS; }
static inline bool nf_is_hazard(int k) { return k >= NF_FEUD && k <= NF_STORM; }

enum { NF_ACT, NF_DRAW, NF_BID, NF_OVER }; /* phases (NF_DRAW is a chance node) */

/* moves */
#define NF_MV_DRAW ((bk_move)1)
#define NF_MV_CALL ((bk_move)2)
#define NF_MV_PASS ((bk_move)3)
#define NF_MV_BID(slot) ((bk_move)(10 + (slot)))
#define NF_MV_GOOD(kind) ((bk_move)(100 + (kind))) /* chance: the good drawn */
static inline bool nf_mv_is_bid(bk_move m) { return m >= NF_MV_BID(0) && m < NF_MV_BID(NF_TOKENS); }

/* what ended the last sale or season (for the view) */
enum { NF_EV_NONE, NF_EV_SOLD, NF_EV_UNSOLD, NF_EV_DISCARDED, NF_EV_SEASON_LIGHTS, NF_EV_SEASON_STONES, NF_EV_SEASON_BAG };

/* one season's scoring, per seat, by line */
enum { NF_SC_AMBER, NF_SC_BANNER, NF_SC_FIELD, NF_SC_CRAFT, NF_SC_LAND, NF_SC_STONES, NF_SC_LINES };

typedef struct nf_state {
  int32_t players, season, phase;
  int32_t turn;     /* the seat to act (NF_ACT) */
  int32_t caller;   /* the seat who rang the bell or drew the light */
  int32_t forced;   /* 1: the sale was started by a light (the caller may pass) */
  int32_t bidder;   /* the seat to bid (NF_BID) */
  int32_t high, high_seat; /* the best bid so far (stone number, 0 none) and its seat (-1) */
  int32_t ask;      /* how many seats this sale has asked, the first on the caller's left */
  int32_t lights;   /* lights drawn this season */
  int32_t track_n, moves, sales;
  int32_t spent, lights_total; /* goods put out of the game (spent, struck, or a row nobody bought); lights drawn */
  int32_t score[NF_MAX_SEATS];
  int32_t last_season_gain[NF_MAX_SEATS][NF_SC_LINES]; /* the last season's scoring lines */
  int32_t last_event, last_winner, last_drawn, last_seat;
  uint8_t bag[NF_KINDS];
  uint8_t track[NF_TRACK];
  uint8_t have[NF_MAX_SEATS][NF_KINDS]; /* goods held (lights and hazards are never held) */
  uint8_t ntok;                    /* stones a seat holds */
  uint8_t tok[NF_MAX_SEATS][NF_TOKENS];  /* stone numbers */
  uint8_t used[NF_MAX_SEATS][NF_TOKENS]; /* 1: face down (spent this season) */
  uint8_t bid[NF_MAX_SEATS];       /* this sale: 0 not yet asked, 0xff passed (or could not beat the best), else the stone bid */
  uint8_t centre;                  /* the stone in the middle of the table */
} nf_state;

extern const bk_game NF_RULES2, NF_RULES3, NF_RULES4;
const bk_game *nf_rules(int players);

void nf_setup(nf_state *s, int players);
/* seats sharing the best score (bit mask), 0 while not over */
int nf_winners(const nf_state *s);
bool nf_terminal(const nf_state *s);
int nf_turn(const nf_state *s);
int nf_moves(const nf_state *s, bk_move *out, int cap);
void nf_apply(nf_state *s, bk_move m);
int nf_bag_total(const nf_state *s);
/* a seat's face-up stones (count) and whether it can still bid above `above` */
int nf_up_count(const nf_state *s, int seat);
int nf_stone_total(const nf_state *s, int seat);

/* The points a seat would have if the season ended now (and, in the last season, the game): what the view shows
 * as a running total, and the CPU's evaluation. */
int nf_projected(const nf_state *s, int seat);
/* What the lot on the row is worth to each seat now: its projected points with the lot (hazards struck) less
 * without it. */
void nf_lot_worth(const nf_state *s, int out[NF_MAX_SEATS]);
/* The season's scoring lines for every seat as the rules would score them now (final: also landmarks and stones). */
void nf_season_lines(const nf_state *s, bool final_season, int out[NF_MAX_SEATS][NF_SC_LINES]);

/* goods' plain names (for the HUD and how-to-play) */
const char *nf_kind_name(int kind);

#endif
