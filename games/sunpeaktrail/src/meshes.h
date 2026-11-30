/* Sunpeak Trail: the map built as a few merged meshes (one draw per material): hex columns and the wild ground round
 * the route, the scenery (trees, huts, rocks, ruins, the sun peak: models made in Blender, games/sunpeaktrail/models,
 * merged per map), water, glowing bits; the barriers one mesh each (hidden once opened). Vertex colours carry the
 * colours. */
#ifndef SP_MESHES_H
#define SP_MESHES_H

#include "cartwheel/scene.h"
#include "rules.h"
#include "three.h"

/* a growing triangle soup with normals and colours */
typedef struct mb {
  float *pos, *nrm, *col;
  int n, cap; /* vertices */
} mb;

void mb_free(mb *b);
/* append geometry g (indexed or not) moved by m, coloured top (faces whose normal points up) and side */
void mb_add(mb *b, const t3_geometry *g, const t3_mat4 *m, uint32_t top_rgb, uint32_t side_rgb);
/* a flat hexagonal ring at height y (pointy top: corners toward +z and -z) */
void mb_hex_ring(mb *b, float x, float y, float z, float r0, float r1, uint32_t rgb);
t3_geometry *mb_geometry(const mb *b);

typedef struct sp_terrain {
  cw_node ground, water, props, glow;
  cw_node barrier[SP_MAX_BLOCKS];
  cw_node cave_find[SP_MAX_CAVES]; /* the glow of a cave that still holds finds */
  int tris, draws;                  /* what the map costs to draw: triangles and meshes */
  int nprops, floating;              /* scenery pieces placed, and those whose foot is above the ground under it */
} sp_terrain;

/* the map's meshes before they become nodes (what sp_terrain_build attaches; the headless mesh test reads them) */
#define SP_FLOAT_LOG 32
typedef struct sp_built {
  mb ground, water, props, glow, barrier[SP_MAX_BLOCKS], cave[SP_MAX_CAVES];
  int nprops, floating;
  float float_log[SP_FLOAT_LOG * 4]; /* the first floating pieces: model, x, y, z */
} sp_built;
/* test_key: sp_terrain_test_key's bits (1 lifts every piece, 2 dresses villages as jungle) */
void sp_terrain_meshes(sp_built *out, int map, int test_key);
void sp_built_free(sp_built *b);
/* the models from a parsed glTF (the game loads models/sunpeaktrail.glb itself; the headless test hands one in) */
struct t3_gltf;
void sp_models_use(struct t3_gltf *gl);
const char *sp_model_name(int md);

/* one explorer as one mesh in vertex colours: its clothes, hat and pack in rgb (models/sunpeaktrail.glb) */
t3_geometry *sp_explorer_geometry(uint32_t rgb);
/* the test switches the map is built with (SUNPEAKTRAIL_TEST_LIFT, SUNPEAKTRAIL_TEST_LOOK): a rebuild when they change */
int sp_terrain_test_key(void);

/* build route `map` under parent (freeing what an earlier call built) */
void sp_terrain_build(sp_terrain *t, cw_node parent, int map);
void sp_terrain_free(sp_terrain *t);

/* helpers the view shares */
cw_node sp_mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive);
t3_mat4 sp_xf(float x, float y, float z, float ry, float sx, float sy, float sz);
uint32_t sp_hash_u32(uint32_t a, uint32_t b);

#endif
