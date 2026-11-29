/* Sunpeak Trail: the map pieces and the routes. See maps.h. */
#include "maps.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A piece: 19 hexes in rows from the far edge (r = -2: q 0..2), then r = -1 (q -1..2), r = 0 (q -2..2),
 * r = 1 (q -2..1), r = 2 (q -2..0). Each hex is two letters: the terrain and its strength.
 *   j jungle, w water, v village (coins), r rubble (discard cards), c camp (remove cards from your deck),
 *   mm a mountain, cv a cave, st a start hex (jungle 1), gl a goal hex. */
typedef struct tile_def {
  const char *name;
  const char *hex;
} tile_def;

enum { T_START, T_GOAL, T_CANOPY, T_FORK, T_VILLAGE, T_PASS, T_LAGOON, T_CAMP, T_WETLAND, T_RIDGE, T_COUNT };

static const tile_def TILES[T_COUNT] = {
  [T_START] = { "The Landing", "j1 j1 w1  j1 v1 j1 w1  j1 j1 mm w1 w1  j1 v1 j1 st  st st st" },
  [T_GOAL] = { "Sun Terrace", "gl gl gl  mm j2 w2 mm  j2 j1 mm w1 j2  w1 j1 v1 j1  j1 w1 j1" },
  [T_CANOPY] = { "Deep Canopy", "j2 j1 j2  j1 j3 j1 j2  j2 j1 cv j1 j2  j1 j2 j1 j3  j2 j1 j1" },
  [T_FORK] = { "River Fork", "w1 w2 j1  j1 w1 w3 w1  w2 w1 j2 w1 w1  w1 w2 w1 j1  j1 w1 w2" },
  [T_VILLAGE] = { "Trade Village", "v1 j1 v2  j2 v2 v1 w1  v1 v3 c1 v1 j1  w1 v1 v2 j2  v2 j1 v1" },
  [T_PASS] = { "Rock Pass", "j1 r1 j2  mm r2 j2 mm  w1 j1 mm r1 j1  mm j2 r1 mm  j1 r1 w1" },
  [T_LAGOON] = { "Lagoon", "j1 w1 j1  w1 w2 w2 v1  j2 w2 w3 w2 j1  v1 w2 w1 w1  j1 w1 j2" },
  [T_CAMP] = { "Old Camp", "j2 c1 w1  v2 j1 j2 c2  c1 j2 cv w2 j1  w1 v1 j1 c1  j1 c1 v2" },
  [T_WETLAND] = { "Wetland", "w1 j1 w1  j2 w1 j1 w2  w1 j1 w2 j1 w1  j1 w2 j1 w1  w2 j1 w1" },
  [T_RIDGE] = { "Ridge Path", "mm j2 mm  r1 j1 v2 v1  cv j3 mm j1 j2  j2 w2 j1 mm  mm j1 w2" },
};
const char *sp_tile_name(int def) { return def >= 0 && def < T_COUNT ? TILES[def].name : "?"; }

/* the six neighbour directions (axial) and the six ways one piece lies against the next */
static const int DQ[6] = { 1, 1, 0, -1, -1, 0 }, DR[6] = { 0, -1, -1, 0, 1, 1 };
static const int LQ[6] = { 5, 2, -3, -5, -2, 3 }, LR[6] = { -2, 3, 5, 2, -3, -5 };

typedef struct route_def {
  const char *name, *blurb;
  int ntiles;
  int def[SP_MAX_TILES];
  int rot[SP_MAX_TILES]; /* the middle pieces' turn (the landing and the terrace face the route by themselves) */
  int dir[SP_MAX_TILES - 1];
  int nblocks;
  sp_block block[SP_MAX_BLOCKS];
} route_def;

static const route_def ROUTES[SP_NMAPS] = {
  { "Riverbend", "A long run up the river: wetlands, a lagoon and a village toll", 8,
    { T_START, T_WETLAND, T_FORK, T_CANOPY, T_LAGOON, T_VILLAGE, T_CAMP, T_GOAL }, { 0, 1, 0, 2, 3, 4, 1, 0 },
    { 5, 0, 5, 4, 5, 0, 5 }, 3, { { 1, SP_WATER, 1 }, { 3, SP_JUNGLE, 2 }, { 5, SP_VILLAGE, 2 } } },
  { "Highland Pass", "Up through rockfalls and a ridge: rubble and narrow paths", 8,
    { T_START, T_CANOPY, T_PASS, T_RIDGE, T_CAMP, T_PASS, T_WETLAND, T_GOAL }, { 0, 3, 0, 1, 5, 3, 2, 0 },
    { 5, 5, 4, 5, 0, 5, 4 }, 3, { { 2, SP_RUBBLE, 1 }, { 4, SP_JUNGLE, 2 }, { 5, SP_WATER, 2 } } },
  { "Market Road", "Village to village: coins go far, and an old camp to travel light", 8,
    { T_START, T_VILLAGE, T_WETLAND, T_CAMP, T_VILLAGE, T_LAGOON, T_CANOPY, T_GOAL }, { 0, 2, 5, 0, 3, 1, 4, 0 },
    { 0, 5, 0, 5, 4, 5, 5 }, 3, { { 1, SP_VILLAGE, 1 }, { 3, SP_RUBBLE, 2 }, { 5, SP_WATER, 1 } } },
  { "Short Trail", "A quick trip for a first game: three pieces and two barriers", 5,
    { T_START, T_WETLAND, T_VILLAGE, T_CANOPY, T_GOAL }, { 0, 1, 3, 0, 0 },
    { 5, 0, 5, 4 }, 2, { { 1, SP_JUNGLE, 1 }, { 2, SP_WATER, 1 } } },
};

static sp_map MAPS[SP_NMAPS];
static bool built;

static void rot60(int *q, int *r, int k) {
  for (int i = 0; i < (k % 6 + 6) % 6; i++) {
    int nq = -*r, nr = *q + *r;
    *q = nq, *r = nr;
  }
}
static void world(int q, int r, float *x, float *z) {
  *x = 1.7320508f * ((float)q + (float)r * 0.5f);
  *z = 1.5f * (float)r;
}

int sp_hex_at(const sp_map *m, int q, int r) {
  for (int i = 0; i < m->nhex; i++)
    if (m->hex[i].q == q && m->hex[i].r == r) return i;
  return SP_NO;
}

bool sp_maps_lenient; /* a map tool: report a broken route and carry on */
static void fail(const char *route, const char *msg) {
  fprintf(stderr, "sunpeaktrail: route %s: %s\n", route, msg);
  if (!sp_maps_lenient) abort();
}

/* the turn that points a piece's far edge (local (1,-2)) most nearly along the world direction (dx, dz) */
static int face(float dx, float dz) {
  int best = 0;
  float bd = -1e9f;
  for (int k = 0; k < 6; k++) {
    int q = 1, r = -2;
    rot60(&q, &r, k);
    float x, z;
    world(q, r, &x, &z);
    float d = (x * dx + z * dz) / sqrtf(x * x + z * z);
    if (d > bd) bd = d, best = k;
  }
  return best;
}

static void build(sp_map *m, const route_def *d) {
  memset(m, 0, sizeof *m);
  m->name = d->name, m->blurb = d->blurb;
  m->ntiles = d->ntiles, m->nblocks = d->nblocks;
  memcpy(m->block, d->block, sizeof d->block);
  int cq[SP_MAX_TILES], cr[SP_MAX_TILES];
  cq[0] = cr[0] = 0;
  for (int t = 1; t < d->ntiles; t++) cq[t] = cq[t - 1] + LQ[d->dir[t - 1]], cr[t] = cr[t - 1] + LR[d->dir[t - 1]];
  memset(m->start, SP_NO, sizeof m->start);
  for (int t = 0; t < d->ntiles; t++) {
    int k = d->rot[t];
    if (t == 0 || t == d->ntiles - 1) { /* face the route: the landing toward the next piece, the terrace away from the last */
      int dir = t == 0 ? d->dir[0] : d->dir[t - 1];
      float x, z;
      world(LQ[dir], LR[dir], &x, &z);
      k = face(x, z);
    }
    m->tile_def[t] = (uint8_t)d->def[t], m->tile_rot[t] = (uint8_t)k;
    world(cq[t], cr[t], &m->tile_x[t], &m->tile_z[t]);
    const char *p = TILES[d->def[t]].hex;
    int start_n = 0;
    for (int r = -2; r <= 2; r++)
      for (int q = -2; q <= 2; q++) {
        if (q + r < -2 || q + r > 2) continue;
        while (*p == ' ') p++;
        if (!p[0] || !p[1]) fail(d->name, "a piece has fewer than 19 hexes");
        char a = p[0], b = p[1];
        p += 2;
        int lq = q, lr = r;
        rot60(&lq, &lr, k);
        if (m->nhex >= SP_MAX_HEX) fail(d->name, "too many hexes");
        sp_hex *h = &m->hex[m->nhex];
        h->q = (int8_t)(lq + cq[t]), h->r = (int8_t)(lr + cr[t]);
        if (sp_hex_at(m, h->q, h->r) != SP_NO) fail(d->name, "two pieces overlap");
        h->tile = (uint8_t)t, h->start = SP_NO, h->cave = SP_NO;
        int n = b - '0';
        switch (a) {
        case 'j': h->kind = SP_JUNGLE, h->need = (uint8_t)n; break;
        case 'w': h->kind = SP_WATER, h->need = (uint8_t)n; break;
        case 'v': h->kind = SP_VILLAGE, h->need = (uint8_t)n; break;
        case 'r': h->kind = SP_RUBBLE, h->need = (uint8_t)n; break;
        case 'c':
          if (b == 'v') {
            h->kind = SP_CAVE;
            if (m->ncaves >= SP_MAX_CAVES) fail(d->name, "too many caves");
            h->cave = (uint8_t)m->ncaves;
            m->cave_hex[m->ncaves++] = (uint8_t)m->nhex;
          } else h->kind = SP_CAMP, h->need = (uint8_t)n;
          break;
        case 'm': h->kind = SP_MOUNTAIN; break;
        case 's':
          h->kind = SP_JUNGLE, h->need = 1;
          if (start_n >= 4) fail(d->name, "more than four start hexes");
          h->start = (uint8_t)start_n;
          m->start[start_n++] = (uint8_t)m->nhex;
          break;
        case 'g': h->kind = SP_GOAL, h->need = 1; break;
        default: fail(d->name, "an unknown terrain letter");
        }
        if ((h->kind <= SP_CAMP) && (h->need < 1 || h->need > 4)) fail(d->name, "a strength out of 1..4");
        world(h->q, h->r, &h->x, &h->z);
        m->nhex++;
      }
    if (t == 0 && start_n != 4) fail(d->name, "the landing needs four start hexes");
  }
  for (int i = 0; i < m->nhex; i++)
    for (int k = 0; k < 6; k++) m->hex[i].nb[k] = (uint8_t)sp_hex_at(m, m->hex[i].q + DQ[k], m->hex[i].r + DR[k]);
  /* pieces touch only their neighbours in the chain (a passable shortcut would skip a barrier) */
  for (int i = 0; i < m->nhex; i++)
    for (int k = 0; k < 6; k++) {
      int j = m->hex[i].nb[k];
      if (j == SP_NO) continue;
      int a = m->hex[i].tile, b = m->hex[j].tile;
      if (abs(a - b) > 1) fail(d->name, "two pieces that are not next in the chain touch");
    }
  /* the way to the goal: the cheapest path (strength summed), split by what it costs */
  float cost[SP_MAX_HEX];
  bool done[SP_MAX_HEX] = { false };
  for (int i = 0; i < m->nhex; i++) {
    cost[i] = m->hex[i].kind == SP_GOAL ? 0 : 1e9f;
    m->steps[i] = 0;
  }
  for (;;) {
    int best = -1;
    for (int i = 0; i < m->nhex; i++)
      if (!done[i] && cost[i] < 1e8f && (best < 0 || cost[i] < cost[best])) best = i;
    if (best < 0) break;
    done[best] = true;
    const sp_hex *hb = &m->hex[best];
    float step = hb->kind == SP_GOAL ? 1.0f : (float)hb->need;
    for (int k = 0; k < 6; k++) {
      int j = hb->nb[k];
      if (j == SP_NO || done[j]) continue;
      int jk = m->hex[j].kind;
      if (jk == SP_MOUNTAIN || jk == SP_CAVE || jk == SP_GOAL) continue;
      if (hb->kind == SP_MOUNTAIN || hb->kind == SP_CAVE) continue;
      float c = cost[best] + step;
      if (c < cost[j]) {
        cost[j] = c;
        memcpy(m->togo[j], m->togo[best], sizeof m->togo[j]);
        int slot = hb->kind <= SP_VILLAGE ? hb->kind : hb->kind == SP_GOAL ? SP_JUNGLE : 3;
        m->togo[j][slot] += step;
        m->steps[j] = (uint8_t)(m->steps[best] + 1);
      }
    }
  }
  for (int s = 0; s < 4; s++)
    if (cost[m->start[s]] > 1e8f) fail(d->name, "a start hex cannot reach the goal");
}

void sp_maps_build(void) {
  if (built) return;
  for (int i = 0; i < SP_NMAPS; i++) build(&MAPS[i], &ROUTES[i]);
  built = true;
}

const sp_map *sp_map_get(int i) {
  if (!built) sp_maps_build();
  return &MAPS[i < 0 || i >= SP_NMAPS ? 0 : i];
}

bool sp_step_crosses(const sp_map *m, int a, int b, int block) {
  int ta = m->hex[a].tile, tb = m->hex[b].tile, bo = m->block[block].border;
  return (ta == bo && tb == bo + 1) || (tb == bo && ta == bo + 1);
}
