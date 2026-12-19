/* Sunpeak Trail: the map in 3D (the route's pieces, explorers, barriers, the reach of the card in hand, the ghost of a
 * move and its path) and the HUD over it (the explorers and their open hands, the market, the hand, the line that says
 * what the highlighted thing does, the how-to-play card, the end). It reads the game; it never decides anything. */
#ifndef SP_VIEW_H
#define SP_VIEW_H

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "game.h"

void view_init(cw_tree *t, tg_game *g);
void view_start(const tg_game *g);
void view_update(const tg_game *g, float dt);
void view_accents(void);
void view_hud(const tg_game *g, float dt);
void view_help(const tg_game *g, cw_vec2 sz, bool close_prompt);
int view_moving(void);

/* for the tooltips (tips.c) */
const char *view_who_name(const tg_game *g, int p, char *buf, size_t cap); /* an explorer's name */
const char *view_who_tag(const tg_game *g, int p, char *buf, size_t cap);  /* the word after the name: a computer's level, "you" (one person), or "" */
const char *view_who_kind(const tg_game *g, int p);                         /* the same in words for a line: " (computer)", " (you)" or "" */
const char *view_terrain_word(int kind);
bool view_under_panel(cw_vec2 stage_point);  /* a stage point (1280 x 720 units) under a HUD panel */
void view_target_words(const tg_game *g, const tg_target *t, char *line, size_t cap); /* what a confirm on t does */
void view_card_close(int type, cw_rect canvas_rect, int price, int left); /* a card's face drawn big (canvas px) */
cw_rect view_line_rect(void);
void view_seat_rects(const tg_game *g, cw_rect row[4], cw_rect hand[4], cw_rect *route); /* the explorers' rows, open hands, the route (stage) */                 /* the line over the hand, as last drawn (stage units) */

/* tips.c: the tooltips (boardkit/bk_tip.h) */
void tips_init(tg_game *g);                   /* in init, after the game's actions */
void tips_draw(tg_game *g, float dt);         /* in render, after the HUD, with the identity transform */

#endif
