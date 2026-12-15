/* Sunpeak Trail: the map meshes. See meshes.h. */
#include "meshes.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "layout.h"

uint32_t sp_hash_u32(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u + (a << 6) + (a >> 2));
  h ^= h >> 16, h *= 0x85ebca6bu, h ^= h >> 13, h *= 0xc2b2ae35u, h ^= h >> 16;
  return h;
}
static float hf(uint32_t a, uint32_t b) { return (float)(sp_hash_u32(a, b) & 0xffffff) / 16777216.0f; }

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static void rgb3(uint32_t h, float out[3]) {
  out[0] = lin((float)((h >> 16) & 255) / 255.0f), out[1] = lin((float)((h >> 8) & 255) / 255.0f), out[2] = lin((float)(h & 255) / 255.0f);
}
/* a colour a little lighter or darker (k around 1) */
static uint32_t tint(uint32_t h, float k) {
  int r = (int)((float)((h >> 16) & 255) * k), g = (int)((float)((h >> 8) & 255) * k), b = (int)((float)(h & 255) * k);
  r = r > 255 ? 255 : r, g = g > 255 ? 255 : g, b = b > 255 ? 255 : b;
  return (uint32_t)(r << 16 | g << 8 | b);
}

void mb_free(mb *b) {
  free(b->pos), free(b->nrm), free(b->col);
  memset(b, 0, sizeof *b);
}
static void grow(mb *b, int more) {
  if (b->n + more <= b->cap) return;
  int cap = b->cap ? b->cap : 4096;
  while (cap < b->n + more) cap *= 2;
  b->pos = realloc(b->pos, (size_t)cap * 3 * sizeof(float));
  b->nrm = realloc(b->nrm, (size_t)cap * 3 * sizeof(float));
  b->col = realloc(b->col, (size_t)cap * 3 * sizeof(float));
  if (!b->pos || !b->nrm || !b->col) CW_FATAL("sunpeaktrail: out of memory building the map");
  b->cap = cap;
}
static void vert(mb *b, t3_vec3 p, t3_vec3 n, const float c[3]) {
  float *P = b->pos + b->n * 3, *N = b->nrm + b->n * 3, *C = b->col + b->n * 3;
  P[0] = p.x, P[1] = p.y, P[2] = p.z, N[0] = n.x, N[1] = n.y, N[2] = n.z, C[0] = c[0], C[1] = c[1], C[2] = c[2];
  b->n++;
}

void mb_add(mb *b, const t3_geometry *g, const t3_mat4 *m, uint32_t top_rgb, uint32_t side_rgb) {
  const t3_attribute *pa = g->attributes[T3_ATTR_POSITION], *na = g->attributes[T3_ATTR_NORMAL];
  if (!pa) return;
  const float *P = (const float *)pa->array, *N = na ? (const float *)na->array : NULL;
  int count = g->index ? g->index->count : pa->count;
  grow(b, count);
  float top[3], side[3];
  rgb3(top_rgb, top), rgb3(side_rgb, side);
  for (int i = 0; i < count; i++) {
    int k = i;
    if (g->index) k = g->index->type == T3_UINT32 ? (int)((const uint32_t *)g->index->array)[i] : (int)((const uint16_t *)g->index->array)[i];
    t3_vec3 p = t3_vec3_apply_mat4((t3_vec3){ P[k * 3], P[k * 3 + 1], P[k * 3 + 2] }, m);
    t3_vec3 n = N ? t3_vec3_transform_direction((t3_vec3){ N[k * 3], N[k * 3 + 1], N[k * 3 + 2] }, m) : (t3_vec3){ 0, 1, 0 };
    vert(b, p, n, n.y > 0.55f ? top : side);
  }
}

void mb_hex_ring(mb *b, float x, float y, float z, float r0, float r1, uint32_t rgb) {
  grow(b, 36);
  float c[3];
  rgb3(rgb, c);
  t3_vec3 up = { 0, 1, 0 };
  for (int k = 0; k < 6; k++) {
    float a0 = (30.0f + 60.0f * (float)k) * 0.0174533f, a1 = (30.0f + 60.0f * (float)(k + 1)) * 0.0174533f;
    t3_vec3 i0 = { x + r0 * cosf(a0), y, z + r0 * sinf(a0) }, o0 = { x + r1 * cosf(a0), y, z + r1 * sinf(a0) };
    t3_vec3 i1 = { x + r0 * cosf(a1), y, z + r0 * sinf(a1) }, o1 = { x + r1 * cosf(a1), y, z + r1 * sinf(a1) };
    /* counter-clockwise seen from above */
    vert(b, i0, up, c), vert(b, i1, up, c), vert(b, o0, up, c);
    vert(b, o0, up, c), vert(b, i1, up, c), vert(b, o1, up, c);
  }
}

t3_geometry *mb_geometry(const mb *b) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->pos, b->n, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b->nrm, b->n, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->col, b->n, 3));
  t3_geometry_compute_bounding_box(g);
  t3_geometry_compute_bounding_sphere(g);
  return g;
}

cw_node sp_mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("sunpeaktrail: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}

t3_mat4 sp_xf(float x, float y, float z, float ry, float sx, float sy, float sz) {
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, ry), (t3_vec3){ sx, sy, sz });
  return m;
}
static t3_mat4 xf_rot(float x, float y, float z, t3_quat q, float sx, float sy, float sz) {
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, q, (t3_vec3){ sx, sy, sz });
  return m;
}


/* ── the models (assets/models/sunpeaktrail.glb, made in Blender: games/sunpeaktrail/models/sunpeaktrail.blend) ──
 * Each model is a node holding one mesh per material, named "<model>.<material>". The game merges them into the map's
 * few meshes, each part in its material's colour; "cloth" and "clothdark" take the explorer's colour, "glow*" parts go
 * to the unlit mesh. Every model stands on its origin. */
enum { ROLE_PLAIN, ROLE_CLOTH, ROLE_CLOTHDARK, ROLE_GLOW };
enum {
  MD_EXPLORER, MD_TREE_A, MD_TREE_B, MD_TREE_C, MD_PALM_A, MD_PALM_B, MD_FERN, MD_BUSH_A, MD_BUSH_B, MD_REEDS, MD_LILY,
  MD_RAPID, MD_HUT_ROUND, MD_HUT_LONG, MD_WELL, MD_FENCE, MD_BOULDER_A, MD_BOULDER_B, MD_RUIN_PILLAR, MD_RUIN_WALL,
  MD_PEBBLES, MD_MOUNTAIN, MD_CRAG, MD_CAVE, MD_TENT, MD_CAMPFIRE, MD_CRATES, MD_TERRACE, MD_SUNPEAK, MD_BAR_LOG,
  MD_BAR_BRIDGE, MD_BAR_GATE, MD_BAR_ROCKS, MD_COUNT
};
static const char *const MD_NAME[MD_COUNT] = {
  "explorer", "tree_a", "tree_b", "tree_c", "palm_a", "palm_b", "fern", "bush_a", "bush_b", "reeds", "lily",
  "rapid", "hut_round", "hut_long", "well", "fence", "boulder_a", "boulder_b", "ruin_pillar", "ruin_wall",
  "pebbles", "mountain", "crag", "cave", "tent", "campfire", "crates", "terrace", "sunpeak", "bar_log",
  "bar_bridge", "bar_gate", "bar_rocks",
};
#define MD_PARTS 24
typedef struct md_part {
  const t3_geometry *geo;
  t3_mat4 m;
  float col[3];
  int role;
} md_part;
typedef struct md_model {
  md_part part[MD_PARTS];
  int n;
} md_model;
static md_model MD[MD_COUNT];
static const char *md_collecting; /* the model whose parts md_collect gathers */
static const char *md_part_name;  /* the last part's name (the roles check names one) */
static bool md_loaded;

static void md_collect(t3_object *o, void *ctx) {
  md_model *md = ctx;
  if (o->type != T3_MESH) return;
  t3_mesh *me = (t3_mesh *)o;
  if (!me->geometry || me->material_count < 1 || !me->materials[0]) return;
  if (md->n >= MD_PARTS) CW_FATAL("sunpeaktrail: a model has more than %d parts", MD_PARTS);
  md_part *p = &md->part[md->n++];
  p->geo = me->geometry;
  p->m = o->matrix_world;
  p->col[0] = me->materials[0]->color.r, p->col[1] = me->materials[0]->color.g, p->col[2] = me->materials[0]->color.b;
  /* the loader drops the dot from a node's name ("terrace.glowsun" is "terraceglowsun"): the role follows the model's name */
  md_part_name = o->name;
  size_t mn = strlen(md_collecting);
  const char *role = o->name && !strncmp(o->name, md_collecting, mn) ? o->name + mn : "";
  while (*role && !isalnum((unsigned char)*role)) role++; /* "." or "_", whichever the loader left */
  p->role = !strcmp(role, "cloth") ? ROLE_CLOTH : !strcmp(role, "clothdark") ? ROLE_CLOTHDARK : !strncmp(role, "glow", 4) ? ROLE_GLOW : ROLE_PLAIN;
}

void sp_models_use(t3_gltf *gl) {
  if (md_loaded) return;
  if (!gl || !gl->scene) CW_FATAL("sunpeaktrail: models/sunpeaktrail.glb has no scene");
  /* the glTF stays loaded for the cart's life: the parts keep pointing at its geometry */
  t3_object_update_matrix_world(gl->scene, true);
  for (int i = 0; i < MD_COUNT; i++) {
    t3_object *root = t3_object_get_by_name(gl->scene, MD_NAME[i]);
    if (root && root->type == T3_MESH) root = root->parent; /* a loader that named a part like its model */
    if (!root) CW_FATAL("sunpeaktrail: models/sunpeaktrail.glb has no model %s", MD_NAME[i]);
    t3_mat4 inv;
    t3_mat4_invert(&inv, &root->matrix_world);
    md_collecting = MD_NAME[i];
    t3_object_traverse(root, md_collect, &MD[i]);
    if (!MD[i].n) CW_FATAL("sunpeaktrail: the model %s has no meshes", MD_NAME[i]);
    for (int k = 0; k < MD[i].n; k++) { /* each part relative to its model's origin */
      t3_mat4 rel;
      t3_mat4_multiply(&rel, &inv, &MD[i].part[k].m);
      MD[i].part[k].m = rel;
    }
  }
  int cloth = 0, glow = 0;
  for (int k = 0; k < MD[MD_EXPLORER].n; k++) cloth += MD[MD_EXPLORER].part[k].role == ROLE_CLOTH;
  for (int k = 0; k < MD[MD_TERRACE].n; k++) glow += MD[MD_TERRACE].part[k].role == ROLE_GLOW;
  if (!cloth || !glow) CW_FATAL("sunpeaktrail: the models lost their roles (explorer cloth %d, terrace glow %d; a part is named %s)", cloth, glow,
                                  md_part_name ? md_part_name : "(none)");
  md_loaded = true;
}
const char *sp_model_name(int md) { return md >= 0 && md < MD_COUNT ? MD_NAME[md] : "?"; }

static void md_load(void) {
  if (md_loaded) return;
  cw_res r = cw_res_load("models/sunpeaktrail.glb", CW_RES_GLTF);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("sunpeaktrail: models/sunpeaktrail.glb did not load");
  const cw_gltf *g = cw_res_gltf(r);
  if (!g) CW_FATAL("sunpeaktrail: models/sunpeaktrail.glb is not a glTF");
  sp_models_use(g->gltf);
}

/* append geometry g moved by m in one linear colour; the lowest y it reached goes to *miny */
static void mb_add_lin(mb *b, const t3_geometry *g, const t3_mat4 *m, const float c[3], float *miny) {
  const t3_attribute *pa = g->attributes[T3_ATTR_POSITION], *na = g->attributes[T3_ATTR_NORMAL];
  if (!pa) return;
  const float *P = (const float *)pa->array, *N = na ? (const float *)na->array : NULL;
  int count = g->index ? g->index->count : pa->count;
  grow(b, count);
  for (int i = 0; i < count; i++) {
    int k = i;
    if (g->index) k = g->index->type == T3_UINT32 ? (int)((const uint32_t *)g->index->array)[i] : (int)((const uint16_t *)g->index->array)[i];
    t3_vec3 p = t3_vec3_apply_mat4((t3_vec3){ P[k * 3], P[k * 3 + 1], P[k * 3 + 2] }, m);
    t3_vec3 n = N ? t3_vec3_transform_direction((t3_vec3){ N[k * 3], N[k * 3 + 1], N[k * 3 + 2] }, m) : (t3_vec3){ 0, 1, 0 };
    vert(b, p, n, c);
    if (miny && p.y < *miny) *miny = p.y;
  }
}

static void part_colour(const md_part *p, const float cloth[3], float k, float out[3]) {
  if (cloth && p->role == ROLE_CLOTH) out[0] = cloth[0], out[1] = cloth[1], out[2] = cloth[2];
  else if (cloth && p->role == ROLE_CLOTHDARK) out[0] = cloth[0] * 0.42f, out[1] = cloth[1] * 0.42f, out[2] = cloth[2] * 0.42f;
  else out[0] = p->col[0] * k, out[1] = p->col[1] * k, out[2] = p->col[2] * k;
}

t3_geometry *sp_explorer_geometry(uint32_t rgb) {
  md_load();
  float cloth[3];
  rgb3(rgb, cloth);
  mb b = { 0 };
  for (int k = 0; k < MD[MD_EXPLORER].n; k++) {
    float c[3];
    part_colour(&MD[MD_EXPLORER].part[k], cloth, 1.0f, c);
    mb_add_lin(&b, MD[MD_EXPLORER].part[k].geo, &MD[MD_EXPLORER].part[k].m, c, NULL);
  }
  t3_geometry *g = mb_geometry(&b);
  mb_free(&b);
  return g;
}

/* ── the ground under a point (the grounding check) ───────────────────── */

#define FRINGE_TOP 0.0f
#define TABLE_Y -0.13f
#define MAX_CELLS (SP_MAX_HEX * 3)
static struct {
  float x[MAX_CELLS], z[MAX_CELLS], top[MAX_CELLS];
  int n;
} G;

static void ground_add(float x, float z, float top) {
  if (G.n >= MAX_CELLS) CW_FATAL("sunpeaktrail: more than %d ground cells", MAX_CELLS);
  G.x[G.n] = x, G.z[G.n] = z, G.top[G.n] = top, G.n++;
}
/* the top of the highest hex column holding (x, z) (its inner circle 0.836, plus the narrow gap between columns), else the table */
static float ground_at(float x, float z) {
  const float a = 0.836f + 0.035f;
  float best = TABLE_Y;
  for (int i = 0; i < G.n; i++) {
    float dx = x - G.x[i], dz = z - G.z[i];
    if (fabsf(dx) > a || fabsf(0.5f * dx + 0.866f * dz) > a || fabsf(-0.5f * dx + 0.866f * dz) > a) continue;
    if (G.top[i] > best) best = G.top[i];
  }
  return best;
}

/* ── placing a model ───────────────────────────────────────────────────── */

static struct {
  t3_geometry *column, *fringe, *disk, *octa, *ring;
  t3_material *ground, *water, *glow;
  bool made;
} P;

static struct {
  sp_built *t;
  float lift;     /* the grounding control: every piece this much above where it belongs */
  bool look_ctl;  /* the kinds control: villages dressed as jungle */
} B;

#define AUTO_Y -1000.0f
/* model md at (x, y, z) turned yaw, scaled s (sy up), colours times k; y AUTO_Y stands it on the lowest ground under its
 * foot. Counts the piece, and as floating when any foot vertex is above the ground under it. */
static void place(mb *props, mb *glow, int md, float x, float y, float z, float yaw, float s, float sy, float k) {
  t3_mat4 base = sp_xf(0, 0, 0, yaw, s, sy, s);
  const md_model *mm = &MD[md];
  if (y == AUTO_Y) { /* the lowest ground under the model's footprint */
    y = 1e9f;
    for (int i = 0; i < mm->n; i++) {
      if (mm->part[i].role == ROLE_GLOW) continue;
      const t3_attribute *pa = mm->part[i].geo->attributes[T3_ATTR_POSITION];
      const float *Pp = (const float *)pa->array;
      t3_mat4 m;
      t3_mat4_multiply(&m, &base, &mm->part[i].m);
      for (int v = 0; v < pa->count; v++) {
        t3_vec3 p = t3_vec3_apply_mat4((t3_vec3){ Pp[v * 3], Pp[v * 3 + 1], Pp[v * 3 + 2] }, &m);
        if (p.y < 0.01f) y = fminf(y, ground_at(x + p.x, z + p.z));
      }
    }
    if (y > 1e8f) y = ground_at(x, z);
  }
  y += B.lift;
  t3_mat4 at = sp_xf(x, y, z, yaw, s, sy, s);
  int first = props->n;
  float miny = 1e9f;
  for (int i = 0; i < mm->n; i++) {
    const md_part *p = &mm->part[i];
    t3_mat4 m;
    t3_mat4_multiply(&m, &at, &p->m);
    float c[3];
    part_colour(p, NULL, k, c);
    /* Cool, exposed granite against warm ironstone around the cave mouths.
     * Preserve the shading of each rock and the glow of the crystals. */
    if (md == MD_MOUNTAIN) { c[0] *= 0.86f; c[1] *= 1.18f; c[2] *= 1.65f; }
    if (md == MD_CAVE) { c[0] *= 1.18f; c[1] *= 0.64f; c[2] *= 0.55f; }
    if (p->role == ROLE_GLOW) mb_add_lin(glow, p->geo, &m, p->col, NULL);
    else mb_add_lin(props, p->geo, &m, c, &miny);
  }
  /* the grounding check: every vertex at the piece's foot against the ground under it */
  bool floats = false;
  for (int v = first; v < props->n && !floats; v++) {
    const float *q = props->pos + v * 3;
    if (q[1] > miny + 0.01f) continue;
    if (q[1] - ground_at(q[0], q[2]) > 0.012f) floats = true;
  }
  B.t->nprops++;
  if (floats) {
    if (B.t->floating < SP_FLOAT_LOG) {
      float *f = &B.t->float_log[B.t->floating * 4];
      f[0] = (float)md, f[1] = x, f[2] = y, f[3] = z;
    }
    B.t->floating++;
  }
}

static void make_prims(void) {
  if (P.made) return;
  md_load();
  P.column = t3_cylinder_geometry_new(0.965f, 0.965f, 1.0f, 6, 1, false);
  P.fringe = t3_cylinder_geometry_new(1.0f, 1.0f, 1.0f, 6, 1, false);
  P.disk = t3_cylinder_geometry_new(1.0f, 1.0f, 1.0f, 9, 1, false);
  P.octa = t3_octahedron_geometry_new(1.0f, 0);
  P.ring = t3_cylinder_geometry_new(0.972f, 0.972f, 1.0f, 6, 1, true); /* a band round a column's side */
  P.ground = t3_mesh_physical_material_new(0xffffff);
  P.ground->vertex_colors = true, P.ground->roughness = 0.92f, P.ground->metalness = 0;
  P.ground->flat_shading = true;
  P.water = t3_mesh_physical_material_new(0xffffff);
  P.water->vertex_colors = true, P.water->roughness = 0.18f, P.water->metalness = 0.05f;
  P.glow = t3_mesh_basic_material_new(0xffffff);
  P.glow->vertex_colors = true;
  P.made = true;
}

/* terrain colours by strength 1..3 (and the rest) */
static uint32_t top_colour(int kind, int need) {
  static const uint32_t J[3] = { 0x5f9a3a, 0x3f7f2e, 0x2a6326 }, W[3] = { 0x4aa6c8, 0x2f7fb0, 0x1f5a92 }, V[3] = { 0xd8b878, 0xcfa660, 0xc49450 };
  int i = need < 1 ? 0 : need > 3 ? 2 : need - 1;
  switch (kind) {
  case SP_JUNGLE: return J[i];
  case SP_WATER: return W[i];
  case SP_VILLAGE: return V[i];
  case SP_RUBBLE: return need > 1 ? 0x7a7068 : 0x8a8178;
  case SP_CAMP: return need > 1 ? 0x8a4a34 : 0x9a5a3e;
  case SP_MOUNTAIN: return 0x8896aa;
  case SP_CAVE: return 0x563b39;
  case SP_GOAL: return 0xe0b850;
  default: return 0x808080;
  }
}

/* a spot inside the hex (radius r of the inner circle), from a seed */
static void spot(uint32_t seed, int i, float r, float *dx, float *dz) {
  float a = hf(seed, 100 + i) * 6.2832f, d = sqrtf(hf(seed, 200 + i)) * r;
  *dx = cosf(a) * d, *dz = sinf(a) * d;
}

/* flat patches on a hex top (leaf litter, paving, gravel): surface, not pieces */
static void patches(mb *ground, float x, float y, float z, uint32_t seed, int n, float r, float size, uint32_t col, float spread) {
  for (int i = 0; i < n; i++) {
    float dx, dz;
    spot(seed, 300 + i, r, &dx, &dz);
    float s = size * (0.6f + 0.8f * hf(seed, 400 + i));
    t3_mat4 m = sp_xf(x + dx, y + 0.002f, z + dz, hf(seed, 500 + i) * 6.28f, s, 0.004f, s * (0.6f + 0.5f * hf(seed, 600 + i)));
    uint32_t c = tint(col, 1.0f - spread + 2.0f * spread * hf(seed, 700 + i));
    mb_add(ground, P.disk, &m, c, c);
  }
}

/* a thin circle on the water: a ripple */
static void ripple(mb *water, float x, float y, float z, float r, uint32_t rgb) {
  float c[3];
  rgb3(rgb, c);
  grow(water, 20 * 6);
  t3_vec3 up = { 0, 1, 0 };
  for (int k = 0; k < 20; k++) {
    float a0 = 6.2832f * (float)k / 20.0f, a1 = 6.2832f * (float)(k + 1) / 20.0f, r1 = r + 0.022f;
    t3_vec3 i0 = { x + r * cosf(a0), y, z + r * sinf(a0) }, o0 = { x + r1 * cosf(a0), y, z + r1 * sinf(a0) };
    t3_vec3 i1 = { x + r * cosf(a1), y, z + r * sinf(a1) }, o1 = { x + r1 * cosf(a1), y, z + r1 * sinf(a1) };
    vert(water, i0, up, c), vert(water, i1, up, c), vert(water, o0, up, c);
    vert(water, o0, up, c), vert(water, i1, up, c), vert(water, o1, up, c);
  }
}

/* the column's side: a band of the top's colour under the lip, and rock strata on stony kinds */
static void column_sides(mb *ground, float x, float top, float z, int kind, uint32_t c, uint32_t seed) {
  if (kind == SP_WATER) return;
  t3_mat4 lip = sp_xf(x, top - 0.02f, z, 0, 1, 0.04f, 1);
  mb_add(ground, P.ring, &lip, tint(c, 0.8f), tint(c, 0.8f));
  if (kind == SP_MOUNTAIN || kind == SP_CAVE || kind == SP_RUBBLE) {
    static const uint32_t S[3] = { 0x6a625a, 0x84786a, 0x5a544e };
    for (int k = 0; k < 3; k++) {
      float y = -0.1f + (top + 0.06f) * (0.2f + 0.22f * (float)k) + 0.02f * hf(seed, 900 + k);
      t3_mat4 st = sp_xf(x, y, z, 0, 1, 0.035f + 0.02f * hf(seed, 910 + k), 1);
      mb_add(ground, P.ring, &st, S[k], S[k]);
    }
  } else {
    t3_mat4 soil = sp_xf(x, top * 0.35f, z, 0, 1, 0.03f, 1);
    mb_add(ground, P.ring, &soil, 0x4a3a28, 0x4a3a28);
  }
}

static const int JUNGLE_TREES[4] = { MD_TREE_A, MD_TREE_B, MD_TREE_C, MD_PALM_A };

static void dress_hex(mb *props, mb *glow, mb *ground, mb *water, const sp_map *m, int h) {
  const sp_hex *e = &m->hex[h];
  int kind = e->kind == SP_VILLAGE && B.look_ctl ? SP_JUNGLE : e->kind;
  float x = e->x, z = e->z, y = ly_top(e->kind);
  uint32_t seed = sp_hash_u32((uint32_t)h * 31u + 7u, (uint32_t)(e->q * 1000 + e->r));
  uint32_t top = top_colour(kind, e->need);
  float dx, dz;
  switch (kind) {
  case SP_JUNGLE: {
    patches(ground, x, y, z, seed, 6, 0.66f, 0.16f, top, 0.16f);
    int trees = e->start != SP_NO ? 2 : 1 + 2 * e->need;
    for (int i = 0; i < trees; i++) {
      spot(seed, i, e->start != SP_NO ? 0.66f : 0.6f, &dx, &dz);
      if (e->start != SP_NO) { /* the start's middle stays open: its trees stand at the rim */
        float d = sqrtf(dx * dx + dz * dz) + 1e-4f;
        dx *= 0.6f / d, dz *= 0.6f / d;
      }
      int md = JUNGLE_TREES[sp_hash_u32(seed, 10 + (uint32_t)i) % 4];
      if (md == MD_PALM_A && (i & 1)) md = MD_PALM_B;
      if (e->need >= 3 && md == MD_TREE_A) md = MD_TREE_C; /* the deep jungle hangs with vines */
      float s = 0.82f + 0.08f * (float)e->need + 0.22f * hf(seed, 300 + i);
      place(props, glow, md, x + dx, y, z + dz, hf(seed, 20 + i) * 6.28f, s, s * (0.9f + 0.2f * hf(seed, 30 + i)),
            (e->need >= 3 ? 0.78f : 0.92f) + 0.18f * hf(seed, 40 + i));
    }
    for (int i = 0; i < 2 + e->need; i++) { /* the understory: ferns and bushes */
      spot(seed, 40 + i, 0.68f, &dx, &dz);
      int md = i % 3 == 2 ? (i & 4 ? MD_BUSH_B : MD_BUSH_A) : MD_FERN;
      float s = 0.85f + 0.35f * hf(seed, 500 + i);
      place(props, glow, md, x + dx, y, z + dz, hf(seed, 510 + i) * 6.28f, s, s, 0.9f + 0.2f * hf(seed, 520 + i));
    }
    if (e->start != SP_NO) mb_hex_ring(props, x, y + 0.006f, z, 0.64f, 0.72f, 0x8a7a5a);
    break;
  }
  case SP_WATER:
    for (int i = 0; i < 2 + e->need; i++) { /* ripples, more and whiter where the water runs fast */
      spot(seed, 60 + i, 0.5f, &dx, &dz);
      ripple(water, x + dx, y + 0.004f, z + dz, 0.06f + 0.1f * hf(seed, 70 + i), tint(top, e->need >= 2 ? 1.55f : 1.3f));
    }
    if (e->need == 1) { /* calm water: lily pads and reeds at the edge */
      for (int i = 0; i < 3; i++) {
        spot(seed, i, 0.58f, &dx, &dz);
        place(props, glow, MD_LILY, x + dx, y, z + dz, hf(seed, 80 + i) * 6.28f, 0.9f + 0.4f * hf(seed, 81 + i), 1, 1);
      }
    } else { /* rapids: white water over stones */
      for (int i = 0; i < 2 * e->need - 1; i++) {
        spot(seed, i, 0.6f, &dx, &dz);
        float s = 0.9f + 0.5f * hf(seed, 90 + i);
        place(props, glow, MD_RAPID, x + dx, y, z + dz, hf(seed, 91 + i) * 6.28f, s, s, 1);
      }
    }
    {
      float a = hf(seed, 95) * 6.28f;
      place(props, glow, MD_REEDS, x + 0.66f * cosf(a), y, z + 0.66f * sinf(a), a, 1.0f, 1.0f, 1);
    }
    break;
  case SP_VILLAGE: {
    patches(ground, x, y, z, seed, 7, 0.66f, 0.07f, 0xb8a890, 0.08f); /* paving stones */
    for (int i = 0; i < e->need; i++) {
      spot(seed, i * 3, 0.45f, &dx, &dz);
      if (e->need == 1) dx = dz = 0;
      float yaw = atan2f(-dx, -dz) + 3.1416f + 0.4f * (hf(seed, 610 + i) - 0.5f); /* doors face the middle */
      if (e->need == 1) yaw = hf(seed, 600) * 6.28f;
      place(props, glow, (sp_hash_u32(seed, 620 + i) & 1) ? MD_HUT_LONG : MD_HUT_ROUND, x + dx, y, z + dz, yaw, 1.05f, 1.05f,
            0.94f + 0.12f * hf(seed, 630 + i));
    }
    spot(seed, 9, 0.62f, &dx, &dz);
    place(props, glow, e->need >= 2 ? MD_WELL : MD_FENCE, x + dx * 1.05f, y, z + dz * 1.05f, hf(seed, 640) * 6.28f, 1, 1, 1);
    spot(seed, 11, 0.66f, &dx, &dz);
    place(props, glow, MD_PALM_B, x + dx, y, z + dz, hf(seed, 650) * 6.28f, 0.85f, 0.85f, 1);
    break;
  }
  case SP_RUBBLE:
    patches(ground, x, y, z, seed, 8, 0.66f, 0.06f, 0x9a9088, 0.12f); /* gravel */
    for (int i = 0; i < 1 + e->need; i++) {
      spot(seed, i, 0.5f, &dx, &dz);
      float s = 0.75f + 0.12f * (float)e->need + 0.2f * hf(seed, 700 + i);
      place(props, glow, (i & 1) ? MD_BOULDER_B : MD_BOULDER_A, x + dx, y, z + dz, hf(seed, 710 + i) * 6.28f, s, s, 0.92f + 0.16f * hf(seed, 720 + i));
    }
    spot(seed, 20, 0.55f, &dx, &dz);
    place(props, glow, e->need >= 2 ? MD_RUIN_PILLAR : MD_RUIN_WALL, x + dx, y, z + dz, hf(seed, 730) * 6.28f, 1, 1, 1);
    spot(seed, 21, 0.6f, &dx, &dz);
    place(props, glow, MD_PEBBLES, x + dx, y, z + dz, hf(seed, 740) * 6.28f, 1, 1, 1);
    break;
  case SP_CAMP:
    for (int i = 0; i < e->need; i++) {
      spot(seed, i * 5, 0.45f, &dx, &dz);
      place(props, glow, MD_TENT, x + dx, y, z + dz, hf(seed, 800 + i) * 6.28f, 1.3f, 1.3f, 1);
    }
    place(props, glow, MD_CAMPFIRE, x + 0.2f, y, z - 0.22f, 0, 1.2f, 1.2f, 1);
    place(props, glow, MD_CRATES, x - 0.3f, y, z + 0.3f, hf(seed, 810) * 6.28f, 1.1f, 1.1f, 1);
    break;
  case SP_MOUNTAIN: {
    float hgt = 1.15f + 0.6f * hf(seed, 1);
    place(props, glow, MD_MOUNTAIN, x, y, z, hf(seed, 2) * 6.28f, 1.0f, hgt, 1);
    spot(seed, 3, 0.35f, &dx, &dz);
    place(props, glow, MD_CRAG, x + dx, y, z + dz, hf(seed, 4) * 6.28f, 0.55f, 0.55f + 0.3f * hf(seed, 5), 1);
    break;
  }
  case SP_CAVE:
    place(props, glow, MD_CAVE, x, y, z - 0.04f, 0, 1.0f, 1.0f, 1);
    place(props, glow, MD_PEBBLES, x + 0.45f, y, z + 0.42f, 1.0f, 0.9f, 0.9f, 1);
    break;
  case SP_GOAL: {
    patches(ground, x, y, z, seed, 6, 0.62f, 0.12f, 0xf0d890, 0.06f);
    /* a shrine on the far side of each terrace hex, facing back down the route */
    int last = m->ntiles - 1;
    float ox = x - m->tile_x[last], oz = z - m->tile_z[last], ol = sqrtf(ox * ox + oz * oz);
    if (ol < 1e-3f) ox = 0, oz = -1, ol = 1;
    ox /= ol, oz /= ol;
    place(props, glow, MD_TERRACE, x + ox * 0.46f, y, z + oz * 0.46f, atan2f(-ox, -oz), 0.48f, 0.48f, 1);
    break;
  }
  default: break;
  }
}

static void barrier_mesh(mb *b, mb *glow, const sp_map *m, int bi) {
  static const int MODEL[4] = { MD_BAR_LOG, MD_BAR_BRIDGE, MD_BAR_GATE, MD_BAR_ROCKS };
  int kind = m->block[bi].kind, md = MODEL[kind <= SP_VILLAGE ? kind : 3];
  for (int i = 0; i < m->nhex; i++)
    for (int k = 0; k < 6; k++) {
      int j = m->hex[i].nb[k];
      if (j == SP_NO || j < i || !sp_step_crosses(m, i, j, bi)) continue;
      int ki = m->hex[i].kind, kj = m->hex[j].kind;
      if (ki == SP_MOUNTAIN || ki == SP_CAVE || kj == SP_MOUNTAIN || kj == SP_CAVE) continue;
      float mx = (m->hex[i].x + m->hex[j].x) * 0.5f, mz = (m->hex[i].z + m->hex[j].z) * 0.5f;
      float dx = m->hex[j].x - m->hex[i].x, dz = m->hex[j].z - m->hex[i].z;
      float yaw = atan2f(dx, dz) + 1.5708f; /* along the shared edge */
      place(b, glow, md, mx, AUTO_Y, mz, yaw, 1.0f, 1.0f, 1.0f);
    }
}

/* the land round the route: low wild ground, never a hex of the route (lower, muted, no strength), with trees, rocks and ruins */
static void fringe(mb *ground, mb *props, mb *glow, const sp_map *m, float peak_x, float peak_z) {
  static const int8_t DQ[6] = { 1, 1, 0, -1, -1, 0 }, DR[6] = { 0, -1, -1, 0, 1, 1 };
  int8_t fq[MAX_CELLS], fr[MAX_CELLS];
  int n = 0;
  for (int h = 0; h < m->nhex; h++)
    for (int d = 0; d < 6; d++) {
      int q = m->hex[h].q + DQ[d], r = m->hex[h].r + DR[d];
      if (sp_hex_at(m, q, r) != SP_NO) continue;
      bool dup = false;
      for (int i = 0; i < n && !dup; i++) dup = fq[i] == q && fr[i] == r;
      if (!dup && n < MAX_CELLS - SP_MAX_HEX) fq[n] = (int8_t)q, fr[n] = (int8_t)r, n++;
    }
  /* and the ground the sun peak stands on: every cell within two of the peak's that is not the route's */
  if (peak_x != 0 || peak_z != 0) {
    int pr = (int)lroundf(peak_z / 1.5f), pq = (int)lroundf(peak_x / 1.7320508f - (float)pr * 0.5f);
    for (int dq = -2; dq <= 2; dq++)
      for (int dr = -2; dr <= 2; dr++) {
        if (abs(dq + dr) > 2) continue;
        int q = pq + dq, r = pr + dr;
        if (sp_hex_at(m, q, r) != SP_NO) continue;
        bool dup = false;
        for (int i = 0; i < n && !dup; i++) dup = fq[i] == q && fr[i] == r;
        if (!dup && n < MAX_CELLS - SP_MAX_HEX) fq[n] = (int8_t)q, fr[n] = (int8_t)r, n++;
      }
  }
  for (int i = 0; i < n; i++) {
    float x = 1.7320508f * ((float)fq[i] + (float)fr[i] * 0.5f), z = 1.5f * (float)fr[i];
    ground_add(x, z, FRINGE_TOP);
  }
  for (int i = 0; i < n; i++) {
    float x = 1.7320508f * ((float)fq[i] + (float)fr[i] * 0.5f), z = 1.5f * (float)fr[i];
    uint32_t seed = sp_hash_u32((uint32_t)(fq[i] * 977 + 13), (uint32_t)(fr[i] * 131 + 7));
    /* one even stretch of dark forest floor: the cells overlap and share one colour, so no hex shows in it */
    t3_mat4 cm = sp_xf(x, (FRINGE_TOP + TABLE_Y) * 0.5f, z, 0, 1.02f, FRINGE_TOP - TABLE_Y, 1.02f);
    mb_add(ground, P.fringe, &cm, 0x5e6240, 0x3a3226);
    patches(ground, x, FRINGE_TOP, z, seed, 3, 0.75f, 0.22f, 0x5e6240, 0.12f);
    if ((x - peak_x) * (x - peak_x) + (z - peak_z) * (z - peak_z) < 7.0f) continue; /* under the peak */
    /* what stands on it: nothing tall where it would hide the route from the camera (in front of a route hex) */
    bool front = false;
    for (int h = 0; h < m->nhex && !front; h++) {
      float dx = m->hex[h].x - x, dz = m->hex[h].z - z;
      front = dz < -0.5f && dz > -4.5f && fabsf(dx) < 1.8f;
    }
    float roll = hf(seed, 2);
    float dx, dz;
    spot(seed, 3, 0.45f, &dx, &dz);
    float yaw = hf(seed, 4) * 6.28f, s = 0.75f + 0.25f * hf(seed, 5);
    int md;
    if (roll < 0.15f) md = -1;
    else if (front) md = roll < 0.5f ? MD_PEBBLES : roll < 0.65f ? MD_BUSH_A : roll < 0.8f ? MD_RUIN_WALL : MD_FERN;
    else md = roll < 0.5f ? JUNGLE_TREES[sp_hash_u32(seed, 6) % 4] : roll < 0.65f ? MD_BOULDER_B : roll < 0.78f ? MD_RUIN_PILLAR
         : roll < 0.9f ? MD_BUSH_B : MD_RUIN_WALL;
    if (md >= 0) place(props, glow, md, x + dx, FRINGE_TOP, z + dz, yaw, s, s, 0.82f);
    if (roll > 0.6f) {
      spot(seed, 7, 0.6f, &dx, &dz);
      place(props, glow, front ? MD_FERN : MD_BUSH_A, x + dx, FRINGE_TOP, z + dz, yaw + 1.0f, 0.8f, 0.8f, 0.82f);
    }
  }
}

void sp_terrain_free(sp_terrain *t) {
  cw_node *all[] = { &t->ground, &t->water, &t->props, &t->glow };
  for (int i = 0; i < 4; i++)
    if (cw_node_valid(*all[i])) cw_node_free(*all[i]);
  for (int b = 0; b < SP_MAX_BLOCKS; b++)
    if (cw_node_valid(t->barrier[b])) cw_node_free(t->barrier[b]);
  for (int c = 0; c < SP_MAX_CAVES; c++)
    if (cw_node_valid(t->cave_find[c])) cw_node_free(t->cave_find[c]);
  memset(t, 0, sizeof *t);
}

static void attach(sp_terrain *t, cw_node parent, cw_node *out, const char *name, mb *b, t3_material *mat, bool cast) {
  if (!b->n) return;
  t->tris += b->n / 3, t->draws++;
  t3_geometry *g = mb_geometry(b);
  *out = sp_mesh_node(parent, name, g, mat, cast, true);
  t3_release(g);
}

int sp_terrain_test_key(void) {
  return (cw_test_env("SUNPEAKTRAIL_TEST_LIFT") ? 1 : 0) | (cw_test_env("SUNPEAKTRAIL_TEST_LOOK") ? 2 : 0);
}

void sp_built_free(sp_built *b) {
  mb_free(&b->ground), mb_free(&b->water), mb_free(&b->props), mb_free(&b->glow);
  for (int i = 0; i < SP_MAX_BLOCKS; i++) mb_free(&b->barrier[i]);
  for (int i = 0; i < SP_MAX_CAVES; i++) mb_free(&b->cave[i]);
  memset(b, 0, sizeof *b);
}

void sp_terrain_meshes(sp_built *out, int map, int test_key) {
  make_prims();
  memset(out, 0, sizeof *out);
  B.t = out, B.lift = test_key & 1 ? 0.06f : 0, B.look_ctl = test_key & 2;
  const sp_map *m = sp_map_get(map);
  mb ground = { 0 }, water = { 0 }, props = { 0 }, glow = { 0 };
  G.n = 0;
  for (int h = 0; h < m->nhex; h++) ground_add(m->hex[h].x, m->hex[h].z, ly_top(m->hex[h].kind));
  /* the sun peak stands past the terrace, away from the route */
  float gx = 0, gz = 0;
  int gn = 0;
  for (int h = 0; h < m->nhex; h++)
    if (m->hex[h].kind == SP_GOAL) gx += m->hex[h].x, gz += m->hex[h].z, gn++;
  int last = m->ntiles - 1;
  float px = 0, pz = 0;
  if (gn) {
    gx /= (float)gn, gz /= (float)gn;
    float ox = gx - m->tile_x[last], oz = gz - m->tile_z[last], ol = sqrtf(ox * ox + oz * oz);
    if (ol < 1e-3f) ox = 0, oz = -1, ol = 1;
    px = gx + ox / ol * 3.2f, pz = gz + oz / ol * 3.2f;
  }
  fringe(&ground, &props, &glow, m, px, pz);
  if (gn) {
    float ox = gx - px, oz = gz - pz;
    place(&props, &glow, MD_SUNPEAK, px, AUTO_Y, pz, atan2f(ox, oz), 1.2f, 1.2f, 1);
  }
  for (int h = 0; h < m->nhex; h++) {
    const sp_hex *e = &m->hex[h];
    int kind = e->kind == SP_VILLAGE && B.look_ctl ? SP_JUNGLE : e->kind;
    float top = ly_top(e->kind), base = TABLE_Y + 0.01f;
    uint32_t seed = sp_hash_u32((uint32_t)h, 991u);
    uint32_t c = tint(top_colour(kind, e->need), 0.94f + 0.12f * hf(seed, 1));
    t3_mat4 cm = sp_xf(e->x, (top + base) * 0.5f, e->z, 0, 1, top - base, 1);
    if (kind == SP_WATER) mb_add(&water, P.column, &cm, c, tint(c, 0.6f));
    else mb_add(&ground, P.column, &cm, c, kind == SP_GOAL ? 0x9a7a3a : 0x5a4632);
    column_sides(&ground, e->x, top, e->z, kind, c, seed);
    dress_hex(&props, &glow, &ground, &water, m, h);
  }
  out->ground = ground, out->water = water, out->props = props, out->glow = glow;
  for (int b = 0; b < m->nblocks; b++) {
    mb bg = { 0 };
    barrier_mesh(&out->barrier[b], &bg, m, b);
    mb_free(&bg);
  }
  for (int c = 0; c < m->ncaves; c++) { /* the finds: crystals glowing at the cave mouth */
    const sp_hex *e = &m->hex[m->cave_hex[c]];
    for (int k = 0; k < 3; k++) {
      t3_mat4 om = sp_xf(e->x - 0.18f + 0.18f * (float)k, ly_top(SP_CAVE) + 0.1f + 0.05f * (float)(k % 2), e->z + 0.66f, 0.3f * (float)k, 0.06f, 0.12f, 0.06f);
      mb_add(&out->cave[c], P.octa, &om, 0x7ae8ff, 0x4ac8e8);
    }
  }
}

void sp_terrain_build(sp_terrain *t, cw_node parent, int map) {
  sp_terrain_free(t);
  sp_built b;
  sp_terrain_meshes(&b, map, sp_terrain_test_key());
  const sp_map *m = sp_map_get(map);
  attach(t, parent, &t->ground, "Hexes", &b.ground, P.ground, false);
  attach(t, parent, &t->water, "Water", &b.water, P.water, false);
  attach(t, parent, &t->props, "Scenery", &b.props, P.ground, true);
  attach(t, parent, &t->glow, "Glow", &b.glow, P.glow, false);
  for (int i = 0; i < m->nblocks; i++) attach(t, parent, &t->barrier[i], "Barrier", &b.barrier[i], P.ground, true);
  for (int i = 0; i < m->ncaves; i++) attach(t, parent, &t->cave_find[i], "CaveFinds", &b.cave[i], P.glow, false);
  t->nprops = b.nprops, t->floating = b.floating;
  sp_built_free(&b);
}
