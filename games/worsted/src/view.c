/* Worsted view (view.h): the map, buildings, boats and trains, markets, the price board, the player's industry board,
 * the hand and the plaques. The HUD is in hud.c. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "geom.h"
#include "sound.h"
#include "view_internal.h"

wo_view_state WV;
static struct { int turn, cursor, laid_for, era; bool over; } SNDW;

const uint32_t WO_SEAT_RGB[WO_MAX_P] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b };
const char *const WO_SEAT_NAMES[WO_MAX_P] = { "Scarlet", "Indigo", "Green", "Ochre" };
const uint32_t WO_IND_RGB[WO_NIND] = { 0x8e6fb0, 0x3f86a8, 0xc77a3a, 0x3c3c3c, 0xb0502c, 0xc79a2c };

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (float)(hash32(seed) & 0xffff) / 65535.0f; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* The board, the price board and the table lie flat and are seen at a slant: anisotropic filtering samples them along
 * the slant, so the mip level follows the less shrunk direction and the spaces' emblems stay sharp across the board
 * (WORSTED_TEST_NO_ANISO=1 turns it off: the sharpness check's control). */
#define WO_ANISO 8
static t3_texture *FLAT_TEX[3];
static int NFLAT;
static void sync_aniso(void) {
  float a = cw_test_env("WORSTED_TEST_NO_ANISO") ? 1 : WO_ANISO;
  for (int i = 0; i < NFLAT; i++)
    if (FLAT_TEX[i]->anisotropy != a) FLAT_TEX[i]->anisotropy = a; /* (read at each draw: no upload) */
}
static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("worsted: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("worsted: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("worsted: %s is not a texture", path);
  if (NFLAT < 3) FLAT_TEX[NFLAT++] = t;
  t->anisotropy = WO_ANISO;
  return t;
}
static void flip_v(t3_geometry *g) {
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  for (int i = 0; i < uv->count; i++) f[i * 2 + 1] = 1.0f - f[i * 2 + 1];
}
static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("worsted: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}
static void tint(t3_material *m, int owner) {
  m->color = wo_lin(WO_SEAT_RGB[owner]);
  m->emissive = wo_lin(WO_SEAT_RGB[owner]);
  m->emissive_intensity = 0.15f;
}
static cw_node prim(cw_node parent, const char *name, const char *shape, t3_vec3 size, uint32_t rgb) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  cw_node_set(n, "primitive", cw_val_enum(shape));
  cw_node_set(n, "size", cw_val_vec3(size.x, size.y, size.z));
  t3_color c = wo_lin(rgb);
  cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(n, "roughness", cw_val_float(0.8f));
  show(n, false);
  return n;
}
static void prim_color(cw_node n, uint32_t rgb, float glow) {
  t3_color c = wo_lin(rgb);
  cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(n, "emissive", cw_val_color(c.r * glow, c.g * glow, c.b * glow, 1));
}

cw_vec2 wo_view_screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(WV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}
void wo_block_size(int place, float *w, float *h) {
  int n = WO_PLACES[place].nslot, cols = n == 4 ? 2 : n, rows = n == 4 ? 2 : 1;
  *w = (float)cols * LY_SLOT + (float)(cols - 1) * 0.06f;
  *h = (float)rows * LY_SLOT + (float)(rows - 1) * 0.06f;
}

/* ── models: each with two groups, 0 its own colours, 1 the owner's colour (roofs, trims, the plinth) ── */
static const uint32_t BRICK = 0xa0523a, BRICK_DK = 0x6e3426, STONE = 0xc8b89a, SOOT = 0x2c2a28, WIN = 0x2a2420, SLATE = 0x4c4e58;
/* where each industry's smoke leaves (the chimney top), at level scale 1 */
static const t3_vec3 CHIMNEY[WO_NIND] = { { 0.2f, 0.58f, -0.06f }, { 0.17f, 0.42f, -0.08f }, { -0.04f, 0.44f, 0.0f }, { -0.16f, 0.3f, 0.06f },
                                         { -0.02f, 0.5f, -0.02f }, { 0.12f, 0.38f, -0.04f } };
static t3_geometry *building_geometry(int ind) {
  wo_gb *b = wo_gb_new();
  wo_gb_group(b, 0);
  switch (ind) {
  case WO_MILL: /* a long mill of four storeys, rows of windows, its chimney */
    wo_gb_box(b, v3(-0.04f, 0.15f, 0.0f), v3(0.2f, 0.15f, 0.12f), 0, BRICK);
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 5; c++) wo_gb_box(b, v3(-0.2f + 0.08f * (float)c, 0.06f + 0.08f * (float)r, 0.122f), v3(0.022f, 0.022f, 0.003f), 0, WIN);
    wo_gb_cyl(b, v3(0.2f, 0.0f, -0.06f), v3(0.2f, 0.56f, -0.06f), 0.035f, 10, BRICK_DK);
    wo_gb_cyl(b, v3(0.2f, 0.54f, -0.06f), v3(0.2f, 0.58f, -0.06f), 0.045f, 10, SOOT);
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.27f, 0.012f, 0.24f), 0, 0xffffff);
    wo_gb_box(b, v3(-0.04f, 0.385f, 0), v3(0.2f, 0.008f, 0.012f), 0, 0xffffff); /* the ridge */
    wo_gb_group(b, 0);
    wo_gb_gable(b, v3(-0.04f, 0, 0), 0.215f, 0.135f, 0.3f, 0.38f, 0, SLATE);
    break;
  case WO_WORKS: /* a saw-tooth shed and a short chimney */
    wo_gb_box(b, v3(-0.02f, 0.09f, 0.0f), v3(0.2f, 0.09f, 0.15f), 0, STONE);
    for (int c = 0; c < 4; c++) wo_gb_box(b, v3(-0.17f + 0.1f * (float)c, 0.07f, 0.152f), v3(0.03f, 0.035f, 0.003f), 0, WIN);
    wo_gb_cyl(b, v3(0.17f, 0.0f, -0.08f), v3(0.17f, 0.42f, -0.08f), 0.03f, 10, BRICK_DK);
    for (int c = 0; c < 4; c++) {
      float x0 = -0.22f + 0.1f * (float)c;
      wo_gb_quad(b, v3(x0, 0.18f, -0.15f), v3(x0, 0.18f, 0.15f), v3(x0 + 0.1f, 0.28f, 0.15f), v3(x0 + 0.1f, 0.28f, -0.15f), SLATE);
      wo_gb_quad(b, v3(x0 + 0.1f, 0.28f, -0.15f), v3(x0 + 0.1f, 0.28f, 0.15f), v3(x0 + 0.1f, 0.18f, 0.15f), v3(x0 + 0.1f, 0.18f, -0.15f), 0x8aa4b8); /* glazing */
    }
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.27f, 0.012f, 0.24f), 0, 0xffffff);
    break;
  case WO_POTTERY: /* a bottle kiln and its workshop */
    wo_gb_cyl(b, v3(-0.04f, 0.0f, 0.0f), v3(-0.04f, 0.1f, 0.0f), 0.15f, 18, BRICK);
    wo_gb_dome(b, v3(-0.04f, 0.1f, 0.0f), 0.15f, 0.2f, 18, BRICK);
    wo_gb_cyl(b, v3(-0.04f, 0.22f, 0.0f), v3(-0.04f, 0.44f, 0.0f), 0.05f, 12, BRICK);
    wo_gb_cyl(b, v3(-0.04f, 0.42f, 0.0f), v3(-0.04f, 0.45f, 0.0f), 0.065f, 12, BRICK_DK);
    wo_gb_box(b, v3(0.17f, 0.06f, 0.08f), v3(0.08f, 0.06f, 0.08f), 0, STONE);
    wo_gb_gable(b, v3(0.17f, 0, 0.08f), 0.09f, 0.09f, 0.12f, 0.18f, 0, SLATE);
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.27f, 0.012f, 0.24f), 0, 0xffffff);
    wo_gb_cyl(b, v3(-0.04f, 0.2f, 0.0f), v3(-0.04f, 0.22f, 0.0f), 0.105f, 18, 0xffffff); /* a band round the kiln */
    break;
  case WO_COAL: /* the winding tower and its wheel, the engine house, a spoil heap */
    wo_gb_cyl(b, v3(-0.26f, 0.0f, 0.06f), v3(-0.16f, 0.32f, 0.06f), 0.012f, 6, SOOT);
    wo_gb_cyl(b, v3(-0.06f, 0.0f, 0.06f), v3(-0.16f, 0.32f, 0.06f), 0.012f, 6, SOOT);
    wo_gb_cyl(b, v3(-0.16f, 0.0f, -0.06f), v3(-0.16f, 0.32f, 0.06f), 0.012f, 6, SOOT);
    wo_gb_cyl(b, v3(-0.16f, 0.32f, 0.045f), v3(-0.16f, 0.32f, 0.075f), 0.08f, 16, 0x4a4a4e);
    wo_gb_box(b, v3(0.08f, 0.08f, 0.0f), v3(0.09f, 0.08f, 0.08f), 0, BRICK);
    wo_gb_cone(b, v3(0.12f, 0.0f, 0.14f), 0.12f, 0.12f, 14, 0x1e1d1c);
    wo_gb_gable(b, v3(0.08f, 0, 0), 0.1f, 0.09f, 0.16f, 0.23f, 0, SLATE);
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.28f, 0.012f, 0.24f), 0, 0xffffff);
    wo_gb_cyl(b, v3(-0.16f, 0.32f, 0.04f), v3(-0.16f, 0.32f, 0.08f), 0.03f, 10, 0xffffff); /* the wheel's hub */
    break;
  case WO_IRON: /* a blast furnace with the fire's glow at its foot, the cast house */
    wo_gb_prism(b, v3(-0.02f, 0, -0.02f), 0.14f, 4, 0.785f, 0.0f, 0.3f, BRICK_DK, BRICK_DK);
    wo_gb_prism(b, v3(-0.02f, 0, -0.02f), 0.09f, 4, 0.785f, 0.3f, 0.48f, BRICK_DK, SOOT);
    wo_gb_box(b, v3(-0.02f, 0.05f, 0.085f), v3(0.04f, 0.04f, 0.004f), 0, 0xffa040);
    wo_gb_box(b, v3(0.17f, 0.06f, 0.06f), v3(0.08f, 0.06f, 0.09f), 0, STONE);
    wo_gb_gable(b, v3(0.17f, 0, 0.06f), 0.09f, 0.1f, 0.12f, 0.19f, 1.5708f, SLATE);
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.27f, 0.012f, 0.24f), 0, 0xffffff);
    wo_gb_prism(b, v3(-0.02f, 0, -0.02f), 0.1f, 4, 0.785f, 0.28f, 0.31f, 0xffffff, 0xffffff); /* a band round the furnace */
    break;
  default: /* a brewery: the malt kiln's tall roof, the brewhouse, casks at the door */
    wo_gb_box(b, v3(-0.06f, 0.1f, 0.0f), v3(0.14f, 0.1f, 0.11f), 0, STONE);
    wo_gb_box(b, v3(0.12f, 0.11f, -0.04f), v3(0.07f, 0.11f, 0.07f), 0, BRICK);
    wo_gb_cyl(b, v3(-0.1f, 0.025f, 0.15f), v3(-0.02f, 0.025f, 0.15f), 0.028f, 10, 0x8a5a2a);
    wo_gb_cyl(b, v3(0.0f, 0.025f, 0.16f), v3(0.08f, 0.025f, 0.16f), 0.028f, 10, 0x7a4a22);
    wo_gb_gable(b, v3(-0.06f, 0, 0), 0.155f, 0.125f, 0.2f, 0.28f, 0, SLATE);
    wo_gb_cone(b, v3(0.12f, 0.22f, -0.04f), 0.085f, 0.18f, 4, 0xe8e0d0); /* the malt kiln's white cowl */
    wo_gb_group(b, 1);
    wo_gb_box(b, v3(0, 0.012f, 0), v3(0.27f, 0.012f, 0.24f), 0, 0xffffff);
    break;
  }
  t3_geometry *g = wo_gb_geometry(b);
  wo_gb_free(b);
  return g;
}
static t3_geometry *boat_geometry(void) {
  wo_gb *b = wo_gb_new();
  wo_gb_group(b, 1);
  wo_gb_box(b, v3(0, 0.035f, 0), v3(0.2f, 0.035f, 0.05f), 0, 0xffffff);
  wo_gb_box(b, v3(0.23f, 0.03f, 0), v3(0.035f, 0.03f, 0.035f), 0.785f, 0xffffff);
  wo_gb_group(b, 0);
  wo_gb_box(b, v3(-0.03f, 0.08f, 0), v3(0.12f, 0.018f, 0.04f), 0, 0x3a2e26); /* coal under a sheet */
  wo_gb_box(b, v3(-0.17f, 0.09f, 0), v3(0.04f, 0.035f, 0.045f), 0, 0xe8dcc0); /* the cabin */
  t3_geometry *g = wo_gb_geometry(b);
  wo_gb_free(b);
  return g;
}
static t3_geometry *train_geometry(void) {
  wo_gb *b = wo_gb_new();
  wo_gb_group(b, 1);
  wo_gb_cyl(b, v3(-0.1f, 0.08f, 0), v3(0.12f, 0.08f, 0), 0.045f, 12, 0xffffff);
  wo_gb_box(b, v3(-0.15f, 0.09f, 0), v3(0.04f, 0.055f, 0.05f), 0, 0xffffff);
  wo_gb_group(b, 0);
  wo_gb_cyl(b, v3(0.08f, 0.1f, 0), v3(0.08f, 0.18f, 0), 0.018f, 8, SOOT);
  wo_gb_box(b, v3(0, 0.025f, 0), v3(0.17f, 0.012f, 0.045f), 0, SOOT);
  for (int i = 0; i < 3; i++)
    for (int s = -1; s <= 1; s += 2) wo_gb_cyl(b, v3(-0.1f + 0.1f * (float)i, 0.03f, 0.05f * (float)s), v3(-0.1f + 0.1f * (float)i, 0.03f, 0.056f * (float)s), 0.03f, 10, 0x4a3a30);
  t3_geometry *g = wo_gb_geometry(b);
  wo_gb_free(b);
  return g;
}
/* a mesh with the two groups: its own colours, and the owner's tint */
static cw_node two_tone(cw_node parent, const char *name, t3_geometry *g, t3_material *own, t3_material *tinted) {
  t3_material *mats[2] = { own, tinted };
  return wo_mesh_node(parent, name, g, mats, 2, true);
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  wo_paint_face(face, px);
}

void wo_view_init(cw_tree *tree, cw_node world, cw_node cam, wo_game *g) {
  memset(&WV, 0, sizeof WV);
  NFLAT = 0;
  WV.tree = tree, WV.world = world, WV.cam = cam, WV.g = g;
  WV.icons = cw_texture_load("textures/icons.png", &(cw_texture_desc){ .mipmaps = true });
  if (!WV.icons.id) CW_FATAL("worsted: textures/icons.png did not load");
  bk_cards_init(tree, paint, NULL);
  bk_cards_mipmapped(true); /* the tiles and cards lie at a slant: sharp faces */
  wo_sound_init();
  /* the table: oak planks */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = t3_mesh_standard_material_new(0xffffff);
  wood->roughness = 0.7f;
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(90, 60, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 8;
  }
  cw_node table = mesh_node(world, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  t3_release(tg), t3_release(wood);
  /* the board: a dark slab with the map on top */
  t3_material *edge = t3_mesh_standard_material_new(0x2a1c12);
  edge->roughness = 0.8f;
  t3_geometry *bg = t3_box_geometry_new(LY_BOARD_W + 0.3f, LY_BOARD_Y - 0.01f, LY_BOARD_D + 0.3f, 1, 1, 1);
  cw_node slab = mesh_node(world, "BoardSlab", bg, edge, true, true);
  cw_node3d_set_position(slab, v3(0, (LY_BOARD_Y - 0.01f) * 0.5f, 0));
  t3_release(bg);
  t3_material *map = t3_mesh_standard_material_new(0xffffff);
  map->roughness = 0.92f;
  t3_material_set_map(map, texture("textures/board.png"));
  t3_geometry *pg = t3_plane_geometry_new(LY_BOARD_W, LY_BOARD_D, 1, 1);
  flip_v(pg);
  cw_node face = mesh_node(world, "BoardFace", pg, map, false, true);
  cw_node3d_set_rotation(face, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(face, v3(0, LY_BOARD_Y, 0));
  t3_release(pg), t3_release(map);
  /* the price board */
  {
    t3_geometry *sg = t3_box_geometry_new(4.5f, 0.08f, 3.7f, 1, 1, 1);
    cw_node s2 = mesh_node(world, "PriceSlab", sg, edge, true, true);
    cw_node3d_set_position(s2, v3(LY_COL_X, 0.04f, LY_PRICE_Z));
    t3_release(sg);
    t3_material *pm = t3_mesh_standard_material_new(0xffffff);
    pm->roughness = 0.85f;
    t3_material_set_map(pm, texture("textures/price.png"));
    t3_geometry *pp = t3_plane_geometry_new(4.4f, 3.6f, 1, 1);
    flip_v(pp);
    cw_node pf = mesh_node(world, "PriceFace", pp, pm, false, true);
    cw_node3d_set_rotation(pf, v3(-1.5708f, 0, 0));
    cw_node3d_set_position(pf, v3(LY_COL_X, 0.082f, LY_PRICE_Z));
    t3_release(pp), t3_release(pm);
    for (int j = 0; j < WO_COAL_SPACES; j++) {
      WV.coal[j] = prim(world, "Coal", "BOX", v3(0.2f, 0.2f, 0.2f), 0x2e2e32);
      t3_vec3 p = ly_coal(j);
      cw_node3d_set_position(WV.coal[j], v3(p.x, 0.19f, p.z));
      cw_node3d_set_rotation(WV.coal[j], v3(0, 0.3f * (rnd((uint32_t)j) - 0.5f), 0));
    }
    for (int j = 0; j < WO_IRON_SPACES; j++) {
      WV.iron[j] = prim(world, "Iron", "BOX", v3(0.2f, 0.2f, 0.2f), 0xd06a30);
      t3_vec3 p = ly_iron(j);
      cw_node3d_set_position(WV.iron[j], v3(p.x, 0.19f, p.z));
      cw_node3d_set_rotation(WV.iron[j], v3(0, 0.3f * (rnd((uint32_t)j + 99) - 0.5f), 0));
    }
  }
  t3_release(edge);
  /* buildings: one node per space and industry, the owner's tint on a material of the space's own */
  t3_material *own = wo_vc_material(0.85f);
  t3_geometry *bgeo[WO_NIND];
  for (int i = 0; i < WO_NIND; i++) bgeo[i] = building_geometry(i);
  for (int k = 0; k < WO_NSLOT; k++) {
    WV.tint[k] = wo_vc_material(0.7f);
    for (int i = 0; i < WO_NIND; i++) {
      if (!(WO_SLOT_MASK[k] & (1 << i))) continue;
      WV.bld[k][i] = two_tone(world, "Building", bgeo[i], own, WV.tint[k]);
      show(WV.bld[k][i], false);
    }
    for (int c = 0; c < WO_CUBES; c++) WV.cube[k][c] = prim(world, "Cube", "BOX", v3(0.075f, 0.075f, 0.075f), 0x2e2e32);
    for (int p = 0; p < WO_PUFFS; p++) {
      WV.puff[k][p] = prim(world, "Smoke", "SPHERE", v3(0.1f, 0.1f, 0.1f), 0x8e8984);
      cw_node_set(WV.puff[k][p], "cast_shadow", cw_val_bool(false));
    }
    WV.sh_owner[k] = -1;
  }
  /* ghosts: a see-through building of each industry, a boat and a train */
  for (int i = 0; i < WO_NIND; i++) {
    WV.ghost_bld[i] = cw_node_new("Node3D", "GhostBuilding");
    cw_node_add_child(world, WV.ghost_bld[i]);
    WV.ghost_mat[i] = wo_vc_material(0.7f);
    two_tone(WV.ghost_bld[i], "Ghost", bgeo[i], own, WV.ghost_mat[i]);
    if (bk_ghost_set(WV.ghost_bld[i], 0.5f) != 1) CW_FATAL("worsted: the ghost building has no mesh");
    show(WV.ghost_bld[i], false);
  }
  for (int i = 0; i < WO_NIND; i++) t3_release(bgeo[i]);
  t3_geometry *boat = boat_geometry(), *train = train_geometry();
  for (int l = 0; l < WO_NLINE; l++) {
    WV.boat_mat[l] = wo_vc_material(0.7f);
    WV.train_mat[l] = wo_vc_material(0.6f);
    WV.boat[l] = two_tone(world, "Boat", boat, own, WV.boat_mat[l]);
    WV.train[l] = two_tone(world, "Train", train, own, WV.train_mat[l]);
    show(WV.boat[l], false), show(WV.train[l], false);
    WV.ribbon[l] = prim(world, "Ribbon", "BOX", v3(1, 0.008f, 0.075f), 0xffffff);
    cw_node_set(WV.ribbon[l], "cast_shadow", cw_val_bool(false));
    WV.sh_link[l] = -1;
  }
  WV.ghost_boat = cw_node_new("Node3D", "GhostBoat");
  cw_node_add_child(world, WV.ghost_boat);
  WV.ghost_mat[WO_NIND] = wo_vc_material(0.7f);
  two_tone(WV.ghost_boat, "Ghost", boat, own, WV.ghost_mat[WO_NIND]);
  bk_ghost_set(WV.ghost_boat, 0.5f);
  show(WV.ghost_boat, false);
  WV.ghost_train = cw_node_new("Node3D", "GhostTrain");
  cw_node_add_child(world, WV.ghost_train);
  WV.ghost_mat[WO_NIND + 1] = wo_vc_material(0.6f);
  two_tone(WV.ghost_train, "Ghost", train, own, WV.ghost_mat[WO_NIND + 1]);
  bk_ghost_set(WV.ghost_train, 0.5f);
  show(WV.ghost_train, false);
  t3_release(boat), t3_release(train), t3_release(own);
  /* the outside markets: a tile per space, and the barrel beside it */
  for (int m = 0; m < WO_NMSLOT; m++) {
    WV.mtile[m] = bk_card_new(world, "MarketTile", &(bk_card_desc){ .width = 0.54f, .height = 0.54f, .thickness = 0.03f, .corner = 0.05f,
                                                                    .front = WO_FACE_MT0, .back = -1, .face_px = 192, .edge = { 0.35f, 0.2f, 0.15f, 1 } });
    show(WV.mtile[m], false);
    WV.sh_mtile[m] = -2;
    WV.mbarrel[m] = prim(world, "Barrel", "CYLINDER", v3(0.13f, 0.17f, 0.13f), 0x9a6430);
  }
  /* the player's industry board, the hand, the plaques */
  for (int i = 0; i < WO_NIND; i++) {
    WV.mat[i] = bk_card_new(world, "Tile", &(bk_card_desc){ .width = 1.38f, .height = 1.66f, .thickness = 0.05f, .corner = 0.08f,
                                                            .front = WO_FACE_TILE0 + i * 8, .back = -1, .face_px = 256, .edge = { 0.25f, 0.18f, 0.12f, 1 } });
    WV.mat_face[i] = -1;
    cw_node3d_set_position(WV.mat[i], ly_mat(i));
    /* a glow in the seat's colour under a tile that may be developed now */
    WV.mat_glow[i] = prim(world, "TileGlow", "BOX", v3(1.52f, 0.02f, 1.8f), 0xffffff);
    cw_node_set(WV.mat_glow[i], "cast_shadow", cw_val_bool(false));
  }
  for (int j = 0; j < LY_HAND_SLOTS; j++) {
    WV.hand[j] = bk_card_new(world, "Card", &(bk_card_desc){ .width = LY_CARD_W, .height = LY_CARD_H, .thickness = 0.02f, .corner = 0.1f,
                                                             .front = WO_FACE_CARD0, .back = -1, .face_px = 400 }); /* (at 4K a hand card spans about 300 px) */
    WV.hand_face[j] = -1;
    show(WV.hand[j], false);
    /* a glow in the seat's colour under a card that may be played now */
    WV.hand_glow[j] = prim(world, "CardGlow", "BOX", v3(LY_CARD_W + 0.16f, 0.02f, LY_CARD_H + 0.16f), 0xffffff);
    cw_node_set(WV.hand_glow[j], "cast_shadow", cw_val_bool(false));
  }
  for (int i = 0; i < LY_BTNS; i++) {
    WV.plaque[i] = bk_card_new(world, "Plaque", &(bk_card_desc){ .width = 2.15f, .height = 0.9f, .thickness = 0.05f, .corner = 0.1f,
                                                                 .front = WO_FACE_BTN0 + i, .back = -1, .face_px = 256, .edge = { 0.3f, 0.2f, 0.12f, 1 } });
    show(WV.plaque[i], false);
  }
  /* hint rings round the lit board targets */
  {
    wo_gb *hb = wo_gb_new();
    wo_gb_ring(hb, v3(0, 0, 0), 0.15f, 0.19f, 24, 0, 0.004f, 0xffffff);
    t3_geometry *hg = wo_gb_geometry(hb);
    wo_gb_free(hb);
    for (int t = 0; t < LY_T_MAT0; t++) {
      WV.hint_mat[t] = wo_vc_material(0.6f);
      WV.hint[t] = mesh_node(world, "Hint", hg, WV.hint_mat[t], false, false);
      show(WV.hint[t], false);
    }
    t3_release(hg);
  }
  WV.marker = cw_node_new("MeshInstance3D", "Marker");
  cw_node_add_child(world, WV.marker);
  cw_node_set(WV.marker, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(WV.marker, "size", cw_val_vec3(0.52f, 0.014f, 0.52f));
  cw_node_set(WV.marker, "layers", cw_val_int(2));
  WV.pointer = cw_node_new("MeshInstance3D", "Pointer");
  cw_node_add_child(world, WV.pointer);
  cw_node_set(WV.pointer, "primitive", cw_val_enum("SPHERE"));
  cw_node_set(WV.pointer, "size", cw_val_vec3(0.24f, 0.24f, 0.24f));
  cw_node_set(WV.pointer, "layers", cw_val_int(2));
  /* the camera: the map with the price board, the player's board and the plaques to its right, the hand in front; the
   * seat panels cover the table to its left */
  cw_node3d_set_position(cam, v3(0.35f, 22.6f, 16.4f));
  cw_node3d_look_at(cam, v3(0.35f, 0, 2.55f), v3(0, 1, 0));
  bk_deltas_init(&WV.deltas);
  WV.deltas.rise = 0.03f;
}

void wo_view_start(void) {
  const wo_state *s = wo_game_state(WV.g);
  for (int k = 0; k < WO_NSLOT; k++) {
    for (int i = 0; i < WO_NIND; i++) if (cw_node_valid(WV.bld[k][i])) show(WV.bld[k][i], false);
    for (int c = 0; c < WO_CUBES; c++) show(WV.cube[k][c], false);
    for (int p = 0; p < WO_PUFFS; p++) show(WV.puff[k][p], false);
    WV.sh_owner[k] = -1, WV.land[k] = 1;
  }
  for (int l = 0; l < WO_NLINE; l++) WV.sh_link[l] = -1, show(WV.boat[l], false), show(WV.train[l], false), show(WV.ribbon[l], false);
  for (int m = 0; m < WO_NMSLOT; m++) WV.sh_mtile[m] = -2;
  for (int p = 0; p < WO_MAX_P; p++) bk_counter_init(&WV.vp[p], s->p[p].vp), bk_counter_init(&WV.money[p], s->p[p].money);
  WV.event[0] = 0, WV.event_seat = -1, WV.event_age = 99;
  WV.last_decisions = s->decisions;
  WV.last_era = s->era;
  WV.era_banner = 0;
  SNDW.turn = bk_match_turn(WV.g->match), SNDW.cursor = -1, SNDW.laid_for = -1, SNDW.over = false, SNDW.era = s->era;
}

const wo_view_stats *wo_view_stats_get(void) { return &WV.stats; }

/* ── per frame ─────────────────────────────────────────────────────── */
static float ease_out_back(float t) {
  const float c1 = 1.5f, c3 = c1 + 1;
  float u = t - 1;
  return 1 + c3 * u * u * u + c1 * u * u;
}
static float lvl_scale(int lvl) { return 1.12f + 0.06f * (float)lvl; }

static void sync_buildings(float dt) {
  const wo_state *s = wo_game_state(WV.g);
  float now = (float)cw_time();
  int knocks = 0;
  for (int k = 0; k < WO_NSLOT; k++) {
    int o = s->slot_owner[k], ind = s->slot_ind[k], lv = s->slot_lvl[k];
    if (o != WV.sh_owner[k] || (o >= 0 && (ind != WV.sh_ind[k] || lv != WV.sh_lvl[k]))) {
      for (int i = 0; i < WO_NIND; i++) if (cw_node_valid(WV.bld[k][i])) show(WV.bld[k][i], false);
      WV.sh_owner[k] = (int8_t)o, WV.sh_ind[k] = (int8_t)ind, WV.sh_lvl[k] = (int8_t)lv, WV.sh_flip[k] = 0;
      if (o >= 0) {
        tint(WV.tint[k], o);
        show(WV.bld[k][ind], true);
        WV.land[k] = 0;
      }
    }
    if (o < 0) {
      for (int c = 0; c < WO_CUBES; c++) show(WV.cube[k][c], false);
      for (int p = 0; p < WO_PUFFS; p++) show(WV.puff[k][p], false);
      continue;
    }
    /* settling: dropped from above, a small squash as it lands */
    float t0 = WV.land[k];
    WV.land[k] = clampf(WV.land[k] + dt / 0.5f, 0, 1);
    if (t0 < 1 && WV.land[k] >= 1) {
      WV.stats.buildings_landed++;
      if (!knocks++) wo_sound_play(WO_SND_BUILD, 0.6f, 0.94f + 0.12f * rnd((uint32_t)k));
    }
    float e = ease_out_back(WV.land[k]), sc = lvl_scale(lv);
    t3_vec3 at = ly_slot(k);
    cw_node n = WV.bld[k][ind];
    cw_node3d_set_position(n, v3(at.x, at.y + 0.9f * (1 - e) * (1 - WV.land[k]), at.z));
    float sq = WV.land[k] > 0.8f && WV.land[k] < 1 ? 1 - 0.12f * sinf((WV.land[k] - 0.8f) / 0.2f * 3.14159f) : 1;
    cw_node3d_set_scale(n, v3(sc * (1 + (1 - sq) * 0.5f), sc * sq, sc * (1 + (1 - sq) * 0.5f)));
    /* a flipped tile: its owner's colour glows warmer, and its chimney smokes */
    bool fl = s->slot_flip[k];
    if (fl != WV.sh_flip[k]) {
      WV.sh_flip[k] = fl;
      WV.tint[k]->emissive_intensity = fl ? 0.32f : 0.12f;
    }
    for (int p = 0; p < WO_PUFFS; p++) {
      bool on = fl && WV.land[k] >= 1;
      show(WV.puff[k][p], on);
      if (!on) continue;
      /* a slow plume: each puff rises from the chimney top, swells, drifts east with the wind and thins away */
      float ph = fmodf(now * 0.3f + (float)p / WO_PUFFS + rnd((uint32_t)k * 7u), 1.0f);
      t3_vec3 c = CHIMNEY[ind];
      float r = 0.07f + 0.17f * ph;
      cw_node3d_set_position(WV.puff[k][p], v3(at.x + c.x * sc + 0.3f * ph * ph, at.y + c.y * sc + 0.05f + 0.85f * ph, at.z + c.z * sc - 0.08f * ph));
      cw_node3d_set_scale(WV.puff[k][p], v3(r / 0.1f, r * 0.85f / 0.1f, r / 0.1f));
      cw_node_set(WV.puff[k][p], "opacity", cw_val_float(0.7f * fminf(1.0f, ph / 0.15f) * (1 - ph)));
      if (p == 0 && ph < 0.02f) WV.stats.smoke_puffs++;
    }
    /* cubes and barrels on the tile, in a row along its front */
    int res = s->slot_res[k];
    for (int c = 0; c < WO_CUBES; c++) {
      bool on = c < res;
      show(WV.cube[k][c], on);
      if (!on) continue;
      uint32_t col = ind == WO_COAL ? 0x2e2e32 : ind == WO_IRON ? 0xd06a30 : 0x9a6430;
      prim_color(WV.cube[k][c], col, ind == WO_IRON ? 0.1f : 0.02f);
      cw_node_set(WV.cube[k][c], "primitive", cw_val_enum(ind == WO_BREW ? "CYLINDER" : "BOX"));
      float cx = at.x - 0.2f + 0.08f * (float)(c % 6), cz = at.z + 0.23f;
      cw_node3d_set_position(WV.cube[k][c], v3(cx, at.y + 0.06f, cz));
    }
  }
}

/* a line's ends at its blocks' edges, its direction and the side its canal or railway is drawn on */
static void line_geom(int l, bool canal_side, t3_vec3 *a, t3_vec3 *b) {
  const wo_line_def *d = &WO_LINES[l];
  float ax = WO_PLACES[d->a].x, az = WO_PLACES[d->a].z, bx = WO_PLACES[d->b].x, bz = WO_PLACES[d->b].z;
  float L = hypotf(bx - ax, bz - az), ux = (bx - ax) / L, uz = (bz - az) / L;
  float wa, ha, wb, hb;
  wo_block_size(d->a, &wa, &ha), wo_block_size(d->b, &wb, &hb);
  /* leave each block: the distance along the line to its box's edge */
  float ta = fminf(fabsf(ux) > 1e-4f ? (wa / 2 + 0.08f) / fabsf(ux) : 1e9f, fabsf(uz) > 1e-4f ? (ha / 2 + 0.08f) / fabsf(uz) : 1e9f);
  float tb = fminf(fabsf(ux) > 1e-4f ? (wb / 2 + 0.08f) / fabsf(ux) : 1e9f, fabsf(uz) > 1e-4f ? (hb / 2 + 0.08f) / fabsf(uz) : 1e9f);
  float off = d->canal && d->rail ? (canal_side ? 0.096f : -0.096f) : 0;
  float nx = -uz, nz = ux;
  *a = v3(ax + ux * ta + nx * off, LY_BOARD_Y, az + uz * ta + nz * off);
  *b = v3(bx - ux * tb + nx * off, LY_BOARD_Y, bz - uz * tb + nz * off);
}
static void place_on_line(cw_node n, int l, bool canal, float lift, float t) {
  t3_vec3 a, b;
  line_geom(l, canal, &a, &b);
  float yaw = -atan2f(b.z - a.z, b.x - a.x);
  t3_vec3 m = v3((a.x + b.x) * 0.5f, LY_BOARD_Y + lift, (a.z + b.z) * 0.5f);
  (void)t;
  cw_node3d_set_position(n, m);
  cw_node3d_set_rotation(n, v3(0, yaw, 0));
}

static void sync_links(float dt) {
  const wo_state *s = wo_game_state(WV.g);
  int sounds = 0;
  for (int l = 0; l < WO_NLINE; l++) {
    int o = s->link[l];
    bool canal = s->era == 0;
    if (o != WV.sh_link[l]) {
      WV.sh_link[l] = (int8_t)o;
      show(WV.boat[l], false), show(WV.train[l], false), show(WV.ribbon[l], false);
      if (o >= 0) {
        tint(canal ? WV.boat_mat[l] : WV.train_mat[l], o);
        WV.link_t[l] = 0;
        if (!sounds++) wo_sound_play(canal ? WO_SND_CANAL : WO_SND_RAIL, 0.5f, 1);
      }
    }
    if (o < 0) continue;
    float t0 = WV.link_t[l];
    WV.link_t[l] = clampf(WV.link_t[l] + dt / 0.7f, 0, 1);
    if (t0 < 1 && WV.link_t[l] >= 1) WV.stats.links_landed++;
    /* the ribbon grows from the first town to the second */
    t3_vec3 a, b;
    line_geom(l, canal, &a, &b);
    float u = WV.link_t[l] * WV.link_t[l] * (3 - 2 * WV.link_t[l]);
    t3_vec3 e = v3(a.x + (b.x - a.x) * u, LY_BOARD_Y, a.z + (b.z - a.z) * u);
    float len = hypotf(e.x - a.x, e.z - a.z);
    cw_node r = WV.ribbon[l];
    show(r, len > 0.01f);
    prim_color(r, WO_SEAT_RGB[o], 0.18f);
    cw_node3d_set_position(r, v3((a.x + e.x) * 0.5f, LY_BOARD_Y + 0.006f, (a.z + e.z) * 0.5f));
    cw_node3d_set_rotation(r, v3(0, -atan2f(b.z - a.z, b.x - a.x), 0));
    cw_node3d_set_scale(r, v3(len > 0.01f ? len : 0.01f, 1, canal ? 1.4f : 1.0f));
    cw_node piece = canal ? WV.boat[l] : WV.train[l];
    show(piece, true);
    /* a boat rides the water a little (a slow swell, its own phase) */
    float bob = canal && u >= 1 ? 0.012f * sinf((float)cw_time() * 1.3f + (float)l * 1.7f) : 0;
    place_on_line(piece, l, canal, 0.6f * (1 - u) * (1 - u) + bob, u);
  }
}

static void sync_markets(void) {
  const wo_state *s = wo_game_state(WV.g);
  for (int m = 0; m < WO_NMSLOT; m++) {
    int t = s->mtile[m];
    if (t != WV.sh_mtile[m]) {
      WV.sh_mtile[m] = (int8_t)t;
      bool on = t > WO_MT_BLANK;
      show(WV.mtile[m], on);
      if (on) bk_card_set_front(WV.mtile[m], WO_FACE_MT0 + t);
      t3_vec3 p = ly_mslot(m);
      cw_node3d_set_position(WV.mtile[m], v3(p.x, LY_BOARD_Y + 0.02f, p.z - 0.04f));
    }
    show(WV.mbarrel[m], s->mbeer[m] > 0);
    t3_vec3 p = ly_mslot(m);
    cw_node3d_set_position(WV.mbarrel[m], v3(p.x + 0.2f, LY_BOARD_Y + 0.1f, p.z + 0.22f));
  }
  for (int j = 0; j < WO_COAL_SPACES; j++) show(WV.coal[j], j >= WO_COAL_SPACES - s->coal_mkt);
  for (int j = 0; j < WO_IRON_SPACES; j++) show(WV.iron[j], j >= WO_IRON_SPACES - s->iron_mkt);
}

/* the player's board and hand show the seat to move (the last seat that moved at the end) */
static void sync_player(float dt) {
  const wo_state *s = wo_game_state(WV.g);
  bool over = bk_match_over(WV.g->match);
  int seat = over ? s->cur : bk_match_turn(WV.g->match);
  int turn = seat;
  for (int i = 0; i < WO_NIND; i++) {
    int lv = wo_lowest_level(s, seat, i);
    int face = lv < 0 ? WO_FACE_GONE0 + i : WO_FACE_TILE0 + i * 8 + lv;
    if (face != WV.mat_face[i]) bk_card_set_front(WV.mat[i], face), WV.mat_face[i] = face;
    float glow = !over ? bk_select_glow(WV.g->sel, turn, LY_T_MAT0 + i) : 0;
    bool lit = !over && WV.g->tmove[LY_T_MAT0 + i] != BK_MOVE_NONE;
    t3_vec3 p = ly_mat(i);
    float lift = 0.02f + (lit ? 0.1f : 0) + 0.12f * glow;
    cw_node3d_set_position(WV.mat[i], v3(p.x, p.y + lift, p.z));
    cw_node3d_set_rotation(WV.mat[i], v3(-0.25f, 0, 0));
    show(WV.mat_glow[i], lit);
    if (lit) {
      cw_node3d_set_position(WV.mat_glow[i], v3(p.x, p.y + lift - 0.04f, p.z + 0.01f));
      cw_node3d_set_rotation(WV.mat_glow[i], v3(-0.25f, 0, 0));
      prim_color(WV.mat_glow[i], WO_SEAT_RGB[turn], 0.5f + 0.25f * glow);
    }
  }
  /* the hand: one card a kind (copies stack, a little apart), lifted when lit or under the cursor */
  int shown = 0;
  for (int j = 0; j < LY_HAND_SLOTS; j++) {
    int card = -1;
    for (int c = 0; c < WO_NCARD; c++)
      if (WV.g->hand_slot[c] == j) card = c;
    bool on = card >= 0 && WV.g->hand_seat >= 0;
    show(WV.hand[j], on);
    show(WV.hand_glow[j], false);
    if (!on) continue;
    shown++;
    int face = wo_card_face(card);
    if (face != WV.hand_face[j]) bk_card_set_front(WV.hand[j], face), WV.hand_face[j] = face;
    bool lit = WV.g->tmove[LY_T_CARD0 + card] != BK_MOVE_NONE;
    float glow = !over && turn >= 0 ? bk_select_glow(WV.g->sel, turn, LY_T_CARD0 + card) : 0;
    float want = (lit ? 0.18f : 0) + 0.3f * glow;
    WV.hand_lift[j] += (want - WV.hand_lift[j]) * clampf(dt * 10, 0, 1);
    t3_vec3 p = ly_hand(j);
    cw_node3d_set_position(WV.hand[j], v3(p.x, p.y + WV.hand_lift[j], p.z - WV.hand_lift[j] * 0.8f));
    cw_node3d_set_rotation(WV.hand[j], v3(-0.55f, 0, 0));
    if (lit && turn >= 0) {
      show(WV.hand_glow[j], true);
      cw_node3d_set_position(WV.hand_glow[j], v3(p.x, p.y + WV.hand_lift[j] - 0.03f, p.z - WV.hand_lift[j] * 0.8f + 0.01f));
      cw_node3d_set_rotation(WV.hand_glow[j], v3(-0.55f, 0, 0));
      prim_color(WV.hand_glow[j], WO_SEAT_RGB[turn], 0.5f + 0.25f * glow);
    }
  }
  if (shown) WV.stats.cards_shown++;
}

static void sync_targets(void) {
  const wo_state *s = wo_game_state(WV.g);
  int turn = bk_match_over(WV.g->match) ? -1 : bk_match_turn(WV.g->match);
  bool over = bk_match_over(WV.g->match);
  float now = (float)cw_time();
  cw_color tc = turn >= 0 ? cw_hex((WO_SEAT_RGB[turn] << 8) | 0xff) : cw_hex(0xffffffff);
  for (int i = 0; i < LY_BTNS; i++) {
    int t = LY_T_BTN0 + i;
    bool on = !over && WV.g->tmove[t] != BK_MOVE_NONE;
    show(WV.plaque[i], on);
    if (!on) continue;
    float glow = turn >= 0 ? bk_select_glow(WV.g->sel, turn, t) : 0;
    t3_vec3 at = ly_button(i);
    at.y += 0.1f * glow;
    float sc = 1 + 0.08f * glow;
    cw_node3d_set_position(WV.plaque[i], at);
    cw_node3d_set_scale(WV.plaque[i], v3(sc, sc, sc));
    cw_node3d_set_rotation(WV.plaque[i], v3(-0.35f, 0, 0));
  }
  /* rings round every lit board target while a person chooses: a slow swell, never a flash */
  bool person_turn = turn >= 0 && !over && !wo_game_is_cpu(WV.g, turn) && !WV.g->help_open;
  float sw = 1.0f + 0.07f * (0.5f + 0.5f * sinf(now * 2.4f));
  for (int t = 0; t < LY_T_MAT0; t++) {
    bool lit = person_turn && WV.g->tmove[t] != BK_MOVE_NONE;
    show(WV.hint[t], lit);
    if (!lit) continue;
    t3_vec3 p = WV.g->tpos[t];
    cw_node3d_set_position(WV.hint[t], v3(p.x, LY_BOARD_Y + 0.003f, p.z));
    float sc = (t < LY_T_SELL0 ? (ly_dual((t - LY_T_BUILD0) / 2) ? 0.85f : 1.25f) : t < LY_T_LINK0 ? 1.5f : t >= LY_T_MKT0 ? 1.7f : 1.2f) * sw;
    cw_node3d_set_scale(WV.hint[t], v3(sc, 1, sc));
    WV.hint_mat[t]->color = wo_lin(WO_SEAT_RGB[turn]);
    WV.hint_mat[t]->emissive = wo_lin(WO_SEAT_RGB[turn]);
    WV.hint_mat[t]->emissive_intensity = 0.4f;
  }
  /* the cursor and the ghost of what a confirm would do */
  int tg = turn >= 0 ? bk_select_target(WV.g->sel, turn) : -1;
  bool person = turn >= 0 && !wo_game_is_cpu(WV.g, turn);
  bool on = tg >= 0 && WV.g->tmove[tg] != BK_MOVE_NONE && !(WV.g->help_open && person);
  bool board_target = on && tg < LY_T_MAT0;
  show(WV.marker, board_target);
  show(WV.pointer, on);
  for (int i = 0; i < WO_NIND; i++) show(WV.ghost_bld[i], false);
  show(WV.ghost_boat, false), show(WV.ghost_train, false);
  if (!on) return;
  t3_vec3 at = WV.g->tpos[tg];
  float bob = 0.04f * sinf(now * 2.2f);
  cw_node3d_set_position(WV.marker, v3(at.x, LY_BOARD_Y + 0.006f, at.z));
  cw_node_set(WV.marker, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(WV.marker, "emissive", cw_val_color(tc.r * 0.5f, tc.g * 0.5f, tc.b * 0.5f, 1));
  float py = tg >= LY_T_CARD0 && tg < LY_T_BTN0 ? 1.5f : tg >= LY_T_MAT0 ? 0.8f : 0.85f;
  cw_node3d_set_position(WV.pointer, v3(at.x, at.y + py + bob, at.z));
  cw_node_set(WV.pointer, "color", cw_val_color(tc.r, tc.g, tc.b, 1));
  cw_node_set(WV.pointer, "emissive", cw_val_color(tc.r * 0.9f, tc.g * 0.9f, tc.b * 0.9f, 1));
  cw_node_set(WV.marker, "emissive", cw_val_color(0.6f + tc.r * 0.4f, 0.6f + tc.g * 0.4f, 0.6f + tc.b * 0.4f, 1)); /* a bright ring, the seat's tint */
  bk_move m = WV.g->tmove[tg];
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  if (k == WO_MV_BUILD) {
    int lv = wo_lowest_level(s, turn, b);
    float sc = lvl_scale(lv < 0 ? 0 : lv);
    t3_vec3 p = ly_slot(a);
    p.y += s->slot_owner[a] >= 0 ? 0.3f : 0;
    cw_node3d_set_position(WV.ghost_bld[b], p);
    cw_node3d_set_scale(WV.ghost_bld[b], v3(sc, sc, sc));
    tint(WV.ghost_mat[b], turn);
    show(WV.ghost_bld[b], true);
    WV.stats.ghost_shown++;
  } else if (k == WO_MV_LINK) {
    bool canal = s->era == 0;
    cw_node gn = canal ? WV.ghost_boat : WV.ghost_train;
    tint(WV.ghost_mat[canal ? WO_NIND : WO_NIND + 1], turn);
    place_on_line(gn, a, canal, 0.05f, 1);
    show(gn, true);
    WV.stats.ghost_shown++;
  }
}

static void sync_scores(float dt) {
  const wo_state *s = wo_game_state(WV.g);
  for (int p = 0; p < s->players; p++) {
    if (s->p[p].vp != WV.vp[p].target) {
      int d = s->p[p].vp - WV.vp[p].target;
      bk_counter_set(&WV.vp[p], s->p[p].vp);
      if (d) bk_deltas_add(&WV.deltas, wo_hud_panel_point(p), d, cw_hex((WO_SEAT_RGB[p] << 8) | 0xff));
      if (d > 0) wo_sound_play(WO_SND_COIN, 0.35f, 1.1f);
    }
    if (s->p[p].money != WV.money[p].target) bk_counter_set(&WV.money[p], s->p[p].money);
    bk_counter_update(&WV.vp[p], dt);
    bk_counter_update(&WV.money[p], dt);
  }
  if (s->decisions != WV.last_decisions) {
    WV.last_decisions = s->decisions;
    if (s->last_kind != WO_MV_CARD) {
      wo_event_words(s, WV.event, sizeof WV.event);
      WV.event_seat = s->last_seat;
      WV.event_age = 0;
    }
    switch (s->last_kind) {
    case WO_MV_CARD: wo_sound_play(WO_SND_CARD, 0.45f, 1); break;
    case WO_MV_SELL:
    case WO_MV_MARKET: if (s->phase != WO_PH_SELLM) wo_sound_play(WO_SND_SELL, 0.5f, 1); break;
    case WO_MV_DEVELOP:
    case WO_MV_FREEDEV: wo_sound_play(WO_SND_DEVELOP, 0.5f, 1); break;
    case WO_MV_LOAN: wo_sound_play(WO_SND_LOAN, 0.5f, 1); break;
    case WO_MV_SCOUT:
    case WO_MV_PASS:
    case WO_MV_STOP: wo_sound_play(WO_SND_CONFIRM, 0.5f, 1); break;
    default: break;
    }
  }
  if (s->era != WV.last_era) WV.last_era = s->era, WV.era_banner = 0.001f;
  if (WV.era_banner > 0) WV.era_banner += dt;
  if (WV.era_banner > 4.5f) WV.era_banner = 0;
  WV.event_age += dt;
}

static void sync_sound(void) {
  int turn = bk_match_over(WV.g->match) ? -1 : bk_match_turn(WV.g->match);
  bool over = bk_match_over(WV.g->match);
  const wo_state *s = wo_game_state(WV.g);
  if ((over && !SNDW.over) || s->era != SNDW.era) wo_sound_play(WO_SND_ERA, 0.55f, 1);
  else if (!over && turn >= 0 && turn != SNDW.turn) wo_sound_play(WO_SND_TURN, wo_game_is_cpu(WV.g, turn) ? 0.26f : 0.4f, 1);
  int cur = turn >= 0 && !over && !wo_game_is_cpu(WV.g, turn) && !WV.g->help_open ? bk_select_target(WV.g->sel, turn) : -1;
  if (cur >= 0 && SNDW.cursor >= 0 && cur != SNDW.cursor && SNDW.laid_for == WV.g->targets_for) wo_sound_play(WO_SND_PICK, 0.35f, 1);
  SNDW.turn = turn, SNDW.over = over, SNDW.cursor = cur, SNDW.laid_for = WV.g->targets_for, SNDW.era = s->era;
}

void wo_view_update(float dt) {
  sync_aniso();
  if (!WV.g->match) return;
  sync_sound();
  sync_buildings(dt);
  sync_links(dt);
  sync_markets();
  sync_player(dt);
  sync_targets();
  sync_scores(dt);
  bk_deltas_update(&WV.deltas, dt);
  bk_select_update(WV.g->sel, dt);
}
