/* Wealdmark: the land's art, made in code from the tiles' own shapes (tiles.h). */
#ifndef WEALDMARK_ART_H
#define WEALDMARK_ART_H

#include <stdint.h>

#include "three.h"
#include "tiles.h"

/* kind k's painted top, size x size RGBA (u along x, v along y) */
void art_tile_top(int k, int size, uint8_t *rgba);
/* oak planks for the table, size x size RGBA, tiling */
void art_oak(int size, uint8_t *rgba);
/* what stands on a tile of kind k (walls, houses, a banner, a chapel, a well, trees, sheep, hay, stones) as one
 * vertex-coloured mesh in the tile's own frame: x east and z south from its middle, y up from its top. Seeded, so
 * the ghost of a tile and the tile laid look alike. NULL when nothing stands on it */
t3_geometry *art_tile_props(int k, uint32_t seed);
/* the old warden (before the modelled ones in assets/models/wardens.glb): a little cloaked figure in white. Kept only for
 * the control WEALDMARK_TEST_OLD_PAWNS=1, which the pawn contrast check must fail */
t3_geometry *art_warden(void);
/* light wood grain for the painted wardens, size x size RGBA, tiling: streaks along v, a grey multiplier near white */
void art_grain(int size, uint8_t *rgba);
/* a soft round shadow, size x size RGBA: black, alpha falling from the middle to nothing at the edge */
void art_blob(int size, uint8_t *rgba);
/* a tile slab of half-width half and height h: its painted top (uv) and its earthen sides (vertex colours) */
void art_slab(float half, float h, t3_geometry **top, t3_geometry **sides);

/* the builder underneath (positions, normals, colours, uvs) */
typedef struct ab {
  float *pos, *nrm, *col, *uv;
  uint32_t *idx;
  int nv, ni, capv, capi;
} ab;
t3_geometry *ab_finish(ab *b);
void ab_free(ab *b);

#endif
