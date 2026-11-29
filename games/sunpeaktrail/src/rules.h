/* Sunpeak Trail: the rules, pure and headless (no engine calls besides cw_rng / cw_hash).
 *
 * The rules in our words:
 *   Two to four expeditions race from the landing to the sun terrace across a chain of map pieces. Every hex has a
 *   terrain and a strength: jungle needs jungle strength, water needs paddling, a village needs coins, rubble makes
 *   you discard cards, a camp makes you remove cards from your deck for good; mountains and cave rocks stop you, and
 *   no two explorers share a hex (the goal hexes excepted).
 *   Everyone starts with the same eight cards (three Bushwalkers: jungle 1, four Peddlers: coin 1, one Oarsman:
 *   water 1) and holds four. Hands are open: everyone sees every card.
 *   A turn: play cards from your hand in any order.
 *     Move: one card takes you through hexes of its own terrain while their strengths add up to no more than the
 *       card's (a jungle 3 crosses three jungle 1 hexes, or a jungle 1 and a jungle 2); a wild card picks one
 *       terrain for the whole move. Cards never add together for one hex, and a card's leftover strength is lost.
 *     Rubble and camps: step onto one by discarding (rubble) or removing (camp) as many cards from your hand as its
 *       strength.
 *     Barriers: some borders between pieces are closed until someone pays for them with one card of that terrain
 *       and strength (or discards for a rockfall); whoever opens it keeps it.
 *     Buy: one card a turn from the market, paid with cards from your hand: a coin card is worth its coins, any
 *       other card half a coin (the game spends coin cards first, then your weakest other cards). When one of the six market stacks is sold out, the next buy may take a card from the
 *       reserve, and its stack fills the empty market place.
 *     Actions: some cards draw more cards, let you remove cards from your deck, or guide you one hex whatever it
 *       needs. Single-use cards leave the game once played.
 *     Caves: end a move next to a cave and take its top find (once per cave a turn): a one-use bonus card kept
 *       beside your hand until you use it.
 *     End the turn: discard what you played and, by choice, the rest of your hand (or keep it), then draw back up
 *     to four. The draw pile is reshuffled from the discards when it runs out.
 *   The end: when an explorer reaches a goal hex, the round is played out so everyone has had the same number of
 *   turns. Of those who reached the goal, the one who opened the most barriers wins, then the one with the most
 *   barrier strength, then the one who sat later in the turn order. After 60 rounds with nobody there the game
 *   ends and the explorer nearest the goal wins (a guard: it never happened in testing). */
#ifndef SP_RULES_H
#define SP_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "cartwheel/core.h"
#include "maps.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SP_MAX_P 4
#define SP_HAND 4
#define SP_MARKET 6
#define SP_STOCK 3
#define SP_ROUND_CAP 60

/* card types */
enum {
  C_BUSH, C_PEDDLER, C_OARS,                       /* the starting cards */
  C_RANGER, C_WAYFINDER, C_VINEBLADE,              /* jungle */
  C_RIVERPILOT, C_CANOE,                           /* water */
  C_MERCHANT, C_BANKER, C_GOLDCACHE,               /* coins */
  C_DRIFTER, C_WANDERER, C_GLIDER,                 /* wild */
  C_LOOKOUT, C_ALMANAC, C_BOTANIST, C_DIARY, C_GUIDE, /* actions */
  C_FIND_VINE, C_FIND_PADDLE, C_FIND_COIN, C_FIND_CHARM, /* cave finds */
  SP_NCARDS
};
#define SP_FIRST_MARKET C_RANGER
#define SP_LAST_MARKET C_GUIDE
#define SP_FIRST_FIND C_FIND_VINE
enum { SP_K_JUNGLE, SP_K_WATER, SP_K_COIN, SP_K_WILD, SP_K_ACTION };

typedef struct sp_card {
  const char *name;
  uint8_t kind;   /* SP_K_* */
  uint8_t power;  /* movement strength, or coins */
  uint8_t cost;   /* market price (0 not for sale) */
  uint8_t single; /* leaves the game once played */
  uint8_t draw, trash; /* actions: cards drawn, cards you may then remove */
  uint8_t guide;  /* moves you one hex whatever it needs */
  const char *text; /* what it does, in a few words */
} sp_card;
extern const sp_card SP_CARDS[SP_NCARDS];

/* zones of a player's cards (counts per type) */
enum { Z_DECK, Z_HAND, Z_PLAY, Z_DISC, Z_TRAY, SP_NZONES };

enum { PH_DEAL, PH_ACT, PH_PAY, PH_TRASH, PH_DRAW, PH_OVER };
/* move kinds (field 0) */
enum {
  M_MOVE = 1, /* card (f1), destination hex (f2), terrain used (f3) */
  M_ENTER,    /* rubble or camp hex (f1): pay with cards from the hand next */
  M_CLEAR,    /* barrier (f1), with card (f2) or SP_NO (a rockfall: discard next), terrain (f3) */
  M_BUY,      /* card type (f1) */
  M_ACTION,   /* play action card (f1) */
  M_GUIDE,    /* guide card (f1) to hex (f2) */
  M_PAY,      /* discard or remove card (f1) to pay for rubble, a camp or a rockfall */
  M_TRASH,    /* remove card (f1) from your deck (after an action that allows it) */
  M_TRASH_DONE,
  M_END,      /* end the turn: f1 1 keeps the rest of the hand, 0 discards it */
  M_DRAW = 20 /* chance: a card of type f1 */
};

enum { EV_NONE, EV_MOVE, EV_ENTER, EV_CLEAR, EV_BUY, EV_ACTION, EV_PAY, EV_TRASH, EV_END, EV_DRAW, EV_FIND, EV_GOAL, EV_RESHUFFLE };

typedef struct sp_state {
  int16_t players, map, phase, cur, round, moves_played, winner, reason;
  int16_t drawer, draw_left, owe, owe_trash, owe_hex, owe_block, trash_left, after_draw;
  int16_t pool_half, bought, finished_any, deal_p;
  int16_t ev[4]; /* the last event: EV_*, a, b, c */
  uint8_t pos[SP_MAX_P], done[SP_MAX_P], blocks_won[SP_MAX_P], block_value[SP_MAX_P];
  uint8_t zone[SP_MAX_P][SP_NZONES][SP_NCARDS];
  int8_t market[SP_MARKET];
  uint8_t stock[SP_NCARDS];
  uint8_t block_owner[SP_MAX_BLOCKS]; /* 0 standing, else the player + 1 */
  uint8_t cave_left[SP_MAX_CAVES], cave_find[SP_MAX_CAVES][SP_CAVE_FINDS]; /* finds from the top */
  uint8_t cave_mask; /* caves this player took from this turn */
  uint8_t pad[3];
} sp_state;

/* a fresh game on map `map` (SP_NMAPS) for 2..4 players; seed orders the cave finds */
void sp_init(sp_state *s, int players, int map, uint64_t seed);
/* a test start: a guide, a botanist and a field diary added to every deck (before the deal is resolved) */
void sp_test_kit(sp_state *s);

/* bk_game callbacks */
int sp_moves(const void *state, bk_move *out, int cap, void *user);
void sp_apply(void *state, bk_move m, void *user);
int sp_turn(const void *state, void *user);
bool sp_terminal(const void *state, void *user);
void sp_evaluate(const void *state, float score[BK_MAX_SEATS], void *user);
int sp_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user);
bk_move sp_playout(const void *state, const bk_move *moves, int n, cw_rng *rng, void *user);
void sp_label(const void *state, bk_move m, char *buf, size_t cap, void *user);

void sp_game(bk_game *g, int players);
/* the CPU planner: the same rules ending at the end of the current turn, scored by the turns still needed */
void sp_search_game(bk_game *g, int players, int level); /* level: Hard plans by terrain, Easy and Normal by the plain estimate */
/* the CPU at a level (0 Easy, 1 Normal, 2 Hard) */
void sp_cpu_options(int level, uint64_t seed, cw_search_options *o);
extern float sp_tune[6]; /* the CPU bench: per level, nodes and mistake (0: the built-in levels) */

/* queries for tests and the view */
const sp_map *sp_map_of(const sp_state *s);
int sp_count(const sp_state *s, int p, int zone);
int sp_owned(const sp_state *s, int p); /* cards in the deck, hand, play area and discards */
bool sp_occupied(const sp_state *s, int hex, int except);
bool sp_buyable(const sp_state *s, int type); /* in the market (or the reserve with a market place empty) and in stock */
bool sp_reserve_open(const sp_state *s);
int sp_card_half(int type); /* coins it is worth, in halves */
/* the cards a buy of `cost` spends from player p's hand and finds (false: the hand cannot pay) */
bool sp_pay_plan(const sp_state *s, int p, int cost, uint8_t hand_used[SP_NCARDS], uint8_t tray_used[SP_NCARDS]);
int sp_card_power(int type, int kind); /* movement strength for terrain kind (SP_JUNGLE..SP_VILLAGE) */
/* the hexes on the cheapest way card type t (terrain kind) takes the current player to hex `dest`, from the hex
 * after the start to dest; returns the count (0 when it cannot) */
int sp_path(const sp_state *s, int type, int kind, int dest, uint8_t *out, int cap);
/* turns an explorer still needs, as the CPU estimates it (the race's standing) */
float sp_turns_left(const sp_state *s, int p);
float sp_turns_left_by(const sp_state *s, int p, bool by_terrain);
int sp_goal_distance(const sp_state *s, int p); /* hexes on the cheapest way to the goal */
uint64_t sp_hash(const sp_state *s);
bool sp_block_adjacent(const sp_state *s, int b, int hex);

#ifdef __cplusplus
}
#endif
#endif
