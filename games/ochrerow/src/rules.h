/* Ochre Row: the rules, pure and headless (bk_game.h). Pigment traders on a street of colourmen turn cheap ochre
 * into cinnabar, malachite and lapis with their trade cards, and spend the pigments on painters' commissions.
 *
 * Every trader starts with two trade cards (gather two ochre; refine twice) and a few ochre. A turn is one of:
 *   - play a trade card from your hand (it goes to your played pile):
 *       gather: add the pigments it shows;
 *       refine: raise up to N cubes one grade each (ochre, cinnabar, malachite, lapis), a cube may go up more than once;
 *       swap:   pay the left side for the right side, once or as many times as you can pay;
 *   - take a trade card from the open row of six: the first is free, each one further along costs one cube left on every
 *     card before it (the trader chooses which cube goes where); cubes lying on the card taken come with it;
 *   - rest: every played card goes back to your hand;
 *   - claim a commission from the open row of five by paying its cubes: its points are yours, and the first two
 *     commissions carry a gold coin (3 points) and a silver coin (1 point) while they last (when the gold runs out the
 *     silver moves to the first commission).
 * A trader holds at most ten cubes at the end of a turn: past ten, they choose which go back, one at a time.
 * The trade row and the commission row close up toward the start and refill from their decks (chance draws).
 *
 * End: when a trader claims a fifth commission (four players) or a sixth (two or three), the round is played out so
 * everyone has had as many turns; then points: commissions, coins, and one per cube that is not ochre. A tie goes to
 * the trader later in turn order. Open hands: every card in every hand, every played pile and every commission
 * claimed lies face up for everyone (the original hides nothing that memory could not keep). */
#ifndef OCHREROW_RULES_H
#define OCHREROW_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

#define OR_GOODS 4          /* ochre, cinnabar, malachite, lapis */
#define OR_CHEST 10         /* cubes kept at the end of a turn */
#define OR_STARTERS 8       /* two a seat: card 2s gathers, 2s + 1 refines */
#define OR_DECK_CARDS 43    /* the trade deck */
#define OR_CARDS (OR_STARTERS + OR_DECK_CARDS)
#define OR_TRADE_KINDS 45   /* card definitions: the two starters, then the trade deck's */
#define OR_COMMS 36
#define OR_ROW 6            /* trade cards open */
#define OR_CROW 5           /* commissions open */
#define OR_NONE 0xff
#define OR_MAX_TURNS 400    /* a stall's end (never reached in play: the tests check) */
#define OR_SETUP_SEQ 2      /* seq numbers 0 and 1 are the starting cards */

typedef enum { OR_GATHER, OR_REFINE, OR_SWAP } or_kind;
typedef struct or_trade {
  uint8_t kind, steps;     /* steps: a refine card's */
  uint8_t in[OR_GOODS];    /* a swap's price */
  uint8_t out[OR_GOODS];   /* a gather's pigments, a swap's return */
} or_trade;
typedef struct or_comm {
  uint8_t cost[OR_GOODS];
  uint8_t points;
} or_comm;

/* the definition of card id c (0..OR_CARDS-1) */
const or_trade *or_trade_of(int card);
const or_comm *or_comm_of(int comm);

enum { OR_AT_DECK = 0, OR_AT_ROW, OR_AT_HAND, OR_AT_PLAYED, OR_AT_OUT };
enum { OR_PH_ACT = 0, OR_PH_DROP, OR_PH_DEAL_TRADE, OR_PH_DEAL_COMM, OR_PH_OVER };
enum { OR_COMM_DECK = 0, OR_COMM_ROW, OR_COMM_CLAIMED };

typedef struct or_seat {
  uint8_t goods[OR_GOODS];
  uint8_t gold, silver, ncomm, pad;
  uint16_t comm_points, pad2;
} or_seat;

typedef struct or_state {
  uint8_t players, seat, phase, end_called; /* end_called: a trader reached the goal; the round plays out */
  uint8_t goal, gold, silver, setup;        /* setup: the opening deal is still running */
  uint16_t turns, next_seq;
  uint8_t row[OR_ROW];                      /* trade card ids, OR_NONE empty (always packed toward slot 0) */
  uint8_t row_goods[OR_ROW][OR_GOODS];      /* cubes lying on each open trade card */
  uint8_t crow[OR_CROW];                    /* commission ids, OR_NONE empty (packed toward slot 0) */
  uint8_t where[OR_CARDS], owner[OR_CARDS]; /* OR_AT_* and the seat holding it */
  uint16_t seq[OR_CARDS];                   /* when a card came into its owner's hand (the view keeps hands in order) */
  uint8_t cwhere[OR_COMMS], cowner[OR_COMMS];
  uint8_t cseq[OR_COMMS];                   /* the order commissions were claimed in */
  uint16_t tdeck[OR_DECK_CARDS];            /* the trade deck (unordered: a draw is a chance pick) */
  uint16_t cdeck[OR_COMMS];
  int32_t tdeck_n, cdeck_n;
  or_seat s[BK_MAX_SEATS];
} or_state;

/* move kinds (field 0) */
enum {
  OR_MV_GATHER = 1, /* f1 card */
  OR_MV_REFINE,     /* f1 card, f2 ochre raised, f3 cinnabar raised, f4 malachite raised (steps from each grade) */
  OR_MV_SWAP,       /* f1 card, f2 times */
  OR_MV_TAKE,       /* f1 slot, f2..f6 the pigment left on slot 0..4 (OR_NONE past the slot) */
  OR_MV_CLAIM,      /* f1 slot */
  OR_MV_REST,
  OR_MV_DROP,       /* f1 pigment: one cube back (past ten) */
  OR_MV_PASS,       /* only when nothing else is legal */
  OR_MV_DEAL_TRADE, /* chance: f1 card id joins the trade row */
  OR_MV_DEAL_COMM,  /* chance: f1 commission joins the commission row */
};

static inline int or_kind_of(bk_move m) { return bk_move_field(m, 0); }
static inline bk_move or_mv(int k, int a, int b, int c, int d) { return bk_move_pack(k, a, b, c, d, 0, 0, 0); }
/* a take: pay[j] the pigment left on slot j (j < slot) */
bk_move or_mv_take(int slot, const uint8_t *pay);

void or_new(or_state *st, int players);
void or_rules(bk_game *g, int players);
/* the rules' own check of a move (a take may leave its cubes in any order; moves() lists one order per set) */
bool or_legal(const void *state, bk_move m, void *user);
/* "play Refine: ochre to cinnabar twice" and the like (logs, tests, the CPU caption) */
void or_label(const void *state, bk_move m, char *buf, size_t cap, void *user);

/* queries */
int or_chest(const or_seat *p); /* cubes held */
int or_score(const or_state *st, int seat);
int or_goal(int players);       /* commissions that end the game: 5 with four, 6 with two or three */
/* the coin a commission slot carries now: 2 gold, 1 silver, 0 none */
int or_coin_at(const or_state *st, int slot);
bool or_can_pay(const or_seat *p, const uint8_t *cost, int times);
/* winner seat (ties to the later seat), -1 before the end */
int or_winner(const or_state *st);
/* the hand / played pile of a seat, in the order the cards came (count) */
int or_cards_at(const or_state *st, int seat, int where, uint8_t *out);
/* a refine's result: goods after raising u[0] ochre, u[1] cinnabar, u[2] malachite; false when not possible */
bool or_refine_result(const uint8_t *goods, const uint8_t *u, uint8_t *out);

/* the bk_game callbacks (exposed for tests) */
int or_moves(const void *state, bk_move *out, int cap, void *user);
void or_apply(void *state, bk_move m, void *user);
int or_turn(const void *state, void *user);
bool or_terminal(const void *state, void *user);
void or_evaluate(const void *state, float score[BK_MAX_SEATS], void *user);
int or_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user);

#endif
