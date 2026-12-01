/* Hoardwake: the rules, pure and headless (no engine calls besides cw_rng / cw_hash).
 *
 * The rules in our words:
 *   Two to four burglars sneak into the dragon's warren under the hill, grab one of its treasures and try to get back
 *   out through the gate before the dragon's wrath catches them.
 *   Decks: everyone starts with the same ten cards (six Pilfer: skill 1, two Clatter: noise 1, one Tiptoe: boots 1,
 *   one Scurry: skill 1 and boots 1) and draws five. Hands are open: your next five cards lie face up from the end of
 *   your turn, and you play all of them at the start of your next one (the table plays them for you, in order). A
 *   card drawn during the turn is played at once too.
 *   Playing cards gives this turn's skill (to buy cards), swords (to fight) and boots (to walk), and some give gold,
 *   healing, a draw, a rune step (a step to a next room that ignores footprints and monsters), or noise.
 *   Noise: each point puts one of your cubes in the noise pile. Hushing takes your own cubes back out of the pile, and
 *   what it cannot take back cancels noise you make later that turn.
 *   The deep row: six cards from the warren deck. Buy a hero or an item with skill (it goes to your discards), fight a
 *   monster with swords (you take its reward at once), or pay skill for a device (its effect happens now and the card
 *   leaves). Beside the row the reserve always offers a Sellsword, a Pathfinder and an Old Ledger, and a Cave Rat to
 *   fight. Buy and fight as often as your skill and swords allow.
 *   The warren: rooms joined by tunnels. A tunnel costs one or two boots; a fang on it hurts you one for each sword you
 *   cannot pay; a lock needs a key; an arrow lets you through one way only. A crystal cave stops your walking for the
 *   rest of the turn (a rune step still works). Rooms below the deep line are the depths.
 *   Treasures: seven rooms hold one treasure each (5 to 30). Take one when you are in its room (a satchel lets you
 *   carry a second); each treasure taken makes the dragon angrier. Secret caches: a room with a cache gives you its
 *   token when you walk in (gold, healing, a burst of skill or boots, or points), drawn at random.
 *   Shops: in a shop room pay 7 gold for a key, a satchel or a crown (10, 9, then 8 points).
 *   End of the turn: the played cards go to your discards, the deep row is filled up from the warren deck, and if a
 *   new card shows the dragon's mark, the dragon wakes. Then you draw your next five (the discards are shuffled into
 *   a new deck when it runs out).
 *   The dragon: when it wakes, every cube in the noise pile goes into its bag with its own black cubes, then it draws
 *   as many cubes as its anger (2 to 5, by the players and the treasures taken) plus one for each card in the row with
 *   the danger mark. Each of your cubes drawn is a wound. Ten wounds knock you out.
 *   Escaping: walk out through the gate holding a treasure and you are safe, with a 20-point escape bonus. The first
 *   burglar out (or knocked out) starts the countdown: on each of their later turns it ticks; ticks one to three wake
 *   the dragon with one, two, then three cubes more, and tick four knocks out everyone still inside.
 *   Knocked out in the depths: you score nothing. Knocked out above the deep line: the villagers drag you out; you
 *   keep your points but get no escape bonus.
 *   The end: when nobody is left inside. Points: treasures, gold, card points, cache points, crowns, the escape bonus.
 *   Most points wins; a tie goes to the bigger treasure, then the later seat. */
#ifndef HW_RULES_H
#define HW_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "cartwheel/core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HW_MAX_P 4
#define HW_HAND 5
#define HW_ROW 6
#define HW_HEALTH 10
#define HW_CUBES 30
#define HW_DRAGON_CUBES 24
#define HW_GOLD_ITEM 7
#define HW_ESCAPE_BONUS 20
#define HW_TURN_CAP 400 /* a guard: total turns before the game is called (never reached in testing) */

/* ── the warren ───────────────────────────────────────────────────────── */
#define HW_ROOMS 29
#define HW_OUTSIDE 29 /* beyond the gate */
#define HW_GATE 0
#define HW_MAX_EDGES 64
#define HW_NO 255
enum { RM_PLAIN, RM_CRYSTAL, RM_SHOP, RM_TREASURE, RM_MINOR, RM_MAJOR };
typedef struct hw_room {
  const char *name;
  float gx, gz;   /* on the board grid (0..12 across, 0..8 down) */
  uint8_t kind;   /* RM_* */
  uint8_t deep;   /* below the deep line */
  uint8_t value;  /* a treasure's points */
} hw_room;
typedef struct hw_edge {
  uint8_t a, b, boots, fangs, locked, oneway; /* oneway: only a to b */
} hw_edge;
extern const hw_room HW_ROOM[HW_ROOMS];
extern const hw_edge HW_EDGE[];
extern const int HW_NEDGES;

/* ── cards ────────────────────────────────────────────────────────────── */
enum { K_START, K_HERO, K_ITEM, K_DEVICE, K_MONSTER, K_RESERVE };
enum { FX_NONE, FX_RINGLEADER /* +1 skill per other hero played this turn */, FX_GONG /* each rival makes 2 noise */ };
typedef struct hw_card {
  const char *name;
  uint8_t kind;   /* K_* */
  uint8_t cost;   /* skill to buy or use, swords to defeat */
  int8_t skill, sword, boot, noise, gold, draw, heal, rune, trash, pts;
  int8_t acq_noise; /* noise when bought */
  uint8_t danger, mark; /* danger: one more cube a wake while in the row; mark: wakes the dragon when it comes up */
  uint8_t copies;   /* in the warren deck (reserve: in its stack) */
  uint8_t fx;
  const char *text; /* the full effect in words (the focus panel) */
} hw_card;

enum {
  C_PILFER, C_CLATTER, C_TIPTOE, C_SCURRY, /* the starting cards */
  C_SELLSWORD, C_PATHFINDER, C_LEDGER,     /* the reserve */
  C_RAT,                                   /* the reserve monster, never owned */
  C_TORCH, C_RUNNER, C_HUSHFOOT, C_SCROUNGER, C_BRAWLER, C_LOCKPICK, C_LADDER, C_SMOKE, C_AXE, C_SAGE, C_MAP, C_IDOL,
  C_HERBALIST, C_DIVER, C_ROBBER, C_CLOAK, C_CHRONICLER, C_SLAYER, C_QUEEN, C_CLEANSER, C_BARD, C_RINGLEADER,
  C_GONG, C_RUNEDOOR, C_POOL, C_FONT,
  C_BAT, C_GHOUL, C_TROLL, C_GOLEM, C_IMP, C_WRAITH,
  HW_NCARDS
};
#define HW_FIRST_DUNGEON C_TORCH
extern const hw_card HW_CARD[HW_NCARDS];
#define HW_GONG_NOISE 2 /* the Alarm Gong: the noise each rival still inside makes */
/* a card's rule in words, every number from its data (HW_CARD): what playing it gives (a monster: defeating it), its
 * points, the noise buying it makes, its danger and the dragon's mark */
void hw_card_words(int card, char *out, size_t cap);

/* secret caches: token kinds */
enum { S_PURSE, S_SALVE, S_SPARK, S_QUICK, S_COFFER, S_CHALICE, S_BALM, HW_NSECRETS };
#define HW_FIRST_MAJOR S_COFFER
typedef struct hw_secret {
  const char *name;
  int8_t gold, heal, skill, boot, pts;
  uint8_t count; /* in its pool */
  const char *text;
} hw_secret;
extern const hw_secret HW_SECRET[HW_NSECRETS];

/* market goods */
enum { G_KEY, G_SATCHEL, G_CROWN, HW_NGOODS };
extern const char *const HW_GOOD_NAME[HW_NGOODS];

/* ── the state ────────────────────────────────────────────────────────── */
enum { Z_DECK, Z_HAND, Z_PLAY, Z_DISC, HW_NZONES };
enum { ST_IN, ST_ESCAPED, ST_OUT };
enum { PH_DRAW, PH_ACT, PH_TRASH, PH_REFILL, PH_WAKE, PH_SECRET, PH_OVER };
/* what follows a run of draws */
enum { AFTER_DEAL, AFTER_TURN, AFTER_PLAY };

/* move kinds (field 0) */
enum {
  M_BUY = 1,  /* row slot (f1) */
  M_FIGHT,    /* row slot (f1) */
  M_DEVICE,   /* row slot (f1) */
  M_RESERVE,  /* reserve card (f1: C_SELLSWORD..C_LEDGER) */
  M_RAT,      /* fight the Cave Rat */
  M_GO,       /* walk a tunnel: edge (f1), toward room (f2) */
  M_RUNE,     /* rune step: edge (f1), toward room (f2) */
  M_TAKE,     /* take the treasure in your room */
  M_SHOP,     /* market good (f1) */
  M_TRASH,    /* remove a card (f1) from your discards or play area */
  M_TRASH_DONE,
  M_END,      /* end the turn */
  M_DRAW = 20,   /* chance: player draws card type f1 */
  M_REVEAL,      /* chance: row slot f1 gets card type f2 (f2 HW_NO: the warren deck is empty) */
  M_CUBE,        /* chance: the dragon draws a cube of owner f1 (HW_MAX_P: its own) */
  M_SECRET,      /* chance: the cache token f1 */
};

enum { EV_NONE, EV_BUY, EV_FIGHT, EV_DEVICE, EV_GO, EV_RUNE, EV_TAKE, EV_SHOP, EV_TRASH, EV_END, EV_DRAW, EV_REVEAL,
       EV_WAKE, EV_CUBE, EV_SECRET, EV_ESCAPE, EV_KO, EV_COUNTDOWN, EV_RESHUFFLE, EV_PLAYED };

typedef struct hw_state {
  int16_t players, phase, cur, turns, moves_played, winner;
  int16_t drawer, draw_left, after_draw;
  int16_t skill, sword, boot, rune, hush, trash_left, stopped, heroes; /* this turn */
  int16_t ending;      /* the current turn has ended (the CPU's planner stops here) */
  int16_t wake_left, wake_pending; /* cubes still to draw this wake; a mark came up in the refill */
  int16_t refill_slot; /* next row slot to fill (-1 none) */
  int16_t secret_room; /* the cache being opened */
  int16_t cd_holder, cd_step, rage;
  int16_t first_turn_done, wake_then, deal_p, leaders;
  int16_t ev[4];
  uint8_t room[HW_MAX_P], status[HW_MAX_P], wounds[HW_MAX_P], gold[HW_MAX_P];
  uint8_t carry[HW_MAX_P][2]; /* treasure rooms carried, HW_NO empty */
  uint8_t keys[HW_MAX_P], satchels[HW_MAX_P], crown_pts[HW_MAX_P], cache_pts[HW_MAX_P];
  uint8_t supply[HW_MAX_P], pile[HW_MAX_P], bag[HW_MAX_P], bag_dragon, ko_deep[HW_MAX_P];
  uint8_t zone[HW_MAX_P][HW_NZONES][HW_NCARDS];
  uint8_t warren[HW_NCARDS];  /* the warren deck: copies left to come up */
  uint8_t stock[3];           /* the reserve stacks: Sellsword, Pathfinder, Old Ledger */
  int8_t row[HW_ROW];         /* card types, -1 empty */
  uint8_t treasure[HW_ROOMS]; /* 1: its treasure still lies there */
  uint8_t cache[HW_ROOMS];    /* 1: an unopened cache */
  uint8_t pool[HW_NSECRETS];  /* tokens left in the cache pools */
  uint8_t goods[HW_NGOODS];   /* market stock */
  uint8_t played[HW_NCARDS];  /* cards played this turn (the view's strip) */
  uint8_t pad[2];
} hw_state;

/* a fresh game for 2..4 players (the opening row, decks and draws are chance the match resolves) */
void hw_init(hw_state *s, int players);
/* a test start: every deck also holds a Smoke Pouch, a Cleanser and a Rope Ladder, and every player 7 gold, so rune
 * steps, removals and shops come up early (the play tests) */
void hw_test_kit(hw_state *s);
/* a test hook: player p starts a turn now (plays the open hand) */
void hw_begin_turn(hw_state *s, int p);

/* bk_game callbacks */
int hw_moves(const void *state, bk_move *out, int cap, void *user);
void hw_apply(void *state, bk_move m, void *user);
int hw_turn(const void *state, void *user);
bool hw_terminal(const void *state, void *user);
void hw_evaluate(const void *state, float score[BK_MAX_SEATS], void *user);
int hw_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user);
bk_move hw_playout(const void *state, const bk_move *moves, int n, cw_rng *rng, void *user);
void hw_label(const void *state, bk_move m, char *buf, size_t cap, void *user);

void hw_game(bk_game *g, int players);
/* the CPU's planner: the rules ending at the end of the current turn, scored by hw_evaluate */
void hw_search_game(bk_game *g, int players, int level);
void hw_cpu_options(int level, uint64_t seed, cw_search_options *o);
extern float hw_tune[6]; /* the CPU bench: per level, nodes and mistake (0: the built-in levels) */

/* queries */
int hw_count(const hw_state *s, int p, int zone);
int hw_owned(const hw_state *s, int p); /* cards in the deck, hand, play area and discards */
int hw_score(const hw_state *s, int p);
int hw_card_pts(const hw_state *s, int p);
int hw_carried(const hw_state *s, int p); /* treasures carried */
int hw_carry_value(const hw_state *s, int p);
int hw_rage_value(const hw_state *s);
int hw_danger(const hw_state *s);
int hw_wake_size(const hw_state *s, int extra);
bool hw_edge_from(int e, int from, int *to); /* the far room when the tunnel may be walked from `from` */
/* boots needed from `room` to the outside, cheapest (fangs count one boot each, locks need a key) */
int hw_exit_cost(int room, bool key);
int hw_room_distance(int a, int b, bool key);
uint64_t hw_hash(const hw_state *s);

#ifdef __cplusplus
}
#endif
#endif
