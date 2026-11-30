/* Sunpeak Trail: the map meshes. See meshes.h. */
#include "meshes.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/render3d.h"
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

/* ── the pieces of scenery (made once) ───────────────────────────────── */

static struct {
  t3_geometry *column, *trunk, *canopy, *cone4, *box, *rock, *cone6, *sphere, *octa, *disk;
  t3_material *ground, *water, *glow;
  bool made;
} P;

static void make_prims(void) {
  if (P.made) return;
  P.column = t3_cylinder_geometry_new(0.965f, 0.965f, 1.0f, 6, 1, false);
  P.trunk = t3_cylinder_geometry_new(0.035f, 0.055f, 1.0f, 5, 1, true);
  P.canopy = t3_icosahedron_geometry_new(1.0f, 0);
  P.cone4 = t3_cone_geometry_new(1.0f, 1.0f, 4, 1, false);
  P.box = t3_box_geometry_new(1, 1, 1, 1, 1, 1);
  P.rock = t3_dodecahedron_geometry_new(1.0f, 0);
  P.cone6 = t3_cone_geometry_new(1.0f, 1.0f, 7, 1, false);
  P.sphere = t3_sphere_geometry_new(1.0f, 16, 10);
  P.octa = t3_octahedron_geometry_new(1.0f, 0);
  P.disk = t3_cylinder_geometry_new(1.0f, 1.0f, 1.0f, 24, 1, false);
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
  case SP_MOUNTAIN: return 0x6e6a66;
  case SP_CAVE: return 0x5a5650;
  case SP_GOAL: return 0xe0b850;
  default: return 0x808080;
  }
}

static void tree(mb *b, float x, float y, float z, float s, uint32_t seed, int need) {
  float h = (0.32f + 0.22f * hf(seed, 1)) * s;
  t3_mat4 m = sp_xf(x, y + h * 0.5f, z, 0, 1.0f * s, h, 1.0f * s);
  mb_add(b, P.trunk, &m, 0x6a4a2e, 0x5a3e26);
  static const uint32_t G[5] = { 0x3f8a2e, 0x2f7a2a, 0x4f9a36, 0x2a6a2a, 0x5aa040 };
  uint32_t c = G[sp_hash_u32(seed, 2) % 5];
  if (need >= 3) c = tint(c, 0.8f);
  int blobs = 2 + (int)(sp_hash_u32(seed, 3) % 2);
  for (int i = 0; i < blobs; i++) {
    float r = (0.16f + 0.08f * hf(seed, 10 + i)) * s;
    float ox = (hf(seed, 20 + i) - 0.5f) * 0.14f * s, oz = (hf(seed, 30 + i) - 0.5f) * 0.14f * s;
    t3_mat4 cm = sp_xf(x + ox, y + h + r * 0.55f + (float)i * 0.07f * s, z + oz, hf(seed, 40 + i) * 6.28f, r, r * 0.85f, r);
    mb_add(b, P.canopy, &cm, tint(c, 0.9f + 0.25f * hf(seed, 50 + i)), tint(c, 0.75f));
  }
}

static void hut(mb *b, float x, float y, float z, float yaw, uint32_t seed) {
  static const uint32_t WALL[3] = { 0xe8dcc0, 0xd8c8a0, 0xc8b088 }, ROOF[3] = { 0xb0603a, 0x8a6a3a, 0xa04a30 };
  uint32_t w = WALL[sp_hash_u32(seed, 1) % 3], r = ROOF[sp_hash_u32(seed, 2) % 3];
  t3_mat4 m = sp_xf(x, y + 0.11f, z, yaw, 0.3f, 0.22f, 0.26f);
  mb_add(b, P.box, &m, w, tint(w, 0.85f));
  t3_mat4 rm = sp_xf(x, y + 0.22f + 0.11f, z, yaw + 0.785f, 0.26f, 0.22f, 0.26f);
  mb_add(b, P.cone4, &rm, r, tint(r, 0.8f));
  t3_mat4 dm = sp_xf(x + 0.151f * sinf(yaw), y + 0.07f, z + 0.151f * cosf(yaw), yaw, 0.07f, 0.12f, 0.01f);
  mb_add(b, P.box, &dm, 0x3a2a1a, 0x3a2a1a);
}

static void rock(mb *b, float x, float y, float z, float s, uint32_t seed, uint32_t col) {
  t3_mat4 m = sp_xf(x, y + s * 0.35f, z, hf(seed, 1) * 6.28f, s * (0.9f + 0.3f * hf(seed, 2)), s * (0.6f + 0.3f * hf(seed, 3)), s);
  mb_add(b, P.rock, &m, tint(col, 1.08f), tint(col, 0.82f));
}

/* a spot inside the hex (radius r of the inner circle), from a seed */
static void spot(uint32_t seed, int i, float r, float *dx, float *dz) {
  float a = hf(seed, 100 + i) * 6.2832f, d = sqrtf(hf(seed, 200 + i)) * r;
  *dx = cosf(a) * d, *dz = sinf(a) * d;
}

static void dress_hex(mb *props, mb *glow, mb *ground, const sp_map *m, int h) {
  const sp_hex *e = &m->hex[h];
  float x = e->x, z = e->z, y = ly_top(e->kind);
  uint32_t seed = sp_hash_u32((uint32_t)h * 31u + 7u, (uint32_t)(e->q * 1000 + e->r));
  switch (e->kind) {
  case SP_JUNGLE: {
    int trees = e->start != SP_NO ? 2 : 2 + 2 * e->need;
    for (int i = 0; i < trees; i++) {
      float dx, dz;
      spot(seed, i, 0.62f, &dx, &dz);
      tree(props, x + dx, y, z + dz, 0.9f + 0.4f * hf(seed, 300 + i) + 0.12f * (float)e->need, seed + (uint32_t)i * 17u, e->need);
    }
    for (int i = 0; i < 3; i++) { /* ferns on the ground */
      float dx, dz;
      spot(seed, 40 + i, 0.7f, &dx, &dz);
      t3_mat4 f = sp_xf(x + dx, y + 0.02f, z + dz, hf(seed, 500 + i) * 6.28f, 0.12f, 0.05f, 0.12f);
      mb_add(props, P.canopy, &f, 0x6aa848, 0x4a8838);
    }
    if (e->start != SP_NO) mb_hex_ring(props, x, y + 0.012f, z, 0.64f, 0.72f, 0x8a7a5a);
    break;
  }
  case SP_WATER:
    for (int i = 0; i < 2 * (e->need - 1) + (e->need == 1 ? 1 : 0); i++) {
      float dx, dz;
      spot(seed, i, 0.6f, &dx, &dz);
      if (e->need == 1) { /* lily pads on calm water */
        t3_mat4 lp = sp_xf(x + dx, y + 0.01f, z + dz, 0, 0.13f, 0.01f, 0.13f);
        mb_add(props, P.disk, &lp, 0x5a9a3a, 0x4a8a2e);
      } else { /* rapids: foam over stones */
        rock(props, x + dx, y - 0.06f, z + dz, 0.09f + 0.04f * hf(seed, 9 + i), seed + (uint32_t)i, 0xe8f0f4);
      }
    }
    break;
  case SP_VILLAGE:
    for (int i = 0; i < e->need; i++) {
      float dx, dz;
      spot(seed, i * 3, 0.45f, &dx, &dz);
      if (e->need == 1) dx = dz = 0;
      hut(props, x + dx, y, z + dz, hf(seed, 600 + i) * 6.28f, seed + (uint32_t)i);
    }
    {
      float dx, dz;
      spot(seed, 9, 0.6f, &dx, &dz);
      tree(props, x + dx, y, z + dz, 0.8f, seed + 99u, 1);
    }
    break;
  case SP_RUBBLE:
    for (int i = 0; i < 2 + 2 * e->need; i++) {
      float dx, dz;
      spot(seed, i, 0.6f, &dx, &dz);
      rock(props, x + dx, y, z + dz, 0.1f + 0.08f * hf(seed, 700 + i) + 0.03f * (float)e->need, seed + (uint32_t)i, 0x8a8078);
    }
    break;
  case SP_CAMP:
    for (int i = 0; i < e->need; i++) {
      float dx, dz;
      spot(seed, i * 5, 0.45f, &dx, &dz);
      t3_mat4 tm = sp_xf(x + dx, y + 0.15f, z + dz, hf(seed, 800 + i) * 6.28f, 0.24f, 0.3f, 0.24f);
      mb_add(props, P.cone4, &tm, 0xd8c8a0, 0xb8a880);
    }
    {
      t3_mat4 st = sp_xf(x + 0.18f, y + 0.02f, z - 0.2f, 0, 0.16f, 0.04f, 0.16f);
      mb_add(props, P.disk, &st, 0x4a4440, 0x4a4440);
      t3_mat4 fl = sp_xf(x + 0.18f, y + 0.1f, z - 0.2f, 0.4f, 0.07f, 0.12f, 0.07f);
      mb_add(glow, P.octa, &fl, 0xffa040, 0xff7a20);
    }
    break;
  case SP_MOUNTAIN: {
    float hgt = 1.1f + 0.7f * hf(seed, 1);
    t3_mat4 pm = sp_xf(x, y + hgt * 0.5f, z, hf(seed, 2) * 6.28f, 0.82f, hgt, 0.82f);
    mb_add(props, P.cone6, &pm, 0x8a8480, 0x6a6460);
    t3_mat4 sm = sp_xf(x, y + hgt * 0.86f, z, hf(seed, 2) * 6.28f, 0.82f * 0.3f, hgt * 0.28f, 0.82f * 0.3f);
    mb_add(props, P.cone6, &sm, 0xf4f4f0, 0xe0e2e4);
    float dx, dz;
    spot(seed, 3, 0.4f, &dx, &dz);
    t3_mat4 qm = sp_xf(x + dx, y + 0.3f, z + dz, 0, 0.45f, 0.6f, 0.45f);
    mb_add(props, P.cone6, &qm, 0x7a7470, 0x5e5854);
    break;
  }
  case SP_CAVE: {
    t3_mat4 mm = sp_xf(x, y + 0.2f, z, hf(seed, 1) * 6.28f, 0.78f, 0.6f, 0.72f);
    mb_add(props, P.rock, &mm, 0x6a645e, 0x56504a);
    t3_mat4 mo = sp_xf(x, y + 0.2f, z + 0.56f, 0, 0.34f, 0.3f, 0.12f);
    mb_add(props, P.box, &mo, 0x141210, 0x141210);
    break;
  }
  case SP_GOAL: {
    for (int k = 0; k < 3; k++) {
      float s = 0.8f - 0.2f * (float)k;
      t3_mat4 bm = sp_xf(x, y + 0.07f + 0.14f * (float)k, z, 0.5236f, s, 0.14f, s);
      mb_add(props, P.box, &bm, tint(0xe8c060, 1.0f - 0.05f * (float)k), 0xb08a3a);
    }
    t3_mat4 sun = sp_xf(x, y + 0.56f, z, 0, 0.14f, 0.14f, 0.14f);
    mb_add(glow, P.sphere, &sun, 0xffd870, 0xffd870);
    break;
  }
  default: break;
  }
  (void)ground;
}

static void barrier_mesh(mb *b, const sp_map *m, int bi) {
  int kind = m->block[bi].kind;
  for (int i = 0; i < m->nhex; i++)
    for (int k = 0; k < 6; k++) {
      int j = m->hex[i].nb[k];
      if (j == SP_NO || j < i || !sp_step_crosses(m, i, j, bi)) continue;
      int ki = m->hex[i].kind, kj = m->hex[j].kind;
      if (ki == SP_MOUNTAIN || ki == SP_CAVE || kj == SP_MOUNTAIN || kj == SP_CAVE) continue;
      float mx = (m->hex[i].x + m->hex[j].x) * 0.5f, mz = (m->hex[i].z + m->hex[j].z) * 0.5f;
      float my = fmaxf(ly_top(ki), ly_top(kj));
      float dx = m->hex[j].x - m->hex[i].x, dz = m->hex[j].z - m->hex[i].z;
      float yaw = atan2f(dx, dz) + 1.5708f; /* along the shared edge */
      uint32_t seed = sp_hash_u32((uint32_t)i, (uint32_t)j);
      switch (kind) {
      case SP_JUNGLE: { /* a fallen trunk, leaves on it */
        t3_quat q = t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw), t3_quat_from_axis_angle((t3_vec3){ 0, 0, 1 }, 1.5708f));
        t3_mat4 lm = xf_rot(mx, my + 0.1f, mz, q, 1.9f, 0.95f, 1.9f);
        mb_add(b, P.trunk, &lm, 0x7a5232, 0x6a4628);
        for (int l = 0; l < 3; l++) {
          float o = ((float)l - 1.0f) * 0.3f;
          t3_mat4 cm = sp_xf(mx + sinf(yaw) * o, my + 0.2f, mz + cosf(yaw) * o, hf(seed, (uint32_t)l) * 6.0f, 0.11f, 0.08f, 0.11f);
          mb_add(b, P.canopy, &cm, 0x4a9a36, 0x3a7a2a);
        }
        break;
      }
      case SP_WATER: /* a rope bridge's posts and a line of floats */
        for (int l = 0; l < 2; l++) {
          float o = l ? 0.42f : -0.42f;
          t3_mat4 pm = sp_xf(mx + sinf(yaw) * o, my + 0.22f, mz + cosf(yaw) * o, 0, 0.06f, 0.5f, 0.06f);
          mb_add(b, P.box, &pm, 0x7a5a3a, 0x6a4a2e);
        }
        {
          t3_mat4 rm = sp_xf(mx, my + 0.36f, mz, yaw, 0.86f, 0.025f, 0.025f);
          mb_add(b, P.box, &rm, 0xd8c8a0, 0xc8b890);
          for (int l = 0; l < 3; l++) {
            float o = ((float)l - 1.0f) * 0.28f;
            t3_mat4 fm = sp_xf(mx + sinf(yaw) * o, my + 0.03f, mz + cosf(yaw) * o, 0, 0.07f, 0.05f, 0.07f);
            mb_add(b, P.sphere, &fm, 0xd85a3a, 0xb84a2e);
          }
        }
        break;
      case SP_VILLAGE: /* a toll gate with a gold sign */
        for (int l = 0; l < 2; l++) {
          float o = l ? 0.4f : -0.4f;
          t3_mat4 pm = sp_xf(mx + sinf(yaw) * o, my + 0.2f, mz + cosf(yaw) * o, 0, 0.07f, 0.4f, 0.07f);
          mb_add(b, P.box, &pm, 0x8a6a42, 0x7a5a36);
        }
        {
          t3_mat4 bm = sp_xf(mx, my + 0.34f, mz, yaw, 0.84f, 0.06f, 0.05f);
          mb_add(b, P.box, &bm, 0xa07a4a, 0x8a6a3e);
          t3_quat q = t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw), t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, 1.5708f));
          t3_mat4 cm = xf_rot(mx, my + 0.48f, mz, q, 0.11f, 0.03f, 0.11f);
          mb_add(b, P.disk, &cm, 0xf0c840, 0xd8a830);
        }
        break;
      default: /* a rockfall */
        for (int l = 0; l < 4; l++) {
          float o = ((float)l - 1.5f) * 0.24f;
          rock(b, mx + sinf(yaw) * o, my, mz + cosf(yaw) * o, 0.13f + 0.05f * hf(seed, (uint32_t)l), seed + (uint32_t)l, 0x8a7e72);
        }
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

static sp_terrain *g_stats;
static void attach(cw_node parent, cw_node *out, const char *name, mb *b, t3_material *mat, bool cast) {
  if (!b->n) return;
  g_stats->tris += b->n / 3, g_stats->draws++;
  t3_geometry *g = mb_geometry(b);
  *out = sp_mesh_node(parent, name, g, mat, cast, true);
  t3_release(g);
}

void sp_terrain_build(sp_terrain *t, cw_node parent, int map) {
  make_prims();
  sp_terrain_free(t);
  g_stats = t;
  const sp_map *m = sp_map_get(map);
  mb ground = { 0 }, water = { 0 }, props = { 0 }, glow = { 0 };
  for (int h = 0; h < m->nhex; h++) {
    const sp_hex *e = &m->hex[h];
    float top = ly_top(e->kind), base = -0.12f;
    uint32_t seed = sp_hash_u32((uint32_t)h, 991u);
    uint32_t c = tint(top_colour(e->kind, e->need), 0.94f + 0.12f * hf(seed, 1));
    t3_mat4 cm = sp_xf(e->x, (top + base) * 0.5f, e->z, 0, 1, top - base, 1);
    if (e->kind == SP_WATER) mb_add(&water, P.column, &cm, c, tint(c, 0.6f));
    else mb_add(&ground, P.column, &cm, c, e->kind == SP_GOAL ? 0x9a7a3a : 0x5a4632);
    dress_hex(&props, &glow, &ground, m, h);
  }
  attach(parent, &t->ground, "Hexes", &ground, P.ground, false);
  attach(parent, &t->water, "Water", &water, P.water, false);
  attach(parent, &t->props, "Scenery", &props, P.ground, true);
  attach(parent, &t->glow, "Glow", &glow, P.glow, false);
  mb_free(&ground), mb_free(&water), mb_free(&props), mb_free(&glow);
  for (int b = 0; b < m->nblocks; b++) {
    mb bm = { 0 };
    barrier_mesh(&bm, m, b);
    attach(parent, &t->barrier[b], "Barrier", &bm, P.ground, true);
    mb_free(&bm);
  }
  for (int c = 0; c < m->ncaves; c++) { /* the finds: crystals glowing at the cave mouth */
    const sp_hex *e = &m->hex[m->cave_hex[c]];
    mb cb = { 0 };
    for (int k = 0; k < 3; k++) {
      t3_mat4 om = sp_xf(e->x - 0.18f + 0.18f * (float)k, ly_top(SP_CAVE) + 0.1f + 0.05f * (float)(k % 2), e->z + 0.62f, 0.3f * (float)k, 0.06f, 0.12f, 0.06f);
      mb_add(&cb, P.octa, &om, 0x7ae8ff, 0x4ac8e8);
    }
    attach(parent, &t->cave_find[c], "CaveFinds", &cb, P.glow, false);
    mb_free(&cb);
  }
}
