/* Bottleworks geometry (geom.h). */
#include "geom.h"
#include "boardkit/bk_milling.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct bw_gb {
  float *pos, *nor, *col;
  uint32_t *idx;
  int nv, ni, cv, ci;
  int gstart[16], gmat[16], ng;
};

bw_gb *bw_gb_new(void) { return calloc(1, sizeof(bw_gb)); }
void bw_gb_free(bw_gb *b) {
  if (!b) return;
  free(b->pos), free(b->nor), free(b->col), free(b->idx), free(b);
}
int bw_gb_verts(const bw_gb *b) { return b->nv; }
void bw_gb_group(bw_gb *b, int m) {
  if (b->ng == 16) CW_FATAL("bw_gb: more than 16 groups");
  b->gstart[b->ng] = b->ni, b->gmat[b->ng++] = m;
}

t3_color bw_lin(uint32_t rgb) {
  float c[3] = { (float)((rgb >> 16) & 255) / 255.0f, (float)((rgb >> 8) & 255) / 255.0f, (float)(rgb & 255) / 255.0f };
  for (int i = 0; i < 3; i++) c[i] = c[i] <= 0.04045f ? c[i] / 12.92f : powf((c[i] + 0.055f) / 1.055f, 2.4f);
  return (t3_color){ c[0], c[1], c[2] };
}
uint32_t bw_shade(uint32_t rgb, float k) {
  int r = (int)lroundf((float)((rgb >> 16) & 255) * k), g = (int)lroundf((float)((rgb >> 8) & 255) * k), bl = (int)lroundf((float)(rgb & 255) * k);
  r = r > 255 ? 255 : r, g = g > 255 ? 255 : g, bl = bl > 255 ? 255 : bl;
  return (uint32_t)(r << 16 | g << 8 | bl);
}
uint32_t bw_mix(uint32_t a, uint32_t b, float t) {
  uint32_t o = 0;
  for (int s = 0; s < 24; s += 8) {
    float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255);
    o |= (uint32_t)lroundf(x + (y - x) * t) << s;
  }
  return o;
}

static void grow(bw_gb *b, int nv, int ni) {
  if (b->nv + nv > b->cv) {
    while (b->nv + nv > b->cv) b->cv = b->cv ? b->cv * 2 : 1024;
    b->pos = realloc(b->pos, sizeof(float) * 3 * (size_t)b->cv);
    b->nor = realloc(b->nor, sizeof(float) * 3 * (size_t)b->cv);
    b->col = realloc(b->col, sizeof(float) * 3 * (size_t)b->cv);
  }
  if (b->ni + ni > b->ci) {
    while (b->ni + ni > b->ci) b->ci = b->ci ? b->ci * 2 : 2048;
    b->idx = realloc(b->idx, sizeof(uint32_t) * (size_t)b->ci);
  }
}

static t3_vec3 sub(t3_vec3 a, t3_vec3 b) { return (t3_vec3){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static t3_vec3 cross(t3_vec3 a, t3_vec3 b) { return (t3_vec3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static t3_vec3 norm(t3_vec3 a) {
  float l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
  return l > 1e-9f ? (t3_vec3){ a.x / l, a.y / l, a.z / l } : (t3_vec3){ 0, 1, 0 };
}

static void vert(bw_gb *b, t3_vec3 p, t3_vec3 n, t3_color c) {
  float *P = b->pos + 3 * b->nv, *N = b->nor + 3 * b->nv, *C = b->col + 3 * b->nv;
  P[0] = p.x, P[1] = p.y, P[2] = p.z, N[0] = n.x, N[1] = n.y, N[2] = n.z, C[0] = c.r, C[1] = c.g, C[2] = c.b;
  b->nv++;
}

/* faces that look up or toward the camera (+Z) keep that way, so the flat normals light from outside */
static t3_vec3 face_normal(t3_vec3 a, t3_vec3 c1, t3_vec3 c2) { return norm(cross(sub(c1, a), sub(c2, a))); }

void bw_gb_tri(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, uint32_t rgb) {
  grow(b, 3, 3);
  t3_vec3 n = face_normal(a, c1, c2);
  if (n.y < -0.2f) n = (t3_vec3){ -n.x, -n.y, -n.z };
  t3_color c = bw_lin(rgb);
  uint32_t s = (uint32_t)b->nv;
  vert(b, a, n, c), vert(b, c1, n, c), vert(b, c2, n, c);
  b->idx[b->ni++] = s, b->idx[b->ni++] = s + 1, b->idx[b->ni++] = s + 2;
}

static void quad_n(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, t3_vec3 n, uint32_t rgb) {
  grow(b, 4, 6);
  t3_color c = bw_lin(rgb);
  uint32_t s = (uint32_t)b->nv;
  vert(b, a, n, c), vert(b, c1, n, c), vert(b, c2, n, c), vert(b, d, n, c);
  b->idx[b->ni++] = s, b->idx[b->ni++] = s + 1, b->idx[b->ni++] = s + 2;
  b->idx[b->ni++] = s, b->idx[b->ni++] = s + 2, b->idx[b->ni++] = s + 3;
}
void bw_gb_quad(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, uint32_t rgb) {
  t3_vec3 n = face_normal(a, c1, c2);
  if (n.y < -0.2f) n = (t3_vec3){ -n.x, -n.y, -n.z };
  quad_n(b, a, c1, c2, d, n, rgb);
}

/* a quad whose outward side is known (the direction from the solid's centre) */
static void quad_out(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, t3_vec3 centre, uint32_t rgb) {
  t3_vec3 n = face_normal(a, c1, c2);
  t3_vec3 mid = { (a.x + c2.x) * 0.5f - centre.x, (a.y + c2.y) * 0.5f - centre.y, (a.z + c2.z) * 0.5f - centre.z };
  if (n.x * mid.x + n.y * mid.y + n.z * mid.z < 0) n = (t3_vec3){ -n.x, -n.y, -n.z };
  quad_n(b, a, c1, c2, d, n, rgb);
}

void bw_gb_box(bw_gb *b, t3_vec3 c, t3_vec3 h, float yaw, uint32_t rgb) {
  /* Keep fine wire, printed lines and flat layers inexpensive. */
  if (fminf(h.x, fminf(h.y, h.z)) >= 0.022f) {
    grow(b, BK_BODY_VERTS, BK_BODY_INDICES);
    int offset = 3 * b->nv;
    bk_mill_box(b->pos + offset, b->nor + offset, b->col + offset, b->idx + b->ni,
                (uint32_t)b->nv, c, h, yaw, bw_lin(rgb));
    b->nv += BK_BODY_VERTS;
    b->ni += BK_BODY_INDICES;
    return;
  }
  float cs = cosf(yaw), sn = sinf(yaw);
  t3_vec3 p[8];
  for (int i = 0; i < 8; i++) {
    float x = (i & 1) ? h.x : -h.x, y = (i & 2) ? h.y : -h.y, z = (i & 4) ? h.z : -h.z;
    p[i] = (t3_vec3){ c.x + x * cs + z * sn, c.y + y, c.z - x * sn + z * cs };
  }
  uint32_t top = rgb, side = bw_shade(rgb, 0.86f), front = bw_shade(rgb, 0.95f);
  quad_out(b, p[2], p[3], p[7], p[6], c, top);    /* +Y */
  quad_out(b, p[0], p[1], p[5], p[4], c, bw_shade(rgb, 0.6f)); /* -Y */
  quad_out(b, p[1], p[3], p[7], p[5], c, side);   /* +X */
  quad_out(b, p[0], p[2], p[6], p[4], c, side);   /* -X */
  quad_out(b, p[4], p[5], p[7], p[6], c, front);  /* +Z */
  quad_out(b, p[0], p[1], p[3], p[2], c, side);   /* -Z */
}

void bw_gb_cyl(bw_gb *b, t3_vec3 a, t3_vec3 e, float r, int seg, uint32_t rgb) {
  t3_vec3 ax = norm(sub(e, a));
  t3_vec3 u = fabsf(ax.y) < 0.9f ? norm(cross(ax, (t3_vec3){ 0, 1, 0 })) : norm(cross(ax, (t3_vec3){ 1, 0, 0 }));
  t3_vec3 v = cross(ax, u);
  t3_vec3 mid = { (a.x + e.x) * 0.5f, (a.y + e.y) * 0.5f, (a.z + e.z) * 0.5f };
  for (int i = 0; i < seg; i++) {
    float a0 = 2 * (float)M_PI * (float)i / (float)seg, a1 = 2 * (float)M_PI * (float)(i + 1) / (float)seg;
    t3_vec3 o0 = { (u.x * cosf(a0) + v.x * sinf(a0)) * r, (u.y * cosf(a0) + v.y * sinf(a0)) * r, (u.z * cosf(a0) + v.z * sinf(a0)) * r };
    t3_vec3 o1 = { (u.x * cosf(a1) + v.x * sinf(a1)) * r, (u.y * cosf(a1) + v.y * sinf(a1)) * r, (u.z * cosf(a1) + v.z * sinf(a1)) * r };
    t3_vec3 p0 = { a.x + o0.x, a.y + o0.y, a.z + o0.z }, p1 = { a.x + o1.x, a.y + o1.y, a.z + o1.z };
    t3_vec3 q0 = { e.x + o0.x, e.y + o0.y, e.z + o0.z }, q1 = { e.x + o1.x, e.y + o1.y, e.z + o1.z };
    /* smooth side normals */
    grow(b, 4, 6);
    t3_color c = bw_lin(rgb);
    uint32_t s = (uint32_t)b->nv;
    t3_vec3 n0 = norm(o0), n1 = norm(o1);
    vert(b, p0, n0, c), vert(b, p1, n1, c), vert(b, q1, n1, c), vert(b, q0, n0, c);
    b->idx[b->ni++] = s, b->idx[b->ni++] = s + 1, b->idx[b->ni++] = s + 2;
    b->idx[b->ni++] = s, b->idx[b->ni++] = s + 2, b->idx[b->ni++] = s + 3;
    bw_gb_tri(b, a, p0, p1, bw_shade(rgb, 0.9f));
    bw_gb_tri(b, e, q1, q0, bw_shade(rgb, 0.9f));
    (void)mid;
  }
}

void bw_gb_cone(bw_gb *b, t3_vec3 base, float r, float h, int seg, uint32_t rgb) {
  t3_vec3 tip = { base.x, base.y + h, base.z };
  for (int i = 0; i < seg; i++) {
    float a0 = 2 * (float)M_PI * (float)i / (float)seg, a1 = 2 * (float)M_PI * (float)(i + 1) / (float)seg;
    t3_vec3 p0 = { base.x + r * cosf(a0), base.y, base.z + r * sinf(a0) }, p1 = { base.x + r * cosf(a1), base.y, base.z + r * sinf(a1) };
    uint32_t c = bw_shade(rgb, 0.85f + 0.2f * (0.5f + 0.5f * sinf(a0 + 1.0f)));
    bw_gb_tri(b, p0, p1, tip, c);
  }
}

void bw_gb_prism(bw_gb *b, t3_vec3 c, float radius, int sides, float rot, float y0, float y1, uint32_t top, uint32_t side) {
  t3_vec3 ct = { c.x, y1, c.z };
  for (int i = 0; i < sides; i++) {
    float a0 = rot + 2 * (float)M_PI * (float)i / (float)sides, a1 = rot + 2 * (float)M_PI * (float)(i + 1) / (float)sides;
    t3_vec3 t0 = { c.x + radius * cosf(a0), y1, c.z + radius * sinf(a0) }, t1 = { c.x + radius * cosf(a1), y1, c.z + radius * sinf(a1) };
    t3_vec3 b0 = { t0.x, y0, t0.z }, b1 = { t1.x, y0, t1.z };
    bw_gb_tri(b, ct, t0, t1, top);
    quad_out(b, b0, b1, t1, t0, (t3_vec3){ c.x, (y0 + y1) * 0.5f, c.z }, side);
  }
}

void bw_gb_ring(bw_gb *b, t3_vec3 c, float r0, float r1, int sides, float rot, float y, uint32_t rgb) {
  for (int i = 0; i < sides; i++) {
    float a0 = rot + 2 * (float)M_PI * (float)i / (float)sides, a1 = rot + 2 * (float)M_PI * (float)(i + 1) / (float)sides;
    t3_vec3 p0 = { c.x + r0 * cosf(a0), y, c.z + r0 * sinf(a0) }, p1 = { c.x + r0 * cosf(a1), y, c.z + r0 * sinf(a1) };
    t3_vec3 q0 = { c.x + r1 * cosf(a0), y, c.z + r1 * sinf(a0) }, q1 = { c.x + r1 * cosf(a1), y, c.z + r1 * sinf(a1) };
    quad_n(b, p0, p1, q1, q0, (t3_vec3){ 0, 1, 0 }, rgb);
  }
}

void bw_gb_gable(bw_gb *b, t3_vec3 c, float hx, float hz, float y0, float y1, float yaw, uint32_t rgb) {
  float cs = cosf(yaw), sn = sinf(yaw);
#define P(px_, py_, pz_) ((t3_vec3){ c.x + (px_) * cs + (pz_) * sn, (py_), c.z - (px_) * sn + (pz_) * cs })
  float o = 0.012f; /* eaves overhang */
  t3_vec3 a = P(-hx - o, y0, -hz - o), bb = P(hx + o, y0, -hz - o), cc = P(hx + o, y0, hz + o), d = P(-hx - o, y0, hz + o);
  t3_vec3 r0 = P(-hx - o, y1, 0), r1 = P(hx + o, y1, 0);
  t3_vec3 mid = { c.x, y0, c.z };
  quad_out(b, a, bb, r1, r0, mid, bw_shade(rgb, 0.82f));
  quad_out(b, d, cc, r1, r0, mid, rgb);
  t3_vec3 g0 = P(-hx, y0, -hz), g1 = P(-hx, y0, hz), g2 = P(-hx, y1, 0), g3 = P(hx, y0, -hz), g4 = P(hx, y0, hz), g5 = P(hx, y1, 0);
  bw_gb_tri(b, g0, g1, g2, bw_shade(rgb, 0.7f));
  bw_gb_tri(b, g3, g4, g5, bw_shade(rgb, 0.7f));
#undef P
}

void bw_gb_dome(bw_gb *b, t3_vec3 c, float r, float h, int seg, uint32_t rgb) {
  int rings = 4;
  for (int j = 0; j < rings; j++) {
    float e0 = (float)M_PI * 0.5f * (float)j / (float)rings, e1 = (float)M_PI * 0.5f * (float)(j + 1) / (float)rings;
    for (int i = 0; i < seg; i++) {
      float a0 = 2 * (float)M_PI * (float)i / (float)seg, a1 = 2 * (float)M_PI * (float)(i + 1) / (float)seg;
      t3_vec3 p00 = { c.x + r * cosf(e0) * cosf(a0), c.y + h * sinf(e0), c.z + r * cosf(e0) * sinf(a0) };
      t3_vec3 p01 = { c.x + r * cosf(e0) * cosf(a1), c.y + h * sinf(e0), c.z + r * cosf(e0) * sinf(a1) };
      t3_vec3 p11 = { c.x + r * cosf(e1) * cosf(a1), c.y + h * sinf(e1), c.z + r * cosf(e1) * sinf(a1) };
      t3_vec3 p10 = { c.x + r * cosf(e1) * cosf(a0), c.y + h * sinf(e1), c.z + r * cosf(e1) * sinf(a0) };
      quad_out(b, p00, p01, p11, p10, c, bw_shade(rgb, 0.85f + 0.15f * (float)j / (float)rings));
    }
  }
}

t3_geometry *bw_gb_geometry(bw_gb *b) {
  if (b->nv == 0) CW_FATAL("bw_gb: an empty geometry");
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->pos, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b->nor, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->col, b->nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->idx, b->ni, 1));
  for (int i = 0; i < b->ng; i++) {
    int end = i + 1 < b->ng ? b->gstart[i + 1] : b->ni;
    if (end > b->gstart[i]) t3_geometry_add_group(g, b->gstart[i], end - b->gstart[i], b->gmat[i]);
  }
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  return g;
}

t3_material *bw_vc_material(float roughness) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = true;
  m->roughness = roughness;
  m->metalness = 0;
  m->side = T3_DOUBLE_SIDE;
  return m;
}
t3_material *bw_flat_material(uint32_t rgb, float roughness, float metalness) {
  t3_material *m = t3_mesh_standard_material_new(rgb);
  m->roughness = roughness;
  m->metalness = metalness;
  m->side = T3_DOUBLE_SIDE;
  return m;
}

cw_node bw_mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mats, int n, bool shadow) {
  t3_mesh *mesh = n == 1 ? t3_mesh_new(g, mats[0]) : t3_mesh_new_multi(g, mats, n);
  mesh->base.cast_shadow = shadow;
  mesh->base.receive_shadow = true;
  cw_node node = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, node);
  if (!cw_mesh3d_set_procedural(node, mesh)) CW_FATAL("bottleworks: the engine refused mesh %s", name);
  t3_release(mesh);
  return node;
}

void bw_gb_lathe(bw_gb *b, t3_vec3 c, const float *r, const float *y, const uint32_t *rgb, int n, int seg) {
  if (n < 2 || seg < 3) CW_FATAL("bw_gb_lathe: a profile needs 2 points and 3 segments");
  grow(b, n * (seg + 1), (n - 1) * seg * 6);
  uint32_t s0 = (uint32_t)b->nv;
  for (int i = 0; i < n; i++) {
    /* the profile's normal at a point: across its neighbours, skipping a neighbour at the same place (a hard colour
     * edge is two points at one height) */
    int a = i, e = i;
    while (a > 0 && fabsf(r[a] - r[i]) + fabsf(y[a] - y[i]) < 1e-6f) a--;
    while (e < n - 1 && fabsf(r[e] - r[i]) + fabsf(y[e] - y[i]) < 1e-6f) e++;
    float dr = r[e] - r[a], dy = y[e] - y[a];
    float l = sqrtf(dr * dr + dy * dy);
    float nr = l > 1e-9f ? dy / l : 1, ny = l > 1e-9f ? -dr / l : 0;
    t3_color col = bw_lin(rgb[i]);
    for (int k = 0; k <= seg; k++) {
      float t = 2 * (float)M_PI * (float)k / (float)seg, ct = cosf(t), st = sinf(t);
      vert(b, (t3_vec3){ c.x + r[i] * ct, c.y + y[i], c.z + r[i] * st }, (t3_vec3){ nr * ct, ny, nr * st }, col);
    }
  }
  for (int i = 0; i + 1 < n; i++)
    for (int k = 0; k < seg; k++) {
      uint32_t p = s0 + (uint32_t)(i * (seg + 1) + k), q = p + (uint32_t)(seg + 1);
      b->idx[b->ni++] = p, b->idx[b->ni++] = q, b->idx[b->ni++] = p + 1;
      b->idx[b->ni++] = p + 1, b->idx[b->ni++] = q, b->idx[b->ni++] = q + 1;
    }
}

void bw_gb_crown(bw_gb *b, t3_vec3 c, float r, float h, int flutes, uint32_t rgb) {
  int n = flutes * 2;
  float yt = c.y + h, yb = c.y;
  /* the crown: a low dome on top, its edge rolled over */
  float rt = r * 0.9f;
  /* (from its edge in to the middle: the lathe's normals face out for a profile that climbs) */
  const float pr[4] = { rt, rt * 0.92f, rt * 0.6f, 0 }, py[4] = { yt - h * 0.06f, yt + h * 0.02f, yt + h * 0.08f, yt + h * 0.12f };
  const uint32_t pc[4] = { bw_shade(rgb, 0.92f), rgb, rgb, bw_shade(rgb, 1.08f) };
  bw_gb_lathe(b, (t3_vec3){ c.x, 0, c.z }, pr, py, pc, 4, n);
  /* the skirt: crimped into flutes, flaring at its foot */
  for (int i = 0; i < n; i++) {
    float a0 = 2 * (float)M_PI * (float)i / (float)n, a1 = 2 * (float)M_PI * (float)(i + 1) / (float)n;
    float o0 = (i & 1) ? r * 0.9f : r * 1.04f, o1 = (i & 1) ? r * 1.04f : r * 0.9f; /* the foot's crimp */
    float t0 = (i & 1) ? rt * 0.97f : rt * 1.0f, t1 = (i & 1) ? rt * 1.0f : rt * 0.97f;
    t3_vec3 b0 = { c.x + o0 * cosf(a0), yb, c.z + o0 * sinf(a0) }, b1 = { c.x + o1 * cosf(a1), yb, c.z + o1 * sinf(a1) };
    t3_vec3 u0 = { c.x + t0 * cosf(a0), yt - h * 0.06f, c.z + t0 * sinf(a0) }, u1 = { c.x + t1 * cosf(a1), yt - h * 0.06f, c.z + t1 * sinf(a1) };
    quad_out(b, b0, b1, u1, u0, (t3_vec3){ c.x, (yb + yt) * 0.5f, c.z }, (i & 1) ? bw_shade(rgb, 0.8f) : rgb);
  }
}
