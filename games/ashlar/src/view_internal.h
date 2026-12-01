/* Ashlar view internals: shared by view.c (the 3D table) and hud.c (faces, the HUD). */
#ifndef AS_VIEW_INTERNAL_H
#define AS_VIEW_INTERNAL_H

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "view.h"

#define AS_COINS_SHOWN 24 /* coins standing on the table per seat (the HUD has the count) */
#define AS_FLYERS 16

/* faces: 1..AS_CARD_TYPES-1 the cards, the plaques (lit and dim), and the backs by age */
enum { AS_FACE_PLAQUE = 200, AS_FACE_PLAQUE_DIM = 203, AS_FACE_BACK = BK_FACE_BACK };

typedef struct as_view_state {
  cw_tree *tree;
  cw_node world, cam;
  as_game *g;
  cw_node card[AS_INSTANCES];
  bk_pose pose[AS_INSTANCES];
  float scale[AS_INSTANCES];
  int8_t vis[AS_INSTANCES];   /* shown last frame */
  int16_t place[AS_INSTANCES]; /* where it lies (a code), for the landing sound */
  float travel[AS_INSTANCES];  /* > 0 while a card is on its way */
  cw_node ghost_card;
  cw_node plaque[3];
  bk_pose plaque_pose[3];
  float plaque_show;
  int plaque_face[3];
  cw_node plinth[AS_MAX_P], stage[AS_MAX_P][7][3], plan[AS_MAX_P][7][3], ghost_stage[7][3];
  float stage_t[AS_MAX_P][3];
  int8_t stages_shown[AS_MAX_P];
  cw_node coin[AS_MAX_P][AS_COINS_SHOWN];
  cw_node flyer[AS_FLYERS];
  t3_vec3 flyer_from[AS_FLYERS], flyer_to[AS_FLYERS];
  float flyer_t[AS_FLYERS];
  int8_t flyer_to_seat[AS_FLYERS];
  int coin_shown[AS_MAX_P];
  cw_node marker, seat_mat[AS_MAX_P], neutral_mat;
  /* numbers */
  bk_counter coins[AS_MAX_P], points[AS_MAX_P];
  bk_deltas deltas;
  /* words */
  char event[200];
  int event_seat;
  float event_age;
  int last_decisions, last_age, last_hand_pick;
  float banner_t;  /* the battle summary after an age, counting down */
  int banner_age;
  float pass_t;    /* the hands passing */
  int snd_hover, snd_turn;
  bool snd_over;
  as_view_stats stats;
} as_view_state;

extern as_view_state AV;
extern const uint32_t AS_SEAT_RGB[AS_MAX_P];
extern const char *const AS_SEAT_NAMES[AS_MAX_P];
#define AS_NEUTRAL_RGB 0xb3a993u /* the neutral city at two players: weathered stone */
uint32_t as_city_rgb(int p); /* a city's colour: its seat's, or the neutral city's stone */

void as_paint_face(int face, cw_vec2 px);            /* hud.c */
cw_vec2 as_hud_panel_point(int seat);                /* hud.c: where a seat's numbers show */
cw_rect as_hud_panel_rect(int seat, cw_vec2 canvas);  /* hud.c: a seat's panel on a canvas of that size */
void as_event_words(const as_state *s, char *buf, size_t cap); /* hud.c */
void as_card_words(int card, char *buf, size_t cap);           /* hud.c: what a card does, in words */
const char *as_civ_name(const as_state *s, int p);             /* hud.c: a seat's city-state (its seat name before the deal) */
void as_build_words(const as_state *s, int p, int card, char *buf, size_t cap); /* hud.c: what building it would cost */
void as_stage_words(const as_state *s, int p, char *buf, size_t cap);           /* hud.c: what the next stage gives and costs */
void as_sell_words(const as_state *s, char *buf, size_t cap);                   /* hud.c: what selling the chosen card does */
void as_stage_gain(const as_stage *sg, char *buf, size_t cap);                 /* hud.c: what a stage gives */
/* hud.c: where a panel's parts were drawn this frame, and the age bar (0) and its pick order (1) */
enum { AS_PART_PANEL, AS_PART_POINTS, AS_PART_COINS, AS_PART_SHIELDS, AS_PART_STAGES, AS_PART_LEARNING, AS_PART_GOODS, AS_PARTS };
cw_rect as_hud_part(int seat, int part);
cw_rect as_hud_age_rect(int which);
void as_tips_init(void);                 /* tips.c: the tooltips (after the game's actions) */
void as_tips_draw(float dt, bool covered); /* tips.c: in the HUD pass, last */

#endif
