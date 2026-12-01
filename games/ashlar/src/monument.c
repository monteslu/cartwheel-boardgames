/* Ashlar's wonder monuments (monument.h). Colours are sRGB and become vertex colours (geom.h). */
#include "monument.h"

#include <math.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/resource.h"
#include "geom.h"

static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

/* The wonders are modelled in Blender (games/ashlar/models/wonders.blend) and drawn from assets/models/wonders.glb: one
 * mesh a city-state and stage, named w<civ>_s<stage>, in the game's units on the plinth's top (y = 0), each stage standing
 * on the one under it. A mesh has up to two parts by material: as_stone (matte, in its own vertex colours: marble,
 * brick, plaster, leaves, timber) and as_metal (bronze and gold, only where metal is). Here a stage becomes one
 * geometry with two groups: 0 the stone, 1 the metal (the view gives each its material). */
#define PARTS 4
typedef struct { const t3_geometry *g; int start, count; } part;
static part PART[7][3][2][PARTS];
static t3_geometry *STAGE[7][3];

static void take(t3_object *o, void *user) {
  (void)user;
  if (o->type != T3_MESH) return;
  int civ = -1, st = -1;
  for (t3_object *p = o; p && civ < 0; p = p->parent)
    if (p->name && p->name[0] == 'w' && p->name[1] && p->name[2] == '_' && p->name[3] == 's' && p->name[4]) civ = p->name[1] - '0', st = p->name[4] - '0';
  if (civ < 0 || civ > 6 || st < 0 || st > 2) CW_FATAL("ashlar: wonders.glb has a mesh '%s' that is no wonder stage", o->name ? o->name : "?");
  t3_mesh *m = (t3_mesh *)o;
  const t3_geometry *g = m->geometry;
  int total = g->index ? g->index->count : g->attributes[T3_ATTR_POSITION]->count;
  /* one material for the whole mesh, or (a multi-material mesh) one a geometry group */
  int ng = m->material_count > 1 ? g->group_count : 1;
  if (m->material_count > 1 && ng < 1) CW_FATAL("ashlar: wonders.glb: w%d_s%d has %d materials and no groups", civ, st, m->material_count);
  for (int i = 0; i < ng; i++) {
    int mi = m->material_count > 1 ? g->groups[i].material_index : 0;
    const t3_material *mat = mi >= 0 && mi < m->material_count ? m->materials[mi] : NULL;
    const char *mn = mat ? mat->name : NULL;
    int group = mn && strcmp(mn, "as_stone") == 0 ? 0 : mn && strcmp(mn, "as_metal") == 0 ? 1 : -1;
    if (group < 0) CW_FATAL("ashlar: wonders.glb: w%d_s%d has a part in material '%s' (as_stone or as_metal)", civ, st, mn ? mn : "?");
    int k = 0;
    while (k < PARTS && PART[civ][st][group][k].g) k++;
    if (k == PARTS) CW_FATAL("ashlar: wonders.glb: w%d_s%d has too many parts", civ, st);
    int s0 = m->material_count > 1 ? g->groups[i].start : 0, n0 = m->material_count > 1 ? g->groups[i].count : total;
    if (s0 + n0 > total) n0 = total - s0; /* (a group's count may run to infinity in three.js terms) */
    PART[civ][st][group][k] = (part){ g, s0, n0 };
  }
}

static void load(void) {
  if (STAGE[0][0]) return;
  cw_res r = cw_res_load("models/wonders.glb", CW_RES_GLTF);
  const cw_gltf *gl = cw_res_gltf(r);
  if (!gl) CW_FATAL("ashlar: models/wonders.glb did not load");
  t3_object_traverse(gl->gltf->scene, take, NULL);
  for (int c = 0; c < 7; c++)
    for (int s = 0; s < 3; s++) {
      if (!PART[c][s][0][0].g && !PART[c][s][1][0].g) CW_FATAL("ashlar: wonders.glb lacks w%d_s%d", c, s);
      as_gb *b = as_gb_new();
      for (int g = 0; g < 2; g++) {
        if (!PART[c][s][g][0].g) continue;
        as_gb_group(b, g);
        for (int k = 0; k < PARTS && PART[c][s][g][k].g; k++) as_gb_append_range(b, PART[c][s][g][k].g, PART[c][s][g][k].start, PART[c][s][g][k].count);
      }
      STAGE[c][s] = as_gb_geometry(b);
      as_gb_free(b);
    }
  /* (the resource stays loaded for the cart's life; the stages are copies) */
}

float as_wonder_stage_top(int civ, int stage) {
  load();
  return STAGE[civ][stage]->bounding_box.max.y;
}
float as_wonder_stage_low(int civ, int stage) {
  load();
  return STAGE[civ][stage]->bounding_box.min.y;
}

t3_geometry *as_wonder_stage(int civ, int stage) {
  if (civ < 0 || civ > 6 || stage < 0 || stage > 2) CW_FATAL("ashlar: no wonder stage %d of %d", stage, civ);
  load();
  t3_retain(STAGE[civ][stage]);
  return STAGE[civ][stage];
}

t3_geometry *as_plinth(void) {
  as_gb *b = as_gb_new();
  as_gb_box(b, v3(0, -0.09f, 0), v3(1.3f, 0.09f, 1.3f), 0, 0x4a4440);
  as_gb_box(b, v3(0, -0.02f, 0), v3(1.22f, 0.02f, 1.22f), 0, 0x5e5650);
  as_gb_ring(b, v3(0, 0, 0), 1.1f, 1.16f, 4, 0.7854f, 0.002f, 0xa88a4a);
  t3_geometry *g = as_gb_geometry(b);
  as_gb_free(b);
  return g;
}
