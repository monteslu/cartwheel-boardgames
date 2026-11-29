/* Wealdmark: the land tiles. See tiles.h. */
#include "tiles.h"

#include <math.h>
#include <string.h>

#include "cartwheel/core.h"

#define M WM_EDGE_MEADOW
#define L WM_EDGE_LANE
#define T WM_EDGE_TOWN

/* name, edges N E S W, joined, banner, chapel, count (72 in all, the opening tile among them) */
wm_kind wm_kinds[WM_KINDS] = {
  { "chapel", { M, M, M, M }, false, false, true, 4 },
  { "chapel on a lane", { M, M, L, M }, false, false, true, 3 },
  { "small town", { T, M, M, M }, false, false, false, 5 },
  { "small town, straight lane", { T, L, M, L }, false, false, false, 4 },
  { "small town, lane bending west", { T, M, L, L }, false, false, false, 3 },
  { "small town, lane bending east", { T, L, L, M }, false, false, false, 3 },
  { "small town, crossing", { T, L, L, L }, false, false, false, 2 },
  { "two small towns, facing", { T, M, T, M }, false, false, false, 2 },
  { "two small towns, corner", { T, T, M, M }, false, false, false, 3 },
  { "town band", { M, T, M, T }, true, false, false, 2 },
  { "town band, banner", { M, T, M, T }, true, true, false, 2 },
  { "town corner", { T, T, M, M }, true, false, false, 2 },
  { "town corner, banner", { T, T, M, M }, true, true, false, 3 },
  { "town corner, lane", { T, T, L, L }, true, false, false, 2 },
  { "town corner, lane, banner", { T, T, L, L }, true, true, false, 3 },
  { "big town", { T, T, M, T }, true, false, false, 2 },
  { "big town, banner", { T, T, M, T }, true, true, false, 2 },
  { "big town, gate", { T, T, L, T }, true, false, false, 1 },
  { "big town, gate, banner", { T, T, L, T }, true, true, false, 1 },
  { "walled town", { T, T, T, T }, true, true, false, 1 },
  { "chapel by a town", { T, M, M, M }, false, false, true, 1 },
  { "straight lane", { L, M, L, M }, false, false, false, 7 },
  { "lane bend", { M, M, L, L }, false, false, false, 8 },
  { "three lanes", { M, L, L, L }, false, false, false, 5 },
  { "crossroads", { L, L, L, L }, false, false, false, 1 },
};

#undef M
#undef L
#undef T

#define LANE_HALF 0.06f

void wm_rotate_uv(int rot, float u, float v, float *ou, float *ov) {
  for (int i = 0; i < (rot & 3); i++) {
    float nu = 1.0f - v, nv = u;
    u = nu, v = nv;
  }
  *ou = u, *ov = v;
}

/* (u, v) as edge e's (t along it clockwise, d in from it) */
static void edge_local(int e, float u, float v, float *t, float *d) {
  switch (e) {
  case 0: *t = u, *d = v; break;
  case 1: *t = v, *d = 1 - u; break;
  case 2: *t = 1 - u, *d = 1 - v; break;
  default: *t = 1 - v, *d = u; break;
  }
}
static void edge_point(int e, float t, float d, float *u, float *v) {
  switch (e) {
  case 0: *u = t, *v = d; break;
  case 1: *u = 1 - d, *v = t; break;
  case 2: *u = 1 - t, *v = 1 - d; break;
  default: *u = d, *v = 1 - t; break;
  }
}

static int count_edges(int k, int type, int *list) {
  int n = 0;
  for (int e = 0; e < 4; e++)
    if (wm_kinds[k].edge[e] == type) {
      if (list) list[n] = e;
      n++;
    }
  return n;
}
int wm_lane_count(int k) { return count_edges(k, WM_EDGE_LANE, NULL); }

/* one town edge's half-ellipse: positive inside */
static float cap_field(int e, float u, float v) {
  float t, d;
  edge_local(e, u, v, &t, &d);
  float x = (t - 0.5f) / 0.42f;
  if (x <= -1 || x >= 1) return -1;
  return 0.30f * sqrtf(1 - x * x) - d;
}

/* town strength at (u, v) and which town edge is strongest there */
static float town_at(int k, float u, float v, int *edge) {
  int te[4];
  int n = count_edges(k, WM_EDGE_TOWN, te);
  float best = -1;
  int be = -1;
  for (int i = 0; i < n; i++) {
    float f = cap_field(te[i], u, v);
    if (f > best) best = f, be = te[i];
  }
  if (wm_kinds[k].joined && n >= 2) {
    float f = -1;
    if (n == 4) f = 1;
    else if (n == 3) {
      int e0 = 0;
      for (int e = 0; e < 4; e++)
        if (wm_kinds[k].edge[e] != WM_EDGE_TOWN) e0 = e;
      float t, d;
      edge_local(e0, u, v, &t, &d);
      f = d - 0.36f;
    } else if (((te[0] + 2) & 3) == te[1]) { /* a band across */
      f = 0.22f - (te[0] == 0 ? fabsf(u - 0.5f) : fabsf(v - 0.5f));
    } else { /* a corner: the quarter disc about the corner the two edges share */
      int a = te[0], b = te[1];
      int first = ((a + 1) & 3) == b ? a : b; /* the edge whose clockwise end is the shared corner */
      float cu, cv;
      edge_point(first, 1, 0, &cu, &cv);
      float du = u - cu, dv = v - cv;
      f = 0.62f - sqrtf(du * du + dv * dv);
    }
    if (f > best) best = f;
  }
  if (edge) *edge = be;
  return best;
}

float wm_town_field(int k, float u, float v) { return town_at(k, u, v, NULL); }

static float seg_dist(float u, float v, float au, float av, float bu, float bv) {
  float du = bu - au, dv = bv - av;
  float t = ((u - au) * du + (v - av) * dv) / (du * du + dv * dv);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  float x = au + du * t - u, y = av + dv * t - v;
  return sqrtf(x * x + y * y);
}

float wm_lane_dist(int k, float u, float v, int *which) {
  int le[4];
  int n = count_edges(k, WM_EDGE_LANE, le);
  if (which) *which = -1;
  if (n == 0) return 9;
  if (n == 2) {
    if (which) *which = le[0];
    if (((le[0] + 2) & 3) == le[1]) return le[0] == 0 ? fabsf(u - 0.5f) : fabsf(v - 0.5f);
    int a = le[0], b = le[1];
    int first = ((a + 1) & 3) == b ? a : b;
    float cu, cv;
    edge_point(first, 1, 0, &cu, &cv);
    float du = u - cu, dv = v - cv;
    return fabsf(sqrtf(du * du + dv * dv) - 0.5f);
  }
  float best = 9;
  for (int i = 0; i < n; i++) {
    float mu, mv;
    edge_point(le[i], 0.5f, 0, &mu, &mv);
    float d = seg_dist(u, v, mu, mv, 0.5f, 0.5f);
    if (d < best) {
      best = d;
      if (which) *which = le[i];
    }
  }
  return best;
}

bool wm_in_chapel(int k, float u, float v) {
  if (!wm_kinds[k].chapel) return false;
  float du = u - 0.5f, dv = v - 0.52f;
  return du * du + dv * dv < 0.2f * 0.2f;
}

bool wm_in_square(int k, float u, float v) {
  if (wm_kinds[k].chapel || wm_lane_count(k) < 3) return false;
  float du = u - 0.5f, dv = v - 0.5f;
  return du * du + dv * dv < 0.1f * 0.1f;
}

/* ── working a kind out from its picture ─────────────────────────────── */

#define R WM_RASTER

static int cell_at(float u, float v) {
  int x = (int)(u * R), y = (int)(v * R);
  x = x < 0 ? 0 : x >= R ? R - 1 : x;
  y = y < 0 ? 0 : y >= R ? R - 1 : y;
  return y * R + x;
}

static void derive(int k) {
  wm_kind *K = &wm_kinds[k];
  K->nseg = 0;
  memset(K->seg, 0, sizeof K->seg);
  int town_seg[4] = { -1, -1, -1, -1 }, lane_seg[4] = { -1, -1, -1, -1 }, chapel_seg = -1;
  int te[4], le[4];
  int nt = count_edges(k, WM_EDGE_TOWN, te), nl = count_edges(k, WM_EDGE_LANE, le);
  /* towns first, then lanes, the chapel, the meadows */
  for (int i = 0; i < nt; i++) {
    if (K->joined && i > 0) { town_seg[te[i]] = town_seg[te[0]]; continue; }
    wm_seg *s = &K->seg[K->nseg];
    s->type = WM_SEG_TOWN;
    s->banner = K->banner ? 1 : 0;
    town_seg[te[i]] = K->nseg++;
  }
  for (int i = 0; i < nt; i++) K->seg[town_seg[te[i]]].edges |= (uint8_t)(1u << te[i]);
  for (int i = 0; i < nl; i++) {
    if (nl == 2 && i > 0) { lane_seg[le[i]] = lane_seg[le[0]]; continue; }
    K->seg[K->nseg].type = WM_SEG_LANE;
    lane_seg[le[i]] = K->nseg++;
  }
  for (int i = 0; i < nl; i++) K->seg[lane_seg[le[i]]].edges |= (uint8_t)(1u << le[i]);
  if (K->chapel) {
    K->seg[K->nseg].type = WM_SEG_CHAPEL;
    chapel_seg = K->nseg++;
  }
  /* the picture: town over chapel over the square over lanes; the rest is grass (meadows, worked out below) */
  enum { GRASS = 0xfd };
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float u = (x + 0.5f) / R, v = (y + 0.5f) / R;
      int c = y * R + x, e = -1, we = -1;
      uint8_t lab = GRASS;
      if (nt && town_at(k, u, v, &e) > 0) lab = (uint8_t)(K->joined ? town_seg[te[0]] : town_seg[e]);
      else if (wm_in_chapel(k, u, v)) lab = (uint8_t)chapel_seg;
      else if (wm_in_square(k, u, v)) lab = WM_CELL_SQUARE;
      else if (nl && wm_lane_dist(k, u, v, &we) < LANE_HALF) lab = (uint8_t)lane_seg[we];
      K->cell[c] = lab;
    }
  /* meadows: the grass split into pieces (four-way neighbours) */
  static int stack[R * R];
  uint8_t comp[R * R];
  memset(comp, 0xff, sizeof comp);
  int ncomp = 0;
  for (int c = 0; c < R * R; c++) {
    if (K->cell[c] != GRASS || comp[c] != 0xff) continue;
    int sp = 0;
    stack[sp++] = c;
    comp[c] = (uint8_t)ncomp;
    while (sp) {
      int q = stack[--sp], qx = q % R, qy = q / R;
      const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
      for (int j = 0; j < 4; j++) {
        int nx = qx + nb[j][0], ny = qy + nb[j][1];
        if (nx < 0 || ny < 0 || nx >= R || ny >= R) continue;
        int n = ny * R + nx;
        if (K->cell[n] == GRASS && comp[n] == 0xff) comp[n] = (uint8_t)ncomp, stack[sp++] = n;
      }
    }
    ncomp++;
    if (ncomp > 32) CW_FATAL("wealdmark: kind %d splits into too many pieces of grass", k);
  }
  /* each edge point's segment; a grass piece an edge point touches becomes a meadow */
  int comp_seg[33];
  for (int i = 0; i < 33; i++) comp_seg[i] = -1;
  static const float TS[3] = { 1.0f / 6, 0.5f, 5.0f / 6 };
  for (int e = 0; e < 4; e++)
    for (int i = 0; i < 3; i++) {
      int p = e * 3 + i, sg = -1;
      if (K->edge[e] == WM_EDGE_TOWN) sg = town_seg[e];
      else if (K->edge[e] == WM_EDGE_LANE && i == 1) sg = lane_seg[e];
      else {
        for (int depth = 0; depth < 8 && sg < 0; depth++) {
          float u, v;
          edge_point(e, TS[i], (depth + 0.5f) / R, &u, &v);
          int c = cell_at(u, v);
          if (K->cell[c] != GRASS) continue;
          int cp = comp[c];
          if (comp_seg[cp] < 0) {
            if (K->nseg >= WM_SEGMAX) CW_FATAL("wealdmark: kind %d has more than %d segments", k, WM_SEGMAX);
            K->seg[K->nseg].type = WM_SEG_MEADOW;
            comp_seg[cp] = K->nseg++;
          }
          sg = comp_seg[cp];
        }
        if (sg < 0) CW_FATAL("wealdmark: kind %d edge point %d finds no meadow", k, p);
      }
      K->port_seg[p] = (uint8_t)sg;
      K->seg[sg].ports |= (uint16_t)(1u << p);
    }
  for (int c = 0; c < R * R; c++)
    if (K->cell[c] == GRASS) K->cell[c] = comp_seg[comp[c]] >= 0 ? (uint8_t)comp_seg[comp[c]] : WM_CELL_NONE;
  /* meadows next to towns; sizes; where a warden stands (the segment's cell nearest its middle) */
  double su[WM_SEGMAX] = { 0 }, sv[WM_SEGMAX] = { 0 };
  for (int c = 0; c < R * R; c++) {
    int s = K->cell[c];
    if (s >= K->nseg) continue;
    int x = c % R, y = c / R;
    K->seg[s].cells++;
    su[s] += (x + 0.5) / R, sv[s] += (y + 0.5) / R;
    if (K->seg[s].type != WM_SEG_MEADOW) continue;
    const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int j = 0; j < 4; j++) {
      int nx = x + nb[j][0], ny = y + nb[j][1];
      if (nx < 0 || ny < 0 || nx >= R || ny >= R) continue;
      int o = K->cell[ny * R + nx];
      if (o < K->nseg && K->seg[o].type == WM_SEG_TOWN) K->seg[s].towns |= (uint8_t)(1u << o);
    }
  }
  for (int s = 0; s < K->nseg; s++) {
    wm_seg *g = &K->seg[s];
    if (!g->cells) CW_FATAL("wealdmark: kind %d segment %d has no cells", k, s);
    float cu = (float)(su[s] / g->cells), cv = (float)(sv[s] / g->cells);
    if (g->type == WM_SEG_CHAPEL) { g->au = 0.74f, g->av = 0.76f; continue; } /* on the churchyard's step, in front */
    /* the cell of the segment nearest the middle that keeps a margin from its other segments (a warden stands clear) */
    float best = 1e9f;
    for (int c = 0; c < R * R; c++) {
      if (K->cell[c] != s) continue;
      int x = c % R, y = c / R, margin = g->type == WM_SEG_LANE ? 0 : 3, clear = 1;
      for (int dy = -margin; dy <= margin && clear; dy++)
        for (int dx = -margin; dx <= margin && clear; dx++) {
          int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= R || ny >= R) continue;
          if (K->cell[ny * R + nx] != s) clear = 0;
        }
      float u = (x + 0.5f) / R, v = (y + 0.5f) / R;
      float d = (u - cu) * (u - cu) + (v - cv) * (v - cv) + (clear ? 0 : 4.0f);
      if (g->type == WM_SEG_LANE && wm_lane_count(k) == 2) d = (u - cu) * (u - cu) + (v - cv) * (v - cv);
      if (d < best) best = d, g->au = u, g->av = v;
    }
  }
  /* turns that give a new arrangement */
  K->rot_unique = 0;
  for (int r = 0; r < 4; r++) {
    bool same = false;
    for (int q = 0; q < r && !same; q++) {
      bool eq = true;
      for (int e = 0; e < 4; e++) eq &= wm_edge(k, r, e) == wm_edge(k, q, e);
      same = eq;
    }
    if (!same) K->rot_unique |= (uint8_t)(1u << r);
  }
}

void wm_tiles_init(void) {
  static bool done;
  if (done) return;
  int total = 0;
  for (int k = 0; k < WM_KINDS; k++) {
    derive(k);
    total += wm_kinds[k].count;
  }
  if (total != WM_TILE_TOTAL) CW_FATAL("wealdmark: %d tiles in the kinds, expected %d", total, WM_TILE_TOTAL);
  done = true;
}
