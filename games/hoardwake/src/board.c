/* Hoardwake: the table in 3D. See board.h. */
#include "board.h"

#include <math.h>
#include <stdio.h>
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
  return t;
}

uint32_t hb_gem_rgb(int v) {
  return v <= 5 ? 0x7ad0f0 : v <= 7 ? 0x6ae090 : v <= 10 ? 0x40c8a8 : v <= 15 ? 0xb070f0 : v <= 20 ? 0xf05a8a : v <= 25 ? 0xf0a030 : 0xf04030;
}

cw_node hb_burglar(cw_node parent, const char *name, uint32_t rgb) {
  static t3_geometry *cloak, *head, *hood, *base;
  if (!cloak) {
    t3_vec2 prof[] = { { 0.0f, 0.0f }, { 0.24f, 0.0f }, { 0.25f, 0.05f }, { 0.19f, 0.12f }, { 0.15f, 0.36f }, { 0.12f, 0.5f }, { 0.06f, 0.56f }, { 0.0f, 0.57f } };
    cloak = t3_lathe_geometry_new(prof, 8, 24, 0, 6.2832f);
    head = t3_sphere_geometry_new(0.1f, 18, 12);
    hood = t3_cone_geometry_new(0.15f, 0.28f, 20, 1, false);
    base = t3_cylinder_geometry_new(0.27f, 0.29f, 0.05f, 28, 1, false);
  }
  t3_material *m = matte(rgb, 0.8f), *dark = matte(0x2a2420, 0.85f), *skin = matte(0xd8a888, 0.6f);
  cw_node g = hb_group(parent, name);
  hb_mesh_node(g, "Base", base, m, true, true);
  at(hb_mesh_node(g, "Cloak", cloak, m, true, true), 0, 0.03f, 0);
  at(hb_mesh_node(g, "Face", head, skin, true, true), 0, 0.6f, 0.02f);
  at(hb_mesh_node(g, "Hood", hood, dark, true, true), 0, 0.72f, -0.02f);
  t3_release(m), t3_release(dark), t3_release(skin);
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

/* crystals: a cluster of pale prisms */
static void crystals(cw_node parent, t3_vec3 c, t3_material *m) {
  static t3_geometry *prism;
  if (!prism) prism = t3_cylinder_geometry_new(0.0f, 0.09f, 0.55f, 6, 1, false);
  static const float K[5][4] = { { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.22f, 0.1f, 0.7f, 0.35f }, { -0.2f, 0.14f, 0.75f, -0.4f }, { 0.08f, -0.22f, 0.6f, 0.25f }, { -0.12f, -0.18f, 0.55f, -0.3f } };
  for (int i = 0; i < 5; i++) {
    cw_node n = hb_mesh_node(parent, "Crystal", prism, m, true, false);
    float s = K[i][2];
    cw_node3d_set_scale(n, v3(s, s, s));
    cw_node3d_set_rotation(n, v3(K[i][3] * 0.6f, 0, K[i][3]));
    at(n, c.x + 0.42f + K[i][0], c.y + 0.27f * s, c.z - 0.36f + K[i][1]);
  }
}

static void lantern(cw_node parent, t3_vec3 c, t3_material *post, t3_material *light) {
  static t3_geometry *pole, *lamp, *roof;
  if (!pole) {
    pole = t3_cylinder_geometry_new(0.025f, 0.03f, 0.7f, 8, 1, false);
    lamp = t3_box_geometry_new(0.18f, 0.22f, 0.18f, 1, 1, 1);
    roof = t3_cone_geometry_new(0.16f, 0.12f, 4, 1, false);
  }
  at(hb_mesh_node(parent, "Pole", pole, post, true, false), c.x + 0.45f, c.y + 0.35f, c.z - 0.35f);
  at(hb_mesh_node(parent, "Lamp", lamp, light, false, false), c.x + 0.45f, c.y + 0.78f, c.z - 0.35f);
  cw_node r = at(hb_mesh_node(parent, "Roof", roof, post, true, false), c.x + 0.45f, c.y + 0.95f, c.z - 0.35f);
  cw_node3d_set_rotation(r, v3(0, 0.785f, 0));
}

static cw_node chest(cw_node parent, t3_vec3 c, t3_material *wood, t3_material *brass) {
  static t3_geometry *body, *lid, *band;
  if (!body) {
    body = t3_box_geometry_new(0.34f, 0.18f, 0.22f, 1, 1, 1);
    lid = t3_cylinder_geometry_new(0.11f, 0.11f, 0.34f, 12, 1, false);
    band = t3_box_geometry_new(0.36f, 0.04f, 0.24f, 1, 1, 1);
  }
  cw_node g = hb_group(parent, "Chest");
  at(g, c.x + 0.4f, c.y, c.z - 0.38f);
  cw_node3d_set_rotation(g, v3(0, 0.3f, 0));
  at(hb_mesh_node(g, "Body", body, wood, true, true), 0, 0.09f, 0);
  cw_node l = at(hb_mesh_node(g, "Lid", lid, wood, true, true), 0, 0.18f, 0);
  cw_node3d_set_rotation(l, v3(0, 0, 1.5708f));
  at(hb_mesh_node(g, "Band", band, brass, false, false), 0, 0.16f, 0);
  return g;
}

/* the gate out of the warren: a stone arch over the way out */
static void gate(cw_node parent) {
  t3_material *stone = matte(0x9a9080, 0.85f), *door = matte(0x1a1210, 0.9f);
  t3_vec3 c = ly_room(HW_OUTSIDE);
  cw_node g = hb_group(parent, "Gate");
  at(g, c.x + 0.55f, 0.12f, c.z - 0.55f);
  cw_node3d_set_rotation(g, v3(0, 0.75f, 0));
  t3_geometry *pillar = t3_box_geometry_new(0.32f, 1.3f, 0.36f, 1, 1, 1), *arch = t3_torus_geometry_new(0.62f, 0.17f, 10, 24, 3.14159f);
  t3_geometry *back = t3_box_geometry_new(1.1f, 1.2f, 0.08f, 1, 1, 1);
  at(hb_mesh_node(g, "Pillar", pillar, stone, true, true), -0.78f, 0.65f, 0);
  at(hb_mesh_node(g, "Pillar", pillar, stone, true, true), 0.78f, 0.65f, 0);
  at(hb_mesh_node(g, "Arch", arch, stone, true, true), 0, 1.3f, 0);
  at(hb_mesh_node(g, "Door", back, door, false, true), 0, 0.6f, -0.12f);
  t3_release(pillar), t3_release(arch), t3_release(back), t3_release(stone), t3_release(door);
}

/* the dragon: a long body coiled beyond the depths, wings folded, its head on its claws */
static void dragon(hb_board *b, cw_node parent) {
  t3_material *scale = matte(0x7a2418, 0.5f), *belly = matte(0xa8602a, 0.7f), *horn = matte(0xe0d4b8, 0.6f), *wing = matte(0x4a1612, 0.75f);
  t3_material *eye = glow(0xffd040, 0xffb020, 2.2f);
  cw_node g = hb_group(parent, "Dragon");
  b->dragon = g;
  b->dragon_at = v3(0.8f, 0, -10.9f);
  at(g, b->dragon_at.x, 0, b->dragon_at.z);
  t3_geometry *sph = t3_sphere_geometry_new(1, 24, 16), *cone = t3_cone_geometry_new(0.5f, 1, 12, 1, false);
  /* the body: a chain of spheres curling round */
  for (int i = 0; i < 14; i++) {
    float t = (float)i / 13.0f, a = -0.6f + t * 3.6f, r = 2.6f - t * 0.6f;
    float s = 1.05f - t * 0.6f;
    cw_node n = hb_mesh_node(g, "Coil", sph, i % 2 ? scale : scale, true, true);
    cw_node3d_set_scale(n, v3(s * 1.1f, s * 0.75f, s * 1.1f));
    at(n, cosf(a) * r * 1.5f, s * 0.6f, sinf(a) * r * 0.55f - 0.2f);
    if (i < 10) {
      cw_node sp = hb_mesh_node(g, "Spine", cone, horn, true, false);
      cw_node3d_set_scale(sp, v3(0.28f * s, 0.5f * s, 0.28f * s));
      at(sp, cosf(a) * r * 1.5f, s * 1.3f, sinf(a) * r * 0.55f - 0.2f);
    }
  }
  (void)belly;
  /* folded wings */
  for (int s = -1; s <= 1; s += 2) {
    cw_node w = hb_mesh_node(g, "Wing", cone, wing, true, true);
    cw_node3d_set_scale(w, v3(1.6f, 2.6f, 0.25f));
    cw_node3d_set_rotation(w, v3(0.2f, 0, (float)s * 1.15f));
    at(w, (float)s * 1.4f, 1.35f, -0.6f);
  }
  /* the head, resting toward the board, eyes half shut */
  cw_node h = hb_group(g, "Head");
  b->dragon_head = h;
  at(h, 3.3f, 0.55f, 1.0f);
  cw_node3d_set_scale(h, v3(1.5f, 1.5f, 1.5f));
  cw_node3d_set_rotation(h, v3(0, -0.5f, 0));
  cw_node sk = hb_mesh_node(h, "Skull", sph, scale, true, true);
  cw_node3d_set_scale(sk, v3(0.7f, 0.5f, 0.6f));
  cw_node sn = hb_mesh_node(h, "Snout", sph, scale, true, true);
  cw_node3d_set_scale(sn, v3(0.75f, 0.32f, 0.42f));
  at(sn, 0.75f, -0.08f, 0);
  for (int s = -1; s <= 1; s += 2) {
    cw_node hn = hb_mesh_node(h, "Horn", cone, horn, true, false);
    cw_node3d_set_scale(hn, v3(0.22f, 0.9f, 0.22f));
    cw_node3d_set_rotation(hn, v3((float)s * 0.3f, 0, 1.2f));
    at(hn, -0.55f, 0.35f, (float)s * 0.28f);
    cw_node e = hb_mesh_node(h, "Eye", sph, eye, false, false);
    cw_node3d_set_scale(e, v3(0.09f, 0.05f, 0.08f));
    at(e, 0.42f, 0.2f, (float)s * 0.33f);
  }
  t3_release(sph), t3_release(cone);
  t3_release(scale), t3_release(belly), t3_release(horn), t3_release(wing), t3_release(eye);
}

static void bag_and_tray(hb_board *b, cw_node parent) {
  /* the bag: a drawstring sack of dark cloth */
  t3_vec2 prof[] = { { 0.0f, 0.0f }, { 0.55f, 0.02f }, { 0.85f, 0.25f }, { 0.95f, 0.6f }, { 0.85f, 0.95f }, { 0.5f, 1.2f }, { 0.28f, 1.3f }, { 0.36f, 1.5f }, { 0.3f, 1.56f } };
  t3_geometry *sack = t3_lathe_geometry_new(prof, 9, 28, 0, 6.2832f);
  t3_material *cloth = matte(0x3a2a40, 0.95f), *cord = matte(0xc8a060, 0.8f);
  b->bag_at = v3(9.6f, 0, -10.2f);
  b->bag = hb_group(parent, "Bag");
  at(b->bag, b->bag_at.x, 0, b->bag_at.z);
  hb_mesh_node(b->bag, "Sack", sack, cloth, true, true);
  t3_geometry *ring = t3_torus_geometry_new(0.3f, 0.04f, 8, 20, 6.2832f);
  cw_node r = at(hb_mesh_node(b->bag, "Cord", ring, cord, true, false), 0, 1.32f, 0);
  cw_node3d_set_rotation(r, v3(1.5708f, 0, 0));
  t3_release(sack), t3_release(ring), t3_release(cloth), t3_release(cord);
  /* the noise tray: a shallow wooden tray the cubes are thrown into */
  t3_material *wood = matte(0x5a3a22, 0.75f), *felt = matte(0x2a3a2a, 0.95f);
  b->tray_at = v3(-9.0f, 0.12f, -10.0f);
  t3_geometry *floor = t3_box_geometry_new(4.2f, 0.1f, 1.9f, 1, 1, 1), *side = t3_box_geometry_new(4.4f, 0.26f, 0.12f, 1, 1, 1), *end = t3_box_geometry_new(0.12f, 0.26f, 1.9f, 1, 1, 1);
  at(hb_mesh_node(parent, "TrayFloor", floor, felt, false, true), b->tray_at.x, 0.05f, b->tray_at.z);
  at(hb_mesh_node(parent, "TraySide", side, wood, true, true), b->tray_at.x, 0.13f, b->tray_at.z - 1.0f);
  at(hb_mesh_node(parent, "TraySide", side, wood, true, true), b->tray_at.x, 0.13f, b->tray_at.z + 1.0f);
  at(hb_mesh_node(parent, "TrayEnd", end, wood, true, true), b->tray_at.x - 2.15f, 0.13f, b->tray_at.z);
  at(hb_mesh_node(parent, "TrayEnd", end, wood, true, true), b->tray_at.x + 2.15f, 0.13f, b->tray_at.z);
  b->spent_at = v3(6.2f, 0.1f, -9.9f);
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
  t3_geometry *tg = t3_plane_geometry_new(140, 110, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 12;
  }
  cw_node table = hb_mesh_node(b->root, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  at(table, 0, -0.2f, -10);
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
  /* props by room */
  t3_material *ice = glow(0xa8f0ff, 0x3ab8e8, 0.7f), *post = matte(0x2a2420, 0.7f), *light = glow(0xffe090, 0xffb040, 2.5f);
  t3_material *stone = matte(0x8a8070, 0.8f), *chest_wood = matte(0x6a4226, 0.75f), *brass = matte(0xd0a040, 0.5f);
  t3_geometry *pedestal = t3_cylinder_geometry_new(0.2f, 0.26f, 0.32f, 16, 1, false), *gemg = t3_octahedron_geometry_new(0.22f, 0);
  for (int r = 0; r < HW_ROOMS; r++) {
    t3_vec3 c = ly_room(r);
    c.y = 0.12f;
    cw_node pg = hb_group(b->root, "Props");
    at(pg, c.x, c.y, c.z);
    cw_node3d_set_scale(pg, v3(LY_PROP_S, LY_PROP_S, LY_PROP_S));
    t3_vec3 o = v3(0, 0, 0);
    switch (HW_ROOM[r].kind) {
    case RM_CRYSTAL: crystals(pg, o, ice); break;
    case RM_SHOP: lantern(pg, o, post, light); break;
    case RM_TREASURE: {
      at(hb_mesh_node(pg, "Pedestal", pedestal, stone, true, true), 0.42f, 0.16f, -0.34f);
      uint32_t rgb = hb_gem_rgb(HW_ROOM[r].value);
      t3_material *gm = glow(rgb, rgb, 0.35f);
      gm->roughness = 0.15f;
      b->treasure[r] = hb_mesh_node(b->root, "Treasure", gemg, gm, true, false);
      float s = (0.85f + (float)HW_ROOM[r].value / 60.0f) * LY_PROP_S;
      cw_node3d_set_scale(b->treasure[r], v3(s, s * 1.25f, s));
      at(b->treasure[r], c.x + 0.42f * LY_PROP_S, c.y + 0.32f * LY_PROP_S + 0.26f * s, c.z - 0.34f * LY_PROP_S);
      t3_release(gm);
      break;
    }
    case RM_MINOR: case RM_MAJOR: {
      b->cache[r] = chest(pg, o, chest_wood, brass);
      if (HW_ROOM[r].kind == RM_MAJOR) cw_node3d_set_scale(b->cache[r], v3(1.35f, 1.35f, 1.35f));
      break;
    }
    default: break;
    }
  }
  t3_release(pedestal), t3_release(gemg);
  t3_release(ice), t3_release(post), t3_release(light), t3_release(stone), t3_release(chest_wood), t3_release(brass);
  gate(b->root);
  dragon(b, b->root);
  bag_and_tray(b, b->root);
}
