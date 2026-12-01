/* Hoardwake: the table in 3D. See board.h. */
#include "board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "layout.h"

static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

cw_node hb_group(cw_node parent, const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  return n;
}

cw_node hb_mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("hoardwake: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}

static cw_node at(cw_node n, float x, float y, float z) {
  cw_node3d_set_position(n, v3(x, y, z));
  return n;
}

static t3_material *matte(uint32_t rgb, float rough) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = rough, m->metalness = 0;
  return m;
}
static t3_material *glow(uint32_t rgb, uint32_t em, float k) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = 0.3f, m->metalness = 0;
  m->emissive = (t3_color){ (float)((em >> 16) & 255) / 255.0f, (float)((em >> 8) & 255) / 255.0f, (float)(em & 255) / 255.0f };
  m->emissive_intensity = k;
  return m;
}

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("hoardwake: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("hoardwake: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("hoardwake: %s is not a texture", path);
  t->anisotropy = 8; /* the table and board lie at a slant: filtered along it, their print stays sharp */
  return t;
}

uint32_t hb_gem_rgb(int v) {
  return v <= 5 ? 0x7ad0f0 : v <= 7 ? 0x6ae090 : v <= 10 ? 0x40c8a8 : v <= 15 ? 0xb070f0 : v <= 20 ? 0xf05a8a : v <= 25 ? 0xf0a030 : 0xf04030;
}

/* ── the models (models/hoardwake.blend, exported to assets/models/hoardwake.glb) ───────────────────────────────
 * Each model is a glTF node named after it with one mesh per material slot (the material's name says the slot).
 * Every vertex carries its colour (COLOR_0); the game makes one material per slot: base (matte), shiny (gold, brass,
 * steel), seat (the burglar's seat colour times the vertex colour), glow (lit from inside), gem (the treasure's gem
 * colour by its points) and wing (the dragon's wing membrane, both sides). */
static const char *const MODEL_NAMES[HB_MODELS] = { "dragon_body", "dragon_head", "dragon_wings", "hoard", "burglar0", "burglar1", "burglar2",
                                                    "burglar3", "crystals", "chest", "chest_big", "pedestal", "art5", "art7", "art10",
                                                    "art15", "art20", "art25", "art30", "shop", "padlock", "gate", "rim0", "rim1", "rim2" };
static const char *const SLOT_NAMES[HB_SLOTS] = { "hw_base", "hw_shiny", "hw_seat", "hw_glow", "hw_gem", "hw_wing" };
static struct {
  t3_geometry *part[HB_MODELS][HB_SLOTS];
  t3_material *mat[HB_SLOTS];
  bool loaded;
} MD;

static int model_of(const t3_object *o) {
  for (; o; o = o->parent)
    if (o->name)
      for (int k = 0; k < HB_MODELS; k++)
        if (strcmp(o->name, MODEL_NAMES[k]) == 0) return k;
  return -1;
}
static void take_part(t3_object *o, void *user) {
  (void)user;
  if (o->type != T3_MESH) return;
  t3_mesh *mesh = (t3_mesh *)o;
  int model = model_of(o), slot = -1;
  const char *mn = mesh->material_count == 1 && mesh->materials[0] ? mesh->materials[0]->name : NULL;
  for (int i = 0; mn && i < HB_SLOTS; i++)
    if (strcmp(mn, SLOT_NAMES[i]) == 0) slot = i;
  if (model < 0 || slot < 0) CW_FATAL("hoardwake: hoardwake.glb has a part '%s' with material '%s' (not a model and slot)", o->name ? o->name : "?", mn ? mn : "?");
  if (MD.part[model][slot]) CW_FATAL("hoardwake: hoardwake.glb: %s has two %s parts", MODEL_NAMES[model], SLOT_NAMES[slot]);
  t3_geometry *g = mesh->geometry;
  if (!g->attributes[T3_ATTR_COLOR]) CW_FATAL("hoardwake: hoardwake.glb: %s %s has no vertex colours", MODEL_NAMES[model], SLOT_NAMES[slot]);
  t3_retain(g);
  MD.part[model][slot] = g;
}
static t3_material *slot_material(int slot, uint32_t rgb) {
  t3_material *m;
  if (slot == HB_GLOW) {
    m = t3_mesh_basic_material_new(rgb); /* unlit: it gives light, it does not take it */
  } else {
    m = t3_mesh_physical_material_new(rgb);
    m->roughness = slot == HB_SHINY ? 0.34f : slot == HB_GEM ? 0.15f : 0.85f;
    m->metalness = slot == HB_SHINY ? 0.45f : 0;
    if (slot == HB_GEM) {
      m->emissive = (t3_color){ (float)((rgb >> 16) & 255) / 255.0f, (float)((rgb >> 8) & 255) / 255.0f, (float)(rgb & 255) / 255.0f };
      m->emissive_intensity = 0.35f;
    }
    if (slot == HB_WING) m->side = T3_DOUBLE_SIDE;
  }
  m->vertex_colors = true;
  return m;
}
static void load_models(void) {
  if (MD.loaded) return;
  cw_res r = cw_res_load("models/hoardwake.glb", CW_RES_GLTF);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("hoardwake: models/hoardwake.glb did not load");
  const cw_gltf *gl = cw_res_gltf(r);
  if (!gl) CW_FATAL("hoardwake: models/hoardwake.glb is not a glTF");
  t3_object_traverse(gl->gltf->scene, take_part, NULL);
  for (int k = 0; k < HB_MODELS; k++) {
    bool any = false;
    for (int s = 0; s < HB_SLOTS; s++) any |= MD.part[k][s] != NULL;
    if (!any) CW_FATAL("hoardwake: hoardwake.glb lacks the model %s", MODEL_NAMES[k]);
  }
  for (int s = 0; s < HB_SLOTS; s++) MD.mat[s] = slot_material(s, 0xffffff);
  MD.loaded = true; /* (the parts are retained; the resource stays loaded for the cart's life) */
}
t3_geometry *hb_model_part(int model, int slot) { load_models(); return MD.part[model][slot]; }

/* the lowest point of a model placed at node n, in world units (its parts' boxes through the node's transform) */
float hb_model_bottom(cw_node n, int model) {
  load_models();
  const t3_mat4 *m = cw_node3d_global_transform(n);
  if (!m) CW_FATAL("hoardwake: a model's node has no transform");
  float lo = 1e9f;
  for (int s = 0; s < HB_SLOTS; s++) {
    t3_geometry *g = MD.part[model][s];
    if (!g) continue;
    if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
    for (int k = 0; k < 8; k++) {
      float x = k & 1 ? g->bounding_box.max.x : g->bounding_box.min.x, y = k & 2 ? g->bounding_box.max.y : g->bounding_box.min.y,
            z = k & 4 ? g->bounding_box.max.z : g->bounding_box.min.z;
      float wy = m->e[1] * x + m->e[5] * y + m->e[9] * z + m->e[13];
      lo = wy < lo ? wy : lo;
    }
  }
  return lo;
}
static void reg(hb_board *b, cw_node n, int model, float ground) {
  if (b->nprops >= HB_MAX_PROPS) CW_FATAL("hoardwake: more than %d props to check for grounding", HB_MAX_PROPS);
  b->prop[b->nprops++] = (hb_prop){ n, model, ground };
}

/* a model as a group of meshes, one per slot; mats[slot] overrides a slot's shared material (NULL: the shared one) */
cw_node hb_model(cw_node parent, const char *name, int model, t3_material *const *mats, bool cast) {
  load_models();
  cw_node g = hb_group(parent, name);
  for (int s = 0; s < HB_SLOTS; s++) {
    if (!MD.part[model][s]) continue;
    t3_material *m = mats && mats[s] ? mats[s] : MD.mat[s];
    hb_mesh_node(g, SLOT_NAMES[s], MD.part[model][s], m, cast && s != HB_GLOW, s != HB_GLOW);
  }
  return g;
}

/* a burglar in a seat colour: hooded, a pack on the back, a tool each (variant 0..3: a crowbar, a lantern, a rope and
 * grapple, a dagger and a loot sack); its feet at the node's origin */
cw_node hb_burglar(cw_node parent, const char *name, uint32_t rgb, int variant) {
  t3_material *mats[HB_SLOTS] = { 0 };
  mats[HB_SEAT] = slot_material(HB_SEAT, rgb);
  cw_node g = hb_model(parent, name, HB_BURGLAR0 + (variant & 3), mats, true);
  t3_release(mats[HB_SEAT]);
  return g;
}


cw_node hb_cube(cw_node parent, int owner) {
  static t3_geometry *box;
  static t3_material *mat[5];
  if (!box) box = t3_box_geometry_new(0.2f, 0.2f, 0.2f, 1, 1, 1);
  if (!mat[owner]) {
    uint32_t rgb = 0x18161a;
    if (owner < 4) {
      cw_color c = bk_seat_color(owner);
      rgb = (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255);
    }
    mat[owner] = matte(rgb, owner < 4 ? 0.55f : 0.35f);
  }
  return hb_mesh_node(parent, "Cube", box, mat[owner], true, true);
}

/* ── the warren carved in stone ────────────────────────────────────────────────────────────────────────────────
 * The rock the warren is cut into: a height field over the board picture, standing LY_ROCK_H above it everywhere but
 * the rooms, the tunnels, the gate and a groove along the deep line, where it falls away in a steep carved wall and
 * the painted floor shows (with its footprints, fangs, locks and arrows). Warm earth above the deep line, dark basalt
 * below it, darker down the walls. One mesh. */
#define ROCK_H 0.2f
#define ROCK_STEP 0.09f
#define ROOM_R (0.6f * LY_GRID)
#define TUNNEL_R (0.27f * LY_GRID)

static float seg_dist(float px, float pz, t3_vec3 a, t3_vec3 b) {
  float dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
  float t = l2 > 0 ? ((px - a.x) * dx + (pz - a.z) * dz) / l2 : 0;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  float ex = a.x + dx * t - px, ez = a.z + dz * t - pz;
  return sqrtf(ex * ex + ez * ez);
}
/* how far a point lies outside the carved floor (< 0 inside) */
static float carve_sdf(float x, float z) {
  float d = fabsf(z - LY_DEEP_Z) - 0.16f; /* the deep line's groove */
  for (int r = 0; r < HW_ROOMS; r++) {
    t3_vec3 c = ly_room(r);
    float e = sqrtf((x - c.x) * (x - c.x) + (z - c.z) * (z - c.z)) - ROOM_R;
    d = e < d ? e : d;
  }
  t3_vec3 o = ly_room(HW_OUTSIDE);
  float e = sqrtf((x - o.x) * (x - o.x) + (z - o.z) * (z - o.z)) - 0.7f * LY_GRID;
  d = e < d ? e : d;
  for (int i = 0; i < HW_NEDGES; i++) {
    e = seg_dist(x, z, ly_room(HW_EDGE[i].a), ly_room(HW_EDGE[i].b)) - TUNNEL_R;
    d = e < d ? e : d;
  }
  return d;
}
static float hnoise(float x, float z) { /* a cheap value noise in 0..1 */
  int xi = (int)floorf(x), zi = (int)floorf(z);
  float fx = x - (float)xi, fz = z - (float)zi;
  #define HH(a, b) ((float)(((uint32_t)((a) * 374761393 + (b) * 668265263) ^ 0x5bd1e995u) * 1274126177u >> 8) / 16777216.0f)
  float a = HH(xi, zi), b = HH(xi + 1, zi), c = HH(xi, zi + 1), d = HH(xi + 1, zi + 1);
  #undef HH
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static float rock_height(float x, float z, float *wall) {
  float d = carve_sdf(x, z);
  float t = d <= 0 ? 0 : d >= 0.16f ? 1 : d / 0.16f;
  t = t * t * (3 - 2 * t);
  float bump = (hnoise(x * 1.7f, z * 1.7f) - 0.5f) * 0.05f + (hnoise(x * 5.0f, z * 5.0f) - 0.5f) * 0.02f;
  *wall = 1 - t;
  return d <= 0 ? 0.095f : 0.115f + (ROCK_H + bump) * t;
}
static void rock(cw_node parent) {
  float x0 = -LY_BOARD_W * 0.5f + 0.28f, x1 = LY_BOARD_W * 0.5f - 0.28f;
  float z0 = LY_BOARD_CZ - LY_BOARD_D * 0.5f + 0.28f, z1 = LY_BOARD_CZ + LY_BOARD_D * 0.5f - 0.28f;
  int nx = (int)((x1 - x0) / ROCK_STEP) + 1, nz = (int)((z1 - z0) / ROCK_STEP) + 1;
  float *P = malloc(sizeof(float) * 3 * (size_t)(nx * nz)), *N = malloc(sizeof(float) * 3 * (size_t)(nx * nz)), *C = malloc(sizeof(float) * 3 * (size_t)(nx * nz));
  float *H = malloc(sizeof(float) * (size_t)(nx * nz)), *Wl = malloc(sizeof(float) * (size_t)(nx * nz));
  uint32_t *I = malloc(sizeof(uint32_t) * 6 * (size_t)((nx - 1) * (nz - 1)));
  if (!P || !N || !C || !H || !Wl || !I) CW_FATAL("hoardwake: out of memory for the rock");
  for (int j = 0; j < nz; j++)
    for (int i = 0; i < nx; i++) {
      float x = x0 + (float)i * (x1 - x0) / (float)(nx - 1), z = z0 + (float)j * (z1 - z0) / (float)(nz - 1);
      int k = j * nx + i;
      H[k] = rock_height(x, z, &Wl[k]);
      P[k * 3] = x, P[k * 3 + 1] = H[k], P[k * 3 + 2] = z;
    }
  for (int j = 0; j < nz; j++)
    for (int i = 0; i < nx; i++) {
      int k = j * nx + i;
      float hl = H[j * nx + (i > 0 ? i - 1 : i)], hr = H[j * nx + (i < nx - 1 ? i + 1 : i)];
      float hd = H[(j > 0 ? j - 1 : j) * nx + i], hu = H[(j < nz - 1 ? j + 1 : j) * nx + i];
      float sx = (x1 - x0) / (float)(nx - 1) * 2, sz = (z1 - z0) / (float)(nz - 1) * 2;
      float gx = (hr - hl) / sx, gz = (hu - hd) / sz, l = sqrtf(gx * gx + 1 + gz * gz);
      N[k * 3] = -gx / l, N[k * 3 + 1] = 1 / l, N[k * 3 + 2] = -gz / l;
      /* colour: earth above the deep line, basalt below, cracks and grain from noise, darker down the walls */
      float x = P[k * 3], z = P[k * 3 + 2];
      float deep = (z - LY_DEEP_Z) * 1.4f; /* the depths lie toward -z (away from the players) */
      deep = deep > 0.5f ? 0 : deep < -0.5f ? 1 : 0.5f - deep;
      float n = hnoise(x * 0.9f, z * 0.9f), m = hnoise(x * 4.1f + 7, z * 4.1f), cr = fabsf(hnoise(x * 0.7f + 3, z * 0.7f + 5) - 0.5f);
      float r = 0.42f + 0.1f * n, g = 0.34f + 0.08f * n, bl = 0.26f + 0.06f * n; /* warm earth (sRGB-ish, made linear below) */
      float dr = 0.27f + 0.06f * n, dg = 0.2f + 0.04f * n, db = 0.21f + 0.04f * n; /* basalt with a red undertone, lit enough to read the rooms on it */
      r += (dr - r) * deep, g += (dg - g) * deep, bl += (db - bl) * deep;
      float k2 = (0.82f + 0.3f * m) * (cr < 0.02f ? 0.65f : 1.0f) * (1 - 0.45f * Wl[k] * (H[k] > 0.1f ? 1 : 0));
      /* the lip of a carved wall catches a little light */
      if (Wl[k] > 0.02f && Wl[k] < 0.35f) k2 *= 1.12f;
      C[k * 3] = powf(r * k2, 2.2f), C[k * 3 + 1] = powf(g * k2, 2.2f), C[k * 3 + 2] = powf(bl * k2, 2.2f);
    }
  int ni = 0;
  for (int j = 0; j < nz - 1; j++)
    for (int i = 0; i < nx - 1; i++) {
      uint32_t a = (uint32_t)(j * nx + i), b = a + 1, c = a + (uint32_t)nx, d = c + 1;
      /* a cell wholly under the floor is never seen: leave it out */
      if (H[a] < 0.1f && H[b] < 0.1f && H[c] < 0.1f && H[d] < 0.1f) continue;
      I[ni++] = a, I[ni++] = c, I[ni++] = b, I[ni++] = b, I[ni++] = c, I[ni++] = d;
    }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, P, nx * nz, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, N, nx * nz, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, C, nx * nz, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, I, ni, 1));
  free(P), free(N), free(C), free(H), free(Wl), free(I);
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->roughness = 0.92f, m->metalness = 0, m->vertex_colors = true;
  hb_mesh_node(parent, "Rock", g, m, true, true);
  t3_release(g), t3_release(m);
}

/* dressed stones round each room's rim, leaving the tunnels' mouths open: three shapes, merged into one mesh with a
 * shade each */
static void rims(cw_node parent) {
  load_models();
  int cap = 0;
  for (int k = 0; k < 3; k++) cap += MD.part[HB_RIM0 + k][HB_BASE]->attributes[T3_ATTR_POSITION]->count;
  int stones = HW_ROOMS * 24, vmax = stones * (cap / 3 + 1) * 3 + 64, imax = stones * 600;
  float *P = malloc(sizeof(float) * 3 * (size_t)vmax), *N = malloc(sizeof(float) * 3 * (size_t)vmax), *C = malloc(sizeof(float) * 3 * (size_t)vmax);
  uint32_t *I = malloc(sizeof(uint32_t) * (size_t)imax);
  if (!P || !N || !C || !I) CW_FATAL("hoardwake: out of memory for the rims");
  int nv = 0, ni = 0;
  uint32_t seed = 12345;
  for (int r = 0; r < HW_ROOMS; r++) {
    t3_vec3 c = ly_room(r);
    float R = ROOM_R + 0.1f;
    /* the angles the tunnels leave at */
    float open[8];
    int no = 0;
    for (int i = 0; i < HW_NEDGES && no < 8; i++) {
      int o = HW_EDGE[i].a == r ? HW_EDGE[i].b : HW_EDGE[i].b == r ? HW_EDGE[i].a : -1;
      if (o < 0) continue;
      t3_vec3 q = ly_room(o);
      open[no++] = atan2f(q.z - c.z, q.x - c.x);
    }
    float half = asinf(TUNNEL_R / R) + 0.16f;
    int n = 22;
    for (int s = 0; s < n; s++) {
      float a = 6.2832f * ((float)s + 0.5f) / (float)n;
      bool gap = false;
      for (int k = 0; k < no; k++) {
        float d = fabsf(remainderf(a - open[k], 6.2832f));
        gap |= d < half;
      }
      if (gap) continue;
      seed = seed * 1664525u + 1013904223u;
      int shape = (int)(seed >> 28) % 3;
      t3_geometry *gg = MD.part[HB_RIM0 + shape][HB_BASE];
      float shade = 0.78f + 0.3f * (float)((seed >> 12) & 255) / 255.0f;
      float tint_r = HW_ROOM[r].deep ? 0.62f : 1.0f, tint_g = HW_ROOM[r].deep ? 0.56f : 0.95f, tint_b = HW_ROOM[r].deep ? 0.6f : 0.88f;
      float ca = cosf(a), sa = sinf(a), yaw = a + 1.5708f; /* each stone lies along the rim */
      float cy = cosf(yaw), sy = sinf(yaw);
      float bx = c.x + ca * R, bz = c.z + sa * R, by = 0.115f + ROCK_H * 0.85f;
      t3_attribute *pa = gg->attributes[T3_ATTR_POSITION], *na = gg->attributes[T3_ATTR_NORMAL], *col = gg->attributes[T3_ATTR_COLOR];
      int cnt = pa->count, idx = gg->index ? gg->index->count : cnt;
      if (nv + cnt > vmax || ni + idx > imax) CW_FATAL("hoardwake: the rim stones outgrew their buffers");
      const float *pp = pa->array, *pn = na->array;
      for (int v = 0; v < cnt; v++) {
        float x = pp[v * 3], y = pp[v * 3 + 1], z = pp[v * 3 + 2];
        /* turn about y: x along the rim */
        P[(nv + v) * 3] = bx + x * cy - z * sy, P[(nv + v) * 3 + 1] = by + y, P[(nv + v) * 3 + 2] = bz + x * sy + z * cy;
        float ax = pn[v * 3], ay = pn[v * 3 + 1], az = pn[v * 3 + 2];
        N[(nv + v) * 3] = ax * cy - az * sy, N[(nv + v) * 3 + 1] = ay, N[(nv + v) * 3 + 2] = ax * sy + az * cy;
        float cr, cg, cb;
        if (col->type == T3_FLOAT32) {
          const float *cf = col->array;
          cr = cf[v * col->item_size], cg = cf[v * col->item_size + 1], cb = cf[v * col->item_size + 2];
        } else if (col->type == T3_UINT16) {
          const uint16_t *cu = col->array;
          cr = cu[v * col->item_size] / 65535.0f, cg = cu[v * col->item_size + 1] / 65535.0f, cb = cu[v * col->item_size + 2] / 65535.0f;
        } else CW_FATAL("hoardwake: rim stone colours of an unknown type");
        C[(nv + v) * 3] = cr * shade * tint_r, C[(nv + v) * 3 + 1] = cg * shade * tint_g, C[(nv + v) * 3 + 2] = cb * shade * tint_b;
      }
      for (int v = 0; v < idx; v++) {
        uint32_t iv = gg->index ? (gg->index->type == T3_UINT16 ? ((const uint16_t *)gg->index->array)[v] : ((const uint32_t *)gg->index->array)[v]) : (uint32_t)v;
        I[ni++] = (uint32_t)nv + iv;
      }
      nv += cnt;
    }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, P, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, N, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, C, nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, I, ni, 1));
  free(P), free(N), free(C), free(I);
  hb_mesh_node(parent, "RimStones", g, MD.mat[HB_BASE], true, true);
  t3_release(g);
}

/* the deep line: a thin strip of embers in its groove, glowing low and steady */
static void deep_line(cw_node parent) {
  t3_geometry *g = t3_plane_geometry_new(LY_BOARD_W - 0.6f, 0.09f, 1, 1);
  t3_material *m = t3_mesh_basic_material_new(0xff7a30);
  cw_node n = hb_mesh_node(parent, "DeepLine", g, m, false, false);
  cw_node3d_set_rotation(n, v3(-1.5708f, 0, 0));
  at(n, 0, 0.12f, LY_DEEP_Z);
  t3_release(g), t3_release(m);
}

/* where a tunnel's mark sits (the board picture's order: boots, fangs, then the lock), in world units */
static t3_vec3 mark_at(const hw_edge *e, int i) {
  t3_vec3 a = ly_room(e->a), b = ly_room(e->b);
  int n = e->boots + e->fangs + (e->locked ? 1 : 0);
  float dx = b.x - a.x, dz = b.z - a.z, l = sqrtf(dx * dx + dz * dz);
  float t = (-(float)(n - 1) * 0.5f + (float)i) * 0.36f * LY_GRID / l;
  return v3((a.x + b.x) * 0.5f + dx * t, 0.12f, (a.z + b.z) * 0.5f + dz * t);
}

/* the treasure on its pedestal: where it rests (view.c brings it back there) */
static int art_model(int value);
static float model_low(int model) { /* the model's lowest point in its own units */
  load_models();
  float lo = 1e9f;
  for (int s = 0; s < HB_SLOTS; s++) {
    t3_geometry *g = MD.part[model][s];
    if (!g) continue;
    if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
    lo = g->bounding_box.min.y < lo ? g->bounding_box.min.y : lo;
  }
  return lo;
}
float hb_pedestal_top(void) { return 0.115f + 0.48f * LY_PROP_S * 0.75f; }
t3_vec3 hb_treasure_rest(int r) {
  t3_vec3 c = ly_room(r);
  /* its lowest point on the pedestal's top */
  float y = hb_pedestal_top() - model_low(art_model(HW_ROOM[r].value)) * hb_treasure_scale(r);
  return v3(c.x + 0.42f * LY_PROP_S, y, c.z - 0.34f * LY_PROP_S);
}
float hb_treasure_scale(int r) { return (1.9f + (float)HW_ROOM[r].value / 40.0f) * LY_PROP_S; }
static int art_model(int value) {
  return value <= 5 ? HB_ART5 : value <= 7 ? HB_ART7 : value <= 10 ? HB_ART10 : value <= 15 ? HB_ART15 : value <= 20 ? HB_ART20 : value <= 25 ? HB_ART25 : HB_ART30;
}

/* the crystal caves' glow: each cave's own material, its light swelling and settling slowly (view.c) */
static t3_material *CRYSTAL_MAT[HW_ROOMS], *CRYSTAL_HALO[HW_ROOMS];
void hb_crystal_glow(float time) {
  for (int r = 0; r < HW_ROOMS; r++) {
    if (!CRYSTAL_MAT[r]) continue;
    /* a breath every 5.5 s, out of step from cave to cave: 0.82..1.0 of the light, the halo 0.18..0.28 */
    float k = 0.5f + 0.5f * sinf(time * 1.1424f + (float)r * 1.7f);
    float v = 0.82f + 0.18f * k;
    CRYSTAL_MAT[r]->color = (t3_color){ v, v, v };
    CRYSTAL_HALO[r]->opacity = 0.18f + 0.1f * k;
  }
}

static void dragon(hb_board *b, cw_node parent) {
  load_models();
  cw_node g = hb_group(parent, "Dragon");
  b->dragon = g;
  b->dragon_at = v3(0.4f, 0.0f, -11.25f); /* its tail's tip just short of the board's far edge */
  at(g, b->dragon_at.x, HB_TABLE_Y, b->dragon_at.z);
  cw_node3d_set_scale(g, v3(1.05f, 1.05f, 1.05f));
  reg(b, hb_model(g, "Hoard", HB_HOARD, NULL, true), HB_HOARD, HB_TABLE_Y);
  b->dragon_body = hb_model(g, "Body", HB_DRAGON_BODY, NULL, true);
  b->dragon_wings = hb_model(g, "Wings", HB_DRAGON_WINGS, NULL, true);
  t3_material *mats[HB_SLOTS] = { 0 };
  b->eye_mat = mats[HB_GLOW] = slot_material(HB_GLOW, 0xffffff);
  b->dragon_head = hb_model(g, "Head", HB_DRAGON_HEAD, mats, true);
  at(b->dragon_head, HB_HEAD_PIVOT_X, HB_HEAD_PIVOT_Y, HB_HEAD_PIVOT_Z);
}


static void bag_and_tray(hb_board *b, cw_node parent) {
  /* the bag: a drawstring sack of dark cloth */
  t3_vec2 prof[] = { { 0.0f, 0.0f }, { 0.55f, 0.02f }, { 0.85f, 0.25f }, { 0.95f, 0.6f }, { 0.85f, 0.95f }, { 0.5f, 1.2f }, { 0.28f, 1.3f }, { 0.36f, 1.5f }, { 0.3f, 1.56f } };
  t3_geometry *sack = t3_lathe_geometry_new(prof, 9, 28, 0, 6.2832f);
  t3_material *cloth = matte(0x3a2a40, 0.95f), *cord = matte(0xc8a060, 0.8f);
  b->bag_at = v3(9.6f, HB_TABLE_Y, -10.2f);
  b->bag = hb_group(parent, "Bag");
  at(b->bag, b->bag_at.x, HB_TABLE_Y, b->bag_at.z);
  hb_mesh_node(b->bag, "Sack", sack, cloth, true, true);
  t3_geometry *ring = t3_torus_geometry_new(0.3f, 0.04f, 8, 20, 6.2832f);
  cw_node r = at(hb_mesh_node(b->bag, "Cord", ring, cord, true, false), 0, 1.32f, 0);
  cw_node3d_set_rotation(r, v3(1.5708f, 0, 0));
  t3_release(sack), t3_release(ring), t3_release(cloth), t3_release(cord);
  /* the noise tray: a shallow wooden tray the cubes are thrown into */
  t3_material *wood = matte(0x5a3a22, 0.75f), *felt = matte(0x2a3a2a, 0.95f);
  b->tray_at = v3(-9.0f, 0.12f + HB_TABLE_Y, -10.0f); /* (its floor on the table) */
  t3_geometry *floor = t3_box_geometry_new(4.2f, 0.1f, 1.9f, 1, 1, 1), *side = t3_box_geometry_new(4.4f, 0.26f, 0.12f, 1, 1, 1), *end = t3_box_geometry_new(0.12f, 0.26f, 1.9f, 1, 1, 1);
  at(hb_mesh_node(parent, "TrayFloor", floor, felt, false, true), b->tray_at.x, 0.05f + HB_TABLE_Y, b->tray_at.z);
  at(hb_mesh_node(parent, "TraySide", side, wood, true, true), b->tray_at.x, 0.13f + HB_TABLE_Y, b->tray_at.z - 1.0f);
  at(hb_mesh_node(parent, "TraySide", side, wood, true, true), b->tray_at.x, 0.13f + HB_TABLE_Y, b->tray_at.z + 1.0f);
  at(hb_mesh_node(parent, "TrayEnd", end, wood, true, true), b->tray_at.x - 2.15f, 0.13f + HB_TABLE_Y, b->tray_at.z);
  at(hb_mesh_node(parent, "TrayEnd", end, wood, true, true), b->tray_at.x + 2.15f, 0.13f + HB_TABLE_Y, b->tray_at.z);
  b->spent_at = v3(6.2f, 0.1f + HB_TABLE_Y, -9.9f);
  t3_release(floor), t3_release(side), t3_release(end), t3_release(wood), t3_release(felt);
}

void hb_build(hb_board *b, cw_node parent) {
  memset(b, 0, sizeof *b);
  b->root = hb_group(parent, "Board");
  /* the table */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = matte(0xffffff, 0.72f);
  t3_material_set_map(wood, tt);
  wood->color = (t3_color){ 1.6f, 1.55f, 1.5f }; /* the dark wood map lifted: the table reads lit around the board (the scene check, tests/contrast.mjs) */
  t3_geometry *tg = t3_plane_geometry_new(140, 110, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 12;
  }
  cw_node table = hb_mesh_node(b->root, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  at(table, 0, HB_TABLE_Y, -10);
  t3_release(tg), t3_release(wood);
  /* the board: a dark slab and the warren picture on top */
  t3_material *slab = matte(0x2a221c, 0.8f);
  t3_geometry *sg = t3_box_geometry_new(LY_BOARD_W + 0.3f, 0.32f, LY_BOARD_D + 0.3f, 1, 1, 1);
  at(hb_mesh_node(b->root, "Slab", sg, slab, true, true), 0, -0.05f, LY_BOARD_CZ);
  t3_material *paint = matte(0xffffff, 0.85f);
  t3_material_set_map(paint, texture("textures/board.png"));
  t3_geometry *pg = t3_plane_geometry_new(LY_BOARD_W, LY_BOARD_D, 1, 1);
  cw_node top = hb_mesh_node(b->root, "Warren", pg, paint, false, true);
  cw_node3d_set_rotation(top, v3(-1.5708f, 0, 0));
  at(top, 0, 0.115f, LY_BOARD_CZ);
  t3_release(sg), t3_release(slab), t3_release(pg), t3_release(paint);
  /* the warren cut into the rock, the deep line's embers, stones round the rooms */
  rock(b->root);
  rims(b->root);
  deep_line(b->root);
  /* props by room */
  for (int r = 0; r < HW_ROOMS; r++) {
    t3_vec3 c = ly_room(r);
    t3_vec3 o = v3(c.x + 0.42f * LY_PROP_S, HB_FLOOR_Y, c.z - 0.34f * LY_PROP_S); /* the room's far right */
    char nm[24];
    switch (HW_ROOM[r].kind) {
    case RM_CRYSTAL: {
      t3_material *mats[HB_SLOTS] = { 0 };
      mats[HB_GLOW] = CRYSTAL_MAT[r] = slot_material(HB_GLOW, 0xffffff);
      cw_node n = hb_model(b->root, "Crystals", HB_CRYSTALS, mats, true);
      at(n, o.x - 0.1f, o.y, o.z + 0.1f);
      cw_node3d_set_scale(n, v3(1.5f, 1.5f, 1.5f));
      reg(b, n, HB_CRYSTALS, HB_FLOOR_Y);
      cw_node3d_set_rotation(n, v3(0, (float)r, 0));
      /* a soft pool of light on the floor round the cluster */
      t3_geometry *hg = t3_circle_geometry_new(0.8f, 32);
      t3_material *hm = CRYSTAL_HALO[r] = t3_mesh_basic_material_new(0x4ac8f0);
      hm->transparent = true, hm->opacity = 0.2f, hm->depth_write = false, hm->blending = 2;
      cw_node h = hb_mesh_node(b->root, "CrystalLight", hg, hm, false, false);
      cw_node3d_set_rotation(h, v3(-1.5708f, 0, 0));
      at(h, c.x, 0.125f, c.z);
      t3_release(hg);
      break;
    }
    case RM_SHOP: {
      cw_node n = hb_model(b->root, "Shop", HB_SHOP, NULL, true);
      at(n, o.x - 0.05f, o.y, o.z + 0.05f);
      cw_node3d_set_scale(n, v3(1.25f, 1.25f, 1.25f));
      cw_node3d_set_rotation(n, v3(0, -0.35f, 0));
      reg(b, n, HB_SHOP, HB_FLOOR_Y);
      break;
    }
    case RM_TREASURE: {
      cw_node n = hb_model(b->root, "Pedestal", HB_PEDESTAL, NULL, true);
      at(n, o.x, o.y, o.z);
      cw_node3d_set_scale(n, v3(LY_PROP_S * 0.75f, LY_PROP_S * 0.75f, LY_PROP_S * 0.75f));
      reg(b, n, HB_PEDESTAL, HB_FLOOR_Y);
      uint32_t rgb = hb_gem_rgb(HW_ROOM[r].value);
      t3_material *mats[HB_SLOTS] = { 0 };
      mats[HB_GEM] = slot_material(HB_GEM, rgb);
      snprintf(nm, sizeof nm, "Treasure%d", r);
      b->treasure[r] = hb_model(b->root, nm, art_model(HW_ROOM[r].value), mats, true);
      t3_release(mats[HB_GEM]);
      float s = hb_treasure_scale(r);
      cw_node3d_set_scale(b->treasure[r], v3(s, s, s));
      cw_node3d_set_position(b->treasure[r], hb_treasure_rest(r));
      b->treasure_model[r] = art_model(HW_ROOM[r].value);
      break;
    }
    case RM_MINOR: case RM_MAJOR: {
      bool major = HW_ROOM[r].kind == RM_MAJOR;
      b->cache[r] = hb_model(b->root, major ? "ChestBig" : "Chest", major ? HB_CHEST_BIG : HB_CHEST, NULL, true);
      at(b->cache[r], o.x, o.y, o.z);
      cw_node3d_set_scale(b->cache[r], v3(LY_PROP_S, LY_PROP_S, LY_PROP_S));
      cw_node3d_set_rotation(b->cache[r], v3(0, 0.3f, 0));
      reg(b, b->cache[r], major ? HB_CHEST_BIG : HB_CHEST, HB_FLOOR_Y);
      break;
    }
    default: break;
    }
  }
  /* a padlock on each locked tunnel, over its painted lock */
  for (int i = 0; i < HW_NEDGES; i++) {
    const hw_edge *e = &HW_EDGE[i];
    if (!e->locked) continue;
    cw_node n = hb_model(b->root, "Padlock", HB_PADLOCK, NULL, true);
    t3_vec3 p = mark_at(e, e->boots + e->fangs);
    at(n, p.x, HB_FLOOR_Y, p.z);
    cw_node3d_set_scale(n, v3(1.5f, 1.5f, 1.5f));
    reg(b, n, HB_PADLOCK, HB_FLOOR_Y);
  }
  /* the gate out of the warren */
  {
    t3_vec3 c = ly_room(HW_OUTSIDE);
    cw_node n = hb_model(b->root, "Gate", HB_GATE, NULL, true);
    at(n, c.x + 0.55f, HB_FLOOR_Y, c.z - 0.55f);
    cw_node3d_set_rotation(n, v3(0, 0.75f, 0));
    reg(b, n, HB_GATE, HB_FLOOR_Y);
  }
  dragon(b, b->root);
  bag_and_tray(b, b->root);
}
