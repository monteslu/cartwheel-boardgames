/* Ashlar's icons, drawn with plain 2D shapes (no picture files): the seven goods, coins, points, shields, the three
 * learning symbols and a few marks. The card painter and the HUD both use them, so a card and its words agree. */
#ifndef AS_ICONS_H
#define AS_ICONS_H

#include "cartwheel/render2d.h"

enum {
  AS_IC_RES0 = 0, /* + good: timber, stone, clay, ore, glass, linen, parchment */
  AS_IC_COIN = 7,
  AS_IC_VP,
  AS_IC_SHIELD,
  AS_IC_SYM0, /* + symbol: healing, gears, writing */
  AS_IC_WILD = AS_IC_SYM0 + 3,
  AS_IC_CHAIN,
  AS_IC_ARROW_L,
  AS_IC_ARROW_R,
  AS_IC_STAGE,
  AS_IC_DEFEAT,
  AS_IC_COUNT
};

/* The rim the next icons get (width a share of each icon's size; 0: none): a card face gives its icons a dark rim, a dark
 * HUD panel a light one, so each icon stands off the ground it lies on at 4.5:1 or more whatever its own colours. */
typedef struct as_rim { uint32_t rgb; float width; } as_rim;
as_rim as_icon_rim(uint32_t rgb, float width); /* returns the rim it replaces (to put back) */
/* an icon centred on c, `size` across, faded by alpha */
void as_icon(int icon, cw_vec2 c, float size, float alpha);
/* an icon with a number on it (points and coins: the number inside; others: beside, to the right) */
void as_icon_num(int icon, int n, cw_vec2 c, float size, float alpha);
/* a card-kind chip: a little card in the kind's colour */
void as_kind_chip(int kind, cw_vec2 c, float size, float alpha);
/* the kind colours (sRGB 0xRRGGBB) */
extern const uint32_t AS_KIND_RGB[7];
extern const uint32_t AS_RES_RGB[7];
cw_color as_rgb(uint32_t rgb, float a);
float as_text(float x, float y, float size, cw_color col, const char *s, int align, float outline); /* align 0 left, 1 centre, 2 right */
/* The ground the next as_text calls sit on (a HUD panel's colour): their colours are made readable there, a seat
 * colour (seats[0..n-1]) as that seat's ink (bk_contrast.h). seats NULL: none (card faces keep their colours). */
void as_text_ground(uint32_t rgb, const uint32_t *seats, int n);
cw_color as_ink(cw_color c); /* a colour as as_text would draw it now */
float as_measure(float size, const char *s);

#endif
