/* Ashlar's wonders: each city-state's monument in three stages, built from boxes, columns, cones and domes by code.
 * A stage's geometry stands on the plinth's top (y 0) at the origin, inside a 2.4 unit square, and sits on the
 * stages under it. */
#ifndef AS_MONUMENT_H
#define AS_MONUMENT_H

#include "cartwheel/render3d.h"

t3_geometry *as_wonder_stage(int civ, int stage);
t3_geometry *as_plinth(void);
float as_wonder_stage_top(int civ, int stage); /* the height a stage reaches (for the landing dust and the labels) */

#endif
