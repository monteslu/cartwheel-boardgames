/* Tideholm's sea and shore (shore.c): the island's beaches and sea floor as one terrain (a sloped sand shore from the
 * land's edge down under the engine's water, the same heights a static physics height field gives the water's floor
 * map, so the shallows, the shore foam and the refraction follow the coast), shore rocks leaned with the beach, the
 * harbours' piers on piles with a rowboat at each, and the wooden dock the plaques and dice stand on. Waterline shading
 * on everything standing in the water. Presentation only: the rules never read it. */
#ifndef TH_SHORE_H
#define TH_SHORE_H

#include "cartwheel/scene.h"
#include "rules.h"

/* once: the dock (plaques and dice stand on it) */
void th_shore_init(cw_node world, cw_node water);
/* a new island: its shore, floor, piers, boats and rocks under `parent` (freed with it), the water's wave mask and floor */
void th_shore_build(const th_state *s, cw_node parent);
/* per fixed tick: the waterlines, the boats riding the waves, small splashes by the boats */
void th_shore_tick(float dt);
/* the terrain's height at world (x, z): the land's bed under the tiles, the beach, the sea floor */
float th_shore_height(float x, float z);
/* the top of the dock's deck (what stands on it stands here) */
#define TH_DOCK_TOP 0.17f

#endif
