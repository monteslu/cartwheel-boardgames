/* Wealdmark: the rules. See rules.h. */
#include "rules.h"

#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"

static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };

static int popcount4(unsigned v) { return (int)((v & 1) + (v >> 1 & 1) + (v >> 2 & 1) + (v >> 3 & 1)); }

const char *wm_seg_word(int type) {
  switch (type) {
  case WM_SEG_LANE: return "lane";
  case WM_SEG_TOWN: return "town";
  case WM_SEG_MEADOW: return "meadow";
  default: return "chapel";
  }
}

void wm_init(wm_state *s, int players) {
  wm_tiles_init();
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("wealdmark: %d players (2..4)", players);
  memset(s, 0, sizeof *s);
  s->players = (uint8_t)players;
  s->phase = WM_PHASE_DRAW;
  s->cur = 0xff;
  s->last = 0xff;
  for (int k = 0; k < WM_KINDS; k++) s->bag[k] = wm_kinds[k].count;
  s->bag[WM_START_KIND]--;
  for (int i = 0; i < players; i++) s->hand[i] = WM_WARDENS;
  /* the opening tile in the middle of the table */
  int c = WM_GW / 2;
  s->minx = s->maxx = s->miny = s->maxy = (uint8_t)c;
  s->tk[0] = WM_START_KIND, s->tr[0] = 0, s->tx[0] = (uint8_t)c, s->ty[0] = (uint8_t)c;
  s->grid[c * WM_GW + c] = 1;
  s->nplaced = 1;
  const wm_kind *K = &wm_kinds[WM_START_KIND];
  for (int g = 0; g < WM_GSEG; g++) s->parent[g] = (uint16_t)g;
  for (int i = 0; i < K->nseg; i++) s->open[i] = (uint8_t)popcount4(K->seg[i].edges);
}

int wm_bag_left(const wm_state *s) {
  int n = 0;
  for (int k = 0; k < WM_KINDS; k++) n += s->bag[k];
  return n;
}

int wm_find(const wm_state *s, int g) {
  if (g < 0 || g >= WM_GSEG) CW_FATAL("wealdmark: segment %d is not on the board (0 to %d)", g, WM_GSEG - 1); /* fail fast, never spin */
  while (s->parent[g] != g) g = s->parent[g];
  return g;
}

static int find_mut(wm_state *s, int g) {
  int r = g;
  while (s->parent[r] != r) r = s->parent[r];
  while (s->parent[g] != r) {
    int n = s->parent[g];
    s->parent[g] = (uint16_t)r;
    g = n;
  }
  return r;
}

const wm_seg *wm_tile_seg(const wm_state *s, int t, int seg) { return &wm_kinds[s->tk[t]].seg[seg]; }

void wm_seg_point(const wm_state *s, int t, int seg, float *x, float *y) {
  const wm_seg *g = wm_tile_seg(s, t, seg);
  float u, v;
  wm_rotate_uv(s->tr[t], g->au, g->av, &u, &v);
  *x = (float)s->tx[t] + u, *y = (float)s->ty[t] + v;
}

static int tile_at(const wm_state *s, int x, int y) {
  if (x < 0 || y < 0 || x >= WM_GW || y >= WM_GW) return -1;
  return (int)s->grid[y * WM_GW + x] - 1;
}

bool wm_fits(const wm_state *s, int k, int rot, int x, int y) {
  if (x < 0 || y < 0 || x >= WM_GW || y >= WM_GW || s->grid[y * WM_GW + x]) return false;
  int nb = 0;
  for (int e = 0; e < 4; e++) {
    int t = tile_at(s, x + DX[e], y + DY[e]);
    if (t < 0) continue;
    nb++;
    if (wm_edge(k, rot, e) != wm_edge(s->tk[t], s->tr[t], (e + 2) & 3)) return false;
  }
  return nb > 0;
}

static bool fits_anywhere(const wm_state *s, int k) {
  for (int y = s->miny - 1; y <= s->maxy + 1; y++)
    for (int x = s->minx - 1; x <= s->maxx + 1; x++)
      for (int r = 0; r < 4; r++)
        if ((wm_kinds[k].rot_unique >> r & 1) && wm_fits(s, k, r, x, y)) return true;
  return false;
}

int wm_owners(const wm_state *s, int g, int count[BK_MAX_SEATS]) {
  for (int i = 0; i < BK_MAX_SEATS; i++) count[i] = 0;
  int total = 0;
  int t = g / WM_SEGMAX, seg = g % WM_SEGMAX;
  bool chapel = wm_tile_seg(s, t, seg)->type == WM_SEG_CHAPEL;
  int root = chapel ? g : wm_find(s, g);
  for (int i = 0; i < s->nwarden; i++) {
    int wg = s->wk[i] * WM_SEGMAX + s->ws[i];
    bool on = chapel ? wg == g : (wm_tile_seg(s, s->wk[i], s->ws[i])->type != WM_SEG_CHAPEL && wm_find(s, wg) == root);
    if (on) count[s->wo[i]]++, total++;
  }
  return total;
}

int wm_chapel_neighbours(const wm_state *s, int t) {
  int n = 0;
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if ((dx || dy) && tile_at(s, s->tx[t] + dx, s->ty[t] + dy) >= 0) n++;
  return n;
}

static void leaders_of(wm_feature *f) {
  int best = 0;
  f->leaders = 0;
  for (int i = 0; i < BK_MAX_SEATS; i++) best = f->owners[i] > best ? f->owners[i] : best;
  if (best == 0) return;
  for (int i = 0; i < BK_MAX_SEATS; i++)
    if (f->owners[i] == best) f->leaders |= 1u << i;
}

void wm_feature_of(const wm_state *s, int t, int seg, wm_feature *f) {
  memset(f, 0, sizeof *f);
  int g = t * WM_SEGMAX + seg;
  const wm_seg *sg = wm_tile_seg(s, t, seg);
  f->type = sg->type;
  wm_owners(s, g, f->owners);
  leaders_of(f);
  if (sg->type == WM_SEG_CHAPEL) {
    int n = wm_chapel_neighbours(s, t);
    f->root = g;
    f->tiles = n + 1;
    f->done = n == 8;
    f->value = f->done ? 9 : n + 1;
    f->done_value = 9;
    return;
  }
  int root = wm_find(s, g);
  f->root = root;
  int towns[64], ntowns = 0;
  for (int j = 0; j < s->nplaced; j++) {
    const wm_kind *K = &wm_kinds[s->tk[j]];
    bool counted = false;
    for (int q = 0; q < K->nseg; q++) {
      if (K->seg[q].type != sg->type || wm_find(s, j * WM_SEGMAX + q) != root) continue;
      if (!counted) f->tiles++, counted = true;
      f->banners += K->seg[q].banner;
      if (sg->type != WM_SEG_MEADOW) continue;
      for (int b = 0; b < K->nseg; b++) {
        if (!(K->seg[q].towns >> b & 1)) continue;
        int tr = wm_find(s, j * WM_SEGMAX + b);
        if (s->open[tr]) continue;
        bool dup = false;
        for (int i = 0; i < ntowns && !dup; i++) dup = towns[i] == tr;
        if (!dup && ntowns < 64) towns[ntowns++] = tr;
      }
    }
  }
  f->towns = ntowns;
  switch (sg->type) {
  case WM_SEG_LANE:
    f->done = s->open[root] == 0;
    f->value = f->done_value = f->tiles;
    break;
  case WM_SEG_TOWN:
    f->done = s->open[root] == 0;
    f->done_value = 2 * (f->tiles + f->banners);
    f->value = f->done ? f->done_value : f->tiles + f->banners;
    break;
  default:
    f->value = f->done_value = 3 * ntowns;
    break;
  }
}

int wm_finished_by(const wm_state *s, int t, wm_feature *out, int cap) {
  int n = 0;
  const wm_kind *K = &wm_kinds[s->tk[t]];
  for (int q = 0; q < K->nseg && n < cap; q++) {
    int ty = K->seg[q].type;
    if (ty != WM_SEG_LANE && ty != WM_SEG_TOWN) continue;
    int r = wm_find(s, t * WM_SEGMAX + q);
    if (s->open[r]) continue;
    bool dup = false;
    for (int i = 0; i < n && !dup; i++) dup = out[i].root == r;
    if (dup) continue;
    wm_feature_of(s, t, q, &out[n++]);
  }
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++) {
      int c = tile_at(s, s->tx[t] + dx, s->ty[t] + dy);
      if (c < 0 || !wm_kinds[s->tk[c]].chapel || n >= cap) continue;
      const wm_kind *C = &wm_kinds[s->tk[c]];
      for (int q = 0; q < C->nseg; q++)
        if (C->seg[q].type == WM_SEG_CHAPEL && wm_chapel_neighbours(s, c) == 8 && n < cap) wm_feature_of(s, c, q, &out[n++]);
    }
  return n;
}

static int pts_kind(int type) {
  switch (type) {
  case WM_SEG_LANE: return WM_PTS_LANE;
  case WM_SEG_TOWN: return WM_PTS_TOWN;
  case WM_SEG_CHAPEL: return WM_PTS_CHAPEL;
  default: return WM_PTS_MEADOW;
  }
}

/* pay a feature's leaders and send its wardens home */
static void settle(wm_state *s, const wm_feature *f, bool at_end) {
  for (int i = 0; i < s->players; i++)
    if (f->leaders >> i & 1) {
      s->score[i] = (int16_t)(s->score[i] + f->value);
      s->got[i][pts_kind(f->type)] = (int16_t)(s->got[i][pts_kind(f->type)] + f->value);
      if (at_end) s->end_got[i] = (int16_t)(s->end_got[i] + f->value);
    }
  int w = 0;
  for (int i = 0; i < s->nwarden; i++) {
    int wg = s->wk[i] * WM_SEGMAX + s->ws[i];
    bool chapel = wm_tile_seg(s, s->wk[i], s->ws[i])->type == WM_SEG_CHAPEL;
    bool on = f->type == WM_SEG_CHAPEL ? (chapel && wg == f->root) : (!chapel && wm_find(s, wg) == f->root);
    if (on) {
      s->hand[s->wo[i]]++;
      continue;
    }
    s->wk[w] = s->wk[i], s->ws[w] = s->ws[i], s->wo[w] = s->wo[i];
    w++;
  }
  for (int i = w; i < s->nwarden; i++) s->wk[i] = s->ws[i] = s->wo[i] = 0;
  s->nwarden = (uint8_t)w;
}

static void end_game(wm_state *s) {
  while (s->nwarden) {
    wm_feature f;
    wm_feature_of(s, s->wk[0], s->ws[0], &f);
    settle(s, &f, true);
  }
  s->phase = WM_PHASE_OVER;
  s->cur = 0xff;
}

static void place(wm_state *s, int x, int y, int rot) {
  int k = s->cur, t = s->nplaced;
  if (t >= WM_TILE_TOTAL) CW_FATAL("wealdmark: more than %d tiles laid", WM_TILE_TOTAL);
  s->tk[t] = (uint8_t)k, s->tr[t] = (uint8_t)rot, s->tx[t] = (uint8_t)x, s->ty[t] = (uint8_t)y;
  s->grid[y * WM_GW + x] = (uint8_t)(t + 1);
  s->nplaced++;
  if (x < s->minx) s->minx = (uint8_t)x;
  if (x > s->maxx) s->maxx = (uint8_t)x;
  if (y < s->miny) s->miny = (uint8_t)y;
  if (y > s->maxy) s->maxy = (uint8_t)y;
  const wm_kind *K = &wm_kinds[k];
  for (int i = 0; i < K->nseg; i++) {
    int g = t * WM_SEGMAX + i;
    s->parent[g] = (uint16_t)g;
    s->open[g] = (uint8_t)(K->seg[i].type == WM_SEG_LANE || K->seg[i].type == WM_SEG_TOWN ? popcount4(K->seg[i].edges) : 0);
  }
  for (int e = 0; e < 4; e++) {
    int o = tile_at(s, x + DX[e], y + DY[e]);
    if (o < 0) continue;
    int et = wm_edge(k, rot, e), oe = (e + 2) & 3;
    for (int i = 0; i < 3; i++) {
      int a = t * WM_SEGMAX + wm_port_seg(k, rot, e * 3 + i);
      int b = o * WM_SEGMAX + wm_port_seg(s->tk[o], s->tr[o], oe * 3 + (2 - i));
      int ra = find_mut(s, a), rb = find_mut(s, b);
      bool counts = i == 1 && et != WM_EDGE_MEADOW;
      if (ra != rb) {
        int lo = ra < rb ? ra : rb, hi = ra < rb ? rb : ra;
        s->parent[hi] = (uint16_t)lo;
        int open = s->open[lo] + s->open[hi] - (counts ? 2 : 0);
        s->open[lo] = (uint8_t)open;
        s->open[hi] = 0;
      } else if (counts) {
        s->open[ra] = (uint8_t)(s->open[ra] - 2);
      }
    }
  }
  s->cur = 0xff;
  s->last = (uint8_t)t;
  s->phase = WM_PHASE_WARDEN;
}

static bool warden_ok(const wm_state *s, int seg) {
  if (s->last == 0xff || s->hand[s->turn] == 0) return false;
  const wm_kind *K = &wm_kinds[s->tk[s->last]];
  if (seg < 0 || seg >= K->nseg) return false;
  int c[BK_MAX_SEATS];
  return wm_owners(s, s->last * WM_SEGMAX + seg, c) == 0;
}

int wm_moves(const wm_state *s, bk_move *out, int cap) {
  int n = 0;
  if (s->phase == WM_PHASE_PLACE) {
    const wm_kind *K = &wm_kinds[s->cur];
    for (int y = s->miny - 1; y <= s->maxy + 1; y++)
      for (int x = s->minx - 1; x <= s->maxx + 1; x++)
        for (int r = 0; r < 4; r++)
          if ((K->rot_unique >> r & 1) && wm_fits(s, s->cur, r, x, y) && n < cap) out[n++] = wm_move(WM_MV_PLACE, x, y, r);
  } else if (s->phase == WM_PHASE_WARDEN) {
    if (n < cap) out[n++] = wm_move(WM_MV_WARDEN, WM_NO_WARDEN, 0, 0);
    const wm_kind *K = &wm_kinds[s->tk[s->last]];
    for (int q = 0; q < K->nseg; q++)
      if (warden_ok(s, q) && n < cap) out[n++] = wm_move(WM_MV_WARDEN, q, 0, 0);
  }
  return n;
}

int wm_outcomes(const wm_state *s, bk_move *out, uint32_t *weight, int cap) {
  int n = 0;
  for (int k = 0; k < WM_KINDS && n < cap; k++)
    if (s->bag[k]) out[n] = wm_move(WM_MV_DRAW, k, 0, 0), weight[n] = s->bag[k], n++;
  return n;
}

void wm_apply(wm_state *s, bk_move m) {
  int kind = wm_mv_kind(m), a = wm_mv_a(m);
  switch (kind) {
  case WM_MV_DRAW:
    if (s->phase != WM_PHASE_DRAW || a >= WM_KINDS || !s->bag[a]) CW_FATAL("wealdmark: draw of kind %d not possible", a);
    s->bag[a]--;
    if (fits_anywhere(s, a)) {
      s->cur = (uint8_t)a;
      s->phase = WM_PHASE_PLACE;
    } else {
      s->discards++;
      if (wm_bag_left(s) == 0) end_game(s);
    }
    return;
  case WM_MV_PLACE:
    if (s->phase != WM_PHASE_PLACE || !wm_fits(s, s->cur, wm_mv_c(m), a, wm_mv_b(m))) CW_FATAL("wealdmark: an illegal placement");
    place(s, a, wm_mv_b(m), wm_mv_c(m));
    s->moves_played++;
    return;
  case WM_MV_WARDEN: {
    if (s->phase != WM_PHASE_WARDEN) CW_FATAL("wealdmark: a warden outside the warden step");
    if (a != WM_NO_WARDEN) {
      if (!warden_ok(s, a)) CW_FATAL("wealdmark: a warden where none may stand");
      int i = s->nwarden++;
      s->wk[i] = s->last, s->ws[i] = (uint8_t)a, s->wo[i] = s->turn;
      s->hand[s->turn]--;
    }
    wm_feature f[16];
    int n = wm_finished_by(s, s->last, f, 16);
    for (int i = 0; i < n; i++)
      if (f[i].leaders) {
        wm_feature now; /* again: an earlier one may have sent wardens home */
        int t = f[i].type == WM_SEG_CHAPEL ? f[i].root / WM_SEGMAX : 0, q = f[i].type == WM_SEG_CHAPEL ? f[i].root % WM_SEGMAX : 0;
        if (f[i].type == WM_SEG_CHAPEL) wm_feature_of(s, t, q, &now);
        else now = f[i];
        if (now.leaders) settle(s, &now, false);
      }
    s->last = 0xff;
    s->moves_played++;
    s->turn = (uint8_t)((s->turn + 1) % s->players);
    if (wm_bag_left(s) == 0) end_game(s);
    else s->phase = WM_PHASE_DRAW;
    return;
  }
  }
  CW_FATAL("wealdmark: unknown move kind %d", kind);
}

int wm_turn(const wm_state *s) { return s->phase == WM_PHASE_DRAW ? BK_CHANCE : s->turn; }
bool wm_terminal(const wm_state *s) { return s->phase == WM_PHASE_OVER; }

unsigned wm_winners(const wm_state *s) {
  int best = -32768;
  for (int i = 0; i < s->players; i++) best = s->score[i] > best ? s->score[i] : best;
  unsigned w = 0;
  for (int i = 0; i < s->players; i++)
    if (s->score[i] == best) w |= 1u << i;
  return w;
}

/* a seat's points plus what its standing wardens are likely to bring */
static void seat_values(const wm_state *s, float v[BK_MAX_SEATS]) {
  int left = wm_bag_left(s);
  float late = left > 12 ? 1.0f : (float)left / 12.0f;
  for (int i = 0; i < s->players; i++) v[i] = (float)s->score[i] + 0.9f * (float)s->hand[i] * late;
  int seen[WM_MAX_ON_TABLE], nseen = 0;
  for (int w = 0; w < s->nwarden; w++) {
    int t = s->wk[w], q = s->ws[w];
    bool chapel = wm_tile_seg(s, t, q)->type == WM_SEG_CHAPEL;
    int key = chapel ? 100000 + t * WM_SEGMAX + q : wm_find(s, t * WM_SEGMAX + q);
    bool dup = false;
    for (int i = 0; i < nseen && !dup; i++) dup = seen[i] == key;
    if (dup) continue;
    seen[nseen++] = key;
    wm_feature f;
    wm_feature_of(s, t, q, &f);
    float est = (float)f.value;
    if (f.type == WM_SEG_TOWN) {
      int open = s->open[f.root];
      float p = left == 0 ? 0 : (1.0f / (1.0f + 0.6f * (float)(open > 1 ? open - 1 : 0))) * late;
      est = p * (float)f.done_value + (1 - p) * (float)f.value;
    } else if (f.type == WM_SEG_LANE) {
      est = (float)f.value + 0.6f * late;
    } else if (f.type == WM_SEG_CHAPEL) {
      int n = f.tiles - 1;
      est = (float)f.value + (float)(8 - n) * 0.75f * late;
    } else {
      est = (float)f.value + 1.0f * late;
    }
    for (int i = 0; i < s->players; i++)
      if (f.leaders >> i & 1) v[i] += est;
  }
}

void wm_evaluate(const wm_state *s, float score[BK_MAX_SEATS]) {
  for (int i = 0; i < BK_MAX_SEATS; i++) score[i] = 0;
  if (s->phase == WM_PHASE_OVER) {
    unsigned w = wm_winners(s);
    for (int i = 0; i < s->players; i++) {
      int best_other = -32768;
      for (int j = 0; j < s->players; j++)
        if (j != i && s->score[j] > best_other) best_other = s->score[j];
      float margin = (float)(s->score[i] - best_other);
      score[i] = ((w >> i) & 1u) ? BK_WIN + margin - (float)s->moves_played : BK_LOSS + margin;
    }
    return;
  }
  float v[BK_MAX_SEATS];
  seat_values(s, v);
  for (int i = 0; i < s->players; i++) {
    float best = -1e9f;
    for (int j = 0; j < s->players; j++)
      if (j != i && v[j] > best) best = v[j];
    score[i] = v[i] - best;
  }
}

uint64_t wm_hash(const wm_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

void wm_move_label(const wm_state *s, bk_move m, char *buf, int cap) {
  switch (wm_mv_kind(m)) {
  case WM_MV_PLACE: snprintf(buf, (size_t)cap, "lays a tile: %s", s->cur < WM_KINDS ? wm_kinds[s->cur].name : "?"); return;
  case WM_MV_WARDEN:
    if (wm_mv_a(m) == WM_NO_WARDEN) snprintf(buf, (size_t)cap, "keeps the wardens home");
    else snprintf(buf, (size_t)cap, "stands a warden on the %s", wm_seg_word(wm_tile_seg(s, s->last, wm_mv_a(m))->type));
    return;
  case WM_MV_DRAW: snprintf(buf, (size_t)cap, "draws %s", wm_kinds[wm_mv_a(m)].name); return;
  }
  snprintf(buf, (size_t)cap, "?");
}

/* ── the bk_game ─────────────────────────────────────────────────────── */

static int g_moves(const void *st, bk_move *out, int cap, void *u) { (void)u; return wm_moves(st, out, cap); }
static void g_apply(void *st, bk_move m, void *u) { (void)u; wm_apply(st, m); }
static int g_turn(const void *st, void *u) { (void)u; return wm_turn(st); }
static bool g_terminal(const void *st, void *u) { (void)u; return wm_terminal(st); }
static void g_evaluate(const void *st, float sc[BK_MAX_SEATS], void *u) { (void)u; wm_evaluate(st, sc); }
static uint64_t g_hash(const void *st, void *u) { (void)u; return wm_hash(st); }
static int g_outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) { (void)u; return wm_outcomes(st, out, w, cap); }

void wm_game(bk_game *g, int players) {
  wm_tiles_init();
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(wm_state);
  g->moves = g_moves;
  g->apply = g_apply;
  g->turn = g_turn;
  g->terminal = g_terminal;
  g->evaluate = g_evaluate;
  g->hash = g_hash;
  g->outcomes = g_outcomes;
}
