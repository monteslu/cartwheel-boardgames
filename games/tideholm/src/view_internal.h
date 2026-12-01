/* Tideholm view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef TH_VIEW_INTERNAL_H
#define TH_VIEW_INTERNAL_H

#include "boardkit/bk_view.h"
#include "view.h"

#define TH_FLIERS 48 /* cards in flight from a land to a hand at once */

/* painted faces */
enum {
  TH_FACE_NUM0 = 0,                      /* + the number 2..12 */
  TH_FACE_HARBOUR0 = TH_FACE_NUM0 + 13,  /* + the harbour kind 1..6 */
  TH_FACE_ROLL = TH_FACE_HARBOUR0 + 7,
  TH_FACE_END, TH_FACE_BUY, TH_FACE_TRADE, TH_FACE_BANK, TH_FACE_CLEAR, TH_FACE_CLOSE, TH_FACE_ACCEPT, TH_FACE_DECLINE, TH_FACE_UNSAIL,
  TH_FACE_PLAY0,                          /* + chart kind */
  TH_FACE_GIVE0 = TH_FACE_PLAY0 + TH_CHARTS,
  TH_FACE_GET0 = TH_FACE_GIVE0 + TH_RES,
  TH_FACE_DISCARD0 = TH_FACE_GET0 + TH_RES,
  TH_FACE_PICK0 = TH_FACE_DISCARD0 + TH_RES,
  TH_FACE_OFFER0 = TH_FACE_PICK0 + TH_RES,
  TH_FACE_STEAL0 = TH_FACE_OFFER0 + TH_MAX_PLAYERS,
  TH_FACE_MAP0 = TH_FACE_STEAL0 + TH_MAX_PLAYERS, /* + the map */
  TH_FACE_LAST = TH_FACE_MAP0 + TH_MAPS,
};

/* a card flying from a land to a seat's hand (the canvas, eased) */
/* a change to a hand (or the points) shown as a pill beside that seat's panel, never over its text */
#define TH_PILLS 32
#define TH_PILL_LIFE 1.8f
typedef struct th_pill { int seat, res, value; float age; bool live; } th_pill; /* res -1: points */

typedef struct th_flier { int seat, res; cw_vec2 from; float t, delay; bool live; } th_flier;

typedef struct th_view_state {
  cw_tree *tree;
  cw_node world, cam;
  th_game *g;
  /* the island (built again each match: the island is new every game) */
  cw_node island;                          /* parent of the match's land, tokens and harbours */
  cw_node hex[TH_CELLS], token[TH_CELLS], ring[TH_CELLS];
  float glow[TH_CELLS];                    /* a land that just yielded: its ring swells and fades */
  t3_material *land_mat[7], *ring_mat;
  t3_geometry *hex_geo[7], *decor_geo[7][3], *ring_geo;
  /* pieces */
  cw_node path[TH_MAXE], bld[TH_MAXV];
  int shown_path[TH_MAXE], shown_bld[TH_MAXV];
  float path_t[TH_MAXE], bld_t[TH_MAXV];
  t3_geometry *hamlet_geo, *town_geo, *path_geo, *ship_geo;
  /* ships (assets/models/ships.glb): a sloop per seat's ship, the pirate's two-master; each its own materials (its waterline) */
  t3_geometry *sloop_geo[3], *pirate_geo[3];   /* hull, sail, trim */
  cw_node shipn[TH_MAXE];
  int shown_ship[TH_MAXE];
  float ship_t[TH_MAXE];
  t3_vec3 ship_from[TH_MAXE];               /* where a sailing ship set out from (its glide) */
  bool ship_gliding[TH_MAXE];
  struct cw_waterline *ship_wl[TH_MAXE];
  cw_node pirate, ghost_pirate, ghost_sloop[TH_MAX_PLAYERS];
  struct cw_waterline *pirate_wl;
  t3_vec3 pirate_at;
  float pirate_t;
  int pirate_cell;
  cw_node sdot[TH_MAXE];                    /* a lit ship place on the water */
  t3_material *wall[TH_MAX_PLAYERS], *roof[TH_MAX_PLAYERS], *trim;
  cw_node corsair;
  t3_vec3 corsair_at;
  float corsair_t;
  int corsair_cell;
  /* previews and the cursor */
  cw_node ghost_hamlet[TH_MAX_PLAYERS], ghost_town[TH_MAX_PLAYERS], ghost_path[TH_MAX_PLAYERS], ghost_ship, marker, pointer;
  cw_node vdot[TH_MAXV], edot[TH_MAXE];               /* every lit corner and side: a bright bead (legal moves, highlighted) */
  t3_material *dot_mat[TH_MAX_PLAYERS];
  /* dice */
  cw_node die[2];
  bk_die_throw throw_[2];
  float throw_t;
  int dice_log;                            /* the log index the dice were last thrown for */
  /* plaques */
  cw_node opt[TH_OPTS];
  int opt_face[TH_OPTS];
  /* the HUD's numbers */
  bk_counter vp[TH_MAX_PLAYERS], res[TH_MAX_PLAYERS][TH_RES];
  int known_res[TH_MAX_PLAYERS][TH_RES];
  bk_deltas deltas;
  th_pill pill[TH_PILLS];
  th_flier fly[TH_FLIERS];
  int log_seen;                            /* the match log shown so far */
  char event[160];                         /* the last thing that happened, in words */
  float event_t;
  th_view_stats stats;
} th_view_state;

extern th_view_state TV;

void th_paint_face(int face, cw_vec2 px);                 /* hud.c */
int th_option_face(const th_state *s, bk_move m);         /* hud.c */
cw_vec2 th_hud_res_point(int seat, int res);              /* hud.c: a resource's count in a seat's panel */
cw_vec2 th_hud_vp_point(int seat);                        /* hud.c: a seat's points */
void th_icon_res(int r, float cx, float cy, float rad);   /* hud.c: a resource's icon */
/* tips.c: a chart's rule and a harbour's trade as shown (the rules' words; TIDEHOLM_TIP_RULES_DROP=<chart name> empties
 * that chart's words: the control of the rules-in-words check) */
void th_shown_chart_rule(int chart, char *buf, size_t cap);
void th_tips_init(void);                                  /* tips.c: the tooltips (after the game's actions) */
void th_tips_map(bool sea);                               /* tips.c: the inventory for a sea map or a home map */
void th_tips_draw(float dt, bool covered);                /* tips.c: in the HUD pass, last */

#endif
