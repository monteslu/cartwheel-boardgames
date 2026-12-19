/* Sunpeak Trail: the map and the HUD. See view.h. */
#include "boardkit/bk_accent.h"
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "layout.h"
#include "meshes.h"

/* art.png cells */
enum { ART_JUNGLE, ART_WATER, ART_COIN, ART_WILD, ART_LOOKOUT, ART_ALMANAC, ART_BOTANIST, ART_DIARY, ART_GUIDE, ART_FIND,
       ART_RUBBLE, ART_CAMP, ART_SUN, ART_CAVE, ART_GATE, ART_EXPLORER, ART_REMOVE, ART_DRAW };
#define PATH_DOTS 12

typedef struct hop {
  uint8_t path[24];
  int n;
  float t; /* hexes walked */
  bool on;
} hop;

static struct {
  cw_tree *tree;
  cw_node world, camera, root;
  sp_terrain terrain;
  int map_shown, test_key;
  cw_node ring[SP_MAX_HEX], look[SP_MAX_HEX], hover;
  t3_material *ring_reach, *ring_hover, *ring_look;
  cw_node pawn[SP_MAX_P], ghost, active; /* active: the glowing ring under the explorer to move */
  t3_material *active_mat;
  t3_vec3 pawn_at[SP_MAX_P];
  uint32_t pawn_rgb[SP_MAX_P];
  hop hops[SP_MAX_P];
  cw_node dot[PATH_DOTS];
  t3_material *dot_mat;
  cw_texture art;
  int players, beat_seen;
  char banner[160];
  uint32_t banner_rgba;
  float banner_t;
  int moving;
  float time;
  bk_deltas deltas;
  bk_marks accents;
  cw_sound snd_step, snd_buy, snd_chime, snd_thud;
  bool sound_ok;
  cw_rect line_r; /* the line over the hand, as last drawn (stage units) */
  /* highlights, lifts and dimming eased per slot (no hard on/off: a CPU's cursor hops quickly, and a highlight that
   * snapped on and off with it strobed; tests/sunpeaktrail-flash.mjs) */
  struct { int type, z, who; float x, w, alpha, hot, pay, dim; bool live, want; } slot[32]; /* the hand as drawn */
  float mkt_hot[SP_MARKET], mkt_dim[SP_MARKET], res_hot[16], res_dim[16];
  float plate_hot[8], plates_a;
  float reach_a[SP_MAX_HEX], look_a[SP_MAX_HEX], hover_a, ghost_a; /* the map's rings and the ghost grow and shrink */
  int hover_at, ghost_at;
} V;

/* ease v toward to: about a quarter second to swell or fade, never a jump */
static float glide(float *v, float to, float dt) {
  *v += (to - *v) * (1 - expf(-dt * 9.0f));
  return *v;
}

#define LOOK_F 6
static float look_hex[SP_MAX_HEX * LOOK_F];
static int32_t look_map_tris, look_map_draws, look_pawn_tris, look_props, look_floating;

/* ── helpers ─────────────────────────────────────────────────────────── */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void show(cw_node n, bool on) { if (cw_node_valid(n)) cw_node_set(n, "visible", cw_val_bool(on)); }
static cw_color rgba(uint32_t h) { return cw_hex(h); }
static cw_color with_a(cw_color c, float a) { c.a *= a; return c; }
static uint32_t colour_hex(cw_color c) {
  return (uint32_t)(clampf(c.r, 0, 1) * 255) << 16 | (uint32_t)(clampf(c.g, 0, 1) * 255) << 8 | (uint32_t)(clampf(c.b, 0, 1) * 255);
}
static cw_font font(void) { return cw_ui_font_sans(); }
static float text_w(const char *s, float size) { return cw_font_measure(font(), s, &(cw_text_style){ .size = size }).width; }
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  float w = al == CW_ALIGN_LEFT ? 0 : text_w(s, size);
  float ox = al == CW_ALIGN_CENTER ? w * 0.5f : al == CW_ALIGN_RIGHT ? w : 0;
  bool dark = c.r + c.g + c.b < 0.9f;
  cw_r2d_text(font(), s, cw_v2(x - ox, y), &(cw_text_style){ .size = size, .color = c, .outline_width = dark ? 0 : size * 0.1f,
                                                              .outline_color = cw_rgba(0.02f, 0.02f, 0.02f, 0.85f * c.a) });
}
static void icon(int cell, float cx, float cy, float size, float a) {
  cw_sprite sp = { .texture = V.art, .src = { (float)(cell % 8) * 256.0f, (float)(cell / 8) * 256.0f, 256, 256 }, .pos = cw_v2(cx, cy),
                   .size = { size, size }, .pivot = { 0.5f, 0.5f }, .color = cw_rgba(1, 1, 1, a) };
  cw_r2d_sprite(&sp);
}
static void panel(float x, float y, float w, float h, float a) {
  x = 2 * roundf(x * 0.5f), y = 2 * roundf(y * 0.5f), w = 2 * roundf(w * 0.5f), h = 2 * roundf(h * 0.5f);
  cw_r2d_round_rect((cw_rect){ x, y, w, h }, fminf(h * 0.2f, 12), 6, cw_rgba(0.06f, 0.05f, 0.03f, 0.86f * a));
  cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, fminf(h * 0.2f, 12), 2, 6, cw_rgba(0.85f, 0.72f, 0.45f, 0.5f * a));
}

static int card_icon(int t) {
  const sp_card *c = &SP_CARDS[t];
  if (t >= SP_FIRST_FIND) return ART_FIND;
  switch (c->kind) {
  case SP_K_JUNGLE: return ART_JUNGLE;
  case SP_K_WATER: return ART_WATER;
  case SP_K_COIN: return ART_COIN;
  case SP_K_WILD: return ART_WILD;
  default:
    return t == C_LOOKOUT ? ART_LOOKOUT : t == C_ALMANAC ? ART_ALMANAC : t == C_BOTANIST ? ART_BOTANIST : t == C_DIARY ? ART_DIARY : ART_GUIDE;
  }
}
static int find_icon(int t) {
  return t == C_FIND_VINE ? ART_JUNGLE : t == C_FIND_PADDLE ? ART_WATER : t == C_FIND_COIN ? ART_COIN : ART_WILD;
}
static uint32_t kind_rgba(int t) {
  if (t >= SP_FIRST_FIND) return 0x6ad0e8ff;
  switch (SP_CARDS[t].kind) {
  case SP_K_JUNGLE: return 0x4a9a3aff;
  case SP_K_WATER: return 0x3a8ad0ff;
  case SP_K_COIN: return 0xd8a830ff;
  case SP_K_WILD: return 0xa060d8ff;
  default: return 0x3aa090ff;
  }
}
const char *view_terrain_word(int kind) {
  static const char *const W[] = { "jungle", "water", "village", "rubble", "camp", "mountain", "cave", "terrace" };
  return kind >= 0 && kind <= SP_GOAL ? W[kind] : "?";
}

/* ── sounds (synthesised) ────────────────────────────────────────────── */

static cw_sound synth(int kind) {
  const int rate = 44100;
  int n = rate * (kind == 2 ? 12 : kind == 3 ? 6 : 2) / 10;
  float *pcm = calloc((size_t)n, sizeof *pcm);
  uint32_t r = 3571u + (uint32_t)kind * 7919u;
  for (int i = 0; i < n; i++) {
    float t = (float)i / rate, v;
    r = r * 1664525u + 1013904223u;
    float noise = ((r >> 9) / 4194304.0f) - 1.0f;
    switch (kind) {
    case 0: v = (sinf(6.2832f * 180 * t) * 0.6f + noise * 0.4f) * expf(-t * 45) * 0.5f; break;                       /* a footstep on earth */
    case 1: v = (sinf(6.2832f * 1320 * t) * 0.5f + sinf(6.2832f * 1980 * t) * 0.3f) * expf(-t * 18) * fminf(1, t * 200); break; /* coins */
    case 2: v = (sinf(6.2832f * 392 * t) * 0.4f + sinf(6.2832f * 494 * t) * 0.3f + sinf(6.2832f * 587 * t) * 0.3f) * expf(-t * 2.4f) * fminf(1, t * 60); break; /* a fanfare chord */
    default: v = (sinf(6.2832f * (60 + 40 * expf(-t * 9)) * t) * 0.8f + noise * 0.3f * expf(-t * 12)) * expf(-t * 7) * fminf(1, t * 80); /* a barrier falls */
    }
    pcm[i] = v * 0.5f;
  }
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, rate, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}
static void sfx(cw_sound s, float vol, float pitch) {
  if (V.sound_ok) cw_audio_play(s, &(cw_play_desc){ .volume = vol, .pitch = pitch });
}

/* ── pieces ──────────────────────────────────────────────────────────── */

static cw_node group(cw_node parent, const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  return n;
}

/* an explorer: a figure on a round base, hat, shirt, pack and base in the seat's colour, a walking pole (models/sunpeaktrail.glb) */
/* (the ghost, one pale colour, keeps the plain material the program table already holds for it) */
static cw_node make_pawn(cw_node parent, const char *name, uint32_t rgb, bool ghost) {
  t3_geometry *geo = sp_explorer_geometry(rgb);
  t3_material *m = t3_mesh_physical_material_new(ghost ? rgb : 0xffffff);
  m->vertex_colors = !ghost, m->roughness = 0.6f, m->metalness = 0, m->flat_shading = !ghost;
  cw_node g = group(parent, name);
  cw_node3d_set_scale(g, v3(1.4f, 1.4f, 1.4f));
  sp_mesh_node(g, "Figure", geo, m, true, true);
  t3_release(geo), t3_release(m);
  return g;
}

static t3_texture *texture(const char *path) {
  if (!cw_res_texture_set_srgb(path, true)) CW_FATAL("sunpeaktrail: %s was loaded as data before it could be said to be colour", path);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  if (cw_res_wait(r) != CW_RES_STATE_READY) CW_FATAL("sunpeaktrail: texture %s did not load", path);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("sunpeaktrail: %s is not a texture", path);
  return t;
}

void view_init(cw_tree *t, tg_game *g) {
  memset(&V, 0, sizeof V);
  V.tree = t;
  V.world = cw_node_get(cw_tree_root(t), "World");
  if (!cw_node_valid(V.world)) V.world = cw_tree_root(t);
  V.camera = cw_node_get(V.world, "Camera");
  if (!cw_node_valid(V.camera)) CW_FATAL("sunpeaktrail: main.cwscene has no Camera");
  g->camera = V.camera;
  V.root = group(V.world, "Table");
  V.art = cw_texture_load("textures/art.png", &(cw_texture_desc){ .mipmaps = true });
  if (!V.art.id) CW_FATAL("sunpeaktrail: textures/art.png did not load");
  /* the table */
  t3_texture *tt = texture("textures/table.png");
  tt->wrap_s = tt->wrap_t = T3_REPEAT;
  t3_material *wood = t3_mesh_physical_material_new(0xffffff);
  wood->roughness = 0.7f, wood->metalness = 0;
  t3_material_set_map(wood, tt);
  t3_geometry *tg = t3_plane_geometry_new(160, 120, 1, 1);
  {
    float *f = (float *)tg->attributes[T3_ATTR_UV]->array;
    for (int i = 0; i < tg->attributes[T3_ATTR_UV]->count * 2; i++) f[i] *= 14;
  }
  cw_node table = sp_mesh_node(V.root, "TableTop", tg, wood, false, true);
  cw_node3d_set_rotation(table, v3(-1.5708f, 0, 0));
  cw_node3d_set_position(table, v3(0, -0.13f, -20));
  t3_release(tg), t3_release(wood);
  /* hex rings: the reach of a card, the hex under the cursor */
  V.ring_reach = t3_mesh_basic_material_new(0xffe08a);
  V.ring_reach->transparent = true, V.ring_reach->opacity = 0.85f, V.ring_reach->depth_write = false;
  V.ring_look = t3_mesh_basic_material_new(0xf4ecd8);
  V.ring_look->transparent = true, V.ring_look->opacity = 0.45f, V.ring_look->depth_write = false;
  V.ring_hover = t3_mesh_basic_material_new(0xffffff);
  V.ring_hover->transparent = true, V.ring_hover->opacity = 1.0f, V.ring_hover->depth_write = false;
  {
    mb rb = { 0 };
    mb_hex_ring(&rb, 0, 0, 0, 0.72f, 0.9f, 0xffffff);
    t3_geometry *rg = mb_geometry(&rb);
    for (int i = 0; i < SP_MAX_HEX; i++) {
      V.ring[i] = sp_mesh_node(V.root, "Reach", rg, V.ring_reach, false, false);
      V.look[i] = sp_mesh_node(V.root, "Look", rg, V.ring_look, false, false);
      show(V.ring[i], false), show(V.look[i], false);
    }
    V.hover = sp_mesh_node(V.root, "Hover", rg, V.ring_hover, false, false);
    cw_node3d_set_scale(V.hover, v3(1.08f, 1, 1.08f));
    show(V.hover, false);
    t3_release(rg);
    mb_free(&rb);
  }
  {
    mb ab = { 0 };
    mb_hex_ring(&ab, 0, 0, 0, 0.6f, 0.86f, 0xffffff);
    t3_geometry *ag = mb_geometry(&ab);
    V.active_mat = t3_mesh_basic_material_new(0xffd040);
    V.active_mat->transparent = true, V.active_mat->opacity = 0.9f, V.active_mat->depth_write = false;
    V.active = sp_mesh_node(V.root, "ActiveRing", ag, V.active_mat, false, false);
    show(V.active, false);
    t3_release(ag);
    mb_free(&ab);
  }
  V.dot_mat = t3_mesh_basic_material_new(0xfff0b0);
  t3_geometry *dg = t3_sphere_geometry_new(0.07f, 12, 8);
  for (int i = 0; i < PATH_DOTS; i++) {
    V.dot[i] = sp_mesh_node(V.root, "PathDot", dg, V.dot_mat, false, false);
    show(V.dot[i], false);
  }
  t3_release(dg);
  V.map_shown = -1;
  V.hover_at = V.ghost_at = -1;
  cw_debug_f32_array("sunpeaktrail.hex_px", look_hex, SP_MAX_HEX * LOOK_F);
  cw_debug_i32("sunpeaktrail.map_tris", &look_map_tris);
  cw_debug_i32("sunpeaktrail.map_draws", &look_map_draws);
  cw_debug_i32("sunpeaktrail.pawn_tris", &look_pawn_tris);
  cw_debug_i32("sunpeaktrail.props", &look_props);
  cw_debug_i32("sunpeaktrail.floating", &look_floating);
  V.snd_step = synth(0), V.snd_buy = synth(1), V.snd_chime = synth(2), V.snd_thud = synth(3);
  V.sound_ok = true;
}

static void apply_map(int map) {
  sp_terrain_build(&V.terrain, V.root, map);
  for (int i = 0; i < SP_MAX_HEX; i++) show(V.ring[i], false), show(V.look[i], false);
  show(V.hover, false);
  V.map_shown = map;
  memset(V.reach_a, 0, sizeof V.reach_a), memset(V.look_a, 0, sizeof V.look_a);
  V.hover_a = V.ghost_a = 0, V.hover_at = V.ghost_at = -1;
  memset(V.slot, 0, sizeof V.slot);
}

void view_start(const tg_game *g) {
  for (int p = 0; p < SP_MAX_P; p++)
    if (cw_node_valid(V.pawn[p])) cw_node_free(V.pawn[p]), V.pawn[p] = (cw_node){ 0 };
  if (cw_node_valid(V.ghost)) cw_node_free(V.ghost), V.ghost = (cw_node){ 0 };
  memset(V.hops, 0, sizeof V.hops);
  V.players = 0;
  V.beat_seen = g->beat.serial;
  memset(V.reach_a, 0, sizeof V.reach_a), memset(V.look_a, 0, sizeof V.look_a);
  V.hover_a = V.ghost_a = 0, V.hover_at = V.ghost_at = -1;
  V.banner[0] = 0;
  V.accents.count = 0;
  bk_deltas_init(&V.deltas);
}

static void ensure_pawns(const tg_game *g) {
  /* an explorer wears its seat's colour baked into its mesh: when a seat's colour changes (seats set up after the
   * explorers were made), it is made again */
  for (int p = 0; p < V.players && g->match; p++) {
    uint32_t rgb = colour_hex(bk_seat_color(p));
    if (rgb == V.pawn_rgb[p] || !cw_node_valid(V.pawn[p])) continue;
    t3_vec3 at = cw_node3d_position(V.pawn[p]);
    char nm[16];
    snprintf(nm, sizeof nm, "Explorer%d", p);
    cw_node_free(V.pawn[p]);
    V.pawn[p] = make_pawn(V.root, nm, rgb, false), V.pawn_rgb[p] = rgb;
    cw_node3d_set_position(V.pawn[p], at);
  }
  if (V.players == g->players || !g->match) return;
  const sp_map *m = sp_map_get(g->shown.map);
  for (int p = 0; p < g->players; p++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Explorer%d", p);
    V.pawn_rgb[p] = colour_hex(bk_seat_color(p));
    V.pawn[p] = make_pawn(V.root, nm, V.pawn_rgb[p], false);
    V.pawn_at[p] = ly_hex(m, g->shown.pos[p]);
  }
  V.ghost = make_pawn(V.root, "Ghost", 0xf4ecd8, true);
  if (!bk_ghost_set(V.ghost, 0.55f)) CW_FATAL("sunpeaktrail: the ghost explorer has no mesh");
  show(V.ghost, false);
  V.players = g->players;
}

/* ── what tests/sunpeaktrail-look.mjs measures ─────────────────────────
 * sunpeaktrail.hex_px: per hex of the map (LOOK_F floats each) its kind, its strength, its centre on the canvas
 * (1280 x 720 units), the canvas radius of its inner circle, and 1 when something covers it this frame (an explorer, a
 * reach or hover ring); kind -1 past the map's last hex. sunpeaktrail.map_tris / .map_draws: the map's triangles and
 * meshes; .pawn_tris: one explorer's; .props / .floating: scenery pieces placed and those standing above the ground. */

static int geo_tris(const t3_geometry *g) {
  const t3_attribute *p = g->attributes[T3_ATTR_POSITION];
  return (g->index ? g->index->count : p ? p->count : 0) / 3;
}
static void obj_tris(t3_object *o, void *ctx) {
  if (o->type == T3_MESH && ((t3_mesh *)o)->geometry) *(int *)ctx += geo_tris(((t3_mesh *)o)->geometry);
}
static int node_tris(cw_node n) {
  int t = 0;
  t3_object *o = cw_node3d_object(n);
  if (o) t3_object_traverse(o, obj_tris, &t);
  return t;
}

static void look_fill(const tg_game *g, const sp_map *m, const bool *reach, const bool *look, int hover) {
  const sp_state *s = &g->shown;
  for (int i = 0; i < SP_MAX_HEX; i++) {
    float *o = &look_hex[i * LOOK_F];
    if (i >= m->nhex) { o[0] = -1, o[1] = o[2] = o[3] = o[4] = o[5] = 0; continue; }
    const sp_hex *e = &m->hex[i];
    t3_vec3 c = ly_hex(m, i);
    cw_vec2 a = tg_unstage(g, tg_project(g, c)), b = tg_unstage(g, tg_project(g, v3(c.x + 0.836f, c.y, c.z)));
    bool covered = reach[i] || look[i] || i == hover;
    for (int p = 0; p < g->players; p++) covered |= s->pos[p] == i;
    o[0] = (float)e->kind, o[1] = (float)e->need, o[2] = a.x, o[3] = a.y, o[4] = fabsf(b.x - a.x), o[5] = covered ? 1.0f : 0.0f;
  }
  look_map_tris = V.terrain.tris, look_map_draws = V.terrain.draws, look_props = V.terrain.nprops, look_floating = V.terrain.floating;
  if (cw_node_valid(V.pawn[0])) look_pawn_tris = node_tris(V.pawn[0]);
}

/* ── following the table ─────────────────────────────────────────────── */

static void banner(const char *msg, uint32_t col) {
  snprintf(V.banner, sizeof V.banner, "%s", msg);
  V.banner_rgba = col;
  V.banner_t = 0;
}

/* each seat's explorer has a name; who plays it is a small tag beside the name */
static const char *const EXPLORERS[SP_MAX_P] = { "Mara", "Tobin", "Inez", "Kofi" };
const char *view_who_name(const tg_game *g, int p, char *buf, size_t cap) {
  (void)g;
  snprintf(buf, cap, "%s", EXPLORERS[p & 3]);
  return buf;
}
const char *view_who_tag(const tg_game *g, int p, char *buf, size_t cap) {
  if (tg_cpu(g, p)) snprintf(buf, cap, "%s", tg_level_name(g->level[p]));
  else snprintf(buf, cap, "%s", g->seats == 1 ? "you" : "");
  return buf;
}
const char *view_who_kind(const tg_game *g, int p) { return tg_cpu(g, p) ? " (computer)" : g->seats == 1 ? " (you)" : ""; }
/* a small pill with dark words, after a name */
static float tag_pill_k(const char *t, float x, float y, float k) { /* k: the size it is drawn at */
  if (!t[0]) return 0;
  float w = text_w(t, 16 * k) + 14 * k;
  cw_r2d_round_rect((cw_rect){ x, y, w, 22 * k }, 11 * k, 6, cw_hex(0xe8dcc0ff));
  text(t, x + 7 * k, y + 1 * k, 16 * k, cw_hex(0x2a2010ff), CW_ALIGN_LEFT);
  return w;
}
static float tag_pill(const char *t, float x, float y) { return tag_pill_k(t, x, y, 1); }

static void on_beat(const tg_game *g) {
  const tg_beat *b = &g->beat;
  const sp_state *a = &b->before, *z = &b->after;
  int kind = bk_move_field(b->move, 0), x = bk_move_field(b->move, 1), y = bk_move_field(b->move, 2), k3 = bk_move_field(b->move, 3);
  int p = a->cur;
  char msg[160], nm[32];
  const sp_map *m = sp_map_get(a->map);
  /* an explorer walks hex by hex along its path */
  for (int q = 0; q < g->players; q++) {
    if (a->pos[q] == z->pos[q]) continue;
    hop *h = &V.hops[q];
    memset(h, 0, sizeof *h);
    if (kind == M_MOVE) h->n = sp_path(a, x, k3, z->pos[q], h->path, 24);
    if (h->n <= 0) h->path[0] = z->pos[q], h->n = 1;
    h->on = true;
  }
  switch (kind) {
  case M_CLEAR:
    if (z->block_owner[x]) {
      snprintf(msg, sizeof msg, "%s opened a barrier and keeps it", view_who_name(g, p, nm, sizeof nm));
      banner(msg, 0xf0d080ff);
      sfx(V.snd_thud, 0.8f, 1.0f);
      cw_input_rumble(g->ctl[p], 0.4f, 0.2f, 220);
    }
    break;
  case M_PAY:
    if (z->phase != PH_PAY && a->owe_block >= 0) {
      snprintf(msg, sizeof msg, "%s cleared the rockfall and keeps it", view_who_name(g, p, nm, sizeof nm));
      banner(msg, 0xf0d080ff);
      sfx(V.snd_thud, 0.8f, 0.9f);
    }
    break;
  case M_BUY:
    snprintf(msg, sizeof msg, "%s bought %s", view_who_name(g, p, nm, sizeof nm), SP_CARDS[x].name);
    banner(msg, kind_rgba(x));
    sfx(V.snd_buy, 0.6f, 1.0f);
    break;
  case M_ACTION:
    snprintf(msg, sizeof msg, "%s played %s: %s", view_who_name(g, p, nm, sizeof nm), SP_CARDS[x].name, SP_CARDS[x].text);
    banner(msg, kind_rgba(x));
    break;
  default: break;
  }
  if (z->ev[0] == EV_FIND && (kind == M_MOVE || kind == M_GUIDE || kind == M_PAY)) {
    snprintf(msg, sizeof msg, "%s found %s in the cave", view_who_name(g, p, nm, sizeof nm), SP_CARDS[z->ev[2]].name);
    banner(msg, 0x7ae8ffff);
    sfx(V.snd_chime, 0.5f, 1.5f);
  }
  if (z->ev[0] == EV_GOAL || (z->done[p] && !a->done[p])) {
    snprintf(msg, sizeof msg, "%s reached the sun terrace! The round is played out.", view_who_name(g, p, nm, sizeof nm));
    banner(msg, 0xffd870ff);
    sfx(V.snd_chime, 0.9f, 1.0f);
  }
  (void)m, (void)y;
}

static int hover_hex(const tg_game *g) {
  const tg_target *t = tg_cursor_target(g);
  return t && t->kind == TG_HEX && !tg_busy(g) && !g->dirty ? t->value : -1;
}

void view_update(const tg_game *g, float dt) {
  V.moving = 0;
  V.time += dt;
  int want = g->match ? g->shown.map : g->setup_route;
  int key = sp_terrain_test_key();
  if (want != V.map_shown || key != V.test_key) V.test_key = key, apply_map(want);
  bk_deltas_update(&V.deltas, dt);
  if (!g->match) {
    for (int i = 0; i < SP_MAX_HEX; i++) show(V.ring[i], false), show(V.look[i], false);
    show(V.hover, false);
    return;
  }
  ensure_pawns(g);
  const sp_state *s = &g->shown;
  const sp_map *m = sp_map_get(s->map);
  if (g->beat.serial != V.beat_seen) {
    V.beat_seen = g->beat.serial;
    on_beat(g);
  }
  /* barriers stand until opened; a cave glows while it holds finds */
  for (int b = 0; b < m->nblocks; b++) show(V.terrain.barrier[b], !s->block_owner[b]);
  for (int c = 0; c < m->ncaves; c++) show(V.terrain.cave_find[c], s->cave_left[c] > 0);
  /* explorers: hop along their paths, the one to move bobbing gently */
  for (int p = 0; p < g->players; p++) {
    hop *h = &V.hops[p];
    t3_vec3 at = ly_hex(m, s->pos[p]);
    float lift = 0;
    if (h->on) {
      h->t += dt * (g->fast ? 9.0f : 4.2f);
      int i = (int)h->t;
      if (i >= h->n) {
        h->on = false;
        bk_mark_add(&V.accents, BK_SUN, at);
        sfx(V.snd_step, 0.4f, 1.0f);
      } else {
        float f = h->t - (float)i;
        t3_vec3 from = i == 0 ? V.pawn_at[p] : ly_hex(m, h->path[i - 1]), to = ly_hex(m, h->path[i]);
        if (i == 0 && f < 0.02f) from = V.pawn_at[p];
        at = (t3_vec3){ from.x + (to.x - from.x) * ease(f), from.y + (to.y - from.y) * f, from.z + (to.z - from.z) * ease(f) };
        lift = sinf(f * 3.14159f) * 0.35f;
        V.moving++;
      }
    }
    if (!h->on) V.pawn_at[p] = at;
    /* explorers sharing a hex (the terrace) stand apart */
    float ox = 0, oz = 0;
    int same = 0, idx = 0;
    for (int q = 0; q < g->players; q++)
      if (s->pos[q] == s->pos[p]) { if (q < p) idx++; same++; }
    if (same > 1 && !h->on) ox = 0.3f * cosf(6.2832f * (float)idx / (float)same), oz = 0.3f * sinf(6.2832f * (float)idx / (float)same);
    bool active = !g->over && p == s->cur;
    float bob = active && !h->on ? 0.04f + 0.04f * sinf(V.time * 3.0f) : 0;
    cw_node3d_set_position(V.pawn[p], v3(at.x + ox, at.y + lift + bob, at.z + oz));
    if (active) { /* a gold ring under the explorer to move, breathing slowly (no flash) */
      float sc = 1.0f + 0.06f * sinf(V.time * 2.4f);
      cw_node3d_set_position(V.active, v3(at.x + ox, at.y + 0.025f, at.z + oz));
      cw_node3d_set_scale(V.active, v3(sc, 1, sc));
      V.active_mat->color = (t3_color){ bk_seat_color(p).r * 0.5f + 0.5f, bk_seat_color(p).g * 0.5f + 0.45f, bk_seat_color(p).b * 0.5f + 0.2f };
    }
  }
  show(V.active, !g->over && s->cur >= 0 && s->cur < g->players);
  /* the reach: in the hand, the card under the cursor shows where it goes; picked, its targets glow */
  bool reach[SP_MAX_HEX] = { false }, look[SP_MAX_HEX] = { false };
  const tg_target *cur = tg_cursor_target(g);
  bool live = !g->over && !tg_busy(g) && !g->dirty && g->turn >= 0;
  bool person = g->turn >= 0 && !tg_cpu(g, g->turn);
  if (live) {
    if (g->mode == UI_HAND && cur && cur->kind == TG_CARD) {
      bk_move mv[BK_MAX_MOVES];
      int n = sp_moves(s, mv, BK_MAX_MOVES, NULL);
      for (int i = 0; i < n; i++) {
        int k = bk_move_field(mv[i], 0);
        if ((k == M_MOVE || k == M_GUIDE) && bk_move_field(mv[i], 1) == cur->value) look[bk_move_field(mv[i], 2)] = true;
      }
    }
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_HEX) reach[g->target[i].value] = true;
  }
  int hh = live ? hover_hex(g) : -1;
  /* each ring grows in and shrinks away over a quarter second, never snapping on or off (a CPU's cursor hops across
   * the hand several times a second, and the reach it shows came and went with it: tests/sunpeaktrail-flash.mjs) */
  for (int i = 0; i < SP_MAX_HEX; i++) {
    bool r = i < m->nhex && reach[i], l = i < m->nhex && look[i] && !reach[i];
    float ra = glide(&V.reach_a[i], r ? 1.0f : 0.0f, dt), la = glide(&V.look_a[i], l ? 1.0f : 0.0f, dt);
    show(V.ring[i], i < m->nhex && ra > 0.02f), show(V.look[i], i < m->nhex && la > 0.02f);
    if (i >= m->nhex || (ra <= 0.02f && la <= 0.02f)) continue;
    t3_vec3 p = ly_hex(m, i);
    cw_node3d_set_position(V.ring[i], v3(p.x, p.y + 0.02f, p.z)), cw_node3d_set_scale(V.ring[i], v3(ra, 1, ra));
    cw_node3d_set_position(V.look[i], v3(p.x, p.y + 0.02f, p.z)), cw_node3d_set_scale(V.look[i], v3(la, 1, la));
  }
  look_fill(g, m, reach, look, hh);
  if (hh != V.hover_at && hh >= 0) V.hover_a = 0, V.hover_at = hh;
  float ha = glide(&V.hover_a, hh >= 0 ? 1.0f : 0.0f, dt);
  show(V.hover, V.hover_at >= 0 && V.hover_at < m->nhex && ha > 0.02f);
  if (V.hover_at >= 0 && V.hover_at < m->nhex) {
    t3_vec3 p = ly_hex(m, V.hover_at);
    cw_node3d_set_position(V.hover, v3(p.x, p.y + 0.03f, p.z)), cw_node3d_set_scale(V.hover, v3(1.08f * ha, 1, 1.08f * ha));
  }
  float pulse = 0.65f + 0.25f * sinf(V.time * 3.2f);
  V.ring_reach->opacity = pulse;
  /* the ghost explorer and its path */
  bk_move pv = live ? tg_preview(g) : BK_MOVE_NONE;
  int pk = bk_move_field(pv, 0);
  bool ghost = pv != BK_MOVE_NONE && (pk == M_MOVE || pk == M_GUIDE || pk == M_ENTER) && (person || g->fast);
  int gdest = ghost ? (pk == M_ENTER ? bk_move_field(pv, 1) : bk_move_field(pv, 2)) : -1;
  if (gdest >= 0 && gdest != V.ghost_at) V.ghost_a = 0, V.ghost_at = gdest; /* a new place: it grows in there */
  float ga = glide(&V.ghost_a, ghost ? 1.0f : 0.0f, dt);
  show(V.ghost, ga > 0.02f && V.ghost_at >= 0 && V.ghost_at < m->nhex);
  if (V.ghost_at >= 0 && V.ghost_at < m->nhex) {
    cw_node3d_set_position(V.ghost, ly_hex(m, V.ghost_at));
    cw_node3d_set_scale(V.ghost, v3(1.4f * ga, 1.4f * ga, 1.4f * ga)); /* make_pawn's scale, grown in */
  }
  int nd = 0;
  if (ghost) {
    int dest = gdest;
    uint8_t path[24];
    int n = pk == M_MOVE ? sp_path(s, bk_move_field(pv, 1), bk_move_field(pv, 3), dest, path, 24) : 0;
    t3_vec3 prev = ly_hex(m, s->pos[s->cur]);
    for (int i = 0; i < n && nd < PATH_DOTS; i++) {
      t3_vec3 q = ly_hex(m, path[i]);
      for (int k = 1; k <= 2 && nd < PATH_DOTS; k++) {
        float f = (float)k / 3.0f;
        float bounce = 0.08f * sinf(V.time * 5.0f - (float)(nd) * 0.7f);
        cw_node3d_set_position(V.dot[nd], v3(prev.x + (q.x - prev.x) * f, fmaxf(prev.y, q.y) + 0.12f + fmaxf(0, bounce), prev.z + (q.z - prev.z) * f));
        cw_node3d_set_scale(V.dot[nd], v3(ga, ga, ga));
        show(V.dot[nd++], true);
      }
      prev = q;
    }
  }
  for (int i = nd; i < PATH_DOTS; i++) show(V.dot[i], false);
  V.banner_t += dt;
}

int view_moving(void) { return V.moving; }

/* ── HUD: cards ──────────────────────────────────────────────────────── */

/* a card face: the kind's colour band, the icon, the strength big, the name, the price in the market */
static void card_face(int t, float x, float y, float w, float h, float a, float hot, int price, int left) {
  const sp_card *c = &SP_CARDS[t];
  cw_color band = with_a(rgba(kind_rgba(t)), a);
  x = roundf(x), y = roundf(y);
  if (hot > 0.01f) cw_r2d_round_rect((cw_rect){ x - 5, y - 5, w + 10, h + 10 }, 12, 6, cw_rgba(1, 0.86f, 0.45f, 0.95f * a * hot));
  cw_r2d_round_rect((cw_rect){ x, y, w, h }, 9, 6, with_a(cw_hex(0xf6efdcff), a));
  cw_r2d_round_rect((cw_rect){ x, y, w, h * 0.2f }, 9, 6, band);
  cw_r2d_rect((cw_rect){ x, y + h * 0.12f, w, h * 0.08f }, band);
  float fs = 17.0f;
  const char *nm = c->name;
  float tw = text_w(nm, fs);
  if (tw > w - 8) fs = fmaxf(15.0f, fs * (w - 8) / tw);
  text(nm, x + w * 0.5f, y + h * 0.1f - fs * 0.62f, fs, with_a(cw_hex(0xffffffff), a), CW_ALIGN_CENTER);
  float isz = fminf(w * 0.62f, h * 0.44f);
  if (t >= SP_FIRST_FIND) {
    icon(find_icon(t), x + w * 0.5f, y + h * 0.47f, isz, a);
    icon(ART_FIND, x + w * 0.82f, y + h * 0.3f, isz * 0.4f, a);
  } else icon(card_icon(t), x + w * 0.5f, y + h * 0.47f, isz, a);
  char num[16];
  if (c->kind <= SP_K_WILD) {
    snprintf(num, sizeof num, "%d", c->power);
    cw_r2d_circle(cw_v2(x + 20, y + h - 22), 17, 24, with_a(rgba(kind_rgba(t)), a));
    text(num, x + 20, y + h - 37, 26, with_a(cw_hex(0xffffffff), a), CW_ALIGN_CENTER);
  } else {
    int ic = c->guide ? ART_GUIDE : c->trash ? ART_REMOVE : ART_DRAW;
    icon(ic, x + 20, y + h - 22, 30, a);
    if (c->draw) {
      snprintf(num, sizeof num, "+%d", c->draw);
      text(num, x + 40, y + h - 33, 20, with_a(cw_hex(0x1c1610ff), a), CW_ALIGN_LEFT);
    }
  }
  if (c->single) { /* a single-use card: a dark pill, light words */
    float pw = text_w("once", 16) + 14;
    cw_r2d_round_rect((cw_rect){ x + 5, y + h * 0.2f + 4, pw, 22 }, 11, 6, with_a(cw_hex(0x7a2418ff), a));
    text("once", x + 12, y + h * 0.2f + 5, 16, with_a(cw_hex(0xfff4e0ff), a), CW_ALIGN_LEFT);
  }
  if (price > 0) {
    cw_r2d_circle(cw_v2(x + w - 18, y + h * 0.3f + 4), 17, 24, with_a(cw_hex(0xf0c040ff), a));
    snprintf(num, sizeof num, "%d", price);
    text(num, x + w - 18, y + h * 0.3f - 11, 24, with_a(cw_hex(0x2a1a08ff), a), CW_ALIGN_CENTER);
  }
  if (left > 0) {
    snprintf(num, sizeof num, "%d left", left);
    text(num, x + w - 6, y + h - 26, 15, with_a(cw_hex(0x4a3a2aff), a), CW_ALIGN_RIGHT);
  }
}

/* a card's face big in r (canvas px): the hand card's own layout drawn scaled up, so it stays crisp */
void view_card_close(int t, cw_rect r, int price, int left) {
  float k = r.w / LY_CARD_W;
  cw_xform2d st = { k, 0, 0, k, r.x, r.y };
  cw_r2d_set_transform(&st);
  card_face(t, 0, 0, LY_CARD_W, LY_CARD_H, 1, 0, price, left);
  cw_xform2d id = cw_xform2d_identity();
  cw_r2d_set_transform(&id);
}
cw_rect view_line_rect(void) { return V.line_r; }

static bool target_on(const tg_game *g, int kind, int value, int extra, int *index) {
  for (int i = 0; i < g->ntargets; i++) {
    const tg_target *t = &g->target[i];
    if (t->kind == kind && t->value == value && (kind != TG_MARKET || t->extra == extra)) {
      if (index) *index = i;
      return t->on;
    }
  }
  if (index) *index = -1;
  return false;
}

static void hud_market(const tg_game *g, float u, bool choosing, float dt) {
  const sp_state *s = &g->shown;
  (void)u;
  panel(LY_MKT_X - 10, 56, 2 * LY_MKT_W + LY_MKT_GAP + 20, 650, 1);
  text("Market: buy one card a turn", LY_MKT_X + LY_MKT_W + LY_MKT_GAP * 0.5f, 62, 17, cw_hex(0xf0e0b0ff), CW_ALIGN_CENTER);
  int cur = tg_cursor(g);
  for (int i = 0; i < SP_MARKET; i++) {
    int t = s->market[i];
    float x = ly_mkt_x(i), y = ly_mkt_y(i);
    if (t < 0) {
      cw_r2d_round_rect_lines((cw_rect){ x, y, LY_MKT_W, LY_MKT_H }, 9, 2, 6, cw_rgba(0.9f, 0.8f, 0.5f, 0.5f));
      text("sold out:", x + LY_MKT_W * 0.5f, y + 34, 16, cw_hex(0xf0e0b0ff), CW_ALIGN_CENTER);
      text("buy from", x + LY_MKT_W * 0.5f, y + 54, 16, cw_hex(0xf0e0b0ff), CW_ALIGN_CENTER);
      text("the reserve", x + LY_MKT_W * 0.5f, y + 74, 16, cw_hex(0xf0e0b0ff), CW_ALIGN_CENTER);
      continue;
    }
    int idx;
    bool on = target_on(g, TG_MARKET, t, i, &idx);
    float a = glide(&V.mkt_dim[i], !choosing || on ? 1.0f : 0.75f, dt);
    card_face(t, x, y, LY_MKT_W, LY_MKT_H, a, glide(&V.mkt_hot[i], choosing && idx >= 0 && idx == cur ? 1.0f : 0.0f, dt), SP_CARDS[t].cost, s->stock[t]);
  }
  bool open = sp_reserve_open(s);
  text(open ? "Reserve: open to buy" : "Reserve: opens on a sell-out", LY_MKT_X + LY_MKT_W + LY_MKT_GAP * 0.5f, LY_RES_Y - 27, 17,
       open ? cw_hex(0xa0f0a0ff) : cw_hex(0xc8b890ff), CW_ALIGN_CENTER);
  int r = 0;
  for (int t = SP_FIRST_MARKET; t <= SP_LAST_MARKET; t++) {
    bool in = false;
    for (int i = 0; i < SP_MARKET; i++) in |= s->market[i] == t;
    if (in || !s->stock[t]) continue;
    if (r >= 10) break;
    float x = ly_res_x(r), y = ly_res_y(r);
    int idx;
    bool on = target_on(g, TG_RESERVE, t, 0, &idx);
    float hot = r < 16 ? glide(&V.res_hot[r], choosing && idx >= 0 && idx == cur ? 1.0f : 0.0f, dt) : 0;
    float a = r < 16 ? glide(&V.res_dim[r], open ? (on || !choosing ? 1.0f : 0.8f) : 0.8f, dt) : 0.8f;
    if (hot > 0.01f) cw_r2d_round_rect((cw_rect){ x - 4, y - 4, LY_MKT_W + 8, LY_RES_H + 8 }, 8, 6, cw_rgba(1, 0.86f, 0.45f, 0.95f * hot));
    cw_r2d_round_rect((cw_rect){ x, y, LY_MKT_W, LY_RES_H }, 6, 6, with_a(cw_hex(0xf6efdcff), a));
    cw_r2d_round_rect((cw_rect){ x, y, 6, LY_RES_H }, 3, 3, with_a(rgba(kind_rgba(t)), a));
    icon(card_icon(t), x + 17, y + LY_RES_H * 0.5f, 22, a);
    char lab[32];
    snprintf(lab, sizeof lab, "%s", SP_CARDS[t].name);
    float fs = 17;
    text(lab, x + 31, y + 5, fs, with_a(cw_hex(0x1c1610ff), a), CW_ALIGN_LEFT);
    char num[8];
    snprintf(num, sizeof num, "%d", SP_CARDS[t].cost);
    cw_r2d_circle(cw_v2(x + LY_MKT_W - 13, y + LY_RES_H * 0.5f), 12, 20, with_a(cw_hex(0xf0c040ff), a));
    text(num, x + LY_MKT_W - 13, y + LY_RES_H * 0.5f - 10, 18, with_a(cw_hex(0x2a1a08ff), a), CW_ALIGN_CENTER);
    r++;
  }
}

/* the hand of the explorer to move (and the finds beside it), the cards a buy would spend marked */
/* The hand as drawn: each card a slot that slides to its place and fades in when it comes and out when it goes
 * (cards played, drawn, discarded, and the next explorer's hand), a quarter second or so, never popping on or off:
 * a CPU plays and draws several times a second, and cards that appeared and vanished at once strobed
 * (tests/sunpeaktrail-flash.mjs). */
static void hud_hand(const tg_game *g, float u, float dt) {
  const sp_state *s = &g->shown;
  (void)u;
  int p = s->cur;
  int count = sp_count(s, p, Z_HAND) + sp_count(s, p, Z_TRAY);
  uint8_t pay_h[SP_NCARDS] = { 0 }, pay_t[SP_NCARDS] = { 0 };
  const tg_target *cur = tg_cursor_target(g);
  bool paying = cur && (cur->kind == TG_MARKET || cur->kind == TG_RESERVE) && cur->on && !tg_busy(g);
  if (paying) sp_pay_plan(s, p, SP_CARDS[cur->value].cost, pay_h, pay_t);
  int i = 0, cur_i = tg_cursor(g);
  bool chosen_drawn = false;
  bool choosing = !tg_busy(g) && !g->dirty && !g->over;
  for (int k = 0; k < 32; k++) V.slot[k].want = false;
  for (int z = 0; z < 2; z++)
    for (int t = 0; t < SP_NCARDS; t++) {
      int c = s->zone[p][z ? Z_TRAY : Z_HAND][t];
      for (int k = 0; k < c; k++, i++) {
        float w = ly_hand_w(count), x = ly_hand_x(i, count);
        /* its slot: the same card of the same explorer already shown, else a free one (it fades in where it lands) */
        int sl = -1;
        for (int q = 0; q < 32 && sl < 0; q++)
          if (V.slot[q].live && !V.slot[q].want && V.slot[q].type == t && V.slot[q].z == z && V.slot[q].who == p) sl = q;
        for (int q = 0; q < 32 && sl < 0; q++)
          if (!V.slot[q].live) {
            sl = q;
            V.slot[q].live = true, V.slot[q].type = t, V.slot[q].z = z, V.slot[q].who = p, V.slot[q].x = x, V.slot[q].w = w;
            V.slot[q].alpha = V.slot[q].hot = V.slot[q].pay = 0, V.slot[q].dim = 1;
          }
        if (sl < 0) continue;
        V.slot[sl].want = true;
        int ti = -1;
        for (int j = 0, seen = 0; j < g->ntargets; j++)
          if (g->target[j].kind == TG_CARD) {
            if (seen == i) { ti = j; break; }
            seen++;
          }
        bool on = ti >= 0 && g->target[ti].on;
        bool hot = choosing && ti >= 0 && ti == cur_i;
        bool spend = paying && (z ? pay_t[t] : pay_h[t]) > 0;
        if (spend) { if (z) pay_t[t]--; else pay_h[t]--; }
        bool picked = g->mode == UI_DEST && t == g->chosen && z == g->chosen_tray && !chosen_drawn;
        if (picked) chosen_drawn = true;
        float a0 = !choosing || on || g->mode == UI_DEST ? 1.0f : 0.75f;
        if (g->mode == UI_DEST && !picked) a0 = 0.7f;
        glide(&V.slot[sl].hot, hot || picked ? 1.0f : 0.0f, dt), glide(&V.slot[sl].pay, spend ? 1.0f : 0.0f, dt), glide(&V.slot[sl].dim, a0, dt);
        glide(&V.slot[sl].x, x, dt), glide(&V.slot[sl].w, w, dt);
      }
    }
  /* draw: the cards leaving first (under), then the hand */
  for (int pass = 0; pass < 2; pass++)
    for (int q = 0; q < 32; q++) {
      if (!V.slot[q].live || V.slot[q].want != (pass == 1)) continue;
      float al = V.slot[q].alpha += ((V.slot[q].want ? 1.0f : 0.0f) - V.slot[q].alpha) * (1 - expf(-dt * 7.0f));
      if (!V.slot[q].want && al < 0.01f) { V.slot[q].live = false; continue; }
      float x = V.slot[q].x, w = V.slot[q].w, hv = V.slot[q].hot, pv = V.slot[q].pay, y = LY_HAND_Y;
      float lift = 14 * hv + 8 * pv * (1 - hv) - 18 * (1 - al); /* it rises in and sinks away */
      card_face(V.slot[q].type, x, y - lift, w, LY_CARD_H, V.slot[q].dim * al, hv * al, 0, 0);
      if (pv * al > 0.01f) {
        cw_r2d_round_rect((cw_rect){ x + 4, y - lift + LY_CARD_H * 0.62f, w - 8, 24 }, 6, 4, cw_rgba(0.95f, 0.75f, 0.2f, 0.95f * pv * al));
        text("pays", x + w * 0.5f, y - lift + LY_CARD_H * 0.62f + 1, 17, cw_rgba(0.16f, 0.1f, 0.03f, pv * al), CW_ALIGN_CENTER);
      }
      if (V.slot[q].z) text("find", x + w * 0.5f, y - 22, 15, cw_rgba(0.6f, 0.91f, 1, al), CW_ALIGN_CENTER);
    }
  if (!count) text("no cards left this turn", LY_HAND_CX, LY_HAND_Y + 50, 18, cw_hex(0xe0d8c8ff), CW_ALIGN_CENTER);
}

static void hud_plates(const tg_game *g, float dt) {
  int cur = tg_cursor(g);
  /* the plates fade in and out with the turn's choosing (busy beats come and go several times a second) */
  float pa = glide(&V.plates_a, !tg_busy(g) && !g->dirty ? 1.0f : 0.0f, dt);
  if (pa < 0.01f) return;
  for (int i = 0; i < g->ntargets; i++) {
    const tg_target *t = &g->target[i];
    if (t->kind != TG_PLATE) continue;
    const char *lab = t->value == PL_END ? "End turn" : t->value == PL_KEEP ? "Keep hand, end" : t->value == PL_BACK ? "Back" : "Done";
    cw_vec2 at = tg_unstage(g, t->at);
    float x = at.x - LY_PLATE_W * 0.5f, y = at.y - LY_PLATE_H * 0.5f;
    float hv = glide(&V.plate_hot[t->value & 7], i == cur && !tg_busy(g) ? 1.0f : 0.0f, dt);
    cw_color base = t->on ? cw_rgba(0.12f, 0.1f, 0.07f, 0.92f) : cw_rgba(0.12f, 0.1f, 0.07f, 0.5f), lit = cw_rgba(0.98f, 0.86f, 0.5f, 0.97f);
    cw_color fill = cw_rgba(base.r + (lit.r - base.r) * hv, base.g + (lit.g - base.g) * hv, base.b + (lit.b - base.b) * hv, (base.a + (lit.a - base.a) * hv) * pa);
    cw_r2d_round_rect((cw_rect){ x, y, LY_PLATE_W, LY_PLATE_H }, 10, 6, fill);
    cw_r2d_round_rect_lines((cw_rect){ x, y, LY_PLATE_W, LY_PLATE_H }, 10, 2, 6, cw_rgba(0.9f, 0.75f, 0.45f, (t->on ? 0.8f : 0.3f) * pa));
    cw_color dark = cw_hex(0x1c1408ff), light = t->on ? cw_hex(0xf6efdcff) : cw_hex(0x8a8070ff);
    cw_color ink = cw_rgba(light.r + (dark.r - light.r) * hv, light.g + (dark.g - light.g) * hv, light.b + (dark.b - light.b) * hv, pa);
    text(lab, at.x, at.y - 11, 18, ink, CW_ALIGN_CENTER);
  }
}

/* The explorers' rows share the column left of the map, which cannot widen without covering it: fewer explorers
 * lay a row out taller (where they are and the barriers on a line under the name, the hand under that) so
 * everything on it grows with the row (bk_seat_areas with the row's reflowed shape); the route under the rows
 * keeps at least 170 units. Published as bk.seat_scale, bk.seat_cover (the share of the screen the rows cover) and
 * bk.seat_rects (x, y, w, h per seat, in canvas pixels). */
static float SEAT_SCALE, SEAT_COVER, SEAT_RECTS[16];
static void seat_areas(int n, bk_seat_area out[4]) {
  static bool published;
  if (!published) {
    published = true;
    cw_debug_f32("bk.seat_scale", &SEAT_SCALE);
    cw_debug_f32("bk.seat_cover", &SEAT_COVER);
    cw_debug_f32_array("bk.seat_rects", SEAT_RECTS, 16);
  }
  bk_seat_layout L = { .space = { 10, 42, 330, 486 - 170 - 42 }, .w = 330, .h = 62, .arrange = BK_SEATS_COLUMN,
                       .nshapes = 2, .shape = { { 330 / 1.3f, 80 }, { 330 / 1.15f, 80 } } };
  n = n < 1 ? 1 : n > 4 ? 4 : n;
  SEAT_SCALE = bk_seat_areas(&L, n, out);
  cw_vec2 sz = cw_r2d_canvas_size();
  float px = sz.x / LY_CANVAS_W; /* canvas pixels a layout unit */
  SEAT_COVER = 0;
  memset(SEAT_RECTS, 0, sizeof SEAT_RECTS);
  for (int i = 0; i < n; i++) {
    SEAT_COVER += out[i].r.w * out[i].r.h / (LY_CANVAS_W * LY_CANVAS_H);
    SEAT_RECTS[i * 4] = out[i].r.x * px, SEAT_RECTS[i * 4 + 1] = out[i].r.y * px, SEAT_RECTS[i * 4 + 2] = out[i].r.w * px, SEAT_RECTS[i * 4 + 3] = out[i].r.h * px;
  }
}
/* where the rows end: the route starts under them */
static float rows_bottom(int n) {
  bk_seat_area a[4];
  seat_areas(n, a);
  n = n < 1 ? 1 : n > 4 ? 4 : n;
  return a[n - 1].r.y + a[n - 1].r.h;
}

/* an explorer's row laid out taller (fewer explorers), everything at the row's scale k: the name; hexes to go and
 * the barriers kept; the open hand */
static void hud_player_tall(const tg_game *g, int p, const bk_seat_area *A) {
  const sp_state *s = &g->shown;
  float x = A->r.x, ry = A->r.y, w = A->r.w, k = A->scale;
  bool turn = p == s->cur && !g->over;
  if (turn) cw_r2d_round_rect((cw_rect){ x + 4, ry, w - 8, A->r.h - 4 * k }, 8, 6, cw_rgba(1, 0.9f, 0.6f, 0.16f));
  cw_color pc = bk_seat_color(p);
  cw_r2d_circle(cw_v2(x + 24 * k, ry + 18 * k), 13 * k, 24, pc);
  icon(ART_EXPLORER, x + 24 * k, ry + 18 * k, 24 * k, 1);
  char nm[32], tg[24], line[48];
  view_who_name(g, p, nm, sizeof nm);
  text(nm, x + 44 * k, ry + 1 * k, 19 * k, turn ? cw_hex(0xffe8a0ff) : cw_hex(0xf0ece4ff), CW_ALIGN_LEFT);
  tag_pill_k(view_who_tag(g, p, tg, sizeof tg), x + 52 * k + text_w(nm, 19 * k), ry + 2 * k, k);
  if (s->done[p]) snprintf(line, sizeof line, "at the terrace");
  else snprintf(line, sizeof line, "%d to go", sp_goal_distance(s, p));
  text(line, x + 44 * k, ry + 26 * k, 16 * k, cw_hex(0xd8d0c0ff), CW_ALIGN_LEFT);
  for (int b = 0; b < s->blocks_won[p]; b++) icon(ART_GATE, x + w - 22 * k - 26 * k * (float)b, ry + 36 * k, 24 * k, 1);
  float cx = x + 12 * k, cy = ry + 50 * k;
  for (int z = 0; z < 2; z++)
    for (int t = 0; t < SP_NCARDS; t++)
      for (int i = 0; i < s->zone[p][z ? Z_TRAY : Z_HAND][t] && cx < x + w - 40 * k; i++) {
        cw_r2d_round_rect((cw_rect){ cx, cy, 34 * k, 24 * k }, 5 * k, 4, cw_rgba(0.96f, 0.93f, 0.86f, 0.95f));
        icon(t >= SP_FIRST_FIND ? find_icon(t) : card_icon(t), cx + 11 * k, cy + 12 * k, 20 * k, 1);
        if (SP_CARDS[t].kind <= SP_K_WILD) {
          char d[4];
          snprintf(d, sizeof d, "%d", SP_CARDS[t].power);
          text(d, cx + 27 * k, cy + 1 * k, 17 * k, cw_hex(0x1c1610ff), CW_ALIGN_CENTER);
        }
        cx += 38 * k;
      }
}

/* for the tooltips: each explorer's row and its open hand, and the route panel under them (stage units, as drawn) */
void view_seat_rects(const tg_game *g, cw_rect row[4], cw_rect hand[4], cw_rect *route) {
  const sp_state *s = &g->shown;
  bk_seat_area A[4];
  seat_areas(g->players, A);
  for (int p = 0; p < g->players && p < 4; p++) {
    float x = A[p].r.x, ry = A[p].r.y, w = A[p].r.w, k = A[p].scale;
    if (A[p].shape) row[p] = (cw_rect){ x + 4, ry, w - 8, A[p].r.h - 4 * k }, hand[p] = (cw_rect){ x + 12 * k, ry + 48 * k, w - 52 * k, 28 * k };
    else row[p] = (cw_rect){ x + 4, ry, w - 8, 58 }, hand[p] = (cw_rect){ x + 44, ry + 24, w - 74 - 26 * (float)s->blocks_won[p], 28 };
  }
  float by = rows_bottom(g->players) + 2;
  *route = (cw_rect){ 10, by, 330, 486 - by };
}

/* every explorer: its colour, name, hexes to go, barriers, and its open hand */
static void hud_players(const tg_game *g) {
  const sp_state *s = &g->shown;
  bk_seat_area A[4];
  seat_areas(g->players, A);
  float x = 10, y = 10, w = 330, row = 62;
  panel(x, y, w, rows_bottom(g->players) + 2 - y, 1);
  char line[96];
  snprintf(line, sizeof line, "Round %d   %s", s->round + 1, sp_map_get(s->map)->name);
  text(line, x + 12, y + 6, 18, cw_hex(0xf0e0b0ff), CW_ALIGN_LEFT);
  for (int p = 0; p < g->players; p++) {
    if (A[p].shape) { hud_player_tall(g, p, &A[p]); continue; }
    float ry = A[p].r.y;
    bool turn = p == s->cur && !g->over;
    if (turn) cw_r2d_round_rect((cw_rect){ x + 4, ry, w - 8, row - 4 }, 8, 6, cw_rgba(1, 0.9f, 0.6f, 0.16f));
    cw_color pc = bk_seat_color(p);
    cw_r2d_circle(cw_v2(x + 24, ry + 18), 13, 24, pc);
    icon(ART_EXPLORER, x + 24, ry + 18, 24, 1);
    char nm[32];
    view_who_name(g, p, nm, sizeof nm);
    text(nm, x + 44, ry + 1, 19, turn ? cw_hex(0xffe8a0ff) : cw_hex(0xf0ece4ff), CW_ALIGN_LEFT);
    char tg[24];
    tag_pill(view_who_tag(g, p, tg, sizeof tg), x + 52 + text_w(nm, 19), ry + 2);
    if (s->done[p]) snprintf(line, sizeof line, "at the terrace");
    else snprintf(line, sizeof line, "%d to go", sp_goal_distance(s, p));
    text(line, x + w - 12, ry + 2, 16, cw_hex(0xd8d0c0ff), CW_ALIGN_RIGHT);
    /* barriers kept */
    for (int b = 0; b < s->blocks_won[p]; b++) icon(ART_GATE, x + w - 22 - 26 * (float)b, ry + 38, 24, 1);
    /* the open hand: an icon and the strength per card */
    float cx = x + 44;
    for (int z = 0; z < 2; z++)
      for (int t = 0; t < SP_NCARDS; t++)
        for (int k = 0; k < s->zone[p][z ? Z_TRAY : Z_HAND][t] && cx < x + w - 30 - 26 * (float)s->blocks_won[p]; k++) {
          cw_r2d_round_rect((cw_rect){ cx, ry + 26, 34, 24 }, 5, 4, cw_rgba(0.96f, 0.93f, 0.86f, 0.95f));
          icon(t >= SP_FIRST_FIND ? find_icon(t) : card_icon(t), cx + 11, ry + 38, 20, 1);
          if (SP_CARDS[t].kind <= SP_K_WILD) {
            char d[4];
            snprintf(d, sizeof d, "%d", SP_CARDS[t].power);
            text(d, cx + 27, ry + 27, 17, cw_hex(0x1c1610ff), CW_ALIGN_CENTER);
          }
          cx += 38;
        }
  }
}

/* labels over the map never touch: each is placed only where it overlaps nothing placed before it, in order of
 * importance (the explorer to move, the terrace, barriers, caves, then the strength of the hexes in reach) */
static cw_rect PLACED[96];
static int NPLACED;
/* a map mark would sit under a panel (the explorers and the route on the left, the market, the hand) */
bool view_under_panel(cw_vec2 p) { return (p.x < 348 && p.y < 492) || p.x > 944 || p.y > 548; }
static bool place(cw_rect r) {
  cw_rect q = { r.x - 3, r.y - 3, r.w + 6, r.h + 6 };
  if (view_under_panel(cw_v2(q.x, q.y)) || view_under_panel(cw_v2(q.x + q.w, q.y + q.h)) || q.y < 0) return false;
  for (int i = 0; i < NPLACED; i++) {
    cw_rect o = PLACED[i];
    if (q.x < o.x + o.w && o.x < q.x + q.w && q.y < o.y + o.h && o.y < q.y + q.h) return false;
  }
  if (NPLACED < 96) PLACED[NPLACED++] = q;
  return true;
}

/* the terrace: a sun and its name over the goal when it is in view, else an arrow at the edge pointing to it */
static void mark_terrace(const tg_game *g) {
  const sp_map *m = sp_map_get(g->shown.map);
  float gx = 0, gz = 0;
  int gn = 0;
  for (int i = 0; i < m->nhex; i++)
    if (m->hex[i].kind == SP_GOAL) gx += m->hex[i].x, gz += m->hex[i].z, gn++;
  if (!gn) return;
  cw_vec2 p = tg_unstage(g, tg_project(g, v3(gx / (float)gn, ly_top(SP_GOAL) + 1.2f, gz / (float)gn)));
  float l = 352, r = 940, t = 50, b = 480; /* the map's part of the screen */
  if (p.x >= l && p.x <= r && p.y >= t && p.y <= b) {
    float w = text_w("terrace", 18) + 50;
    if (!place((cw_rect){ p.x - w * 0.5f, p.y - 16, w, 32 })) return;
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, p.y - 16, w, 32 }, 16, 6, cw_hex(0x1c1610f0));
    icon(ART_SUN, p.x - w * 0.5f + 20, p.y, 28, 1);
    text("terrace", p.x - w * 0.5f + 38, p.y - 12, 18, cw_hex(0xffe8a0ff), CW_ALIGN_LEFT);
    return;
  }
  float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f, dx = p.x - cx, dy = p.y - cy;
  float k = fminf(dx != 0 ? fabsf((r - l) * 0.5f / dx) : 1e9f, dy != 0 ? fabsf((b - t) * 0.5f / dy) : 1e9f);
  cw_vec2 e = cw_v2(cx + dx * k, cy + dy * k);
  float len = sqrtf(dx * dx + dy * dy), ux = dx / len, uy = dy / len;
  cw_vec2 ic = cw_v2(e.x - ux * 46, e.y - uy * 46);
  float w = text_w("terrace", 17) + 52;
  place((cw_rect){ ic.x - w * 0.5f, ic.y - 22, w, 44 });
  cw_vec2 tip = cw_v2(e.x + ux * 4, e.y + uy * 4), base = cw_v2(e.x - ux * 22, e.y - uy * 22);
  cw_vec2 tri[3] = { tip, cw_v2(base.x - uy * 13, base.y + ux * 13), cw_v2(base.x + uy * 13, base.y - ux * 13) };
  cw_r2d_polygon(tri, 3, cw_hex(0xffd870f0));
  cw_r2d_round_rect((cw_rect){ ic.x - w * 0.5f, ic.y - 18, w, 36 }, 18, 6, cw_hex(0x1c1610f0));
  icon(ART_SUN, ic.x - w * 0.5f + 22, ic.y, 32, 1);
  text("terrace", ic.x - w * 0.5f + 42, ic.y - 12, 17, cw_hex(0xffe8a0ff), CW_ALIGN_LEFT);
}

static void hud_map_marks(const tg_game *g) {
  const sp_state *s = &g->shown;
  const sp_map *m = sp_map_get(s->map);
  NPLACED = 0;
  /* the explorer to move: its name in its colour over its head, an arrow down to it */
  if (!g->over && s->cur >= 0 && s->cur < s->players && cw_node_valid(V.pawn[s->cur])) {
    t3_vec3 a = V.pawn_at[s->cur];
    cw_vec2 p = tg_unstage(g, tg_project(g, v3(a.x, a.y + 1.45f, a.z)));
    char nm[32];
    view_who_name(g, s->cur, nm, sizeof nm);
    float w = text_w(nm, 19) + 26;
    cw_rect r = { p.x - w * 0.5f, p.y - 34, w, 30 };
    if (!view_under_panel(p)) {
      if (NPLACED < 96) PLACED[NPLACED++] = (cw_rect){ r.x - 2, r.y - 2, r.w + 4, r.h + 6 };
      cw_color pc = bk_seat_color(s->cur);
      cw_r2d_round_rect(r, 15, 6, cw_hex(0xfff6e0ff));
      cw_r2d_round_rect((cw_rect){ r.x + 2, r.y + 2, r.w - 4, r.h - 4 }, 13, 6, pc);
      cw_vec2 tri[3] = { cw_v2(p.x - 9, p.y - 5), cw_v2(p.x + 9, p.y - 5), cw_v2(p.x, p.y + 7) };
      cw_r2d_polygon(tri, 3, pc);
      text(nm, p.x, r.y + 4, 19, cw_hex(0xffffffff), CW_ALIGN_CENTER);
    }
  }
  mark_terrace(g);
  for (int b = 0; b < m->nblocks; b++) {
    if (s->block_owner[b]) continue;
    cw_vec2 p = tg_unstage(g, tg_project(g, ly_barrier(m, b)));
    cw_rect r = { p.x - 34, p.y - 34, 68, 30 };
    if (!place(r)) continue;
    int k = m->block[b].kind;
    char d[4];
    snprintf(d, sizeof d, "%d", m->block[b].need);
    cw_r2d_round_rect(r, 8, 4, cw_hex(0x1c1610f0));
    icon(k == SP_RUBBLE ? ART_RUBBLE : k == SP_JUNGLE ? ART_JUNGLE : k == SP_WATER ? ART_WATER : ART_COIN, p.x - 15, p.y - 19, 26, 1);
    text(d, p.x + 14, p.y - 31, 20, cw_hex(0xffffffff), CW_ALIGN_CENTER);
  }
  for (int c = 0; c < m->ncaves; c++) {
    if (!s->cave_left[c]) continue;
    const sp_hex *e = &m->hex[m->cave_hex[c]];
    cw_vec2 p = tg_unstage(g, tg_project(g, v3(e->x, ly_top(SP_CAVE) + 0.9f, e->z)));
    cw_rect r = { p.x - 36, p.y - 16, 72, 32 };
    if (!place(r)) continue;
    int top = s->cave_find[c][SP_CAVE_FINDS - s->cave_left[c]];
    cw_r2d_round_rect(r, 8, 4, cw_hex(0x0c2a34f0));
    icon(find_icon(top), p.x - 18, p.y, 26, 1);
    char d[8];
    snprintf(d, sizeof d, "%d", SP_CARDS[top].power);
    text(d, p.x + 2, p.y - 12, 19, cw_hex(0xffffffff), CW_ALIGN_CENTER);
    snprintf(d, sizeof d, "x%d", s->cave_left[c]);
    text(d, p.x + 22, p.y - 10, 16, cw_hex(0x9ae8ffff), CW_ALIGN_CENTER);
  }
  /* strength, only on the hexes in reach (the card picked, or under the cursor, or a rubble or camp next to you):
   * the terrain itself shows the rest (denser trees, darker water, more huts for a stronger hex) */
  bool want[SP_MAX_HEX] = { false };
  bool live = !g->over && !tg_busy(g) && !g->dirty && g->turn >= 0;
  if (live) {
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_HEX) want[g->target[i].value] = true;
    const tg_target *cur = tg_cursor_target(g);
    if (g->mode == UI_HAND && cur && cur->kind == TG_CARD) {
      bk_move mv[BK_MAX_MOVES];
      int n = sp_moves(s, mv, BK_MAX_MOVES, NULL);
      for (int i = 0; i < n; i++) {
        int k = bk_move_field(mv[i], 0);
        if ((k == M_MOVE || k == M_GUIDE) && bk_move_field(mv[i], 1) == cur->value) want[bk_move_field(mv[i], 2)] = true;
      }
    }
  }
  for (int h = 0; h < m->nhex; h++) {
    if (!want[h]) continue;
    const sp_hex *e = &m->hex[h];
    if (e->kind == SP_GOAL) continue;
    cw_vec2 p = tg_unstage(g, tg_project(g, v3(e->x, ly_top(e->kind), e->z + 0.55f)));
    bool pill = e->kind == SP_RUBBLE || e->kind == SP_CAMP;
    cw_rect r = pill ? (cw_rect){ p.x - 26, p.y - 13, 52, 26 } : (cw_rect){ p.x - 13, p.y - 13, 26, 26 };
    if (!place(r)) continue;
    char d[4];
    snprintf(d, sizeof d, "%d", e->need);
    /* solid badges with a light rim: they read over foliage, water and sand alike */
    cw_color bg = e->kind == SP_JUNGLE ? cw_hex(0x1c4a16ff) : e->kind == SP_WATER ? cw_hex(0x0e3a6aff) : e->kind == SP_VILLAGE ? cw_hex(0x6a4c10ff)
                  : e->kind == SP_RUBBLE ? cw_hex(0x3a3632ff) : cw_hex(0x5a2012ff);
    if (pill) {
      cw_r2d_round_rect(r, 13, 6, cw_hex(0xfff6e0ff));
      cw_r2d_round_rect((cw_rect){ r.x + 2, r.y + 2, r.w - 4, r.h - 4 }, 11, 6, bg);
      icon(e->kind == SP_RUBBLE ? ART_RUBBLE : ART_CAMP, p.x - 11, p.y, 20, 1);
      text(d, p.x + 12, p.y - 11, 18, cw_hex(0xffffffff), CW_ALIGN_CENTER);
    } else {
      cw_r2d_circle(p, 13, 24, cw_hex(0xfff6e0ff));
      cw_r2d_circle(p, 11, 24, bg);
      text(d, p.x, p.y - 11, 18, cw_hex(0xffffffff), CW_ALIGN_CENTER);
    }
  }
}

/* what a confirm on target t does, in words: the line over the hand says it for the cursor's target, and the tooltip
 * repeats it under the thing's meaning (the same words, from here) */
void view_target_words(const tg_game *g, const tg_target *t, char *line, size_t cap) {
  const sp_state *s = &g->shown;
  const sp_map *m = sp_map_get(s->map);
  line[0] = 0;
  if (!t) return;
  int k = bk_move_field(t->move, 0);
  switch (t->kind) {
  case TG_CARD:
    if (g->mode == UI_PAY) snprintf(line, cap, s->owe_trash ? "Remove %s from your deck for good (%d to go)" : "Discard %s (%d to go)", SP_CARDS[t->value].name, s->owe);
    else if (g->mode == UI_TRASH) snprintf(line, cap, "Remove %s from your deck for good", SP_CARDS[t->value].name);
    else if (!t->on) snprintf(line, cap, "%s: nowhere to use it here; it can still pay for a card", SP_CARDS[t->value].name);
    else if (t->move != BK_MOVE_NONE) snprintf(line, cap, "Play %s now", SP_CARDS[t->value].name);
    else snprintf(line, cap, "Pick %s to choose where it takes you", SP_CARDS[t->value].name);
    break;
  case TG_MARKET: case TG_RESERVE:
    if (t->on) snprintf(line, cap, "Buy %s for %d coins: the marked cards pay", SP_CARDS[t->value].name, SP_CARDS[t->value].cost);
    else snprintf(line, cap, "%s costs %d coins: not yours to buy now", SP_CARDS[t->value].name, SP_CARDS[t->value].cost);
    break;
  case TG_HEX: {
    const sp_hex *e = &m->hex[t->value];
    if (k == M_ENTER) snprintf(line, cap, e->kind == SP_CAMP ? "Step into the camp: remove %d card%s from your deck for good" : "Climb the rubble: discard %d card%s", e->need, e->need > 1 ? "s" : "");
    else if (k == M_GUIDE) snprintf(line, cap, "The guide takes you onto this %s hex, whatever it needs", view_terrain_word(e->kind));
    else if (e->kind == SP_GOAL) snprintf(line, cap, "Reach the sun terrace: the round is played out, then the game ends");
    else snprintf(line, cap, "Go to this %s hex (strength %d), with %s", view_terrain_word(e->kind), e->need, SP_CARDS[g->chosen].name);
    break;
  }
  case TG_BARRIER:
    if (bk_move_field(t->move, 2) == SP_NO) snprintf(line, cap, "Clear the rockfall: discard %d card%s, and keep the barrier", m->block[t->value].need, m->block[t->value].need > 1 ? "s" : "");
    else snprintf(line, cap, "Open the %s barrier (strength %d) with %s, and keep it", view_terrain_word(m->block[t->value].kind), m->block[t->value].need, SP_CARDS[g->chosen].name);
    break;
  case TG_PLATE:
    if (t->value == PL_END) snprintf(line, cap, "End your turn: the rest of your hand is discarded, then draw up to 4");
    else if (t->value == PL_KEEP) snprintf(line, cap, "End your turn but keep your unplayed cards for next turn");
    else if (t->value == PL_BACK) snprintf(line, cap, "Back to your hand");
    else snprintf(line, cap, "Remove no more cards");
    break;
  default: break;
  }
}

/* what the highlighted thing does, and the buttons (the thing's full meaning is its tooltip) */
static void hud_line(const tg_game *g) {
  char line[200];
  view_target_words(g, tg_cursor_target(g), line, sizeof line);
  float y = LY_HAND_Y - 62;
  float w = fmaxf(text_w(line, 19) + 40, 560);
  V.line_r = (cw_rect){ 2 * roundf((LY_HAND_CX - w * 0.5f) * 0.5f), y - 4, 2 * roundf(w * 0.5f), 56 };
  cw_r2d_round_rect((cw_rect){ 2 * roundf((LY_HAND_CX - w * 0.5f) * 0.5f), y - 4, 2 * roundf(w * 0.5f), 56 }, 10, 6, cw_rgba(0.05f, 0.04f, 0.02f, 0.8f));
  if (line[0]) text(line, LY_HAND_CX, y, 19, cw_hex(0xfaf4e6ff), CW_ALIGN_CENTER);
  const char *pr = g->mode == UI_DEST ? "{left|right} {up|down} pick a hex    {choose} go there    {back} back"
                 : g->mode == UI_PAY ? "{left|right} pick a card    {choose} pay with it"
                 : g->mode == UI_TRASH ? "{left|right} pick a card    {choose} remove it"
                                       : "{left|right} {up|down} a card, the market or the map    {choose} use it    {how_to_play} how to play";
  cw_prompt_text(font(), pr, tg_input_seat(g), cw_v2(LY_HAND_CX, y + 26), 17, cw_rgba(1, 1, 1, 0.92f), CW_ALIGN_CENTER);
}

static void hud_setup(const tg_game *g) {
  panel(640 - 520, 120, 1040, 480, 1);
  text("Sunpeak Trail", 640, 132, 34, cw_hex(0xffd870ff), CW_ALIGN_CENTER);
  const sp_map *m = sp_map_get(g->setup_route);
  char line[200];
  snprintf(line, sizeof line, "%s: %s (%d hexes from the landing to the terrace)", m->name, m->blurb, m->steps[m->start[0]]);
  text(line, 640, 182, 18, cw_hex(0xf0e8d8ff), CW_ALIGN_CENTER);
  text("Pick a route", 640, 230, 18, cw_hex(0xd8c8a0ff), CW_ALIGN_CENTER);
  if (g->seats == 1) {
    text("Rivals", 640, 334, 18, cw_hex(0xd8c8a0ff), CW_ALIGN_CENTER);
    text("Rival level", 640, 422, 18, cw_hex(0xd8c8a0ff), CW_ALIGN_CENTER);
  }
  int cur = tg_cursor(g);
  for (int i = 0; i < g->ntargets; i++) {
    const tg_target *t = &g->target[i];
    char lab[48];
    bool chosen = false;
    if (t->value == PL_ROUTE) snprintf(lab, sizeof lab, "%s", sp_map_get(t->extra)->name), chosen = t->extra == g->setup_route;
    else if (t->value == PL_RIVALS) snprintf(lab, sizeof lab, "%d computer rival%s", t->extra, t->extra > 1 ? "s" : ""), chosen = t->extra == g->setup_rivals;
    else if (t->value == PL_LEVEL) snprintf(lab, sizeof lab, "%s", tg_level_name(t->extra)), chosen = t->extra == g->setup_level;
    else snprintf(lab, sizeof lab, "Begin");
    cw_vec2 at = tg_unstage(g, t->at);
    float w = 220, h = 46, x = at.x - w * 0.5f, y = at.y - h * 0.5f;
    bool hot = i == cur;
    cw_r2d_round_rect((cw_rect){ x, y, w, h }, 10, 6, hot ? cw_rgba(0.98f, 0.86f, 0.5f, 0.97f) : chosen ? cw_rgba(0.3f, 0.5f, 0.25f, 0.95f) : cw_rgba(0.12f, 0.1f, 0.07f, 0.92f));
    cw_r2d_round_rect_lines((cw_rect){ x, y, w, h }, 10, 2, 6, cw_rgba(0.9f, 0.75f, 0.45f, 0.7f));
    text(lab, at.x, at.y - 12, 20, hot ? cw_hex(0x1c1408ff) : cw_hex(0xf6efdcff), CW_ALIGN_CENTER);
  }
  cw_prompt_text(font(), "{left|right} {up|down} choose    {choose} pick    {how_to_play} how to play", tg_input_seat(g), cw_v2(640, 610), 18, cw_rgba(1, 1, 1, 0.92f), CW_ALIGN_CENTER);
}

static const char *const HELP[] = {
  "Sunpeak Trail: how to play",
  "Race the other explorers from the landing to the sun terrace. Hands are open: everyone sees every card.",
  "Play a card to move: it crosses hexes of its own terrain while their strengths add up to no more than its own.",
  "Jungle needs jungle cards, water needs paddling, a village needs coin cards; wild cards pick a terrain.",
  "Cards never add together for one hex. Rubble: discard cards to climb it. A camp: remove cards from your deck.",
  "Barriers close the borders between pieces: pay one card of that terrain and strength to open one, and keep it.",
  "Buy one card a turn from the market with the cards in your hand: coin cards pay their coins, others half a coin.",
  "End a move next to a cave to take its top find. End your turn to discard and draw back up to four.",
  "When someone reaches the terrace the round is played out; of those there, the most barriers wins.",
};

void view_help(const tg_game *g, cw_vec2 sz, bool close_prompt) {
  (void)g;
  float u = sz.y / 720.0f, pw = 1120 * u, ph = 520 * u, px = sz.x * 0.5f - pw * 0.5f, py = sz.y * 0.5f - ph * 0.5f - 30 * u;
  panel(px, py, pw, ph, 1);
  panel(px, py, pw, ph, 1);
  for (unsigned i = 0; i < sizeof HELP / sizeof HELP[0]; i++)
    text(HELP[i], px + 28 * u, py + (18 + (float)i * 40) * u, (i ? 18 : 28) * u, i ? cw_hex(0xf0ead8ff) : cw_hex(0xffd870ff), CW_ALIGN_LEFT);
  cw_prompt_text(font(), "Point at anything, or move the cursor onto it, to read what it is.    {look} look closer", -1, cw_v2(px + 28 * u, py + 378 * u), 18 * u,
                 cw_hex(0xffe8a0ff), CW_ALIGN_LEFT);
  /* the terrains at a glance */
  static const int ICN[6] = { ART_JUNGLE, ART_WATER, ART_COIN, ART_RUBBLE, ART_CAMP, ART_SUN };
  static const char *const LAB[6] = { "jungle", "water", "village", "rubble", "camp", "terrace" };
  for (int i = 0; i < 6; i++) {
    float x = px + 120 * u + (float)i * 170 * u, y = py + ph - 86 * u;
    icon(ICN[i], x, y, 40 * u, 1);
    text(LAB[i], x + 26 * u, y - 12 * u, 18 * u, cw_hex(0xf0ead8ff), CW_ALIGN_LEFT);
  }
  if (close_prompt) cw_prompt_text(font(), "{choose} close", -1, cw_v2(sz.x * 0.5f, py + ph - 40 * u), 20 * u, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
}

/* the whole route at a glance, under the explorers: every hex in its terrain's colour, the standing barriers, the
 * terrace and every explorer, so a newcomer always sees where the race goes */
static void hud_minimap(const tg_game *g) {
  const sp_state *s = &g->shown;
  const sp_map *m = sp_map_get(s->map);
  float bx = 10, by = rows_bottom(g->players) + 2, bw = 330, bh = 486 - by;
  if (bh < 120) return;
  cw_r2d_round_rect((cw_rect){ bx, by, bw, bh }, 12, 6, cw_hex(0x15110cff));
  cw_r2d_round_rect_lines((cw_rect){ bx, by, bw, bh }, 12, 2, 6, cw_rgba(0.85f, 0.72f, 0.45f, 0.5f));
  text("The route: landing to terrace", bx + 12, by + 4, 17, cw_hex(0xf0e0b0ff), CW_ALIGN_LEFT);
  /* the route turned a quarter when it runs away from the players, so the landing is on the left and the terrace on
   * the right and the map fills the wide panel */
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (int i = 0; i < m->nhex; i++) x0 = fminf(x0, m->hex[i].x), x1 = fmaxf(x1, m->hex[i].x), z0 = fminf(z0, m->hex[i].z), z1 = fmaxf(z1, m->hex[i].z);
  bool turn_q = (z1 - z0) > (x1 - x0);
  float uw = turn_q ? z1 - z0 : x1 - x0, vh = turn_q ? x1 - x0 : z1 - z0;
  float aw = bw - 20, ah = bh - 34, sc = fminf(aw / (uw + 1.8f), ah / (vh + 1.8f));
  float ou = bx + 10 + (aw - uw * sc) * 0.5f, ov = by + 28 + (ah - vh * sc) * 0.5f;
#define MINI(wx, wz) (turn_q ? cw_v2(ou + (z1 - (wz)) * sc, ov + ((wx) - x0) * sc) : cw_v2(ou + ((wx) - x0) * sc, ov + ((wz) - z0) * sc))
  static const uint32_t COL[8] = { 0x5f9a3aff, 0x4aa6c8ff, 0xd8b878ff, 0x8a8178ff, 0x9a5a3eff, 0x5e5a56ff, 0x4a4640ff, 0xf0c850ff };
  for (int i = 0; i < m->nhex; i++) {
    const sp_hex *e = &m->hex[i];
    cw_vec2 c = MINI(e->x, e->z), pts[6];
    for (int k = 0; k < 6; k++) {
      float a = ((turn_q ? 0.0f : 30.0f) + 60.0f * (float)k) * 0.0174533f;
      pts[k] = cw_v2(c.x + cosf(a) * sc * 0.93f, c.y + sinf(a) * sc * 0.93f);
    }
    uint32_t col = COL[e->kind];
    if (e->kind <= SP_VILLAGE && e->need > 1) col = (uint32_t)((((col >> 24) & 255) * 7 / 10) << 24 | (((col >> 16) & 255) * 7 / 10) << 16 | (((col >> 8) & 255) * 7 / 10) << 8 | 0xff);
    cw_r2d_polygon(pts, 6, cw_hex(col));
  }
  for (int b = 0; b < m->nblocks; b++) {
    if (s->block_owner[b]) continue;
    t3_vec3 w = ly_barrier(m, b);
    cw_vec2 c = MINI(w.x, w.z);
    cw_r2d_circle(c, 11, 16, cw_hex(0x1c1610ff));
    icon(ART_GATE, c.x, c.y, 18, 1);
  }
  /* the terrace: a sun over the goal hexes */
  float gx = 0, gz = 0;
  int gn = 0;
  for (int i = 0; i < m->nhex; i++)
    if (m->hex[i].kind == SP_GOAL) gx += m->hex[i].x, gz += m->hex[i].z, gn++;
  if (gn) { cw_vec2 gp = MINI(gx / (float)gn, gz / (float)gn); icon(ART_SUN, gp.x, gp.y, 34, 1); }
  for (int p = 0; p < g->players; p++) {
    const sp_hex *e = &m->hex[s->pos[p]];
    cw_vec2 c = MINI(e->x, e->z);
    c.x += (float)(p % 2) * 4 - 2, c.y += (float)(p / 2) * 4 - 2;
    bool turn = p == s->cur && !g->over;
    cw_r2d_circle(c, turn ? 11 : 8, 16, cw_hex(0xfff6e0ff));
    cw_r2d_circle(c, turn ? 8.5f : 6, 16, bk_seat_color(p));
  }
#undef MINI
}

/* Project into canvas pixels before the HUD switches to stage coordinates. */
void view_accents(void) { bk_marks_draw(&V.accents, V.camera); }

void view_hud(const tg_game *g, float dt) {
  cw_vec2 sz = { LY_CANVAS_W, LY_CANVAS_H }; /* drawn on the stage: main.c sets the transform */
  float u = 1;
  if (g->mode == UI_SETUP) {
    hud_setup(g);
  } else if (g->match) {
    const sp_state *s = &g->shown;
    if (!g->help) hud_map_marks(g);
    hud_players(g);
    hud_minimap(g);
    bool person = g->turn >= 0 && !tg_cpu(g, g->turn);
    bool choosing = !g->over && !tg_busy(g) && !g->dirty && g->mode == UI_HAND;
    hud_market(g, u, choosing, dt);
    if (!g->over) {
      hud_hand(g, u, dt);
      hud_plates(g, dt);
      if (!tg_busy(g) && !g->dirty && person) hud_line(g);
      if (!person || tg_busy(g)) {
        char who[96], nm[32];
        const char *what = s->phase == PH_PAY ? "pays for the way" : "is on the move";
        snprintf(who, sizeof who, "%s %s", view_who_name(g, s->cur, nm, sizeof nm), what);
        float tw = text_w(who, 20) + 40, ty = LY_HAND_Y - 50;
        cw_r2d_round_rect((cw_rect){ 2 * roundf((LY_HAND_CX - tw * 0.5f) * 0.5f), ty - 4, 2 * roundf(tw * 0.5f), 32 }, 10, 6, cw_rgba(0.05f, 0.04f, 0.02f, 0.8f));
        text(who, LY_HAND_CX, ty, 20, bk_seat_color(s->cur), CW_ALIGN_CENTER);
      }
    }
    if (V.banner[0] && V.banner_t < 3.0f && !g->over) {
      float a = clampf(V.banner_t * 3, 0, 1) * clampf((3.0f - V.banner_t) * 2, 0, 1);
      float fs = 21, w = text_w(V.banner, fs) + 50;
      if (w > 640) fs = fmaxf(15.0f, fs * 590 / (w - 50)), w = text_w(V.banner, fs) + 50;
      panel(672 - w * 0.5f, 10, w, 40, a);
      text(V.banner, 672, 17, fs, with_a(rgba(V.banner_rgba), a), CW_ALIGN_CENTER);
    }
    if (g->over) {
      float pw = 720, ph = 300, px = 640 - pw * 0.5f, py = 160;
      float a = clampf((float)g->over_ticks / 30.0f, 0, 1);
      panel(px, py, pw, ph, a);
      panel(px, py, pw, ph, a);
      char nm[32], line[160];
      int w = s->winner;
      snprintf(line, sizeof line, "%s wins the race!", view_who_name(g, w, nm, sizeof nm));
      text(line, 640, py + 20, 34, with_a(bk_seat_color(w), a), CW_ALIGN_CENTER);
      text(s->reason ? "Nobody reached the terrace in time: the nearest explorer wins." : "Of the explorers at the terrace, the one with the most barriers wins.", 640, py + 72, 18,
           cw_rgba(0.95f, 0.92f, 0.85f, a), CW_ALIGN_CENTER);
      for (int p = 0; p < g->players; p++) {
        float ry = py + 112 + 34 * (float)p;
        cw_r2d_circle(cw_v2(px + 60, ry + 12), 11, 20, with_a(bk_seat_color(p), a));
        snprintf(line, sizeof line, "%s%s: %s, %d barrier%s", view_who_name(g, p, nm, sizeof nm), view_who_kind(g, p), s->done[p] ? "at the terrace" : "on the way", s->blocks_won[p], s->blocks_won[p] == 1 ? "" : "s");
        text(line, px + 84, ry, 20, cw_rgba(0.95f, 0.92f, 0.85f, a), CW_ALIGN_LEFT);
      }
      cw_prompt_text(font(), "{choose} back to the title", -1, cw_v2(640, py + ph - 40), 20, cw_rgba(1, 1, 1, a), CW_ALIGN_CENTER);
    }
    bk_deltas_draw(&V.deltas, font(), 26);
  }
  if (bk_rules_begin(g->help)) view_help(g, sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
}
