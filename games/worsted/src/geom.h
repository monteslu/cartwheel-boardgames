/* Worsted geometry: a small builder for vertex-coloured procedural meshes (buildings, boats, trains).
 * Colours are given as sRGB 0xRRGGBB and stored linear. Every material it makes is double sided, so winding
 * never hides a face. */
#ifndef WO_GEOM_H
#define WO_GEOM_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct wo_gb wo_gb;

wo_gb *wo_gb_new(void);
void wo_gb_free(wo_gb *b);
int wo_gb_verts(const wo_gb *b);
/* start a material group (indices from here on use material `m` of the mesh) */
void wo_gb_group(wo_gb *b, int m);
void wo_gb_tri(wo_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, uint32_t rgb);
void wo_gb_quad(wo_gb *b, t3_vec3 a, t3_vec3 c1, t3_vec3 c2, t3_vec3 d, uint32_t rgb);
/* a box: centre, half sizes, turned yaw radians about +Y */
void wo_gb_box(wo_gb *b, t3_vec3 c, t3_vec3 half, float yaw, uint32_t rgb);
/* a capped cylinder from a to b */
void wo_gb_cyl(wo_gb *b, t3_vec3 a, t3_vec3 c, float r, int seg, uint32_t rgb);
void wo_gb_cone(wo_gb *b, t3_vec3 base, float r, float h, int seg, uint32_t rgb);
/* an upright prism: `sides` corners on radius (first at angle rot), from y0 to y1, top and side colours */
void wo_gb_prism(wo_gb *b, t3_vec3 c, float radius, int sides, float rot, float y0, float y1, uint32_t top, uint32_t side);
/* a ring on the ground: between r0 and r1, `sides` corners, at height y */
void wo_gb_ring(wo_gb *b, t3_vec3 c, float r0, float r1, int sides, float rot, float y, uint32_t rgb);
/* a gable roof over a box footprint (half sizes hx along its ridge, hz across), eaves at y0, ridge at y1 */
void wo_gb_gable(wo_gb *b, t3_vec3 c, float hx, float hz, float y0, float y1, float yaw, uint32_t rgb);
/* a dome: a squashed half sphere */
void wo_gb_dome(wo_gb *b, t3_vec3 c, float r, float h, int seg, uint32_t rgb);
t3_geometry *wo_gb_geometry(wo_gb *b);

uint32_t wo_shade(uint32_t rgb, float k);           /* brighter (k > 1) or darker */
uint32_t wo_mix(uint32_t a, uint32_t b, float t);
t3_color wo_lin(uint32_t rgb);                      /* sRGB 0xRRGGBB to linear */
t3_material *wo_vc_material(float roughness);       /* vertex colours, double sided */
t3_material *wo_flat_material(uint32_t rgb, float roughness, float metalness);
/* a MeshInstance3D under parent showing geometry g with materials */
cw_node wo_mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material **mats, int n, bool shadow);

#endif
