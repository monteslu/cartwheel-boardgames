/* Cupola: geometry built in code from our own designs (art.c): the limewashed tower levels, the cupolas, the
 * builders, the terrace and the island it stands on. Every mesh carries vertex colours. */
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
/* the island under it, the far islands and the village on the slope */
t3_geometry *art_island_geometry(void);
t3_geometry *art_village_geometry(void);
t3_geometry *art_trees_geometry(void);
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
