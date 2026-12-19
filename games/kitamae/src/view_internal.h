/* Kitamae view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef KI_VIEW_INTERNAL_H
#define KI_VIEW_INTERNAL_H

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "boardkit/bk_accent.h"
#include "view.h"

/* the bottom band's layout, as drawn (ki.foot): 8 boxes [x, y, w, h] in canvas pixels (0 the turn count, 1 the deck,
 * 2 whose turn, 3 what the choice does, 4 the prompt or "is thinking", 5..7 the event's lines; w 0: not drawn), then the
 * event's line count, its one-line width, and the canvas size */
#define KI_FOOT_BOXES 8
#define KI_FOOT_FIELDS (KI_FOOT_BOXES * 4 + 4)

/* faces the painter draws (bk_card face ids) */
enum {
  KI_FACE_CARD0 = 0,                          /* a card, by id */
  KI_FACE_GOOD0 = 100,                        /* a town's goods token */
  KI_FACE_SEAL_UP0 = 110,                     /* a province's seal face up, by its good */
  KI_FACE_SEAL_DOWN0 = 120,                   /* face down, by its coins (1, 2) */
  KI_FACE_BTN0 = 130,                         /* the plaques */
  KI_FACE_TRADE0 = 140,                       /* buy (2g) and sell (2g + 1) */
  KI_FACE_CARD_BACK = 0x4000,
  KI_FACE_SEAL_BACK = 0x4001,
};
/* icons.png cells (tools/make-textures.mjs icon()) */
enum {
  KI_ICON_GOOD0 = 0, KI_ICON_COIN = 5, KI_ICON_HOUSE = 6, KI_ICON_PORTER = 7, KI_ICON_BOAT = 8, KI_ICON_POINTS = 9,
  KI_ICON_PATRON0 = 10, KI_ICON_CTYPE0 = 16, KI_ICON_BONUS = 24, KI_ICON_CHIEF = 25,
};

#define KI_LOG 10

typedef struct piece_anim {
  int8_t owner; /* shown, -1 none */
  float t;      /* 0..1 the way from `from` to its place */
  t3_vec3 from, to;
} piece_anim;

typedef struct ki_view_state {
  cw_tree *tree;
  cw_node world, cam;
  ki_game *g;
  t3_geometry *porter_geo, *boat_geo, *house_geo;
  /* travellers: a node per seat and traveller */
  cw_node trav[KI_MAX_P][KI_TRAVELLERS];
  t3_material *trav_mat[KI_MAX_P][KI_TRAVELLERS];
  piece_anim tanim[KI_MAX_P][KI_TRAVELLERS];
  int8_t tloc[KI_MAX_P][KI_TRAVELLERS];
  /* houses: a node per town and seat */
  cw_node house[KI_NTOWN][KI_MAX_P];
  t3_material *house_mat[KI_NTOWN][KI_MAX_P];
  piece_anim hanim[KI_NTOWN][KI_MAX_P];
  /* goods tokens and province seals */
  cw_node token[KI_NTOWN];
  int8_t token_good[KI_NTOWN];
  float token_t[KI_NTOWN];
  cw_node seal[KI_NPROV][2]; /* by the coins on its back (1, 2) */
  int8_t seal_up[KI_NPROV];
  float seal_t[KI_NPROV];
  /* cards: a node per card id */
  cw_node card[KI_NCARD];
  bk_pose card_pose[KI_NCARD];
  int8_t card_shown[KI_NCARD];
  int8_t card_where[KI_NCARD];
  float card_settle[KI_NCARD];
  /* the cursor, ghosts, hint rings, plaques */
  cw_node ghost_porter[KI_MAX_P], ghost_boat[KI_MAX_P], ghost_house[KI_MAX_P], marker, pointer;
  cw_node plaque[LY_BTNS], trade[2 * KI_GOODS];
  cw_node hint[LY_TARGETS];
  t3_material *hint_mat[LY_TARGETS];
  cw_node chief;
  t3_vec3 chief_at;
  /* the HUD's numbers */
  bk_counter points[KI_MAX_P], money[KI_MAX_P];
  bk_deltas deltas;
  bk_marks accents;
  cw_texture icons;
  char event[200];
  char log[KI_LOG][200]; /* the last things that happened (a ring) */
  int8_t log_seat[KI_LOG];
  int log_head, log_n;
  int event_seat;
  float event_age;
  int last_decisions;
  float foot[KI_FOOT_FIELDS];
  ki_view_stats stats;
} ki_view_state;

extern ki_view_state KV;
extern const uint32_t KI_SEAT_RGB[KI_MAX_P];
extern const uint32_t KI_SEAT_TEXT_RGB[KI_MAX_P];
extern const char *const KI_SEAT_NAMES[KI_MAX_P];
extern const uint32_t KI_GOOD_RGB[KI_GOODS];
extern const uint32_t KI_PATRON_RGB[KI_PATRONS];

void ki_paint_face(int face, cw_vec2 px);                              /* hud.c */
cw_vec2 ki_hud_panel_point(int seat);                                  /* hud.c: where a seat's points show */
void ki_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint); /* hud.c: icons.png cells */
void ki_event_words(const ki_state *s, char *buf, size_t cap);        /* hud.c */
void ki_goods_text(const int *goods, char *buf, size_t cap);           /* hud.c: "rice, iron" */
void ki_link_text(int l, char *buf, size_t cap);                       /* hud.c: "the road between A and B" */
void ki_choice_words(const ki_state *s, int turn, bk_move m, char *buf, size_t cap); /* hud.c: what a move does */
cw_rect ki_hud_panel_rect(int seat);                                   /* hud.c: a seat's panel */

/* the HUD things the pointer can rest on, as the HUD drew them this frame (hud.c), for the tooltips (tips.c) */
enum { KI_HIT_CARD = 1, KI_HIT_GOOD, KI_HIT_SEAT, KI_HIT_COINS, KI_HIT_HOUSES, KI_HIT_PORTERS, KI_HIT_BOATS, KI_HIT_STORE, KI_HIT_CHIEF, KI_HIT_BONUS };
#define KI_HUD_HITS 160
typedef struct ki_hud_hit { cw_rect r; int kind, seat, a; } ki_hud_hit;
int ki_hud_hits(const ki_hud_hit **out);

#endif
