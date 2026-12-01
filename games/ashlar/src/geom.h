/* Ashlar geometry: a small builder for vertex-coloured procedural meshes (wonders, plinths, plaques).
 * Colours are given as sRGB 0xRRGGBB and stored linear. Every material it makes is double sided, so winding
 * never hides a face. */
#ifndef AS_GEOM_H
#define AS_GEOM_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct as_gb as_gb;

as_gb *as_gb_new(void);
void as_gb_free(as_gb *b);
int as_gb_verts(const as_gb *b);
/* start a material group (indices from here on use material `m` of the mesh) */
void as_gb_group(as_gb *b, int m);
void as_gb_tri(as_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, uint32_t rgb);
void as_gb_quad(as_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, uint32_t rgb);
/* a box: centre, half sizes, turned yaw radians about +Y */
void as_gb_box(as_gb *b, t3_vec3 c, t3_vec3 half, float yaw, uint32_t rgb);
/* a capped cylinder from a to b */
void as_gb_cyl(as_gb *b, t3_vec3 a, t3_vec3 c, float r, int seg, uint32_t rgb);
void as_gb_cone(as_gb *b, t3_vec3 base, float r, float h, int seg, uint32_t rgb);
/* an upright prism: `sides` corners on radius (first at angle rot), from y0 to y1, top and side colours */
void as_gb_prism(as_gb *b, t3_vec3 c, float radius, int sides, float rot, float y0, float y1, uint32_t top, uint32_t side);
/* a ring on the ground: between r0 and r1, `sides` corners, at height y */
void as_gb_ring(as_gb *b, t3_vec3 c, float r0, float r1, int sides, float rot, float y, uint32_t rgb);
/* a gable roof over a box footprint (half sizes hx along its ridge, hz across), eaves at y0, ridge at y1 */
void as_gb_gable(as_gb *b, t3_vec3 c, float hx, float hz, float y0, float y1, float yaw, uint32_t rgb);
/* a dome: a squashed half sphere */
void as_gb_dome(as_gb *b, t3_vec3 c, float r, float h, int seg, uint32_t rgb);
/* append a loaded mesh's triangles (positions, normals, vertex colours; indexed or not) to the current group */
void as_gb_append(as_gb *b, const t3_geometry *g);
/* the same for count indices (or vertices, unindexed) from start: one group of a multi-material mesh */
void as_gb_append_range(as_gb *b, const t3_geometry *g, int start, int count);
t3_geometry *as_gb_geometry(as_gb *b);

uint32_t as_shade(uint32_t rgb, float k);           /* brighter (k > 1) or darker */
uint32_t as_mix(uint32_t a, uint32_t b, float t);
t3_color as_lin(uint32_t rgb);                      /* sRGB 0xRRGGBB to linear */
t3_material *as_vc_material(float roughness);       /* vertex colours, double sided */
t3_material *as_flat_material(uint32_t rgb, float roughness, float metalness);
/* a MeshInstance3D under parent showing geometry g with materials */
cw_node as_mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mats, int n, bool shadow);

#endif
