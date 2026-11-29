/* Northlight Fair: the drawn art (art.c). Every good's icon, the tile faces, the seal stones, the mats and boards,
 * all painted with cw_r2d calls: once into card textures for the 3D pieces, and again on the HUD at any size. */
#ifndef NF_ART_H
#define NF_ART_H

#include "cartwheel/render2d.h"
#include "rules.h"

/* face ids for bk_card (fronts below BK_FACE_BACK) */
enum {
  FACE_TILE = 0,          /* + kind */
  FACE_STONE = 100,       /* + stone number 1..13 */
  FACE_MAT = 200,         /* + seat */
  FACE_PASS = 300,
  FACE_ROW = 301,         /* the row's long board: eight stalls */
  FACE_SKY = 302,         /* the season board: four lights */
  FACE_CLOTH = 303,       /* the wool cloth over the table, its woven border */
  FACE_BACKDROP = 304,    /* the night behind the fair: northern lights over pines */
  FACE_TAG = 305,         /* the bag's tag */
  FACE_TILE_BACK = 0x4000, /* BK_FACE_BACK */
  FACE_STONE_BACK = 0x4001,
  FACE_PLAIN_BACK = 0x4002,
};

void nf_art_fonts(cw_font display, cw_font text);
cw_font nf_art_display(void);
cw_font nf_art_text(void);
/* a good's icon centred on c, about 2r across */
void nf_icon(int kind, cw_vec2 c, float r, float alpha);
/* a good's colour (icon and frame) */
cw_color nf_kind_color(int kind, float alpha);
/* the short name printed on a tile */
const char *nf_tile_word(int kind);
/* the bk_card painter for every face above */
void nf_paint(int face, cw_vec2 px, void *user);
/* text helpers */
cw_text_metrics nf_text(cw_font f, const char *s, float x, float y, float size, cw_color col, cw_text_align al);
/* a seal stone drawn flat on the HUD (number on a disc; face down: its back) */
void nf_stone_2d(int value, cw_vec2 c, float r, bool face_down, float alpha);

#endif
