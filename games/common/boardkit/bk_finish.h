#pragma once
#include "cartwheel/scene.h"

/* Plane height, grain cycles per world unit, strength (+ wood, - fabric)
 * and reflected window light. A negative scale turns the grain 90 degrees.
 * Leave all four zero in a scene with no horizontal playing surface. */
typedef struct bk_surface { float height, scale, grain, gloss; } bk_surface;

/* Install once per scene, before the first draw. */
void bk_finish_install(cw_tree *tree, const bk_surface *surface);
