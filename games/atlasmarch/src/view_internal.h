/* Atlas March view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef AM_VIEW_INTERNAL_H
#define AM_VIEW_INTERNAL_H

#include "boardkit/bk_view.h"
#include "view.h"

#define AM_PIECES 6      /* army pieces a region shows at most (the number says the rest) */
#define AM_FLYERS 10     /* troops marching between regions */
#define AM_DICE 5        /* three attack dice, two defence dice */
/* the bottom band's layout, as drawn (am.foot): boxes [x, y, w, h] in canvas pixels (0 whose turn, 1 what to do,
 * 2 the prompt, 3 the event line; w 0: not drawn) and the canvas size */
#define AM_FOOT_BOXES 4
#define AM_FOOT_FIELDS (AM_FOOT_BOXES * 4 + 2)
#define AM_TIP_TILES 10 /* card tiles of a seat panel the tooltips name at most */

/* card and plaque faces: 0..43 the cards, then the card back, then the plaques' roles */
enum { AM_FACE_CARD0 = 0, AM_FACE_BACK = AM_NCARDS, AM_FACE_BTN0 = AM_FACE_BACK + 1, AM_FACE_LAST = AM_FACE_BTN0 + LY_BTNS };
/* icons.png cells */
enum { IC_FOOT, IC_HORSE, IC_CANNON, IC_WILD, IC_CAPITAL, IC_TROOP, IC_CARD, IC_DIE };

typedef struct piece_anim {
  int8_t owner, kind; /* shown owner (-1 none) and piece kind (0 a foot soldier, 1 a banner of 5, 2 a keep of 25) */
  float t;            /* 0..1 the drop onto the map */
} piece_anim;

typedef struct am_view_state {
  cw_tree *tree;
  cw_node world, cam;
  am_game *g;
  t3_geometry *piece_geo[3];
  cw_node piece[AM_NTERR][AM_PIECES][3]; /* each place holds one node per kind; one shows */
  t3_material *piece_mat[AM_NTERR][AM_PIECES][3];
  piece_anim pa[AM_NTERR][AM_PIECES];
  int shown_troops[AM_NTERR], shown_owner[AM_NTERR];
  float take_t[AM_NTERR];                /* a region just taken: its new colour swells in */
  cw_node capital[AM_MAX_P];
  t3_material *capital_mat[AM_MAX_P];
  cw_node flyer[AM_FLYERS];
  t3_material *flyer_mat[AM_FLYERS];
  t3_vec3 fly_from[AM_FLYERS], fly_to[AM_FLYERS];
  float fly_t[AM_FLYERS];
  /* the hand and the plaques */
  cw_node card[LY_HAND], plaque[LY_BTNS];
  int card_face[LY_HAND], plaque_role[LY_BTNS];
  char plaque_text[LY_BTNS][40];
  float card_lift[LY_HAND];
  /* dice */
  cw_node die[AM_DICE];
  bk_die_throw throw_[AM_DICE];
  float die_t;
  int dice_serial, dice_n, dice_cur; /* dice_cur: the player whose attack rolled them */
  /* the cursor, rings, the arrow of an attack or a move, the ghost of troops to come */
  cw_node marker, pointer, arrow, ghost[AM_MAX_P];
  t3_material *arrow_mat;
  cw_node hint[LY_T_CARD0];
  t3_material *hint_mat[LY_T_CARD0];
  /* the HUD's numbers */
  bk_counter regions[AM_MAX_P], troops[AM_MAX_P];
  bk_deltas deltas;
  cw_texture icons;
  char event[200];
  int event_seat;
  float event_age;
  int last_decisions, last_serial;
  float foot[AM_FOOT_FIELDS];
  am_view_stats stats;
  /* where the HUD drew its things this frame (canvas px), for the tooltips (tips.c); w 0: not drawn */
  cw_rect tip_cont[AM_NCONT], tip_name[AM_NTERR], tip_panel[AM_MAX_P], tip_army[AM_MAX_P], tip_income[AM_MAX_P], tip_caps[AM_MAX_P];
  cw_rect tip_tile[AM_MAX_P][AM_TIP_TILES], tip_round, tip_battle;
  int8_t tip_tile_card[AM_MAX_P][AM_TIP_TILES];
} am_view_state;

extern am_view_state AV;
/* the clock the swells and bobs run on: frames, not the wall clock, so every host draws a frame alike */
#include "cartwheel/platform.h"
static inline float am_clock(void) { return (float)cw_frame_index() / 60.0f; }
extern const uint32_t AM_SEAT_RGB[AM_MAX_P + 1];
extern const char *const AM_SEAT_NAMES[AM_MAX_P];

void am_paint_face(int face, cw_vec2 px);           /* hud.c */
void am_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint); /* hud.c: icons.png cells */
cw_vec2 am_hud_panel_point(int seat);               /* hud.c: where a seat's numbers show */
void am_event_words(const am_state *s, char *buf, size_t cap); /* hud.c */
void am_choice_words(const am_state *s, int turn, int tg, char *buf, size_t cap); /* hud.c: what choosing a target does */
cw_rect am_hand_card_rect(int i);                   /* hud.c: hand place i on the canvas */
cw_rect am_plaque_rect(int i);                      /* hud.c: plaque place i on the canvas */
cw_rect am_hud_panel_rect(int seat);                /* hud.c: a seat panel */
void am_tips_init(void);                            /* tips.c: the tooltips (in init, after the actions) */
void am_tips_draw(float dt, bool covered);          /* tips.c: last in the HUD pass; covered: a card or the results */
const char *am_owner_name(int owner);               /* hud.c */

#endif
