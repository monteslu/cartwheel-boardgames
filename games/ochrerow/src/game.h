/* Ochre Row: the match (game.c). Holds the rules match (bk_match), the table's selection model (what the trader to move
 * has staged so far, which targets the cursor may stand on), the cursors and the CPU seats. Rules read actions only:
 * people and CPUs alike press the shell's ui actions for their seat (CPUs through cw_input_set_actions), so a
 * recording carries every move.
 *
 * A turn on the pad: hop the cursor over the table and press accept.
 *   - A gather card in your hand, the first trade card in the row, a commission you can pay, your played pile (rest):
 *     the cursor on it shows what would happen; accept does it.
 *   - A refine card: then pick cubes in your chest, each pick raises one cube one grade; Refine does it.
 *   - A swap card: Swap does it once; Once more and Once fewer set how many times.
 *   - A trade card further along the row: pick the cubes to leave on the cards before it, one per card in order; then
 *     Take card.
 *   - Past ten cubes at the end of the turn: pick the cubes to put back, one at a time.
 *   back (or a right click) steps back out of any of these; a put-back can be taken back too. */
#ifndef OCHREROW_GAME_H
#define OCHREROW_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_cpu.h"
#include "boardkit/bk_match.h"
#include "boardkit/bk_select.h"
#include "cartwheel/cursor.h"
#include "cartwheel/input.h"
#include "cpu.h"
#include "rules.h"

#define OR_HAND_MAX 24 /* hand cards the rail can show (more is not reachable in a real game: the tests check) */

/* targets on the table */
enum {
  TG_COMM = 0,                      /* + commission slot */
  TG_ROW = TG_COMM + OR_CROW,       /* + trade row slot */
  TG_HAND = TG_ROW + OR_ROW,        /* + index in the mover's hand (the order cards came) */
  TG_GOOD = TG_HAND + OR_HAND_MAX,  /* + pigment: a compartment of the mover's chest */
  TG_REST = TG_GOOD + OR_GOODS,     /* the mover's played pile: rest */
  TG_OK,                            /* the main plaque: Refine, Swap, Take card, Pass */
  TG_ALT,                           /* Once more */
  TG_ALT2,                          /* Once fewer */
  TG_COUNT
};

typedef enum { UI_BROWSE, UI_REFINE, UI_SWAP, UI_PAY } or_ui_mode;

typedef struct or_ui {
  or_ui_mode mode;
  int card;          /* UI_REFINE, UI_SWAP: the card being played */
  int u[3], nsteps;  /* UI_REFINE: steps raised from ochre, cinnabar, malachite */
  int times;         /* UI_SWAP */
  int slot;          /* UI_PAY: the row slot being taken */
  uint8_t pay[5];    /* UI_PAY: the pigment left on each card before it, in order */
  int npay;
} or_ui;

/* the actions every seat presses */
typedef struct or_actions { cw_action left, right, up, down, pick, back; } or_actions;

typedef struct or_game {
  bk_game rules;
  bk_match *match;
  int players;
  int cpu_level[BK_MAX_SEATS]; /* -1 a person */
  bk_cpu *cpu[BK_MAX_SEATS];
  or_ui ui;
  or_actions act;
  bk_select *sel;
  int active[TG_COUNT], nactive; /* the targets the cursor may stand on now, in cursor index order */
  uint64_t active_key;
  int cursor_target;             /* the target the mover's cursor stands on, -1 none */
  int seat_shown;
  cw_view3d view;
  bool have_view, secondary_was;
  uint64_t seed;
  /* counts of moves landed by kind (index = OR_MV_*) and by input */
  int32_t pad_kinds[16], pointer_kinds[16], cpu_kinds[16];
  int32_t last_kind, last_via; /* the last move landed: its kind and how (0 pad, 1 pointer, 2 CPU) */
  bool last_pointer;           /* the confirm of this tick came from the pointer */
  int32_t undos;               /* put-backs taken back */
} or_game;

/* ── table layout (world, y up, the table top at y = 0) ── */
#define OR_CARD_W 1.42f
#define OR_CARD_H 1.98f
/* a card on a mat: this scale (bigger when fewer mats share the side) */
static inline float or_mini(int players) { return players <= 2 ? 0.7f : players == 3 ? 0.58f : 0.5f; }
/* the words on a mat (its name strip, the compartments' counts) and the commissions it has claimed: this scale. The
 * mats share the column's height, so fewer seats get taller mats; the column's width is the table's, so the words
 * grow with the mat's height, held to what the strip and the compartments hold. */
static inline float or_mat_k(int players) { return players <= 2 ? 1.3f : players == 3 ? 1.15f : 1.0f; }
t3_vec3 or_comm_pos(int slot);   /* slot OR_CROW: the deck */
t3_vec3 or_row_pos(int slot);    /* slot OR_ROW: the deck */
t3_vec3 or_coin_pos(int slot);
t3_vec3 or_bowl_pos(int g);      /* the supply bowls */
t3_vec3 or_hand_pos(int n, int i);   /* the rail: the mover's hand of n */
t3_vec3 or_played_pos(int n, int i); /* the mover's played pile */
t3_vec3 or_mat_pos(int players, int seat);
float or_mat_h(int players);
#define OR_MAT_W 5.1f
t3_vec3 or_good_pos(int players, int seat, int g); /* the centre of a chest compartment */
t3_vec3 or_mat_card_pos(int players, int seat, bool played, int n, int i);
t3_vec3 or_plaque_pos(int i);    /* 0 OK, 1 ALT, 2 ALT2 */
t3_vec3 or_target_pos(const or_game *g, int target);

void or_game_init(or_game *g, const or_actions *act);
void or_game_start(or_game *g, int players, const int *cpu_level, uint64_t seed);
void or_game_end(or_game *g);
/* one tick: CPU seats press, then the mover's actions (and a recorded pointer pick) drive the selection. True when a move
 * landed. */
bool or_game_tick(or_game *g);
const or_state *or_game_state(const or_game *g);
bool or_game_over(const or_game *g);
int or_game_turn(const or_game *g);
bool or_target_active(const or_game *g, int target);
/* the card id under a hand target of the mover, -1 none */
int or_hand_card(const or_game *g, int target);
/* the move the selection would play now if accept were pressed on the cursor's target (the ghost), BK_MOVE_NONE none */
bk_move or_game_preview(const or_game *g);
/* the mover's chest as the staged choice leaves it (refine steps, cubes picked to pay) */
void or_game_staged_goods(const or_game *g, uint8_t out[OR_GOODS]);
const char *or_plaque_label(const or_game *g, int i);
bk_move or_game_cpu_intent(const or_game *g);
bool or_game_cpu_thinking(const or_game *g);

#endif
