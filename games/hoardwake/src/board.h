/* Hoardwake: the table in 3D. The wooden table, the board slab wearing the warren picture, the props on it (crystal
 * clusters, shop lanterns, treasure pedestals and their gems, cache chests, the gate), the dragon asleep beyond the
 * depths with its bag and the noise tray, and the pieces the view moves (burglars, noise cubes). */
#ifndef HG_BOARD_H
#define HG_BOARD_H

#include "cartwheel/scene.h"
#include "rules.h"
#include "three.h"

typedef struct hb_board {
  cw_node root;
  cw_node treasure[HW_ROOMS]; /* the gem on its pedestal (hidden once taken) */
  cw_node cache[HW_ROOMS];    /* the chest (hidden once opened) */
  cw_node dragon, dragon_head, bag;
  t3_vec3 bag_at, tray_at, dragon_at, spent_at;
} hb_board;

void hb_build(hb_board *b, cw_node parent);
cw_node hb_mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive);
cw_node hb_group(cw_node parent, const char *name);
/* a burglar figure in a seat colour (its feet at the node's origin) */
cw_node hb_burglar(cw_node parent, const char *name, uint32_t rgb);
/* a noise cube (owner: 0..3 a seat colour, 4 the dragon's black) */
cw_node hb_cube(cw_node parent, int owner);
/* a treasure's gem colour by its points */
uint32_t hb_gem_rgb(int value);

#endif
