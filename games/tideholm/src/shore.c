/* Tideholm's sea and shore (shore.h). */
#include "shore.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/physics.h"
#include "cartwheel/physics_nodes.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/water.h"
#include "cartwheel/waterline.h"
#include "geom.h"

/* the terrain's extent (the island and its shallows; the open sea floor beyond is the scene's Seabed) */
#define TX0 (-13.0f)
#define TZ0 (-11.0f)
#define TW 26.0f
#define TD 24.0f
#define FSTEP 0.1f  /* the physics height field's spacing (the water's floor map reads it) */
#define VSTEP 0.15f /* the drawn terrain's spacing */
#define FNX ((int)(TW / FSTEP) + 1)
#define FNZ ((int)(TD / FSTEP) + 1)
/* the dock under the plaques and dice */
#define DOCK_X0 6.75f
#define DOCK_X1 9.85f
#define DOCK_Z0 (-3.55f)
#define DOCK_Z1 5.75f

typedef struct wl_obj { cw_waterline *wl; t3_vec3 at; float radius; } wl_obj;

static struct {
  cw_node world, water;
  const th_state *s;            /* the island being built (only during th_shore_build) */
  float land_x[TH_LAND_MAX], land_z[TH_LAND_MAX];
  int nland;
  float *dist;                  /* signed distance to the land, on the physics grid */
  cw_heightfield3d field;
  cw_body3d body;
  wl_obj dock, pier[TH_HARBOURS];
  int ticks;
  bool built;
  float steep; /* the shore's distance scale: 1 a home map's wide shelf; a sea map's channels between islands fall off faster */
} SH;

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

/* a pointy hex of circumradius 0.985 (the tiles): the slab distance, exact inside and along the flats */
static float hex_sd(float px, float pz) {
  const float r = 0.985f * 0.8660254f;
  float a = fabsf(px), b = fabsf(0.5f * px + 0.8660254f * pz), c = fabsf(-0.5f * px + 0.8660254f * pz);
  float m = a > b ? a : b;
  return (m > c ? m : c) - r;
}
/* the signed distance to the island's land (negative inside), with a slow wobble so the shore is not ruled straight */
static float land_dist(float x, float z) {
  float d = 1e9f;
  for (int i = 0; i < SH.nland; i++) {
    float h = hex_sd(x - SH.land_x[i], z - SH.land_z[i]);
    if (h < d) d = h;
  }
  if (d > 0) d += 0.06f * sinf(x * 2.3f + z * 0.7f) + 0.04f * cosf(z * 3.1f - x * 1.3f);
  return d;
}
/* the shore's profile: a gentle sand beach out from the land (the waterline about 0.3 m out), then the shallows
 * falling smoothly to the sea floor; one smooth curve, so the water's floor map has no steps */
static float profile(float d) {
  if (d <= 0) return 0.05f;
  d *= SH.steep > 0 ? SH.steep : 1;
  return 0.05f - 0.55f * smooth01(d / 2.4f) - 0.03f * smooth01(d / 0.6f) - 2.0f * smooth01((d - 2.0f) / 3.4f); /* a wide sandy shelf, then off it into deep water */
}
float th_shore_height(float x, float z) {
  if (SH.dist && x >= TX0 && z >= TZ0 && x <= TX0 + TW && z <= TZ0 + TD) {
    float fx = (x - TX0) / FSTEP, fz = (z - TZ0) / FSTEP;
    int ix = (int)fx, iz = (int)fz;
    if (ix >= FNX - 1) ix = FNX - 2;
    if (iz >= FNZ - 1) iz = FNZ - 2;
    float u = fx - (float)ix, v = fz - (float)iz;
    float d = SH.dist[iz * FNX + ix] * (1 - u) * (1 - v) + SH.dist[iz * FNX + ix + 1] * u * (1 - v) + SH.dist[(iz + 1) * FNX + ix] * (1 - u) * v +
              SH.dist[(iz + 1) * FNX + ix + 1] * u * v;
    return profile(d);
  }
  return profile(land_dist(x, z));
}

/* sand: dry above the water, darker where the swash wets it, then the floor greening and darkening with depth */
static uint32_t sand_rgb(float h, float x, float z) {
  /* soft drifts of lighter and darker sand, metres across (never a per-cell speckle) */
  float n = 0.95f + 0.05f * sinf(x * 2.1f + z * 0.9f) * cosf(z * 1.7f - x * 0.6f) + 0.03f * sinf(x * 5.3f - z * 4.1f);
  uint32_t c;
  if (h > 0.035f) c = 0x6b5a3f;                                  /* under the tiles */
  else if (h > 0.012f) c = 0xe7d5a4;
  else if (h > -0.03f) c = th_mix(0xbca474, 0xe7d5a4, (h + 0.03f) / 0.042f);
  else if (h > -0.45f) c = th_mix(0x9c9068, 0xbca474, (h + 0.45f) / 0.42f);
  else if (h > -1.3f) c = th_mix(0x52604f, 0x9c9068, (h + 1.3f) / 0.85f);
  else c = th_mix(0x26363c, 0x52604f, fmaxf(0.0f, (h + 2.6f) / 1.3f)); /* the deep floor off the shelf */
  return th_shade(c, n);
}

static void build_terrain(cw_node parent) {
  /* the distance field on the physics grid, the field and its static body */
  free(SH.dist);
  SH.dist = malloc(sizeof(float) * FNX * FNZ);
  uint16_t *q = malloc(sizeof(uint16_t) * FNX * FNZ);
  if (!SH.dist || !q) CW_FATAL("tideholm: no memory for the shore");
  for (int iz = 0; iz < FNZ; iz++)
    for (int ix = 0; ix < FNX; ix++) {
      float x = TX0 + (float)ix * FSTEP, z = TZ0 + (float)iz * FSTEP, d = land_dist(x, z);
      SH.dist[iz * FNX + ix] = d;
      float h = profile(d) + 2.0f;
      q[iz * FNX + ix] = (uint16_t)(h < 0 ? 0 : h * 2048.0f > 65535 ? 65535 : h * 2048.0f);
    }
  if (cw_body3d_valid(SH.body)) cw_body3d_destroy(SH.body);
  cw_heightfield3d_destroy(SH.field);
  SH.field = cw_heightfield3d_create(q, FNX, FNZ, (t3_vec3){ FSTEP, 1.0f / 2048.0f, FSTEP }, NULL);
  free(q);
  cw_body3d_def bd = cw_body3d_default_def();
  bd.type = CW_BODY_STATIC;
  bd.position = (t3_vec3){ TX0, -2.0f, TZ0 };
  SH.body = cw_body3d_create(cw_physics3d_world(cw_scene_app_tree()), &bd);
  cw_shape3d_heightfield(SH.body, NULL, SH.field);
  /* the drawn terrain: the same heights on a coarser grid, smooth: shared vertices, normals from the heights, colours
   * by height at each vertex */
  int nx = (int)(TW / VSTEP) + 1, nz = (int)(TD / VSTEP) + 1, nv = nx * nz;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nor = malloc(sizeof(float) * 3 * (size_t)nv), *col = malloc(sizeof(float) * 3 * (size_t)nv);
  uint32_t *idx = malloc(sizeof(uint32_t) * 6 * (size_t)(nx - 1) * (size_t)(nz - 1));
  if (!pos || !nor || !col || !idx) CW_FATAL("tideholm: no memory for the shore mesh");
  for (int iz = 0; iz < nz; iz++)
    for (int ix = 0; ix < nx; ix++) {
      int v = iz * nx + ix;
      float x = TX0 + (float)ix * VSTEP, z = TZ0 + (float)iz * VSTEP, h = th_shore_height(x, z);
      float gx = (th_shore_height(x + VSTEP, z) - th_shore_height(x - VSTEP, z)) / (2 * VSTEP);
      float gz = (th_shore_height(x, z + VSTEP) - th_shore_height(x, z - VSTEP)) / (2 * VSTEP);
      float l = sqrtf(gx * gx + 1 + gz * gz);
      pos[3 * v] = x, pos[3 * v + 1] = h, pos[3 * v + 2] = z;
      nor[3 * v] = -gx / l, nor[3 * v + 1] = 1 / l, nor[3 * v + 2] = -gz / l;
      t3_color c = th_lin(sand_rgb(h, x, z));
      col[3 * v] = c.r, col[3 * v + 1] = c.g, col[3 * v + 2] = c.b;
    }
  int ni = 0;
  for (int iz = 0; iz + 1 < nz; iz++)
    for (int ix = 0; ix + 1 < nx; ix++) {
      uint32_t a0 = (uint32_t)(iz * nx + ix), a1 = a0 + 1, b0 = a0 + (uint32_t)nx, b1 = b0 + 1;
      if (pos[3 * a0 + 1] > 0.04f && pos[3 * a1 + 1] > 0.04f && pos[3 * b0 + 1] > 0.04f && pos[3 * b1 + 1] > 0.04f) continue; /* under the tiles */
      idx[ni++] = a0, idx[ni++] = b0, idx[ni++] = a1;
      idx[ni++] = a1, idx[ni++] = b0, idx[ni++] = b1;
    }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nor, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(pos), free(nor), free(col), free(idx);
  t3_material *m = th_vc_material(0.95f);
  th_mesh_node(parent, "Shore", g, &m, 1, false);
  t3_release(m);
}

/* a low, lumpy stone: an octahedron's faces split once, each corner pushed out or in by its own hash */
static t3_geometry *rock_geometry(uint32_t seed) {
  th_gb *b = th_gb_new();
  static const float V[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  static const int F[8][3] = { { 0, 2, 4 }, { 4, 2, 1 }, { 1, 2, 5 }, { 5, 2, 0 }, { 4, 3, 0 }, { 1, 3, 4 }, { 5, 3, 1 }, { 0, 3, 5 } };
  for (int f = 0; f < 8; f++) {
    t3_vec3 p[6];
    for (int k = 0; k < 3; k++) p[k] = (t3_vec3){ V[F[f][k]][0], V[F[f][k]][1], V[F[f][k]][2] };
    for (int k = 0; k < 3; k++) { /* edge midpoints */
      t3_vec3 a = p[k], c = p[(k + 1) % 3];
      p[3 + k] = (t3_vec3){ (a.x + c.x) * 0.5f, (a.y + c.y) * 0.5f, (a.z + c.z) * 0.5f };
    }
    for (int k = 0; k < 6; k++) {
      float l = sqrtf(p[k].x * p[k].x + p[k].y * p[k].y + p[k].z * p[k].z);
      uint32_t h = hash32(seed ^ (uint32_t)(int)(p[k].x * 97 + p[k].y * 193 + p[k].z * 389 + 500));
      float s = (0.82f + 0.3f * (float)(h & 0xff) / 255.0f) / l;
      p[k] = (t3_vec3){ p[k].x * s * 1.15f, p[k].y * s * 0.62f, p[k].z * s };
    }
    uint32_t col = th_shade(0x6d6a63, 0.85f + 0.3f * rnd(seed + (uint32_t)f));
    th_gb_tri(b, p[0], p[3], p[5], col);
    th_gb_tri(b, p[3], p[1], p[4], col);
    th_gb_tri(b, p[5], p[4], p[2], col);
    th_gb_tri(b, p[3], p[4], p[5], th_shade(col, 0.95f));
  }
  t3_geometry *g = th_gb_geometry(b);
  th_gb_free(b);
  return g;
}

/* shore rocks along the coast (never on a harbour's side), each leaned with the beach and sunk into the sand */
static void build_rocks(const th_state *s, cw_node parent) {
  const th_geo *G = th_geometry();
  t3_geometry *geo[3] = { rock_geometry(11), rock_geometry(23), rock_geometry(37) };
  t3_material *m = th_vc_material(0.88f);
  for (int e = 0; e < G->ne; e++) {
    int c0 = G->e_cell[e][0], c1 = G->e_cell[e][1];
    if (th_land(s, c0) == th_land(s, c1)) continue;
    bool harbour = false;
    for (int h = 0; h < TH_HARBOURS; h++) harbour |= s->harbour_edge[h] == e;
    uint32_t sd = hash32((uint32_t)e * 131u + (uint32_t)s->terrain[th_land(s, c0) ? c0 : c1]);
    if (harbour || sd % 5 > 1) continue; /* about two coastal sides in five */
    int land = th_land(s, c0) ? c0 : c1;
    float cx, cz, mx, mz, yaw;
    th_cell_xz(land, &cx, &cz);
    th_edge_xz(e, &mx, &mz, &yaw);
    float dx = mx - cx, dz = mz - cz, l = sqrtf(dx * dx + dz * dz);
    dx /= l, dz /= l;
    int n = 1 + (int)(sd >> 8) % 2;
    for (int k = 0; k < n; k++) {
      float side = (rnd(sd + (uint32_t)k * 3) - 0.5f) * 0.8f, out = 0.18f + 0.3f * rnd(sd + 7 + (uint32_t)k);
      float x = mx + dx * out - dz * side, z = mz + dz * out + dx * side;
      float size = 0.08f + 0.07f * rnd(sd + 11 + (uint32_t)k);
      /* lean with the slope (up to 15 degrees), turned by the hash */
      const float r = 0.2f;
      float gx = (th_shore_height(x + r, z) - th_shore_height(x - r, z)) / (2 * r), gz = (th_shore_height(x, z + r) - th_shore_height(x, z - r)) / (2 * r);
      t3_vec3 up = { -gx, 1, -gz };
      float len = sqrtf(up.x * up.x + 1 + up.z * up.z);
      up.x /= len, up.y /= len, up.z /= len;
      float angle = fminf(acosf(fminf(up.y, 1)), 15 * (float)M_PI / 180), axl = sqrtf(up.x * up.x + up.z * up.z);
      float ry = rnd(sd + 19 + (uint32_t)k) * 6.28f;
      t3_quat spin = { 0, sinf(ry / 2), 0, cosf(ry / 2) }, lean = { 0, 0, 0, 1 };
      if (axl > 1e-5f) lean = (t3_quat){ up.z / axl * sinf(angle / 2), 0, -up.x / axl * sinf(angle / 2), cosf(angle / 2) };
      cw_node rock = th_mesh_node(parent, "ShoreRock", geo[(sd >> 4) % 3], &m, 1, true);
      /* the lowest point of a stone of half height 0.62 x size sits 40% of it under the sand at its centre; the lean
       * keeps the downhill rim under the sand too (it is sunk by the drop across its own width) */
      float drop = fabsf(gx) * size * 1.15f + fabsf(gz) * size;
      cw_node3d_set_position(rock, (t3_vec3){ x, th_shore_height(x, z) - 0.25f * size - drop, z });
      cw_node3d_set_quaternion(rock, t3_quat_multiply(lean, spin));
      cw_node3d_set_scale(rock, (t3_vec3){ size, size, size });
    }
  }
  t3_release(m);
  for (int i = 0; i < 3; i++) t3_release(geo[i]);
}

/* wooden piles from the floor up to a deck (a pier's or the dock's), into the builder */
static void piles(th_gb *b, float x, float z, float top) {
  float floor = th_shore_height(x, z) - 0.05f;
  th_gb_cyl(b, (t3_vec3){ x, floor, z }, (t3_vec3){ x, top + 0.02f, z }, 0.045f, 7, 0x4f3a26);
}
static t3_material *own_material(float rough) { return th_vc_material(rough); }

static void waterline_for(wl_obj *o, cw_node node, t3_vec3 at, float radius, float porosity) {
  if (!o->wl) o->wl = cw_waterline_new(NULL);
  o->at = at, o->radius = radius;
  cw_waterline_apply_tree(o->wl, cw_node3d_object(node), &(cw_waterline_look){ .porosity = porosity, .shine = 0.1f });
}

/* a harbour: two piers from the coast's two corners (the corners it serves, each marked by a pair of mooring posts) out to
 * a landing with the harbour's token, piles under them, its goods stacked on the piers (crates, sacks, bales or blocks of
 * its good; a mixed pile at an any-good harbour) and a lamp post at each pier's foot. No boats: a harbour is a place. */
static void build_harbour(const th_state *s, cw_node parent, int h) {
  const th_geo *G = th_geometry();
  int e = s->harbour_edge[h], c0 = G->e_cell[e][0], land = th_land(s, c0) ? c0 : G->e_cell[e][1];
  float cx, cz, mx, mz, yaw;
  th_cell_xz(land, &cx, &cz);
  th_edge_xz(e, &mx, &mz, &yaw);
  float dx = mx - cx, dz = mz - cz, l = sqrtf(dx * dx + dz * dz);
  dx /= l, dz /= l;
  const float top = 0.12f;
  th_gb *b = th_gb_new();
  float tx = mx + dx * 0.72f, tz = mz + dz * 0.72f;
  for (int k = 0; k < 2; k++) {
    float vx, vz;
    th_vert_xz(G->e_v[e][k], &vx, &vz);
    float ex = tx + (vx - mx) * 0.35f, ez = tz + (vz - mz) * 0.35f;
    float px = (vx + ex) * 0.5f, pz = (vz + ez) * 0.5f, len = sqrtf((ex - vx) * (ex - vx) + (ez - vz) * (ez - vz));
    float ang = atan2f(ez - vz, ex - vx);
    th_gb_box(b, (t3_vec3){ px, top, pz }, (t3_vec3){ 0.5f * len, 0.02f, 0.06f }, -ang, 0x9a6c44);
    for (int i = 1; i <= 2; i++) {
      float t = (float)i / 2.0f;
      piles(b, vx + (ex - vx) * t, vz + (ez - vz) * t, top);
    }
    /* the corner it serves: a lamp post at the pier's foot (its lantern bright), with a mooring post beside it */
    {
      float nl = sqrtf((vx - mx) * (vx - mx) + (vz - mz) * (vz - mz)); /* outward: from the side's middle to this corner */
      float nx = (vx - mx) / nl, nz = (vz - mz) / nl;
      float lx = vx + (ex - vx) * 0.14f + nx * 0.085f, lz = vz + (ez - vz) * 0.14f + nz * 0.085f;
      th_gb_cyl(b, (t3_vec3){ lx, top, lz }, (t3_vec3){ lx, top + 0.3f, lz }, 0.014f, 7, 0x2a2420);
      th_gb_box(b, (t3_vec3){ lx, top + 0.33f, lz }, (t3_vec3){ 0.03f, 0.035f, 0.03f }, -ang, 0xffd877);
      th_gb_cone(b, (t3_vec3){ lx, top + 0.365f, lz }, 0.042f, 0.035f, 4, 0x2a2420);
      float ox = vx + (ex - vx) * 0.26f + nx * 0.08f, oz = vz + (ez - vz) * 0.26f + nz * 0.08f;
      th_gb_cyl(b, (t3_vec3){ ox, top, oz }, (t3_vec3){ ox, top + 0.07f, oz }, 0.018f, 7, 0x2a2420);
      th_gb_cyl(b, (t3_vec3){ ox, top + 0.07f, oz }, (t3_vec3){ ox, top + 0.085f, oz }, 0.026f, 7, 0x3a322a);
    }
    /* its goods on the pier, a pile of three (a mixed pile at an any-good harbour) */
    float gx = vx + (ex - vx) * 0.44f, gz = vz + (ez - vz) * 0.44f;
    int kind = s->harbour_kind[h];
    for (int j = 0; j < 3; j++) {
      int r = kind >= 2 ? kind - 2 : (h * 2 + k * 3 + j) % TH_RES;
      const float G2 = 1.8f; /* the goods' size */
      float jx = gx + cosf(ang) * 0.1f * (float)(j - 1), jz = gz + sinf(ang) * 0.1f * (float)(j - 1);
      float y0 = top + 0.02f;
      switch (r) {
      case TH_R_TIMBER:
        for (int l = 0; l < 2; l++)
          th_gb_cyl(b, (t3_vec3){ jx - sinf(ang) * 0.045f * G2, y0 + 0.02f * G2 * (1 + 1.6f * (float)l), jz + cosf(ang) * 0.045f * G2 },
                    (t3_vec3){ jx + sinf(ang) * 0.045f * G2, y0 + 0.02f * G2 * (1 + 1.6f * (float)l), jz - cosf(ang) * 0.045f * G2 }, 0.02f * G2, 7, 0x8a5a32);
        break;
      case TH_R_CLAY: th_gb_box(b, (t3_vec3){ jx, y0 + 0.018f * G2, jz }, (t3_vec3){ 0.028f * G2, 0.018f * G2, 0.022f * G2 }, -ang, 0xc4603e); break;
      case TH_R_KELP: th_gb_box(b, (t3_vec3){ jx, y0 + 0.024f * G2, jz }, (t3_vec3){ 0.026f * G2, 0.024f * G2, 0.026f * G2 }, -ang + 0.3f, 0x4f8a3a); break;
      case TH_R_SALT: th_gb_dome(b, (t3_vec3){ jx, y0, jz }, 0.03f * G2, 0.045f * G2, 8, 0xf6f2e6); break;
      default: th_gb_prism(b, (t3_vec3){ jx, 0, jz }, 0.026f * G2, 6, ang, y0, y0 + 0.05f * G2, 0x6a6e78, 0x3c3f47); break;
      }
    }
  }
  /* the landing the token lies on */
  th_gb_prism(b, (t3_vec3){ tx, 0, tz }, 0.46f, 10, 0, top - 0.02f, top + 0.015f, 0xa87a50, 0x6a4a2c);
  for (int i = 0; i < 4; i++) {
    float a = (float)i * 1.5708f + 0.785f;
    piles(b, tx + 0.36f * cosf(a), tz + 0.36f * sinf(a), top);
  }
  t3_material *m = own_material(0.85f);
  cw_node pier = th_mesh_node(parent, "Pier", th_gb_geometry(b), &m, 1, true);
  t3_release(m);
  th_gb_free(b);
  waterline_for(&SH.pier[h], pier, (t3_vec3){ tx, 0, tz }, 0.5f, 0.75f);
}

void th_shore_init(cw_node world, cw_node water) {
  memset(&SH, 0, sizeof SH);
  SH.world = world, SH.water = water;
  if (!cw_node_valid(water)) CW_FATAL("tideholm: the scene has no Water");
  /* the dock: planks across joists on piles, the plaques and dice stand on it */
  th_gb *b = th_gb_new();
  int planks = (int)((DOCK_Z1 - DOCK_Z0) / 0.26f);
  for (int i = 0; i < planks; i++) {
    float z = DOCK_Z0 + 0.13f + (float)i * 0.26f;
    th_gb_box(b, (t3_vec3){ (DOCK_X0 + DOCK_X1) * 0.5f, TH_DOCK_TOP - 0.025f, z }, (t3_vec3){ (DOCK_X1 - DOCK_X0) * 0.5f, 0.025f, 0.12f }, 0,
              th_shade(0x9c7048, 0.86f + 0.24f * rnd((uint32_t)i * 13u)));
  }
  for (int k = 0; k < 3; k++) {
    float x = DOCK_X0 + 0.15f + (float)k * (DOCK_X1 - DOCK_X0 - 0.3f) * 0.5f;
    th_gb_box(b, (t3_vec3){ x, TH_DOCK_TOP - 0.08f, (DOCK_Z0 + DOCK_Z1) * 0.5f }, (t3_vec3){ 0.05f, 0.04f, (DOCK_Z1 - DOCK_Z0) * 0.5f }, 0, 0x5a3e26);
    for (float z = DOCK_Z0 + 0.2f; z < DOCK_Z1; z += 1.5f) {
      float floor = -1.3f;
      th_gb_cyl(b, (t3_vec3){ x, floor, z }, (t3_vec3){ x, TH_DOCK_TOP - 0.08f, z }, 0.07f, 8, 0x4a3522);
    }
  }
  t3_material *m = own_material(0.85f);
  cw_node dock = th_mesh_node(world, "Dock", th_gb_geometry(b), &m, 1, true);
  t3_release(m);
  th_gb_free(b);
  waterline_for(&SH.dock, dock, (t3_vec3){ (DOCK_X0 + DOCK_X1) * 0.5f, 0, (DOCK_Z0 + DOCK_Z1) * 0.5f }, 1.4f, 0.75f);
}

void th_shore_build(const th_state *s, cw_node parent) {
  SH.s = s;
  SH.steep = th_sea_map(s) ? 2.1f : 1.0f;
  SH.nland = 0;
  for (int c = 0; c < TH_CELLS; c++)
    if (th_land(s, c)) th_cell_xz(c, &SH.land_x[SH.nland], &SH.land_z[SH.nland]), SH.nland++;
  for (int h = 0; h < TH_HARBOURS; h++) {
    if (SH.pier[h].wl) cw_waterline_free(SH.pier[h].wl), SH.pier[h].wl = NULL;
  }
  build_terrain(parent);
  build_rocks(s, parent);
  for (int h = 0; h < TH_HARBOURS; h++) build_harbour(s, parent, h);
  /* the waves: full on the open sea, easing down over the shallows; calm in the lee of the land and at the dock */
  cw_value sv;
  if (!cw_node_get_prop(SH.water, "size", &sv)) CW_FATAL("tideholm: the water has no size");
  cw_vec2 size = cw_v2(sv.v[0], sv.v[1]);
  t3_vec3 wp = cw_node3d_position(SH.water);
  int mx = 641, mz = 461; /* 10 cm cells: the drawn surface reads the map cell by cell (a coarse map shows its steps) */
  float *mask = malloc(sizeof(float) * (size_t)(mx * mz));
  if (!mask) CW_FATAL("tideholm: no memory for the wave mask");
  for (int iz = 0; iz < mz; iz++)
    for (int ix = 0; ix < mx; ix++) {
      float x = wp.x - size.x * 0.5f + size.x * (float)ix / (float)(mx - 1), z = wp.z - size.y * 0.5f + size.y * (float)iz / (float)(mz - 1);
      float d = land_dist(x, z);
      float dock = fmaxf(fmaxf(DOCK_X0 - x, x - DOCK_X1), fmaxf(DOCK_Z0 - z, z - DOCK_Z1));
      float open = smooth01((d - 0.1f) / 3.0f) * smooth01((dock + 0.2f) / 1.5f);
      float patches = 0.65f + 0.35f * (0.5f + 0.5f * sinf(x * 0.45f + 1.3f) * cosf(z * 0.52f - 0.4f));
      mask[iz * mx + ix] = open * patches;
    }
  cw_water_set_wave_mask(SH.water, mask, mx, mz);
  free(mask);
  cw_water_rebake_floor(SH.water);
  SH.built = true;
  SH.s = NULL;
}

void th_shore_tick(float dt) {
  if (!SH.built) return;
  SH.ticks++;
  cw_waterline_update(SH.dock.wl, SH.water, SH.dock.at, SH.dock.radius, dt);
  for (int h = 0; h < TH_HARBOURS; h++) {
    if (!SH.pier[h].wl) continue;
    cw_waterline_update(SH.pier[h].wl, SH.water, SH.pier[h].at, SH.pier[h].radius, dt);
    /* now and then a fish rises by the landing's piles: a small ring, a little foam */
    if ((SH.ticks + h * 97) % 300 == 0) {
      t3_vec3 p = SH.pier[h].at;
      cw_water_splash(SH.water, p.x + 0.55f * cosf((float)h * 2.1f), p.z + 0.55f * sinf((float)h * 2.1f), 0.1f, 0.003f, 0.15f);
    }
  }
}
