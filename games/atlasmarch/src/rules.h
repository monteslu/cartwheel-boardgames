/* Atlas March rules: a war for the world on a map of 42 real regions in six continents, for two to four players
 * (people or CPUs). Pure: a bk_game (the engine's cw_search_game), no engine calls but cw_rng and cw_hash.
 *
 * The goal is chosen first: conquer the world (every rival out of the game), or capitals (the shorter game: hold
 * your own capital and every rival's). The regions are dealt out at random (two players: a third share goes to a
 * neutral army that never attacks and never grows). Then the players take turns setting their starting troops down
 * one at a time on their own regions (35 each with three players, 30 with four; two players have 40 and the
 * neutral army 40, and a two-player turn sets two of your own and then one neutral). With capitals, each player
 * then names one of their regions as their capital.
 *
 * A turn:
 *   1. Troops: a third of your regions (at least 3), plus each continent you hold whole. Then you may trade in a
 *      set of three cards (three of one design, one of each, or any two with a wild) for more: 4, 6, 8, 10, 12, 15,
 *      then 5 more for each set after, counted over every set anyone trades. Five or more cards: you must trade. A
 *      traded card showing a region you hold puts 2 extra troops there. Set every troop down on your regions.
 *   2. Attack as often as you like: from a region of at least 2 troops into a rival's region next to it (by land or
 *      a sea lane). The attacker rolls 1 to 3 dice (always fewer than the troops there); the defender rolls 2 when
 *      2 or more troops defend, else 1 (always as many as allowed). Highest against highest, next against next; the
 *      defender wins ties. Or roll until it falls: the most dice each time until the region is taken or only 1
 *      troop is left to attack with. A region taken: move in at least as many troops as the last roll's dice
 *      (leaving 1 behind). A player with no regions is out and the taker gets their cards (6 or more in hand: trade
 *      down to 4 at once and set those troops down before attacking on).
 *   3. If you took a region this turn, draw one card (the pile is shuffled again from the traded cards when it runs
 *      out). Then one move: troops from one region to another of yours joined to it through your own regions.
 * Cards are face up for everyone: the one shared screen shows every hand.
 * A war still going after AM_MAX_ROUNDS rounds ends: the most regions wins (then the most troops).
 *
 * Nothing but the deal, the dice and the draw is random; the state is flat and memcpy-able. */
#ifndef AM_RULES_H
#define AM_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "map_data.h"

#define AM_MAX_P 4
#define AM_NEUTRAL 4    /* the neutral army's owner number (two players) */
#define AM_NCARDS 44    /* one card per region (0..41) and two wilds (42, 43) */
#define AM_WILD 3       /* the wild's design (0 foot, 1 horse, 2 cannon) */
#define AM_MAX_ROUNDS 100

enum { AM_GOAL_WORLD, AM_GOAL_CAPITALS };
enum {
  AM_PH_MODE,    /* the goal is chosen */
  AM_PH_DEAL,    /* chance: regions dealt, the first player drawn */
  AM_PH_SETUP,   /* starting troops, one at a time */
  AM_PH_CAPITAL, /* each player names a capital */
  AM_PH_TRADE,   /* trade card sets (or keep them) */
  AM_PH_PLACE,   /* set troops down */
  AM_PH_ATTACK,  /* attack, or stop */
  AM_PH_BATTLE,  /* chance: the dice */
  AM_PH_OCCUPY,  /* how many move into the region taken */
  AM_PH_DRAW,    /* chance: the card earned */
  AM_PH_FORTIFY, /* one move, or end the turn */
  AM_PH_OVER,
};
/* moves: field 0 the kind, then its arguments */
enum {
  AM_MV_MODE = 1, /* f1: the goal */
  AM_MV_SETUP,    /* f1: the region (yours, or a neutral one on the neutral step) */
  AM_MV_CAPITAL,  /* f1: the region */
  AM_MV_TRADE,    /* f1..f3: three cards, f4: the region the 2 extra troops go to + 1 (0: none) */
  AM_MV_KEEP,     /* keep the cards, go on to set troops down */
  AM_MV_PLACE,    /* f1: the region, f2|f3<<8: troops */
  AM_MV_ATTACK,   /* f1: from, f2: to, f3: dice */
  AM_MV_BLITZ,    /* f1: from, f2: to: roll until it falls */
  AM_MV_STOP,     /* no more attacks */
  AM_MV_OCCUPY,   /* f2|f3<<8: troops that move in */
  AM_MV_FORTIFY,  /* f1: from, f2: to, f3|f4<<8: troops */
  AM_MV_END,      /* end the turn without a move */
  AM_MV_KINDS
};
/* chance outcomes (the search's; the match rolls real dice through chance()) */
#define AM_EV_CARD 103 /* last_kind: a card drawn */
enum { AM_OC_ROLL = 1 /* f1: attacker's loss, f2: defender's */, AM_OC_BLITZ /* f1|f2<<8: attacker's troops left, f3|f4<<8: defender's */, AM_OC_CARD /* f1 */ };

static inline bk_move am_mv(int kind, int a, int b, int c, int d) { return bk_move_pack(kind, a, b, c, d, 0, 0, 0); }
static inline bk_move am_mv_cnt(int kind, int a, int b, int n) { return bk_move_pack(kind, a, b, n & 0xff, (n >> 8) & 0xff, 0, 0, 0); }
static inline int am_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int am_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int am_mv_b(bk_move m) { return bk_move_field(m, 2); }
static inline int am_mv_c(bk_move m) { return bk_move_field(m, 3); }
static inline int am_mv_d(bk_move m) { return bk_move_field(m, 4); }
static inline int am_mv_count(bk_move m) { return bk_move_field(m, 3) | bk_move_field(m, 4) << 8; } /* FORTIFY */
static inline int am_mv_place_n(bk_move m) { return bk_move_field(m, 2) | bk_move_field(m, 3) << 8; }
static inline bk_move am_mv_place(int t, int n) { return bk_move_pack(AM_MV_PLACE, t, n & 0xff, (n >> 8) & 0xff, 0, 0, 0, 0); }
static inline bk_move am_mv_occupy(int n) { return bk_move_pack(AM_MV_OCCUPY, 0, n & 0xff, (n >> 8) & 0xff, 0, 0, 0, 0); }
static inline int am_mv_occupy_n(bk_move m) { return bk_move_field(m, 2) | bk_move_field(m, 3) << 8; }

typedef struct am_state {
  int32_t players, goal, phase, cur, first, round, turns, decisions;
  int32_t chooser;               /* AM_PH_MODE: who picks the goal */
  int32_t pending;               /* troops still to set down */
  int32_t setup_step;            /* two players: 0, 1 own troops, 2 the neutral one */
  int32_t sets_traded;
  int32_t took;                  /* regions taken this turn */
  int32_t forced;                /* AM_PH_TRADE after taking a player out: trade down to 4, then back to attacking */
  int32_t bat_from, bat_to, bat_dice, bat_blitz; /* the attack being rolled (bat_dice 0 on a blitz) */
  int32_t occ_from, occ_to, occ_min;             /* AM_PH_OCCUPY */
  int32_t winner;                /* -1 until the end */
  int16_t setup_left[AM_MAX_P + 1]; /* starting troops still to set, per player and the neutral army */
  int16_t pad16;
  int8_t owner[AM_NTERR];        /* 0..3 a player, AM_NEUTRAL, -1 nobody (before the deal) */
  int8_t capital[AM_MAX_P];      /* -1 none */
  int8_t out[AM_MAX_P];          /* 1 once a player is out */
  int8_t out_order[AM_MAX_P];    /* who went out, in order (-1) */
  int16_t troops[AM_NTERR];
  int16_t pad2[3];
  uint64_t hand[AM_MAX_P];       /* cards held, a bit each */
  uint64_t deck, used;           /* the draw pile, the traded cards (shuffled back when the pile is empty) */
  /* what the view shows of the last roll: dice (0: none), losses this attack, rolls this attack */
  int8_t dice_a[3], dice_d[2], roll_seat, pad8[2];
  int32_t rolls, lost_a, lost_d, roll_serial;
  /* the last thing that happened (for the view): kind, seat, two arguments, a value */
  int32_t last_kind, last_seat, last_a, last_b, last_n;
} am_state;

extern const bk_game AM_RULES[AM_MAX_P + 1]; /* by player count (2..4); the CPU evaluates as Hard */
/* the rules as a CPU of `level` searches them (its evaluation) */
void am_rules_for(int players, int level, bk_game *out);

/* setup: goal -1 asks `chooser` first (AM_PH_MODE); else that goal and straight to the deal */
void am_setup(am_state *s, int players, int goal, int chooser);
int am_turn(const am_state *s);
bool am_legal(const am_state *s, bk_move m); /* any legal decision of the seat to move (every troop count) */
int am_moves(const am_state *s, bk_move *out, int cap); /* the listed sample (every kind and target; counts: one, half, all) */
void am_apply(am_state *s, bk_move m);  /* a decision, or a chance outcome */

/* facts for the rules, the CPU and the view */
int am_card_design(int card);
int am_regions_of(const am_state *s, int who);
int am_troops_of(const am_state *s, int who);
int am_income(const am_state *s, int who);          /* territories and continents, before cards */
bool am_holds_continent(const am_state *s, int who, int c);
int am_set_value(int sets_traded);                  /* what the next set is worth */
bool am_is_set(int a, int b, int c);
bool am_hand_has_set(uint64_t hand);
int am_hand_count(uint64_t hand);
int am_alive(const am_state *s);                    /* players still in */
int am_seat_owner(const am_state *s, int t);
bool am_adjacent(int a, int b);
/* regions joined to `from` through its owner's own regions (a bit each, `from` itself excluded) */
uint64_t am_reach(const am_state *s, int from);
int am_capitals_held(const am_state *s, int who);   /* rivals' capitals held */
int am_standing(const am_state *s, int8_t *out);    /* seats best first; returns players */
int am_score(const am_state *s, int who);           /* for the results: regions, or capitals in a capital game */

/* the CPU */
float am_move_value(const am_state *s, bk_move m);   /* a quick rating of a move for its mover (the table's suggestion) */
void am_cpu_options(int level, cw_search_options *o);
void am_evaluate(const am_state *s, float score[BK_MAX_SEATS], int level);
void am_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user);
uint64_t am_hash(const am_state *s);
extern const char *const AM_DESIGN_NAMES[4];

#endif
