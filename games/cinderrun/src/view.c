/* Cinder Run's table (view.h). */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "boardkit/bk_accent.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/ui.h"
#include "fx.h"
#include "geo.h"
#include "sound.h"

/* item kinds */
enum { I_OPEN, I_ROLL, I_PICK, I_DRIVE, I_AIM, I_SHOT, I_HOLD, I_ROCK, I_PASS, I_SCROLL };
#define QMAX 32
#define STEP_T 11  /* ticks a drive takes a row */
#define BUMP_T 22
#define WRECK_T 54

typedef struct item {
  int kind, len, seat;
  bk_move move;
  cr_state before, after;
  int fired; /* bits: the one-shot effects already started */
} item;

/* the pools of road props */
#define POOL_ROCK 48
#define POOL_FLAT 64
#define VROWS (CR_ROWS + CR_SEC_ROWS) /* rows drawn: the road and, while it moves, the next section ahead */

static struct {
  cw_tree *tree;
  cw_node world, cam, road, backdrop;
  bool fast;
  /* the queue */
  item q[QMAX];
  int qn, t, log_at;
  cr_state tail, shown;
  bool have;
  /* the road */
  cw_node skid[CR_PATH_MAX][2];
  t3_material *rubber[CR_PATH_MAX];
  int skid_count;
  cw_node slab[CR_SECS + 1], slab_top[CR_SECS + 1], finish_gate;
  t3_material *road_mat[3], *finish_mat;
  int slab_kind[CR_SECS + 1];
  cw_node rock[POOL_ROCK], slick[POOL_FLAT], vent[POOL_FLAT], cinder[POOL_FLAT];
  /* the cars */
  cw_node car[CR_MAX_CARS], car_live[CR_MAX_CARS], car_char[CR_MAX_CARS], turret[CR_MAX_CARS], glow[CR_MAX_CARS];
  bool test_cam, test_lineup;
  t3_vec3 cam0;
  cw_node ring[CR_TARGETS], ghost[3], ghost_boulder, trail[CR_PATH_MAX];
  t3_material *ring_mat[CR_TARGETS];
  float car_yaw[CR_MAX_CARS], turret_yaw[CR_MAX_CARS], fire_t[CR_MAX_CARS];
  t3_vec3 car_at[CR_MAX_CARS];
  bool car_moving[CR_MAX_CARS], car_shown_wrecked[CR_MAX_CARS];
  /* the dice */
  cw_node die[CR_DICE], ddie, boulder;
  bk_die_throw throw_[CR_DICE], dthrow;
  t3_vec3 die_at[CR_DICE];
  cw_node hold_token, pass_token;
  /* targets */
  cw_node target[CR_TARGETS];
  /* the words */
  char banner[96];
  float banner_t;
  cr_view_stats st;
  bk_deltas deltas;
  float frame_dt;
  bool survey;
  bk_marks accents;
} V;

static t3_vec3 cell(float row, float lane) { return (t3_vec3){ (row - (CR_ROWS - 1) * 0.5f) * CR_CELL_X, 0, (lane - (CR_LANES - 1) * 0.5f) * CR_CELL_Z }; }
static const t3_vec3 TRAY = { -5.0f, 0.0f, 5.15f };
static t3_vec3 tray_slot(int i) { return (t3_vec3){ TRAY.x + 1.05f * (float)i, 0.2f, TRAY.z }; }
static const t3_vec3 TOKEN_AT = { -1.4f, 0.06f, 5.15f };
static float ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int fast_len(int n) { return V.fast ? (n * 35 + 99) / 100 : n; }

/* ── materials and meshes ── */
static t3_material *std_mat(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = metal;
  return m;
}
static t3_texture *tex_from(uint8_t *px, int w, int h, bool repeat, float rep) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT, t->repeat = (t3_vec2){ rep, rep };
  return t;
}
/* a node holding meshes (geometry and material retained by the meshes; the caller's references released) */
static cw_node holder(cw_node parent, const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  return n;
}
static t3_object *group_of(cw_node n) {
  t3_object *grp = t3_group_new();
  cw_node3d_set_object(n, grp);
  t3_release(grp);
  return grp;
}
static void add_mesh(t3_object *grp, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_object_add(grp, mesh);
  t3_release(mesh);
}
/* a MeshInstance3D wearing a procedural mesh (what bk_ghost_set turns see-through) */
static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, mesh)) CW_FATAL("cinderrun: %s did not take its mesh", name);
  t3_release(mesh);
  return n;
}
static cw_node piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  cw_node n = holder(parent, name);
  add_mesh(group_of(n), g, m, cast, receive);
  t3_release(g), t3_release(m);
  return n;
}
static t3_geometry *flat_plane(float w, float d) {
  t3_geometry *g = t3_plane_geometry_new(w, d, 1, 1);
  t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
  t3_geometry_apply_matrix4(g, &rx);
  return g;
}

/* the crews' glow under their cars, and the burnt and ghost looks (the crews' paint is on the models: load_models) */
static t3_material *underglow[CR_MAX_TEAMS], *m_metal, *m_tyre, *m_char, *m_stripe, *m_rust, *m_ember;

static void build_materials(void) {
  for (int t = 0; t < CR_MAX_TEAMS; t++) {
    cw_color c = bk_seat_color(t);
    t3_material *glow = std_mat(c.r * 0.5f, c.g * 0.5f, c.b * 0.5f, 0.9f, 0);
    glow->emissive = (t3_color){ c.r, c.g, c.b }, glow->emissive_intensity = 3.0f;
    underglow[t] = glow;
  }
  m_metal = std_mat(0.11f, 0.11f, 0.12f, 0.38f, 0.85f);
  m_tyre = std_mat(0.025f, 0.024f, 0.023f, 0.9f, 0);
  m_char = std_mat(0.03f, 0.027f, 0.025f, 0.96f, 0.1f);
  m_stripe = std_mat(0.72f, 0.67f, 0.56f, 0.6f, 0.1f);
  m_rust = std_mat(0.24f, 0.11f, 0.05f, 0.8f, 0.4f);
  m_ember = std_mat(0.2f, 0.05f, 0.01f, 0.9f, 0);
  m_ember->emissive = (t3_color){ 1, 0.32f, 0.06f }, m_ember->emissive_intensity = 1.4f;
}

/* ── the cars: three models from Blender (games/cinderrun/models, exported to assets/models) ──
 * The Dart a small low wedge on fat rear tyres, the Hammer a six-wheeled armoured rig behind a steel ram plough, the
 * Sting a mid-size gun truck with a twin-gun turret in its bed (a model of its own: it turns). Every model's parts are
 * named by material: Paint (the crew's colour times a baked wear map), Metal, Rust, Dark, Rubber, Glass, Light,
 * Tail, Stripe. A wreck is the same model burnt: paint charred, metal rusted, lamps embers. */
enum { MD_DART, MD_HAMMER, MD_STING, MD_TURRET, MD_COUNT };
_Static_assert(MD_DART == CR_DART && MD_HAMMER == CR_HAMMER && MD_STING == CR_STING, "a car kind is its model");
static const char *const MODEL_FILE[MD_COUNT] = { "models/dart.glb", "models/hammer.glb", "models/sting.glb", "models/sting_turret.glb" };
/* where the turret's ring sits on the Sting (the model's own space, y up) */
static const t3_vec3 TURRET_AT = { -0.235f, 0.262f, 0 };
/* each kind's size on the road: the underglow's length and width, the badge's height over the road */
static const float GLOW_L[3] = { 0.78f, 1.22f, 1.0f }, GLOW_W[3] = { 0.5f, 0.86f, 0.66f }, BADGE_Y[3] = { 0.5f, 0.86f, 0.7f };

#define MD_PARTS 16
typedef struct { t3_geometry *g; t3_material *m; const char *name; } md_part;
static struct { md_part p[MD_PARTS]; int n; t3_material *paint[CR_MAX_TEAMS], *wreck_paint; } MD[MD_COUNT];

static bool identity_pose(const t3_object *o) {
  return fabsf(o->position.x) + fabsf(o->position.y) + fabsf(o->position.z) < 1e-5f &&
         fabsf(o->scale.x - 1) + fabsf(o->scale.y - 1) + fabsf(o->scale.z - 1) < 1e-5f &&
         fabsf(o->quaternion.x) + fabsf(o->quaternion.y) + fabsf(o->quaternion.z) < 1e-5f;
}
static void collect_parts(int md, t3_object *o) {
  if (!identity_pose(o)) CW_FATAL("cinderrun: %s has a moved node (%s): export it with its transforms applied", MODEL_FILE[md], o->name ? o->name : "?");
  if (o->type == T3_MESH) {
    t3_mesh *mesh = (t3_mesh *)o;
    if (mesh->material_count != 1 || !mesh->materials[0] || !mesh->materials[0]->name) CW_FATAL("cinderrun: %s has a part with no named material", MODEL_FILE[md]);
    if (MD[md].n >= MD_PARTS) CW_FATAL("cinderrun: %s has more than %d parts", MODEL_FILE[md], MD_PARTS);
    MD[md].p[MD[md].n++] = (md_part){ mesh->geometry, mesh->materials[0], mesh->materials[0]->name };
  }
  for (int i = 0; i < o->child_count; i++) collect_parts(md, o->children[i]);
}
static bool named(const md_part *p, const char *n) { return strncmp(p->name, n, strlen(n)) == 0; }

/* a crew's paint: the seat colour (sRGB) in the material's linear space, then pushed further from its own grey, so
 * under the dusty wear map each crew still reads at a glance (red as red, not pink-brown) */
#define PAINT_SATURATE 1.3f
#define PAINT_LIFT 1.2f /* the wear map darkens: lifted back so gold reads gold, not olive */
static t3_color crew_paint(int team) {
  cw_color c = bk_seat_color(team);
  float l[3] = { powf(c.r, 2.2f), powf(c.g, 2.2f), powf(c.b, 2.2f) };
  float y = 0.2126f * l[0] + 0.7152f * l[1] + 0.0722f * l[2];
  for (int i = 0; i < 3; i++) l[i] = clampf((y + (l[i] - y) * PAINT_SATURATE) * PAINT_LIFT, 0.004f, 1.0f);
  return (t3_color){ l[0], l[1], l[2] };
}

static void load_models(void) {
  for (int md = 0; md < MD_COUNT; md++) {
    cw_res r = cw_res_load(MODEL_FILE[md], CW_RES_GLTF);
    const cw_gltf *g = cw_res_gltf(r);
    if (!g || !g->gltf || !g->gltf->scene) CW_FATAL("cinderrun: %s did not load", MODEL_FILE[md]);
    collect_parts(md, g->gltf->scene); /* the resource stays loaded: it owns the parts and their names */
    const t3_material *paint = NULL;
    for (int i = 0; i < MD[md].n; i++)
      if (named(&MD[md].p[i], "Paint")) paint = MD[md].p[i].m;
    if (!paint || !paint->map) CW_FATAL("cinderrun: %s has no painted part with its wear map", MODEL_FILE[md]);
    for (int t = 0; t < CR_MAX_TEAMS; t++) { /* the crew's colour through the wear map: matte, dusty, chipped */
      t3_material *m = t3_material_clone(paint);
      m->color = crew_paint(t);
      /* Satin enamel on the intact panels, with the existing chipped wear map. */
      m->roughness = 0.42f;
      m->metalness = 0.14f;
      m->version++;
      MD[md].paint[t] = m;
    }
    t3_material *w = t3_material_clone(paint);
    w->color = (t3_color){ 0.07f, 0.06f, 0.055f }, w->roughness = 0.97f, w->metalness = 0;
    w->version++;
    MD[md].wreck_paint = w;
  }
}

/* a part's material on a live car (the crew's paint), a wreck (burnt) or a ghost (pale) */
enum { LOOK_LIVE, LOOK_WRECK, LOOK_GHOST };
static t3_material *part_mat(int md, const md_part *p, int team, int look) {
  bool paint = named(p, "Paint");
  if (look == LOOK_LIVE) return paint ? MD[md].paint[team] : p->m;
  if (look == LOOK_GHOST) return paint || named(p, "Stripe") ? m_stripe : p->m;
  if (paint) return MD[md].wreck_paint;
  if (named(p, "Metal") || named(p, "Rust")) return m_rust;
  if (named(p, "Light") || named(p, "Tail")) return m_ember;
  if (named(p, "Rubber")) return m_tyre;
  return m_char; /* glass, trim, stripes */
}

static cw_node car_group(cw_node parent, const char *name, int md, int team, int look) {
  cw_node n = holder(parent, name);
  t3_object *grp = look == LOOK_GHOST ? NULL : group_of(n);
  for (int i = 0; i < MD[md].n; i++) {
    const md_part *p = &MD[md].p[i];
    t3_material *m = part_mat(md, p, team, look);
    if (look == LOOK_GHOST) mesh_node(n, "Part", p->g, m, false, false);
    else add_mesh(grp, p->g, m, true, true);
  }
  return n;
}
/* the Sting's turret on its ring, under a car (or ghost) group */
static cw_node turret_group(cw_node parent, int team, int look) {
  cw_node t = holder(parent, "Turret");
  cw_node3d_set_position(t, TURRET_AT);
  cw_node gun = car_group(t, "Gun", MD_TURRET, team, look);
  (void)gun;
  return t;
}

static void build_cars(void) {
  load_models();
  for (int c = 0; c < CR_MAX_CARS; c++) {
    char nm[24];
    int team = c / CR_CARS_PER, kind = c % CR_CARS_PER;
    snprintf(nm, sizeof nm, "Car%d", c);
    V.car[c] = holder(V.road, nm);
    V.car_live[c] = car_group(V.car[c], "Live", kind, team, LOOK_LIVE);
    V.car_char[c] = car_group(V.car[c], "Wreck", kind, team, LOOK_WRECK);
    cw_node3d_set_rotation(V.car_char[c], (t3_vec3){ 0.06f, 0.3f, 0.04f }); /* slewed and slumped on a burst tyre */
    cw_node3d_set_position(V.car_char[c], (t3_vec3){ 0, -0.012f, 0 });
    cw_node_set(V.car_char[c], "visible", cw_val_bool(false));
    if (kind == CR_STING) {
      V.turret[c] = turret_group(V.car_live[c], team, LOOK_LIVE);
      cw_node wt = turret_group(V.car_char[c], team, LOOK_WRECK); /* the wreck keeps its gun, knocked askew */
      cw_node3d_set_rotation(wt, (t3_vec3){ 0, 0.9f, 0.12f });
    }
    { /* the crew's colour glowing on the road under the car: who it is, from across the room */
      t3_geometry *disc = t3_circle_geometry_new(0.5f, 32);
      t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
      t3_geometry_apply_matrix4(disc, &rx);
      t3_retain(underglow[team]);
      cw_node ug = V.glow[c] = piece(V.car_live[c], "Underglow", disc, underglow[team], false, false);
      cw_node3d_set_position(ug, (t3_vec3){ 0, 0.012f, 0 });
      cw_node3d_set_scale(ug, (t3_vec3){ GLOW_L[kind], 1, GLOW_W[kind] });
    }
    cw_node_set(V.car[c], "visible", cw_val_bool(false));
  }
  /* the ghosts: a see-through car of each kind at the end of the way under the cursor */
  for (int k = 0; k < 3; k++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Ghost%d", k);
    V.ghost[k] = car_group(V.road, nm, k, 0, LOOK_GHOST);
    if (k == CR_STING) turret_group(V.ghost[k], 0, LOOK_GHOST);
    if (!bk_ghost_set(V.ghost[k], 0.6f)) CW_FATAL("cinderrun: the ghost car has no mesh");
    cw_node_set(V.ghost[k], "visible", cw_val_bool(false));
  }
}

/* a boulder: a lumpy basalt rock, its shape from the cell's hash */
static t3_geometry *boulder_geo(uint32_t seed) {
  t3_geometry *g = t3_icosahedron_geometry_new(0.3f, 1);
  t3_attribute *pa = g->attributes[T3_ATTR_POSITION];
  float *p = (float *)pa->array;
  for (int i = 0; i < pa->count; i++) {
    float *v = p + i * 3;
    uint32_t h = (uint32_t)(lroundf(v[0] * 100) * 73856093) ^ (uint32_t)(lroundf(v[1] * 100) * 19349663) ^ (uint32_t)(lroundf(v[2] * 100) * 83492791) ^ seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    float k = 0.82f + 0.3f * (float)(h & 1023) / 1023.0f;
    v[0] *= k * 1.15f, v[1] *= k * 0.78f, v[2] *= k;
  }
  pa->version++;
  t3_geometry_compute_vertex_normals(g);
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  return g;
}

static void build_road(void) {
  /* the ground: scorched desert as far as the eye goes */
  {
    t3_material *m = std_mat(1, 1, 1, 0.95f, 0);
    t3_material_set_map(m, tex_from(art_ground(512), 512, 512, true, 16));
    t3_release(m->map);
    cw_node n = piece(V.world, "Ground", flat_plane(160, 160), m, false, true);
    cw_node3d_set_position(n, (t3_vec3){ 0, -0.32f, 0 });
  }
  /* the sky and the far ranges with the volcano: a painted backdrop past the far edge, unlit (it is the light) */
  {
    t3_material *m = std_mat(0, 0, 0, 1, 0);
    t3_texture *sky = tex_from(art_backdrop(1024, 256), 1024, 256, false, 1);
    t3_material_set_texture(m, T3_EMISSIVE_MAP, sky);
    t3_release(sky);
    m->emissive = (t3_color){ 1, 1, 1 }, m->emissive_intensity = 1.0f;
    m->fog = false;
    t3_geometry *g = t3_plane_geometry_new(64, 16, 1, 1);
    V.backdrop = piece(V.world, "Backdrop", g, m, false, false);
    cw_node3d_set_position(V.backdrop, (t3_vec3){ 0, 5.8f, -11.3f });
    cw_node3d_set_rotation(V.backdrop, (t3_vec3){ -0.7f, 0, 0 });
  }
  /* rock: hoodoos and mesas of dark basalt about the road, and glowing fissures in the sand */
  {
    t3_material *stone = std_mat(0.75f, 0.55f, 0.45f, 0.9f, 0);
    t3_material_set_map(stone, tex_from(art_stone(256), 256, 256, true, 2));
    t3_release(stone->map);
    static const float ROCK[][6] = { /* x, z, width, height, depth, turn */
      { -12.5f, -5.6f, 1.2f, 2.0f, 0.9f, 0.3f }, { -9.0f, -5.7f, 1.8f, 1.0f, 0.9f, 1.1f }, { -3.5f, -5.8f, 1.0f, 2.4f, 0.8f, 2.0f },
      { 1.5f, -5.6f, 2.2f, 0.9f, 0.9f, 0.6f }, { 6.0f, -5.9f, 1.1f, 2.2f, 0.8f, 2.6f }, { 10.0f, -5.6f, 1.6f, 1.3f, 0.9f, 0.9f },
      { 13.5f, -5.8f, 1.0f, 2.6f, 0.8f, 1.7f }, { -16.0f, -2.0f, 2.0f, 2.2f, 2.0f, 0.4f }, { 16.5f, -1.0f, 2.2f, 2.6f, 2.0f, 2.2f },
      { -14.0f, 3.0f, 1.6f, 1.6f, 1.6f, 0.2f }, { 15.0f, 4.0f, 1.8f, 2.0f, 1.6f, 1.4f }, { -7.0f, 7.5f, 2.0f, 1.0f, 1.4f, 0.8f },
    };
    for (int i = 0; i < 12; i++) {
      t3_retain(stone);
      cw_node n = piece(V.world, "Rock", boulder_geo(0x51u * (uint32_t)(i + 3)), stone, true, true);
      cw_node3d_set_position(n, (t3_vec3){ ROCK[i][0], -0.32f + ROCK[i][3] * 0.36f, ROCK[i][1] });
      cw_node3d_set_scale(n, (t3_vec3){ ROCK[i][2] * 1.6f, ROCK[i][3] * 2.4f, ROCK[i][4] * 1.6f });
      cw_node3d_set_rotation(n, (t3_vec3){ 0, ROCK[i][5], 0 });
    }
    t3_release(stone);
    t3_material *lava = std_mat(1, 1, 1, 0.8f, 0);
    t3_material_set_map(lava, tex_from(art_vent(128, false), 128, 128, false, 1));
    t3_release(lava->map);
    t3_texture *glow = tex_from(art_vent(128, true), 128, 128, false, 1);
    t3_material_set_texture(lava, T3_EMISSIVE_MAP, glow);
    t3_release(glow);
    lava->emissive = (t3_color){ 1, 1, 1 }, lava->emissive_intensity = 3.0f;
    static const float FISSURE[][4] = { { -6.5f, -5.0f, 3.2f, 0.12f }, { 3.5f, -5.05f, 4.0f, -0.1f }, { 11.5f, -5.0f, 2.6f, 0.15f },
                                        { -11.0f, 6.2f, 3.0f, -0.3f }, { 5.0f, 6.6f, 3.4f, 0.25f } };
    for (int i = 0; i < 5; i++) {
      t3_retain(lava);
      cw_node n = piece(V.world, "Fissure", flat_plane(FISSURE[i][2], 0.9f), lava, false, false);
      cw_node3d_set_position(n, (t3_vec3){ FISSURE[i][0], -0.3f, FISSURE[i][1] });
      cw_node3d_set_rotation(n, (t3_vec3){ 0, FISSURE[i][3], 0 });
    }
    t3_release(lava);
  }
  V.road = holder(V.world, "Road");
  /* three road textures (two plain, one with the finish line) */
  for (int i = 0; i < 3; i++) {
    t3_material *m = std_mat(1, 1, 1, 0.88f, 0);
    t3_material_set_map(m, tex_from(art_road(768, 1152, 11u + (uint32_t)i * 7u, i == 2), 768, 1152, false, 1));
    t3_release(m->map);
    t3_texture *glow = tex_from(art_road_glow(384, 576, 11u + (uint32_t)i * 7u), 384, 576, false, 1);
    t3_material_set_texture(m, T3_EMISSIVE_MAP, glow);
    t3_release(glow);
    m->emissive = (t3_color){ 1, 1, 1 }, m->emissive_intensity = 1.6f;
    if (i < 2) V.road_mat[i] = m;
    else V.finish_mat = m;
  }
  t3_material *edge = std_mat(0.32f, 0.24f, 0.16f, 0.75f, 0); /* the section boards' edges: weathered tan */
  float w = CR_SEC_ROWS * CR_CELL_X - 0.05f, d = CR_LANES * CR_CELL_Z;
  for (int s = 0; s <= CR_SECS; s++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Section%d", s);
    V.slab[s] = holder(V.road, nm);
    t3_retain(edge);
    cw_node base = piece(V.slab[s], "Board", bk_bevel_box(w, 0.24f, d + 0.06f), edge, true, true);
    cw_node3d_set_position(base, (t3_vec3){ 0, -0.125f, 0 });
    V.slab_top[s] = holder(V.slab[s], "Top");
    V.slab_kind[s] = -99;
  }
  t3_release(edge);
  /* the finish gate: two posts and a chequered banner across the road */
  {
    V.finish_gate = holder(V.road, "FinishGate");
    t3_object *grp = group_of(V.finish_gate);
    gb posts = { 0 };
    gb_box(&posts, 0, 1.1f, d * 0.5f + 0.2f, 0.07f, 1.1f, 0.07f, 0);
    gb_box(&posts, 0, 1.1f, -d * 0.5f - 0.2f, 0.07f, 1.1f, 0.07f, 0);
    t3_geometry *g = gb_geometry(&posts);
    add_mesh(grp, g, m_metal, true, true);
    t3_release(g);
    t3_material *ban = std_mat(1, 1, 1, 0.8f, 0);
    t3_material_set_map(ban, V.finish_mat->map);
    ban->side = T3_DOUBLE_SIDE;
    t3_geometry *bg = t3_plane_geometry_new(d + 0.4f, 0.4f, 1, 1);
    t3_mat4 ry = { { 0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1 } };
    t3_geometry_apply_matrix4(bg, &ry);
    t3_mesh *bm = t3_mesh_new(bg, ban);
    bm->base.position = (t3_vec3){ 0, 2.0f, 0 };
    bm->base.cast_shadow = true;
    t3_object_add(grp, bm);
    t3_release(bm), t3_release(bg), t3_release(ban);
    cw_node_set(V.finish_gate, "visible", cw_val_bool(false));
  }
  /* the props' pools */
  t3_material *stone = std_mat(1, 1, 1, 0.85f, 0);
  t3_material_set_map(stone, tex_from(art_stone(256), 256, 256, true, 1));
  t3_release(stone->map);
  for (int i = 0; i < POOL_ROCK; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Boulder%d", i);
    t3_retain(stone);
    V.rock[i] = piece(V.road, nm, boulder_geo(0x9e37u * (uint32_t)(i + 1)), stone, true, true);
    cw_node_set(V.rock[i], "visible", cw_val_bool(false));
  }
  t3_material *slick = std_mat(1, 1, 1, 0.97f, 0);
  t3_material_set_map(slick, tex_from(art_slick(128), 128, 128, false, 1));
  t3_release(slick->map);
  slick->transparent = true, slick->depth_write = false;
  t3_material *vent = std_mat(1, 1, 1, 0.8f, 0);
  t3_material_set_map(vent, tex_from(art_vent(128, false), 128, 128, false, 1));
  t3_release(vent->map);
  t3_texture *glow = tex_from(art_vent(128, true), 128, 128, false, 1);
  t3_material_set_texture(vent, T3_EMISSIVE_MAP, glow);
  t3_release(glow);
  vent->emissive = (t3_color){ 1, 1, 1 }, vent->emissive_intensity = 2.4f;
  t3_material *cinder = std_mat(1, 1, 1, 0.95f, 0);
  t3_material_set_map(cinder, tex_from(art_cinder(128), 128, 128, false, 1));
  t3_release(cinder->map);
  cinder->transparent = true, cinder->depth_write = false;
  for (int i = 0; i < POOL_FLAT; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Slick%d", i);
    t3_retain(slick);
    V.slick[i] = piece(V.road, nm, flat_plane(0.92f, 0.86f), slick, false, true);
    snprintf(nm, sizeof nm, "Vent%d", i);
    t3_retain(vent);
    V.vent[i] = piece(V.road, nm, flat_plane(0.8f, 0.76f), vent, false, true);
    snprintf(nm, sizeof nm, "CinderPatch%d", i);
    t3_retain(cinder);
    V.cinder[i] = piece(V.road, nm, flat_plane(0.98f, 0.93f), cinder, false, true);
    cw_node_set(V.slick[i], "visible", cw_val_bool(false));
    cw_node_set(V.vent[i], "visible", cw_val_bool(false));
    cw_node_set(V.cinder[i], "visible", cw_val_bool(false));
  }
  t3_release(stone), t3_release(slick), t3_release(vent), t3_release(cinder);
}

static void build_marks(void) {
  /* a ring under every target: dim on a legal choice, bright under the cursor (eased, never flashing) */
  t3_geometry *ring = t3_ring_geometry_new(0.36f, 0.45f, 40, 1);
  t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
  t3_geometry_apply_matrix4(ring, &rx);
  for (int t = 0; t < CR_TARGETS; t++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Mark%d", t);
    t3_material *m = std_mat(0, 0, 0, 0.6f, 0);
    m->emissive = (t3_color){ 1, 1, 1 }, m->emissive_intensity = 1;
    V.ring_mat[t] = m;
    t3_retain(m), t3_retain(ring);
    V.ring[t] = piece(V.road, nm, ring, m, false, false);
    cw_node_set(V.ring[t], "visible", cw_val_bool(false));
  }
  t3_release(ring);
  /* the way's trail: small studs on the cells it crosses */
  t3_geometry *stud = t3_cylinder_geometry_new(0.07f, 0.07f, 0.02f, 16, 1, false);
  t3_material *sm = std_mat(0.9f, 0.85f, 0.7f, 0.5f, 0);
  sm->emissive = (t3_color){ 0.8f, 0.7f, 0.45f }, sm->emissive_intensity = 0.7f;
  for (int i = 0; i < CR_PATH_MAX; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Trail%d", i);
    t3_retain(stud), t3_retain(sm);
    V.trail[i] = piece(V.road, nm, stud, sm, false, false);
    cw_node_set(V.trail[i], "visible", cw_val_bool(false));
  }
  t3_release(stud), t3_release(sm);
  t3_geometry *strip = flat_plane(1, 1);
  for (int i = 0; i < CR_PATH_MAX; i++) {
    t3_material *m = V.rubber[i] = std_mat(0.026f, 0.019f, 0.012f, 1, 0);
    m->transparent = true, m->depth_write = false;
    for (int j = 0; j < 2; j++) {
      char nm[24];
      snprintf(nm, sizeof nm, "Skid%d_%d", i, j);
      t3_retain(strip), t3_retain(m);
      V.skid[i][j] = piece(V.road, nm, strip, m, false, false);
      cw_node_set(V.skid[i][j], "visible", cw_val_bool(false));
    }
    t3_release(m);
  }
  t3_release(strip);
  /* the boulder a crew on the ridge would roll, see-through where it would land */
  t3_material *stone = std_mat(0.2f, 0.19f, 0.18f, 0.85f, 0);
  V.ghost_boulder = holder(V.road, "GhostBoulder");
  t3_geometry *bg = boulder_geo(77);
  mesh_node(V.ghost_boulder, "Rock", bg, stone, false, false);
  t3_release(bg), t3_release(stone);
  if (!bk_ghost_set(V.ghost_boulder, 0.45f)) CW_FATAL("cinderrun: the ghost boulder has no mesh");
  cw_node_set(V.ghost_boulder, "visible", cw_val_bool(false));
  /* the boulder that falls from the ridge */
  t3_material *st2 = std_mat(1, 1, 1, 0.85f, 0);
  t3_material_set_map(st2, tex_from(art_stone(128), 128, 128, true, 1));
  t3_release(st2->map);
  V.boulder = piece(V.road, "Falling", boulder_geo(91), st2, true, true);
  cw_node_set(V.boulder, "visible", cw_val_bool(false));
  /* the dice on the dash, the damage die, the tokens */
  for (int i = 0; i < CR_DICE; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Die%d", i);
    V.die[i] = bk_die_node(V.world, nm, 0.42f, cw_hex(0xece3cfff), cw_hex(0x1c1814ff));
    V.die_at[i] = tray_slot(i);
    cw_node3d_set_position(V.die[i], V.die_at[i]);
  }
  V.ddie = bk_die_node(V.road, "DamageDie", 0.34f, cw_hex(0xb3261eff), cw_hex(0xf4ece0ff));
  cw_node_set(V.ddie, "visible", cw_val_bool(false));
  {
    t3_material *tray = std_mat(0.08f, 0.065f, 0.055f, 0.8f, 0.1f);
    cw_node n = piece(V.world, "Tray", bk_bevel_box(3.4f, 0.08f, 1.1f), tray, false, true);
    cw_node3d_set_position(n, (t3_vec3){ tray_slot(1).x, -0.04f, TRAY.z });
    t3_material *tok = std_mat(0.55f, 0.5f, 0.42f, 0.55f, 0.4f);
    V.hold_token = piece(V.world, "HoldToken", bk_counter_disc(0.45f, 0.1f), tok, true, true);
    cw_node3d_set_position(V.hold_token, TOKEN_AT);
  }
  for (int t = 0; t < CR_TARGETS; t++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Target%d", t);
    V.target[t] = cw_node_new("Node3D", nm);
    cw_node_add_child(V.world, V.target[t]);
  }
}

void view_init(cw_tree *tree, cw_node world, cw_node camera) {
  memset(&V, 0, sizeof V);
  V.tree = tree, V.world = world, V.cam = camera;
  build_materials();
  build_road();
  build_cars();
  build_marks();
  fx_init(world);
  sound_init();
  bk_deltas_init(&V.deltas);
}

cw_node *view_target_nodes(void) { return V.target; }
const cr_view_stats *view_stats(void) { return &V.st; }
const cr_state *view_shown(void) { return &V.shown; }

/* ── the queue ── */
static int item_kind(const cr_state *before, bk_move m) {
  switch (CR_MV_KIND(m)) {
  case CR_M_SECTION: return before->pending_scroll ? I_SCROLL : I_OPEN;
  case CR_M_ROLL: return I_ROLL;
  case CR_M_DIE: case CR_M_CAR: return I_PICK;
  case CR_M_PATH: return I_DRIVE;
  case CR_M_TARGET: return I_AIM;
  case CR_M_DAMAGE: return I_SHOT;
  case CR_M_HOLD: return I_HOLD;
  case CR_M_ROCK: return I_ROCK;
  case CR_M_PASS: return I_PASS;
  default: CW_FATAL("cinderrun view: a log entry of kind %d", CR_MV_KIND(m));
  }
}

static bool wrecked_now(const cr_state *a, const cr_state *b, int c) { return a->car[c].state == CR_RUN && b->car[c].state == CR_WRECKED; }

static int item_len(const item *it) {
  switch (it->kind) {
  case I_OPEN: return fast_len(34);
  case I_ROLL: return fast_len(78);
  case I_PICK: return fast_len(6);
  case I_DRIVE: {
    const cr_drive *d = &it->after.drive;
    int n = (d->n - 1) * STEP_T + 12;
    if (d->bump == CR_B_RAM || d->bump == CR_B_CRASH || d->bump == CR_B_PINNED || d->bump == CR_B_SWIPE || d->bump == CR_B_SHOVED_OFF) n += BUMP_T;
    bool wreck = false;
    for (int c = 0; c < CR_MAX_CARS; c++) wreck |= wrecked_now(&it->before, &it->after, c);
    if (wreck) n += WRECK_T;
    if (d->home) n += 20;
    return fast_len(n);
  }
  case I_AIM: return fast_len(16);
  case I_SHOT: {
    int n = 76;
    for (int c = 0; c < CR_MAX_CARS; c++)
      if (wrecked_now(&it->before, &it->after, c)) n += WRECK_T;
    return fast_len(n);
  }
  case I_HOLD: case I_PASS: return fast_len(8);
  case I_ROCK: return fast_len(58);
  case I_SCROLL: return fast_len(120);
  default: return 1;
  }
}

static void set_banner(const char *s) {
  snprintf(V.banner, sizeof V.banner, "%s", s);
  V.banner_t = 0;
}
const char *view_banner(float *alpha) {
  float a = V.banner_t < 0.3f ? V.banner_t / 0.3f : V.banner_t < 2.6f ? 1 : 1 - (V.banner_t - 2.6f) / 0.6f;
  *alpha = clampf(a, 0, 1);
  return V.banner[0] && *alpha > 0 ? V.banner : "";
}

static const char *const CREW[CR_MAX_TEAMS] = { "Ember", "Tide", "Sage", "Brass" };
static const char *const KIND_NAME[3] = { "Dart", "Hammer", "Sting" };

void view_reset(const cr_game *g) {
  V.accents.count = 0;
  V.fast = g->fast;
  V.qn = 0, V.t = 0;
  V.tail = V.shown = *cr_game_state(g);
  V.log_at = bk_match_log_next(g->match);
  V.have = true;
  V.banner[0] = 0;
  for (int c = 0; c < CR_MAX_CARS; c++) {
    V.car_yaw[c] = 0, V.turret_yaw[c] = 0, V.fire_t[c] = 0;
    V.car_shown_wrecked[c] = false;
  }
}

static void rumble_all(const cr_game *g, float low, float high, int ms) {
  for (int s = 0; s < g->teams; s++)
    if (!cr_game_is_cpu(g, s)) cw_input_rumble(s, low, high, ms);
  V.st.rumbles++;
}

static t3_vec3 car_world(const cr_car *c, float yoff) {
  t3_vec3 p = cell((float)c->row, (float)c->lane);
  p.y += yoff;
  return p;
}

/* the one-shot effects of the item at tick t (each fired once: the bits in it->fired) */
static void item_effects(cr_game *g, item *it) {
  int t = V.t;
  const cr_state *a = &it->before, *b = &it->after;
  if (it->kind == I_DRIVE) {
    const cr_drive *d = &b->drive;
    int bump_t = fast_len((d->n - 1) * STEP_T);
    if (d->bump >= CR_B_RAM && d->bump <= CR_B_CRASH && t >= bump_t && !(it->fired & 1)) {
      it->fired |= 1;
      t3_vec3 at = cell(d->bump_row - 0.45f, d->bump_lane);
      at.y = 0.2f;
      if (d->bump == CR_B_SWIPE || d->bump == CR_B_PINNED || d->bump == CR_B_SHOVED_OFF) at = cell(d->bump_row, d->bump_lane - d->steer * 0.45f), at.y = 0.2f;
      fx_sparks(at, (t3_vec3){ d->bump == CR_B_CRASH ? -1.0f : 0, 1, 0 });
      if (d->bump == CR_B_CRASH) fx_puff(at, 1);
      sound_play(d->bump == CR_B_CRASH ? CR_SND_CRASH : CR_SND_CRUNCH, at.x / 9.0f);
      rumble_all(g, d->bump == CR_B_CRASH ? 0.5f : 0.4f, 0.35f, 180);
      if (d->bump == CR_B_RAM) V.st.rams++;
      else if (d->bump == CR_B_CRASH) V.st.crashes++;
      else V.st.swipes++;
      char line[96];
      const cr_car *me = &a->car[d->car];
      if (d->hit_car >= 0) {
        const cr_car *o = &a->car[d->hit_car];
        snprintf(line, sizeof line, "%s's %s %s %s's %s", CREW[me->team], KIND_NAME[me->kind],
                 d->bump == CR_B_RAM ? "rams" : d->bump == CR_B_SHOVED_OFF ? "shoves off the road" : d->bump == CR_B_PINNED ? "pins" : "sideswipes",
                 CREW[o->team], KIND_NAME[o->kind]);
      } else snprintf(line, sizeof line, "%s's %s crashes into %s", CREW[me->team], KIND_NAME[me->kind],
                      CR_TKIND(a->terrain[d->bump_row][d->bump_lane]) == CR_T_WRECK ? "a wreck" : "a boulder");
      set_banner(line);
    }
    for (int i = 1; i < d->n; i++) /* a vent burning, a slick spinning */
      if (t >= fast_len(i * STEP_T) && !(it->fired & (2 << i)) && (d->event[i] == CR_E_VENT || d->event[i] == CR_E_SLICK)) {
        it->fired |= 2 << i;
        t3_vec3 at = cell(d->row[i], d->lane[i]);
        at.y = 0.15f;
        if (d->event[i] == CR_E_VENT) fx_sparks(at, (t3_vec3){ 0, 1, 0 }), rumble_all(g, 0.2f, 0.3f, 140);
        else fx_puff(at, 0.6f);
      }
    int wreck_t = bump_t + fast_len(BUMP_T);
    if (d->bump == CR_B_NONE || d->bump == CR_B_EDGE || d->bump == CR_B_STUCK) wreck_t = fast_len((d->n - 1) * STEP_T + 6);
    if (t >= wreck_t && !(it->fired & (1 << 20))) {
      it->fired |= 1 << 20;
      for (int c = 0; c < CR_MAX_CARS; c++)
        if (wrecked_now(a, b, c)) {
          t3_vec3 at = b->car[c].lane >= 0 && b->car[c].lane < CR_LANES ? car_world(&b->car[c], 0.25f) : cell(b->car[c].row, b->car[c].lane < 0 ? -1.2f : CR_LANES + 0.2f);
          fx_explode(at);
          bk_mark_add(&V.accents, BK_EMBER, at);
          sound_play(CR_SND_BOOM, at.x / 9.0f);
          V.st.wrecks++, V.st.explosions++;
          rumble_all(g, 0.9f, 0.6f, 520);
          char line[96];
          snprintf(line, sizeof line, "%s's %s is wrecked", CREW[b->car[c].team], KIND_NAME[b->car[c].kind]);
          set_banner(line);
        }
      if (d->home) {
        sound_play(CR_SND_HORN, 0.8f);
        char line[96];
        snprintf(line, sizeof line, "%s's %s crosses the line", CREW[a->car[d->car].team], KIND_NAME[a->car[d->car].kind]);
        set_banner(line);
      }
    }
  } else if (it->kind == I_SHOT) {
    int sh = a->shooter, tg = a->target;
    if (t == 0 && !(it->fired & 1)) {
      it->fired |= 1;
      t3_vec3 from = car_world(&a->car[tg], 1.6f), to = car_world(&a->car[tg], 0.17f);
      from.z += 1.0f, to.z += 0.55f;
      V.dthrow = bk_die_throw_make(from, to, b->last_face, cr_hash(b));
      V.dthrow.seconds = V.fast ? 0.45f : 0.9f;
    }
    int fire_t = fast_len(48);
    if (t >= fire_t && !(it->fired & 2)) {
      it->fired |= 2;
      t3_vec3 m = car_world(&a->car[sh], 0.46f), q = car_world(&a->car[tg], 0.22f);
      t3_vec3 dir = { q.x - m.x, q.y - m.y, q.z - m.z };
      fx_muzzle(m, dir);
      sound_play(CR_SND_SHOT, m.x / 9.0f);
      int dmg = b->last_face <= 3 ? 0 : b->last_face <= 5 ? 1 : 2;
      if (dmg) fx_sparks(q, (t3_vec3){ -dir.x, 1, -dir.z }), V.st.hits++, rumble_all(g, 0.3f, 0.45f, 160);
      V.st.shots++;
      char line[96];
      snprintf(line, sizeof line, dmg == 0 ? "%s's Sting fires and misses" : dmg == 1 ? "%s's Sting hits %s's %s" : "%s's Sting hits %s's %s twice",
               CREW[a->car[sh].team], CREW[a->car[tg].team], KIND_NAME[a->car[tg].kind]);
      set_banner(line);
    }
    if (t >= fire_t + fast_len(12) && !(it->fired & 4)) {
      it->fired |= 4;
      for (int c = 0; c < CR_MAX_CARS; c++)
        if (wrecked_now(a, b, c)) {
          fx_explode(car_world(&b->car[c], 0.25f));
          bk_mark_add(&V.accents, BK_EMBER, car_world(&b->car[c], 0.25f));
          sound_play(CR_SND_BOOM, (float)b->car[c].row / 9.0f - 1);
          V.st.wrecks++, V.st.explosions++;
          rumble_all(g, 0.9f, 0.6f, 520);
          char line[96];
          snprintf(line, sizeof line, "%s's %s is wrecked", CREW[b->car[c].team], KIND_NAME[b->car[c].kind]);
          set_banner(line);
        }
    }
  } else if (it->kind == I_ROCK) {
    if (t >= fast_len(40) && !(it->fired & 1)) {
      it->fired |= 1;
      t3_vec3 at = cell(b->last_rock_row, b->last_rock_lane);
      at.y = 0.1f;
      fx_puff(at, 1);
      sound_play(CR_SND_THUD, at.x / 9.0f);
      rumble_all(g, 0.6f, 0.2f, 220);
      V.st.boulders++;
      char line[96];
      snprintf(line, sizeof line, "%s rolls a boulder onto the road", CREW[a->team]);
      set_banner(line);
    }
  } else if (it->kind == I_SCROLL) {
    if (t == 0 && !(it->fired & 1)) {
      it->fired |= 1;
      fx_collapse(cell(-0.5f, (CR_LANES - 1) * 0.5f));
      rumble_all(g, 0.55f, 0.15f, 700);
      sound_play(CR_SND_RUMBLE, 0);
      V.st.scrolls++;
      int lost = 0;
      for (int c = 0; c < CR_MAX_CARS; c++) lost += a->car[c].state == CR_RUN && b->car[c].state == CR_LOST;
      char line[96];
      if (lost) snprintf(line, sizeof line, "The road falls away: %d car%s lost to the ash", lost, lost == 1 ? "" : "s");
      else snprintf(line, sizeof line, b->finish_laid && !a->finish_laid ? "The road falls away: the finish is in sight" : "The road falls away behind");
      set_banner(line);
    }
  } else if (it->kind == I_ROLL && t == 0 && !(it->fired & 1)) {
    it->fired |= 1;
    for (int i = 0; i < CR_DICE; i++) {
      t3_vec3 from = { TRAY.x + 0.6f * (float)i - 0.5f, 1.6f, TRAY.z + 1.4f };
      V.throw_[i] = bk_die_throw_make(from, tray_slot(i), b->dice[i], cr_hash(b) + (uint64_t)i);
      V.throw_[i].seconds = V.fast ? 0.5f : 1.0f;
    }
    V.st.rolls++;
    sound_play(CR_SND_DICE, -0.5f);
  }
  /* points: a pop where they were won */
  if (t == it->len - 1)
    for (int tm = 0; tm < b->teams; tm++)
      if (b->points[tm] != a->points[tm]) {
        cw_vec2 sz = cw_r2d_canvas_size();
        float x = sz.x * (0.5f + ((float)tm - (float)(b->teams - 1) * 0.5f) * 0.23f);
        bk_deltas_add(&V.deltas, cw_v2(x, sz.y * 0.13f), b->points[tm] - a->points[tm], bk_seat_color(tm));
      }
}

void view_tick(cr_game *g) {
  if (!V.have) return;
  const bk_game *rules = cr_rules(cr_game_state(g)->teams);
  bk_log_entry log[64];
  int n = bk_match_log(g->match, V.log_at, log, 64);
  for (int i = 0; i < n; i++) {
    const bk_log_entry *e = &log[i];
    V.log_at = e->index + 1;
    if (e->kind == BK_LOG_UNDO) {
      if (V.qn) CW_FATAL("cinderrun view: an undo while %d items play", V.qn);
      V.tail = V.shown = *cr_game_state(g);
      continue;
    }
    if (V.qn >= QMAX) CW_FATAL("cinderrun view: the queue is full");
    item *it = &V.q[V.qn++];
    memset(it, 0, sizeof *it);
    it->before = V.tail;
    it->move = e->move;
    it->seat = e->seat;
    bk_apply_copy(rules, &V.tail, &it->after, e->move);
    if (cr_hash(&it->after) != e->hash) CW_FATAL("cinderrun view: the log's entry %d does not rebuild (move %llx)", e->index, (unsigned long long)e->move);
    it->kind = item_kind(&it->before, e->move);
    it->len = item_len(it);
    V.tail = it->after;
    V.st.items++;
    if (it->kind == I_DRIVE) V.st.drives++;
  }
  while (V.qn) {
    item *it = &V.q[0];
    item_effects(g, it);
    if (++V.t < it->len) break;
    V.shown = it->after;
    memmove(&V.q[0], &V.q[1], sizeof(item) * (size_t)(V.qn - 1));
    V.qn--;
    V.t = 0;
    if (!V.qn) break;
    if (V.q[0].len > 0) break; /* the next item starts on the next tick */
  }
  g->busy = V.qn > 0;
  V.banner_t += 1.0f / 60.0f;
}

/* ── targets ── */
static t3_vec3 path_end(const cr_drive *d) {
  t3_vec3 p = cell(d->row[d->n - 1], d->lane[d->n - 1]);
  return p;
}

void view_place_targets(const cr_game *g) {
  const cr_state *s = cr_game_state(g);
  for (int i = 0; i < CR_DICE; i++) cw_node3d_set_position(V.target[CR_T_DIE0 + i], tray_slot(i));
  for (int c = 0; c < CR_MAX_CARS; c++) {
    const cr_car *car = &s->car[c];
    t3_vec3 p = car->state == CR_RUN ? cell(car->row, car->lane) : (t3_vec3){ -20, 0, 0 };
    cw_node3d_set_position(V.target[CR_T_CAR0 + c], p);
  }
  for (int a = 0; a < 3; a++) {
    t3_vec3 p = cell(8, (float)(a + 3));
    cr_drive d;
    if (s->phase == CR_P_PATH && cr_simulate(s, s->pick_car, s->dice[s->die], a - 1, &d)) {
      p = path_end(&d);
      if (d.home) p.x -= 0.25f;
      p.z += (float)(a - 1) * 0.2f; /* three ways ending on one cell stay apart */
      p.x += (a == 1 ? 0.18f : 0);
    }
    cw_node3d_set_position(V.target[CR_T_PATH0 + a], p);
  }
  cw_node3d_set_position(V.target[CR_T_HOLD], TOKEN_AT);
  cw_node3d_set_position(V.target[CR_T_PASS], TOKEN_AT);
  for (int l = 1; l <= CR_LANES - 2; l++) {
    int r = s->phase == CR_P_ROCK ? cr_rock_row(s, l) : -1;
    cw_node3d_set_position(V.target[CR_T_LANE0 + l - 1], cell(r >= 0 ? r : s->front_row, l));
  }
}

/* ── per frame ── */
typedef struct pose { t3_vec3 at; float yaw, roll, sink; bool shown, wreck, moving; float speed; } pose;

/* where a car home is parked: past the finish line on the sand, in rows by its place in the finish order */
static t3_vec3 pit_spot(const cr_state *s, int place) {
  t3_vec3 p = cell((float)s->front_row + 1.9f + 1.15f * (float)(place / 7), (float)(1 + place % 7));
  p.y = -0.32f;
  return p;
}

static float drive_progress(float t) {
  float k = clampf(t, 0, 1);
  return k < 0.5f ? 2 * k * k : 1 - powf(-2 * k + 2, 2) / 2;
}
static float yaw_of(float dx, float dz) { return atan2f(-dz, dx); }

/* where car c is drawn now */
static pose car_pose(int c) {
  pose p = { 0 };
  const item *it = V.qn ? &V.q[0] : NULL;
  const cr_state *s = it ? &it->before : &V.shown;
  const cr_car *car = &s->car[c];
  float t = (float)V.t;
  if (car->state == CR_HOME) { /* parked past the line (while the road moves, it moves with it) */
    p.shown = true, p.at = pit_spot(s, car->by);
    if (it && it->kind == I_SCROLL) p.at.x -= CR_SEC_ROWS * CR_CELL_X * ease((float)V.t / (float)it->len);
    return p;
  }
  if (car->state != CR_RUN && car->state != CR_WRECKED) return p;
  if (car->row < -10) return p;
  p.shown = true;
  p.wreck = car->state == CR_WRECKED;
  p.at = cell(car->row, car->lane);
  if (car->state == CR_WRECKED && (car->lane < 0 || car->lane >= CR_LANES)) { p.shown = false; return p; }
  if (!it) return p;
  if (it->kind == I_DRIVE) {
    const cr_drive *d = &it->after.drive;
    float step = (float)fast_len(STEP_T);
    float bump_t = (float)fast_len((d->n - 1) * STEP_T), bump_len = (float)fast_len(BUMP_T);
    if (d->car == c) {
      float k = d->n > 1 ? clampf(t / bump_t, 0, 1) : 1;
      float e = drive_progress(k); /* ease in and out over the whole drive */
      float sx = e * (float)(d->n - 1);
      int i = (int)floorf(sx);
      if (i >= d->n - 1) i = d->n - 2 < 0 ? 0 : d->n - 2;
      float f = d->n > 1 ? sx - (float)i : 0;
      int j = d->n > 1 ? i + 1 : 0;
      float row = d->row[i] + (d->row[j] - d->row[i]) * f, lane = d->lane[i] + (d->lane[j] - d->lane[i]) * f;
      if (d->event[d->n - 1] == CR_E_SLICK && t > bump_t - step) p.yaw = (t - (bump_t - step)) / step * 3.6f; /* the spin */
      p.at = cell(row, lane);
      if (d->n > 1) p.yaw += yaw_of((float)(d->row[j] - d->row[i]) * CR_CELL_X, (float)(d->lane[j] - d->lane[i]) * CR_CELL_Z) * (1 - fabsf(f - 0.5f));
      p.moving = t < bump_t;
      p.speed = p.moving ? sinf(k * 3.14159f) : 0;
      if (t >= bump_t && t < bump_t + bump_len && d->bump >= CR_B_RAM && d->bump <= CR_B_CRASH) { /* the lunge into the bump */
        float b = (t - bump_t) / bump_len, lunge = sinf(b * 3.14159f) * 0.32f;
        float dr = (float)(d->bump_row - d->row[d->n - 1]), dl = (float)(d->bump_lane - d->lane[d->n - 1]);
        t3_vec3 q = cell(d->row[d->n - 1] + dr * lunge, d->lane[d->n - 1] + dl * lunge);
        p.at = q;
      }
      if (d->home) { /* over the line and round into its place past it */
        float k2 = ease(clampf((t - bump_t) / (float)fast_len(20), 0, 1));
        t3_vec3 to = pit_spot(&it->after, it->after.car[c].by);
        p.at.x += (to.x - p.at.x) * k2, p.at.y += (to.y - p.at.y) * k2, p.at.z += (to.z - p.at.z) * k2;
        p.moving = k2 < 1, p.speed = p.moving ? 0.6f : 0;
      }
      if (wrecked_now(&it->before, &it->after, c) && t > bump_t + bump_len * 0.5f) p.wreck = true;
    } else if (d->hit_car == c) {
      if (t >= bump_t) {
        float b = clampf((t - bump_t) / bump_len, 0, 1);
        if (d->bump == CR_B_SWIPE) p.at = cell(car->row, car->lane + (d->hit_to_lane - car->lane) * ease(b));
        else if (d->bump == CR_B_SHOVED_OFF) {
          p.at = cell(car->row, car->lane + (d->hit_to_lane - car->lane) * ease(b) * 1.4f);
          p.roll = ease(b) * 2.2f * (float)d->steer, p.sink = ease(b) * 0.25f;
        } else { /* rammed or pinned: a jolt */
          float j = sinf(b * 3.14159f) * 0.18f;
          if (d->bump == CR_B_RAM) p.at.x += j;
          else p.at.z += j * (float)d->steer;
        }
        if (wrecked_now(&it->before, &it->after, c) && b > 0.5f) p.wreck = true;
      }
    }
  } else if (it->kind == I_SHOT && wrecked_now(&it->before, &it->after, c) && t > fast_len(52)) p.wreck = true;
  else if (it->kind == I_SCROLL) {
    float k = ease(t / (float)it->len);
    p.at.x -= CR_SEC_ROWS * CR_CELL_X * k;
    if (car->row < CR_SEC_ROWS) p.sink = k * k * 2.6f, p.roll = k * 0.6f;
  }
  return p;
}

/* the cells of the road drawn now: 0..17 of the state shown, and while the road moves, the new section beyond */
static void draw_road(const cr_game *g) {
  (void)g;
  const item *it = V.qn ? &V.q[0] : NULL;
  const cr_state *s = it ? &it->before : &V.shown;
  float k = it && it->kind == I_SCROLL ? ease((float)V.t / (float)it->len) : 0;
  float shift = -CR_SEC_ROWS * CR_CELL_X * k;
  int nr = 0, nsl = 0, nv = 0, nc = 0, nvent = 0;
  for (int vr = 0; vr < VROWS; vr++) {
    const cr_state *src = s;
    int r = vr;
    if (vr >= CR_ROWS) {
      if (!it || it->kind != I_SCROLL) break;
      src = &it->after, r = vr - CR_SEC_ROWS; /* the after state's front section, seen beyond the road */
    }
    float sink = vr < CR_SEC_ROWS ? k * k * 2.6f : 0;
    float rise = vr >= CR_ROWS ? (1 - ease(k * 1.6f)) * -1.2f : 0;
    for (int l = 0; l < CR_LANES; l++) {
      int kind = CR_TKIND(src->terrain[r][l]);
      t3_vec3 at = cell((float)vr, (float)l);
      at.x += shift, at.y = -sink + rise;
      if (kind == CR_T_ROCK && nr < POOL_ROCK) {
        /* a boulder that falls now is drawn by the falling one */
        if (it && it->kind == I_ROCK && it->after.last_rock_row == r && it->after.last_rock_lane == l && vr < CR_ROWS && src == s) continue;
        cw_node n = V.rock[nr++];
        at.y += 0.17f;
        cw_node3d_set_position(n, at);
        cw_node3d_set_rotation(n, (t3_vec3){ 0, (float)((r * 7 + l * 3) % 11) * 0.57f, 0 });
        cw_node_set(n, "visible", cw_val_bool(true));
      } else if (kind == CR_T_SLICK && nsl < POOL_FLAT) {
        cw_node n = V.slick[nsl++];
        at.y += 0.012f;
        cw_node3d_set_position(n, at);
        cw_node_set(n, "visible", cw_val_bool(true));
      } else if (kind == CR_T_VENT && nv < POOL_FLAT) {
        cw_node n = V.vent[nv++];
        at.y += 0.014f;
        cw_node3d_set_position(n, at);
        cw_node_set(n, "visible", cw_val_bool(true));
        if (nvent < CR_FX_VENTS && vr < CR_ROWS && sink < 0.2f) fx_vent(nvent++, true, at);
      } else if (kind == CR_T_CINDER && l > 0 && l < CR_LANES - 1 && nc < POOL_FLAT) {
        cw_node n = V.cinder[nc++];
        at.y += 0.01f;
        cw_node3d_set_position(n, at);
        cw_node_set(n, "visible", cw_val_bool(true));
      }
    }
  }
  for (int i = nr; i < POOL_ROCK; i++) cw_node_set(V.rock[i], "visible", cw_val_bool(false));
  for (int i = nsl; i < POOL_FLAT; i++) cw_node_set(V.slick[i], "visible", cw_val_bool(false));
  for (int i = nv; i < POOL_FLAT; i++) cw_node_set(V.vent[i], "visible", cw_val_bool(false));
  for (int i = nc; i < POOL_FLAT; i++) cw_node_set(V.cinder[i], "visible", cw_val_bool(false));
  for (int i = nvent; i < CR_FX_VENTS; i++) fx_vent(i, false, (t3_vec3){ 0 });
  /* the section boards: slot 0..2, and the incoming one (slot 3) while the road moves */
  bool finish_seen = false;
  for (int sl = 0; sl <= CR_SECS; sl++) {
    const cr_state *src = sl < CR_SECS ? s : (it && it->kind == I_SCROLL ? &it->after : NULL);
    int lay = src ? src->section_layout[sl < CR_SECS ? sl : CR_SECS - 1] : -4;
    bool on = lay != -4 && lay != -3;
    float x = (CR_SEC_ROWS * (float)sl + (CR_SEC_ROWS - 1) * 0.5f - (CR_ROWS - 1) * 0.5f) * CR_CELL_X + shift;
    float y = sl == 0 ? -k * k * 2.6f : sl == CR_SECS ? (1 - ease(k * 1.6f)) * -1.2f : 0;
    if (it && it->kind == I_OPEN && sl >= 1 && it->before.section_layout[sl] == -3 && it->after.section_layout[sl] != -3)
      y = (1 - ease((float)V.t / (float)it->len)) * -1.0f, on = true, lay = it->after.section_layout[sl]; /* laid now: it rises */
    else if (it && it->kind == I_OPEN && sl >= 1 && it->before.section_layout[sl] == -3) on = false;
    cw_node_set(V.slab[sl], "visible", cw_val_bool(on));
    if (!on) continue;
    cw_node3d_set_position(V.slab[sl], (t3_vec3){ x, y, 0 });
    cw_node3d_set_rotation(V.slab[sl], (t3_vec3){ 0, 0, sl == 0 ? k * 0.25f : 0 });
    int mat = lay == -2 ? 2 : (sl + (src ? src->scrolls : 0)) & 1;
    if (V.slab_kind[sl] != mat) {
      V.slab_kind[sl] = mat;
      cw_node old = V.slab_top[sl];
      cw_node_free(old);
      t3_material *m = mat == 2 ? V.finish_mat : V.road_mat[mat];
      t3_retain(m);
      V.slab_top[sl] = piece(V.slab[sl], "Top", flat_plane(CR_SEC_ROWS * CR_CELL_X - 0.05f, CR_LANES * CR_CELL_Z), m, false, true);
    }
    if (lay == -2) {
      finish_seen = true;
      cw_node3d_set_position(V.finish_gate, (t3_vec3){ x + CR_SEC_ROWS * CR_CELL_X * 0.5f - 0.1f, y, 0 });
    }
  }
  cw_node_set(V.finish_gate, "visible", cw_val_bool(finish_seen));
}

static void draw_cars(const cr_game *g, float dt) {
  const item *it = V.qn ? &V.q[0] : NULL;
  float engine = 0, engine_pan = 0;
  for (int c = 0; c < CR_MAX_CARS; c++) {
    pose p = car_pose(c);
    cw_node_set(V.car[c], "visible", cw_val_bool(p.shown));
    fx_dust(c, p.shown && p.moving, (t3_vec3){ p.at.x - 0.42f * cosf(p.yaw), 0.08f, p.at.z + 0.42f * sinf(p.yaw) }, p.speed);
    if (p.shown && p.moving && p.speed + 0.25f > engine) engine = p.speed + 0.25f, engine_pan = p.at.x / 9.0f;
    if (!p.shown) { fx_fire(c, false, p.at); V.fire_t[c] = 0; continue; }
    float target_yaw = p.yaw;
    if (!p.moving && !(it && it->kind == I_DRIVE && it->after.drive.car == c)) target_yaw = V.car_yaw[c] * 0.0f + p.yaw;
    V.car_yaw[c] = target_yaw;
    t3_vec3 at = p.at;
    at.y -= p.sink;
    if (p.moving) at.y += 0.012f * sinf((float)cw_time() * 40.0f + (float)c); /* the chassis rattling on the sand */
    cw_node3d_set_position(V.car[c], at);
    t3_quat q = t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, V.car_yaw[c]), t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, p.roll));
    cw_node3d_set_quaternion(V.car[c], q);
    cw_node_set(V.car_live[c], "visible", cw_val_bool(!p.wreck));
    cw_node_set(V.car_char[c], "visible", cw_val_bool(p.wreck));
    if (p.wreck) V.fire_t[c] += dt;
    else V.fire_t[c] = 0;
    fx_fire(c, p.wreck, (t3_vec3){ at.x, at.y + 0.2f, at.z });
    /* the Sting's turret: toward the car it aims at, else ahead */
    if (cw_node_valid(V.turret[c])) {
      float want = 0;
      const cr_state *s = it ? &it->before : &V.shown;
      int tg = -1;
      if (it && (it->kind == I_AIM || it->kind == I_SHOT) && it->after.shooter == c) tg = it->after.target;
      if (it && it->kind == I_SHOT && it->before.shooter == c) tg = it->before.target;
      if (tg < 0 && g->match && !g->busy && s->phase == CR_P_ATTACK && s->team == c / CR_CARS_PER) {
        int cur = bk_select_target(g->sel, s->team);
        if (cur >= CR_T_CAR0 && cur < CR_T_CAR0 + CR_MAX_CARS) tg = cur - CR_T_CAR0;
      }
      if (tg >= 0) {
        t3_vec3 o = cell(s->car[tg].row, s->car[tg].lane);
        want = yaw_of(o.x - at.x, o.z - at.z) - V.car_yaw[c];
      }
      float d = want - V.turret_yaw[c];
      while (d > 3.14159f) d -= 6.28318f;
      while (d < -3.14159f) d += 6.28318f;
      V.turret_yaw[c] += d * clampf(dt * 8, 0, 1);
      cw_node3d_set_rotation(V.turret[c], (t3_vec3){ 0, V.turret_yaw[c], 0 });
    }
  }
  sound_engine(engine > 1 ? 1 : engine, engine_pan);
}

static void draw_dice(const cr_game *g, float dt) {
  (void)dt;
  const item *it = V.qn ? &V.q[0] : NULL;
  const cr_state *s = it ? (it->kind == I_ROLL ? &it->after : &it->before) : &V.shown;
  bool rolling = it && it->kind == I_ROLL;
  bool show = s->phase == CR_P_DIE || s->phase == CR_P_CAR || s->phase == CR_P_PATH || rolling || (it && it->kind == I_DRIVE);
  for (int i = 0; i < CR_DICE; i++) {
    cw_node_set(V.die[i], "visible", cw_val_bool(show));
    if (!show) continue;
    t3_vec3 p;
    t3_quat q;
    if (rolling) bk_die_pose(&V.throw_[i], (float)V.t / 60.0f, &p, &q);
    else {
      bk_die_throw th = bk_die_throw_make(tray_slot(i), tray_slot(i), s->dice[i] ? s->dice[i] : 1, (uint64_t)i * 31u);
      bk_die_pose(&th, 99, &p, &q);
      bool used = s->die_used[i];
      if (used) p.y -= 0.12f, p.z += 0.25f;
      if (!used && (s->phase == CR_P_CAR || s->phase == CR_P_PATH) && s->die == i) p.y += 0.25f; /* the die in hand */
    }
    cw_node3d_set_position(V.die[i], p);
    cw_node3d_set_quaternion(V.die[i], q);
  }
  /* the damage die: thrown beside the target, then at rest until the shot is done */
  bool dd = it && it->kind == I_SHOT;
  cw_node_set(V.ddie, "visible", cw_val_bool(dd));
  if (dd) {
    t3_vec3 p;
    t3_quat q;
    bk_die_pose(&V.dthrow, (float)V.t / 60.0f, &p, &q);
    cw_node3d_set_position(V.ddie, p);
    cw_node3d_set_quaternion(V.ddie, q);
  }
  /* the falling boulder */
  bool fall = it && it->kind == I_ROCK;
  cw_node_set(V.boulder, "visible", cw_val_bool(fall));
  if (fall) {
    float k = clampf((float)V.t / (float)fast_len(40), 0, 1);
    t3_vec3 at = cell(it->after.last_rock_row, it->after.last_rock_lane);
    float side = (1 - k) * -3.5f;
    at.y = 0.17f + (1 - k * k) * 5.0f, at.z += side;
    cw_node3d_set_position(V.boulder, at);
    cw_node3d_set_rotation(V.boulder, (t3_vec3){ k * 5.0f, k * 2.0f, 0 });
  }
  (void)g;
}

static void draw_marks(const cr_game *g) {
  const cr_state *s = cr_game_state(g);
  int turn = bk_match_over(g->match) ? -1 : bk_match_turn(g->match);
  bool person = turn >= 0 && !cr_game_is_cpu(g, turn) && g->standin_seat != turn;
  int cur = turn >= 0 ? bk_select_target(g->sel, turn) : -1;
  bool show = !g->busy && turn >= 0;
  cw_color col = turn >= 0 ? bk_seat_color(turn) : CW_WHITE;
  for (int t = 0; t < CR_TARGETS; t++) {
    bool on = show && bk_select_enabled(g->sel, t);
    cw_node_set(V.ring[t], "visible", cw_val_bool(on));
    if (!on) continue;
    t3_vec3 p = cw_node3d_position(V.target[t]);
    p.y = t < CR_T_CAR0 ? 0.02f : t == CR_T_HOLD || t == CR_T_PASS ? 0.13f : 0.03f;
    float glow = bk_select_glow(g->sel, turn, t);
    float bob = t == cur ? 0.015f * sinf((float)cw_time() * 2.0f) : 0;
    cw_node3d_set_position(V.ring[t], (t3_vec3){ p.x, p.y + bob, p.z });
    float sc = 1.0f + 0.12f * glow;
    if (t >= CR_T_DIE0 && t < CR_T_DIE0 + CR_DICE) sc *= 0.9f;
    cw_node3d_set_scale(V.ring[t], (t3_vec3){ sc, 1, sc });
    t3_material *m = V.ring_mat[t];
    float k = 0.35f + 0.65f * glow;
    bool enemy = t >= CR_T_CAR0 && t < CR_T_CAR0 + CR_MAX_CARS && s->phase == CR_P_ATTACK;
    cw_color c = enemy ? cw_rgba(1, 0.25f, 0.12f, 1) : col;
    m->emissive = (t3_color){ c.r * k, c.g * k, c.b * k }, m->emissive_intensity = 1.6f;
    m->color = (t3_color){ c.r * 0.2f, c.g * 0.2f, c.b * 0.2f };
  }
  /* the ghost car and the trail of the way under a person's cursor */
  for (int k = 0; k < 3; k++) cw_node_set(V.ghost[k], "visible", cw_val_bool(false));
  int ntrail = 0;
  if (show && s->phase == CR_P_PATH && cur >= CR_T_PATH0 && cur < CR_T_PATH0 + 3) {
    cr_drive d;
    if (cr_simulate(s, s->pick_car, s->dice[s->die], cur - CR_T_PATH0 - 1, &d)) {
      int kind = s->car[s->pick_car].kind;
      if (person) {
        t3_vec3 e = path_end(&d);
        if (d.home) e.x += 0.4f;
        cw_node_set(V.ghost[kind], "visible", cw_val_bool(true));
        cw_node3d_set_position(V.ghost[kind], e);
        float yaw = d.n > 1 ? yaw_of((float)(d.row[d.n - 1] - d.row[d.n - 2]), (float)(d.lane[d.n - 1] - d.lane[d.n - 2]) * CR_CELL_Z) : 0;
        cw_node3d_set_rotation(V.ghost[kind], (t3_vec3){ 0, yaw, 0 });
        V.st.ghosts++;
      }
      for (int i = 1; i < d.n - 1 && ntrail < CR_PATH_MAX; i++) {
        t3_vec3 p = cell(d.row[i], d.lane[i]);
        p.y = 0.02f;
        cw_node3d_set_position(V.trail[ntrail], p);
        cw_node_set(V.trail[ntrail++], "visible", cw_val_bool(true));
      }
    }
  }
  for (int i = ntrail; i < CR_PATH_MAX; i++) cw_node_set(V.trail[i], "visible", cw_val_bool(false));
  /* the ghost boulder */
  bool gb_on = show && person && s->phase == CR_P_ROCK && cur >= CR_T_LANE0 && cur < CR_T_LANE0 + CR_LANES - 2;
  cw_node_set(V.ghost_boulder, "visible", cw_val_bool(gb_on));
  if (gb_on) {
    t3_vec3 p = cw_node3d_position(V.target[cur]);
    p.y = 0.17f;
    cw_node3d_set_position(V.ghost_boulder, p);
  }
  /* the token: hold fire or pass */
  bool tok = show && (s->phase == CR_P_ATTACK || s->phase == CR_P_ROCK);
  cw_node_set(V.hold_token, "visible", cw_val_bool(tok));
}

/* the programs survey (CINDERRUN_SURVEY=1): every material, ghost and effect on screen at once, so the program table
 * holds each state the game can draw */
static void survey(void) {
  static int frames;
  frames++;
  for (int c = 0; c < CR_MAX_CARS; c++) {
    cw_node_set(V.car[c], "visible", cw_val_bool(true));
    cw_node_set(V.car_live[c], "visible", cw_val_bool(true));
    cw_node_set(V.car_char[c], "visible", cw_val_bool(true));
    cw_node3d_set_position(V.car[c], cell((float)(c % 6) * 3, (float)(c / 6) * 3 + 1));
    fx_fire(c, true, cell((float)(c % 6) * 3, (float)(c / 6) * 3 + 1));
    fx_dust(c, true, cell((float)(c % 6) * 3, (float)(c / 6) * 3 + 1), 1);
  }
  for (int k = 0; k < 3; k++) cw_node_set(V.ghost[k], "visible", cw_val_bool(true)), cw_node3d_set_position(V.ghost[k], cell(2 + 4 * (float)k, 7));
  cw_node_set(V.ghost_boulder, "visible", cw_val_bool(true)), cw_node3d_set_position(V.ghost_boulder, cell(9, 5));
  cw_node_set(V.boulder, "visible", cw_val_bool(true)), cw_node3d_set_position(V.boulder, cell(10, 2));
  cw_node_set(V.ddie, "visible", cw_val_bool(true)), cw_node3d_set_position(V.ddie, cell(11, 4));
  cw_node_set(V.hold_token, "visible", cw_val_bool(true));
  cw_node_set(V.finish_gate, "visible", cw_val_bool(true));
  for (int i = 0; i < CR_PATH_MAX; i++) cw_node_set(V.trail[i], "visible", cw_val_bool(true)), cw_node3d_set_position(V.trail[i], cell((float)i, 4));
  for (int t = 0; t < CR_TARGETS; t++) cw_node_set(V.ring[t], "visible", cw_val_bool(true)), cw_node3d_set_position(V.ring[t], cell((float)(t % 18), (float)(t / 18) + 2));
  for (int i = 0; i < 4; i++) {
    cw_node_set(V.rock[i], "visible", cw_val_bool(true)), cw_node3d_set_position(V.rock[i], cell(1 + (float)i, 6));
    cw_node_set(V.slick[i], "visible", cw_val_bool(true)), cw_node3d_set_position(V.slick[i], cell(5 + (float)i, 6));
    cw_node_set(V.vent[i], "visible", cw_val_bool(true)), cw_node3d_set_position(V.vent[i], cell(9 + (float)i, 6));
    cw_node_set(V.cinder[i], "visible", cw_val_bool(true)), cw_node3d_set_position(V.cinder[i], cell(13 + (float)i, 6));
    fx_vent(i, true, cell(9 + (float)i, 6));
  }
  for (int sl = 0; sl <= CR_SECS; sl++) cw_node_set(V.slab[sl], "visible", cw_val_bool(true));
  if (frames % 40 == 10) {
    fx_explode(cell(6, 4)), fx_sparks(cell(8, 4), (t3_vec3){ 0, 1, 0 }), fx_puff(cell(10, 4), 1);
    fx_muzzle(cell(12, 4), (t3_vec3){ 1, 0, 0 }), fx_collapse(cell(0, 4));
  }
}

/* test switches for the car checks (tests/cinderrun-cars.mjs) and close-ups:
 * CINDERRUN_TEST_LINEUP=<three letters, or none>[crew]: d h s a Dart, Hammer or Sting (D H S its wreck) of crews 1, 2
 * and 3 (or all of the crew named after them) side by side across the middle row, square to the road, with no glow and
 * no shadow; every other car, the road's hazards and their smoke hidden.
 * CINDERRUN_TEST_CLOSE=<crew 1 to 4>: the camera close on that crew's cars (on the lineup when there is one), from the
 * table camera's side. */
static void no_cast(t3_object *o) {
  o->cast_shadow = false;
  for (int i = 0; i < o->child_count; i++) no_cast(o->children[i]);
}
static void test_views(void) {
  const char *lu = cw_test_env("CINDERRUN_TEST_LINEUP"), *cl = cw_test_env("CINDERRUN_TEST_CLOSE");
  if (lu && *lu) {
    size_t len = strlen(lu);
    int crew = len == 4 ? lu[3] - '1' : -1;
    if (strcmp(lu, "none") && len != 3 && !(len == 4 && crew >= 0 && crew < CR_MAX_TEAMS))
      CW_FATAL("CINDERRUN_TEST_LINEUP=%s: three of d h s D H S and a crew 1 to %d if one, or none", lu, CR_MAX_TEAMS);
    for (int c = 0; c < CR_MAX_CARS; c++) cw_node_set(V.car[c], "visible", cw_val_bool(false)), fx_dust(c, false, (t3_vec3){ 0 }, 0), fx_fire(c, false, (t3_vec3){ 0 });
    for (int i = 0; i < POOL_ROCK; i++) cw_node_set(V.rock[i], "visible", cw_val_bool(false));
    for (int i = 0; i < POOL_FLAT; i++)
      cw_node_set(V.slick[i], "visible", cw_val_bool(false)), cw_node_set(V.vent[i], "visible", cw_val_bool(false)), cw_node_set(V.cinder[i], "visible", cw_val_bool(false));
    for (int i = 0; i < CR_FX_VENTS; i++) fx_vent(i, false, (t3_vec3){ 0 });
    for (int i = 0; strcmp(lu, "none") && i < 3; i++) {
      const char *k = strchr("dhsDHS", lu[i]);
      if (!k) CW_FATAL("CINDERRUN_TEST_LINEUP=%s: three of d h s D H S, or none", lu);
      int kind = (int)(k - "dhsDHS") % 3, c = (crew >= 0 ? crew : i) * CR_CARS_PER + kind;
      bool wreck = k - "dhsDHS" >= 3;
      cw_node_set(V.car[c], "visible", cw_val_bool(true));
      cw_node3d_set_position(V.car[c], cell((CR_ROWS - 1) * 0.5f, 2 + 2 * i));
      cw_node3d_set_quaternion(V.car[c], (t3_quat){ 0, 0, 0, 1 });
      cw_node_set(V.car_live[c], "visible", cw_val_bool(!wreck));
      cw_node_set(V.car_char[c], "visible", cw_val_bool(wreck));
      cw_node_set(V.glow[c], "visible", cw_val_bool(false));
      if (!V.test_lineup) no_cast(cw_node3d_object(V.car[c])); /* the session is a test: its cars stay shadowless */
      if (cw_node_valid(V.turret[c])) cw_node3d_set_rotation(V.turret[c], (t3_vec3){ 0, 0, 0 });
    }
    V.test_lineup = true;
  }
  if (cl && *cl) {
    int team = atoi(cl) - 1;
    if (team < 0 || team >= CR_MAX_TEAMS) CW_FATAL("CINDERRUN_TEST_CLOSE=%s: a crew 1 to %d", cl, CR_MAX_TEAMS);
    if (!V.test_cam) V.cam0 = cw_node3d_position(V.cam), V.test_cam = true;
    t3_vec3 at = { 0 };
    int n = 0;
    for (int c = 0; c < CR_MAX_CARS; c++) {
      if ((!V.test_lineup && c / CR_CARS_PER != team) || !cw_node_visible_in_tree(V.car[c])) continue;
      t3_vec3 p = cw_node3d_position(V.car[c]);
      at.x += p.x, at.y += p.y, at.z += p.z, n++;
    }
    if (n) {
      at.x /= (float)n, at.y /= (float)n, at.z /= (float)n;
      const float k = 0.42f;
      cw_node3d_set_position(V.cam, (t3_vec3){ at.x + (V.cam0.x) * k, at.y + V.cam0.y * k, at.z + (V.cam0.z - 0.2f) * k });
      cw_node3d_look_at(V.cam, (t3_vec3){ at.x, at.y + 0.18f, at.z }, (t3_vec3){ 0, 1, 0 });
    }
  }
}

/* Keep the rubber below the car and its underglow. Reconstruct both wheel
 * tracks from the drive so a road scroll or undo never joins two moves. */
static void skid_tracks(void) {
  const item *it = V.qn ? &V.q[0] : NULL;
  const cr_drive *d = it && it->kind == I_DRIVE && bk_accents_enabled() ? &it->after.drive : NULL;
  int used = 0;
  if (d && d->n > 1) {
    int kind = it->before.car[d->car].kind;
    float head = drive_progress((float)V.t / fast_len((d->n - 1) * STEP_T)) * (d->n - 1);
    float fade = clampf((it->len - V.t) / (float)fast_len(10), 0, 1);
    for (int i = 0; i < d->n - 1 && i < head; i++) {
      bool turn = d->lane[i] != d->lane[i + 1];
      bool lock = (i == d->n - 2 && d->bump != CR_B_NONE) || d->event[i + 1] == CR_E_SLICK;
      bool straighten = i && d->lane[i] != d->lane[i - 1];
      if (!turn && !lock && !straighten) continue;
      float ink = clampf(1 - (head - i - 1) / 3, 0, 1) * fade;
      if (ink <= 0) continue;
      t3_vec3 a = cell(d->row[i], d->lane[i]), b = cell(d->row[i + 1], d->lane[i + 1]);
      float dx = b.x - a.x, dz = b.z - a.z, yaw = yaw_of(dx, dz);
      float len = sqrtf(dx * dx + dz * dz) * fminf(head - i, 1);
      if (len <= .001f) continue;
      /* Anchor each joint on the rear axle at the lane centre. Both runs
       * meet even where the car straightens after a diagonal slide. */
      float rear = .36f * GLOW_L[kind];
      V.rubber[used]->opacity = (turn || lock ? .83f : .54f) * ink;
      V.rubber[used]->version++;
      for (int j = 0; j < 2; j++) {
        float side = (j ? .34f : -.34f) * GLOW_W[kind];
        cw_node n = V.skid[used][j];
        cw_node3d_set_position(n, (t3_vec3){a.x - rear + .5f * len * cosf(yaw), .007f,
                                           a.z + side - .5f * len * sinf(yaw)});
        cw_node3d_set_rotation(n, (t3_vec3){0, yaw, 0});
        cw_node3d_set_scale(n, (t3_vec3){len, 1, .15f * GLOW_W[kind]});
        cw_node_set(n, "visible", cw_val_bool(true));
      }
      used++;
      bk_accent_count();
    }
  }
  for (int i = used; i < V.skid_count; i++)
    for (int j = 0; j < 2; j++) cw_node_set(V.skid[i][j], "visible", cw_val_bool(false));
  V.skid_count = used;
}

void view_frame(const cr_game *g, float dt) {
  if (!V.have || !g->match) return;
  V.frame_dt = dt;
  draw_road(g);
  skid_tracks();
  draw_cars(g, dt);
  draw_dice(g, dt);
  draw_marks(g);
  const char *sv = cw_test_env("CINDERRUN_SURVEY");
  V.survey = sv && strcmp(sv, "0");
  if (V.survey) survey();
  test_views();
  bk_deltas_update(&V.deltas, dt);
}

cw_vec2 view_cell_px(float row, float lane, cw_vec2 canvas) {
  t3_vec3 p = cell(row, lane);
  return cw_camera3d_world_to_screen(V.cam, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, NULL);
}

/* ── the words on the table ── */
/* a car's badge: its crew's colour, the hull it has left as a big number, and a thin bar of how much of its hull that is */
static void badge(cw_vec2 at, int hull, int max, cw_color col, float u, float alpha) {
  float s = u * 1.6f; /* 32 px at 1080p */
  cw_rect r = cw_rect_make(at.x - s * 0.5f, at.y - s, s, s);
  cw_r2d_round_rect(cw_rect_make(r.x - u * 0.12f, r.y - u * 0.12f, r.w + u * 0.24f, r.h + u * 0.24f), u * 0.4f, 6, cw_rgba(0.03f, 0.02f, 0.02f, 0.85f * alpha));
  cw_r2d_round_rect(r, u * 0.32f, 6, cw_rgba(col.r * 0.85f, col.g * 0.85f, col.b * 0.85f, alpha));
  char num[12];
  snprintf(num, sizeof num, "%d", hull);
  cw_text_style st = { .size = u * 1.45f, .color = cw_rgba(1, 1, 1, alpha) };
  cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), num, &st);
  cw_r2d_text(cw_ui_font_sans(), num, cw_v2(at.x - m.width * 0.5f, r.y + (s - u * 1.45f) * 0.35f), &st);
  float k = (float)hull / (float)max;
  cw_r2d_rect(cw_rect_make(r.x, r.y + s + u * 0.15f, r.w, u * 0.22f), cw_rgba(0.1f, 0.08f, 0.07f, 0.9f * alpha));
  cw_r2d_rect(cw_rect_make(r.x, r.y + s + u * 0.15f, r.w * k, u * 0.22f), k > 0.5f ? cw_rgba(0.9f, 0.9f, 0.85f, alpha) : cw_rgba(1, 0.45f, 0.15f, alpha));
}

void view_hud(const cr_game *g, cw_vec2 sz, float dt) {
  (void)dt;
  cw_rect vp = { 0, 0, sz.x, sz.y };
  float u = sz.y / 54.0f; /* 20 px at 1080p */
  bk_marks_draw(&V.accents, V.cam);
  /* a badge over each running car: its crew and the hull it has left */
  for (int c = 0; c < CR_MAX_CARS; c++) {
    pose p = car_pose(c);
    const cr_state *s = V.qn ? &V.q[0].before : &V.shown;
    if (!p.shown || p.wreck || s->car[c].state != CR_RUN) continue;
    cw_vec2 q = cw_camera3d_world_to_screen(V.cam, vp, (t3_vec3){ p.at.x, BADGE_Y[s->car[c].kind], p.at.z }, NULL);
    int turn = g->busy || bk_match_over(g->match) ? -1 : bk_match_turn(g->match);
    float alpha = turn < 0 || c / CR_CARS_PER == turn ? 1.0f : 0.7f;
    badge(q, s->car[c].hull, cr_hull_max(s->car[c].kind), bk_seat_color(c / CR_CARS_PER), u, alpha);
  }
  /* the token's word: what it does (hold fire, or pass from the ridge) */
  if (!g->busy && !bk_match_over(g->match)) {
    const cr_state *s = cr_game_state(g);
    int t = s->phase == CR_P_ATTACK ? CR_T_HOLD : s->phase == CR_P_ROCK ? CR_T_PASS : -1;
    if (t >= 0 && bk_select_enabled(g->sel, t)) {
      const char *w = t == CR_T_HOLD ? "Hold fire" : "Pass";
      cw_vec2 q = cw_camera3d_world_to_screen(V.cam, vp, (t3_vec3){ TOKEN_AT.x, 0.2f, TOKEN_AT.z + 0.75f }, NULL);
      cw_text_style ts = { .size = u * 1.3f, .color = cw_rgba(1, 0.93f, 0.8f, 1), .outline_width = 1.5f };
      cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), w, &ts);
      cw_r2d_text(cw_ui_font_sans(), w, cw_v2(q.x - m.width * 0.5f, q.y), &ts);
    }
  }
  bk_deltas_draw(&V.deltas, cw_ui_font_sans(), u * 2.2f);
}

/* ── for the tooltips (tips.c): where the table's things are on the canvas ── */
const cr_state *view_table_state(void) { return V.qn ? &V.q[0].before : &V.shown; }
cw_rect view_rect(t3_vec3 c, float hx, float hz, cw_vec2 canvas) {
  cw_rect vp = { 0, 0, canvas.x, canvas.y };
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = cw_camera3d_world_to_screen(V.cam, vp, (t3_vec3){ c.x + (i & 1 ? hx : -hx), c.y, c.z + (i & 2 ? hz : -hz) }, NULL);
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
t3_vec3 view_cell(float row, float lane) { return cell(row, lane); }
bool view_car_at(int c, t3_vec3 *at) {
  pose p = car_pose(c);
  *at = p.at;
  return p.shown && !p.wreck;
}
