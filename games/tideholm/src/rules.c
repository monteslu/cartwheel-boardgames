/* Tideholm rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_pieces.h"

const char *const TH_RES_NAMES[TH_RES] = { "Timber", "Clay", "Kelp", "Salt", "Basalt" };
const char *const TH_TERRAIN_NAMES[8] = { "Sea", "Pinewood", "Clay pits", "Kelp shallows", "Salt flats", "Basalt cliffs", "Dunes", "Open water" };
const char *const TH_CHART_NAMES[TH_CHARTS] = { "Privateer", "Causeway", "Bounty", "Levy", "Landmark" };
const th_chart_def TH_CHART_DEFS[TH_CHARTS] = {
  [TH_C_PRIVATEER] = { .corsair = 1 },
  [TH_C_CAUSEWAY] = { .free_paths = 2 },
  [TH_C_BOUNTY] = { .picks = 2 },
  [TH_C_LEVY] = { .levy = 1 },
  [TH_C_LANDMARK] = { .points = 1 },
};
void th_chart_rule(int k, bool sea, char *buf, size_t cap) {
  const th_chart_def *d = &TH_CHART_DEFS[k];
  if (d->corsair && sea)
    snprintf(buf, cap, "Sail the corsair or the pirate on, take a random card from a player there; %d played: Largest Fleet, %d points",
             TH_FLEET_MIN, TH_FLEET_POINTS);
  else if (d->corsair)
    snprintf(buf, cap, "Sail the corsair to a new land, take a random card from a player there; %d played: Largest Fleet, %d points", TH_FLEET_MIN,
             TH_FLEET_POINTS);
  else if (d->free_paths && sea) snprintf(buf, cap, "Lay %d paths or ships free, in any mix", d->free_paths);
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
const int8_t TH_COST_SHIP[TH_RES] = { 1, 0, 1, 0, 0 };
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
int th_cell_at(int q, int r) {
  th_geometry();
  return cell_at(q, r);
}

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

void th_ship_xz(const th_state *s, int e, float *x, float *z, float *yaw) {
  th_edge_xz(e, x, z, yaw);
  int c0 = G.e_cell[e][0], c1 = G.e_cell[e][1];
  bool l0 = th_land(s, c0), l1 = th_land(s, c1);
  if (l0 == l1) return;
  float cx, cz;
  th_cell_xz(l0 ? c1 : c0, &cx, &cz); /* out toward the sea cell's middle */
  float dx = cx - *x, dz = cz - *z, l = sqrtf(dx * dx + dz * dz);
  *x += dx / l * 0.34f, *z += dz / l * 0.34f;
}

/* ── small rules helpers ── */
int th_pips(int number) { return number < 2 || number > 12 || number == 7 ? 0 : 6 - (number > 7 ? number - 7 : 7 - number); }
bool th_land(const th_state *s, int cell) { return cell >= 0 && s->terrain[cell] >= 1 && s->terrain[cell] <= TH_T_DUNES; }
bool th_sea(const th_state *s, int cell) { return cell >= 0 && s->terrain[cell] == TH_T_SEA; }
static bool on_board(const th_state *s, int cell) { return cell >= 0 && s->terrain[cell] != TH_T_OFF; }
bool th_sea_map(const th_state *s) { return TH_MAP_DEFS[s->map].sea; }
int th_win(const th_state *s) { return TH_MAP_DEFS[s->map].win; }
bool th_kind_in_play(const th_state *s, int k) { return th_sea_map(s) || (k != TH_MV_SHIP && k != TH_MV_SAIL && k != TH_MV_PIRATE); }
bool th_edge_sea(const th_state *s, int e) {
  int a = G.e_cell[e][0], b = G.e_cell[e][1];
  return on_board(s, a) && on_board(s, b) && (th_sea(s, a) || th_sea(s, b));
}
int th_vertex_isle(const th_state *s, int v) {
  for (int i = 0; i < 3; i++) {
    int c = G.v_cell[v][i];
    if (c >= 0 && s->isle[c] >= 0) return s->isle[c];
  }
  return -1;
}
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
  return pts + p->bonus;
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
  if (setup) return !TH_MAP_DEFS[s->map].home_only || th_vertex_isle(s, v) == 0;
  for (int i = 0; i < 3; i++) {
    int e = G.v_edge[v][i];
    if (e >= 0 && s->eowner[e] == seat) return true; /* a path or a ship of the seat's reaches it */
  }
  return false;
}
bool th_path_ok(const th_state *s, int seat, int e) {
  if (e < 0 || e >= G.ne || s->eowner[e] >= 0 || !th_edge_land(s, e)) return false;
  for (int k = 0; k < 2; k++) {
    int v = G.e_v[e][k];
    if (s->vowner[v] == seat) return true;
    if (s->vowner[v] >= 0) continue; /* another's building blocks the way through */
    for (int i = 0; i < 3; i++) { /* a path joins a path; a ship only through the seat's own building (above) */
      int e2 = G.v_edge[v][i];
      if (e2 >= 0 && e2 != e && s->eowner[e2] == seat && !s->ship[e2]) return true;
    }
  }
  return false;
}
static bool pirate_side(const th_state *s, int e) { return s->pirate >= 0 && (G.e_cell[e][0] == s->pirate || G.e_cell[e][1] == s->pirate); }
bool th_ship_ok(const th_state *s, int seat, int e, int skip) {
  if (e < 0 || e >= G.ne || e == skip || s->eowner[e] >= 0 || !th_sea_map(s) || !th_edge_sea(s, e) || pirate_side(s, e)) return false;
  for (int k = 0; k < 2; k++) {
    int v = G.e_v[e][k];
    if (s->vowner[v] == seat) return true;
    if (s->vowner[v] >= 0) continue;
    for (int i = 0; i < 3; i++) {
      int e2 = G.v_edge[v][i];
      if (e2 >= 0 && e2 != e && e2 != skip && s->eowner[e2] == seat && s->ship[e2]) return true;
    }
  }
  return false;
}
/* an end of the seat's ship line: no building of the seat's there and no other ship of the seat's */
static bool open_end(const th_state *s, int seat, int e, int v) {
  if (s->vowner[v] == seat) return false;
  for (int i = 0; i < 3; i++) {
    int e2 = G.v_edge[v][i];
    if (e2 >= 0 && e2 != e && s->eowner[e2] == seat && s->ship[e2]) return false;
  }
  return true;
}
bool th_ship_movable(const th_state *s, int seat, int e) {
  if (e < 0 || e >= G.ne || s->eowner[e] != seat || s->ship[e] != 1 || pirate_side(s, e)) return false;
  return open_end(s, seat, e, G.e_v[e][0]) || open_end(s, seat, e, G.e_v[e][1]);
}
int th_bonus_at(const th_state *s, int seat, int v) {
  const th_map *m = &TH_MAP_DEFS[s->map];
  int i = th_vertex_isle(s, v);
  if (!m->sea || m->bonus == TH_BONUS_NONE || i < 0) return 0;
  const th_player *p = &s->p[seat];
  if (((p->home | p->isles) >> i) & 1) return 0;
  if (m->bonus == TH_BONUS_ONCE) return p->isles ? 0 : 1;
  return p->isles ? 2 : 1;
}
void th_bonus_rule(int map, char *buf, size_t cap) {
  const th_map *m = &TH_MAP_DEFS[map];
  if (m->bonus == TH_BONUS_ONCE)
    snprintf(buf, cap, "First hamlet on an island foreign to you: 1 bonus point, once in all");
  else if (m->bonus == TH_BONUS_GROW)
    snprintf(buf, cap, "First hamlet on each island foreign to you: 1 bonus point for the first such island, 2 for each after");
  else snprintf(buf, cap, "No island bonus");
}

/* the longest trail of the seat's paths and ships, not passing through another's building; a path and a ship meet
 * only at the seat's own building (kind: the kind of side the trail came in by, -1 at the start) */
static int walk(const th_state *s, int seat, int v, uint8_t *used, int depth, int kind) {
  if (depth > 0 && s->vowner[v] >= 0 && s->vowner[v] != seat) return 0;
  int best = 0;
  for (int i = 0; i < 3; i++) {
    int e = G.v_edge[v][i];
    if (e < 0 || used[e] || s->eowner[e] != seat) continue;
    int k = s->ship[e] ? 1 : 0;
    if (kind >= 0 && k != kind && s->vowner[v] != seat) continue;
    used[e] = 1;
    int len = 1 + walk(s, seat, G.v_nbr[v][i], used, depth + 1, k);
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
    int l = walk(s, seat, v, used, 0, -1);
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
  bool sea = th_sea(s, cell);
  for (int i = 0; i < 6; i++) {
    int o = sea ? (s->ship[G.cell_e[cell][i]] ? s->eowner[G.cell_e[cell][i]] : -1) : s->vowner[G.cell_v[cell][i]];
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

static int ring_of(int c) { return (abs(G.cell_q[c]) + abs(G.cell_r[c]) + abs(G.cell_q[c] + G.cell_r[c])) / 2; }
/* a home map's board: the cells within `rings` of the centre are sea, the rest off the board */
static void board_rings(th_state *s, int rings) {
  for (int c = 0; c < TH_CELLS; c++) s->terrain[c] = ring_of(c) <= rings ? TH_T_SEA : TH_T_OFF, s->isle[c] = -1;
}

static void grow_island(th_state *s, cw_rng *rng) {
  board_rings(s, 3);
  int centre = cell_at(0, 0), land = 1;
  s->terrain[centre] = 255;
  while (land < TH_LAND) {
    int cand[TH_CELLS], w[TH_CELLS], nc = 0, total = 0;
    for (int c = 0; c < TH_CELLS; c++) {
      if (s->terrain[c] != TH_T_SEA) continue;
      int nb = 0;
      for (int d = 0; d < 6; d++) {
        int o = cell_nbr(c, d);
        nb += o >= 0 && s->terrain[o] == 255;
      }
      if (!nb) continue;
      int wt = nb * nb * nb + (ring_of(c) < 3 ? 2 : 0); /* compact, a little more often inside the outer ring */
      cand[nc] = c, w[nc] = wt, total += wt, nc++;
    }
    int pick = cw_rng_int(rng, 0, total - 1), i = 0;
    while (pick >= w[i]) pick -= w[i], i++;
    s->terrain[cand[i]] = 255, land++;
  }
  for (int c = 0; c < TH_CELLS; c++)
    if (s->terrain[c] == 255) s->isle[c] = 0;
}

/* every coastal side: land one hand, sea on the board the other (a home map's open water past the board counts as sea:
 * it is drawn as sea, and no ship sails there) */
static bool landish(const th_state *s, int c) { return c >= 0 && (s->terrain[c] == 255 || th_land(s, c)); }
static int coast_sides(const th_state *s, int *out, int cap) {
  int n = 0;
  for (int e = 0; e < G.ne && n < cap; e++) {
    int a = G.e_cell[e][0], b = G.e_cell[e][1];
    if (a < 0 || b < 0) continue;
    bool sea_ok = s->terrain[a] == TH_T_SEA || s->terrain[b] == TH_T_SEA || !TH_MAP_DEFS[s->map].sea;
    if (landish(s, a) != landish(s, b) && sea_ok) out[n++] = e;
  }
  return n;
}
/* the wild coast's harbour slots: every coastal side, in a random order */
static int wild_slots(const th_state *s, cw_rng *rng, int *coast, int cap) {
  int nc = coast_sides(s, coast, cap);
  for (int i = nc - 1; i > 0; i--) {
    int j = cw_rng_int(rng, 0, i), t = coast[i];
    coast[i] = coast[j], coast[j] = t;
  }
  return nc;
}
/* the classic island: the 19 cells within two steps of the centre (rows of 3, 4, 5, 4 and 3) */
static void classic_land(th_state *s, cw_rng *rng) {
  (void)rng;
  board_rings(s, 3);
  for (int c = 0; c < TH_CELLS; c++)
    if (ring_of(c) <= 2) s->terrain[c] = 255, s->isle[c] = 0;
}
/* its harbours: the 30 coastal sides walked round the coast, nine taken at even steps (every third or fourth side) */
static int classic_slots(const th_state *s, cw_rng *rng, int *out, int cap) {
  (void)rng;
  /* round the coast by angle, in exact integer arithmetic (the corners' doubled coordinates; the same on every host) */
  int coast[TH_MAXE], mx[TH_MAXE], mz[TH_MAXE];
  int nc = coast_sides(s, coast, TH_MAXE);
  for (int i = 0; i < nc; i++) {
    int e = coast[i];
    mx[i] = G.vx2[G.e_v[e][0]] + G.vx2[G.e_v[e][1]], mz[i] = G.vz2[G.e_v[e][0]] + G.vz2[G.e_v[e][1]];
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

/* a sea map laid out from its rows of text (rules.h) */
static void rows_land(th_state *s, const th_map *m) {
  for (int c = 0; c < TH_CELLS; c++) s->terrain[c] = TH_T_OFF, s->isle[c] = -1;
  for (int r = -3; r <= 3; r++) {
    const char *row = m->rows[r + 3];
    if (!row || strlen(row) != 13) CW_FATAL("tideholm: map %s row %d is not 13 columns", m->key, r);
    for (int x = -6; x <= 6; x++) {
      char ch = row[x + 6];
      if (((x - r) % 2 + 2) % 2) {
        if (ch != ' ') CW_FATAL("tideholm: map %s row %d column %d is between cells ('%c')", m->key, r, x, ch);
        continue;
      }
      int c = cell_at((x - r) / 2, r);
      if (c < 0) CW_FATAL("tideholm: map %s row %d column %d is off the geometry", m->key, r, x);
      if (ch == '~') s->terrain[c] = TH_T_SEA;
      else if (ch == 'P') s->terrain[c] = TH_T_SEA, s->pirate = (int8_t)c;
      else if (ch == 'D') s->terrain[c] = TH_T_DUNES;
      else if (ch >= '0' && ch < '0' + TH_ISLES) s->terrain[c] = 255, s->isle[c] = (int8_t)(ch - '0');
      else CW_FATAL("tideholm: map %s row %d column %d: '%c'", m->key, r, x, ch);
    }
  }
}
/* the data slots: a land cell's side toward the sea */
static int data_slots(const th_state *s, const th_map *m, int *out, int cap) {
  static const char *const SIDES[6] = { "E", "SE", "SW", "W", "NW", "NE" };
  int n = 0;
  for (int i = 0; i < m->nslots && n < cap; i++) {
    const th_slot *sl = &m->slots[i];
    int c = cell_at((sl->x - sl->r) / 2, sl->r), d = -1;
    for (int k = 0; k < 6; k++)
      if (!strcmp(SIDES[k], sl->side)) d = k;
    if (c < 0 || d < 0 || ((sl->x - sl->r) & 1)) CW_FATAL("tideholm: map %s harbour slot %d is no cell side", m->key, i);
    int e = G.cell_e[c][d], o = G.e_cell[e][0] == c ? G.e_cell[e][1] : G.e_cell[e][0];
    if (s->isle[c] < 0 && s->terrain[c] != 255 && !th_land(s, c)) CW_FATAL("tideholm: map %s harbour slot %d is not on land", m->key, i);
    if (o < 0 || s->terrain[o] != TH_T_SEA) CW_FATAL("tideholm: map %s harbour slot %d does not face the sea", m->key, i);
    out[n++] = e;
  }
  return n;
}

/* scattered islands: four islands of 7, 6, 5 and 5 cells grown at random on the seven rows, never touching each other */
static void scattered_land(th_state *s, cw_rng *rng) {
  static const int SIZE[4] = { 7, 6, 5, 5 };
  int board[TH_CELLS], nb = 0;
  for (int c = 0; c < TH_CELLS; c++)
    if (s->terrain[c] == TH_T_SEA) board[nb++] = c;
  for (int attempt = 0;; attempt++) {
    if (attempt > 2000) CW_FATAL("tideholm: no scattered islands fit");
    for (int i = 0; i < nb; i++) s->terrain[board[i]] = TH_T_SEA, s->isle[board[i]] = -1;
    bool ok = true;
    for (int is = 0; is < 4 && ok; is++) {
      for (int n = 0; n < SIZE[is] && ok; n++) {
        int cand[TH_CELLS], w[TH_CELLS], nc = 0, total = 0;
        for (int i = 0; i < nb; i++) {
          int c = board[i], own = 0, other = 0;
          if (s->terrain[c] != TH_T_SEA) continue;
          for (int d = 0; d < 6; d++) {
            int o = cell_nbr(c, d);
            if (o < 0 || s->terrain[o] != 255) continue;
            if (s->isle[o] == is) own++;
            else other++;
          }
          if (other || (n > 0 && !own)) continue;
          int wt = n == 0 ? 1 : own * own * own;
          cand[nc] = c, w[nc] = wt, total += wt, nc++;
        }
        if (!nc) { ok = false; break; }
        int pick = cw_rng_int(rng, 0, total - 1), i = 0;
        while (pick >= w[i]) pick -= w[i], i++;
        s->terrain[cand[i]] = 255, s->isle[cand[i]] = (int8_t)is;
      }
    }
    if (!ok) continue;
    /* the pirate: a sea cell with no land beside it, chosen at random */
    int open[TH_CELLS], no = 0;
    for (int i = 0; i < nb; i++) {
      int c = board[i], land = 0;
      if (s->terrain[c] != TH_T_SEA) continue;
      for (int d = 0; d < 6; d++) land += cell_nbr(c, d) >= 0 && s->terrain[cell_nbr(c, d)] == 255;
      if (!land) open[no++] = c;
    }
    if (!no) continue;
    s->pirate = (int8_t)open[cw_rng_int(rng, 0, no - 1)];
    return;
  }
}
static int scattered_slots(const th_state *s, cw_rng *rng, int *out, int cap) { return wild_slots(s, rng, out, cap); }

/* ── the maps' data ── */
#define HOME_POOL "ttttccckkkkssssbbbd"
#define HOME_TOKENS "2 3 3 4 4 5 5 6 6 8 8 9 9 10 10 11 11 12"
static const th_slot OUTER_SLOTS[] = { { -2, -4, "NW" }, { -2, 0, "NE" }, { -1, 1, "E" },  { 2, 0, "SE" }, { 2, -4, "SW" },
                                       { -1, -5, "NW" }, { 1, -5, "SW" }, { -2, 4, "W" }, { 2, 4, "W" } };
static const th_slot CROSS_SLOTS[] = { { -1, -3, "SW" }, { -2, -2, "E" }, { -3, 3, "W" }, { -1, 3, "W" }, { -1, 5, "SW" },
                                       { 1, -3, "E" },   { 2, -2, "E" },  { 1, 3, "NW" }, { 2, 4, "E" } };
static const th_slot SALT_SLOTS[] = { { -2, -4, "NW" }, { -2, 2, "NE" }, { -1, 3, "E" }, { 0, 2, "E" }, { 0, -4, "W" },
                                      { 1, -3, "SW" },  { 2, -2, "SE" }, { 2, 4, "NE" }, { -2, 6, "W" } };
const th_map TH_MAP_DEFS[TH_MAPS] = {
  [TH_MAP_WILD] = { "wild", "Wild coast", "a coast grown at random each game", grow_island, wild_slots, .pool = { HOME_POOL }, .tokens = { HOME_TOKENS },
                    .win = TH_WIN },
  [TH_MAP_CLASSIC] = { "classic", "Classic", "the large hexagon in rows of 3, 4, 5, 4 and 3", classic_land, classic_slots, .pool = { HOME_POOL },
                       .tokens = { HOME_TOKENS }, .win = TH_WIN },
  [TH_MAP_OUTER] = { "outer", "Outer Isles", "a home island and three small isles out past the sound", NULL, NULL,
                     .rows = { " ~ ~ ~ ~ 1 1 ",
                               "~ 0 0 0 ~ 1 1",
                               " 0 0 0 0 ~ ~ ",
                               "0 0 0 0 0 P 2",
                               " 0 0 0 0 ~ ~ ",
                               "~ 0 0 0 ~ 3 ~",
                               " ~ ~ ~ ~ 3 3 " },
                     .pool = { HOME_POOL, "tckssbbb" }, .tokens = { HOME_TOKENS, "2 3 4 5 8 9 10 11" }, .pool_of = { 0, 1, 1, 1 },
                     .slots = OUTER_SLOTS, .nslots = 9, .sea = true, .win = 13, .bonus = TH_BONUS_ONCE, .home_only = true },
  [TH_MAP_CROSS] = { "cross", "Crosswater", "four islands round a cross of open water; start on any one or two", NULL, NULL,
                     .rows = { " 0 0 ~ ~ 1 ~ ",
                               "0 0 0 ~ 1 1 1",
                               " ~ 0 ~ ~ 1 1 ",
                               "~ ~ ~ P ~ ~ ~",
                               " 2 2 ~ ~ 3 ~ ",
                               "2 2 2 ~ 3 3 ~",
                               " ~ 2 ~ ~ 3 3 " },
                     .pool = { "tcksbd", "tckksb", "tcksbd", "tcksb" },
                     .tokens = { "4 5 6 9 11", "2 3 8 9 10 12", "3 4 8 10 11", "4 5 6 9 10" }, .pool_of = { 0, 1, 2, 3 },
                     .slots = CROSS_SLOTS, .nslots = 9, .sea = true, .win = 12, .bonus = TH_BONUS_GROW },
  [TH_MAP_SALTWASTE] = { "saltwaste", "Saltwaste", "a big island cut by a belt of dunes, a far coast past it and two islets", NULL, NULL,
                         .rows = { " ~ ~ P ~ ~ 2 ",
                                   "~ 0 0 0 0 ~ 2",
                                   " 0 0 0 0 0 ~ ",
                                   "~ 0 0 0 0 ~ ~",
                                   " ~ 0 0 0 D ~ ",
                                   "3 ~ 0 ~ D 1 1",
                                   " 3 ~ ~ D 1 1 " },
                         .pool = { "ttttccckkkksssbbb", "bctb", "sskc" },
                         .tokens = { "2 3 4 4 5 5 6 6 8 8 9 9 10 10 11 11 12", "5 8 10 11", "3 4 6 9" }, .pool_of = { 0, 1, 2, 2 },
                         .slots = SALT_SLOTS, .nslots = 9, .sea = true, .win = 12, .bonus = TH_BONUS_ONCE, .home_only = true },
  [TH_MAP_SCATTERED] = { "scattered", "Scattered Sea", "four islands scattered at random each game; start on any", scattered_land, scattered_slots,
                         .rows = { " ~ ~ ~ ~ ~ ~ ",
                                   "~ ~ ~ ~ ~ ~ ~",
                                   " ~ ~ ~ ~ ~ ~ ",
                                   "~ ~ ~ ~ ~ ~ ~",
                                   " ~ ~ ~ ~ ~ ~ ",
                                   "~ ~ ~ ~ ~ ~ ~",
                                   " ~ ~ ~ ~ ~ ~ " },
                         .pool = { "tttttcccckkkksssssbbbbd" }, .tokens = { "2 3 3 4 4 4 5 5 5 6 6 8 8 9 9 9 10 10 10 11 11 12" },
                         .sea = true, .win = 12, .bonus = TH_BONUS_ONCE },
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
static int letter_terrain(const th_map *m, char ch) {
  switch (ch) {
  case 't': return 1;
  case 'c': return 2;
  case 'k': return 3;
  case 's': return 4;
  case 'b': return 5;
  case 'd': return TH_T_DUNES;
  default: CW_FATAL("tideholm: map %s pool letter '%c'", m->key, ch);
  }
}
static int pool_cells(const th_state *s, const th_map *m, int p, int *out) {
  int n = 0;
  for (int c = 0; c < TH_CELLS; c++)
    if (s->isle[c] >= 0 && m->pool_of[s->isle[c]] == p && (s->terrain[c] == 255 || (s->terrain[c] >= 1 && s->terrain[c] <= 6))) out[n++] = c;
  return n;
}

void th_setup(th_state *s, int players, uint64_t seed, int map) {
  if (map < 0 || map >= TH_MAPS) CW_FATAL("tideholm: map %d", map);
  th_geometry();
  if (players < 3 || players > TH_MAX_PLAYERS) CW_FATAL("tideholm: %d players (3 or 4)", players);
  const th_map *m = &TH_MAP_DEFS[map];
  memset(s, 0, sizeof *s);
  cw_rng rng;
  cw_rng_seed(&rng, seed ^ 0x71de0f15u);
  s->pirate = -1;
  s->map = (int8_t)map;
  if (m->rows[0]) rows_land(s, m);
  if (m->land) m->land(s, &rng);
  /* the terrain, pool by pool */
  for (int p = 0; p < TH_POOLS; p++) {
    int cells[TH_CELLS], n = pool_cells(s, m, p, cells);
    if (!m->pool[p]) {
      if (n) CW_FATAL("tideholm: map %s has land in pool %d but no pool", m->key, p);
      continue;
    }
    int len = (int)strlen(m->pool[p]);
    if (len != n) CW_FATAL("tideholm: map %s pool %d holds %d lands for %d cells", m->key, p, len, n);
    uint8_t kinds[TH_LAND_MAX];
    for (int i = 0; i < n; i++) kinds[i] = (uint8_t)letter_terrain(m, m->pool[p][i]);
    shuffle8(kinds, n, &rng);
    for (int i = 0; i < n; i++) s->terrain[cells[i]] = kinds[i];
  }
  for (int c = 0; c < TH_CELLS; c++) {
    if (s->terrain[c] == 255) CW_FATAL("tideholm: map %s left a land undealt", m->key);
    if (th_land(s, c) && s->isle[c] + 1 > s->isles) s->isles = (int8_t)(s->isle[c] + 1);
  }
  /* the numbers, pool by pool, again until no 6 or 8 touches another */
  for (int tries = 0;; tries++) {
    if (tries > 5000) CW_FATAL("tideholm: no number layout for seed %llu", (unsigned long long)seed);
    memset(s->number, 0, sizeof s->number);
    for (int p = 0; p < TH_POOLS; p++) {
      if (!m->pool[p]) continue;
      uint8_t tok[TH_LAND_MAX];
      int nt = 0;
      for (const char *t = m->tokens[p]; t && *t;) {
        char *end;
        long v = strtol(t, &end, 10);
        if (end == t || v < 2 || v > 12 || v == 7 || nt >= TH_LAND_MAX) CW_FATAL("tideholm: map %s tokens %d", m->key, p);
        tok[nt++] = (uint8_t)v;
        t = end;
        while (*t == ' ') t++;
      }
      shuffle8(tok, nt, &rng);
      int cells[TH_CELLS], n = pool_cells(s, m, p, cells), ti = 0;
      for (int i = 0; i < n; i++)
        if (s->terrain[cells[i]] != TH_T_DUNES) {
          if (ti >= nt) CW_FATAL("tideholm: map %s pool %d has too few tokens", m->key, p);
          s->number[cells[i]] = tok[ti++];
        }
      if (ti != nt) CW_FATAL("tideholm: map %s pool %d has %d tokens for %d lands", m->key, p, nt, ti);
    }
    if (numbers_ok(s)) break;
  }
  s->corsair = -1;
  for (int c = 0; c < TH_CELLS && s->corsair < 0; c++)
    if (s->terrain[c] == TH_T_DUNES) s->corsair = (int8_t)c;
  if (s->corsair < 0) CW_FATAL("tideholm: map %s has no dunes for the corsair", m->key);
  if (m->sea && (s->pirate < 0 || !th_sea(s, s->pirate))) CW_FATAL("tideholm: map %s has no pirate on the sea", m->key);
  /* harbours on coastal sides: none sharing or touching another's corners while that is possible */
  int coast[TH_MAXE];
  int nc = m->harbour_slots ? m->harbour_slots(s, &rng, coast, TH_MAXE) : data_slots(s, m, coast, TH_MAXE);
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
      if (ok && m->sea) /* on a sea map one landing per sea cell (two piers out into one cell would meet) */
        for (int j = 0; j < nh && ok; j++) {
          int a = G.e_cell[e][0], b = G.e_cell[e][1], e2 = s->harbour_edge[j];
          int sea = th_sea(s, a) ? a : b, sea2 = th_sea(s, G.e_cell[e2][0]) ? G.e_cell[e2][0] : G.e_cell[e2][1];
          if (sea == sea2) ok = false;
        }
      if (!ok) continue;
      s->harbour_edge[nh] = (uint8_t)e, s->harbour_kind[nh] = hk[nh];
      s->harbour[G.e_v[e][0]] = s->harbour[G.e_v[e][1]] = hk[nh];
      nh++;
    }
  if (nh < TH_HARBOURS) CW_FATAL("tideholm: only %d harbours fit on map %s (%d slots, seed %llu)", nh, m->key, nc, (unsigned long long)seed);
  memset(s->vowner, -1, sizeof s->vowner);
  memset(s->eowner, -1, sizeof s->eowner);
  for (int r = 0; r < TH_RES; r++) s->bank[r] = TH_BANK;
  memcpy(s->deck, DECK0, sizeof s->deck);
  memset(s->ship, 0, sizeof s->ship);
  s->players = (int8_t)players;
  for (int i = 0; i < players; i++) {
    s->p[i].paths_left = TH_PATHS, s->p[i].hamlets_left = TH_HAMLETS, s->p[i].towns_left = TH_TOWNS;
    s->p[i].ships_left = m->sea ? TH_SHIPS : 0;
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
  const th_player *p = &s->p[s->turn];
  for (int e = 0; e < G.ne; e++)
    if ((p->paths_left > 0 && th_path_ok(s, s->turn, e)) || (p->ships_left > 0 && th_ship_ok(s, s->turn, e, -1))) return true;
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
      if (e >= 0 && th_ship_ok(s, me, e, -1)) PUT(th_mv(TH_MV_SHIP, e, 0)); /* a coastal hamlet may put out a ship instead */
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
    if (th_sea_map(s))
      for (int c = 0; c < TH_CELLS; c++)
        if (th_sea(s, c) && c != s->pirate) PUT(th_mv(TH_MV_PIRATE, c, 0));
    break;
  case TH_PH_STEAL: {
    int8_t v[TH_MAX_PLAYERS];
    int nv = th_victims(s, me, s->by_pirate ? s->pirate : s->corsair, v);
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
    if (p->ships_left > 0 && th_can_afford(s, me, TH_COST_SHIP))
      for (int e = 0; e < G.ne; e++)
        if (th_ship_ok(s, me, e, -1)) PUT(th_mv(TH_MV_SHIP, e, 0));
    if (th_sea_map(s) && !s->sailed)
      for (int e = 0; e < G.ne; e++)
        if (th_ship_movable(s, me, e))
          for (int e2 = 0; e2 < G.ne; e2++)
            if (th_ship_ok(s, me, e2, e)) PUT(th_mv(TH_MV_SAIL, e, e2));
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
    for (int e = 0; e < G.ne; e++) {
      if (p->paths_left > 0 && th_path_ok(s, me, e)) PUT(th_mv(TH_MV_PATH, e, 0));
      if (p->ships_left > 0 && th_ship_ok(s, me, e, -1)) PUT(th_mv(TH_MV_SHIP, e, 0));
    }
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
  if (th_points(s, s->turn) >= th_win(s)) s->phase = TH_PH_OVER, s->winner = s->turn;
}

static void after_corsair(th_state *s) {
  int8_t v[TH_MAX_PLAYERS];
  int n = th_victims(s, s->turn, s->by_pirate ? s->pirate : s->corsair, v);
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
  for (int e = 0; e < G.ne; e++)
    if (s->ship[e] == 2) s->ship[e] = 1;
  s->sailed = 0;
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
static void place_ship(th_state *s, int seat, int e, bool fresh) {
  s->eowner[e] = (int8_t)seat;
  s->ship[e] = fresh ? 2 : 1;
  s->p[seat].ships_left--;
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
    s->setup_vertex = (int16_t)a;
    if (th_vertex_isle(s, a) >= 0) p->home = (uint8_t)(p->home | 1u << th_vertex_isle(s, a));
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
    if (k != TH_MV_PATH && k != TH_MV_SHIP) break;
    if (k == TH_MV_SHIP) place_ship(s, me, a, false);
    else place_path(s, me, a);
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
    if (k == TH_MV_PIRATE) s->pirate = (int8_t)a, s->by_pirate = 1;
    else s->corsair = (int8_t)a, s->by_pirate = 0;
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
    if (k == TH_MV_SHIP) place_ship(s, me, a, true);
    else place_path(s, me, a);
    if (--s->free_paths <= 0 || !any_free_path(s)) s->free_paths = 0, s->phase = TH_PH_MAIN;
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
    {
      int bonus = th_bonus_at(s, me, a), isle = th_vertex_isle(s, a);
      if (bonus) p->bonus = (int8_t)(p->bonus + bonus);
      if (isle >= 0 && !((p->home >> isle) & 1)) p->isles = (uint8_t)(p->isles | 1u << isle);
    }
    s->vbuild[a] = TH_B_HAMLET, s->vowner[a] = (int8_t)me;
    p->hamlets_left--;
    update_longest(s); /* a hamlet may cut a rival's run (or join a seat's path and ship lines) */
    break;
  case TH_MV_SHIP:
    pay(s, me, TH_COST_SHIP);
    place_ship(s, me, a, true);
    break;
  case TH_MV_SAIL:
    s->eowner[a] = -1, s->ship[a] = 0;
    s->eowner[b] = (int8_t)me, s->ship[b] = 1;
    s->sailed = 1;
    update_longest(s);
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
      s->free_paths = (int8_t)(p->paths_left + p->ships_left < TH_CHART_DEFS[a].free_paths ? p->paths_left + p->ships_left : TH_CHART_DEFS[a].free_paths);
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

/* the sea maps' room to grow: how far (in sides) the seat's network is from each open corner, over free land sides
 * (paths) and sea sides (ships) clear of the pirate, never through a rival's building; each open corner is worth what a
 * hamlet there would bring (its point, its island bonus, its yield, a harbour) less what the sides to it cost, and the
 * best two count (so the CPU lays ship lines toward new islands and good harbours) */
#define SEA_BASE 4.0f
#define SEA_BONUS 12.0f
/* on the home-only maps (Outer Isles, Saltwaste) the islands lie a sound away from home and the bonus is one point once:
 * weighed at 12 there, nearly every seat sails for one and Hard stops beating Normal; at 3, over 24 seeded games a map
 * and seat count, a foreign island is settled in 20 to 24 games, by about half the seats, and the levels keep their
 * order (tideholm_cpu_bench) */
#define SEA_BONUS_NEAR 3.0f
#define SEA_PIPS 0.45f
#define SEA_HARBOUR 1.2f
#define SEA_STEP 2.4f
/* a corner a hamlet could stand on once a line reaches it: land, free, no building beside it (th_hamlet_ok's spacing;
 * not its setup rule, which on the home-only maps keeps setup hamlets on the home island and so would hide every
 * foreign island from this walk) */
static bool open_corner(const th_state *s, int v) {
  if (v < 0 || v >= G.nv || s->vbuild[v] || !th_vertex_land(s, v)) return false;
  for (int i = 0; i < 3; i++)
    if (G.v_nbr[v][i] >= 0 && s->vbuild[G.v_nbr[v][i]]) return false;
  return true;
}
bool th_sea_room_setup_rule = false; /* test switch: the walk before 2026-12-02 (th_hamlet_ok's setup rule) */

static float sea_room(const th_state *s, int seat) {
  /* a breadth-first walk over (corner, how the line arrives: 0 by path, 1 by ship, 2 either: a building of the seat's or
   * an open corner a hamlet would take) */
  int8_t dist[TH_MAXV][3];
  int16_t queue[TH_MAXV * 3];
  int qh = 0, qt = 0;
  const th_player *p = &s->p[seat];
  memset(dist, -1, sizeof dist);
  for (int v = 0; v < G.nv; v++) {
    if (s->vowner[v] >= 0 && s->vowner[v] != seat) continue;
    int mode = -1;
    if (s->vowner[v] == seat) mode = 2;
    else
      for (int i = 0; i < 3; i++) {
        int e = G.v_edge[v][i];
        if (e < 0 || s->eowner[e] != seat) continue;
        int m = s->ship[e] ? 1 : 0;
        mode = mode < 0 ? m : mode == m ? m : 2;
      }
    if (mode < 0) continue;
    dist[v][mode] = 0, queue[qt++] = (int16_t)(v * 3 + mode);
  }
  float best = -1e9f, second = -1e9f;
  bool seen[TH_MAXV] = { 0 };
  while (qh < qt) {
    int v = queue[qh] / 3, mode = queue[qh] % 3, d = dist[v][mode];
    qh++;
    bool spot = s->vowner[v] < 0 && (th_sea_room_setup_rule ? th_hamlet_ok(s, seat, v, true) : open_corner(s, v));
    if (spot && !seen[v]) {
      seen[v] = true;
      float val = SEA_BASE + (TH_MAP_DEFS[s->map].home_only ? SEA_BONUS_NEAR : SEA_BONUS) * (float)th_bonus_at(s, seat, v) + SEA_PIPS * spot_pips(s, v) + (s->harbour[v] ? SEA_HARBOUR : 0) - SEA_STEP * (float)d;
      if (val > best) second = best, best = val;
      else if (val > second) second = val;
    }
    if (d >= 6) continue;
    if (spot) mode = 2; /* a hamlet here would join paths and ships */
    for (int i = 0; i < 3; i++) {
      int e = G.v_edge[v][i], w = G.v_nbr[v][i];
      if (e < 0 || s->eowner[e] >= 0 || (s->vowner[w] >= 0 && s->vowner[w] != seat)) continue;
      bool land = th_edge_land(s, e) && p->paths_left > d && mode != 1, sea = th_edge_sea(s, e) && !pirate_side(s, e) && p->ships_left > d && mode != 0;
      for (int m = 0; m < 2; m++) {
        if (!(m ? sea : land) || dist[w][m] >= 0) continue;
        dist[w][m] = (int8_t)(d + 1);
        queue[qt++] = (int16_t)(w * 3 + m);
      }
    }
  }
  float v = 0;
  if (best > 0) v += best;
  if (second > 0) v += 0.35f * second;
  return v;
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
    if (th_sea_map(s)) v += sea_room(s, seat);
    else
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
  case TH_MV_SHIP: return 4;
  case TH_MV_SAIL: return 3.5f;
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
  case TH_MV_PIRATE: snprintf(buf, (size_t)cap, "pirate to %d", a); break;
  case TH_MV_SHIP: snprintf(buf, (size_t)cap, "ship at %d", a); break;
  case TH_MV_SAIL: snprintf(buf, (size_t)cap, "sail %d to %d", a, b); break;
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
  if ((k == TH_MV_CORSAIR || k == TH_MV_PIRATE) && !done[TH_MV_STEAL]) {
    int8_t vic[TH_MAX_PLAYERS];
    if (th_victims(s, seat, a, vic) >= 2) v += 60;
  }
  if (k == TH_MV_BUY && done[TH_MV_BUY] && !done[TH_MV_PICK]) v += done[TH_MV_TOWN] ? 90 : 15; /* a town first, then charts until one picks cards */
  if (k == TH_MV_BANK && !done[TH_MV_TOWN] && (th_mv_b(m) == TH_R_SALT || th_mv_b(m) == TH_R_BASALT) &&
      s->p[seat].res[th_mv_b(m)] < TH_COST_TOWN[th_mv_b(m)] && s->p[seat].hamlets_left < TH_HAMLETS &&
      s->p[seat].res[th_mv_a(m)] - th_ratio(s, seat, th_mv_a(m)) >= TH_COST_TOWN[th_mv_a(m)])
    v += 80;
  if (k == TH_MV_PLAY && (a == TH_C_BOUNTY || a == TH_C_LEVY) && !done[TH_MV_PICK]) v += 120;
  /* the sea: a Privateer sails the pirate when no 7 has come the newcomer's way; a ship line to sail, once one is out */
  if (th_sea_map(s) && k == TH_MV_PLAY && a == TH_C_PRIVATEER && !done[TH_MV_PIRATE]) v += 110;
  if (th_sea_map(s) && k == TH_MV_CORSAIR && !done[TH_MV_PIRATE]) v -= 60; /* the pirate first: the corsair comes round again */
  if (th_sea_map(s) && k == TH_MV_SHIP && done[TH_MV_SHIP] && !done[TH_MV_SAIL]) v += 40;
  if (th_sea_map(s) && k == TH_MV_BUY && done[TH_MV_BUY] && !done[TH_MV_PICK] && !done[TH_MV_TOWN]) v += 70; /* a longer game: charts until one picks cards */
  if (k == TH_MV_END && !done[TH_MV_DISCARD] && th_cards(s, seat) >= 6 && th_cards(s, seat) <= 9) v += 60; /* hold the cards */
  return v;
}
