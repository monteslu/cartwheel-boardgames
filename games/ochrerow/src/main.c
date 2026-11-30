/* Ochre Row: the app. The shell (lobby, pause, settings), the table in 3D (walnut, linen, cards drawn once into
 * textures, weighty pigment cubes that fly and land), the HUD and the flow from the how-to-play card through a match to
 * the results. Rules and the selection live in rules.c and game.c; this file only reads them.
 *
 *   ochrerow        the game
 *   ochrerow_auto   computer traders on every seat (Hard, Normal, Easy), match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): OCHREROW_SEATS=p,c1 (bk_lobby_test_start), OCHREROW_SEED=<n>, OCHREROW_ONE_MATCH=1 (hold
 * the results), OCHREROW_FAST=1 (CPUs without pauses), BK_NO_HUD=1 (the art script's frames),
 * OCHREROW_TEST_STALE_CHEST=1 (a gate's control: cubes that never follow the rules), OCHREROW_TEST_HIDE=<kind> (a
 * control: the table never offers that kind of move). Debug command `replay` (or.replay_match). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_shell.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "sound.h"

#define PI 3.14159265f

/* ── the pigments' look ───────────────────────────────────────────────────────────────────────── */

static const char *const PIGMENT[OR_GOODS] = {"ochre", "cinnabar", "malachite", "lapis"};
static const char *const PIGMENT_CAP[OR_GOODS] = {"Ochre", "Cinnabar", "Malachite", "Lapis"};
/* sRGB: a light yellow earth, a deep red, a fresh green, a dark blue: told apart by lightness as well as hue, and
 * every cube and icon carries its grade in pips (1 to 4) */
static const uint32_t PIG_RGB[OR_GOODS] = {0xe2ad44ff, 0xa9311fff, 0x45a466ff, 0x26408fff};
static cw_color pig(int g, float k) {
  cw_color c = cw_hex(PIG_RGB[g]);
  return cw_rgba(fminf(1, c.r * k), fminf(1, c.g * k), fminf(1, c.b * k), 1);
}

/* ── state ────────────────────────────────────────────────────────────────────────────────────── */

enum { FLOW_HOWTO, FLOW_PLAY, FLOW_RESULTS };
enum { FACE_COMM = 100, FACE_BACK_TRADE = BK_FACE_BACK, FACE_BACK_COMM = BK_FACE_BACK + 1 }; /* 0..44 trade kinds */
enum { H_BOWL = 0, H_CHEST = 1, H_CARD = 5 }; /* cube holders: a bowl, a chest (1 + seat), a row card (5 + card id) */

#define CUBES_PER 60
#define NCUBES (OR_GOODS * CUBES_PER)
#define NGHOST 12
#define NCOINS (2 * BK_MAX_SEATS)
typedef struct cube {
  int good, holder, slot;
  t3_vec3 pos, from, to;
  float t, dur, delay, yaw, spin;
  bool flying, shown;
} cube;
typedef struct coin { t3_vec3 pos; int holder; } coin; /* holder -1 the table, else a seat */

static struct {
  cw_tree *tree;
  cw_node world, cam, ring, cards[OR_CARDS], comms[OR_COMMS], deck[2], deck_top[2], plaques[3], mats[BK_MAX_SEATS],
      mat_trim[BK_MAX_SEATS], comp[BK_MAX_SEATS][OR_GOODS], cube_n[NCUBES], ghost_n[OR_GOODS][NGHOST], gold_n[NCOINS],
      silver_n[NCOINS], halo[TG_COUNT], rail, played_tray;
  bk_pose card_pose[OR_CARDS], comm_pose[OR_COMMS];
  float card_scale[OR_CARDS], comm_scale[OR_COMMS];
  float halo_k[TG_COUNT], plaque_k[3], trim_k[BK_MAX_SEATS];
  cube cubes[NCUBES];
  coin gold[NCOINS], silver[NCOINS];
  or_game g;
  int flow;
  bool in_match, built, fresh;
  bk_seat seats[BK_MAX_SEATS];
  int players;
  cw_font serif, sans;
  bk_counter score[BK_MAX_SEATS];
  bk_deltas deltas;
  float t;
  t3_vec3 ring_pos;
  uint64_t match_no, start_seed;
  int start_flow, results_ticks;
  cw_vec2 canvas;
  or_state last;
  bool have_last;
  int cube_short;
  bool hands_shown, hands_toggled;
} V;

static struct {
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t len;
} R;

static int a_up, a_down, a_left, a_right, a_pick, a_back;
static cw_action a_hands; /* hold to see every hand at reading size */

/* debug fields: what gates and bots read (or.*) */
static struct {
  int32_t ticks, flow, in_match, players, seat, turns, over, winner, finished, score[BK_MAX_SEATS], ncomm[BK_MAX_SEATS],
      goods[BK_MAX_SEATS * OR_GOODS], cursor, ui_mode, phase, moves, match_no, cpu_seat, active_n, active[TG_COUNT],
      kind[TG_COUNT], hand_n, chest_shown[BK_MAX_SEATS * OR_GOODS], chest_mismatch, cube_short, flying, pad_kinds[16],
      pointer_kinds[16], cpu_kinds[16], last_kind, last_via, plaque_on[3], decisions, row_n, ghost_shown, preview, hands[BK_MAX_SEATS],
      played[BK_MAX_SEATS], undos, snd_kinds;
  float active_xy[2 * TG_COUNT];
  uint32_t hash;
} D;

/* ── card faces ───────────────────────────────────────────────────────────────────────────────── */

static cw_text_metrics text_c(cw_font f, const char *s, float x, float y, float size, cw_color col, cw_text_align al) {
  cw_text_style st = {.size = size, .color = col, .align = al, .own_backdrop = true, .fixed_size = true};
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? m.width * 0.5f : al == CW_ALIGN_RIGHT ? m.width : 0;
  st.align = CW_ALIGN_LEFT;
  return cw_r2d_text(f, s, cw_v2(x - ox, y), &st);
}

/* a cube seen from the front: its pigment, a lit top edge and its grade in pips */
static void cube_icon(cw_vec2 c, float s, int g, float alpha) {
  cw_color body = pig(g, 1), top = pig(g, 1.35f), dark = pig(g, 0.55f);
  body.a = top.a = dark.a = alpha;
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.5f, c.y - s * 0.5f, s, s), s * 0.14f, 4, dark);
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.44f, c.y - s * 0.44f, s * 0.88f, s * 0.82f), s * 0.11f, 4, body);
  cw_r2d_rect(cw_rect_make(c.x - s * 0.36f, c.y - s * 0.42f, s * 0.72f, s * 0.1f), top);
  cw_color pip = g >= 1 ? cw_rgba(1, 0.96f, 0.86f, 0.92f * alpha) : cw_rgba(0.28f, 0.17f, 0.04f, 0.85f * alpha);
  static const float P[4][4][2] = {{{0, 0}}, {{-0.2f, -0.2f}, {0.2f, 0.2f}}, {{-0.22f, -0.22f}, {0, 0}, {0.22f, 0.22f}},
                                   {{-0.2f, -0.2f}, {0.2f, -0.2f}, {-0.2f, 0.2f}, {0.2f, 0.2f}}};
  for (int i = 0; i <= g; i++) cw_r2d_circle(cw_v2(c.x + P[g][i][0] * s, c.y + P[g][i][1] * s + s * 0.03f), s * 0.085f, 10, pip);
}

/* a row of cubes (counts per pigment), centred on x, up to `per` a line */
static void cube_row(const uint8_t *n, float x, float y, float s, int per) {
  int total = n[0] + n[1] + n[2] + n[3], lines = (total + per - 1) / per, k = 0;
  for (int g = 0; g < OR_GOODS; g++)
    for (int i = 0; i < n[g]; i++, k++) {
      int line = k / per, col = k % per, in_line = line + 1 < lines ? per : total - line * per;
      float cx = x + ((float)col - (float)(in_line - 1) * 0.5f) * s * 1.12f;
      cube_icon(cw_v2(cx, y + (float)line * s * 1.12f - (float)(lines - 1) * s * 0.56f), s, g, 1);
    }
}

static void parchment(cw_vec2 px, cw_color base, cw_color edge) {
  cw_r2d_rect(cw_rect_make(0, 0, px.x, px.y), edge);
  cw_r2d_round_rect(cw_rect_make(px.x * 0.04f, px.x * 0.04f, px.x * 0.92f, px.y - px.x * 0.08f), px.x * 0.05f, 6, base);
}

static void paint_trade(int def, cw_vec2 px) {
  const or_trade *t = def < 2 ? or_trade_of(def) : or_trade_of(OR_STARTERS + def - 2);
  cw_color ink = cw_rgba(0.17f, 0.11f, 0.06f, 1);
  static const uint32_t BAND[3] = {0x6b4a22ff, 0x5a3550ff, 0x2f4a52ff}; /* gather earth, refine plum, swap slate */
  parchment(px, cw_rgba(0.94f, 0.89f, 0.78f, 1), cw_hex(BAND[t->kind]));
  float w = px.x, h = px.y;
  cw_r2d_round_rect(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h * 0.17f), w * 0.05f, 6, cw_hex(BAND[t->kind]));
  static const char *const NAME[3] = {"GATHER", "REFINE", "SWAP"};
  text_c(V.serif, NAME[t->kind], w * 0.5f, h * 0.045f, h * 0.105f, cw_rgba(0.98f, 0.93f, 0.8f, 1), CW_ALIGN_CENTER);
  if (def < 2) cw_r2d_circle(cw_v2(w * 0.88f, h * 0.11f), w * 0.04f, 10, cw_rgba(0.98f, 0.93f, 0.8f, 0.8f)); /* a starting card */
  float s = w * 0.2f;
  if (t->kind == OR_GATHER) {
    text_c(V.serif, "+", w * 0.5f, h * 0.27f, h * 0.16f, ink, CW_ALIGN_CENTER);
    cube_row(t->out, w * 0.5f, h * 0.64f, s, 3);
  } else if (t->kind == OR_REFINE) {
    /* an arrow up and the number of steps, big */
    cw_vec2 a[7] = {{w * 0.5f, h * 0.27f}, {w * 0.78f, h * 0.5f}, {w * 0.62f, h * 0.5f}, {w * 0.62f, h * 0.8f}, {w * 0.38f, h * 0.8f}, {w * 0.38f, h * 0.5f}, {w * 0.22f, h * 0.5f}};
    cw_r2d_polygon(a, 7, cw_hex(BAND[1]));
    char b[8];
    snprintf(b, sizeof b, "%d", t->steps);
    text_c(V.serif, b, w * 0.5f, h * 0.5f, h * 0.24f, cw_rgba(0.98f, 0.93f, 0.8f, 1), CW_ALIGN_CENTER);
    for (int g = 0; g < OR_GOODS; g++) cube_icon(cw_v2(w * (0.2f + 0.2f * (float)g), h * 0.89f), w * 0.13f, g, 1);
  } else {
    int nin = t->in[0] + t->in[1] + t->in[2] + t->in[3], nout = t->out[0] + t->out[1] + t->out[2] + t->out[3];
    float si = nin > 4 ? w * 0.16f : s, so = nout > 4 ? w * 0.16f : s;
    cube_row(t->in, w * 0.5f, h * 0.34f, si, nin > 4 ? 5 : 3);
    cw_vec2 a[3] = {{w * 0.34f, h * 0.51f}, {w * 0.66f, h * 0.51f}, {w * 0.5f, h * 0.6f}};
    cw_r2d_polygon(a, 3, cw_hex(BAND[2]));
    cube_row(t->out, w * 0.5f, h * 0.76f, so, nout > 4 ? 5 : 3);
  }
}

static void paint_comm(int k, cw_vec2 px) {
  const or_comm *c = or_comm_of(k);
  float w = px.x, h = px.y;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_rgba(0.36f, 0.24f, 0.12f, 1));
  /* the picture in a gilt frame: a calm little painting in the commission's own pigments */
  cw_rect fr = cw_rect_make(w * 0.07f, w * 0.07f, w * 0.86f, h * 0.55f);
  cw_r2d_rect(fr, cw_rgba(0.74f, 0.57f, 0.25f, 1));
  cw_rect cv = cw_rect_make(fr.x + w * 0.05f, fr.y + w * 0.05f, fr.w - w * 0.1f, fr.h - w * 0.1f);
  int lead = 0;
  for (int g = 0; g < OR_GOODS; g++)
    if (c->cost[g] >= c->cost[lead]) lead = g;
  cw_color sky = pig(lead, 1.25f);
  cw_r2d_rect(cv, cw_rgba(0.92f * 0.6f + sky.r * 0.4f, 0.88f * 0.6f + sky.g * 0.4f, 0.78f * 0.6f + sky.b * 0.4f, 1));
  uint32_t seed = (uint32_t)k * 2654435761u;
  int band = 0;
  for (int g = 0; g < OR_GOODS; g++)
    for (int i = 0; i < c->cost[g]; i++, band++) { /* a hill or a field per cube, back to front */
      float y0 = cv.y + cv.h * (0.38f + 0.12f * (float)band);
      seed = seed * 1664525u + 1013904223u;
      float ph = (float)(seed >> 8 & 255) / 255.0f * 6.28f;
      cw_vec2 pts[18];
      int n = 0;
      for (int j = 0; j <= 15; j++) {
        float x = cv.x + cv.w * (float)j / 15.0f;
        pts[n++] = cw_v2(x, y0 + sinf(ph + (float)j * 0.55f) * cv.h * 0.06f);
      }
      pts[n++] = cw_v2(cv.x + cv.w, cv.y + cv.h);
      pts[n++] = cw_v2(cv.x, cv.y + cv.h);
      cw_r2d_polygon(pts, n, pig(g, 0.85f + 0.08f * (float)i));
    }
  cw_r2d_circle(cw_v2(cv.x + cv.w * 0.78f, cv.y + cv.h * 0.22f), cv.w * 0.08f, 16, cw_rgba(1, 0.96f, 0.84f, 0.9f));
  /* points: a big number on a cream plate */
  cw_r2d_round_rect(cw_rect_make(w * 0.3f, h * 0.555f, w * 0.4f, h * 0.15f), w * 0.05f, 6, cw_rgba(0.95f, 0.9f, 0.79f, 1));
  char b[8];
  snprintf(b, sizeof b, "%d", c->points);
  text_c(V.serif, b, w * 0.5f, h * 0.555f, h * 0.15f, cw_rgba(0.2f, 0.12f, 0.05f, 1), CW_ALIGN_CENTER);
  /* the cost */
  int n = c->cost[0] + c->cost[1] + c->cost[2] + c->cost[3];
  cube_row(c->cost, w * 0.5f, h * 0.84f, n > 3 ? w * 0.16f : w * 0.2f, n > 3 ? 5 : 3);
}

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  float w = px.x, h = px.y;
  if (face == FACE_BACK_TRADE || face == FACE_BACK_COMM) {
    bool comm = face == FACE_BACK_COMM;
    cw_r2d_rect(cw_rect_make(0, 0, w, h), comm ? cw_rgba(0.28f, 0.09f, 0.07f, 1) : cw_rgba(0.24f, 0.15f, 0.07f, 1));
    cw_color line = comm ? cw_rgba(0.78f, 0.6f, 0.28f, 1) : pig(0, 1);
    cw_r2d_round_rect_lines(cw_rect_make(w * 0.08f, w * 0.08f, w * 0.84f, h - w * 0.16f), w * 0.05f, w * 0.02f, 6, line);
    for (int i = 0; i < 4; i++) cube_icon(cw_v2(w * (0.5f + (i % 2 ? 0.13f : -0.13f)), h * (0.42f + (i / 2 ? 0.13f : 0))), w * 0.2f, i, 1);
    text_c(V.serif, comm ? "COMMISSION" : "OCHRE ROW", w * 0.5f, h * 0.76f, h * 0.07f, line, CW_ALIGN_CENTER);
    return;
  }
  if (face >= FACE_COMM) paint_comm(face - FACE_COMM, px);
  else paint_trade(face, px);
}

static int trade_face(int card) { return card < OR_STARTERS ? card & 1 : 2 + card - OR_STARTERS; }

/* ── building the table ───────────────────────────────────────────────────────────────────────── */

static cw_node box(cw_node parent, const char *name, t3_vec3 pos, t3_vec3 size, cw_color col, float rough, float metal) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  cw_node_set(n, "primitive", cw_val_enum("BOX"));
  cw_node_set(n, "size", cw_val_vec3(size.x, size.y, size.z));
  cw_node_set(n, "color", cw_val_color(col.r, col.g, col.b, 1));
  cw_node_set(n, "roughness", cw_val_float(rough));
  cw_node_set(n, "metalness", cw_val_float(metal));
  cw_node_set(n, "cast_shadow", cw_val_bool(true));
  cw_node_set(n, "receive_shadow", cw_val_bool(true));
  cw_node3d_set_position(n, pos);
  return n;
}
static void set_visible(cw_node n, bool on) { cw_node_set(n, "visible", cw_val_bool(on)); }

/* a cube with rounded edges (a pressed cake of pigment), uv per face for the grade pips */
#define CUBE_S 0.28f
static t3_geometry *rounded_cube(float half, float r, int seg) {
  int nv = 6 * seg * seg * 6;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nor = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  int k = 0;
  static const int AX[6][3] = {{0, 1, 2}, {0, 1, 2}, {1, 2, 0}, {1, 2, 0}, {2, 0, 1}, {2, 0, 1}};
  for (int f = 0; f < 6; f++) {
    int a = AX[f][0], b = AX[f][1], c = AX[f][2];
    float sgn = f % 2 ? -1.0f : 1.0f;
    for (int i = 0; i < seg; i++)
      for (int j = 0; j < seg; j++) {
        int quad[6][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j}, {i + 1, j + 1}, {i, j + 1}};
        if (sgn < 0) { int t0 = quad[1][0], t1 = quad[1][1]; quad[1][0] = quad[2][0], quad[1][1] = quad[2][1], quad[2][0] = t0, quad[2][1] = t1;
                       t0 = quad[4][0], t1 = quad[4][1]; quad[4][0] = quad[5][0], quad[4][1] = quad[5][1], quad[5][0] = t0, quad[5][1] = t1; }
        for (int q = 0; q < 6; q++) {
          float u = (float)quad[q][0] / (float)seg, v = (float)quad[q][1] / (float)seg;
          float p[3];
          p[c] = sgn * half, p[a] = (u * 2 - 1) * half, p[b] = (v * 2 - 1) * half;
          float in[3], d[3];
          for (int e = 0; e < 3; e++) {
            float lim = half - r;
            in[e] = p[e] > lim ? lim : p[e] < -lim ? -lim : p[e];
            d[e] = p[e] - in[e];
          }
          float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
          for (int e = 0; e < 3; e++) {
            float nn = l > 1e-6f ? d[e] / l : 0;
            pos[k * 3 + e] = in[e] + nn * r;
            nor[k * 3 + e] = nn;
          }
          uv[k * 2] = u, uv[k * 2 + 1] = v;
          k++;
        }
      }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, k, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nor, k, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, k, 2));
  free(pos), free(nor), free(uv);
  return g;
}

/* each pigment's face: a fine grain and its grade pips, baked once */
static t3_texture *pigment_texture(int g) {
  enum { S = 64 };
  static uint8_t px[S * S * 4];
  cw_color c = pig(g, 1);
  uint32_t seed = 977u * (uint32_t)(g + 1);
  static const float P[4][4][2] = {{{0, 0}}, {{-0.2f, -0.2f}, {0.2f, 0.2f}}, {{-0.22f, -0.22f}, {0, 0}, {0.22f, 0.22f}},
                                   {{-0.2f, -0.2f}, {0.2f, -0.2f}, {-0.2f, 0.2f}, {0.2f, 0.2f}}};
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      seed = seed * 1664525u + 1013904223u;
      float n = ((float)(seed >> 24) / 255.0f - 0.5f) * 0.08f, k = 1 + n;
      float r = c.r * k, gg = c.g * k, b = c.b * k;
      float fx = (float)x / S - 0.5f, fy = (float)y / S - 0.5f;
      for (int i = 0; i <= g; i++) {
        float dx = fx - P[g][i][0], dy = fy - P[g][i][1], d = sqrtf(dx * dx + dy * dy);
        float a = d < 0.075f ? 1 : d < 0.095f ? (0.095f - d) / 0.02f : 0;
        float pr = g ? 0.97f : 0.33f, pg = g ? 0.93f : 0.21f, pb = g ? 0.82f : 0.06f;
        r += (pr - r) * a * 0.9f, gg += (pg - gg) * a * 0.9f, b += (pb - b) * a * 0.9f;
      }
      uint8_t *o = &px[(y * S + x) * 4];
      o[0] = (uint8_t)lroundf(fminf(1, fmaxf(0, r)) * 255), o[1] = (uint8_t)lroundf(fminf(1, fmaxf(0, gg)) * 255);
      o[2] = (uint8_t)lroundf(fminf(1, fmaxf(0, b)) * 255), o[3] = 255;
    }
  t3_texture *t = t3_data_texture_new(S, S, px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  return t;
}

static t3_geometry *G_CUBE;
static t3_material *M_CUBE[OR_GOODS];

static cw_node cube_node(const char *name, int g) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(V.world, n);
  t3_mesh *m = t3_mesh_new(G_CUBE, M_CUBE[g]);
  m->base.cast_shadow = m->base.receive_shadow = true;
  if (!cw_mesh3d_set_procedural(n, m)) CW_FATAL("ochrerow: a cube mesh was refused");
  t3_release(m);
  set_visible(n, false);
  return n;
}

static cw_node coin_node(const char *name, bool gold) {
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(V.world, n);
  cw_node_set(n, "primitive", cw_val_enum("CYLINDER"));
  cw_node_set(n, "size", cw_val_vec3(0.46f, 0.07f, 0));
  cw_color c = gold ? cw_rgba(0.98f, 0.66f, 0.16f, 1) : cw_rgba(0.88f, 0.9f, 0.93f, 1);
  cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(n, "metalness", cw_val_float(0.55f));
  cw_node_set(n, "roughness", cw_val_float(0.35f));
  cw_node_set(n, "emissive", cw_val_color(gold ? 0.16f : 0.1f, gold ? 0.11f : 0.1f, gold ? 0.03f : 0.1f, 1));
  cw_node_set(n, "cast_shadow", cw_val_bool(true));
  set_visible(n, false);
  return n;
}

static void build_table(void) {
  cw_node w = V.world;
  /* walnut, a linen cloth, a leather rail under the hand, a tray for the played pile */
  box(w, "Table", (t3_vec3){1.0f, -0.32f, 0.0f}, (t3_vec3){23.0f, 0.6f, 13.2f}, cw_rgba(0.08f, 0.04f, 0.018f, 1), 0.5f, 0);
  box(w, "Cloth", (t3_vec3){-2.45f, -0.012f, 0.0f}, (t3_vec3){13.6f, 0.02f, 12.2f}, cw_rgba(0.03f, 0.055f, 0.048f, 1), 0.97f, 0); /* deep enough that the pale cards stand off it at 3:1 */
  V.rail = box(w, "Rail", (t3_vec3){-2.45f, -0.004f, 3.8f}, (t3_vec3){13.0f, 0.02f, 2.6f}, cw_rgba(0.15f, 0.085f, 0.045f, 1), 0.7f, 0);
  box(w, "RailTrim", (t3_vec3){-2.45f, -0.008f, 3.8f}, (t3_vec3){13.12f, 0.02f, 2.72f}, cw_rgba(0.62f, 0.45f, 0.18f, 1), 0.35f, 0.8f);
  V.played_tray = box(w, "PlayedTray", (t3_vec3){2.97f, 0.0f, 3.8f}, (t3_vec3){2.55f, 0.03f, 2.3f}, cw_rgba(0.16f, 0.09f, 0.05f, 1), 0.65f, 0);
  /* the row slots: faint inlays where the open cards lie */
  for (int i = 0; i < OR_CROW; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "CommSlot%d", i);
    t3_vec3 p = or_comm_pos(i);
    box(w, nm, (t3_vec3){p.x, -0.0f, p.z}, (t3_vec3){OR_CARD_W + 0.12f, 0.012f, OR_CARD_H + 0.12f}, cw_rgba(0.42f, 0.33f, 0.22f, 1), 0.9f, 0);
  }
  for (int i = 0; i < OR_ROW; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "RowSlot%d", i);
    t3_vec3 p = or_row_pos(i);
    box(w, nm, (t3_vec3){p.x, -0.0f, p.z}, (t3_vec3){OR_CARD_W + 0.12f, 0.012f, OR_CARD_H + 0.12f}, cw_rgba(0.42f, 0.33f, 0.22f, 1), 0.9f, 0);
  }
  /* the mats: a trim in the seat's colour, dark leather, a chest of four compartments */
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    char nm[24];
    snprintf(nm, sizeof nm, "MatTrim%d", s);
    V.mat_trim[s] = box(w, nm, (t3_vec3){0, -0.006f, 0}, (t3_vec3){OR_MAT_W + 0.14f, 0.02f, 1}, bk_seat_color(s), 0.5f, 0.1f);
    snprintf(nm, sizeof nm, "Mat%d", s);
    V.mats[s] = box(w, nm, (t3_vec3){0, 0.002f, 0}, (t3_vec3){OR_MAT_W, 0.02f, 1}, cw_rgba(0.2f, 0.115f, 0.06f, 1), 0.75f, 0);
    for (int g = 0; g < OR_GOODS; g++) {
      snprintf(nm, sizeof nm, "Comp%d_%d", s, g);
      V.comp[s][g] = box(w, nm, (t3_vec3){0, 0.01f, 0}, (t3_vec3){0.84f, 0.04f, 1}, cw_rgba(0.09f, 0.055f, 0.03f, 1), 0.85f, 0);
    }
  }
  G_CUBE = rounded_cube(CUBE_S * 0.5f, CUBE_S * 0.16f, 5);
  for (int g = 0; g < OR_GOODS; g++) {
    t3_material *m = t3_mesh_standard_material_new(0xffffff);
    m->roughness = 0.78f;
    m->metalness = 0;
    t3_texture *tx = pigment_texture(g);
    t3_material_set_texture(m, T3_MAP, tx);
    t3_release(tx);
    M_CUBE[g] = m;
  }
  /* the supply bowls: turned wood, each with a heap of its pigment */
  for (int g = 0; g < OR_GOODS; g++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Bowl%d", g);
    t3_vec3 p = or_bowl_pos(g);
    cw_node b = cw_node_new("MeshInstance3D", nm);
    cw_node_add_child(w, b);
    cw_node_set(b, "primitive", cw_val_enum("CYLINDER"));
    cw_node_set(b, "size", cw_val_vec3(1.2f, 0.16f, 0));
    cw_node_set(b, "color", cw_val_color(0.33f, 0.19f, 0.09f, 1));
    cw_node_set(b, "roughness", cw_val_float(0.55f));
    cw_node_set(b, "cast_shadow", cw_val_bool(true));
    cw_node_set(b, "receive_shadow", cw_val_bool(true));
    cw_node3d_set_position(b, (t3_vec3){p.x, 0.08f, p.z});
    static const float HEAP[9][3] = {{0, 0, 0}, {0.3f, 0, 0.06f}, {-0.29f, 0, 0.12f}, {0.06f, 0, -0.3f}, {-0.14f, 0, 0.3f},
                                     {0.3f, 0, -0.26f}, {0.03f, 0.26f, 0.03f}, {0.17f, 0.25f, -0.13f}, {-0.15f, 0.25f, 0.14f}};
    for (int i = 0; i < 9; i++) {
      snprintf(nm, sizeof nm, "Heap%d_%d", g, i);
      cw_node c = cube_node(nm, g);
      cw_node3d_set_position(c, (t3_vec3){p.x + HEAP[i][0], 0.16f + CUBE_S * 0.5f + HEAP[i][1], p.z + HEAP[i][2]});
      cw_node3d_set_rotation(c, (t3_vec3){0, 0.7f * (float)i + (float)g, 0});
      set_visible(c, true);
    }
  }
  for (int i = 0; i < 3; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Plaque%d", i);
    V.plaques[i] = box(w, nm, (t3_vec3){0, 0.04f, 0}, (t3_vec3){1.9f, 0.08f, 0.62f}, i ? cw_rgba(0.46f, 0.47f, 0.5f, 1) : cw_rgba(0.76f, 0.56f, 0.22f, 1), 0.3f, 0.9f);
    cw_node3d_set_position(V.plaques[i], or_plaque_pos(i));
  }
  /* the cursor: a soft ring of warm light */
  V.ring = cw_node_new("MeshInstance3D", "Cursor");
  cw_node_add_child(w, V.ring);
  {
    t3_material *m = t3_mesh_standard_material_new(0xffffff);
    m->emissive = (t3_color){1, 0.85f, 0.5f};
    m->emissive_intensity = 2.2f;
    m->color = (t3_color){0, 0, 0};
    t3_mesh *rm = t3_mesh_new(t3_ring_geometry_new(0.92f, 1.0f, 48, 1), m);
    t3_release(m);
    cw_mesh3d_set_procedural(V.ring, rm);
    cw_node3d_set_rotation(V.ring, (t3_vec3){-PI / 2, 0, 0});
    t3_release(rm);
  }
  /* halos under the targets that can be chosen now: a soft rounded glow, one texture for all */
  {
    enum { HW = 64, HH = 64 };
    static uint8_t px[HW * HH * 4];
    for (int y = 0; y < HH; y++)
      for (int x = 0; x < HW; x++) {
        float dx = fmaxf(0, fabsf((float)x + 0.5f - HW * 0.5f) - HW * 0.36f), dy = fmaxf(0, fabsf((float)y + 0.5f - HH * 0.5f) - HH * 0.36f);
        /* a rim of light round the piece: brightest at its edge, fading outward, and only a faint wash inside */
        float d = sqrtf(dx * dx + dy * dy) / (HW * 0.14f), a = d >= 1 ? 0 : (1 - d) * (1 - d);
        float ix = HW * 0.36f - fabsf((float)x + 0.5f - HW * 0.5f), iy = HH * 0.36f - fabsf((float)y + 0.5f - HH * 0.5f);
        if (ix > 0 && iy > 0) { float e = fminf(ix, iy) / (HW * 0.06f); a = e >= 1 ? 0.12f : 0.12f + 0.88f * (1 - e) * (1 - e); }
        uint8_t *o = &px[(y * HW + x) * 4];
        o[0] = o[1] = o[2] = 255, o[3] = (uint8_t)lroundf(255 * a);
      }
    t3_texture *tx = t3_data_texture_new(HW, HH, px);
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->color = (t3_color){1.0f, 0.78f, 0.38f};
    t3_material_set_texture(m, T3_MAP, tx);
    m->transparent = true;
    m->depth_write = false;
    m->blending = T3_ADDITIVE_BLENDING;
    t3_release(tx);
    t3_geometry *hg = t3_plane_geometry_new(1, 1, 1, 1);
    for (int k = 0; k < TG_COUNT; k++) {
      t3_mesh *hm = t3_mesh_new(hg, m);
      hm->base.cast_shadow = hm->base.receive_shadow = false;
      char nm[16];
      snprintf(nm, sizeof nm, "Halo%d", k);
      V.halo[k] = cw_node_new("MeshInstance3D", nm);
      cw_node_add_child(w, V.halo[k]);
      if (!cw_mesh3d_set_procedural(V.halo[k], hm)) CW_FATAL("ochrerow: the halo mesh was refused");
      cw_node3d_set_rotation(V.halo[k], (t3_vec3){-PI / 2, 0, 0});
      set_visible(V.halo[k], false);
      t3_release(hm);
    }
    t3_release(hg);
    t3_release(m);
  }
  /* cubes and their ghosts */
  for (int i = 0; i < NCUBES; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Cube%d", i);
    V.cubes[i].good = i / CUBES_PER;
    V.cubes[i].holder = -1;
    V.cube_n[i] = cube_node(nm, i / CUBES_PER);
  }
  for (int g = 0; g < OR_GOODS; g++)
    for (int i = 0; i < NGHOST; i++) {
      char nm[20];
      snprintf(nm, sizeof nm, "Ghost%d_%d", g, i);
      V.ghost_n[g][i] = cube_node(nm, g);
      if (!bk_ghost_set(V.ghost_n[g][i], 0.6f)) CW_FATAL("ochrerow: a ghost cube has no mesh");
      set_visible(V.ghost_n[g][i], false);
    }
  for (int i = 0; i < NCOINS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Gold%d", i);
    V.gold_n[i] = coin_node(nm, true);
    snprintf(nm, sizeof nm, "Silver%d", i);
    V.silver_n[i] = coin_node(nm, false);
  }
  /* cards: every trade card and commission its own card; the decks a stack with a back on top */
  for (int c = 0; c < OR_CARDS; c++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Card%d", c);
    V.cards[c] = bk_card_new(w, nm, &(bk_card_desc){.width = OR_CARD_W, .height = OR_CARD_H, .thickness = 0.02f, .corner = 0.08f,
                                                    .front = trade_face(c), .back = FACE_BACK_TRADE, .face_px = 360});
    V.card_scale[c] = 1;
  }
  for (int k = 0; k < OR_COMMS; k++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Comm%d", k);
    V.comms[k] = bk_card_new(w, nm, &(bk_card_desc){.width = OR_CARD_W, .height = OR_CARD_H, .thickness = 0.02f, .corner = 0.08f,
                                                    .front = FACE_COMM + k, .back = FACE_BACK_COMM, .face_px = 360});
    V.comm_scale[k] = 1;
  }
  for (int d = 0; d < 2; d++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Deck%d", d);
    V.deck[d] = box(w, nm, (t3_vec3){0, 0, 0}, (t3_vec3){OR_CARD_W - 0.05f, 1, OR_CARD_H - 0.05f}, cw_rgba(0.85f, 0.8f, 0.7f, 1), 0.85f, 0);
    snprintf(nm, sizeof nm, "DeckTop%d", d);
    V.deck_top[d] = bk_card_new(w, nm, &(bk_card_desc){.width = OR_CARD_W, .height = OR_CARD_H, .thickness = 0.02f, .corner = 0.08f,
                                                       .front = d ? FACE_BACK_COMM : FACE_BACK_TRADE, .back = -1, .face_px = 360});
  }
  V.built = true;
}

/* ── syncing the table to the rules ───────────────────────────────────────────────────────────── */

static t3_vec3 lerp3(t3_vec3 a, t3_vec3 b, float k) { return (t3_vec3){a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k}; }
static float dist3(t3_vec3 a, t3_vec3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static const t3_quat FLAT = {0, 0, 0, 1};
static t3_quat face_down(void) { return t3_quat_from_axis_angle((t3_vec3){0, 0, 1}, PI); }

/* where a card lies now (pose and scale) */
static void card_home(const or_state *st, int c, bk_pose *pose, float *scale) {
  *scale = 1;
  int seat = st->owner[c], mover = V.flow == FLOW_PLAY && !or_game_over(&V.g) ? st->seat : -1;
  uint8_t list[OR_CARDS];
  switch (st->where[c]) {
  case OR_AT_ROW:
    for (int i = 0; i < OR_ROW; i++)
      if (st->row[i] == c) { *pose = (bk_pose){or_row_pos(i), FLAT}; pose->pos.y = 0.02f; return; }
    break;
  case OR_AT_HAND:
  case OR_AT_PLAYED: {
    bool played = st->where[c] == OR_AT_PLAYED;
    int n = or_cards_at(st, seat, st->where[c], list), i = 0;
    while (i < n && list[i] != c) i++;
    if (seat == mover) {
      *pose = (bk_pose){played ? or_played_pos(n, i) : or_hand_pos(n, i), FLAT};
      pose->pos.y += 0.03f + 0.002f * (float)i;
      if (!played && V.g.cursor_target == TG_HAND + i && !V.g.cpu[seat]) pose->pos.y += 0.12f, pose->pos.z -= 0.2f; /* lifted under the cursor */
      if (V.g.ui.card == c) pose->pos.y += 0.2f, pose->pos.z -= 0.35f;
    } else {
      *pose = (bk_pose){or_mat_card_pos(st->players, seat, played, n, i), FLAT};
      pose->pos.y += 0.03f;
      *scale = or_mini(st->players);
    }
    return;
  }
  case OR_AT_DECK: *pose = (bk_pose){or_row_pos(OR_ROW), face_down()}; pose->pos.y = 0.6f; return;
  default: break;
  }
  *pose = (bk_pose){(t3_vec3){-30, -5, 0}, FLAT}; /* not in this game */
}

static void comm_home(const or_state *st, int k, bk_pose *pose, float *scale) {
  *scale = 1;
  if (st->cwhere[k] == OR_COMM_ROW) {
    for (int i = 0; i < OR_CROW; i++)
      if (st->crow[i] == k) { *pose = (bk_pose){or_comm_pos(i), FLAT}; pose->pos.y = 0.02f; return; }
  }
  if (st->cwhere[k] == OR_COMM_CLAIMED) {
    int s = st->cowner[k];
    t3_vec3 m = or_mat_pos(st->players, s);
    float h = or_mat_h(st->players);
    float ck = or_mat_k(st->players); /* claimed commissions grow with the mat */
    *pose = (bk_pose){(t3_vec3){m.x + 2.55f - 0.55f * ck, 0.03f + 0.012f * (float)st->cseq[k], m.z - h * 0.5f + 0.5f * ck + 0.05f + OR_CARD_H * 0.5f * 0.5f * ck + 0.1f * (float)st->cseq[k]}, FLAT};
    *scale = 0.5f * ck;
    return;
  }
  *pose = (bk_pose){or_comm_pos(OR_CROW), face_down()};
  pose->pos.y = 0.6f;
}

/* where the n-th cube of a pigment sits in a chest compartment, or on a row card */
static t3_vec3 chest_spot(int players, int seat, int g, int i) {
  t3_vec3 c = or_good_pos(players, seat, g);
  /* six to a layer (two rows of three), the next layer piled on top, a little offset like a real heap. Fewer seats'
   * taller chests hold bigger cubes (or_mat_k), two to a row across the compartment and more rows down it */
  float k = or_mat_k(players), cs = CUBE_S * k;
  int cols = k > 1.05f ? 2 : 3, per = cols * 2, layer = i / per, j = i % per, row = j / cols, col = j % cols;
  float off = layer % 2 ? cs * 0.28f : 0;
  return (t3_vec3){c.x + ((float)col - (float)(cols - 1) * 0.5f) * (cs * 1.06f) + off, cs * 0.5f + 0.03f + (float)layer * cs * 0.98f,
                   c.z + ((float)row - 0.5f) * (cs * 1.08f) + off * 0.6f};
}
static t3_vec3 card_spot(int slot, int i) {
  t3_vec3 c = or_row_pos(slot);
  int row = i / 4, col = i % 4;
  return (t3_vec3){c.x + ((float)col - 1.5f) * (CUBE_S * 1.15f), CUBE_S * 0.5f + 0.045f, c.z + OR_CARD_H * 0.5f + 0.2f + (float)row * CUBE_S * 1.15f};
}

/* the cube assignment: each holder keeps the cubes it had as far as its counts allow; cubes it no longer needs are free
 * to fly to a holder that needs one of their pigment (the nearest), the rest go home to their bowl */
static void assign_cubes(const or_state *st) {
  /* the gate's control: cubes that never follow the rules (read each frame: a switch arrives from frame 2 on) */
  if (cw_test_env("OCHREROW_TEST_STALE_CHEST") && V.have_last) return;
  int want[H_CARD + OR_CARDS][OR_GOODS];
  memset(want, 0, sizeof want);
  t3_vec3 spot_of[H_CARD + OR_CARDS];
  (void)spot_of;
  for (int s = 0; s < st->players; s++)
    for (int g = 0; g < OR_GOODS; g++) want[H_CHEST + s][g] = st->s[s].goods[g];
  for (int j = 0; j < OR_ROW; j++)
    if (st->row[j] != OR_NONE)
      for (int g = 0; g < OR_GOODS; g++) want[H_CARD + st->row[j]][g] = st->row_goods[j][g];
  int have[H_CARD + OR_CARDS][OR_GOODS];
  memset(have, 0, sizeof have);
  /* keep */
  for (int i = 0; i < NCUBES; i++) {
    cube *c = &V.cubes[i];
    if (c->holder <= 0) continue;
    if (have[c->holder][c->good] < want[c->holder][c->good]) have[c->holder][c->good]++;
    else c->holder = 0; /* free */
  }
  /* fill: free cubes of the pigment nearest the place first, else new ones from the bowl */
  float stagger = 0;
  V.cube_short = 0;
  for (int h = H_CHEST; h < H_CARD + OR_CARDS; h++)
    for (int g = 0; g < OR_GOODS; g++)
      while (have[h][g] < want[h][g]) {
        t3_vec3 dest;
        if (h < H_CARD) dest = or_good_pos(st->players, h - H_CHEST, g);
        else {
          int slot = 0;
          for (int j = 0; j < OR_ROW; j++)
            if (st->row[j] == h - H_CARD) slot = j;
          dest = or_row_pos(slot);
        }
        int best = -1;
        float bd = 1e9f;
        for (int i = g * CUBES_PER; i < (g + 1) * CUBES_PER; i++) {
          cube *c = &V.cubes[i];
          if (c->holder != 0 || !c->shown) continue;
          float d = dist3(c->pos, dest);
          if (d < bd) bd = d, best = i;
        }
        if (best < 0)
          for (int i = g * CUBES_PER; i < (g + 1) * CUBES_PER; i++)
            if (V.cubes[i].holder < 0 || (V.cubes[i].holder == 0 && !V.cubes[i].shown)) { best = i; break; }
        if (best < 0) { V.cube_short++; break; }
        cube *c = &V.cubes[best];
        if (!c->shown) { /* out of the bowl */
          t3_vec3 b = or_bowl_pos(g);
          c->pos = (t3_vec3){b.x, 0.3f, b.z};
          c->shown = true;
        }
        c->holder = h;
        c->delay = stagger;
        stagger += 0.045f;
        have[h][g]++;
      }
  /* the free cubes that found no place: home to their bowl */
  for (int i = 0; i < NCUBES; i++)
    if (V.cubes[i].holder == 0 && V.cubes[i].shown) V.cubes[i].holder = -2, V.cubes[i].delay = 0;
}

/* each cube's resting place this frame (by its index among its holder's cubes of that pigment) */
static void cube_targets(const or_state *st) {
  int idx[H_CARD + OR_CARDS][OR_GOODS];
  memset(idx, 0, sizeof idx);
  for (int i = 0; i < NCUBES; i++) {
    cube *c = &V.cubes[i];
    t3_vec3 to;
    if (c->holder == -2) {
      t3_vec3 b = or_bowl_pos(c->good);
      to = (t3_vec3){b.x, 0.25f, b.z};
    } else if (c->holder >= H_CARD) {
      int slot = 0, k = idx[c->holder][c->good]++;
      for (int j = 0; j < OR_ROW; j++)
        if (st->row[j] == c->holder - H_CARD) slot = j;
      int before = 0;
      for (int g = 0; g < c->good; g++) before += st->row_goods[slot][g];
      to = card_spot(slot, before + k);
    } else if (c->holder >= H_CHEST) {
      int k = idx[c->holder][c->good]++;
      to = chest_spot(st->players, c->holder - H_CHEST, c->good, k);
    } else continue;
    if (dist3(to, c->to) > 0.01f || (!c->flying && dist3(to, c->pos) > 0.01f)) {
      if (!c->flying || dist3(to, c->to) > 0.3f) {
        c->from = c->pos;
        c->t = 0;
        float d = dist3(c->from, to);
        c->dur = 0.32f + 0.05f * fminf(d, 8.0f);
        c->spin = (float)((i * 37) % 7) - 3.0f;
        c->flying = true;
      }
      c->to = to;
    }
  }
}

static float land_quiet;
static void move_cubes(float dt) {
  int flying = 0, landed = 0;
  for (int i = 0; i < NCUBES; i++) {
    cube *c = &V.cubes[i];
    if (!c->shown) { set_visible(V.cube_n[i], false); continue; }
    float yaw = 0.35f * (float)((i * 13) % 5) - 0.7f;
    t3_vec3 p = c->pos;
    float tilt = 0;
    if (c->flying) {
      flying++;
      if (c->delay > 0) c->delay -= dt;
      else {
        bool was = c->t < 1;
        c->t += dt / c->dur;
        if (was && c->t >= 1 && c->holder != -2) landed++;
        float t = fminf(c->t, 1.4f);
        if (t < 1) {
          /* an arc with gravity: up and over, falling onto its place */
          float e = t;
          float d = dist3(c->from, c->to), hgt = 0.35f + 0.09f * fminf(d, 8.0f);
          p = lerp3(c->from, c->to, e * (2 - e) * 0.35f + e * 0.65f);
          p.y = c->from.y + (c->to.y - c->from.y) * e + 4 * hgt * e * (1 - e);
          tilt = c->spin * (1 - e) * 2.2f;
        } else {
          /* landed: one small bounce that settles */
          float b = (t - 1) / 0.4f;
          p = c->to;
          p.y += 0.07f * fabsf(sinf(b * PI * 2)) * (1 - b) * (1 - b);
          if (c->t >= 1.4f) {
            c->flying = false;
            p = c->to;
            if (c->holder == -2) { c->shown = false; c->holder = -1; }
          }
        }
      }
    } else p = c->to;
    c->pos = p;
    /* in a chest a cube is its mat's size (bigger with fewer seats); in a bowl or on a row card, the table's */
    static float cube_sc[NCUBES];
    float want = c->holder >= H_CHEST && c->holder < H_CARD ? or_mat_k(or_game_state(&V.g)->players) : 1;
    if (cube_sc[i] <= 0) cube_sc[i] = want;
    cube_sc[i] += (want - cube_sc[i]) * fminf(1, dt * 6);
    cw_node3d_set_scale(V.cube_n[i], (t3_vec3){cube_sc[i], cube_sc[i], cube_sc[i]});
    cw_node3d_set_position(V.cube_n[i], p);
    cw_node3d_set_rotation(V.cube_n[i], (t3_vec3){tilt * 0.6f, yaw + tilt, tilt * 0.4f});
    set_visible(V.cube_n[i], c->shown);
  }
  D.flying = flying;
  land_quiet -= dt;
  if (landed && land_quiet <= 0) { /* a clack, a little louder for a handful landing together, never a rattle */
    os_sound_play(OS_LAND, fminf(1, 0.55f + 0.15f * (float)landed), 0.92f + 0.04f * (float)(D.ticks % 5));
    land_quiet = 0.06f;
  }
}

static void coins_sync(const or_state *st, float dt) {
  float k = 1 - expf(-dt * 7);
  int gi = 0, si = 0;
  /* on the table: gold stacked above the first commission, silver above the second (or the first when the gold is gone) */
  for (int i = 0; i < st->gold; i++, gi++) {
    t3_vec3 p = or_coin_pos(0);
    V.gold[gi].holder = -1;
    V.gold[gi].pos = lerp3(V.gold[gi].pos, (t3_vec3){p.x - 0.2f + 0.04f * (float)(i % 2), 0.04f + 0.072f * (float)i, p.z}, k);
  }
  for (int i = 0; i < st->silver; i++, si++) {
    t3_vec3 p = or_coin_pos(st->gold ? 1 : 0);
    if (!st->gold) p.x += 0.42f;
    V.silver[si].holder = -1;
    V.silver[si].pos = lerp3(V.silver[si].pos, (t3_vec3){p.x + 0.2f, 0.04f + 0.072f * (float)i, p.z}, k);
  }
  for (int s = 0; s < st->players; s++) {
    t3_vec3 m = or_mat_pos(st->players, s);
    float h = or_mat_h(st->players);
    for (int i = 0; i < st->s[s].gold; i++, gi++)
      V.gold[gi].pos = lerp3(V.gold[gi].pos, (t3_vec3){m.x + 1.84f, 0.05f + 0.072f * (float)i, m.z + h * 0.5f - 0.32f}, k);
    for (int i = 0; i < st->s[s].silver; i++, si++)
      V.silver[si].pos = lerp3(V.silver[si].pos, (t3_vec3){m.x + 2.3f, 0.05f + 0.072f * (float)i, m.z + h * 0.5f - 0.32f}, k);
  }
  for (int i = 0; i < NCOINS; i++) {
    set_visible(V.gold_n[i], i < gi);
    set_visible(V.silver_n[i], i < si);
    cw_node3d_set_position(V.gold_n[i], V.gold[i].pos);
    cw_node3d_set_position(V.silver_n[i], V.silver[i].pos);
  }
}

static float ease_to(float v, float to, float rate, float dt) { return v + (to - v) * (1 - expf(-dt * rate)); }

static void sync(float dt) {
  const or_state *st = or_game_state(&V.g);
  /* mats: size and place for this many seats; the mover's trim swells */
  float h = or_mat_h(st->players);
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    bool on = s < st->players;
    set_visible(V.mats[s], on);
    set_visible(V.mat_trim[s], on);
    for (int g = 0; g < OR_GOODS; g++) set_visible(V.comp[s][g], on);
    if (!on) continue;
    t3_vec3 m = or_mat_pos(st->players, s);
    cw_node3d_set_position(V.mats[s], (t3_vec3){m.x, 0.002f, m.z});
    cw_node3d_set_scale(V.mats[s], (t3_vec3){1, 1, h});
    cw_node3d_set_position(V.mat_trim[s], (t3_vec3){m.x, -0.006f, m.z});
    cw_node3d_set_scale(V.mat_trim[s], (t3_vec3){1, 1, h + 0.14f});
    bool turn = s == st->seat && !or_game_over(&V.g) && V.flow == FLOW_PLAY;
    V.trim_k[s] = ease_to(V.trim_k[s], turn ? 1 : 0, 5, dt);
    cw_color c = bk_seat_color(s);
    float e = 0.15f + 0.85f * V.trim_k[s];
    cw_node_set(V.mat_trim[s], "emissive", cw_val_color(c.r * 0.6f * e, c.g * 0.6f * e, c.b * 0.6f * e, 1));
    float ch = h - 0.5f * or_mat_k(st->players) - 0.1f; /* below the name strip */
    for (int g = 0; g < OR_GOODS; g++) {
      t3_vec3 p = or_good_pos(st->players, s, g);
      cw_node3d_set_position(V.comp[s][g], (t3_vec3){p.x, 0.012f, p.z});
      cw_node3d_set_scale(V.comp[s][g], (t3_vec3){1, 1, ch * 0.5f - 0.06f});
      cw_color pc = pig(g, 0.28f);
      cw_node_set(V.comp[s][g], "color", cw_val_color(pc.r, pc.g, pc.b, 1));
    }
  }
  /* cards ease toward their homes, lifting as they travel */
  for (int c = 0; c < OR_CARDS; c++) {
    bk_pose to;
    float sc;
    card_home(st, c, &to, &sc);
    float d = dist3(V.card_pose[c].pos, to.pos);
    if (d > 0.4f) to.pos.y += fminf(0.5f, d * 0.12f);
    V.card_pose[c] = bk_pose_approach(V.card_pose[c], to, 10.0f, dt);
    V.card_scale[c] = ease_to(V.card_scale[c], sc, 10, dt);
    cw_node3d_set_position(V.cards[c], V.card_pose[c].pos);
    cw_node3d_set_quaternion(V.cards[c], V.card_pose[c].rot);
    cw_node3d_set_scale(V.cards[c], (t3_vec3){V.card_scale[c], 1, V.card_scale[c]});
    set_visible(V.cards[c], st->where[c] != OR_AT_DECK && st->where[c] != OR_AT_OUT);
  }
  for (int k = 0; k < OR_COMMS; k++) {
    bk_pose to;
    float sc;
    comm_home(st, k, &to, &sc);
    float d = dist3(V.comm_pose[k].pos, to.pos);
    if (d > 0.4f) to.pos.y += fminf(0.6f, d * 0.12f);
    V.comm_pose[k] = bk_pose_approach(V.comm_pose[k], to, 7.0f, dt);
    V.comm_scale[k] = ease_to(V.comm_scale[k], sc, 7, dt);
    cw_node3d_set_position(V.comms[k], V.comm_pose[k].pos);
    cw_node3d_set_quaternion(V.comms[k], V.comm_pose[k].rot);
    cw_node3d_set_scale(V.comms[k], (t3_vec3){V.comm_scale[k], 1, V.comm_scale[k]});
    set_visible(V.comms[k], st->cwhere[k] != OR_COMM_DECK);
  }
  for (int d = 0; d < 2; d++) {
    int n = d ? st->cdeck_n : st->tdeck_n;
    t3_vec3 p = d ? or_comm_pos(OR_CROW) : or_row_pos(OR_ROW);
    float th = 0.012f * (float)n;
    set_visible(V.deck[d], n > 0);
    set_visible(V.deck_top[d], n > 0);
    cw_node3d_set_position(V.deck[d], (t3_vec3){p.x, th * 0.5f, p.z});
    cw_node3d_set_scale(V.deck[d], (t3_vec3){1, fmaxf(th, 0.001f), 1});
    cw_node3d_set_position(V.deck_top[d], (t3_vec3){p.x, th + 0.012f, p.z});
  }
  /* cubes: re-assigned when the rules or the staged choice change */
  assign_cubes(st);
  cube_targets(st);
  move_cubes(dt);
  coins_sync(st, dt);
  /* the ghost: what accepting would leave in the mover's chest (cubes that would arrive, see-through) */
  int shown[OR_GOODS] = {0};
  /* OCHREROW_TEST_SHOW_ALL (the program survey, on the self-playing cart): ghosts and halos on whoever moves */
  int show_all = cw_test_env("OCHREROW_TEST_SHOW_ALL") ? 1 : 0;
  bool person = V.flow == FLOW_PLAY && !or_game_over(&V.g) && (!V.g.cpu[st->seat] || show_all);
  bk_move pv = person ? or_game_preview(&V.g) : BK_MOVE_NONE;
  D.preview = pv != BK_MOVE_NONE;
  uint8_t now[OR_GOODS], after[OR_GOODS];
  or_game_staged_goods(&V.g, now);
  memcpy(after, now, OR_GOODS);
  if (pv != BK_MOVE_NONE && or_kind_of(pv) != OR_MV_TAKE) {
    or_state c = *st;
    or_apply(&c, pv, NULL);
    memcpy(after, c.s[st->seat].goods, OR_GOODS);
  } else if (pv != BK_MOVE_NONE) {
    int slot = bk_move_field(pv, 1);
    for (int g = 0; g < OR_GOODS; g++) after[g] = (uint8_t)(after[g] + st->row_goods[slot][g]);
    if (V.g.ui.mode == UI_PAY) memcpy(now, st->s[st->seat].goods, OR_GOODS);
  }
  if (person && V.g.ui.mode == UI_REFINE) memcpy(now, st->s[st->seat].goods, OR_GOODS);
  D.ghost_shown = 0;
  for (int g = 0; g < OR_GOODS; g++)
    for (int i = 0; i < NGHOST; i++) {
      int k = now[g] + i;
      bool on = person && (k < after[g] || (show_all && i == 0)) && st->phase != OR_PH_DROP && !bk_hud_hidden();
      if (on) {
        t3_vec3 p = chest_spot(st->players, st->seat, g, k);
        p.y += 0.06f + 0.03f * sinf(V.t * 2.4f);
        cw_node3d_set_position(V.ghost_n[g][i], p);
        cw_node3d_set_rotation(V.ghost_n[g][i], (t3_vec3){0, 0.2f, 0});
        float gk = or_mat_k(st->players);
        cw_node3d_set_scale(V.ghost_n[g][i], (t3_vec3){gk, gk, gk});
        D.ghost_shown++;
      }
      set_visible(V.ghost_n[g][i], on);
      shown[g] += on;
    }
  /* cubes the staged choice would spend lift a little (a refine's raised cubes, a take's payment, a commission's cost) */
  if (person) {
    uint8_t spend[OR_GOODS] = {0};
    const uint8_t *have = st->s[st->seat].goods;
    for (int g = 0; g < OR_GOODS; g++) {
      int left = after[g] < now[g] ? after[g] : now[g];
      if (V.g.ui.mode == UI_PAY) left = now[g] - 0;
      spend[g] = (uint8_t)(have[g] > left ? have[g] - left : 0);
      if (V.g.ui.mode == UI_PAY || V.g.ui.mode == UI_REFINE) {
        uint8_t staged[OR_GOODS];
        or_game_staged_goods(&V.g, staged);
        spend[g] = (uint8_t)(have[g] > staged[g] ? have[g] - staged[g] : 0);
      }
    }
    int idx[OR_GOODS] = {0};
    for (int i = 0; i < NCUBES; i++) {
      cube *c = &V.cubes[i];
      if (c->holder != H_CHEST + st->seat || c->flying) continue;
      int k = idx[c->good]++;
      if (k >= have[c->good] - spend[c->good]) {
        t3_vec3 p = c->to;
        p.y += 0.16f + 0.03f * sinf(V.t * 3 + (float)i);
        cw_node3d_set_position(V.cube_n[i], p);
      }
    }
  }
  /* halos under every target the person to move may choose, the cursor ring on the one chosen */
  for (int t = 0; t < TG_COUNT; t++) {
    bool lit = person && or_target_active(&V.g, t) && t < TG_OK && !bk_hud_hidden();
    V.halo_k[t] = ease_to(V.halo_k[t], lit ? 1 : 0, 6, dt);
    bool on = V.halo_k[t] > 0.02f;
    set_visible(V.halo[t], on);
    if (!on) continue;
    t3_vec3 p = or_target_pos(&V.g, t);
    float sx = 0.9f, sz = 0.9f;
    if (t < TG_GOOD) sx = OR_CARD_W * 1.32f, sz = OR_CARD_H * 1.2f;
    else if (t < TG_REST) sx = 1.0f, sz = 1.0f;
    else sx = 1.4f, sz = 2.2f;
    if (t >= TG_HAND && t < TG_GOOD) p.z -= 0.2f;
    cw_node3d_set_position(V.halo[t], (t3_vec3){p.x, t >= TG_HAND && t < TG_GOOD ? 0.03f : t >= TG_GOOD && t < TG_REST ? 0.04f : t == TG_REST ? 0.05f : 0.012f, p.z});
    cw_node3d_set_scale(V.halo[t], (t3_vec3){sx, sz, 1});
    cw_node_set(V.halo[t], "opacity", cw_val_float(0.5f * V.halo_k[t]));
  }
  for (int i = 0; i < 3; i++) {
    bool on = V.flow == FLOW_PLAY && or_target_active(&V.g, TG_OK + i);
    V.plaque_k[i] = ease_to(V.plaque_k[i], on ? 1 : 0, 8, dt);
    t3_vec3 p = or_plaque_pos(i);
    cw_node3d_set_position(V.plaques[i], (t3_vec3){p.x, 0.04f - 0.2f * (1 - V.plaque_k[i]), p.z});
    set_visible(V.plaques[i], V.plaque_k[i] > 0.02f);
  }
  int tgt = V.g.cursor_target;
  bool ring = V.flow == FLOW_PLAY && !or_game_over(&V.g) && tgt >= 0 && !bk_hud_hidden(); /* the art frames: the table alone */
  set_visible(V.ring, ring);
  if (ring) {
    t3_vec3 p = or_target_pos(&V.g, tgt);
    V.ring_pos = dist3(V.ring_pos, p) > 6 ? p : lerp3(V.ring_pos, p, 1 - expf(-dt * 14));
    float s = tgt < TG_GOOD ? 1.05f : tgt < TG_REST ? 0.55f : tgt == TG_REST ? 0.95f : 1.05f;
    cw_node3d_set_position(V.ring, (t3_vec3){V.ring_pos.x, 0.03f, V.ring_pos.z});
    cw_node3d_set_scale(V.ring, (t3_vec3){s, s, s});
    cw_color c = bk_seat_color(st->seat);
    cw_node_set(V.ring, "color", cw_val_color(c.r, c.g, c.b, 1));
  }
}

/* ── the sounds: what changed since the last frame (sound.c makes them) ───────────────────────── */

static void listen(const or_state *st, float dt) {
  static struct { uint64_t match_no; int cursor, mode, picks, seat, over, decisions; bool have; } H;
  os_sound_update(dt);
  int picks = V.g.ui.nsteps + V.g.ui.npay + V.g.ui.times;
  bool fresh = !H.have || H.match_no != V.match_no;
  if (!fresh && V.flow == FLOW_PLAY) {
    bool person = !V.g.cpu[st->seat] && !or_game_over(&V.g);
    if (V.g.cursor_target != H.cursor && V.g.cursor_target >= 0 && H.seat == st->seat) os_sound_play(OS_MOVE, person ? 0.8f : 0.45f, 1);
    if ((int)V.g.ui.mode != H.mode || picks != H.picks) os_sound_play(picks < H.picks || ((int)V.g.ui.mode == UI_BROWSE && H.mode != UI_BROWSE && D.decisions == H.decisions) ? OS_BACK : OS_PICK, 0.8f, 1);
    if (D.decisions > H.decisions) os_sound_play(OS_CONFIRM, 0.75f, 1);
    for (int c = 0; c < OR_CARDS; c++) /* a card taken, played or dealt: a slide (one a frame) */
      if (st->where[c] != V.last.where[c]) { os_sound_later(OS_CARD, 0.8f, 1, 0.08f); break; }
    int coins = 0, was = 0, comms = 0, comms_was = 0;
    for (int s = 0; s < st->players; s++) {
      coins += st->s[s].gold + st->s[s].silver, was += V.last.s[s].gold + V.last.s[s].silver;
      comms += st->s[s].ncomm, comms_was += V.last.s[s].ncomm;
    }
    if (comms > comms_was) os_sound_later(OS_SCORE, 0.8f, 1, 0.25f);
    if (coins > was) os_sound_later(OS_COIN, 0.8f, 1, 0.45f);
    if (st->seat != H.seat && !or_game_over(&V.g) && person) os_sound_later(OS_TURN, 0.7f, 1, 0.3f);
    if (or_game_over(&V.g) && !H.over) os_sound_later(OS_END, 0.85f, 1, 0.4f);
  }
  H.match_no = V.match_no, H.cursor = V.g.cursor_target, H.mode = (int)V.g.ui.mode, H.picks = picks, H.seat = st->seat;
  H.over = or_game_over(&V.g), H.decisions = D.decisions, H.have = true;
  D.snd_kinds = os_sound_kinds();
}

/* ── the HUD ──────────────────────────────────────────────────────────────────────────────────── */

static cw_vec2 screen_of(t3_vec3 p) {
  float depth;
  return cw_camera3d_world_to_screen(V.cam, cw_rect_make(0, 0, V.canvas.x, V.canvas.y), p, &depth);
}

static const char *seat_name(int s) {
  static char b[BK_MAX_SEATS][40];
  static const char *const NAMES[BK_MAX_SEATS] = {"Amber", "Indigo", "Verdant", "Saffron"};
  if (V.seats[s].kind == BK_SEAT_CPU) snprintf(b[s], sizeof b[s], "%s (CPU %s)", NAMES[s], cw_shell_cpu_level_label((cw_shell_cpu_level)V.seats[s].level));
  else snprintf(b[s], sizeof b[s], "%s", NAMES[s]);
  return b[s];
}

static void panel(cw_rect r, float a) {
  cw_r2d_round_rect(r, fminf(r.h * 0.18f, 14), 8, cw_rgba(0.08f, 0.05f, 0.03f, 0.86f * a));
  cw_r2d_round_rect_lines(r, fminf(r.h * 0.18f, 14), 2, 8, cw_rgba(0.82f, 0.62f, 0.3f, 0.8f * a));
}

static float goods_inline(const uint8_t *n, float x, float y, float s, float u) {
  for (int g = 0; g < OR_GOODS; g++)
    for (int i = 0; i < n[g]; i++) {
      cube_icon(cw_v2(x + s * 0.5f, y), s, g, 1);
      x += s * 1.08f;
    }
  return x + 4 * u;
}

/* the seat-area check (tests/seat-shots.mjs): the share of the screen the mats cover, and the scale of their words */
static float seat_cover, seat_scale;
static void hud_mats(const or_state *st, float u) {
  static bool registered;
  if (!registered) cw_debug_f32("bk.seat_cover", &seat_cover), cw_debug_f32("bk.seat_scale", &seat_scale), registered = true;
  seat_cover = 0, seat_scale = or_mat_k(st->players);
  for (int s = 0; s < st->players; s++) {
    t3_vec3 m = or_mat_pos(st->players, s);
    float hx = OR_MAT_W * 0.5f, hz = or_mat_h(st->players) * 0.5f;
    cw_vec2 q[4] = { screen_of((t3_vec3){m.x - hx, 0, m.z - hz}), screen_of((t3_vec3){m.x + hx, 0, m.z - hz}), screen_of((t3_vec3){m.x + hx, 0, m.z + hz}), screen_of((t3_vec3){m.x - hx, 0, m.z + hz}) };
    float a2 = 0;
    for (int i = 0; i < 4; i++) a2 += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
    seat_cover += fabsf(a2) * 0.5f / (V.canvas.x * V.canvas.y);
  }
  float u0 = u;
  u = u0 * or_mat_k(st->players); /* fewer seats, taller mats: bigger words on them */
  for (int s = 0; s < st->players; s++) {
    t3_vec3 m = or_mat_pos(st->players, s);
    float h = or_mat_h(st->players);
    cw_vec2 tl = screen_of((t3_vec3){m.x - OR_MAT_W * 0.5f + 0.08f, 0, m.z - h * 0.5f + 0.06f});
    cw_vec2 tr = screen_of((t3_vec3){m.x + OR_MAT_W * 0.5f - 0.08f, 0, m.z - h * 0.5f + 0.06f});
    bool turn = s == st->seat && !or_game_over(&V.g);
    cw_r2d_round_rect(cw_rect_make(tl.x, tl.y, tr.x - tl.x, 34 * u), 6 * u, 6, cw_rgba(0.06f, 0.035f, 0.02f, turn ? 0.92f : 0.7f));
    cw_r2d_rect(cw_rect_make(tl.x, tl.y, 7 * u, 34 * u), bk_seat_color(s));
    char b[48];
    snprintf(b, sizeof b, "%d", bk_counter_value(&V.score[s]));
    text_c(V.sans, b, tr.x - 10 * u, tl.y + 2 * u, 28 * u, cw_rgba(1, 0.86f, 0.5f, 1), CW_ALIGN_RIGHT);
    snprintf(b, sizeof b, "%d/%d", st->s[s].ncomm, st->goal);
    cw_text_metrics sm = cw_font_measure(V.sans, "000", &(cw_text_style){.size = 28 * u});
    cw_text_metrics cm = text_c(V.sans, b, tr.x - 22 * u - sm.width, tl.y + 6 * u, 22 * u, cw_rgba(0.85f, 0.78f, 0.66f, 1), CW_ALIGN_RIGHT);
    /* the name as big as the strip's words, held short of the commission count */
    float nsz = 23 * u, room = tr.x - 22 * u - sm.width - cm.width - 10 * u - (tl.x + 14 * u);
    float nw = cw_font_measure(V.sans, seat_name(s), &(cw_text_style){.size = nsz}).width;
    if (nw > room && room > 0) nsz *= room / nw;
    text_c(V.sans, seat_name(s), tl.x + 14 * u, tl.y + 5 * u + (23 * u - nsz) * 0.5f, nsz, turn ? cw_rgba(1, 0.95f, 0.82f, 1) : cw_rgba(0.86f, 0.8f, 0.7f, 1), CW_ALIGN_LEFT);
    /* each compartment's count, big, when it holds any */
    for (int g = 0; g < OR_GOODS; g++) {
      int n = st->s[s].goods[g];
      if (!n) continue;
      t3_vec3 p = or_good_pos(st->players, s, g);
      cw_vec2 q = screen_of((t3_vec3){p.x + 0.36f, 0, p.z - (h - 0.5f * or_mat_k(st->players) - 0.1f) * 0.25f + 0.12f});
      snprintf(b, sizeof b, "%d", n);
      cw_text_style ts = {.size = 22 * u, .color = cw_rgba(1, 0.96f, 0.88f, 1), .outline_width = 3 * u, .outline_color = cw_rgba(0, 0, 0, 0.85f), .own_backdrop = true};
      cw_text_metrics tm = cw_font_measure(V.sans, b, &ts);
      cw_r2d_text(V.sans, b, cw_v2(q.x - tm.width, q.y), &ts);
    }
  }
}

static void move_words(const or_state *st, bk_move m, char *b, size_t cap) {
  or_label(st, m, b, cap, NULL);
  if (b[0] >= 'a' && b[0] <= 'z') b[0] = (char)(b[0] - 'a' + 'A');
}

/* the focus panel: everything about the card or place under the cursor, in words */
static void hud_focus(const or_state *st, float u, cw_vec2 cs) {
  int t = V.g.cursor_target;
  int card = -1, comm = -1, slot = -1;
  if (V.g.ui.mode == UI_REFINE || V.g.ui.mode == UI_SWAP) card = V.g.ui.card;
  else if (V.g.ui.mode == UI_PAY) card = st->row[V.g.ui.slot], slot = V.g.ui.slot;
  else if (t >= TG_HAND && t < TG_GOOD) card = or_hand_card(&V.g, t);
  else if (t >= TG_ROW && t < TG_HAND) card = st->row[t - TG_ROW], slot = t - TG_ROW;
  else if (t >= TG_COMM && t < TG_ROW) comm = st->crow[t - TG_COMM];
  char l1[160] = "", l2[160] = "";
  const uint8_t *icons = NULL, *icons2 = NULL;
  const char *arrow = NULL;
  const or_seat *me = &st->s[st->seat];
  if (card >= 0 && card != OR_NONE) {
    const or_trade *tr = or_trade_of(card);
    if (tr->kind == OR_GATHER) { snprintf(l1, sizeof l1, "Gather: add these pigments to your chest"); icons = tr->out; }
    else if (tr->kind == OR_REFINE) snprintf(l1, sizeof l1, "Refine: raise up to %d cubes one grade each (a cube may rise twice)", tr->steps);
    else { snprintf(l1, sizeof l1, "Swap, once or as often as you can pay:"); icons = tr->in, icons2 = tr->out, arrow = "for"; }
    if (slot == 1) snprintf(l2, sizeof l2, "Take it: leave one cube on the card before it");
    else if (slot > 1) snprintf(l2, sizeof l2, "Take it: leave one cube on each of the %d cards before it", slot);
    else if (slot == 0) snprintf(l2, sizeof l2, "The first card is free to take");
    if (slot >= 0) {
      const uint8_t *on = st->row_goods[slot];
      if (on[0] + on[1] + on[2] + on[3]) {
        size_t n = strlen(l2);
        snprintf(l2 + n, sizeof l2 - n, "%sthe cubes on it come too", n ? "; " : "");
      }
    }
  } else if (comm >= 0 && comm != OR_NONE) {
    const or_comm *c = or_comm_of(comm);
    int coin = or_coin_at(st, t - TG_COMM);
    snprintf(l1, sizeof l1, "Commission: %d points%s. Pay:", c->points, coin == 2 ? " and a gold coin (3)" : coin == 1 ? " and a silver coin (1)" : "");
    icons = c->cost;
    if (!or_can_pay(me, c->cost, 1)) {
      uint8_t miss[OR_GOODS];
      for (int g = 0; g < OR_GOODS; g++) miss[g] = (uint8_t)(c->cost[g] > me->goods[g] ? c->cost[g] - me->goods[g] : 0);
      snprintf(l2, sizeof l2, "You still need:");
      icons2 = miss;
    }
  } else if (t == TG_REST) {
    uint8_t list[OR_CARDS];
    int n = or_cards_at(st, st->seat, OR_AT_PLAYED, list);
    snprintf(l1, sizeof l1, "Rest: take your %d played card%s back into your hand", n, n == 1 ? "" : "s");
  } else if (st->phase == OR_PH_DROP)
    snprintf(l1, sizeof l1, "Your chest holds %d cubes: put back %d to keep ten", or_chest(me), or_chest(me) - OR_CHEST);
  else if (V.g.ui.mode == UI_BROWSE && t >= TG_GOOD && t < TG_REST) snprintf(l1, sizeof l1, "Your %s", PIGMENT[t - TG_GOOD]);
  if (!l1[0]) return;
  float s = 30 * u;
  cw_text_style ts = {.size = 24 * u, .own_backdrop = true};
  float w1 = cw_font_measure(V.sans, l1, &ts).width, w2 = l2[0] ? cw_font_measure(V.sans, l2, &ts).width : 0;
  float iw = 0;
  if (icons) iw += (float)(icons[0] + icons[1] + icons[2] + icons[3]) * s * 1.08f + 20 * u;
  if (arrow) iw += 50 * u;
  if (icons2 && arrow) iw += (float)(icons2[0] + icons2[1] + icons2[2] + icons2[3]) * s * 1.08f;
  float iw2 = icons2 && !arrow ? (float)(icons2[0] + icons2[1] + icons2[2] + icons2[3]) * s * 1.08f + 16 * u : 0;
  float w = fmaxf(w1 + iw, w2 + iw2) + 48 * u, hgt = l2[0] ? 92 * u : 54 * u;
  cw_rect r = cw_rect_make(cs.x * 0.5f - w * 0.5f - 110 * u, 10 * u, w, hgt);
  panel(r, 1);
  cw_color ink = cw_rgba(1, 0.94f, 0.82f, 1);
  float x = r.x + 24 * u, y = r.y + 12 * u;
  cw_r2d_text(V.sans, l1, cw_v2(x, y), &(cw_text_style){.size = 24 * u, .color = ink, .own_backdrop = true});
  x += w1 + 16 * u;
  if (icons) x = goods_inline(icons, x, y + 15 * u, s, u);
  if (arrow) {
    cw_r2d_text(V.sans, arrow, cw_v2(x + 4 * u, y), &(cw_text_style){.size = 24 * u, .color = ink, .own_backdrop = true});
    x += 44 * u;
    if (icons2) goods_inline(icons2, x, y + 15 * u, s, u);
  }
  if (l2[0]) {
    float x2 = r.x + 24 * u, y2 = y + 38 * u;
    cw_r2d_text(V.sans, l2, cw_v2(x2, y2), &(cw_text_style){.size = 24 * u, .color = cw_rgba(0.95f, 0.82f, 0.62f, 1), .own_backdrop = true});
    if (icons2 && !arrow) goods_inline(icons2, x2 + w2 + 14 * u, y2 + 15 * u, s, u);
  }
}

static void hud_prompt(const or_state *st, float u, cw_vec2 cs) {
  const char *line = NULL;
  int seat = st->seat;
  char b[200];
  if (V.g.cpu[seat]) {
    bk_move m = or_game_cpu_intent(&V.g);
    if (m != BK_MOVE_NONE) {
      char w[120];
      move_words(st, m, w, sizeof w);
      snprintf(b, sizeof b, "%s: %s", seat_name(seat), w);
    } else snprintf(b, sizeof b, "%s is thinking", seat_name(seat));
    line = b;
  } else if (st->phase == OR_PH_DROP) {
    snprintf(b, sizeof b, "More than ten cubes: {ui_accept} put back a cube from your chest (%d to go)%s", or_chest(&st->s[seat]) - OR_CHEST,
             bk_match_can_undo(V.g.match) ? "  {ui_back} take one back" : "");
    line = b;
  } else
    switch (V.g.ui.mode) {
    case UI_BROWSE: line = "{ui_left|ui_right} move   {ui_accept} play a card, take a trade card, claim a commission or rest   {hands} every hand"; break;
    case UI_REFINE: {
      int left = or_trade_of(V.g.ui.card)->steps - V.g.ui.nsteps;
      if (V.g.ui.nsteps == 0) snprintf(b, sizeof b, "{ui_accept} pick a cube in your chest to raise one grade (%d to go)   {ui_back} back", left);
      else if (left > 0) snprintf(b, sizeof b, "{ui_accept} raise another (%d to go), or Refine to finish   {ui_back} undo a step", left);
      else snprintf(b, sizeof b, "{ui_accept} on Refine to finish   {ui_back} undo a step");
      line = b;
      break;
    }
    case UI_SWAP: line = "{ui_accept} on Swap to finish; Once more or Once fewer sets how many times   {ui_back} back"; break;
    case UI_PAY:
      if (V.g.ui.npay < V.g.ui.slot) snprintf(b, sizeof b, "{ui_accept} pick a cube to leave on card %d of the row   {ui_back} back", V.g.ui.npay + 1);
      else snprintf(b, sizeof b, "{ui_accept} on Take card to finish   {ui_back} back");
      line = b;
      break;
    }
  float y = cs.y - 50 * u;
  cw_vec2 sz = cw_prompt_text_size(V.sans, line, seat, 24 * u);
  panel(cw_rect_make(cs.x * 0.5f - sz.x * 0.5f - 20 * u, y - 10 * u, sz.x + 40 * u, sz.y + 20 * u), 1);
  cw_prompt_text(V.sans, line, V.g.cpu[seat] ? -1 : seat, cw_v2(cs.x * 0.5f, y), 24 * u, cw_rgba(1, 0.95f, 0.85f, 1), CW_ALIGN_CENTER);
  /* plaque words */
  for (int i = 0; i < 3; i++) {
    if (V.plaque_k[i] < 0.3f) continue;
    const char *w = or_plaque_label(&V.g, i);
    if (!*w) continue;
    cw_vec2 p = screen_of(or_plaque_pos(i));
    cw_text_style ts = {.size = 28 * u, .color = i ? cw_rgba(0.08f, 0.08f, 0.1f, V.plaque_k[i]) : cw_rgba(0.12f, 0.07f, 0.02f, V.plaque_k[i]), .own_backdrop = true, .fixed_size = true};
    cw_text_metrics mt = cw_font_measure(V.serif, w, &ts);
    cw_r2d_text(V.serif, w, cw_v2(p.x - mt.width * 0.5f, p.y - mt.height * 0.5f), &ts);
  }
  /* the move in words over the mover's rail, before it is made */
  bk_move pv = V.g.cpu[seat] ? BK_MOVE_NONE : or_game_preview(&V.g);
  if (pv != BK_MOVE_NONE) {
    char w[120];
    move_words(st, pv, w, sizeof w);
    cw_vec2 p = screen_of((t3_vec3){-2.4f, 0, 2.55f});
    cw_text_style ts = {.size = 24 * u, .own_backdrop = true};
    cw_text_metrics mt = cw_font_measure(V.sans, w, &ts);
    panel(cw_rect_make(p.x - mt.width * 0.5f - 12 * u, p.y - 18 * u, mt.width + 24 * u, 36 * u), 0.9f);
    text_c(V.sans, w, p.x, p.y - 14 * u, 24 * u, cw_rgba(0.78f, 0.95f, 1, 1), CW_ALIGN_CENTER);
  }
  /* the cubes picked to leave on the row, shown on the cards they would go to */
  if (V.g.ui.mode == UI_PAY)
    for (int i = 0; i < V.g.ui.npay; i++) {
      cw_vec2 p = screen_of((t3_vec3){or_row_pos(i).x, 0.1f, or_row_pos(i).z - 0.2f});
      cube_icon(p, 34 * u, V.g.ui.pay[i], 0.92f);
    }
}

static void hud_labels(float u) {
  cw_color ink = cw_rgba(0.88f, 0.76f, 0.56f, 0.92f);
  cw_vec2 p = screen_of((t3_vec3){-7.62f, 0, -2.4f});
  text_c(V.serif, "Commissions", p.x, p.y, 24 * u, ink, CW_ALIGN_LEFT);
  p = screen_of((t3_vec3){-7.62f, 0, 0.25f});
  text_c(V.serif, "Trade cards", p.x, p.y, 24 * u, ink, CW_ALIGN_LEFT);
  p = screen_of((t3_vec3){2.97f, 0, 2.45f});
  text_c(V.serif, "Played", p.x, p.y, 24 * u, cw_rgba(0.85f, 0.72f, 0.55f, 0.9f), CW_ALIGN_CENTER);
  p = screen_of((t3_vec3){-7.62f, 0, 2.45f});
  text_c(V.serif, "Hand", p.x, p.y, 24 * u, cw_rgba(0.85f, 0.72f, 0.55f, 0.9f), CW_ALIGN_LEFT);
}

static void hud_howto(float u, cw_vec2 cs, bool page) {
  float w = 1080 * u, h = 700 * u, x = (cs.x - w) * 0.5f, y = (cs.y - h) * 0.5f;
  if (!page) cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.01f, 0.01f, 0.02f, 0.55f));
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), 18 * u, 8, cw_rgba(0.94f, 0.89f, 0.79f, 1));
  cw_r2d_round_rect_lines(cw_rect_make(x + 10 * u, y + 10 * u, w - 20 * u, h - 20 * u), 12 * u, 2.5f * u, 8, cw_rgba(0.55f, 0.36f, 0.14f, 1));
  cw_color ink = cw_rgba(0.15f, 0.1f, 0.06f, 1);
  text_c(V.serif, "How to play Ochre Row", cs.x * 0.5f, y + 26 * u, 44 * u, ink, CW_ALIGN_CENTER);
  for (int g = 0; g < OR_GOODS; g++) {
    float cx = cs.x * 0.5f - 330 * u + 220 * (float)g * u;
    cube_icon(cw_v2(cx, y + 108 * u), 36 * u, g, 1);
    text_c(V.sans, PIGMENT_CAP[g], cx + 26 * u, y + 94 * u, 24 * u, ink, CW_ALIGN_LEFT);
  }
  static const char *lines[] = {
      "Pigments rise in grade: ochre, cinnabar, malachite, lapis. Each cube shows its grade in pips.",
      "On your turn do one thing:",
      "  -  Play a card from your hand: Gather adds pigments, Refine raises cubes a grade, Swap trades some for others.",
      "  -  Take a trade card from the row. The first is free; further along, leave a cube on each card before it.",
      "  -  Rest: your played cards come back to your hand.",
      "  -  Claim a commission by paying its cubes. The first two carry gold and silver coins.",
      "Keep ten cubes at most. When someone claims their sixth commission (fifth with four players) the round is played out, and the most points wins: commissions, coins, and a point for each cube that is not ochre.",
      "Every hand is open: the cards of each trader lie on their mat, and the button below shows them all at reading size.",
      NULL};
  float ly = y + 150 * u;
  for (int i = 0; lines[i]; i++) {
    cw_text_style st = {.size = 23 * u, .color = ink, .wrap_width = w - 110 * u, .own_backdrop = true};
    cw_text_metrics m = cw_r2d_text(V.sans, lines[i], cw_v2(x + 55 * u, ly), &st);
    ly += m.height + 11 * u;
  }
  cw_prompt_text(V.sans, "{ui_left|ui_right} move over the table   {ui_accept} choose   {ui_back} step back   {hands} every hand", -1,
                 cw_v2(cs.x * 0.5f, y + h - 100 * u), 24 * u, ink, CW_ALIGN_CENTER);
  if (!page) cw_prompt_text(V.sans, "{ui_accept} start", -1, cw_v2(cs.x * 0.5f, y + h - 54 * u), 28 * u, cw_rgba(0.5f, 0.27f, 0.08f, 1), CW_ALIGN_CENTER);
}

static void hud_results(const or_state *st, float u, cw_vec2 cs) {
  float w = 860 * u, h = (250 + 56 * st->players) * u, x = (cs.x - w) * 0.5f, y = (cs.y - h) * 0.5f;
  cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.01f, 0.01f, 0.02f, 0.45f));
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), 18 * u, 8, cw_rgba(0.94f, 0.89f, 0.79f, 1));
  cw_r2d_round_rect_lines(cw_rect_make(x + 10 * u, y + 10 * u, w - 20 * u, h - 20 * u), 12 * u, 2.5f * u, 8, cw_rgba(0.55f, 0.36f, 0.14f, 1));
  cw_color ink = cw_rgba(0.15f, 0.1f, 0.06f, 1);
  int win = or_winner(st);
  char b[160];
  snprintf(b, sizeof b, "%s wins", seat_name(win));
  text_c(V.serif, b, cs.x * 0.5f, y + 28 * u, 46 * u, ink, CW_ALIGN_CENTER);
  text_c(V.sans, "commissions    coins    cubes    total", x + w - 50 * u, y + 104 * u, 22 * u, cw_rgba(0.4f, 0.3f, 0.2f, 1), CW_ALIGN_RIGHT);
  int order[BK_MAX_SEATS], n = st->players;
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && (or_score(st, order[j]) > or_score(st, order[j - 1]) || (or_score(st, order[j]) == or_score(st, order[j - 1]) && order[j] > order[j - 1])); j--) {
      int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
    }
  for (int i = 0; i < n; i++) {
    int s = order[i];
    const or_seat *p = &st->s[s];
    float ry = y + (140 + 56 * i) * u;
    cw_r2d_rect(cw_rect_make(x + 40 * u, ry, 10 * u, 34 * u), bk_seat_color(s));
    text_c(V.sans, seat_name(s), x + 62 * u, ry + 4 * u, 26 * u, ink, CW_ALIGN_LEFT);
    snprintf(b, sizeof b, "%d (%d)       %d       %d       %d", p->comm_points, p->ncomm, 3 * p->gold + p->silver, p->goods[1] + p->goods[2] + p->goods[3], or_score(st, s));
    text_c(V.sans, b, x + w - 50 * u, ry + 4 * u, 26 * u, ink, CW_ALIGN_RIGHT);
  }
  cw_prompt_text(V.sans, "{ui_accept} play again   {ui_back} to the title", -1, cw_v2(cs.x * 0.5f, y + h - 56 * u), 26 * u, cw_rgba(0.5f, 0.27f, 0.08f, 1), CW_ALIGN_CENTER);
}

/* every trader's cards at a size to read: held down by anyone (or a tap on a mat), the hands face up, played cards dimmed */
static void hud_hands(const or_state *st, float u, cw_vec2 cs) {
  cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), cw_rgba(0.02f, 0.015f, 0.01f, 0.86f));
  text_c(V.serif, "Every trader's cards: in hand, then played", cs.x * 0.5f, 26 * u, 38 * u, cw_rgba(1, 0.9f, 0.7f, 1), CW_ALIGN_CENTER);
  float row = fminf(230 * u, (cs.y - 130 * u) / (float)st->players), y = 90 * u;
  for (int s = 0; s < st->players; s++, y += row) {
    uint8_t hand[OR_CARDS], played[OR_CARDS];
    int nh = or_cards_at(st, s, OR_AT_HAND, hand), np = or_cards_at(st, s, OR_AT_PLAYED, played);
    float ch = row - 44 * u, cwid = ch * OR_CARD_W / OR_CARD_H, x0 = 60 * u, avail = cs.x - x0 - 50 * u;
    float step = nh + np > 0 ? fminf(cwid + 10 * u, (avail - 30 * u - cwid) / (float)(nh + np > 1 ? nh + np - 1 : 1)) : 0;
    cw_r2d_rect(cw_rect_make(x0 - 24 * u, y, 8 * u, row - 12 * u), bk_seat_color(s));
    char b[96];
    snprintf(b, sizeof b, "%s: %d in hand, %d played", seat_name(s), nh, np);
    text_c(V.sans, b, x0, y, 24 * u, cw_rgba(1, 0.94f, 0.82f, 1), CW_ALIGN_LEFT);
    float x = x0;
    for (int i = 0; i < nh + np; i++) {
      bool pl = i >= nh;
      int c = pl ? played[i - nh] : hand[i];
      if (i == nh && nh) x += 30 * u;
      cw_texture face = bk_card_face(trade_face(c), 258, 360);
      float cy = y + 34 * u;
      cw_vec2 pos[4] = {{x, cy}, {x + cwid, cy}, {x + cwid, cy + ch}, {x, cy + ch}};
      cw_vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      cw_r2d_quad(face, pos, uv, pl ? cw_rgba(0.5f, 0.5f, 0.5f, 1) : cw_rgba(1, 1, 1, 1));
      x += step;
    }
  }
  cw_prompt_text(V.sans, "let go of {hands}, or tap the mats again, to return to the table", -1, cw_v2(cs.x * 0.5f, cs.y - 46 * u), 24 * u, cw_rgba(1, 0.92f, 0.78f, 1), CW_ALIGN_CENTER);
}

static void hud(float dt) {
  (void)dt;
  cw_r2d_begin(NULL);
  cw_vec2 cs = cw_r2d_canvas_size();
  V.canvas = cs;
  float u = cs.y / 1080.0f;
  const or_state *st = or_game_state(&V.g);
  hud_labels(u);
  hud_mats(st, u);
  bk_deltas_draw(&V.deltas, V.serif, 44 * u);
  if (V.flow == FLOW_PLAY && !or_game_over(&V.g) && !V.hands_shown) {
    if (!V.g.cpu[st->seat]) hud_focus(st, u, cs);
    hud_prompt(st, u, cs);
  }
  if (V.hands_shown && V.flow == FLOW_PLAY) hud_hands(st, u, cs);
  if (V.flow == FLOW_HOWTO) hud_howto(u, cs, false);
  if (V.flow == FLOW_RESULTS) hud_results(st, u, cs);
  cw_r2d_end();
}

/* ── debug fields ─────────────────────────────────────────────────────────────────────────────── */

static void cmd_replay(int argc, const char **argv, cw_reply *r);
static void debug_register(void) {
  cw_debug_i32("or.ticks", &D.ticks);
  cw_debug_i32("or.flow", &D.flow); /* 0 how-to-play, 1 play, 2 results */
  cw_debug_i32("or.in_match", &D.in_match);
  cw_debug_i32("or.players", &D.players);
  cw_debug_i32("or.seat", &D.seat);
  cw_debug_i32("or.turns", &D.turns);
  cw_debug_i32("or.over", &D.over);
  cw_debug_i32("or.winner", &D.winner);
  cw_debug_i32("or.finished", &D.finished);
  cw_debug_field("or.score", D.score, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_field("or.ncomm", D.ncomm, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_field("or.goods", D.goods, CW_DBG_I32, BK_MAX_SEATS * OR_GOODS);
  cw_debug_i32("or.cursor", &D.cursor);
  cw_debug_i32("or.ui_mode", &D.ui_mode);
  cw_debug_i32("or.phase", &D.phase);
  cw_debug_i32("or.moves", &D.moves);
  cw_debug_i32("or.decisions", &D.decisions);
  cw_debug_i32("or.match_no", &D.match_no);
  cw_debug_i32("or.cpu_seat", &D.cpu_seat);
  cw_debug_i32("or.active_n", &D.active_n);
  cw_debug_field("or.active", D.active, CW_DBG_I32, TG_COUNT);
  cw_debug_field("or.kind", D.kind, CW_DBG_I32, TG_COUNT);
  cw_debug_field("or.active_xy", D.active_xy, CW_DBG_F32, 2 * TG_COUNT);
  cw_debug_i32("or.hand_n", &D.hand_n);
  cw_debug_field("or.hands", D.hands, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_field("or.played", D.played, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_i32("or.undos", &D.undos);
  cw_debug_i32("or.snd_kinds", &D.snd_kinds);
  cw_debug_i32("or.row_n", &D.row_n);
  cw_debug_field("or.chest_shown", D.chest_shown, CW_DBG_I32, BK_MAX_SEATS * OR_GOODS);
  cw_debug_i32("or.chest_mismatch", &D.chest_mismatch);
  cw_debug_i32("or.cube_short", &D.cube_short);
  cw_debug_i32("or.flying", &D.flying);
  cw_debug_field("or.pad_kinds", D.pad_kinds, CW_DBG_I32, 16);
  cw_debug_field("or.pointer_kinds", D.pointer_kinds, CW_DBG_I32, 16);
  cw_debug_field("or.cpu_kinds", D.cpu_kinds, CW_DBG_I32, 16);
  cw_debug_i32("or.last_kind", &D.last_kind);
  cw_debug_i32("or.last_via", &D.last_via);
  cw_debug_field("or.plaque_on", D.plaque_on, CW_DBG_I32, 3);
  cw_debug_i32("or.ghost_shown", &D.ghost_shown);
  cw_debug_i32("or.preview", &D.preview);
  cw_debug_u32("or.hash", &D.hash);
  cw_debug_i32("or.replaying", &R.replaying);
  cw_debug_i32("or.replay_done", &R.replay_done);
  cw_debug_i32("or.replay_match", &R.replay_match);
  cw_debug_i32("or.replay_hash_match", &R.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (or.replay_match)", cmd_replay);
}

/* what a target is, for bots (the kind of move choosing it starts): OR_MV_* or 0 for a step inside a choice */
static int target_kind(const or_state *st, int t) {
  if (st->phase == OR_PH_DROP) return OR_MV_DROP;
  if (V.g.ui.mode != UI_BROWSE) return 0;
  if (t < TG_ROW) return OR_MV_CLAIM;
  if (t < TG_HAND) return OR_MV_TAKE;
  if (t < TG_GOOD) {
    int c = or_hand_card(&V.g, t);
    int k = c >= 0 ? or_trade_of(c)->kind : -1;
    return k == OR_GATHER ? OR_MV_GATHER : k == OR_REFINE ? OR_MV_REFINE : k == OR_SWAP ? OR_MV_SWAP : 0;
  }
  if (t == TG_REST) return OR_MV_REST;
  if (t == TG_OK) return OR_MV_PASS;
  return 0;
}

static void debug_update(void) {
  D.flow = V.flow;
  D.in_match = V.in_match;
  if (!V.g.match) return;
  const or_state *st = or_game_state(&V.g);
  D.players = st->players;
  D.seat = st->seat;
  D.turns = st->turns;
  D.over = or_game_over(&V.g);
  D.winner = or_winner(st);
  D.phase = st->phase;
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    D.score[s] = s < st->players ? or_score(st, s) : 0;
    D.ncomm[s] = st->s[s].ncomm;
    for (int g = 0; g < OR_GOODS; g++) D.goods[s * OR_GOODS + g] = st->s[s].goods[g];
    uint8_t l[OR_CARDS];
    D.hands[s] = s < st->players ? or_cards_at(st, s, OR_AT_HAND, l) : 0;
    D.played[s] = s < st->players ? or_cards_at(st, s, OR_AT_PLAYED, l) : 0;
  }
  D.cursor = V.g.cursor_target;
  D.ui_mode = (int32_t)V.g.ui.mode;
  D.moves = bk_match_moves_played(V.g.match);
  D.match_no = (int32_t)V.match_no;
  D.cpu_seat = V.g.cpu[st->seat] != NULL;
  uint8_t list[OR_CARDS];
  D.hand_n = or_cards_at(st, st->seat, OR_AT_HAND, list);
  D.row_n = 0;
  for (int i = 0; i < OR_ROW; i++) D.row_n += st->row[i] != OR_NONE;
  D.active_n = 0;
  for (int t = 0; t < TG_COUNT; t++) D.active[t] = -1, D.kind[t] = 0, D.active_xy[2 * t] = D.active_xy[2 * t + 1] = 0;
  if (!or_game_over(&V.g) && V.flow == FLOW_PLAY) {
    cw_cursors *cur = bk_select_cursors(V.g.sel);
    for (int i = 0; i < V.g.nactive; i++) {
      D.active[i] = V.g.active[i];
      D.kind[i] = target_kind(st, V.g.active[i]);
      cw_vec2 p = cw_cursors_screen(cur, st->seat, i);
      D.active_xy[2 * i] = p.x, D.active_xy[2 * i + 1] = p.y;
    }
    D.active_n = V.g.nactive;
  }
  for (int i = 0; i < 3; i++) D.plaque_on[i] = or_target_active(&V.g, TG_OK + i);
  for (int k = 0; k < 16; k++) D.pad_kinds[k] = V.g.pad_kinds[k], D.pointer_kinds[k] = V.g.pointer_kinds[k], D.cpu_kinds[k] = V.g.cpu_kinds[k];
  D.last_kind = V.g.last_kind;
  D.last_via = V.g.last_via;
  D.undos = V.g.undos;
  int dec = 0;
  for (int k = 1; k < 16; k++) dec += V.g.pad_kinds[k] + V.g.pointer_kinds[k] + V.g.cpu_kinds[k];
  D.decisions = dec;
  /* the chests the table shows (cubes settled in each compartment) against the rules */
  int shown[BK_MAX_SEATS * OR_GOODS] = {0}, mism = 0;
  for (int i = 0; i < NCUBES; i++) {
    const cube *c = &V.cubes[i];
    if (c->holder >= H_CHEST && c->holder < H_CARD && c->shown) shown[(c->holder - H_CHEST) * OR_GOODS + c->good]++;
  }
  for (int i = 0; i < BK_MAX_SEATS * OR_GOODS; i++) {
    D.chest_shown[i] = shown[i];
    if (i / OR_GOODS < st->players && shown[i] != st->s[i / OR_GOODS].goods[i % OR_GOODS]) mism++;
  }
  D.chest_mismatch = mism;
  D.cube_short = V.cube_short;
  D.hash = (uint32_t)bk_match_hash(V.g.match);
}

/* ── flow ─────────────────────────────────────────────────────────────────────────────────────── */

static void begin_match(uint64_t seed) {
  int levels[BK_MAX_SEATS];
  for (int s = 0; s < V.players; s++) levels[s] = V.seats[s].kind == BK_SEAT_CPU ? V.seats[s].level : -1;
  or_game_start(&V.g, V.players, levels, seed);
  V.g.view = (cw_view3d){V.cam, cw_rect_make(0, 0, V.canvas.x > 0 ? V.canvas.x : 1280, V.canvas.y > 0 ? V.canvas.y : 720)};
  V.g.have_view = true;
  V.g.active_key = 0;
  for (int s = 0; s < BK_MAX_SEATS; s++) bk_counter_init(&V.score[s], s < V.players ? or_score(or_game_state(&V.g), s) : 0);
  bk_deltas_init(&V.deltas);
  const or_state *st = or_game_state(&V.g);
  for (int c = 0; c < OR_CARDS; c++) {
    card_home(st, c, &V.card_pose[c], &V.card_scale[c]);
    if (st->where[c] == OR_AT_ROW) V.card_pose[c].pos.y += 1.5f, V.card_pose[c].pos.x += 3; /* dealt in from the deck */
  }
  for (int k = 0; k < OR_COMMS; k++) {
    comm_home(st, k, &V.comm_pose[k], &V.comm_scale[k]);
    if (st->cwhere[k] == OR_COMM_ROW) V.comm_pose[k].pos.y += 1.5f, V.comm_pose[k].pos.x += 3;
  }
  for (int i = 0; i < NCUBES; i++) V.cubes[i] = (cube){.good = i / CUBES_PER, .holder = -1};
  for (int i = 0; i < NCOINS; i++) V.gold[i].pos = V.silver[i].pos = or_coin_pos(0);
  V.last = *st;
  V.have_last = false;
  V.in_match = true;
}

static void start_match(void) {
  V.match_no++;
  uint64_t seed = bk_seed_mix(V.match_no, 0x0c7e5ull);
  const char *sv = cw_test_env("OCHREROW_SEED");
  if (sv && *sv) seed = strtoull(sv, NULL, 10) + V.match_no - 1;
  begin_match(seed);
  V.start_seed = seed;
  V.start_flow = V.flow;
  V.fresh = true;
  R.replaying = R.replay_done = 0;
  cw_input_record_begin();
}

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active() || !V.in_match) {
    cw_reply_error(r, "replay needs a match in play");
    return;
  }
  R.want_hash = (uint32_t)bk_match_hash(V.g.match);
  cw_input_record_end();
  R.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(R.recording);
  R.recording = malloc(len ? len : 1);
  if (!R.recording) CW_FATAL("ochrerow: no memory for the recording");
  memcpy(R.recording, d, len);
  R.len = len;
  begin_match(V.start_seed);
  V.flow = V.start_flow;
  if (!cw_input_replay_begin(R.recording, R.len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  R.replaying = 1;
  R.replay_done = R.replay_match = R.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, R.want_hash, R.want_input);
}

/* OCHREROW_SURVEY=<seats>: the program survey starts there, past the how-to-play card */
static bool survey;
static void on_start(int players, void *user) {
  (void)players, (void)user;
  int n = bk_lobby_seats(V.seats, BK_MAX_SEATS);
  if (n < 2) { /* playing alone: a Normal trader across the street */
    V.seats[1] = (bk_seat){BK_SEAT_CPU, 1};
    n = 2;
  }
  V.players = n;
  bool all_cpu = true;
  for (int s = 0; s < n; s++) all_cpu &= V.seats[s].kind == BK_SEAT_CPU;
  V.flow = all_cpu || survey ? FLOW_PLAY : FLOW_HOWTO;
  start_match();
}

static void on_quit(void *user) {
  (void)user;
  or_game_end(&V.g);
  V.in_match = false;
}

static void on_pause_item(int i, void *user) {
  (void)user;
  if (i == 0) V.flow = FLOW_HOWTO;
}

static const char *const CREDIT_LINES[] = {
    "Code, rules, the card set and all art: this repository (MIT). The cards are painted by code (src/main.c) from the set",
    "made by tools/gen-cards.mjs; the table, the cubes and the coins are built in code.",
    "Fonts: Marcellus by Brian J. Bonislawsky (assets/fonts) and Fira Sans (the engine's sans), SIL Open Font License 1.1.",
    "Engine: cartwheel-engine (MIT), with its own third-party notices.",
    NULL,
};
static bk_credits CREDITS = {.title = "Ochre Row", .inspired_by = "Inspired by Century: Spice Road", .lines = CREDIT_LINES};

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  hud_howto(canvas.y / 1080.0f, canvas, true);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (screen == CW_SHELL_TITLE && bk_lobby_test_start("OCHREROW_SURVEY")) survey = true;
#ifdef OCHREROW_AUTO
  static bool auto_started;
  static int title_ticks;
  if (screen == CW_SHELL_TITLE) title_ticks++;
  if (!auto_started && !bk_lobby_started_by_test() && title_ticks > 2) {
    auto_started = true;
    cw_shell_start_seats(3, (int[]){CW_SHELL_CPU_HARD, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_EASY});
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = {.test_env = "OCHREROW_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update};

static void init(void *user) {
  (void)user;
  cw_shell_desc d = {.title = "Ochre Row", .subtitle = "pigment traders on the colourmen's street", .start = on_start, .quit = on_quit,
                     .pause_items = {"How to play"}, .pause_item = on_pause_item};
  static const char *const NAMES[BK_MAX_SEATS] = {"Amber", "Indigo", "Verdant", "Saffron"};
  bk_lobby_desc(&d, 4, NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  a_up = cw_action_find("ui_up"), a_down = cw_action_find("ui_down"), a_left = cw_action_find("ui_left");
  a_right = cw_action_find("ui_right"), a_pick = cw_action_find("ui_accept"), a_back = cw_action_find("ui_back");
  a_hands = cw_action_add("hands", 0.5f);
  cw_action_bind_text(a_hands, "pad:north, key:tab");
  if (a_pick < 0 || a_back < 0 || a_left < 0) CW_FATAL("ochrerow: the shell's ui actions are missing");
  V.serif = cw_font_load("fonts/Marcellus-Regular.ttf", NULL);
  CREDITS.font = V.serif;
  V.sans = cw_ui_font_sans();
  cw_font_preload_range(V.serif, 32, 126);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  cw_node3d_look_at(V.cam, (t3_vec3){1.2f, 0, 0.15f}, (t3_vec3){0, 1, 0});
  bk_cards_init(V.tree, paint, NULL);
  or_game_init(&V.g, &(or_actions){a_left, a_right, a_up, a_down, a_pick, a_back});
  build_table();
  os_sound_init();
  debug_register();
  /* the table before a match: a game set out, nobody to move */
  V.players = 2;
  V.seats[0] = V.seats[1] = (bk_seat){BK_SEAT_CPU, 1};
  or_game_start(&V.g, 2, (int[]){1, 1}, 1);
}

static void fixed_update_inner(void) {
  if (!cw_shell_update()) return;
  if (!V.in_match) return;
  if (V.fresh) { V.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  if (R.replaying && !cw_input_replay_active()) {
    R.replay_match = (uint32_t)bk_match_hash(V.g.match) == R.want_hash;
    R.replay_hash_match = cw_input_replay_hash() == R.want_input;
    R.replaying = 0;
    R.replay_done = 1;
    cw_info("ochrerow replay: state %s, input hash %s", R.replay_match ? "same" : "DIFFERENT", R.replay_hash_match ? "same" : "DIFFERENT");
  }
  const or_state *st = or_game_state(&V.g);
  if (V.flow == FLOW_HOWTO) {
    cw_shell_set_turn(st->seat); /* a hot seat's shared pad closes the card too */
    for (int p = 0; p < V.players; p++)
      if (cw_action_just_pressed(p, a_pick)) V.flow = FLOW_PLAY;
    /* the CPU seats keep their pads released while the card is up */
    return;
  }
  if (V.flow == FLOW_RESULTS) {
    const char *hold = cw_test_env("OCHREROW_ONE_MATCH"); /* a gate holds the results of its one match */
    V.results_ticks++;
    for (int p = 0; p < V.players && !(hold && *hold) && V.results_ticks > 60; p++) { /* a second to read them first */
      if (V.seats[p].kind == BK_SEAT_CPU) continue;
      if (cw_action_just_pressed(p, a_pick)) { V.flow = FLOW_PLAY; start_match(); return; }
      if (cw_action_just_pressed(p, a_back)) { on_quit(NULL); cw_shell_to_title(); return; }
    }
    bool self_playing = true;
    for (int s = 0; s < V.players; s++) self_playing &= V.seats[s].kind == BK_SEAT_CPU;
    if (hold && *hold) self_playing = false;
    if (self_playing && V.results_ticks >= 300) { V.results_ticks = 0; V.flow = FLOW_PLAY; start_match(); }
    return;
  }
  /* the hands panel: held by anyone, or a tap on a mat toggles it (view only: the rules never read it) */
  V.hands_shown = false;
  for (int p = 0; p < V.players; p++) V.hands_shown |= cw_action_pressed(p, a_hands);
  {
    cw_pointer pt = cw_input_pointer();
    if (pt.pressed && !pt.secondary && V.canvas.x > 0) {
      cw_vec2 q = cw_r2d_window_to_canvas(pt.pos);
      t3_vec3 a = or_mat_pos(st->players, 0), b = or_mat_pos(st->players, st->players - 1);
      cw_vec2 tl = screen_of((t3_vec3){a.x - OR_MAT_W * 0.5f, 0, a.z - or_mat_h(st->players) * 0.5f});
      cw_vec2 br = screen_of((t3_vec3){b.x + OR_MAT_W * 0.5f, 0, b.z + or_mat_h(st->players) * 0.5f});
      bool on_target = false;
      for (int i = 0; i < V.g.nactive; i++) {
        cw_vec2 p = cw_cursors_screen(bk_select_cursors(V.g.sel), st->seat, i);
        on_target |= (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) < 60 * 60;
      }
      if (!on_target && q.x >= tl.x && q.y >= tl.y && q.y <= br.y) V.hands_toggled = !V.hands_toggled;
      else V.hands_toggled = false;
    }
  }
  V.hands_shown |= V.hands_toggled;
  cw_shell_set_turn(or_game_over(&V.g) ? -1 : st->seat);
  or_game_tick(&V.g);
  if (or_game_over(&V.g)) {
    V.flow = FLOW_RESULTS;
    V.results_ticks = 0;
    D.finished++;
  }
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  D.ticks++;
  fixed_update_inner();
  debug_update();
}

static void render(void *user, double alpha) {
  (void)user, (void)alpha;
  float dt = 1.0f / 60.0f;
  V.t += dt;
  if (V.built && V.g.match) {
    if (V.in_match && V.flow == FLOW_PLAY) {
      int seat = or_game_state(&V.g)->seat;
      bk_select_pointer(V.g.sel, V.g.cpu[seat] ? -1 : seat, V.tree);
    }
    bk_select_update(V.g.sel, dt);
    const or_state *st = or_game_state(&V.g);
    for (int s = 0; s < st->players; s++) {
      int now = or_score(st, s);
      if (V.have_last && now != or_score(&V.last, s) && st->players == V.last.players) {
        t3_vec3 m = or_mat_pos(st->players, s);
        int d = now - or_score(&V.last, s);
        if (d > 0) bk_deltas_add(&V.deltas, screen_of((t3_vec3){m.x + 1.6f, 0, m.z - or_mat_h(st->players) * 0.5f + 0.9f}), d, cw_rgba(1, 0.85f, 0.45f, 1));
      }
      if (V.score[s].target != now) bk_counter_set(&V.score[s], now);
      bk_counter_update(&V.score[s], dt);
    }
    bk_deltas_update(&V.deltas, dt);
    sync(dt);
    listen(st, dt);
    V.last = *st;
    V.have_last = true;
  }
  if (V.in_match && cw_shell_hud_shown() && !bk_hud_hidden()) hud(dt);
  else if (V.in_match) { /* the canvas size still matters to the cursor */
    cw_r2d_begin(NULL);
    V.canvas = cw_r2d_canvas_size();
    cw_r2d_end();
  }
  if (V.g.match && V.canvas.x > 0 && (V.g.view.rect.w != V.canvas.x || V.g.view.rect.h != V.canvas.y)) {
    V.g.view = (cw_view3d){V.cam, cw_rect_make(0, 0, V.canvas.x, V.canvas.y)};
    V.g.have_view = true;
    V.g.active_key = 0;
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = {.title = "Ochre Row", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                             .render = render, .debug = true};
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
