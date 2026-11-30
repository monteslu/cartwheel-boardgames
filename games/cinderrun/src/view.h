/* Cinder Run's table: the road's sections, the cars, the dice, the marks for every choice, and the animation of what
 * the rules did (a drive, a ram, a shot, a boulder, the road falling away).
 *
 * The view plays the match log in order on the fixed tick: each entry is one item (the rules state before and after
 * it, rebuilt with the rules' own apply and checked against the log's hash), shown for a set number of ticks. While
 * items wait, the game is busy and nobody moves, so people (and the CPUs) always see the table as the rules hold it
 * when they choose. Item lengths are tick counts, so a replay and every host are busy on the same ticks. */
#ifndef CR_VIEW_H
#define CR_VIEW_H

#include "cartwheel/scene.h"
#include "game.h"

#define CR_CELL_X 1.0f
#define CR_CELL_Z 0.95f

typedef struct cr_view_stats {
  int32_t items, drives, rams, swipes, crashes, wrecks, explosions, shots, hits, boulders, scrolls, rolls, ghosts, rumbles; /* scrolls: shown */
} cr_view_stats;

void view_init(cw_tree *tree, cw_node world, cw_node camera);
/* a new match (beats short when g->fast): the table shows its state at once */
void view_reset(const cr_game *g);
/* fixed_update, before the game's tick: new log entries become items, the current item advances; sets g->busy */
void view_tick(cr_game *g);
/* fixed_update, before the game's tick: the select targets' places for the state the rules hold */
void view_place_targets(const cr_game *g);
cw_node *view_target_nodes(void);
/* per frame: poses, effects, highlights and ghosts */
void view_frame(const cr_game *g, float dt);
/* in a 2D pass: the labels that sit on the table (hull pips, marks' words, score pops) */
void view_hud(const cr_game *g, cw_vec2 canvas, float dt);
/* the state the table shows now (the rules' state once nothing is playing) */
const cr_state *view_shown(void);
/* where a cell is on the canvas (for the HUD and the tests' taps) */
cw_vec2 view_cell_px(float row, float lane, cw_vec2 canvas);
const cr_view_stats *view_stats(void);
/* the text the table says right now about the last thing that happened (empty: nothing), and how faded (0..1) */
const char *view_banner(float *alpha);


/* for the tooltips (tips.c) */
const cr_state *view_table_state(void);                     /* the state the table shows this frame */
cw_rect view_rect(t3_vec3 c, float hx, float hz, cw_vec2 canvas); /* a table rectangle (centre, half sizes) on the canvas */
t3_vec3 view_cell(float row, float lane);                   /* a road cell's centre in the world */
bool view_car_at(int c, t3_vec3 *at);                       /* where car c is drawn now (false: not shown, or a wreck) */

#endif
