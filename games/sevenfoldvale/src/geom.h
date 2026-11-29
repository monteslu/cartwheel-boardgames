/* Sevenfold Vale geometry: a small builder for vertex-coloured procedural meshes (land, buildings, pieces).
 * Colours are given as sRGB 0xRRGGBB and stored linear. Every material it makes is double sided, so winding
 * never hides a face. */
#ifndef SV_GEOM_H
#define SV_GEOM_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct sv_gb sv_gb;

sv_gb *sv_gb_new(void);
void sv_gb_free(sv_gb *b);
int sv_gb_verts(const sv_gb *b);
/* start a material group (indices from here on use material `m` of the mesh) */
void sv_gb_group(sv_gb *b, int m);
void sv_gb_tri(sv_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, uint32_t rgb);
void sv_gb_quad(sv_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, uint32_t rgb);
/* a box: centre, half sizes, turned yaw radians about +Y */
void sv_gb_box(sv_gb *b, t3_vec3 c, t3_vec3 half, float yaw, uint32_t rgb);
/* a capped cylinder from a to b */
void sv_gb_cyl(sv_gb *b, t3_vec3 a, t3_vec3 c, float r, int seg, uint32_t rgb);
void sv_gb_cone(sv_gb *b, t3_vec3 base, float r, float h, int seg, uint32_t rgb);
/* an upright prism: `sides` corners on radius (first at angle rot), from y0 to y1, top and side colours */
void sv_gb_prism(sv_gb *b, t3_vec3 c, float radius, int sides, float rot, float y0, float y1, uint32_t top, uint32_t side);
/* a ring on the ground: between r0 and r1, `sides` corners, at height y */
void sv_gb_ring(sv_gb *b, t3_vec3 c, float r0, float r1, int sides, float rot, float y, uint32_t rgb);
/* a gable roof over a box footprint (half sizes hx along its ridge, hz across), eaves at y0, ridge at y1 */
void sv_gb_gable(sv_gb *b, t3_vec3 c, float hx, float hz, float y0, float y1, float yaw, uint32_t rgb);
/* a dome: a squashed half sphere */
void sv_gb_dome(sv_gb *b, t3_vec3 c, float r, float h, int seg, uint32_t rgb);
t3_geometry *sv_gb_geometry(sv_gb *b);

uint32_t sv_shade(uint32_t rgb, float k);           /* brighter (k > 1) or darker */
uint32_t sv_mix(uint32_t a, uint32_t b, float t);
t3_color sv_lin(uint32_t rgb);                      /* sRGB 0xRRGGBB to linear */
t3_material *sv_vc_material(float roughness);       /* vertex colours, double sided */
t3_material *sv_flat_material(uint32_t rgb, float roughness, float metalness);
/* a MeshInstance3D under parent showing geometry g with materials */
cw_node sv_mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mats, int n, bool shadow);

#endif
