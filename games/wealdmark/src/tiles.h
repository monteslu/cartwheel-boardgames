/* Wealdmark: the land tiles. Each kind is four edges (meadow, lane or town), maybe a chapel in the middle, maybe a
 * banner in its town. What a kind holds inside (which lanes, towns and meadows there are and which edge points each
 * touches) is worked out once from a small picture of the tile (WM_RASTER cells a side): the same picture the view
 * paints and builds the walls from, so what is drawn is what scores.
 *
 * Edges: 0 north, 1 east, 2 south, 3 west. Each edge has three points, clockwise around the tile: edge e has points
 * 3e, 3e + 1 (its middle) and 3e + 2. A lane crosses an edge at its middle point; a meadow edge has meadow at all
 * three; a lane edge has meadow at its two outer points; a town edge is town at all three. Turning a tile a quarter
 * clockwise takes edge e to e + 1 and point p to p + 3.
 *
 * Tile coordinates: u west to east, v north to south, both 0..1. */
#ifndef WEALDMARK_TILES_H
#define WEALDMARK_TILES_H

#include <stdbool.h>
#include <stdint.h>

#define WM_KINDS 25
#define WM_SEGMAX 8
#define WM_RASTER 48
#define WM_TILE_TOTAL 72

enum { WM_EDGE_MEADOW = 0, WM_EDGE_LANE = 1, WM_EDGE_TOWN = 2 };
enum { WM_SEG_LANE = 0, WM_SEG_TOWN = 1, WM_SEG_MEADOW = 2, WM_SEG_CHAPEL = 3 };
/* raster cells that are no segment */
#define WM_CELL_NONE 0xff  /* a scrap of grass that touches no edge */
#define WM_CELL_SQUARE 0xfe /* the little square where three or four lanes meet */

typedef struct wm_seg {
  uint8_t type;   /* WM_SEG_* */
  uint8_t edges;  /* lane or town: a bit per edge it reaches */
  uint16_t ports; /* a bit per edge point (12) */
  uint8_t towns;  /* meadow: a bit per town segment of this tile it borders */
  uint8_t banner; /* town: it carries the tile's banner */
  float au, av;   /* where a warden stands on it (tile coordinates) */
  int cells;
} wm_seg;

typedef struct wm_kind {
  const char *name;
  uint8_t edge[4];
  bool joined;    /* the town edges are one town (else each town edge is its own small town) */
  bool banner;
  bool chapel;
  uint8_t count;  /* in the game, the opening tile included */
  /* worked out by wm_tiles_init */
  int nseg;
  wm_seg seg[WM_SEGMAX];
  uint8_t port_seg[12];
  uint8_t rot_unique; /* a bit per quarter turn whose edges differ from every smaller turn's */
  uint8_t cell[WM_RASTER * WM_RASTER]; /* each cell's segment, or WM_CELL_NONE / WM_CELL_SQUARE */
} wm_kind;

/* the kinds (filled once by wm_tiles_init; safe to call again) */
extern wm_kind wm_kinds[WM_KINDS];
#define WM_START_KIND 3 /* the opening tile: a small town with a straight lane below it */
void wm_tiles_init(void);

/* the edge type of kind k turned rot quarters clockwise, at edge e */
static inline int wm_edge(int k, int rot, int e) { return wm_kinds[k].edge[(e - rot + 8) & 3]; }
/* the segment of kind k turned rot at edge point p */
static inline int wm_port_seg(int k, int rot, int p) { return wm_kinds[k].port_seg[(p - 3 * rot + 24) % 12]; }
/* a tile point turned rot quarters clockwise */
void wm_rotate_uv(int rot, float u, float v, float *ou, float *ov);

/* the picture's shapes, for the view: town strength (> 0 inside a town) and the lane's distance at (u, v) */
float wm_town_field(int k, float u, float v);
float wm_lane_dist(int k, float u, float v, int *which_edge);
bool wm_in_chapel(int k, float u, float v);
bool wm_in_square(int k, float u, float v);
int wm_lane_count(int k);

#endif
