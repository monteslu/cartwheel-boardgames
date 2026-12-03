/* Bottleworks geometry: a small builder for vertex-coloured procedural meshes (machines, crew, tokens).
 * Colours are given as sRGB 0xRRGGBB and stored linear. Every material it makes is double sided, so winding
 * never hides a face. */
#ifndef BW_GEOM_H
#define BW_GEOM_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct bw_gb bw_gb;

bw_gb *bw_gb_new(void);
void bw_gb_free(bw_gb *b);
int bw_gb_verts(const bw_gb *b);
/* start a material group (indices from here on use material `m` of the mesh) */
void bw_gb_group(bw_gb *b, int m);
void bw_gb_tri(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, uint32_t rgb);
void bw_gb_quad(bw_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, uint32_t rgb);
/* a box: centre, half sizes, turned yaw radians about +Y */
void bw_gb_box(bw_gb *b, t3_vec3 c, t3_vec3 half, float yaw, uint32_t rgb);
/* a capped cylinder from a to b */
void bw_gb_cyl(bw_gb *b, t3_vec3 a, t3_vec3 c, float r, int seg, uint32_t rgb);
void bw_gb_cone(bw_gb *b, t3_vec3 base, float r, float h, int seg, uint32_t rgb);
/* an upright prism: `sides` corners on radius (first at angle rot), from y0 to y1, top and side colours */
void bw_gb_prism(bw_gb *b, t3_vec3 c, float radius, int sides, float rot, float y0, float y1, uint32_t top, uint32_t side);
/* a ring on the ground: between r0 and r1, `sides` corners, at height y */
void bw_gb_ring(bw_gb *b, t3_vec3 c, float r0, float r1, int sides, float rot, float y, uint32_t rgb);
/* a gable roof over a box footprint (half sizes hx along its ridge, hz across), eaves at y0, ridge at y1 */
void bw_gb_gable(bw_gb *b, t3_vec3 c, float hx, float hz, float y0, float y1, float yaw, uint32_t rgb);
/* a dome: a squashed half sphere */
void bw_gb_dome(bw_gb *b, t3_vec3 c, float r, float h, int seg, uint32_t rgb);
/* a lathe: the profile (radius r[i] at height y[i] over c, colour rgb[i], from the bottom up) turned about +Y in seg
 * segments, smooth normals along it (two points at one place make a hard colour edge); open at both ends */
void bw_gb_lathe(bw_gb *b, t3_vec3 c, const float *r, const float *y, const uint32_t *rgb, int n, int seg);
/* a crown cap: its foot at c, radius r, height h, the skirt crimped into flutes */
void bw_gb_crown(bw_gb *b, t3_vec3 c, float r, float h, int flutes, uint32_t rgb);
t3_geometry *bw_gb_geometry(bw_gb *b);

uint32_t bw_shade(uint32_t rgb, float k);           /* brighter (k > 1) or darker */
uint32_t bw_mix(uint32_t a, uint32_t b, float t);
t3_color bw_lin(uint32_t rgb);                      /* sRGB 0xRRGGBB to linear */
t3_material *bw_vc_material(float roughness);       /* vertex colours, double sided */
t3_material *bw_flat_material(uint32_t rgb, float roughness, float metalness);
/* a MeshInstance3D under parent showing geometry g with materials */
cw_node bw_mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mats, int n, bool shadow);

#endif
