/* Tideholm rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_pieces.h"

const char *const TH_RES_NAMES[TH_RES] = { "Timber", "Clay", "Kelp", "Salt", "Basalt" };
const char *const TH_TERRAIN_NAMES[7] = { "Sea", "Pinewood", "Clay pits", "Kelp shallows", "Salt flats", "Basalt cliffs", "Dunes" };
const char *const TH_CHART_NAMES[TH_CHARTS] = { "Privateer", "Causeway", "Bounty", "Levy", "Landmark" };
const th_chart_def TH_CHART_DEFS[TH_CHARTS] = {
  [TH_C_PRIVATEER] = { .corsair = 1 },
  [TH_C_CAUSEWAY] = { .free_paths = 2 },
  [TH_C_BOUNTY] = { .picks = 2 },
  [TH_C_LEVY] = { .levy = 1 },
  [TH_C_LANDMARK] = { .points = 1 },
};
void th_chart_rule(int k, char *buf, size_t cap) {
  const th_chart_def *d = &TH_CHART_DEFS[k];
  if (d->corsair)
    snprintf(buf, cap, "Sail the corsair to a new land, take a random card from a player there; %d played: Largest Fleet, %d points", TH_FLEET_MIN,
             TH_FLEET_POINTS);
  else if (d->free_paths) snprintf(buf, cap, "Lay %d paths free", d->free_paths);
  else if (d->picks) snprintf(buf, cap, "Take any %d cards from the bank", d->picks);
  else if (d->levy) snprintf(buf, cap, "Name a kind of card: every other player hands you all of theirs");
  else snprintf(buf, cap, "%d point%s while held, kept face up; never played", d->points, d->points == 1 ? "" : "s");
}
void th_harbour_rule(int kind, char *buf, size_t cap) {
  if (kind == 1) snprintf(buf, cap, "Trade %d cards of any one kind for any one card", TH_HARBOUR_ANY);
  else snprintf(buf, cap, "Trade %d %s for any one card", TH_HARBOUR_ONE, TH_RES_NAMES[kind - 2]);
}
/* timber, clay, kelp, salt, basalt */
const int8_t TH_COST_PATH[TH_RES] = { 1, 1, 0, 0, 0 };
const int8_t TH_COST_HAMLET[TH_RES] = { 1, 1, 1, 1, 0 };
const int8_t TH_COST_TOWN[TH_RES] = { 0, 0, 0, 2, 3 };
const int8_t TH_COST_CHART[TH_RES] = { 0, 0, 1, 1, 1 };
static const int8_t DECK0[TH_CHARTS] = { 14, 2, 2, 2, 5 };
enum { PICK_BOUNTY = 1, PICK_LEVY = 2 };

/* ── geometry ── */
static th_geo G;
static bool G_ready;
static int8_t CELL_AT[2 * TH_RADIUS + 1][2 * TH_RADIUS + 1];
static const int DQ[6] = { 1, 1, 0, -1, -1, 0 }, DR[6] = { 0, -1, -1, 0, 1, 1 };
static const int CDX[6] = { 1, 1, 0, -1, -1, 0 }, CDZ[6] = { -1, 1, 2, 1, -1, -2 };

static int cell_at(int q, int r) {
  if (q < -TH_RADIUS || q > TH_RADIUS || r < -TH_RADIUS || r > TH_RADIUS) return -1;
  return CELL_AT[q + TH_RADIUS][r + TH_RADIUS];
}
static int cell_nbr(int c, int d) { return cell_at(G.cell_q[c] + DQ[d], G.cell_r[c] + DR[d]); }

static void add3(int8_t *list, int v) {
  for (int i = 0; i < 3; i++) {
    if (list[i] == v) return;
    if (list[i] < 0) { list[i] = (int8_t)v; return; }
  }
  CW_FATAL("tideholm: more than three around a corner or edge");
}

static void build_geo(void) {
  memset(&G, 0, sizeof G);
  memset(CELL_AT, -1, sizeof CELL_AT);
  int n = 0;
  for (int r = -TH_RADIUS; r <= TH_RADIUS; r++)
    for (int q = -TH_RADIUS; q <= TH_RADIUS; q++) {
      int s = -q - r;
      if (s < -TH_RADIUS || s > TH_RADIUS) continue;
      G.cell_q[n] = (int8_t)q, G.cell_r[n] = (int8_t)r;
      CELL_AT[q + TH_RADIUS][r + TH_RADIUS] = (int8_t)n;
      n++;
    }
  if (n != TH_CELLS) CW_FATAL("tideholm: %d cells", n);
  memset(G.v_cell, -1, sizeof G.v_cell);
  memset(G.v_nbr, -1, sizeof G.v_nbr);
  memset(G.v_edge, -1, sizeof G.v_edge);
  memset(G.e_cell, -1, sizeof G.e_cell);
  for (int c = 0; c < TH_CELLS; c++) {
    int X = 2 * G.cell_q[c] + G.cell_r[c], Z = 3 * G.cell_r[c];
    for (int i = 0; i < 6; i++) {
      int vx = X + CDX[i], vz = Z + CDZ[i], v = -1;
      for (int k = 0; k < G.nv; k++)
        if (G.vx2[k] == vx && G.vz2[k] == vz) { v = k; break; }
      if (v < 0) {
        if (G.nv >= TH_MAXV) CW_FATAL("tideholm: too many corners");
        v = G.nv++;
        G.vx2[v] = (int16_t)vx, G.vz2[v] = (int16_t)vz;
      }
      G.cell_v[c][i] = (int16_t)v;
      add3(G.v_cell[v], c);
    }
  }
  for (int c = 0; c < TH_CELLS; c++)
    for (int i = 0; i < 6; i++) {
      int a = G.cell_v[c][i], b = G.cell_v[c][(i + 1) % 6], e = -1;
      for (int k = 0; k < G.ne; k++)
        if ((G.e_v[k][0] == a && G.e_v[k][1] == b) || (G.e_v[k][0] == b && G.e_v[k][1] == a)) { e = k; break; }
      if (e < 0) {
        if (G.ne >= TH_MAXE) CW_FATAL("tideholm: too many edges");
        e = G.ne++;
        G.e_v[e][0] = (int16_t)a, G.e_v[e][1] = (int16_t)b;
        for (int j = 0; j < 3; j++) {
          if (G.v_nbr[a][j] < 0) { G.v_nbr[a][j] = (int16_t)b, G.v_edge[a][j] = (int16_t)e; break; }
          if (j == 2) CW_FATAL("tideholm: a corner with four edges");
        }
        for (int j = 0; j < 3; j++) {
          if (G.v_nbr[b][j] < 0) { G.v_nbr[b][j] = (int16_t)a, G.v_edge[b][j] = (int16_t)e; break; }
          if (j == 2) CW_FATAL("tideholm: a corner with four edges");
        }
      }
      G.cell_e[c][i] = (int16_t)e;
      int8_t *ec = G.e_cell[e];
      if (ec[0] != c && ec[1] != c) {
        if (ec[0] < 0) ec[0] = (int8_t)c;
        else if (ec[1] < 0) ec[1] = (int8_t)c;
        else CW_FATAL("tideholm: an edge between three cells");
      }
    }
  G_ready = true;
}

const th_geo *th_geometry(void) {
  if (!G_ready) build_geo();
  return &G;
}
#define SQ3H 0.8660254f
void th_cell_xz(int cell, float *x, float *z) {
  th_geometry();
  *x = (float)(2 * G.cell_q[cell] + G.cell_r[cell]) * SQ3H;
  *z = (float)(3 * G.cell_r[cell]) * 0.5f;
}
void th_vert_xz(int v, float *x, float *z) {
  th_geometry();
  *x = (float)G.vx2[v] * SQ3H;
  *z = (float)G.vz2[v] * 0.5f;
}
void th_edge_xz(int e, float *x, float *z, float *yaw) {
  float ax, az, bx, bz;
  th_vert_xz(G.e_v[e][0], &ax, &az);
  th_vert_xz(G.e_v[e][1], &bx, &bz);
  *x = (ax + bx) * 0.5f, *z = (az + bz) * 0.5f;
  /* a yaw that turns +X onto the edge's line (atan2 on the view side only: the rules never call this) */
  float dx = bx - ax, dz = bz - az;
  *yaw = dz == 0 ? 0 : (dx == 0 ? -1.5707963f : (dx * dz > 0 ? -0.5235988f : 0.5235988f)); /* the turn about +Y that lays +X along the edge: sides run at 90 and +-30 degrees */
}

/* ── small rules helpers ── */
int th_pips(int number) { return number < 2 || number > 12 || number == 7 ? 0 : 6 - (number > 7 ? number - 7 : 7 - number); }
bool th_land(const th_state *s, int cell) { return cell >= 0 && s->terrain[cell] != TH_T_SEA; }
bool th_vertex_land(const th_state *s, int v) {
  for (int i = 0; i < 3; i++)
    if (th_land(s, G.v_cell[v][i])) return true;
  return false;
}
bool th_edge_land(const th_state *s, int e) { return th_land(s, G.e_cell[e][0]) || th_land(s, G.e_cell[e][1]); }
static int yield_of(const th_state *s, int cell) {
  int t = s->terrain[cell];
  return t >= 1 && t <= 5 ? t - 1 : -1;
}
int th_cards(const th_state *s, int seat) {
  int n = 0;
  for (int r = 0; r < TH_RES; r++) n += s->p[seat].res[r];
  return n;
}
int th_points(const th_state *s, int seat) {
  const th_player *p = &s->p[seat];
  int pts = (TH_HAMLETS - p->hamlets_left) + 2 * (TH_TOWNS - p->towns_left) + p->charts[TH_C_LANDMARK] * TH_CHART_DEFS[TH_C_LANDMARK].points;
  if (s->longest == seat) pts += TH_LONGEST_POINTS;
  if (s->fleet == seat) pts += TH_FLEET_POINTS;
  return pts;
}
int th_ratio(const th_state *s, int seat, int res) {
  int best = TH_BANK_RATIO;
  for (int v = 0; v < G.nv; v++) {
    if (s->vowner[v] != seat || !s->harbour[v]) continue;
    if (s->harbour[v] == 1 && best > TH_HARBOUR_ANY) best = TH_HARBOUR_ANY;
    if (s->harbour[v] == 2 + res) best = TH_HARBOUR_ONE;
  }
  return best;
}
bool th_can_afford(const th_state *s, int seat, const int8_t cost[TH_RES]) {
  for (int r = 0; r < TH_RES; r++)
    if (s->p[seat].res[r] < cost[r]) return false;
  return true;
}
static void pay(th_state *s, int seat, const int8_t cost[TH_RES]) {
  for (int r = 0; r < TH_RES; r++) {
    s->p[seat].res[r] = (int8_t)(s->p[seat].res[r] - cost[r]);
    s->bank[r] = (int8_t)(s->bank[r] + cost[r]);
  }
}
bool th_hamlet_ok(const th_state *s, int seat, int v, bool setup) {
  if (v < 0 || v >= G.nv || s->vbuild[v] || !th_vertex_land(s, v)) return false;
  for (int i = 0; i < 3; i++) {
    int n = G.v_nbr[v][i];
    if (n >= 0 && s->vbuild[n]) return false;
  }
  if (setup) return true;
  for (int i = 0; i < 3; i++) {
    int e = G.v_edge[v][i];
    if (e >= 0 && s->eowner[e] == seat) return true;
  }
  return false;
}
bool th_path_ok(const th_state *s, int seat, int e) {
  if (e < 0 || e >= G.ne || s->eowner[e] >= 0 || !th_edge_land(s, e)) return false;
  for (int k = 0; k < 2; k++) {
    int v = G.e_v[e][k];
    if (s->vowner[v] == seat) return true;
    if (s->vowner[v] >= 0) continue; /* another's building blocks the way through */
    for (int i = 0; i < 3; i++) {
      int e2 = G.v_edge[v][i];
      if (e2 >= 0 && e2 != e && s->eowner[e2] == seat) return true;
    }
  }
  return false;
}

/* the longest trail of the seat's paths, not passing through another's building */
static int walk(const th_state *s, int seat, int v, uint8_t *used, int depth) {
  if (depth > 0 && s->vowner[v] >= 0 && s->vowner[v] != seat) return 0;
  int best = 0;
  for (int i = 0; i < 3; i++) {
    int e = G.v_edge[v][i];
    if (e < 0 || used[e] || s->eowner[e] != seat) continue;
    used[e] = 1;
    int len = 1 + walk(s, seat, G.v_nbr[v][i], used, depth + 1);
    used[e] = 0;
    if (len > best) best = len;
  }
  return best;
}
int th_longest_path(const th_state *s, int seat) {
  uint8_t used[TH_MAXE];
  memset(used, 0, sizeof used);
  int best = 0;
  for (int v = 0; v < G.nv; v++) {
    bool touch = false;
    for (int i = 0; i < 3; i++) touch |= G.v_edge[v][i] >= 0 && s->eowner[G.v_edge[v][i]] == seat;
    if (!touch) continue;
    int l = walk(s, seat, v, used, 0);
    if (l > best) best = l;
  }
  return best;
}
static void update_longest(th_state *s) {
  for (int p = 0; p < s->players; p++) s->p[p].path_len = (int8_t)th_longest_path(s, p);
  int h = s->longest;
  if (h >= 0 && s->p[h].path_len < TH_LONGEST_MIN) h = -1;
  if (h >= 0) {
    for (int p = 0; p < s->players; p++)
      if (p != h && s->p[p].path_len > s->p[h].path_len) h = p;
  } else {
    int best = TH_LONGEST_MIN - 1, who = -1, ties = 0;
    for (int p = 0; p < s->players; p++) {
      if (s->p[p].path_len > best) best = s->p[p].path_len, who = p, ties = 0;
      else if (s->p[p].path_len == best && who >= 0) ties++;
    }
    h = ties ? -1 : who;
  }
  s->longest = (int8_t)h;
}

int th_victims(const th_state *s, int seat, int cell, int8_t *out) {
  int n = 0;
  bool seen[TH_MAX_PLAYERS] = { 0 };
  for (int i = 0; i < 6; i++) {
    int v = G.cell_v[cell][i], o = s->vowner[v];
    if (o >= 0 && o != seat && !seen[o] && th_cards(s, o) > 0) seen[o] = true;
  }
  for (int p = 0; p < s->players; p++)
    if (seen[p]) out[n++] = (int8_t)p;
  return n;
}

/* ── offers ── */
bk_move th_mv_offer(int to, const int8_t give[TH_RES], const int8_t get[TH_RES]) {
  bk_move m = (bk_move)TH_MV_OFFER | (bk_move)(uint8_t)to << 8;
  for (int r = 0; r < TH_RES; r++) {
    m |= (bk_move)(give[r] & 15) << (16 + 4 * r);
    m |= (bk_move)(get[r] & 15) << (36 + 4 * r);
  }
  return m;
}
void th_offer_parts(bk_move m, int8_t give[TH_RES], int8_t get[TH_RES]) {
  for (int r = 0; r < TH_RES; r++) {
    give[r] = (int8_t)((m >> (16 + 4 * r)) & 15);
    get[r] = (int8_t)((m >> (36 + 4 * r)) & 15);
  }
}
bool th_offer_ok(const th_state *s, bk_move m) {
  if (s->phase != TH_PH_MAIN || th_mv_kind(m) != TH_MV_OFFER || (m >> 56)) return false;
  int to = th_mv_a(m), me = s->turn;
  if (to < 0 || to >= s->players || to == me || (s->declined >> to) & 1 || s->offers_made >= TH_MAX_OFFERS) return false;
  int8_t give[TH_RES], get[TH_RES];
  th_offer_parts(m, give, get);
  int ng = 0, nw = 0;
  for (int r = 0; r < TH_RES; r++) {
    if (give[r] && get[r]) return false;
    if (give[r] > s->p[me].res[r] || get[r] > s->p[to].res[r]) return false;
    ng += give[r], nw += get[r];
  }
  return ng > 0 && nw > 0;
}

/* what a seat is saving for: the cheapest build within reach (town, hamlet, chart), missing counts out */
static bool frontier_spot(const th_state *s, int seat);
static const int8_t *goal_cost(const th_state *s, int seat) {
  const th_player *p = &s->p[seat];
  const int8_t *opts[3] = { NULL, NULL, NULL };
  int n = 0;
  if (p->towns_left > 0 && p->hamlets_left < TH_HAMLETS) opts[n++] = TH_COST_TOWN;
  if (p->hamlets_left > 0 && frontier_spot(s, seat)) opts[n++] = TH_COST_HAMLET;
  int deck = 0;
  for (int k = 0; k < TH_CHARTS; k++) deck += s->deck[k];
  if (deck > 0) opts[n++] = TH_COST_CHART;
  if (!n) return p->paths_left > 0 ? TH_COST_PATH : NULL;
  int best = -1, bm = 99;
  for (int i = 0; i < n; i++) {
    int miss = 0;
    for (int r = 0; r < TH_RES; r++) miss += opts[i][r] > p->res[r] ? opts[i][r] - p->res[r] : 0;
    if (miss < bm) bm = miss, best = i;
  }
  return opts[best];
}

/* the offers listed for the search: a spare card (or two) for one the seat lacks, to each seat holding it */
static int listed_offers(const th_state *s, bk_move *out, int cap) {
  int me = s->turn, n = 0;
  if (s->offers_made >= TH_MAX_OFFERS) return 0;
  const int8_t *cost = goal_cost(s, me);
  if (!cost) return 0;
  const th_player *p = &s->p[me];
  for (int want = 0; want < TH_RES && n < cap; want++) {
    if (p->res[want] >= cost[want]) continue;
    for (int give = 0; give < TH_RES && n < cap; give++) {
      int spare = p->res[give] - cost[give];
      if (give == want || spare <= 0) continue;
      for (int q = 0; q < s->players && n < cap; q++) {
        if (q == me || (s->declined >> q) & 1 || s->p[q].res[want] < 1) continue;
        for (int k = 1; k <= 2 && k <= spare && n < cap; k++) {
          int8_t g[TH_RES] = { 0 }, w[TH_RES] = { 0 };
          g[give] = (int8_t)k, w[want] = 1;
          out[n++] = th_mv_offer(q, g, w);
        }
      }
    }
  }
  return n;
}

/* ── setup ── */
static void shuffle8(uint8_t *a, int n, cw_rng *rng) {
  for (int i = n - 1; i > 0; i--) {
    int j = cw_rng_int(rng, 0, i);
    uint8_t t = a[i];
    a[i] = a[j], a[j] = t;
  }
}

static void grow_island(th_state *s, cw_rng *rng) {
  memset(s->terrain, 0, sizeof s->terrain);
  int centre = cell_at(0, 0), land = 1;
  s->terrain[centre] = 255;
  while (land < TH_LAND) {
    int cand[TH_CELLS], w[TH_CELLS], nc = 0, total = 0;
    for (int c = 0; c < TH_CELLS; c++) {
      if (s->terrain[c]) continue;
      int nb = 0;
      for (int d = 0; d < 6; d++) {
        int o = cell_nbr(c, d);
        nb += o >= 0 && s->terrain[o];
      }
      if (!nb) continue;
      int ring = (abs(G.cell_q[c]) + abs(G.cell_r[c]) + abs(G.cell_q[c] + G.cell_r[c])) / 2;
      int wt = nb * nb * nb + (ring < TH_RADIUS ? 2 : 0); /* compact, a little more often inside the outer ring */
      cand[nc] = c, w[nc] = wt, total += wt, nc++;
    }
    int pick = cw_rng_int(rng, 0, total - 1), i = 0;
    while (pick >= w[i]) pick -= w[i], i++;
    s->terrain[cand[i]] = 255, land++;
  }
}

/* the wild coast's harbour slots: every coastal side, in a random order */
static int wild_slots(const th_state *s, cw_rng *rng, int *coast, int cap) {
  int nc = 0;
  for (int e = 0; e < G.ne && nc < cap; e++)
    if (th_land(s, G.e_cell[e][0]) != th_land(s, G.e_cell[e][1])) coast[nc++] = e;
  for (int i = nc - 1; i > 0; i--) {
    int j = cw_rng_int(rng, 0, i), t = coast[i];
    coast[i] = coast[j], coast[j] = t;
  }
  return nc;
}
static int ring_of(int c) { return (abs(G.cell_q[c]) + abs(G.cell_r[c]) + abs(G.cell_q[c] + G.cell_r[c])) / 2; }
/* the classic island: the 19 cells within two steps of the centre (rows of 3, 4, 5, 4 and 3) */
static void classic_land(th_state *s, cw_rng *rng) {
  (void)rng;
  memset(s->terrain, 0, sizeof s->terrain);
  for (int c = 0; c < TH_CELLS; c++)
    if (ring_of(c) <= 2) s->terrain[c] = 255;
}
/* its harbours: the 30 coastal sides walked round the coast, nine taken at even steps (every third or fourth side) */
static int classic_slots(const th_state *s, cw_rng *rng, int *out, int cap) {
  (void)rng;
  /* round the coast by angle, in exact integer arithmetic (the corners' doubled coordinates; the same on every host) */
  int coast[TH_MAXE], mx[TH_MAXE], mz[TH_MAXE], nc = 0;
  for (int e = 0; e < G.ne; e++)
    if (th_land(s, G.e_cell[e][0]) != th_land(s, G.e_cell[e][1])) {
      coast[nc] = e, mx[nc] = G.vx2[G.e_v[e][0]] + G.vx2[G.e_v[e][1]], mz[nc] = G.vz2[G.e_v[e][0]] + G.vz2[G.e_v[e][1]];
      nc++;
    }
  for (int i = 1; i < nc; i++)
    for (int j = i; j > 0; j--) {
      int ha = mz[j] > 0 || (mz[j] == 0 && mx[j] > 0), hb = mz[j - 1] > 0 || (mz[j - 1] == 0 && mx[j - 1] > 0);
      long cr = (long)mx[j - 1] * mz[j] - (long)mx[j] * mz[j - 1];
      bool before = ha != hb ? ha > hb : cr < 0; /* j comes before j - 1: its half first, or turned less */
      if (!before) break;
      int t = coast[j]; coast[j] = coast[j - 1], coast[j - 1] = t;
      t = mx[j]; mx[j] = mx[j - 1], mx[j - 1] = t;
      t = mz[j]; mz[j] = mz[j - 1], mz[j - 1] = t;
    }
  int n = 0;
  for (int i = 0; i < TH_HARBOURS && n < cap; i++) out[n++] = coast[(i * nc + nc / 2) / TH_HARBOURS % nc];
  return n;
}
const th_map TH_MAP_DEFS[TH_MAPS] = {
  [TH_MAP_WILD] = { "wild", "Wild coast", "a coast grown at random each game", grow_island, wild_slots },
  [TH_MAP_CLASSIC] = { "classic", "Classic", "the large hexagon in rows of 3, 4, 5, 4 and 3", classic_land, classic_slots },
};

static bool numbers_ok(const th_state *s) {
  for (int c = 0; c < TH_CELLS; c++) {
    if (s->number[c] != 6 && s->number[c] != 8) continue;
    for (int d = 0; d < 6; d++) {
      int o = cell_nbr(c, d);
      if (o >= 0 && (s->number[o] == 6 || s->number[o] == 8)) return false;
    }
  }
  return true;
}

void th_setup(th_state *s, int players, uint64_t seed, int map) {
  if (map < 0 || map >= TH_MAPS) CW_FATAL("tideholm: map %d", map);
  th_geometry();
  if (players < 3 || players > TH_MAX_PLAYERS) CW_FATAL("tideholm: %d players (3 or 4)", players);
  memset(s, 0, sizeof *s);
  cw_rng rng;
  cw_rng_seed(&rng, seed ^ 0x71de0f15u);
  TH_MAP_DEFS[map].land(s, &rng);
  uint8_t kinds[TH_LAND] = { 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 6 };
  shuffle8(kinds, TH_LAND, &rng);
  int li = 0;
  for (int c = 0; c < TH_CELLS; c++)
    if (s->terrain[c]) s->terrain[c] = kinds[li++];
  static const uint8_t TOKENS[TH_LAND - 1] = { 2, 3, 3, 4, 4, 5, 5, 6, 6, 8, 8, 9, 9, 10, 10, 11, 11, 12 };
  for (int tries = 0;; tries++) {
    if (tries > 5000) CW_FATAL("tideholm: no number layout for seed %llu", (unsigned long long)seed);
    uint8_t tok[TH_LAND - 1];
    memcpy(tok, TOKENS, sizeof tok);
    shuffle8(tok, TH_LAND - 1, &rng);
    memset(s->number, 0, sizeof s->number);
    int ti = 0;
    for (int c = 0; c < TH_CELLS; c++)
      if (s->terrain[c] && s->terrain[c] != TH_T_DUNES) s->number[c] = tok[ti++];
    if (numbers_ok(s)) break;
  }
  s->corsair = -1;
  for (int c = 0; c < TH_CELLS; c++)
    if (s->terrain[c] == TH_T_DUNES) s->corsair = (int8_t)c;
  /* harbours on coastal sides: none sharing or touching another's corners while that is possible */
  int coast[TH_MAXE];
  int nc = TH_MAP_DEFS[map].harbour_slots(s, &rng, coast, TH_MAXE);
  uint8_t hk[TH_HARBOURS] = { 1, 1, 1, 1, 2, 3, 4, 5, 6 };
  shuffle8(hk, TH_HARBOURS, &rng);
  int nh = 0;
  for (int strict = 1; strict >= 0 && nh < TH_HARBOURS; strict--)
    for (int i = 0; i < nc && nh < TH_HARBOURS; i++) {
      int e = coast[i];
      bool ok = true;
      for (int k = 0; k < 2 && ok; k++) {
        int v = G.e_v[e][k];
        if (s->harbour[v]) ok = false;
        for (int j = 0; j < 3 && ok && strict; j++)
          if (G.v_nbr[v][j] >= 0 && s->harbour[G.v_nbr[v][j]]) ok = false;
      }
      if (!ok) continue;
      s->harbour_edge[nh] = (uint8_t)e, s->harbour_kind[nh] = hk[nh];
      s->harbour[G.e_v[e][0]] = s->harbour[G.e_v[e][1]] = hk[nh];
      nh++;
    }
  if (nh < TH_HARBOURS) CW_FATAL("tideholm: only %d harbours fit", nh);
  memset(s->vowner, -1, sizeof s->vowner);
  memset(s->eowner, -1, sizeof s->eowner);
  for (int r = 0; r < TH_RES; r++) s->bank[r] = TH_BANK;
  memcpy(s->deck, DECK0, sizeof s->deck);
  s->players = (int8_t)players;
  s->map = (int8_t)map;
  for (int i = 0; i < players; i++) {
    s->p[i].paths_left = TH_PATHS, s->p[i].hamlets_left = TH_HAMLETS, s->p[i].towns_left = TH_TOWNS;
  }
  s->phase = TH_PH_SETUP_HAMLET;
  s->turn = 0;
  s->setup_vertex = -1;
  s->longest = s->fleet = s->winner = -1;
  s->offer_to = -1;
  s->steal_from = -1;
  s->last_taken = -1;
  s->roller = -1;
}

/* ── the bk_game ── */
int th_turn(const th_state *s) {
  switch (s->phase) {
  case TH_PH_OVER: return -1;
  case TH_PH_DICE:
  case TH_PH_TAKE:
  case TH_PH_DRAW: return BK_CHANCE;
  case TH_PH_DISCARD:
    for (int k = 0; k < s->players; k++) {
      int p = (s->roller + k) % s->players;
      if (s->p[p].discard > 0) return p;
    }
    CW_FATAL("tideholm: a discard with nobody to discard");
  case TH_PH_REPLY: return s->offer_to;
  default: return s->turn;
  }
}
static int turn_cb(const void *st, void *u) { (void)u; return th_turn(st); }
static bool terminal_cb(const void *st, void *u) { (void)u; return ((const th_state *)st)->phase == TH_PH_OVER; }

static bool can_play(const th_state *s, int k) {
  const th_player *p = &s->p[s->turn];
  return !s->chart_played && k != TH_C_LANDMARK && p->charts[k] - p->fresh[k] > 0;
}
static bool any_free_path(const th_state *s) {
  for (int e = 0; e < G.ne; e++)
    if (th_path_ok(s, s->turn, e)) return true;
  return false;
}
static int bank_total(const th_state *s) { return s->bank[0] + s->bank[1] + s->bank[2] + s->bank[3] + s->bank[4]; }
static int deck_total(const th_state *s) { return s->deck[0] + s->deck[1] + s->deck[2] + s->deck[3] + s->deck[4]; }

static int list_moves(const th_state *s, bk_move *out, int cap, bool offers) {
  int n = 0, me = s->turn;
  const th_player *p = &s->p[me];
#define PUT(m) do { if (n >= cap) CW_FATAL("tideholm: more than %d moves", cap); out[n++] = (m); } while (0)
  switch (s->phase) {
  case TH_PH_SETUP_HAMLET:
    for (int v = 0; v < G.nv; v++)
      if (th_hamlet_ok(s, me, v, true)) PUT(th_mv(TH_MV_HAMLET, v, 0));
    break;
  case TH_PH_SETUP_PATH:
    for (int i = 0; i < 3; i++) {
      int e = G.v_edge[s->setup_vertex][i];
      if (e >= 0 && s->eowner[e] < 0 && th_edge_land(s, e)) PUT(th_mv(TH_MV_PATH, e, 0));
    }
    break;
  case TH_PH_ROLL:
    PUT(th_mv(TH_MV_ROLL, 0, 0));
    if (can_play(s, TH_C_PRIVATEER)) PUT(th_mv(TH_MV_PLAY, TH_C_PRIVATEER, 0));
    break;
  case TH_PH_DISCARD: {
    int who = th_turn(s);
    for (int r = 0; r < TH_RES; r++)
      if (s->p[who].res[r] > 0) PUT(th_mv(TH_MV_DISCARD, r, 0));
    break;
  }
  case TH_PH_CORSAIR:
    for (int c = 0; c < TH_CELLS; c++)
      if (th_land(s, c) && c != s->corsair) PUT(th_mv(TH_MV_CORSAIR, c, 0));
    break;
  case TH_PH_STEAL: {
    int8_t v[TH_MAX_PLAYERS];
    int nv = th_victims(s, me, s->corsair, v);
    for (int i = 0; i < nv; i++) PUT(th_mv(TH_MV_STEAL, v[i], 0));
    break;
  }
  case TH_PH_MAIN:
    if (p->towns_left > 0 && th_can_afford(s, me, TH_COST_TOWN))
      for (int v = 0; v < G.nv; v++)
        if (s->vowner[v] == me && s->vbuild[v] == TH_B_HAMLET) PUT(th_mv(TH_MV_TOWN, v, 0));
    if (p->hamlets_left > 0 && th_can_afford(s, me, TH_COST_HAMLET))
      for (int v = 0; v < G.nv; v++)
        if (th_hamlet_ok(s, me, v, false)) PUT(th_mv(TH_MV_HAMLET, v, 0));
    if (p->paths_left > 0 && th_can_afford(s, me, TH_COST_PATH))
      for (int e = 0; e < G.ne; e++)
        if (th_path_ok(s, me, e)) PUT(th_mv(TH_MV_PATH, e, 0));
    if (deck_total(s) > 0 && th_can_afford(s, me, TH_COST_CHART)) PUT(th_mv(TH_MV_BUY, 0, 0));
    for (int k = 0; k < TH_C_LANDMARK; k++)
      if (can_play(s, k)) PUT(th_mv(TH_MV_PLAY, k, 0));
    for (int a = 0; a < TH_RES; a++) {
      int ra = th_ratio(s, me, a);
      if (p->res[a] < ra) continue;
      for (int b = 0; b < TH_RES; b++)
        if (b != a && s->bank[b] > 0) PUT(th_mv(TH_MV_BANK, a, b));
    }
    if (offers) n += listed_offers(s, out + n, cap - n);
    PUT(th_mv(TH_MV_END, 0, 0));
    break;
  case TH_PH_REPLY:
    PUT(th_mv(TH_MV_ACCEPT, 0, 0));
    PUT(th_mv(TH_MV_DECLINE, 0, 0));
    break;
  case TH_PH_FREE_PATH:
    for (int e = 0; e < G.ne; e++)
      if (th_path_ok(s, me, e)) PUT(th_mv(TH_MV_PATH, e, 0));
    break;
  case TH_PH_PICK:
    for (int r = 0; r < TH_RES; r++)
      if (s->pick_kind == PICK_LEVY || s->bank[r] > 0) PUT(th_mv(TH_MV_PICK, r, 0));
    break;
  default: break;
  }
#undef PUT
  return n;
}
static int moves_cb(const void *st, bk_move *out, int cap, void *u) {
  (void)u;
  return list_moves(st, out, cap, true);
}

bool th_legal(const void *state, bk_move m, void *user) {
  (void)user;
  const th_state *s = state;
  if (th_mv_kind(m) == TH_MV_OFFER) return th_offer_ok(s, m);
  bk_move mv[BK_MAX_MOVES];
  int n = list_moves(s, mv, BK_MAX_MOVES, false);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}

static int outcomes_cb(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u, (void)cap;
  const th_state *s = st;
  int n = 0;
  if (s->phase == TH_PH_DICE)
    for (int sum = 2; sum <= 12; sum++) out[n] = th_mv(TH_MV_DICE, sum, 0), w[n++] = (uint32_t)(6 - (sum > 7 ? sum - 7 : 7 - sum));
  else if (s->phase == TH_PH_TAKE)
    for (int r = 0; r < TH_RES; r++) {
      int c = s->p[s->steal_from].res[r];
      if (c > 0) out[n] = th_mv(TH_MV_TAKEN, r, 0), w[n++] = (uint32_t)c;
    }
  else if (s->phase == TH_PH_DRAW)
    for (int k = 0; k < TH_CHARTS; k++)
      if (s->deck[k] > 0) out[n] = th_mv(TH_MV_CARD, k, 0), w[n++] = (uint32_t)s->deck[k];
  return n;
}

static void check_win(th_state *s) {
  if (s->phase == TH_PH_OVER || s->phase == TH_PH_SETUP_HAMLET || s->phase == TH_PH_SETUP_PATH) return;
  if (th_points(s, s->turn) >= TH_WIN) s->phase = TH_PH_OVER, s->winner = s->turn;
}

static void after_corsair(th_state *s) {
  int8_t v[TH_MAX_PLAYERS];
  int n = th_victims(s, s->turn, s->corsair, v);
  if (n == 0) s->phase = s->back_phase;
  else if (n == 1) s->steal_from = v[0], s->phase = TH_PH_TAKE;
  else s->phase = TH_PH_STEAL;
}

static void produce(th_state *s, int sum) {
  int demand[TH_RES][TH_MAX_PLAYERS];
  memset(demand, 0, sizeof demand);
  for (int c = 0; c < TH_CELLS; c++) {
    if (s->number[c] != sum || c == s->corsair) continue;
    int r = yield_of(s, c);
    if (r < 0) continue;
    for (int i = 0; i < 6; i++) {
      int v = G.cell_v[c][i];
      if (s->vowner[v] >= 0) demand[r][s->vowner[v]] += s->vbuild[v] == TH_B_TOWN ? 2 : 1;
    }
  }
  for (int r = 0; r < TH_RES; r++) {
    int total = 0, who = 0, takers = 0;
    for (int p = 0; p < s->players; p++)
      if (demand[r][p]) total += demand[r][p], who = p, takers++;
    if (!total) continue;
    if (total <= s->bank[r]) {
      for (int p = 0; p < s->players; p++) s->p[p].res[r] = (int8_t)(s->p[p].res[r] + demand[r][p]);
      s->bank[r] = (int8_t)(s->bank[r] - total);
    } else if (takers == 1) { /* one taker gets what is left */
      s->p[who].res[r] = (int8_t)(s->p[who].res[r] + s->bank[r]);
      s->bank[r] = 0;
    }
  }
}

static void end_turn(th_state *s) {
  th_player *p = &s->p[s->turn];
  memset(p->fresh, 0, sizeof p->fresh);
  s->chart_played = s->offers_made = s->declined = 0;
  s->last_offer_result = 0;
  s->turn = (int8_t)((s->turn + 1) % s->players);
  s->turns++;
  s->phase = TH_PH_ROLL;
  check_win(s);
  if (s->phase != TH_PH_OVER && s->turns >= TH_TURN_CAP) { /* the safety stop: most points, the first such seat */
    int best = 0;
    for (int q = 1; q < s->players; q++)
      if (th_points(s, q) > th_points(s, best)) best = q;
    s->phase = TH_PH_OVER, s->winner = (int8_t)best;
  }
}

static void place_path(th_state *s, int seat, int e) {
  s->eowner[e] = (int8_t)seat;
  s->p[seat].paths_left--;
  update_longest(s);
}

static void apply_cb(void *st, bk_move m, void *u) {
  (void)u;
  th_state *s = st;
  int k = th_mv_kind(m), a = th_mv_a(m), b = th_mv_b(m), me = s->turn;
  th_player *p = &s->p[me];
  if (k < TH_MV_DICE) s->moves++;
  switch (s->phase) {
  case TH_PH_SETUP_HAMLET: {
    if (k != TH_MV_HAMLET) break;
    s->vbuild[a] = TH_B_HAMLET, s->vowner[a] = (int8_t)me;
    p->hamlets_left--;
    s->setup_vertex = (int8_t)a;
    if (s->setup_step >= s->players) /* the second hamlet: a card from each land around it */
      for (int i = 0; i < 3; i++) {
        int c = G.v_cell[a][i];
        int r = c >= 0 ? yield_of(s, c) : -1;
        if (r >= 0 && s->bank[r] > 0) p->res[r]++, s->bank[r]--;
      }
    s->phase = TH_PH_SETUP_PATH;
    return;
  }
  case TH_PH_SETUP_PATH: {
    if (k != TH_MV_PATH) break;
    place_path(s, me, a);
    s->setup_step++;
    s->setup_vertex = -1;
    int n = s->players;
    if (s->setup_step >= 2 * n) s->turn = 0, s->phase = TH_PH_ROLL;
    else s->turn = (int8_t)(s->setup_step < n ? s->setup_step : 2 * n - 1 - s->setup_step), s->phase = TH_PH_SETUP_HAMLET;
    return;
  }
  case TH_PH_ROLL:
    if (k == TH_MV_ROLL) { s->phase = TH_PH_DICE; return; }
    break; /* a Privateer: below */
  case TH_PH_DICE: {
    s->dice = (int8_t)a;
    s->last_taken = -1;
    if (a != 7) { produce(s, a); s->phase = TH_PH_MAIN; return; }
    bool any = false;
    s->roller = (int8_t)me;
    for (int q = 0; q < s->players; q++) {
      int c = th_cards(s, q);
      s->p[q].discard = (int8_t)(c > TH_HAND_LIMIT ? c / 2 : 0);
      any |= c > TH_HAND_LIMIT;
    }
    s->back_phase = TH_PH_MAIN;
    s->phase = any ? TH_PH_DISCARD : TH_PH_CORSAIR;
    return;
  }
  case TH_PH_DISCARD: {
    int who = th_turn(s);
    s->p[who].res[a]--, s->bank[a]++, s->p[who].discard--;
    bool more = false;
    for (int q = 0; q < s->players; q++) more |= s->p[q].discard > 0;
    if (!more) s->phase = TH_PH_CORSAIR;
    return;
  }
  case TH_PH_CORSAIR:
    s->corsair = (int8_t)a;
    after_corsair(s);
    return;
  case TH_PH_STEAL:
    s->steal_from = (int8_t)a;
    s->phase = TH_PH_TAKE;
    return;
  case TH_PH_TAKE:
    s->p[s->steal_from].res[a]--, p->res[a]++;
    s->last_taken = (int8_t)a;
    s->phase = s->back_phase;
    check_win(s);
    return;
  case TH_PH_DRAW:
    s->deck[a]--, p->charts[a]++, p->fresh[a]++;
    s->phase = TH_PH_MAIN;
    check_win(s);
    return;
  case TH_PH_REPLY: {
    int to = s->offer_to;
    if (k == TH_MV_ACCEPT) {
      for (int r = 0; r < TH_RES; r++) {
        p->res[r] = (int8_t)(p->res[r] - s->offer_give[r] + s->offer_get[r]);
        s->p[to].res[r] = (int8_t)(s->p[to].res[r] + s->offer_give[r] - s->offer_get[r]);
      }
      s->last_offer_result = 1;
    } else {
      s->declined = (int8_t)(s->declined | 1 << to);
      s->last_offer_result = 2;
    }
    s->phase = TH_PH_MAIN;
    return;
  }
  case TH_PH_FREE_PATH:
    place_path(s, me, a);
    if (--s->free_paths <= 0 || p->paths_left <= 0 || !any_free_path(s)) s->free_paths = 0, s->phase = TH_PH_MAIN;
    check_win(s);
    return;
  case TH_PH_PICK:
    if (s->pick_kind == PICK_LEVY) {
      for (int q = 0; q < s->players; q++)
        if (q != me) p->res[a] = (int8_t)(p->res[a] + s->p[q].res[a]), s->p[q].res[a] = 0;
      s->picks = 0;
    } else {
      p->res[a]++, s->bank[a]--;
      s->picks--;
    }
    if (s->picks <= 0 || bank_total(s) == 0) s->picks = 0, s->pick_kind = 0, s->phase = TH_PH_MAIN;
    return;
  case TH_PH_MAIN: break;
  default: CW_FATAL("tideholm: a move (kind %d) in phase %d", k, s->phase);
  }
  /* the main phase (and a Privateer before the roll) */
  switch (k) {
  case TH_MV_TOWN:
    pay(s, me, TH_COST_TOWN);
    s->vbuild[a] = TH_B_TOWN;
    p->towns_left--, p->hamlets_left++;
    break;
  case TH_MV_HAMLET:
    pay(s, me, TH_COST_HAMLET);
    s->vbuild[a] = TH_B_HAMLET, s->vowner[a] = (int8_t)me;
    p->hamlets_left--;
    update_longest(s); /* a hamlet may cut a rival's run */
    break;
  case TH_MV_PATH:
    pay(s, me, TH_COST_PATH);
    place_path(s, me, a);
    break;
  case TH_MV_BUY:
    pay(s, me, TH_COST_CHART);
    s->phase = TH_PH_DRAW;
    return;
  case TH_MV_PLAY:
    p->charts[a]--;
    s->chart_played = 1;
    switch (a) {
    case TH_C_PRIVATEER:
      p->played_privateers++;
      if (p->played_privateers >= TH_FLEET_MIN && (s->fleet < 0 || p->played_privateers > s->p[s->fleet].played_privateers)) s->fleet = (int8_t)me;
      s->back_phase = s->phase == TH_PH_ROLL ? TH_PH_ROLL : TH_PH_MAIN;
      s->phase = TH_PH_CORSAIR;
      break;
    case TH_C_CAUSEWAY:
      s->free_paths = (int8_t)(p->paths_left < TH_CHART_DEFS[a].free_paths ? p->paths_left : TH_CHART_DEFS[a].free_paths);
      s->phase = s->free_paths > 0 && any_free_path(s) ? TH_PH_FREE_PATH : TH_PH_MAIN;
      if (s->phase == TH_PH_MAIN) s->free_paths = 0;
      break;
    case TH_C_BOUNTY:
      s->picks = TH_CHART_DEFS[a].picks, s->pick_kind = PICK_BOUNTY;
      s->phase = bank_total(s) > 0 ? TH_PH_PICK : TH_PH_MAIN;
      break;
    case TH_C_LEVY:
      s->picks = 1, s->pick_kind = PICK_LEVY;
      s->phase = TH_PH_PICK;
      break;
    default: CW_FATAL("tideholm: play chart %d", a);
    }
    break;
  case TH_MV_BANK: {
    int ra = th_ratio(s, me, a);
    p->res[a] = (int8_t)(p->res[a] - ra), s->bank[a] = (int8_t)(s->bank[a] + ra);
    p->res[b]++, s->bank[b]--;
    break;
  }
  case TH_MV_OFFER:
    s->offer_to = (int8_t)a;
    th_offer_parts(m, s->offer_give, s->offer_get);
    s->offers_made++;
    s->last_offer_result = 0;
    s->phase = TH_PH_REPLY;
    return;
  case TH_MV_END: end_turn(s); return;
  default: CW_FATAL("tideholm: move kind %d in the main phase", k);
  }
  check_win(s);
}

/* ── evaluation ── */
/* is there a corner the seat could build a hamlet on now (cost aside)? */
static bool frontier_spot(const th_state *s, int seat) {
  for (int e = 0; e < G.ne; e++) {
    if (s->eowner[e] != seat) continue;
    for (int k = 0; k < 2; k++)
      if (th_hamlet_ok(s, seat, G.e_v[e][k], false)) return true;
  }
  return false;
}
static float spot_pips(const th_state *s, int v) {
  float p = 0;
  for (int i = 0; i < 3; i++) {
    int c = G.v_cell[v][i];
    if (c >= 0 && yield_of(s, c) >= 0) p += (float)th_pips(s->number[c]);
  }
  return p;
}

float th_seat_value(const th_state *s, int seat) {
  const th_player *p = &s->p[seat];
  float prod[TH_RES] = { 0 };
  for (int v = 0; v < G.nv; v++) {
    if (s->vowner[v] != seat) continue;
    float mult = s->vbuild[v] == TH_B_TOWN ? 2.0f : 1.0f;
    for (int i = 0; i < 3; i++) {
      int c = G.v_cell[v][i];
      int r = c >= 0 ? yield_of(s, c) : -1;
      if (r < 0) continue;
      float pip = (float)th_pips(s->number[c]);
      if (c == s->corsair) pip *= 0.4f;
      prod[r] += pip * mult;
    }
  }
  float prodv = 0;
  int distinct = 0;
  for (int r = 0; r < TH_RES; r++) {
    prodv += prod[r];
    distinct += prod[r] > 0;
    int ra = th_ratio(s, seat, r);
    if (ra < 4) prodv += prod[r] * (ra == 2 ? 0.25f : 0.1f);
  }
  prodv += 1.2f * (float)distinct;
  float hand = 0;
  int cards = 0;
  for (int r = 0; r < TH_RES; r++) {
    int c = p->res[r];
    cards += c;
    hand += c <= 3 ? (float)c : 3.0f + 0.4f * (float)(c - 3);
  }
  if (cards > TH_HAND_LIMIT) hand -= 0.7f * (float)(cards - TH_HAND_LIMIT);
  float v = 10.0f * (float)th_points(s, seat) + 0.85f * prodv + hand;
  /* builds within reach */
  bool spot = p->hamlets_left > 0 && frontier_spot(s, seat);
  if (spot && th_can_afford(s, seat, TH_COST_HAMLET)) v += 2.5f;
  if (p->towns_left > 0 && p->hamlets_left < TH_HAMLETS && th_can_afford(s, seat, TH_COST_TOWN)) v += 3.0f;
  if (th_can_afford(s, seat, TH_COST_CHART)) v += 0.6f;
  /* room to grow: the best open corners at the end of the seat's paths, and one path further */
  if (p->hamlets_left > 0) {
    float best = 0, next = 0, far = 0;
    for (int e = 0; e < G.ne; e++) {
      if (s->eowner[e] != seat) continue;
      for (int k = 0; k < 2; k++) {
        int w = G.e_v[e][k];
        if (s->vowner[w] >= 0 && s->vowner[w] != seat) continue;
        if (th_hamlet_ok(s, seat, w, false)) {
          float sp = spot_pips(s, w);
          if (sp > best) next = best, best = sp;
          else if (sp > next) next = sp;
        } else if (s->vowner[w] < 0 && p->paths_left > 0) {
          for (int i = 0; i < 3; i++) {
            int x = G.v_nbr[w][i], ex = G.v_edge[w][i];
            if (x < 0 || s->eowner[ex] >= 0 || !th_hamlet_ok(s, seat, x, true)) continue;
            float sp = spot_pips(s, x);
            if (sp > far) far = sp;
          }
        }
      }
    }
    v += 0.35f * best + 0.15f * next + 0.12f * far;
  }
  /* charts in hand, the run of paths, the fleet */
  static const float CHART_V[TH_CHARTS] = { 1.4f, 2.2f, 2.4f, 2.4f, 0 };
  for (int k = 0; k < TH_CHARTS; k++) v += CHART_V[k] * (float)p->charts[k];
  v += 0.25f * (float)(p->path_len > 7 ? 7 : p->path_len);
  if (s->longest != seat && p->path_len >= 4) {
    int top = s->longest >= 0 ? s->p[s->longest].path_len : 4;
    if (p->path_len >= top) v += 2.0f;
  }
  v += 0.8f * (float)(p->played_privateers > 4 ? 4 : p->played_privateers);
  return v;
}

static void evaluate_cb(const void *st, float score[CW_SEARCH_MAX_PLAYERS], void *u) {
  (void)u;
  const th_state *s = st;
  int n = s->players;
  if (s->phase == TH_PH_OVER) {
    for (int i = 0; i < n; i++)
      score[i] = i == s->winner ? BK_WIN - (float)s->moves : BK_LOSS + (float)th_points(s, i);
    return;
  }
  float v[TH_MAX_PLAYERS];
  for (int i = 0; i < n; i++) v[i] = th_seat_value(s, i);
  for (int i = 0; i < n; i++) {
    float best = -1e30f;
    for (int j = 0; j < n; j++)
      if (j != i && v[j] > best) best = v[j];
    score[i] = v[i] - 0.5f * best;
  }
}

/* move ordering for minimax: builds first, then charts and trades, the end last */
static float priority_cb(const void *st, bk_move m, void *u) {
  (void)st, (void)u;
  switch (th_mv_kind(m)) {
  case TH_MV_TOWN: return 9;
  case TH_MV_HAMLET: return 8;
  case TH_MV_BUY: return 6;
  case TH_MV_PLAY: return 5;
  case TH_MV_PATH: return 4;
  case TH_MV_OFFER: return 3;
  case TH_MV_BANK: return 2;
  default: return 0;
  }
}

const bk_game TH_RULES[TH_MAX_PLAYERS + 1] = {
  [3] = { .players = 3, .state_size = sizeof(th_state), .moves = moves_cb, .apply = apply_cb, .turn = turn_cb,
          .terminal = terminal_cb, .evaluate = evaluate_cb, .priority = priority_cb, .outcomes = outcomes_cb },
  [4] = { .players = 4, .state_size = sizeof(th_state), .moves = moves_cb, .apply = apply_cb, .turn = turn_cb,
          .terminal = terminal_cb, .evaluate = evaluate_cb, .priority = priority_cb, .outcomes = outcomes_cb },
};

void th_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->tt_entries = 1 << 14;
  if (level <= 0) o->max_depth = 1, o->max_nodes = 4000, o->mistake = 0.3f, o->mistake_spread = 4;
  else if (level == 1) o->max_depth = 2, o->max_nodes = 25000, o->mistake = 0.06f, o->mistake_spread = 2;
  else o->max_depth = 4, o->max_nodes = 200000, o->mistake = 0;
}

float th_move_value(const th_state *s, bk_move m) {
  int k = th_mv_kind(m);
  /* the change in the mover's value (the CPU's evaluate), so ending the turn (0) beats a move that makes things worse */
  if (k == TH_MV_ROLL) return 1000;
  if (k == TH_MV_END) return 0;
  if (k == TH_MV_BUY) return 1;
  if (k == TH_MV_OFFER) return -1; /* offers are the person's own idea */
  int seat = th_turn(s);
  float now[CW_SEARCH_MAX_PLAYERS], sc[CW_SEARCH_MAX_PLAYERS];
  evaluate_cb(s, now, NULL);
  th_state t = *s;
  apply_cb(&t, m, NULL);
  evaluate_cb(&t, sc, NULL);
  return sc[seat] - now[seat];
}

void th_move_label(const th_state *s, bk_move m, char *buf, int cap) {
  (void)s;
  int k = th_mv_kind(m), a = th_mv_a(m), b = th_mv_b(m);
  switch (k) {
  case TH_MV_HAMLET: snprintf(buf, (size_t)cap, "hamlet at %d", a); break;
  case TH_MV_PATH: snprintf(buf, (size_t)cap, "path at %d", a); break;
  case TH_MV_TOWN: snprintf(buf, (size_t)cap, "town at %d", a); break;
  case TH_MV_ROLL: snprintf(buf, (size_t)cap, "roll"); break;
  case TH_MV_END: snprintf(buf, (size_t)cap, "end"); break;
  case TH_MV_BUY: snprintf(buf, (size_t)cap, "draw a chart"); break;
  case TH_MV_PLAY: snprintf(buf, (size_t)cap, "play %s", TH_CHART_NAMES[a]); break;
  case TH_MV_BANK: snprintf(buf, (size_t)cap, "bank %s for %s", TH_RES_NAMES[a], TH_RES_NAMES[b]); break;
  case TH_MV_OFFER: snprintf(buf, (size_t)cap, "offer to %d", a); break;
  case TH_MV_ACCEPT: snprintf(buf, (size_t)cap, "accept"); break;
  case TH_MV_DECLINE: snprintf(buf, (size_t)cap, "decline"); break;
  case TH_MV_DISCARD: snprintf(buf, (size_t)cap, "give back %s", TH_RES_NAMES[a]); break;
  case TH_MV_CORSAIR: snprintf(buf, (size_t)cap, "corsair to %d", a); break;
  case TH_MV_STEAL: snprintf(buf, (size_t)cap, "take from %d", a); break;
  case TH_MV_PICK: snprintf(buf, (size_t)cap, "pick %s", TH_RES_NAMES[a]); break;
  default: snprintf(buf, (size_t)cap, "move %d %d %d", k, a, b); break;
  }
}

float th_newcomer_bonus(const th_state *s, int seat, bk_move m, const bool done[TH_MV_KINDS]) {
  int k = th_mv_kind(m), a = th_mv_a(m);
  float v = 0;
  if (k > 0 && k < TH_MV_KINDS && !done[k] && k != TH_MV_END) v += 100;
  /* the kinds that need the table to come round: a corsair beside two players (a choice of whom to take from), charts
   * that pick cards, a full hand when a 7 may come */
  if (k == TH_MV_CORSAIR && !done[TH_MV_STEAL]) {
    int8_t vic[TH_MAX_PLAYERS];
    if (th_victims(s, seat, a, vic) >= 2) v += 60;
  }
  if (k == TH_MV_BUY && done[TH_MV_BUY] && !done[TH_MV_PICK]) v += done[TH_MV_TOWN] ? 90 : 15; /* a town first, then charts until one picks cards */
  if (k == TH_MV_BANK && !done[TH_MV_TOWN] && (th_mv_b(m) == TH_R_SALT || th_mv_b(m) == TH_R_BASALT) &&
      s->p[seat].res[th_mv_b(m)] < TH_COST_TOWN[th_mv_b(m)] && s->p[seat].hamlets_left < TH_HAMLETS &&
      s->p[seat].res[th_mv_a(m)] - th_ratio(s, seat, th_mv_a(m)) >= TH_COST_TOWN[th_mv_a(m)])
    v += 80;
  if (k == TH_MV_PLAY && (a == TH_C_BOUNTY || a == TH_C_LEVY) && !done[TH_MV_PICK]) v += 120;
  if (k == TH_MV_END && !done[TH_MV_DISCARD] && th_cards(s, seat) >= 6 && th_cards(s, seat) <= 9) v += 60; /* hold the cards */
  return v;
}
