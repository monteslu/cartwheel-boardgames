/* Sevenfold Vale view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef SV_VIEW_INTERNAL_H
#define SV_VIEW_INTERNAL_H

#include "boardkit/bk_view.h"
#include "view.h"

#define SV_PILL_LIFE 1.6f /* seconds a points pill shows */
#define SV_TOKENS 48   /* power tokens in flight between bowls at once */

/* painted faces */
enum {
  SV_FACE_SHIP, SV_FACE_DIG, SV_FACE_KEEPSTEP, SV_FACE_BOONSTEP, SV_FACE_PASS, SV_FACE_BUILD, SV_FACE_LEAVE, SV_FACE_SHRINE,
  SV_FACE_KEEP, SV_FACE_TAKE, SV_FACE_DECLINE, SV_FACE_TOWN0,
  SV_FACE_FOLK0 = SV_FACE_TOWN0 + SV_TOWN_KINDS,
  SV_FACE_POWER0 = SV_FACE_FOLK0 + SV_FOLKS,
  SV_FACE_BOON0 = SV_FACE_POWER0 + SV_POWER_ACTS,
  SV_FACE_PATHS = SV_FACE_BOON0 + SV_BOONS,
  SV_FACE_LAST,
};

/* the material slots of a building model (the glTF material names sv_seat, sv_seatdark, sv_detail, sv_metal) */
enum { SV_SLOT_SEAT, SV_SLOT_SEATDARK, SV_SLOT_DETAIL, SV_SLOT_METAL, SV_SLOTS };

/* a power token flying between two bowls of a seat's panel */
typedef struct sv_token { int seat, from, to; float t, delay; bool live; } sv_token;

typedef struct sv_view_state {
  cw_tree *tree;
  cw_node world, cam;
  sv_game *g;
  /* the land */
  cw_node hex[SV_MAX_HEX], decor[SV_MAX_HEX], ring[SV_MAX_HEX];
  int shown_land[SV_MAX_HEX];
  float land_t[SV_MAX_HEX];                 /* time since the hex was reshaped (the pop) */
  t3_material *land_mat[SV_LANDS + 1], *ring_mat[1];
  t3_geometry *hex_geo, *decor_geo[SV_LANDS + 1][3];
  /* buildings */
  cw_node bld[SV_MAX_HEX];
  int shown_bld[SV_MAX_HEX], shown_owner[SV_MAX_HEX];
  float bld_t[SV_MAX_HEX];
  /* each building type: its parts from models/buildings.glb, one per material slot (SV_SLOT_*) */
  t3_geometry *bld_part[SV_B_KINDS][SV_SLOTS];
  float bld_low[SV_B_KINDS], bld_high[SV_B_KINDS]; /* the model's lowest and highest point (y) */
  t3_material *seat_mat[SV_MAX_PLAYERS][2], *detail_mat, *metal_mat;
  cw_node town_flag[SV_MAX_HEX];
  /* test switches (view.c sv_view_init): the lineup, one model for all, a lift off the hexes */
  int lineup, nlineup, lineup_hex[SV_LINEUP], lineup_kind[SV_LINEUP], lineup_seat[SV_LINEUP];
  bool one_model, no_shadow;
  float test_lift;
  /* previews and the cursor */
  cw_node ghost_bld[SV_MAX_PLAYERS][SV_B_KINDS], ghost_land, marker, pointer;
  t3_material *ghost_land_mat;
  /* side pieces */
  cw_node paths, path_marker[SV_MAX_PLAYERS][SV_PATHS], power[SV_POWER_ACTS], power_used[SV_POWER_ACTS];
  cw_node boon[SV_BOONS], boon_owner[SV_BOONS], boon_coin[SV_BOONS][9];
  float marker_y[SV_MAX_PLAYERS][SV_PATHS];
  cw_node opt[SV_OPTS];
  int opt_face[SV_OPTS];
  /* the HUD's numbers */
  bk_counter vp[SV_MAX_PLAYERS];
  /* a seat's points change shows as a pill in its panel header, one at a time: changes that come while one shows are
   * summed and shown after it */
  int pill_value[SV_MAX_PLAYERS], pill_pending[SV_MAX_PLAYERS];
  float pill_age[SV_MAX_PLAYERS];
  int shown_bowl[SV_MAX_PLAYERS][3];        /* the bowls as the HUD shows them (tokens in flight not yet landed) */
  int known_bowl[SV_MAX_PLAYERS][3];        /* the rules' bowls when last looked at */
  sv_token tok[SV_TOKENS];
  float flash_bowl[SV_MAX_PLAYERS];
  sv_view_stats stats;
} sv_view_state;

extern sv_view_state SV;

void sv_paint_face(int face, cw_vec2 px);                 /* hud.c */
int sv_option_face(const sv_state *s, bk_move m);         /* hud.c */
cw_rect sv_hud_part_rect(int seat, int part);           /* hud.c: a part of it: 0..2 coins, workers, sages; 3 shipping; 4 a step's workers; 5..7 bowls */
cw_rect sv_hud_panel_rect(int seat);                     /* hud.c: a seat's panel on the canvas */
cw_rect sv_hud_round_rect(int i);                        /* hud.c: round tile i on the canvas */
void sv_choice_words(const sv_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap); /* hud.c: a choice in words */
void sv_tips_init(void);                                 /* tips.c: the tooltips (after the game's actions) */
void sv_tips_draw(float dt, bool covered);               /* tips.c: in the HUD pass, last */
bool sv_tips_says_choice(int target);                    /* tips.c: the tooltip up now says that target's choice in words */
cw_vec2 sv_hud_vp_point(int seat);                        /* hud.c: where a seat's points sit on the canvas */
cw_vec2 sv_hud_bowl_point(int seat, int bowl);            /* hud.c: the centre of a seat's bowl */

#endif
