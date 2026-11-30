/* Worsted view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef WO_VIEW_INTERNAL_H
#define WO_VIEW_INTERNAL_H

#include "boardkit/bk_view.h"
#include "view.h"

#define WO_CUBES 6  /* resource pieces shown on a tile */
#define WO_PUFFS 4  /* smoke puffs per chimney */

/* icons.png cells (tools/make-textures.mjs) */
enum { WO_ICON_IND0 = 0, WO_ICON_COAL = 6, WO_ICON_IRON, WO_ICON_BEER, WO_ICON_MONEY, WO_ICON_INCOME, WO_ICON_POINTS, WO_ICON_LINK, WO_ICON_CARD,
       WO_ICON_WILD, WO_ICON_MARKET };
/* painted faces: the cards, each industry's tiles (by level) on the player's board, an industry used up, the plaques,
 * the market tiles, a card's back */
enum {
  WO_FACE_CARD0 = 0,
  WO_FACE_TILE0 = 32,                      /* + industry * 8 + level */
  WO_FACE_GONE0 = WO_FACE_TILE0 + 48,      /* + industry */
  WO_FACE_BTN0 = WO_FACE_GONE0 + WO_NIND,  /* + plaque */
  WO_FACE_MT0 = WO_FACE_BTN0 + LY_BTNS,    /* + market tile kind */
  WO_FACE_LAST = WO_FACE_MT0 + WO_NMT,
};
/* the bottom band, as drawn (wo.foot): 6 boxes [x, y, w, h] in canvas px (0 the era and round, 1 whose turn, 2 what
 * the choice does, 3 the prompt or "is thinking", 4 the event, 5 the focus panel; w 0: not drawn), then the canvas size */
#define WO_FOOT_BOXES 6
#define WO_FOOT_FIELDS (WO_FOOT_BOXES * 4 + 2)

typedef struct wo_view_state {
  cw_tree *tree;
  cw_node world, cam;
  wo_game *g;
  /* buildings: a node per space and industry (one shows), tinted by its owner */
  cw_node bld[WO_NSLOT][WO_NIND];
  t3_material *tint[WO_NSLOT];
  t3_material *lamp[WO_NSLOT];        /* the windows: lit once a tile flips */
  int8_t sh_owner[WO_NSLOT], sh_ind[WO_NSLOT], sh_lvl[WO_NSLOT], sh_flip[WO_NSLOT];
  float land[WO_NSLOT];               /* 0..1 a new building settling */
  cw_node cube[WO_NSLOT][WO_CUBES];
  cw_node puff[WO_NSLOT][WO_PUFFS];
  /* links: a boat or a train at the line's spot, and a ribbon of the owner's colour along it */
  cw_node boat[WO_NLINE], train[WO_NLINE], ribbon[WO_NLINE];
  t3_material *boat_mat[WO_NLINE], *train_mat[WO_NLINE];
  int8_t sh_link[WO_NLINE];
  float link_t[WO_NLINE];
  /* the outside markets: a tile per space and its barrel */
  cw_node mtile[WO_NMSLOT], mbarrel[WO_NMSLOT];
  int8_t sh_mtile[WO_NMSLOT];
  /* the price board's cubes */
  cw_node coal[WO_COAL_SPACES], iron[WO_IRON_SPACES];
  /* the player's industry board, the hand, the plaques */
  cw_node mat[WO_NIND], mat_glow[WO_NIND], hand[LY_HAND_SLOTS], hand_glow[LY_HAND_SLOTS], plaque[LY_BTNS];
  int mat_face[WO_NIND], hand_face[LY_HAND_SLOTS];
  float hand_lift[LY_HAND_SLOTS];
  /* the cursor, ghosts and hint rings */
  cw_node marker, pointer;
  cw_node ghost_bld[WO_NIND], ghost_boat, ghost_train;
  t3_material *ghost_mat[WO_NIND + 2];
  cw_node hint[LY_T_MAT0];
  t3_material *hint_mat[LY_T_MAT0];
  /* the HUD's numbers */
  bk_counter vp[WO_MAX_P], money[WO_MAX_P];
  bk_deltas deltas;
  cw_texture icons;
  char event[200];
  int event_seat;
  float event_age;
  int last_decisions, last_era;
  float era_banner;
  float foot[WO_FOOT_FIELDS];
  cw_rect era_rect;                   /* the era bar at the top, as drawn */
  wo_view_stats stats;
} wo_view_state;

extern wo_view_state WV;
extern const uint32_t WO_SEAT_RGB[WO_MAX_P];
extern const char *const WO_SEAT_NAMES[WO_MAX_P];
extern const uint32_t WO_IND_RGB[WO_NIND];

void wo_paint_face(int face, cw_vec2 px);             /* hud.c */
cw_vec2 wo_hud_panel_point(int seat);                 /* hud.c: where a seat's points show */
void wo_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint); /* hud.c: icons.png cells */
void wo_event_words(const wo_state *s, char *buf, size_t cap);         /* hud.c */
const char *wo_card_name(int card);                   /* hud.c */
int wo_card_face(int card);                           /* hud.c */
cw_rect wo_hud_panel_rect(int seat);                  /* hud.c: a seat panel on the canvas */
void wo_tips_init(void);                              /* tips.c: the tooltips (after the game's actions) */
void wo_tips_draw(float dt, bool covered);            /* tips.c: last in the HUD pass */
void wo_block_size(int place, float *w, float *h);    /* view.c: a place's block of spaces */

#endif
