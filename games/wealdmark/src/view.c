/* Wealdmark: the landscape in 3D and the HUD over it. See view.h. */
#include "boardkit/bk_accent.h"
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "three.h"

#define TOP_PX 256
#define HALF 0.49f

typedef struct tile_view {
  cw_node root;
  int kind, rot, x, y;
  float drop;   /* 0..1: falling into place */
  bool live;
} tile_view;

/* the wardens' two poses: standing (lanes, towns, chapels) and lying on its back (a meadow) */
enum { POSE_STAND = 0, POSE_LIE, POSES };
#define FIG_CAP 160 /* instances a pose: the table's 28, or the lineup's every segment of every kind */
#define LINEUP_CAP FIG_CAP

/* one warden drawn this frame */
typedef struct fig_inst {
  t3_vec3 at;      /* its foot on the land */
  float yaw, scale;
  int seat, pose;
  bool settled;    /* standing still on a tile that has landed (the grounding check reads these) */
} fig_inst;

/* a warden figure: at home (hidden), stepping down onto a tile, standing, or going home */
enum { FIG_HOME = 0, FIG_DROP, FIG_STAND, FIG_LEAVE };
typedef struct fig_view {
  int mode;
  int pose;     /* POSE_STAND, or POSE_LIE on a meadow */
  int tile, seg;
  float t;
  t3_vec3 at;
} fig_view;

static struct {
  cw_tree *tree;
  cw_node world, camera, logic, sun, root;
  t3_material *top_mat[WM_KINDS];
  cw_texture top2d[WM_KINDS];
  t3_material *side_mat, *prop_mat;
  t3_geometry *top_geo, *side_geo;
  /* the wardens (models/wardens.glb): instanced, a mesh a pose for the bodies and one for their dark outlines (the
   * shell's back faces), and one for the soft shadows under them */
  t3_geometry *fig_geo[POSES], *rim_geo[POSES], *old_geo;
  t3_instanced_mesh *fig_im[POSES], *rim_im[POSES], *blob_im;
  t3_material *fig_mat, *old_mat, *mask_mat, *mask_rim_mat, *rim_mat, *blob_mat, *ghost_mat[BK_MAX_SEATS];
  fig_inst figs[FIG_CAP];
  int nfigs, mode_now;
  float lift;
  /* the lineup (WEALDMARK_LINEUP=<seat 1..4>): every tile kind, a warden on each of its segments */
  int lineup;
  wm_state lineup_state;
  int32_t lineup_n, lineup_kind[LINEUP_CAP], lineup_type[LINEUP_CAP], lineup_box[LINEUP_CAP * 4], lineup_tile[WM_KINDS * 8], canvas[2];
  int32_t grounded_checked, ground_gap_um, floating, fig_tris[POSES];
  tile_view tile[WM_TILE_TOTAL];
  cw_node ghost;
  int ghost_kind, ghost_seed;
  int ghosts_shown;
  fig_view fig[BK_MAX_SEATS][WM_WARDENS];
  cw_node ghost_fig[BK_MAX_SEATS][POSES];
  wm_state prev;
  bool have_prev;
  struct { t3_vec3 at; int value; cw_color col; float age; bool live; } pop[24]; /* score popups, anchored on the land */
  bk_counter score[BK_MAX_SEATS];
  float time;
  t3_vec3 cam_eye, cam_at;
  bool cam_snap;
  cw_sound snd_thunk, snd_click, snd_chime, snd_draw;
  bool sound_ok;
  int moving, figs_shown;
  bool attract;
  wm_state attract_state;
  int players;
  int last_draw_cur;
  cw_texture big2d[WM_KINDS]; /* tile tops painted large for the tooltip's close-up (made when first shown) */
  bk_marks accents;
} V;

/* ── helpers ─────────────────────────────────────────────────────────── */

static cw_node mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast;
  m->base.receive_shadow = receive;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("wealdmark: could not attach the mesh of %s", name);
  t3_release(m);
  return n;
}

static t3_material *physical(uint32_t rgb, float rough, float metal) {
  t3_material *m = t3_mesh_physical_material_new(rgb);
  m->roughness = rough;
  m->metalness = metal;
  return m;
}

/* Wealdmark's seat colours (the HUD's and the wardens'): saturated and bright enough to stand off green meadow, brown
 * lanes and grey towns, and apart from each other under the common colour blindnesses (tests/wealdmark-pawns.mjs
 * measures both): scarlet, cornflower blue, rose, sunflower. The kit's palette (bk_seat_color) put its green on the
 * meadow's green and its red and green together for a red-green blind eye; a mint in its place still sat too near the
 * meadow once lit. */
static const uint32_t SEAT_RGB[BK_MAX_SEATS] = { 0xe0301e, 0x2f6ff0, 0xff7ad0, 0xffd21a };
cw_color wm_seat_color(int seat) { return cw_hex(SEAT_RGB[((seat % 4) + 4) % 4] << 8 | 0xff); }

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static void show(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }
static t3_quat yaw_q(float a) { return t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, a); }
static t3_quat turn_q(int rot) { return yaw_q(-1.5707963f * (float)rot); }

/* ── sounds (synthesised: a tile set down on wood, a warden's click, a chime when something scores, a tile drawn) ── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 2 ? 14 : 5) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 4321u + (uint32_t)kind * 7919u;
  float lp = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    float v = 0;
    switch (kind) {
    case 0: /* thunk: a thick tile set on the table */
      lp += (noise - lp) * 0.08f;
      v = (sinf(6.2832f * 150 * t) * 0.6f + sinf(6.2832f * 310 * t) * 0.25f) * expf(-t * 28) + lp * expf(-t * 60) * 1.4f;
      break;
    case 1: /* click: a wooden figure set down */
      v = (sinf(6.2832f * 1800 * t) * 0.4f + sinf(6.2832f * 2700 * t) * 0.2f) * expf(-t * 90) + noise * expf(-t * 400) * 0.3f;
      break;
    case 2: /* chime: three soft notes rising */
      for (int k = 0; k < 3; k++) {
        float at = 0.12f * k, f = k == 0 ? 523.25f : k == 1 ? 659.25f : 783.99f;
        if (t > at) v += sinf(6.2832f * f * (t - at)) * expf(-(t - at) * 3.2f) * fminf(1, (t - at) * 300) * 0.32f;
      }
      break;
    default: /* draw: a soft slide */
      lp += (noise - lp) * 0.2f;
      v = lp * sinf(3.1416f * fminf(1, t / 0.32f)) * 0.5f;
    }
    pcm[i] = v * 0.6f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

static void play(cw_sound s, float vol, float pitch) {
  if (!V.sound_ok) return;
  cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch });
}

/* ── the scene ───────────────────────────────────────────────────────── */

cw_node view_logic_camera(void) { return V.logic; }

static cw_node build_tile(cw_node parent, int k, uint32_t seed) {
  cw_node root = cw_node_new("Node3D", "Tile");
  cw_node_add_child(parent, root);
  mesh_node(root, "Top", V.top_geo, V.top_mat[k], false, true);
  mesh_node(root, "Earth", V.side_geo, V.side_mat, true, true);
  t3_geometry *pg = art_tile_props(k, seed);
  if (pg) {
    cw_node p = mesh_node(root, "Props", pg, V.prop_mat, true, true);
    cw_node3d_set_position(p, (t3_vec3){ 0, MG_TILE_H, 0 });
    t3_release(pg);
  }
  return root;
}

/* a "+n" rising from a point on the land, in a seat's colour (anchored in 3D so the camera may move under it) */
static void pop_add(t3_vec3 at, int value, cw_color col) {
  int k = 0;
  for (int i = 0; i < 24; i++) {
    if (!V.pop[i].live) { k = i; break; }
    if (V.pop[i].age > V.pop[k].age) k = i;
  }
  V.pop[k].at = at, V.pop[k].value = value, V.pop[k].col = col, V.pop[k].age = 0, V.pop[k].live = true;
}

static uint32_t tile_seed(int t, int k) { return (uint32_t)t * 7919u + (uint32_t)k * 104729u + 17u; }

/* ── the wardens ─────────────────────────────────────────────────────── */

/* The figures are modelled in Blender (models/wardens.blend) and drawn from assets/models/wardens.glb: a chunky cut-wood
 * figure (a hooded head, broad shoulders, short arms, feet planted apart), bevelled all round, in two poses, standing and
 * lying on its back (a farmer in a meadow), each with a shell a hair outside it whose back faces draw a thin dark
 * outline, so a warden never melts into a tile of its own tone. Painted in the seat's colour over light grain, matte,
 * with a soft round shadow under it. One instanced mesh a pose for the bodies, one for the outlines, one for all the
 * shadows: a handful of draws however many wardens stand. */
static const char *const FIG_NAMES[POSES] = { "warden_stand", "warden_lie" };
static const char *const RIM_NAMES[POSES] = { "warden_stand_rim", "warden_lie_rim" };

static void take_fig(t3_object *o, void *user) {
  (void)user;
  if (o->type != T3_MESH) return;
  const char *name = NULL;
  for (t3_object *p = o; p && !name; p = p->parent)
    for (int k = 0; k < POSES && !name; k++)
      if (p->name && (strcmp(p->name, FIG_NAMES[k]) == 0 || strcmp(p->name, RIM_NAMES[k]) == 0)) name = p->name;
  if (!name) CW_FATAL("wealdmark: wardens.glb has a mesh '%s' that is no warden part", o->name ? o->name : "?");
  t3_geometry *g = ((t3_mesh *)o)->geometry;
  for (int k = 0; k < POSES; k++) {
    t3_geometry **slot = strcmp(name, FIG_NAMES[k]) == 0 ? &V.fig_geo[k] : strcmp(name, RIM_NAMES[k]) == 0 ? &V.rim_geo[k] : NULL;
    if (!slot) continue;
    if (*slot) CW_FATAL("wealdmark: wardens.glb has two %s meshes", name);
    t3_retain(g);
    if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
    *slot = g;
  }
}

static t3_color lin_color(cw_color c) {
  float v[3] = { c.r, c.g, c.b };
  for (int i = 0; i < 3; i++) v[i] = v[i] <= 0.04045f ? v[i] / 12.92f : powf((v[i] + 0.055f) / 1.055f, 2.4f);
  return (t3_color){ v[0], v[1], v[2] };
}

static t3_instanced_mesh *fig_mesh(const char *name, t3_geometry *g, t3_material *m, bool cast) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, FIG_CAP);
  im->count = 0;
  im->mesh.base.cast_shadow = cast;
  im->mesh.base.receive_shadow = true;
  im->mesh.base.frustum_culled = false; /* the instances move every frame: never culled as a whole */
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(V.root, n);
  if (!cw_mesh3d_set_procedural(n, &im->mesh)) CW_FATAL("wealdmark: could not attach the %s instances", name);
  t3_release(im); /* the node holds it */
  return im;
}

static void build_wardens(void) {
  cw_res r = cw_res_load("models/wardens.glb", CW_RES_GLTF);
  const cw_gltf *gl = cw_res_gltf(r);
  if (!gl) CW_FATAL("wealdmark: models/wardens.glb did not load");
  t3_object_traverse(gl->gltf->scene, take_fig, NULL);
  for (int k = 0; k < POSES; k++) {
    if (!V.fig_geo[k] || !V.rim_geo[k]) CW_FATAL("wealdmark: wardens.glb lacks %s or its outline", FIG_NAMES[k]);
    if (!V.fig_geo[k]->attributes[T3_ATTR_UV]) CW_FATAL("wealdmark: wardens.glb: %s has no uvs (the grain)", FIG_NAMES[k]);
    t3_attribute *ix = V.fig_geo[k]->index;
    V.fig_tris[k] = (ix ? ix->count : V.fig_geo[k]->attributes[T3_ATTR_POSITION]->count) / 3;
  }
  /* painted wood: white under the instance's seat colour, light grain, matte */
  uint8_t *px = malloc(128 * 128 * 4);
  art_grain(128, px);
  t3_texture *grain = t3_texture_new(128, 128, px);
  grain->wrap_s = grain->wrap_t = T3_REPEAT;
  V.fig_mat = physical(0xffffff, 0.66f, 0);
  t3_material_set_map(V.fig_mat, grain);
  t3_release(grain);
  V.rim_mat = physical(0x1a120c, 0.95f, 0);
  V.rim_mat->side = T3_BACK_SIDE;
  art_blob(64, px);
  t3_texture *blob = t3_texture_new(64, 64, px);
  free(px);
  V.blob_mat = t3_mesh_basic_material_new(0x000000);
  t3_material_set_map(V.blob_mat, blob);
  t3_release(blob);
  V.blob_mat->transparent = true;
  V.blob_mat->opacity = 0.5f;
  V.blob_mat->depth_write = false;
  /* the controls' looks: the old figure as it was (WEALDMARK_TEST_OLD_PAWNS), and a flat magenta silhouette
   * (WEALDMARK_TEST_MASK) that tells the check which pixels are a warden */
  V.old_mat = physical(0xffffff, 0.5f, 0);
  V.old_mat->clearcoat = 0.35f;
  V.old_mat->clearcoat_roughness = 0.4f;
  V.mask_mat = t3_mesh_basic_material_new(0xff00ff);
  V.mask_mat->tone_mapped = false;
  V.mask_mat->fog = false;
  V.mask_rim_mat = t3_material_clone(V.mask_mat);
  V.mask_rim_mat->side = T3_BACK_SIDE;
  V.old_geo = art_warden();
  for (int k = 0; k < POSES; k++) {
    V.fig_im[k] = fig_mesh(FIG_NAMES[k], V.fig_geo[k], V.fig_mat, true);
    V.rim_im[k] = fig_mesh(RIM_NAMES[k], V.rim_geo[k], V.rim_mat, false);
  }
  t3_geometry *plane = t3_plane_geometry_new(1, 1, 1, 1);
  V.blob_im = fig_mesh("warden_shadows", plane, V.blob_mat, false);
  V.blob_im->mesh.base.receive_shadow = false;
  t3_release(plane);
  /* ghosts (the spot a person's choice would stand on): one a seat and pose */
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    V.ghost_mat[s] = physical(0xffffff, 0.66f, 0);
    V.ghost_mat[s]->color = lin_color(wm_seat_color(s));
    for (int k = 0; k < POSES; k++) {
      V.ghost_fig[s][k] = mesh_node(V.root, "GhostWarden", V.fig_geo[k], V.ghost_mat[s], false, false);
      if (bk_ghost_set(V.ghost_fig[s][k], 0.8f) != 1) CW_FATAL("wealdmark: the ghost warden has not its one mesh");
      show(V.ghost_fig[s][k], false);
    }
  }
}

static void use_material(t3_mesh *m, t3_material *mat) {
  if (m->materials[0] == mat) return;
  t3_retain(mat);
  t3_release(m->materials[0]);
  m->materials[0] = mat;
}

static void use_geometry(t3_mesh *m, t3_geometry *g) {
  if (m->geometry == g) return;
  t3_retain(g);
  t3_release(m->geometry);
  m->geometry = g;
}

/* the test switches, bits: OLD the old figures (WEALDMARK_TEST_OLD_PAWNS=1), MASK flat magenta silhouettes
 * (WEALDMARK_TEST_MASK=1), NONE no wardens at all (WEALDMARK_TEST_NO_PAWNS=1); WEALDMARK_TEST_LIFT=<tiles> lifts them */
enum { FIG_OLD = 1, FIG_MASK = 2, FIG_NONE = 4 };
static bool on_env(const char *name) {
  const char *e = cw_test_env(name);
  return e && *e == '1';
}
static int fig_mode(void) {
  const char *e = cw_test_env("WEALDMARK_TEST_LIFT");
  V.lift = e && *e ? (float)atof(e) : 0;
  return (on_env("WEALDMARK_TEST_OLD_PAWNS") ? FIG_OLD : 0) | (on_env("WEALDMARK_TEST_MASK") ? FIG_MASK : 0) |
         (on_env("WEALDMARK_TEST_NO_PAWNS") ? FIG_NONE : 0);
}

/* the instances of V.figs: matrices, colours, the shadows; and the grounding measurement */
static void draw_figs(void) {
  int mode = fig_mode();
  if (mode != V.mode_now) {
    V.mode_now = mode;
    for (int k = 0; k < POSES; k++) {
      use_material(&V.fig_im[k]->mesh, mode & FIG_MASK ? V.mask_mat : mode & FIG_OLD ? V.old_mat : V.fig_mat);
      use_geometry(&V.fig_im[k]->mesh, mode & FIG_OLD ? V.old_geo : V.fig_geo[k]);
      use_material(&V.rim_im[k]->mesh, mode & FIG_MASK ? V.mask_rim_mat : V.rim_mat);
      V.fig_im[k]->mesh.base.cast_shadow = !(mode & FIG_MASK);
    }
  }
  float tile_top = V.top_geo->bounding_box.max.y;
  int n[POSES] = { 0 }, nb = 0;
  int32_t worst = 0, floating = 0, checked = 0;
  for (int i = 0; i < V.nfigs && !(mode & FIG_NONE); i++) {
    const fig_inst *f = &V.figs[i];
    int k = f->pose;
    t3_mat4 m;
    bool old = mode & FIG_OLD;
    float sc = old ? 2.0f * f->scale : f->scale;
    t3_vec3 at = { f->at.x, f->at.y + V.lift, f->at.z };
    t3_mat4_compose(&m, at, yaw_q(old ? 0.4f * (float)(i % WM_WARDENS) : f->yaw), (t3_vec3){ sc, sc, sc });
    int j = n[k]++;
    t3_instanced_mesh_set_matrix_at(V.fig_im[k], j, &m);
    cw_color oc = bk_seat_color(f->seat); /* the old figures took the kit's colours as they were */
    t3_color col = mode & FIG_MASK ? (t3_color){ 1, 1, 1 } : old ? (t3_color){ oc.r, oc.g, oc.b } : lin_color(wm_seat_color(f->seat));
    t3_instanced_mesh_set_color_at(V.fig_im[k], j, col);
    if (!old) {
      t3_instanced_mesh_set_matrix_at(V.rim_im[k], j, &m);
      t3_instanced_mesh_set_color_at(V.rim_im[k], j, (t3_color){ 1, 1, 1 });
    }
    if (!old && !(mode & FIG_MASK)) { /* the soft shadow: a disc under a standing figure, a longer one under a lying one */
      t3_mat4 b;
      t3_quat q = t3_quat_multiply(yaw_q(f->yaw), t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -1.5707963f));
      float bw = (k == POSE_LIE ? 0.36f : 0.34f) * f->scale, bh = (k == POSE_LIE ? 0.42f : 0.24f) * f->scale;
      t3_mat4_compose(&b, (t3_vec3){ f->at.x, tile_top + 0.003f, f->at.z }, q, (t3_vec3){ bw, bh, 1 });
      t3_instanced_mesh_set_matrix_at(V.blob_im, nb, &b);
      t3_instanced_mesh_set_color_at(V.blob_im, nb++, (t3_color){ 1, 1, 1 });
    }
    if (f->settled) { /* how far the figure's lowest point is off the tile's top, in millionths of a tile */
      const t3_geometry *g = V.fig_im[k]->mesh.geometry;
      float low = 1e9f;
      for (int c = 0; c < 8; c++) {
        t3_vec3 p = { c & 1 ? g->bounding_box.max.x : g->bounding_box.min.x, c & 2 ? g->bounding_box.max.y : g->bounding_box.min.y,
                      c & 4 ? g->bounding_box.max.z : g->bounding_box.min.z };
        p = t3_vec3_apply_mat4(p, &m);
        if (p.y < low) low = p.y;
      }
      int32_t gap = (int32_t)lroundf((low - tile_top) * 1e6f);
      if (abs(gap) > abs(worst)) worst = gap;
      floating += gap > 2000; /* above a five-hundredth of a tile: floating */
      checked++;
    }
  }
  for (int k = 0; k < POSES; k++) {
    V.fig_im[k]->count = n[k];
    V.rim_im[k]->count = mode & FIG_OLD ? 0 : n[k];
    for (t3_instanced_mesh *im = V.fig_im[k];; im = V.rim_im[k]) {
      im->instance_matrix->version++;
      if (im->instance_color) im->instance_color->version++;
      if (im == V.rim_im[k]) break;
    }
  }
  V.blob_im->count = nb;
  V.blob_im->instance_matrix->version++;
  if (V.blob_im->instance_color) V.blob_im->instance_color->version++;
  V.grounded_checked = checked, V.ground_gap_um = worst, V.floating = floating;
}

void view_init(cw_tree *t) {
  memset(&V, 0, sizeof V);
  wm_tiles_init();
  cw_debug_i32("wealdmark.lineup_n", &V.lineup_n);
  cw_debug_field("wealdmark.lineup_kind", V.lineup_kind, CW_DBG_I32, LINEUP_CAP);
  cw_debug_field("wealdmark.lineup_type", V.lineup_type, CW_DBG_I32, LINEUP_CAP);
  cw_debug_field("wealdmark.lineup_box", V.lineup_box, CW_DBG_I32, LINEUP_CAP * 4);
  cw_debug_field("wealdmark.lineup_tile", V.lineup_tile, CW_DBG_I32, WM_KINDS * 8);
  cw_debug_field("wealdmark.canvas", V.canvas, CW_DBG_I32, 2);
  cw_debug_i32("wealdmark.grounded_checked", &V.grounded_checked);
  cw_debug_i32("wealdmark.ground_gap_um", &V.ground_gap_um);
  cw_debug_i32("wealdmark.floating", &V.floating);
  cw_debug_field("wealdmark.fig_tris", V.fig_tris, CW_DBG_I32, POSES);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) V.world = cw_tree_root(t);
  V.camera = cw_node_get(V.world, "Camera");
  V.logic = cw_node_get(V.world, "Logic");
  V.sun = cw_node_get(V.world, "Sun");
  if (!cw_node_valid(V.camera) || !cw_node_valid(V.logic)) CW_FATAL("wealdmark: main.cwscene needs a Camera and a Logic camera");
  V.root = cw_node_new("Node3D", "Land");
  cw_node_add_child(V.world, V.root);

  /* the table: oak planks, wide */
  uint8_t *px = malloc(512 * 512 * 4);
  art_oak(512, px);
  t3_texture *oak = t3_texture_new(512, 512, px);
  oak->wrap_s = oak->wrap_t = T3_REPEAT;
  t3_material *wood = physical(0xc4b6a4, 0.62f, 0); /* a slightly darker oak, so the pale tiles and the figures stand off the table */
  t3_material_set_map(wood, oak);
  wood->clearcoat = 0.2f;
  wood->clearcoat_roughness = 0.5f;
  t3_release(oak);
  {
    t3_geometry *tg = t3_box_geometry_new(60, 1, 44, 1, 1, 1);
    /* the box's uvs span each face once: scale them so planks are a tile and a half wide */
    t3_attribute *uv = tg->attributes[T3_ATTR_UV];
    if (uv && uv->type == T3_FLOAT32) {
      float *d = (float *)uv->array;
      for (int i = 0; i < uv->count; i++) d[2 * i] *= 14, d[2 * i + 1] *= 10;
      uv->version++;
    }
    cw_node tb = mesh_node(V.root, "Table", tg, wood, false, true);
    cw_node3d_set_position(tb, (t3_vec3){ 0, -0.5f, 0 });
    t3_release(tg);
  }
  t3_release(wood);
  free(px);

  /* tile tops, painted once per kind (also as 2D pictures for the HUD's next-tile card) */
  px = malloc(TOP_PX * TOP_PX * 4);
  for (int k = 0; k < WM_KINDS; k++) {
    art_tile_top(k, TOP_PX, px);
    t3_texture *tx = t3_texture_new(TOP_PX, TOP_PX, px);
    tx->flip_y = false; /* row 0 is the north edge, at v 0 on the slab: unflipped, the paint lies as the props and the rules do */
    V.top_mat[k] = physical(0xffffff, 0.92f, 0);
    t3_material_set_map(V.top_mat[k], tx);
    t3_release(tx);
    V.top2d[k] = cw_texture_from_pixels(TOP_PX, TOP_PX, px, &(cw_texture_desc){ .mipmaps = true });
  }
  free(px);
  art_slab(HALF, MG_TILE_H, &V.top_geo, &V.side_geo);
  if (!V.top_geo->has_bounding_box) t3_geometry_compute_bounding_box(V.top_geo);
  V.side_mat = physical(0xffffff, 0.95f, 0);
  V.side_mat->vertex_colors = true;
  V.prop_mat = physical(0xffffff, 0.86f, 0);
  V.prop_mat->vertex_colors = true;

  build_wardens();
  V.ghost_kind = -1;
  V.snd_thunk = synth(0);
  V.snd_click = synth(1);
  V.snd_chime = synth(2);
  V.snd_draw = synth(3);
  V.sound_ok = true;
  V.last_draw_cur = -1;
}

static void clear_tiles(void) {
  for (int i = 0; i < WM_TILE_TOTAL; i++) {
    if (V.tile[i].live && cw_node_valid(V.tile[i].root)) cw_node_free(V.tile[i].root);
    memset(&V.tile[i], 0, sizeof V.tile[i]);
  }
  for (int s = 0; s < BK_MAX_SEATS; s++)
    for (int i = 0; i < WM_WARDENS; i++) V.fig[s][i].mode = FIG_HOME;
  V.nfigs = 0;
}

/* tile views follow the tiles laid: new ones drop in, taken-back ones go */
static void follow_tiles(const wm_state *s, bool animate) {
  V.moving = 0;
  for (int t = 0; t < WM_TILE_TOTAL; t++) {
    tile_view *tv = &V.tile[t];
    bool want = t < s->nplaced;
    if (tv->live && (!want || tv->kind != s->tk[t] || tv->rot != s->tr[t] || tv->x != s->tx[t] || tv->y != s->ty[t])) {
      cw_node_free(tv->root);
      tv->live = false;
    }
    if (want && !tv->live) {
      tv->root = build_tile(V.root, s->tk[t], tile_seed(t, s->tk[t]));
      tv->kind = s->tk[t], tv->rot = s->tr[t], tv->x = s->tx[t], tv->y = s->ty[t];
      tv->live = true;
      tv->drop = animate ? 0 : 1;
      if (animate) play(V.snd_thunk, 0.8f, 0.95f + 0.1f * (float)(t % 5) / 4.0f);
    }
  }
}

static void pose_tiles(float dt) {
  for (int t = 0; t < WM_TILE_TOTAL; t++) {
    tile_view *tv = &V.tile[t];
    if (!tv->live) continue;
    float before = tv->drop;
    if (tv->drop < 1) tv->drop = fminf(1, tv->drop + dt / 0.38f), V.moving++;
    if (before < .75f && tv->drop >= .75f)
      bk_mark_add(&V.accents, BK_LEAF, mg_table((float)tv->x+.5f, (float)tv->y+.5f, .1f));
    float d = tv->drop;
    /* falls from a hand's height and settles with a small, soft bounce */
    float h = d < 0.75f ? 0.9f * (1 - ease(d / 0.75f)) : 0.035f * sinf((d - 0.75f) / 0.25f * 3.14159f);
    t3_vec3 p = mg_table((float)tv->x + 0.5f, (float)tv->y + 0.5f, h);
    cw_node3d_set_position(tv->root, p);
    cw_node3d_set_quaternion(tv->root, turn_q(tv->rot));
  }
}

/* figures follow the wardens standing: kept where they stand, stepping down where new, going home when scored */
static void follow_wardens(const mg_game *g, const wm_state *s, bool animate) {
  (void)g;
  bool used[BK_MAX_SEATS][WM_WARDENS] = { { 0 } };
  bool claimed[WM_MAX_ON_TABLE] = { 0 };
  /* first the figures already standing on a warden's spot */
  for (int w = 0; w < s->nwarden; w++) {
    int o = s->wo[w];
    for (int i = 0; i < WM_WARDENS; i++) {
      fig_view *f = &V.fig[o][i];
      if (used[o][i] || (f->mode != FIG_STAND && f->mode != FIG_DROP) || f->tile != s->wk[w] || f->seg != s->ws[w]) continue;
      used[o][i] = true, claimed[w] = true;
      break;
    }
  }
  /* figures standing where no warden is now go home (scored), each feature's points rising from it */
  bool scored_any = false;
  int accounted[BK_MAX_SEATS] = { 0 };
  for (int o = 0; o < BK_MAX_SEATS; o++)
    for (int i = 0; i < WM_WARDENS; i++) {
      fig_view *f = &V.fig[o][i];
      if (used[o][i] || (f->mode != FIG_STAND && f->mode != FIG_DROP)) continue;
      if (!animate || f->tile >= s->nplaced || !V.have_prev) { f->mode = FIG_HOME; continue; }
      f->mode = FIG_LEAVE, f->t = 0;
      scored_any = true;
      wm_feature ft;
      wm_feature_of(&V.prev, f->tile, f->seg, &ft);
      if (!(ft.leaders >> o & 1) || accounted[o] >= s->score[o] - V.prev.score[o]) continue;
      /* one popup a feature and seat: the first of its figures carries it */
      bool dup = false;
      for (int j = 0; j < o * WM_WARDENS + i && !dup; j++) {
        fig_view *e = &V.fig[j / WM_WARDENS][j % WM_WARDENS];
        if (j / WM_WARDENS != o || e->mode != FIG_LEAVE || e->t > 0) continue;
        wm_feature fe;
        wm_feature_of(&V.prev, e->tile, e->seg, &fe);
        dup = fe.root == ft.root && fe.type == ft.type;
      }
      if (dup) continue;
      accounted[o] += ft.value;
      pop_add((t3_vec3){ f->at.x, f->at.y + 0.45f, f->at.z }, ft.value, wm_seat_color(o));
    }
  /* points no standing figure carried (a warden laid on what its own tile finished): from the tile just laid */
  if (animate && V.have_prev && V.prev.last != 0xff)
    for (int o = 0; o < s->players; o++) {
      int left = s->score[o] - V.prev.score[o] - accounted[o];
      if (left <= 0) continue;
      t3_vec3 p = mg_table((float)V.prev.tx[V.prev.last] + 0.5f, (float)V.prev.ty[V.prev.last] + 0.5f, MG_TILE_H + 0.45f);
      pop_add(p, left, wm_seat_color(o));
      scored_any = true;
    }
  if (scored_any) play(V.snd_chime, 0.5f, 1.0f);
  /* new wardens: a figure from home steps down */
  for (int w = 0; w < s->nwarden; w++) {
    if (claimed[w]) continue;
    int o = s->wo[w];
    for (int i = 0; i < WM_WARDENS; i++) {
      fig_view *f = &V.fig[o][i];
      if (used[o][i] || f->mode != FIG_HOME) continue;
      used[o][i] = true;
      f->mode = animate ? FIG_DROP : FIG_STAND;
      f->t = 0;
      f->tile = s->wk[w], f->seg = s->ws[w];
      f->pose = wm_tile_seg(s, f->tile, f->seg)->type == WM_SEG_MEADOW ? POSE_LIE : POSE_STAND;
      float x, y;
      wm_seg_point(s, f->tile, f->seg, &x, &y);
      f->at = mg_table(x, y, MG_TILE_H);
      if (animate) play(V.snd_click, 0.7f, 1.0f);
      break;
    }
  }
}

/* the facing of warden i: a standing one toward the table camera, each a little turned (a flat figure seen edge on
 * would vanish); a lying one across the view, head to the east or the west, so it reads as lying down */
static float fig_yaw(int i, int pose) {
  if (pose == POSE_LIE) return (i % 2 ? 1.5707963f : -1.5707963f) + 0.15f * (float)((i % 3) - 1);
  return 0.2f * (float)((i % 3) - 1);
}

static void pose_wardens(const wm_state *s, float dt) {
  V.figs_shown = 0;
  V.nfigs = 0;
  for (int o = 0; o < BK_MAX_SEATS; o++)
    for (int i = 0; i < WM_WARDENS; i++) {
      fig_view *f = &V.fig[o][i];
      if (f->mode == FIG_HOME) continue;
      f->t += dt;
      float sc = 1.0f, lift = 0;
      if (f->mode == FIG_DROP) {
        float u = f->t / 0.3f;
        lift = 0.5f * (1 - ease(u));
        if (u >= 1) f->mode = FIG_STAND;
        V.moving++;
      } else if (f->mode == FIG_LEAVE) {
        float u = f->t / 0.9f;
        lift = 0.9f * ease(u);
        sc = 1 - ease((u - 0.4f) / 0.6f);
        if (u >= 1) { f->mode = FIG_HOME; continue; }
        V.moving++;
      }
      V.figs_shown++;
      bool landed = s && f->tile < s->nplaced && V.tile[f->tile].live && V.tile[f->tile].drop >= 1;
      V.figs[V.nfigs++] = (fig_inst){ { f->at.x, f->at.y + lift, f->at.z }, fig_yaw(i, f->pose), sc, o, f->pose,
                                      f->mode == FIG_STAND && landed };
    }
  draw_figs();
}

void view_start(const mg_game *g) {
  V.attract = false;
  clear_tiles();
  const wm_state *s = mg_state(g);
  V.players = g->players;
  follow_tiles(s, false);
  V.have_prev = false;
  for (int i = 0; i < BK_MAX_SEATS; i++) bk_counter_init(&V.score[i], 0);
  memset(V.pop, 0, sizeof V.pop);
  V.cam_snap = true;
  V.last_draw_cur = -1;
  if (cw_node_valid(V.ghost)) cw_node_free(V.ghost);
  V.ghost = (cw_node){ 0 };
  V.ghost_kind = -1;
}

static void camera_follow(const mg_game *g, float dt) {
  t3_vec3 eye, at;
  mg_camera_pose(g, &eye, &at);
  if (V.cam_snap) V.cam_eye = eye, V.cam_at = at, V.cam_snap = false;
  float k = 1 - expf(-dt * 2.5f);
  V.cam_eye = (t3_vec3){ V.cam_eye.x + (eye.x - V.cam_eye.x) * k, V.cam_eye.y + (eye.y - V.cam_eye.y) * k, V.cam_eye.z + (eye.z - V.cam_eye.z) * k };
  V.cam_at = (t3_vec3){ V.cam_at.x + (at.x - V.cam_at.x) * k, V.cam_at.y + (at.y - V.cam_at.y) * k, V.cam_at.z + (at.z - V.cam_at.z) * k };
  cw_node3d_set_position(V.camera, V.cam_eye);
  cw_node3d_look_at(V.camera, V.cam_at, (t3_vec3){ 0, 1, 0 });
}

static void ghost_follow(const mg_game *g, const wm_state *s) {
  int x, y, rot;
  bool on = mg_ghost_tile(g, &x, &y, &rot) && !mg_seat_is_cpu(g, g->turn);
  /* a computer's chosen spot shows too, once it has chosen: its cursor's spot */
  if (!on && mg_seat_is_cpu(g, g->turn)) on = mg_ghost_tile(g, &x, &y, &rot);
  V.ghosts_shown = 0;
  if (s->phase == WM_PHASE_PLACE && s->cur < WM_KINDS) {
    int seed = (int)tile_seed(s->nplaced, s->cur);
    if (V.ghost_kind != s->cur || V.ghost_seed != seed || !cw_node_valid(V.ghost)) {
      if (cw_node_valid(V.ghost)) cw_node_free(V.ghost);
      V.ghost = build_tile(V.root, s->cur, (uint32_t)seed);
      if (bk_ghost_set(V.ghost, 0.6f) < 2) CW_FATAL("wealdmark: the ghost tile has too few meshes");
      V.ghost_kind = s->cur, V.ghost_seed = seed;
    }
  }
  if (cw_node_valid(V.ghost)) {
    bool vis = on && s->phase == WM_PHASE_PLACE;
    show(V.ghost, vis);
    if (vis) {
      float bob = 0.06f + 0.02f * sinf(V.time * 2.2f);
      cw_node3d_set_position(V.ghost, mg_table((float)x + 0.5f, (float)y + 0.5f, bob));
      cw_node3d_set_quaternion(V.ghost, turn_q(rot));
      V.ghosts_shown++;
    }
  }
  int seg = mg_ghost_seg(g);
  int gpose = seg >= 0 && s->last < s->nplaced && wm_tile_seg(s, s->last, seg)->type == WM_SEG_MEADOW ? POSE_LIE : POSE_STAND;
  for (int o = 0; o < BK_MAX_SEATS; o++)
    for (int p = 0; p < POSES; p++) {
      bool vis = seg >= 0 && o == g->turn && p == gpose;
      show(V.ghost_fig[o][p], vis);
      if (!vis) continue;
      float fx, fy;
      wm_seg_point(s, s->last, seg, &fx, &fy);
      cw_node3d_set_position(V.ghost_fig[o][p], mg_table(fx, fy, MG_TILE_H + 0.03f + 0.02f * sinf(V.time * 3)));
      cw_node3d_set_quaternion(V.ghost_fig[o][p], yaw_q(fig_yaw(0, p)));
      V.ghosts_shown++;
    }
}

void view_frame(const mg_game *g, float dt) {
  V.time += dt;
  const wm_state *s = mg_state(g);
  follow_tiles(s, true);
  pose_tiles(dt);
  /* the wardens change on a warden decision (or the game's end); remember the turn before for the deltas */
  follow_wardens(g, s, true);
  pose_wardens(s, dt);
  if (s->phase == WM_PHASE_WARDEN || s->phase == WM_PHASE_PLACE) V.prev = *s, V.have_prev = true;
  if (s->phase == WM_PHASE_PLACE && s->cur != V.last_draw_cur) play(V.snd_draw, 0.35f, 1.0f);
  V.last_draw_cur = s->phase == WM_PHASE_PLACE ? s->cur : -1;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    bk_counter_set(&V.score[i], i < s->players ? s->score[i] : 0);
    bk_counter_update(&V.score[i], dt);
  }
  for (int i = 0; i < 24; i++)
    if (V.pop[i].live && (V.pop[i].age += dt) > 2.4f) V.pop[i].live = false;
  ghost_follow(g, s);
  camera_follow(g, dt);
}

int view_tiles_moving(void) { return V.moving; }
int view_ghosts_shown(void) { return V.ghosts_shown; }
int view_wardens_shown(void) { return V.figs_shown; }

/* ── the HUD ─────────────────────────────────────────────────────────── */

cw_vec2 view_project(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(V.camera, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}

static void put_text(const char *s, cw_vec2 at, cw_text_style st) {
  float floor_px = cw_r2d_canvas_size().y * (22.0f / 1080.0f); /* no text under 22 px at 1080 lines */
  if (st.size < floor_px) st.size = floor_px;
  if (st.wrap_width <= 0 && st.align != CW_ALIGN_LEFT) {
    cw_text_metrics m = cw_font_measure(cw_ui_font_sans(), s, &st);
    at.x -= st.align == CW_ALIGN_RIGHT ? m.width : m.width * 0.5f;
    st.align = CW_ALIGN_LEFT;
  }
  cw_r2d_text(cw_ui_font_sans(), s, at, &st);
}

static void text(const char *s, cw_vec2 at, float size, cw_color c, cw_text_align align) {
  put_text(s, at, (cw_text_style){ .size = size, .color = c, .align = align, .outline_width = size * 0.08f, .outline_color = cw_rgba(0.04f, 0.03f, 0.02f, 0.85f) });
}

static float text_w(const char *s, float size) {
  cw_text_style st = { .size = size };
  return cw_font_measure(cw_ui_font_sans(), s, &st).width;
}

static cw_rect whole(cw_rect r) { return (cw_rect){ roundf(r.x), roundf(r.y), roundf(r.w), roundf(r.h) }; }

static void card(cw_rect r) {
  r = whole(r);
  cw_r2d_round_rect((cw_rect){ r.x + 6, r.y + 8, r.w, r.h }, 18, 8, cw_rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 18, 8, cw_rgba(0.96f, 0.94f, 0.87f, 0.97f));
  cw_r2d_round_rect_lines(r, 18, 4, 8, cw_rgba(0.36f, 0.48f, 0.24f, 1));
}

static void dark_chip(cw_rect r, float u) { cw_r2d_round_rect(whole(r), 10 * u, 6, cw_rgba(0.06f, 0.05f, 0.03f, 0.8f)); }

/* a small warden icon */
static void warden_icon(cw_vec2 c, float h, cw_color col) {
  cw_vec2 tri[3] = { { c.x - h * 0.3f, c.y + h * 0.5f }, { c.x + h * 0.3f, c.y + h * 0.5f }, { c.x, c.y - h * 0.15f } };
  cw_r2d_polygon(tri, 3, col);
  cw_r2d_circle((cw_vec2){ c.x, c.y - h * 0.22f }, h * 0.2f, 14, col);
}

static void cell_corners(int x, int y, float h, cw_vec2 out[4]) {
  out[0] = view_project(mg_table((float)x, (float)y, h));
  out[1] = view_project(mg_table((float)x + 1, (float)y, h));
  out[2] = view_project(mg_table((float)x + 1, (float)y + 1, h));
  out[3] = view_project(mg_table((float)x, (float)y + 1, h));
}

const char *view_seg_name(int type) {
  switch (type) {
  case WM_SEG_LANE: return "Lane";
  case WM_SEG_TOWN: return "Town";
  case WM_SEG_MEADOW: return "Meadow";
  default: return "Chapel";
  }
}

/* what a feature is worth, in words for the tooltips (tips.c) */
void view_feature_words(const wm_feature *f, char *a, int na, char *b, int nb) {
  switch (f->type) {
  case WM_SEG_LANE:
    snprintf(a, (size_t)na, "Lane of %d tile%s", f->tiles, f->tiles == 1 ? "" : "s");
    snprintf(b, (size_t)nb, f->done ? "Finished: %d points" : "%d points when both ends stop", f->done_value);
    break;
  case WM_SEG_TOWN:
    if (f->banners) snprintf(a, (size_t)na, "Town of %d tile%s, %d banner%s", f->tiles, f->tiles == 1 ? "" : "s", f->banners, f->banners == 1 ? "" : "s");
    else snprintf(a, (size_t)na, "Town of %d tile%s", f->tiles, f->tiles == 1 ? "" : "s");
    if (f->done) snprintf(b, (size_t)nb, "Finished: %d points", f->done_value);
    else snprintf(b, (size_t)nb, "%d points when its wall closes, %d if it stays open", f->done_value, f->value);
    break;
  case WM_SEG_CHAPEL:
    snprintf(a, (size_t)na, "Chapel, %d of 8 tiles round it", f->tiles - 1);
    snprintf(b, (size_t)nb, f->done ? "Finished: 9 points" : "9 points when all eight are down, %d if not", f->value);
    break;
  default:
    snprintf(a, (size_t)na, "Meadow by %d finished town%s", f->towns, f->towns == 1 ? "" : "s");
    snprintf(b, (size_t)nb, "Scores at the end: 3 for each finished town it touches (%d now)", f->value);
  }
}

/* the how-to-play card: over play with its prompt line, and as the title's page without it */
static void draw_help(cw_vec2 sz, bool prompt) {
  float u = sz.y / 720.0f;
  cw_rect r = { sz.x * 0.5f - 440 * u, sz.y * 0.5f - 300 * u, 880 * u, 600 * u };
  card(r);
  cw_color ink = cw_rgba(0.14f, 0.11f, 0.07f, 1), green = cw_rgba(0.25f, 0.4f, 0.14f, 1);
  put_text("How to play", (cw_vec2){ r.x + r.w * 0.5f, r.y + 22 * u }, (cw_text_style){ .size = 38 * u, .color = green, .align = CW_ALIGN_CENTER });
  static const char *const LINES[] = {
    "Each turn you draw a land tile. Lay it next to the land so every edge matches: grass to grass, lane to lane, "
    "town wall to town wall. The lit squares show where it fits; turn it to try another way round.",
    "Then you may stand one of your seven wardens on that tile: on a lane, a town, a chapel or a meadow, if nobody "
    "stands on it yet. A warden stays until what it stands on is finished.",
    "Finished, it scores at once and the wardens come home. Lane: 1 a tile. Town (wall closed): 2 a tile, 2 a banner. "
    "Chapel with all eight tiles round it: 9. Most wardens on it takes the points; a tie shares them.",
    "When the tiles run out, what is unfinished scores too: a lane 1 a tile, a town 1 a tile and 1 a banner, a chapel "
    "1 plus 1 for each tile round it. Each meadow gives 3 for every finished town it touches. Most points wins.",
  };
  float y = r.y + 82 * u;
  for (int i = 0; i < 4; i++) {
    put_text(LINES[i], (cw_vec2){ r.x + 40 * u, y }, (cw_text_style){ .size = 22 * u, .color = ink, .wrap_width = r.w - 80 * u, .line_spacing = 1.1f });
    y += 112 * u;
  }
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor onto it, to read what it is.    {look} look closer", -1,
                 (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - (prompt ? 84 : 50) * u }, 22 * u, green, CW_ALIGN_CENTER);
  if (prompt)
    cw_prompt_text(cw_ui_font_sans(), "{choose} play    {how_to_play} this card", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink,
                   CW_ALIGN_CENTER);
}

static void draw_results(const mg_game *g, cw_vec2 sz) {
  float u = sz.y / 720.0f;
  const wm_state *s = mg_state(g);
  float rh = (float)(170 + 48 * s->players) * u;
  cw_rect r = { sz.x * 0.5f - 400 * u, sz.y - rh - 24 * u, 800 * u, rh };
  card(r);
  cw_color ink = cw_rgba(0.14f, 0.11f, 0.07f, 1), green = cw_rgba(0.25f, 0.4f, 0.14f, 1), soft = cw_rgba(0.38f, 0.33f, 0.25f, 1);
  unsigned w = wm_winners(s);
  char line[96];
  int nw = 0, last = 0;
  for (int i = 0; i < s->players; i++)
    if (w >> i & 1) nw++, last = i;
  if (nw == 1) snprintf(line, sizeof line, "%s wins", mg_seat_name(last));
  else snprintf(line, sizeof line, "A shared win");
  put_text(line, (cw_vec2){ r.x + r.w * 0.5f, r.y + 22 * u }, (cw_text_style){ .size = 40 * u, .color = green, .align = CW_ALIGN_CENTER });
  static const char *const HEAD[5] = { "lanes", "towns", "chapels", "meadows", "total" };
  float colx[5];
  for (int k = 0; k < 5; k++) colx[k] = r.x + r.w - (float)(470 - 100 * k) * u;
  float y = r.y + 118 * u;
  for (int k = 0; k < 5; k++) put_text(HEAD[k], (cw_vec2){ colx[k], y - 38 * u }, (cw_text_style){ .size = 22 * u, .color = soft, .align = CW_ALIGN_CENTER });
  int order[BK_MAX_SEATS];
  for (int i = 0; i < s->players; i++) order[i] = i;
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++)
      if (s->score[order[j]] > s->score[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  for (int k = 0; k < s->players; k++) {
    int p = order[k];
    cw_r2d_circle((cw_vec2){ r.x + 46 * u, y + 15 * u }, 11 * u, 20, wm_seat_color(p));
    snprintf(line, sizeof line, "%s%s", mg_seat_name(p), mg_seat_is_cpu(g, p) ? " (computer)" : "");
    put_text(line, (cw_vec2){ r.x + 68 * u, y }, (cw_text_style){ .size = 25 * u, .color = ink });
    for (int c = 0; c < 4; c++) {
      snprintf(line, sizeof line, "%d", s->got[p][c]);
      put_text(line, (cw_vec2){ colx[c], y + 2 * u }, (cw_text_style){ .size = 24 * u, .color = ink, .align = CW_ALIGN_CENTER });
    }
    snprintf(line, sizeof line, "%d", s->score[p]);
    put_text(line, (cw_vec2){ colx[4], y - 3 * u }, (cw_text_style){ .size = 32 * u, .color = green, .align = CW_ALIGN_CENTER });
    y += 48 * u;
  }
  bk_prompt_plain(cw_ui_font_sans(), "{choose} play again    {back} title", -1, (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h - 44 * u }, 22 * u, ink, CW_ALIGN_CENTER);
}

/* the player plates across the top: name, who plays, score (big), wardens at home */
/* The seat plates share the strip above the land, left of the next tile: four side by side at the size they always
 * had; fewer seats grow into the strip's height (bk_seat_areas), and the caption under them moves down with them. */
float view_seat_scale, view_seat_cover;
static float plates_bottom;
static cw_rect plate_r[BK_MAX_SEATS]; /* each plate as last drawn (the tooltips' regions) */
cw_rect view_plate_rect(int p) { return p >= 0 && p < BK_MAX_SEATS ? plate_r[p] : (cw_rect){ 0, 0, 0, 0 }; }
static void draw_plates(const mg_game *g, const wm_state *s, float u0) {
  cw_vec2 sz = cw_r2d_canvas_size();
  bk_seat_layout L = { .space = { 16 * u0, 12 * u0, 4 * 248 * u0 + 3 * 10 * u0, 100 * u0 }, .w = 248 * u0, .h = 74 * u0, .gap = 10 * u0,
                       .arrange = BK_SEATS_ROW };
  bk_seat_area A[BK_MAX_SEATS];
  view_seat_scale = bk_seat_areas(&L, s->players, A);
  view_seat_cover = 0;
  for (int p = 0; p < s->players; p++) view_seat_cover += A[p].r.w * A[p].r.h / (sz.x * sz.y);
  plates_bottom = A[0].r.y + A[0].r.h;
  char line[48];
  for (int p = 0; p < s->players; p++) {
    float u = u0 * A[p].scale, pw = A[p].r.w;
    bool turn = !g->over && p == g->turn;
    cw_color sc = wm_seat_color(p);
    cw_rect r = whole((cw_rect){ A[p].r.x, A[p].r.y, A[p].r.w, A[p].r.h });
    plate_r[p] = r;
    cw_r2d_round_rect(r, 14 * u, 8, cw_rgba(0.07f, 0.06f, 0.04f, turn ? 0.92f : 0.78f));
    if (turn) cw_r2d_round_rect_lines(r, 14 * u, 3 * u, 8, sc);
    cw_r2d_circle((cw_vec2){ r.x + 22 * u, r.y + 24 * u }, 9 * u, 18, sc);
    text(mg_seat_name(p), (cw_vec2){ r.x + 38 * u, r.y + 8 * u }, 25 * u, cw_rgba(1, 0.97f, 0.9f, 1), CW_ALIGN_LEFT);
    const char *who = mg_seat_is_cpu(g, p) ? cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[p]) : "player";
    text(who, (cw_vec2){ r.x + 14 * u, r.y + 42 * u }, 22 * u, cw_rgba(0.9f, 0.85f, 0.72f, 1), CW_ALIGN_LEFT);
    /* wardens at home: an icon and the number */
    float wx = r.x + 120 * u;
    warden_icon((cw_vec2){ wx, r.y + 54 * u }, 24 * u, sc);
    snprintf(line, sizeof line, "%d", s->hand[p]);
    text(line, (cw_vec2){ wx + 12 * u, r.y + 38 * u }, 26 * u, cw_rgba(1, 0.97f, 0.9f, 1), CW_ALIGN_LEFT);
    snprintf(line, sizeof line, "%d", bk_counter_value(&V.score[p]));
    text(line, (cw_vec2){ r.x + pw - 14 * u, r.y + 12 * u }, 44 * u, cw_rgba(1, 0.88f, 0.5f, 1), CW_ALIGN_RIGHT);
  }
}

/* the drawn tile, top right: its picture turned as the ghost is, and how many are left */
cw_rect view_next_rect(bool tile) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  return whole(tile ? (cw_rect){ sz.x - 196 * u, 12 * u, 180 * u, 214 * u } : (cw_rect){ sz.x - 196 * u, 12 * u, 180 * u, 74 * u });
}
/* a tile kind's top, turned rot quarters, drawn big in r (canvas px): painted once at 512 px for the close-up */
void view_tile_face(int k, int rot, cw_rect r) {
  if (k < 0 || k >= WM_KINDS) return;
  if (!V.big2d[k].id) {
    uint8_t *px = malloc(512 * 512 * 4);
    if (!px) CW_FATAL("wealdmark: no memory for a tile's close-up");
    art_tile_top(k, 512, px);
    V.big2d[k] = cw_texture_from_pixels(512, 512, px, &(cw_texture_desc){ .mipmaps = true });
    free(px);
  }
  float side = fminf(r.w, r.h);
  cw_r2d_sprite(&(cw_sprite){ .texture = V.big2d[k], .pos = { r.x + r.w * 0.5f, r.y + r.h * 0.5f }, .size = { side, side }, .pivot = { 0.5f, 0.5f },
                              .rotation = 1.5707963f * (float)rot });
}
static void draw_next(const mg_game *g, const wm_state *s, float u, cw_vec2 sz) {
  (void)sz;
  bool tile = s->phase == WM_PHASE_PLACE && s->cur < WM_KINDS;
  cw_rect r = view_next_rect(tile);
  cw_r2d_round_rect(r, 14 * u, 8, cw_rgba(0.07f, 0.06f, 0.04f, 0.8f));
  char line[48];
  if (tile) {
    int x, y, rot = g->pref_rot;
    if (!mg_ghost_tile(g, &x, &y, &rot)) rot = g->pref_rot;
    float side = 128 * u;
    cw_vec2 c = { r.x + r.w * 0.5f, r.y + 20 * u + side * 0.5f };
    cw_r2d_rect(whole((cw_rect){ c.x - side * 0.5f - 4 * u, c.y - side * 0.5f - 4 * u, side + 8 * u, side + 8 * u }), cw_rgba(0.3f, 0.22f, 0.14f, 1));
    cw_r2d_sprite(&(cw_sprite){ .texture = V.top2d[s->cur], .pos = c, .size = { side, side }, .pivot = { 0.5f, 0.5f }, .rotation = 1.5707963f * (float)rot });
    text("next tile", (cw_vec2){ r.x + r.w * 0.5f, r.y + 152 * u }, 22 * u, cw_rgba(0.95f, 0.9f, 0.78f, 1), CW_ALIGN_CENTER);
  }
  snprintf(line, sizeof line, "%d tiles left", wm_bag_left(s));
  text(line, (cw_vec2){ r.x + r.w * 0.5f, r.y + (tile ? 180 : 22) * u }, 24 * u, cw_rgba(1, 0.88f, 0.5f, 1), CW_ALIGN_CENTER);
}

/* the place on the tile just laid a feature f shows its label at */
static bool feature_point(const wm_state *s, const wm_feature *f, t3_vec3 *out) {
  if (f->type == WM_SEG_CHAPEL) {
    int t = f->root / WM_SEGMAX, q = f->root % WM_SEGMAX;
    float x, y;
    wm_seg_point(s, t, q, &x, &y);
    *out = mg_table(x, y, MG_TILE_H + 0.35f);
    return true;
  }
  int t = s->last;
  if (t == 0xff) return false;
  const wm_kind *K = &wm_kinds[s->tk[t]];
  for (int q = 0; q < K->nseg; q++)
    if (K->seg[q].type == f->type && wm_find(s, t * WM_SEGMAX + q) == f->root) {
      float x, y;
      wm_seg_point(s, t, q, &x, &y);
      *out = mg_table(x, y, MG_TILE_H + 0.35f);
      return true;
    }
  return false;
}

/* labels over what a move would finish: "+8" in each leader's colour, "closes" when nobody stands there */
static void draw_finish_preview(const wm_state *after, float u) {
  wm_feature f[16];
  int n = wm_finished_by(after, after->last, f, 16);
  for (int i = 0; i < n; i++) {
    t3_vec3 p;
    if (!feature_point(after, &f[i], &p)) continue;
    cw_vec2 q = view_project(p);
    char line[48];
    int nl = 0;
    for (int s = 0; s < BK_MAX_SEATS; s++) nl += (f[i].leaders >> s) & 1;
    if (nl) snprintf(line, sizeof line, "%s +%d", view_seg_name(f[i].type), f[i].value);
    else snprintf(line, sizeof line, "%s closes", view_seg_name(f[i].type));
    float w = text_w(line, 24 * u) + 26 * u;
    cw_rect r = { q.x - w * 0.5f, q.y - 40 * u, w, 36 * u };
    dark_chip(r, u);
    int k = 0;
    for (int s = 0; s < BK_MAX_SEATS; s++)
      if (f[i].leaders >> s & 1) cw_r2d_rect(whole((cw_rect){ r.x + 8 * u + (float)k * 7 * u, r.y + 6 * u, 5 * u, 24 * u }), wm_seat_color(s)), k++;
    text(line, (cw_vec2){ q.x + (float)k * 3 * u, r.y + 5 * u }, 24 * u, cw_rgba(1, 0.95f, 0.8f, 1), CW_ALIGN_CENTER);
  }
}

/* the prompt line: what the seat to move is choosing, with the buttons */
static void prompt_line(const mg_game *g, char *line, int cap) {
  const wm_state *s = mg_state(g);
  if (s->phase == WM_PHASE_PLACE) {
    if (g->plen == 0)
      snprintf(line, (size_t)cap, "%s: lay the tile on a lit square    {left|right} {up|down} move    {turn_left|turn_right} turn    {choose} lay it    {how_to_play} rules",
               mg_seat_name(g->turn));
    else
      snprintf(line, (size_t)cap, "Which way round?    {left|right} {up|down} or {turn_left|turn_right} turn    {choose} lay it    {back} another square");
    return;
  }
  if (bk_match_can_undo(g->match))
    snprintf(line, (size_t)cap, "%s: stand a warden on the tile, or none    {left|right} {up|down} move    {choose} pick    {back} take the tile back",
             mg_seat_name(g->turn));
  else
    snprintf(line, (size_t)cap, "%s: stand a warden on the tile, or none    {left|right} {up|down} move    {choose} pick", mg_seat_name(g->turn));
}

void view_hud(const mg_game *g, float dt) {
  bk_marks_draw(&V.accents, V.camera);
  (void)dt;
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  const wm_state *s = mg_state(g);
  char line[220];
  bool person = !mg_seat_is_cpu(g, g->turn);
  bool choosing = !mg_busy(g) && !g->over && !g->help;
  cw_color sc = wm_seat_color(g->turn);
  /* the lit squares: every spot the tile fits, the cursor's one bold */
  if (choosing && s->phase == WM_PHASE_PLACE) {
    int cur = mg_cursor_id(g);
    int gx = -1, gy = -1, grot;
    mg_ghost_tile(g, &gx, &gy, &grot);
    for (int i = 0; i < g->ntargets; i++) {
      int id = g->target[i];
      if (tg_kind(id) != TG_CELL) continue;
      int c = tg_index(id), x = c % WM_GW, y = c / WM_GW;
      cw_vec2 q[4];
      cell_corners(x, y, 0.01f, q);
      bool on = (g->plen == 0 && id == cur) || (g->plen && tg_index(g->path[0]) == c);
      if (!person && !on) continue;
      float a = 0.16f + 0.05f * sinf(V.time * 2.0f);
      cw_r2d_polygon(q, 4, cw_rgba(sc.r * 0.5f + 0.5f, sc.g * 0.5f + 0.5f, sc.b * 0.5f + 0.5f, on ? 0.1f : a));
      cw_r2d_polygon_lines(q, 4, (on ? 4.0f : 2.0f) * u, cw_rgba(sc.r * 0.6f + 0.4f, sc.g * 0.6f + 0.4f, sc.b * 0.6f + 0.4f, on ? 0.95f : 0.6f));
    }
    /* the turns at the chosen spot: the spot outlined, a mark on each side the tile's top could face */
    if (g->plen) {
      cw_vec2 q[4];
      int c = tg_index(g->path[0]);
      cell_corners(c % WM_GW, c / WM_GW, 0.01f, q);
      cw_r2d_polygon_lines(q, 4, 4.0f * u, cw_rgba(sc.r * 0.6f + 0.4f, sc.g * 0.6f + 0.4f, sc.b * 0.6f + 0.4f, 0.95f));
    }
    if (g->plen)
      for (int i = 0; i < g->ntargets; i++) {
        int id = g->target[i];
        if (tg_kind(id) != TG_TURN) continue;
        cw_vec2 q = view_project(mg_target_point(g, id));
        bool on = id == cur;
        cw_r2d_circle(q, (on ? 17 : 13) * u, 24, cw_rgba(0.06f, 0.05f, 0.03f, 0.8f));
        cw_r2d_circle_lines(q, (on ? 17 : 13) * u, (on ? 4 : 2.5f) * u, 24, cw_rgba(sc.r * 0.6f + 0.4f, sc.g * 0.6f + 0.4f, sc.b * 0.6f + 0.4f, 1));
        /* an arrow round the circle: a turn */
        cw_r2d_arc(q, 6 * u, 9 * u, 0.6f, 5.2f, 16, cw_rgba(1, 0.95f, 0.85f, 1));
      }
    /* what this tile would finish, and for whom */
    if (gx >= 0) {
      static wm_state after;
      after = *s;
      if (wm_fits(&after, after.cur, grot, gx, gy)) {
        wm_apply(&after, wm_move(WM_MV_PLACE, gx, gy, grot));
        draw_finish_preview(&after, u);
      }
    }
  }
  /* the warden step: each place on the tile a ring, "no warden" and "take back" beside it */
  if (choosing && s->phase == WM_PHASE_WARDEN) {
    int cur = mg_cursor_id(g);
    for (int i = 0; i < g->ntargets; i++) {
      int id = g->target[i];
      cw_vec2 q = view_project(g->target_at[i]);
      bool on = id == cur;
      if (!person && !on) continue;
      if (tg_kind(id) == TG_SEG) {
        cw_r2d_circle_lines(q, (on ? 16 : 11) * u, (on ? 4 : 3) * u, 24, cw_rgba(sc.r * 0.6f + 0.4f, sc.g * 0.6f + 0.4f, sc.b * 0.6f + 0.4f, on ? 1 : 0.85f));
        if (!on) cw_r2d_circle(q, 4 * u, 12, cw_rgba(1, 1, 1, 0.9f));
      } else {
        const char *word = tg_kind(id) == TG_HOME ? "no warden" : "take back";
        float w = text_w(word, 24 * u) + 28 * u;
        cw_rect r = { q.x - w * 0.5f, q.y - 18 * u, w, 36 * u };
        dark_chip(r, u);
        if (on) cw_r2d_round_rect_lines(whole(r), 10 * u, 3 * u, 6, sc);
        text(word, (cw_vec2){ q.x, r.y + 5 * u }, 24 * u, cw_rgba(1, 0.96f, 0.88f, 1), CW_ALIGN_CENTER);
      }
    }
    /* what the warden under the cursor would stand on: its tooltip (tips.c) */
    /* what this tile finishes (the turn ends with the warden choice), with the warden under the cursor on it */
    static wm_state with;
    with = *s;
    if (cur >= 0 && tg_kind(cur) == TG_SEG) {
      int i = with.nwarden++;
      with.wk[i] = with.last, with.ws[i] = (uint8_t)tg_index(cur), with.wo[i] = with.turn;
    }
    draw_finish_preview(&with, u);
  }
  /* score popups as things finish */
  for (int i = 0; i < 24; i++) {
    if (!V.pop[i].live) continue;
    float t = V.pop[i].age / 2.4f, a = t < 0.15f ? t / 0.15f : t > 0.7f ? (1 - t) / 0.3f : 1;
    cw_vec2 q = view_project(V.pop[i].at);
    char num[16];
    snprintf(num, sizeof num, "+%d", V.pop[i].value);
    cw_color c = V.pop[i].col;
    c = (cw_color){ c.r * 0.7f + 0.3f, c.g * 0.7f + 0.3f, c.b * 0.7f + 0.3f, a };
    put_text(num, (cw_vec2){ q.x, q.y - 50 * u * t - 24 * u }, (cw_text_style){ .size = 44 * u, .color = c, .align = CW_ALIGN_CENTER, .outline_width = 4 * u, .outline_color = cw_rgba(0.05f, 0.04f, 0.03f, 0.9f * a) });
  }
  draw_plates(g, s, u);
  if (!g->over) draw_next(g, s, u, sz);
  if (g->caption[0] && g->caption_age < 300 && !g->over) {
    float a = g->caption_age < 240 ? 1.0f : (300 - g->caption_age) / 60.0f;
    float w = text_w(g->caption, 23 * u) + 30 * u;
    cw_r2d_round_rect(whole((cw_rect){ sz.x * 0.5f - w * 0.5f, plates_bottom + 12 * u, w, 36 * u }), 10 * u, 6, cw_rgba(0.06f, 0.05f, 0.03f, 0.6f * a));
    text(g->caption, (cw_vec2){ sz.x * 0.5f, plates_bottom + 16 * u }, 23 * u, cw_rgba(1, 0.95f, 0.85f, 0.95f * a), CW_ALIGN_CENTER);
  }
  if (!g->over && !g->help && !mg_busy(g)) {
    cw_color ink = cw_rgba(1, 0.96f, 0.88f, 1);
    if (!person) {
      snprintf(line, sizeof line, "%s is thinking", mg_seat_name(g->turn));
      float w = text_w(line, 23 * u) + 40 * u;
      cw_r2d_round_rect(whole((cw_rect){ sz.x * 0.5f - w * 0.5f, sz.y - 50 * u, w, 40 * u }), 12 * u, 6, cw_rgba(0.06f, 0.05f, 0.03f, 0.7f));
      text(line, (cw_vec2){ sz.x * 0.5f, sz.y - 44 * u }, 23 * u, ink, CW_ALIGN_CENTER);
    } else {
      prompt_line(g, line, sizeof line);
      cw_r2d_round_rect(whole((cw_rect){ sz.x * 0.5f - 600 * u, sz.y - 52 * u, 1200 * u, 42 * u }), 12 * u, 6, cw_rgba(0.06f, 0.05f, 0.03f, 0.75f));
      cw_prompt_text(cw_ui_font_sans(), line, g->turn, (cw_vec2){ sz.x * 0.5f, sz.y - 44 * u }, 22 * u, ink, CW_ALIGN_CENTER);
    }
  }
  tips_draw(g, dt);
  if (bk_rules_begin(g->help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  if (g->over) draw_results(g, sz);
}

/* ── the title's table: a landscape half grown, the camera drifting round it ── */

void view_attract(float dt) {
  V.time += dt;
  if (!V.attract) {
    clear_tiles();
    wm_state *s = &V.attract_state;
    wm_init(s, 2);
    bk_game game;
    wm_game(&game, 2);
    cw_rng rng;
    cw_rng_seed(&rng, 21);
    cw_search_options o;
    wm_cpu_options(2, 0, 5, &o);
    o.mistake = 0;
    while (!wm_terminal(s) && s->nplaced < 34) {
      bk_settle(&game, s, &rng, NULL);
      if (wm_terminal(s)) break;
      cw_search *se = cw_search_new(&game, &o);
      bk_move m = BK_MOVE_NONE;
      if (!cw_search_run(se, s, &m)) CW_FATAL("wealdmark: the title's landscape found no move");
      cw_search_free(se);
      wm_apply(s, m);
    }
    follow_tiles(s, false);
    follow_wardens(NULL, s, false);
    V.have_prev = false;
    V.attract = true;
  }
  const wm_state *s = &V.attract_state;
  pose_tiles(dt);
  pose_wardens(s, dt);
  t3_vec3 eye, at;
  mg_frame_pose(s, 0, 0, 0, 0, &eye, &at);
  float a = V.time * 0.05f, dist = sqrtf((eye.y - at.y) * (eye.y - at.y) + (eye.z - at.z) * (eye.z - at.z)) * 0.8f;
  cw_node3d_set_position(V.camera, (t3_vec3){ at.x + sinf(a) * dist * 0.55f, at.y + dist * 0.75f, at.z + cosf(a) * dist * 0.55f });
  cw_node3d_look_at(V.camera, at, (t3_vec3){ 0, 1, 0 });
  if (cw_node_valid(V.ghost)) show(V.ghost, false);
  for (int o2 = 0; o2 < BK_MAX_SEATS; o2++)
    for (int p = 0; p < POSES; p++) show(V.ghost_fig[o2][p], false);
}

/* ── the lineup: every tile kind with a warden on each of its segments (the pawn contrast check) ── */

bool view_lineup(float dt) {
  const char *e = cw_test_env("WEALDMARK_LINEUP");
  int seat = e ? atoi(e) - 1 : -1;
  if (seat < 0 || seat >= BK_MAX_SEATS) return false;
  V.time += dt;
  wm_state *s = &V.lineup_state;
  if (V.lineup != seat + 1) {
    clear_tiles();
    wm_init(s, BK_MAX_SEATS);
    memset(s->grid, 0, sizeof s->grid);
    s->nplaced = WM_KINDS, s->nwarden = 0, s->phase = WM_PHASE_OVER;
    for (int t = 0; t < WM_KINDS; t++) {
      s->tk[t] = (uint8_t)t, s->tr[t] = 0, s->tx[t] = (uint8_t)(13 + t % 5), s->ty[t] = (uint8_t)(13 + t / 5);
      s->grid[s->ty[t] * WM_GW + s->tx[t]] = (uint8_t)(t + 1);
    }
    s->minx = s->miny = 13, s->maxx = s->maxy = 17;
    follow_tiles(s, false);
    V.lineup = seat + 1;
  }
  pose_tiles(dt);
  V.nfigs = 0;
  for (int t = 0; t < WM_KINDS; t++)
    for (int g = 0; g < wm_kinds[t].nseg && V.nfigs < LINEUP_CAP; g++) {
      float x, y;
      wm_seg_point(s, t, g, &x, &y);
      int pose = wm_kinds[t].seg[g].type == WM_SEG_MEADOW ? POSE_LIE : POSE_STAND;
      V.lineup_kind[V.nfigs] = t, V.lineup_type[V.nfigs] = wm_kinds[t].seg[g].type;
      V.figs[V.nfigs] = (fig_inst){ mg_table(x, y, MG_TILE_H), fig_yaw(V.nfigs, pose), 1.0f, seat, pose, true };
      V.nfigs++;
    }
  draw_figs();
  V.lineup_n = V.nfigs;
  /* the table camera, framed on the block */
  t3_vec3 eye, at;
  mg_frame_pose(s, 0, 0, 0, 0, &eye, &at);
  cw_node3d_set_position(V.camera, eye);
  cw_node3d_look_at(V.camera, at, (t3_vec3){ 0, 1, 0 });
  if (cw_node_valid(V.ghost)) show(V.ghost, false);
  for (int o = 0; o < BK_MAX_SEATS; o++)
    for (int p = 0; p < POSES; p++) show(V.ghost_fig[o][p], false);
  /* where each warden is on the canvas: the box round its outline's corners */
  cw_vec2 sz = cw_r2d_canvas_size();
  V.canvas[0] = (int32_t)lroundf(sz.x), V.canvas[1] = (int32_t)lroundf(sz.y);
  for (int t = 0; t < WM_KINDS; t++) /* each tile's top corners on the canvas (the check samples the land on the tile only) */
    for (int c = 0; c < 4; c++) {
      float cx = (float)s->tx[t] + (c == 1 || c == 2 ? 1 : 0), cy = (float)s->ty[t] + (c >= 2 ? 1 : 0);
      cw_vec2 q = view_project(mg_table(cx, cy, MG_TILE_H));
      V.lineup_tile[t * 8 + c * 2] = (int32_t)lroundf(q.x), V.lineup_tile[t * 8 + c * 2 + 1] = (int32_t)lroundf(q.y);
    }
  for (int i = 0; i < V.nfigs; i++) {
    const fig_inst *f = &V.figs[i];
    const t3_geometry *g = V.rim_geo[f->pose];
    t3_mat4 m;
    t3_mat4_compose(&m, f->at, yaw_q(f->yaw), (t3_vec3){ 1, 1, 1 });
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int c = 0; c < 8; c++) {
      t3_vec3 p = { c & 1 ? g->bounding_box.max.x : g->bounding_box.min.x, c & 2 ? g->bounding_box.max.y : g->bounding_box.min.y,
                    c & 4 ? g->bounding_box.max.z : g->bounding_box.min.z };
      cw_vec2 q = view_project(t3_vec3_apply_mat4(p, &m));
      x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
    }
    int32_t *b = V.lineup_box + 4 * i;
    b[0] = (int32_t)floorf(x0), b[1] = (int32_t)floorf(y0), b[2] = (int32_t)ceilf(x1), b[3] = (int32_t)ceilf(y1);
  }
  return true;
}

void view_help_page(cw_vec2 canvas) { draw_help(canvas, false); }
