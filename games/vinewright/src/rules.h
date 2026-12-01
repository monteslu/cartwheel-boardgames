/* Vinewright (vinewright): the rules, pure and headless.
 *
 * Two to four winemakers grow an estate over the years. Each year:
 *   Spring  in turn (a new first chooser each year) everyone picks a free row of the dawn track. The row sets the
 *           order of play for the year and gives its gift: nothing, a vine card, a wine order, a coin, a visitor of
 *           either season, a point, or an extra worker for this year only.
 *   Summer  in dawn order, one worker at a time, on the summer actions: draw a vine card, show visitors around
 *           (2 coins), build a structure, play a summer visitor, sell grapes or sell / buy back a field, plant a
 *           vine. Or pass for the summer.
 *   Fall    everyone draws a visitor card of the season they like (the lodge: one more).
 *   Winter  the same with the winter actions: draw a wine order, harvest a field, train a worker (ready next
 *           year), play a winter visitor, make up to two wines, fill a wine order, or odd jobs (1 coin, no limit).
 * Each action has one place for two players and two for three or four (the second gives a bonus). The foreman (one
 * per player) may go to an action whose places are full. At the end of the year grapes and wines age by one, steady
 * income pays out, and hands above seven cards are cut to seven. The year someone reaches 20 points is the last;
 * the most points wins (then coins, then wine value, then grape value).
 *
 * Each family starts alike, as the original's starting cards would give on average: three workers and the foreman, 6 coins,
 * two vine cards, a wine order and a visitor of each season. Filling an order, its owner picks which wines go to it.
 *
 * Every card a player holds lies face up on the shared table (vines, wine orders, visitors): nothing is hidden but
 * the order of the decks.
 *
 * The state is flat and fixed size (bk_game rules). Decks are counts per kind, drawn at random when drawn (chance
 * nodes, turn() == BK_CHANCE, weighted outcomes). */
#ifndef VINEWRIGHT_RULES_H
#define VINEWRIGHT_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"

/* ── components ────────────────────────────────────────────────────── */

/* vine cards: red value, white value, structures they need */
enum { V_R1, V_W1, V_TWIN, V_R2, V_W2, V_R3, V_W3, V_R4, V_W4, VW_VINES };
/* wine orders */
#define VW_ORDERS 18
/* visitors: 0..19 summer, 20..39 winter */
#define VW_VISITORS 40
#define VW_SUMMER_VIS 20
/* structures */
enum { S_TRELLIS, S_CHANNEL, S_PLOUGH, S_WINDPUMP, S_LODGE, S_HALL, S_STONE_CELLAR, S_DEEP_CELLAR, VW_STRUCTS };
/* wine kinds */
enum { W_RED, W_WHITE, W_BLUSH, W_SPARKLING, VW_WINES };
/* actions: six summer, seven winter (odd jobs last), the plough (a player's own) */
enum {
  A_VINE, A_TOUR, A_BUILD, A_SVISIT, A_SELL, A_PLANT,
  A_ORDER, A_HARVEST, A_TRAIN, A_WVISIT, A_MAKE, A_FILL, A_JOBS,
  A_PLOUGH, VW_ACTIONS
};
#define VW_SUMMER_ACTIONS 6
#define VW_BOARD_ACTIONS 13 /* A_VINE..A_JOBS */
enum { SEASON_SPRING, SEASON_SUMMER, SEASON_FALL, SEASON_WINTER };
/* decks */
enum { D_VINE, D_ORDER, D_SUMMER, D_WINTER, VW_DECKS };

#define VW_FIELDS 3
#define VW_FIELD_VINES 8
#define VW_DAWN_ROWS 7
#define VW_HAND_LIMIT 7
#define VW_WIN_POINTS 20
#define VW_YEAR_CAP 14   /* a safety cap (not in the original): the end of this year ends the game whatever the points */
#define VW_MAX_WORKERS 5 /* regular workers; the foreman is the sixth */
#define VW_TASKS 16
#define VW_DRAWS 24
#define VW_NONE 0xff

/* effect steps: a visitor's options and every action are lists of these (the visitor table, rules.c) */
enum {
  O_NONE,
  O_COIN, O_VP, O_RES, O_PAY,                       /* gain coins / points / steady income; pay coins */
  O_DRAW_VINE, O_DRAW_ORDER, O_DRAW_SV, O_DRAW_WV,  /* draw n cards of a deck */
  O_PICK_DECK,                                      /* choose a visitor deck and draw from it, n times */
  O_PLANT, O_PLANT_FREE,                            /* plant up to n vines (FREE: no structure needed) */
  O_BUILD,                                          /* build a structure, arg coins off */
  O_HARVEST, O_MAKE, O_FILL,                        /* up to n fields / wines / one order */
  O_SELL,                                           /* the sell action: grapes, or one field sold or bought back */
  O_SELL_GRAPES,                                    /* sell up to n grapes */
  O_TRAIN,                                          /* train a worker, arg coins off */
  O_UPROOT,                                         /* a vine back to the hand */
  O_DISC_WINE,                                      /* give up a wine of value arg or more */
  O_DISC_VINE, O_DISC_ORDER,                        /* give up a card */
  O_SELL_WINE,                                      /* sell a wine for its value in coins */
  O_GRAPE,                                          /* a grape onto the crush pad: arg = colour * 16 + value */
  O_AGE,                                            /* every grape ages by one */
  O_TEMP,                                           /* an extra worker this year */
  O_OTHERS_COIN, O_OTHERS_VP,                       /* every other player gains n */
  O_VP_KINDS,                                       /* a point per kind of wine in the cellar */
  O_COIN_STRUCT,                                    /* a coin per structure */
  O_HAS_WINE,                                       /* a condition: some wine in the cellar */
  O_VISIT,                                          /* play a visitor of season arg from the hand */
  O_OPTION,                                         /* choose an option of the visitor being played */
  O_TOUR,                                           /* 2 coins (the tasting hall: a point with wine) */
  O_PLOUGH,                                         /* uproot a vine or harvest a field */
  O_TRIM,                                           /* discard down to seven cards */
  O_FILL_WINE,                                      /* the wine for the next want of the order being filled */
  VW_OPS
};

typedef struct vw_step { uint8_t op, n, arg, req; } vw_step; /* req: the option needs it doable to be chosen */
#define VW_OPT_STEPS 4
typedef struct vw_option {
  uint8_t pay;                     /* coins paid first */
  vw_step step[VW_OPT_STEPS];
  uint8_t icon, num;               /* the card face: a big icon and a number (vw_icon) */
  const char *text;                /* the focus panel's line */
} vw_option;
typedef struct vw_visitor_info {
  const char *name;
  uint8_t noptions;
  vw_option opt[2];
} vw_visitor_info;
/* icons on faces and in the HUD */
enum { I_NONE, I_COIN, I_STAR, I_VINE, I_ORDER, I_VISITOR, I_PLANT, I_BUILD, I_HARVEST, I_WINE, I_GRAPE, I_WORKER, I_INCOME, I_UPROOT, I_FILL, I_TOUR };

typedef struct vw_vine_info { const char *name; uint8_t red, white, needs; uint8_t copies; } vw_vine_info; /* needs: structure bits */
typedef struct vw_order_info { uint8_t nwine; uint8_t kind[3], min[3]; uint8_t vp, income; } vw_order_info;
typedef struct vw_struct_info { const char *name; uint8_t cost; const char *text; } vw_struct_info;
typedef struct vw_action_info { const char *name; const char *text, *bonus; uint8_t icon; } vw_action_info;

extern const vw_vine_info vw_vine[VW_VINES];
extern const vw_order_info vw_order[VW_ORDERS];
extern const vw_visitor_info vw_visitor[VW_VISITORS];
extern const vw_struct_info vw_struct[VW_STRUCTS];
extern const vw_action_info vw_action[VW_ACTIONS];
extern const char *const vw_wine_name[VW_WINES];
extern const char *const vw_dawn_text[VW_DAWN_ROWS];
extern const uint8_t vw_field_value[VW_FIELDS];

/* ── moves: bk_move_pack(type, a, b, c, d) ─────────────────────────── */
enum {
  M_WAKE,      /* a: dawn row */
  M_PLACE,     /* a: action, b: place (0, 1; 2 beside a full action), c: 1 the foreman */
  M_PASS,      /* out of this season */
  M_DONE,      /* stop an "up to" step */
  M_PLANT,     /* a: vine kind, b: field */
  M_BUILD,     /* a: structure */
  M_HARVEST,   /* a: field */
  M_MAKE,      /* a: wine kind, b, c, d: grape values (red; white; blush red, white; sparkling red, red, white) */
  M_FILL,      /* a: order kind */
  M_SELLGRAPE, /* a: colour (0 red, 1 white), b: value */
  M_FIELD,     /* a: field (sold, or bought back) */
  M_VISIT,     /* a: visitor */
  M_OPTION,    /* a: 0 or 1 */
  M_UPROOT,    /* a: field, b: vine slot */
  M_WINE,      /* a: wine kind, b: value (given up, sold, or put to the order being filled) */
  M_DISCARD,   /* a: 0 vine, 1 order, 2 visitor; b: kind */
  M_DECK,      /* a: D_SUMMER or D_WINTER */
  M_DRAW,      /* chance: a deck, b: card */
  VW_MOVE_TYPES
};

typedef struct vw_task { uint8_t op, n, min, arg; } vw_task;
typedef struct vw_draw { uint8_t seat, deck; } vw_draw;

typedef struct vw_player {
  uint8_t coins;
  int8_t vp;
  uint8_t income;            /* steady income, 0..5 */
  uint8_t workers;           /* regular workers owned (2..5) */
  uint8_t trained;           /* trained this year: ready next year */
  uint8_t temp;              /* the dawn track's extra worker this year */
  uint8_t used;              /* regular workers out this year */
  uint8_t foreman_used;
  uint8_t passed;            /* out of this season */
  uint8_t dawn;              /* dawn row this year, VW_NONE before spring */
  uint8_t structs;           /* bit per structure */
  uint8_t sold;              /* bit per field sold */
  uint8_t harvested;         /* bit per field harvested this year */
  uint8_t flags;             /* this year: bit 0 windpump point, 1 hall point, 2 plough used */
  uint8_t field_n[VW_FIELDS];
  uint8_t field[VW_FIELDS][VW_FIELD_VINES];
  uint16_t red, white;       /* grapes on the crush pad: bit v (1..9) */
  uint16_t wine[VW_WINES];   /* wines in the cellar: bit v (1..9) */
  uint8_t vines[VW_VINES];   /* hand counts */
  uint8_t orders[VW_ORDERS];
  uint8_t pad0[2];
  uint64_t visitors;         /* bit per visitor in hand */
} vw_player;

enum { PH_SETUP, PH_WAKE, PH_PLACE, PH_TASK, PH_FALL, PH_TRIM, PH_OVER };
enum { CX_SETUP, CX_WAKE, CX_PLACE, CX_FALL, CX_TRIM };

typedef struct vw_state {
  uint8_t players, year, season, phase, ctx, actor, first, order_i;
  uint8_t order[BK_MAX_SEATS];      /* dawn order this year */
  uint8_t dawn_seat[VW_DAWN_ROWS];  /* who took each row (VW_NONE free) */
  uint8_t spot[VW_ACTIONS][2];      /* seat + 1 on a place (0x80 set: the foreman), 0 free */
  uint8_t beside[VW_ACTIONS];       /* bit per seat whose foreman stands beside a full action */
  uint8_t jobs[BK_MAX_SEATS];       /* workers on odd jobs this year, per seat */
  uint8_t plough;                   /* bit per seat on its own plough this year */
  uint8_t vis;                      /* the visitor being played (VW_NONE) */
  uint8_t ntask, ndraw, ended, pad0;
  vw_task task[VW_TASKS];
  vw_draw draw[VW_DRAWS];
  uint8_t vine_deck[VW_VINES], vine_disc[VW_VINES];
  uint8_t order_deck[VW_ORDERS], order_disc[VW_ORDERS];
  uint8_t pad1[2];
  uint64_t vis_deck, vis_disc;
  uint16_t moves_played;
  uint8_t last_op, last_seat;       /* the view: the last step that ran (a sound, a line) */
  uint8_t fill_order, fill_i;       /* the order being filled and its next want */
  uint8_t pad2[2];
  vw_player p[BK_MAX_SEATS];
} vw_state;

static inline bk_move vw_move(int t, int a, int b, int c, int d) { return bk_move_pack(t, a, b, c, d, 0, 0, 0); }
static inline int vw_mt(bk_move m) { return bk_move_field(m, 0); }
static inline int vw_ma(bk_move m) { return bk_move_field(m, 1); }
static inline int vw_mb(bk_move m) { return bk_move_field(m, 2); }
static inline int vw_mc(bk_move m) { return bk_move_field(m, 3); }
static inline int vw_md(bk_move m) { return bk_move_field(m, 4); }

void vw_init(vw_state *s, int players);
void vw_game(bk_game *g, int players);
int vw_moves(const vw_state *s, bk_move *out, int cap);
void vw_apply(vw_state *s, bk_move m);
int vw_turn(const vw_state *s);
bool vw_terminal(const vw_state *s);
int vw_outcomes(const vw_state *s, bk_move *out, uint32_t *w, int cap);
void vw_chance(vw_state *s, cw_rng *rng);
void vw_evaluate(const vw_state *s, float score[BK_MAX_SEATS]);
uint64_t vw_hash(const vw_state *s);
bool vw_legal(const vw_state *s, bk_move m);
/* a test deal: seat 0 starts with something of everything (VINEWRIGHT_RICH, the moves test) */
void vw_test_deal(vw_state *s);

/* helpers the view, the match and the tests read */
int vw_spots(const vw_state *s);                       /* places per action (1 or 2) */
int vw_field_used(const vw_player *pl, int f);         /* vine value planted */
int vw_field_red(const vw_player *pl, int f);
int vw_field_white(const vw_player *pl, int f);
int vw_hand(const vw_player *pl);                      /* cards held */
int vw_workers_free(const vw_player *pl);              /* regular workers still home this year */
bool vw_can_plant(const vw_player *pl, int vine, int field, bool free_of_structures);
int vw_wine_value(const vw_state *s, int seat, int kind, int a, int b, int c); /* where a made wine lands, 0: cannot */
bool vw_can_fill(const vw_player *pl, int order);
int vw_grape_price(int value);
int vw_build_cost(int structure, int off);
bool vw_doable(const vw_state *s, int seat, int op, int arg);
bool vw_option_ok(const vw_state *s, int seat, int visitor, int option);
bool vw_action_ok(const vw_state *s, int seat, int action, bool bonus);
int vw_task_op(const vw_state *s);                     /* the step the actor decides now (PH_TASK) */
unsigned vw_winners(const vw_state *s);
int vw_wine_total(const vw_player *pl);
int vw_grape_total(const vw_player *pl);
/* every card of each deck accounted for: decks, discards, hands, fields (tests) */
int vw_vine_total(const vw_state *s, int kind);
int vw_order_total(const vw_state *s, int kind);
bool vw_visitor_accounted(const vw_state *s);
void vw_move_label(const vw_state *s, bk_move m, char *buf, int cap);
float vw_move_worth(const vw_state *s, bk_move m);
/* rules in words, from the same data the rules run (tooltips, the close look and the rules-in-words check) */
int vw_option_words(int visitor, int option, char *buf, int cap);
int vw_order_words(int order, char *buf, int cap);
int vw_struct_words(int structure, char *buf, int cap);
/* a hand card's rule as tooltip lines (cls 0 vine, 1 order, 2 visitor), and a structure's */
int vw_card_lines(int cls, int kind, char lines[][112], int max);
int vw_struct_lines(int structure, char lines[][112], int max);

#endif
