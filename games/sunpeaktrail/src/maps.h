/* Sunpeak Trail: the map pieces and the routes built from them.
 *
 * A map is a chain of hexagonal pieces of 19 hexes each (radius 2), laid edge to edge from the landing (the start
 * piece, four start hexes on its back edge) to the sun terrace (the goal piece, three goal hexes on its far edge).
 * The pieces between come from a set of eight, each turned one of six ways. Some borders between two pieces carry a
 * barrier (a fallen tree, a rope bridge, a toll gate, a rockfall) that the first explorer to pay for it removes and
 * keeps. A cave is a rock hex with a pile of finds; ending a move next to one takes its top find.
 *
 * Built once at start from the tables in maps.c (sp_maps_build, deterministic); the rules read sp_map_get(i). */
#ifndef SP_MAPS_H
#define SP_MAPS_H

#include <stdbool.h>
#include <stdint.h>

#define SP_MAX_HEX 192
#define SP_MAX_TILES 9
#define SP_MAX_BLOCKS 4
#define SP_MAX_CAVES 4
#define SP_CAVE_FINDS 4
#define SP_NO 0xff

/* terrain: the first three are also the three kinds of movement a card gives */
enum { SP_JUNGLE, SP_WATER, SP_VILLAGE, SP_RUBBLE, SP_CAMP, SP_MOUNTAIN, SP_CAVE, SP_GOAL };
#define SP_NKINDS 3

typedef struct sp_hex {
  int8_t q, r;     /* axial coordinates */
  uint8_t kind;    /* SP_JUNGLE .. SP_GOAL */
  uint8_t need;    /* the strength it takes to enter (cards discarded for rubble, removed for a camp) */
  uint8_t tile;    /* which piece of the chain (0 the landing) */
  uint8_t start;   /* start slot 0..3, SP_NO */
  uint8_t cave;    /* cave index, SP_NO */
  uint8_t nb[6];   /* neighbours by direction, SP_NO */
  float x, z;      /* world position of its centre (hex size 1, pointy top) */
} sp_hex;

typedef struct sp_block {
  uint8_t border; /* between piece `border` and piece `border + 1` */
  uint8_t kind;   /* SP_JUNGLE, SP_WATER, SP_VILLAGE or SP_RUBBLE (discard cards) */
  uint8_t need;
} sp_block;

typedef struct sp_map {
  const char *name, *blurb;
  int nhex, ntiles, nblocks, ncaves;
  sp_hex hex[SP_MAX_HEX];
  sp_block block[SP_MAX_BLOCKS];
  uint8_t cave_hex[SP_MAX_CAVES];
  uint8_t start[4];
  uint8_t tile_def[SP_MAX_TILES], tile_rot[SP_MAX_TILES];
  float tile_x[SP_MAX_TILES], tile_z[SP_MAX_TILES];
  /* the cheapest way to the goal from each hex, split by what it costs: jungle, water, coins, cards (rubble and
   * camps); barriers left out (the rules add those still standing ahead) */
  float togo[SP_MAX_HEX][4];
  uint8_t steps[SP_MAX_HEX]; /* hexes on that way */
} sp_map;

#define SP_NMAPS 4
void sp_maps_build(void);
extern bool sp_maps_lenient;
const sp_map *sp_map_get(int i);
/* the border hexes of barrier b crossed by a step a -> b (true when the step crosses it) */
bool sp_step_crosses(const sp_map *m, int a, int b, int block);
const char *sp_tile_name(int def);
int sp_hex_at(const sp_map *m, int q, int r); /* SP_NO when off the map */

#endif
