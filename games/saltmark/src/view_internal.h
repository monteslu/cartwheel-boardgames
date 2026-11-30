/* Saltmark view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef SM_VIEW_INTERNAL_H
#define SM_VIEW_INTERNAL_H

#include "boardkit/bk_view.h"
#include "view.h"

#define SM_FLYERS 12
/* the bottom band's layout, as drawn (sm.foot): 8 boxes [x, y, w, h] in canvas pixels (0 the round, 1 the points
 * that end it, 2 whose turn, 3 what the choice does, 4 the prompt or "is thinking", 5..7 the event's lines; w 0: not
 * drawn), then the event's line count, its one-line width at the size it had before the layout fix, and the canvas size */
#define SM_FOOT_BOXES 8
#define SM_FOOT_FIELDS (SM_FOOT_BOXES * 4 + 4)

/* plaque faces */
enum { SM_FACE_BTN0 = 0, SM_FACE_LAST = SM_FACE_BTN0 + LY_BTNS };

typedef struct piece_anim {
  int8_t owner;  /* shown owner, -1 none */
  float t;       /* 0..1 the way from `from` to its place */
  t3_vec3 from;
} piece_anim;

typedef struct sm_view_state {
  cw_tree *tree;
  cw_node world, cam;
  sm_game *g;
  /* pieces */
  t3_geometry *trader_geo, *office_geo;
  t3_material *post_mat[SM_NPOST], *slot_mat[SM_NSLOT], *flyer_mat[SM_FLYERS];
  cw_node post_node[SM_NPOST], slot_node[SM_NSLOT];
  piece_anim post[SM_NPOST], slot[SM_NSLOT];
  cw_node flyer[SM_FLYERS];
  int8_t flyer_owner[SM_FLYERS];
  t3_vec3 flyer_from[SM_FLYERS];
  float flyer_t[SM_FLYERS];
  /* the cursor, ghosts and seals */
  cw_node ghost_trader[SM_MAX_P], ghost_office[SM_MAX_P], marker, pointer;
  cw_node seal[SM_NROUTE];
  t3_material *seal_mat[SM_NROUTE];
  cw_node plaque[LY_BTNS];
  cw_node hint[LY_T_BTN0];          /* a ring round every lit board target on a person's turn */
  t3_material *hint_mat[LY_T_BTN0];
  /* the HUD's numbers */
  bk_counter points[SM_MAX_P];
  bk_deltas deltas;
  int dq[SM_MAX_P][8], dq_n[SM_MAX_P];
  float dq_wait[SM_MAX_P];
  cw_texture icons;
  /* the last action, in words, for the event line */
  char event[160];
  int event_seat;
  float event_age;
  int last_decisions;
  float foot[SM_FOOT_FIELDS];
  sm_view_stats stats;
} sm_view_state;

extern sm_view_state SV;
extern const uint32_t SM_SEAT_RGB[SM_MAX_P];
extern const char *const SM_SEAT_NAMES[SM_MAX_P];

void sm_paint_face(int face, cw_vec2 px);
cw_rect sm_hud_part_rect(int seat, int part);       /* hud.c: a part of it: an ability (0..4), traders (5), offices (6) */
cw_rect sm_hud_panel_rect(int seat);                 /* hud.c: a seat's panel on the canvas */
void sm_tips_init(void);                            /* tips.c: the tooltips (after the game's actions) */
void sm_tips_draw(float dt, bool covered);          /* tips.c: in the HUD pass, last (covered: a card over the table) */           /* hud.c */
cw_vec2 sm_hud_panel_point(int seat);               /* hud.c: where a seat's points show */
void sm_hud_icon(int cell, cw_vec2 centre, float size, cw_color tint); /* hud.c: icons.png cells */
void sm_event_words(const sm_state *before, const sm_state *after, char *buf, size_t cap); /* hud.c */

#endif
