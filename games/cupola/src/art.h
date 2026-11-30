/* Cupola: geometry built in code from our own designs (art.c): the limewashed tower levels and their cupolas, the
 * builders, the terrace, the island it stands on with its terraced slopes, paths, dry-stone walls and shore, and the
 * plants, rocks and props on it. Every mesh carries vertex colours. */
#ifndef CUPOLA_ART_H
#define CUPOLA_ART_H

#include "three.h"

#define ART_CELL 1.0f                         /* a space on the terrace, metres */
static const float ART_LEVEL_Y[5] = { 0, 0.42f, 0.80f, 1.14f, 1.14f }; /* the top of each level (a cupola sits on 3) */

/* level 1..3 of a tower, its base at y 0 (each level is drawn at ART_LEVEL_Y[level - 1]) */
t3_geometry *art_level_geometry(int level);
/* a cupola, its base at y 0 */
t3_geometry *art_dome_geometry(void);
/* a builder of a colour (rgb 0..1), feet at y 0, about 0.74 tall */
t3_geometry *art_builder_geometry(const float rgb[3]);
/* the terrace: 25 stone flags with a rim, the flags' top at y 0 */
t3_geometry *art_terrace_geometry(void);
/* the island under it (slopes, paths, terrace walls, shore) and the far islands; the village on the slope; the grass
 * and flowers scattered on the hilltop */
t3_geometry *art_island_geometry(void);
t3_geometry *art_village_geometry(void);
t3_geometry *art_scatter_geometry(void);
/* the height of the island's drawn surface at (x, z): the triangle of the island mesh under that point */
float art_ground_y(float x, float z);

/* the plants, rocks and props: one geometry per kind (its foot at y 0, centred on x z 0), placed many times */
enum {
  ART_OLIVE,
  ART_CYPRESS,
  ART_PINE,
  ART_SHRUB,    /* a low round evergreen bush */
  ART_BROOM,    /* a spiky dry-island shrub with yellow flowers */
  ART_ROCK,     /* a weathered limestone boulder */
  ART_SLAB,     /* a flat rock (several on the shore) */
  ART_BLOCKS,   /* a builder's stack of cut stone blocks */
  ART_JARS,     /* two clay storage jars */
  ART_KINDS
};
typedef struct {
  int kind;
  float x, z, yaw, scale;
} art_prop;
/* every placed plant, rock and prop */
int art_props(const art_prop **out);
/* a kind's geometry; far: a lighter version for the ones far from the table camera */
t3_geometry *art_prop_geometry(int kind, bool far);
/* whether a placement counts as far (it takes the light geometry) */
bool art_prop_far(const art_prop *p);
/* the y a placement stands at: its foot sunk to the lowest ground under its footprint */
float art_prop_y(const art_prop *p);
/* the radius of a kind's footprint (its trunk or base) at scale 1 */
float art_prop_foot(int kind);

/* a flat square frame (a highlight on a space), centred, at y 0 */
t3_geometry *art_frame_geometry(float half_out, float half_in);
/* a flat disc at y 0 */
t3_geometry *art_disc_geometry(float r, int seg);
/* a round stone plaque (the choice plates beside the terrace), its top at y 0 */
t3_geometry *art_plaque_geometry(float r);

/* the cursor's arrow: a gold cone pointing down, its tip at y 0 */
t3_geometry *art_arrow_geometry(void);
/* a flat square at y 0 (a lit space's glow) */
t3_geometry *art_square_geometry(float half);

#endif
