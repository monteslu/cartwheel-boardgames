/* Bottleworks view: the works floor on the table, the machines (that run while their works runs them), the crew, the
 * supply columns, the market, the order tiles, the power gauge and the option plates, and the HUD. It reads the
 * rules' state and never decides anything. view.c draws the table, hud.c the 2D parts. */
#ifndef BW_VIEW_H
#define BW_VIEW_H

#include "boardkit/bk_view.h"
#include "game.h"

typedef struct bw_view_stats {
  int32_t tiles_landed, crew_moved, ghost_shown, machines_running, label_overlaps, focus_shown;
  int32_t belt_empty; /* frames the market belt stood open and empty, a second after the market emptied */
} bw_view_stats;

void bw_view_init(cw_tree *tree, cw_node world, cw_node cam, bw_game *g);
void bw_view_start(void);                 /* a new match: the table cleared */
void bw_view_update(float dt);            /* per frame, after the ticks */
void bw_view_hud(float dt, bool help, const char *const *seat_names); /* inside a cw_r2d pass */
void bw_view_help_page(cw_vec2 canvas);  /* the how-to-play card as the title page, in a cw_r2d pass */
const bw_view_stats *bw_view_stats_get(void);
cw_vec2 bw_view_screen(t3_vec3 p);       /* a world point on the canvas */

/* ── shared by view.c and hud.c ── */
#define BW_FACE_OPT0 100   /* option plates */
#define BW_FACE_ORD0 120   /* order tiles 1..10 (face 120 + n) */
#define BW_FACE_PW0 140    /* power tiles +0, +1, +2 */
#define BW_FACE_GAUGE 145  /* the power price scale */
#define BW_FACE_TILEBACK 150
#define BW_FACE_ORDBACK 151
#define BW_FACE_PWBACK 152
#define BW_FACE_COLUMN0 160 /* the supply column name plates */

extern const uint32_t BW_SEAT_RGB[BW_MAX_P];
extern const char *const BW_SEAT_NAMES[BW_MAX_P];
extern const uint32_t BW_KIND_RGB[BW_KINDS];

typedef struct bw_view_state {
  cw_tree *tree;
  cw_node world, cam;
  bw_game *g;
  char opt_label[LY_OPTS][48];
  char opt_sub[LY_OPTS][48];
  bk_counter cash[BW_MAX_P];
  bk_deltas deltas;
  char event[200];
  int event_seat;
  float event_age;
  int last_decisions, last_round, last_price;
  bw_view_stats stats;
} bw_view_state;
extern bw_view_state BV;

void bw_paint_face(int face, cw_vec2 px);        /* hud.c */
cw_vec2 bw_hud_panel_point(int seat);            /* hud.c: where a seat's cash shows */
void bw_event_words(const bw_state *s, char *buf, size_t cap); /* hud.c */
void bw_option_words(const bw_state *s, bk_move m, char *label, size_t lcap, char *sub, size_t scap); /* hud.c */
/* small icons drawn with shapes: a bottle, a crate, a bolt, a crew figure, a coin */
enum { BW_ICON_BOTTLE, BW_ICON_CRATE, BW_ICON_BOLT, BW_ICON_CREW, BW_ICON_COIN };
void bw_icon(int icon, cw_vec2 c, float size, cw_color col); /* hud.c */
void bw_choice_words(const bw_state *s, int seat, bk_move m, char *buf, size_t cap); /* hud.c: what a confirm on m would do */
void bw_tile_lines(const bw_tile_def *d, char lines[4][96]); /* hud.c: a tile in words */
cw_rect bw_hud_panel_rect(int seat, int players);       /* hud.c: a seat panel on the canvas */
/* tips.c: the tooltips (bk_tip.h) */
void bw_tips_init(void);
void bw_tips_draw(float dt);
void bw_tips_hide(float dt);

#endif
