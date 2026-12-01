/* Vinewright: where everything lies on the table (pure math, no engine calls).
 *
 * Table units, the x/z plane, y up; x right, z toward the bottom of the screen. The shared board stands in the
 * middle: the dawn track across its top, the summer actions in the left column and the winter actions in the right,
 * the four decks and the pass sign along its foot. The estates lie left and right of it, two a side at most: each a
 * hillside with three fields across its top, the crush pad and the cellar to their right, the structures in a row
 * below, the workers and coins under them and the hand of cards (face up) along the bottom. */
#ifndef VINEWRIGHT_LAYOUT_H
#define VINEWRIGHT_LAYOUT_H

#include "rules.h"

#define LY_EST_W 21.0f
#define LY_EST_H 14.4f
#define LY_SIDE 11.8f        /* estates start this far from the middle */
#define LY_BOARD_W 22.4f
#define LY_BOARD_H 29.4f       /* the walnut tray under the board and the dawn strip */
#define LY_BOARD_CARD_D (LY_BOARD_H - 3.6f) /* the painted board card: LY_BOARD_W wide, this deep */
#define LY_BOARD_CARD_Z 1.9f /* the board card's centre on the table */
#define LY_FIELD_W 4.55f
#define LY_FIELD_H 5.0f
#define LY_CARD_W 2.45f
#define LY_CARD_H 3.4f
#define LY_STRUCT_W 2.45f
#define LY_DECK_W 2.2f
#define LY_DECK_H 3.0f
#define LY_PLAQUE_W 5.0f
#define LY_ROW_H 2.5f

typedef struct ly_point { float x, z; } ly_point;

typedef struct ly_table {
  int players;
  ly_point est[BK_MAX_SEATS]; /* each estate's top-left corner */
  float sc[BK_MAX_SEATS];       /* each estate's scale: fewer players, bigger estates */
  float min_x, max_x, min_z, max_z;
} ly_table;

void ly_table_make(ly_table *t, int players);
ly_point ly_on_est(const ly_table *t, int seat, float x, float z);
float ly_est_scale(const ly_table *t, int seat);
/* the shared board */
ly_point ly_dawn(int row);
ly_point ly_plaque(int action);            /* an action's plaque (its name and picture) */
ly_point ly_spot(int action, int place);    /* place 0, 1 (the bonus), 2 beside (the foreman) */
ly_point ly_deck(int deck);
ly_point ly_pass(void);
ly_point ly_tray(int i, int n);
/* the painted board card's face, w x h px: where a table point lies on it, and px per table unit. The board is painted
 * with these and the card is made LY_BOARD_W x LY_BOARD_CARD_D at LY_BOARD_CARD_Z, so a ring painted at ly_spot() lies
 * under the worker put at ly_spot(). */
ly_point ly_board_px(ly_point table, float w, float h);
float ly_board_px_per_unit(float h);             /* choice i of n on the tray over the board's middle */
/* an estate */
ly_point ly_field(const ly_table *t, int seat, int f);                  /* a field's centre */
ly_point ly_vine(const ly_table *t, int seat, int f, int i, int n);     /* vine i of n in a field */
ly_point ly_grape(const ly_table *t, int seat, int colour, int i);      /* the crush pad: a row per colour */
ly_point ly_wine(const ly_table *t, int seat, int kind, int i);         /* the cellar: a row per kind */
ly_point ly_struct(const ly_table *t, int seat, int st);
ly_point ly_worker(const ly_table *t, int seat, int i);                 /* home places, the foreman's is 5 */
ly_point ly_coins(const ly_table *t, int seat);
ly_point ly_card(const ly_table *t, int seat, int i, int n);            /* card i of n in the hand */
float ly_card_scale(int n);                                             /* a hand of more than eight: smaller cards in two rows */
ly_point ly_plate(const ly_table *t, int seat);                         /* the name plate's top-left */

#endif
