/* Saltmark rules (rules.h). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const char *const SM_AB_NAMES[SM_ABILITIES] = { "Actions", "Income", "Rank", "Moves", "Network" };

static const int8_t AB_VALUES[SM_ABILITIES][6] = {
  { 2, 3, 3, 4, 4, 5 }, { 3, 5, 7, 99, 0, 0 }, { 1, 2, 3, 4, 0, 0 }, { 2, 3, 4, 5, 0, 0 }, { 1, 2, 2, 3, 4, 0 },
};
static const int8_t AB_LEVELS[SM_ABILITIES] = { 6, 4, 4, 4, 5 };
int sm_ab_value(int ability, int level) { return AB_VALUES[ability][level]; }
int sm_ab_levels(int ability) { return AB_LEVELS[ability]; }
int sm_actions(const sm_state *s, int seat) { return AB_VALUES[SM_AB_ACTIONS][s->p[seat].ab[SM_AB_ACTIONS]]; }

/* ── the board's links, worked out once ───────────────────────────── */
static struct {
  bool ready;
  int8_t town_routes[SM_NTOWN][8], town_nroutes[SM_NTOWN];
  int8_t route_nb[SM_NROUTE][24], route_nnb[SM_NROUTE]; /* routes sharing a town */
  int8_t town_nb[SM_NTOWN][8], town_nnb[SM_NTOWN];       /* towns one route away */
} B;
static void board_init(void) {
  if (B.ready) return;
  memset(&B, 0, sizeof B);
  for (int r = 0; r < SM_NROUTE; r++) {
    int ends[2] = { SM_ROUTES[r].a, SM_ROUTES[r].b };
    for (int e = 0; e < 2; e++) {
      int t = ends[e];
      if (B.town_nroutes[t] >= 8) CW_FATAL("saltmark: town %d has more than 8 routes", t);
      B.town_routes[t][B.town_nroutes[t]++] = (int8_t)r;
      B.town_nb[t][B.town_nnb[t]++] = (int8_t)ends[1 - e];
    }
  }
  for (int r = 0; r < SM_NROUTE; r++)
    for (int q = 0; q < SM_NROUTE; q++) {
      if (q == r) continue;
      const sm_route_def *a = &SM_ROUTES[r], *b = &SM_ROUTES[q];
      if (a->a == b->a || a->a == b->b || a->b == b->a || a->b == b->b) {
        if (B.route_nnb[r] >= 24) CW_FATAL("saltmark: route %d has more than 24 neighbours", r);
        B.route_nb[r][B.route_nnb[r]++] = (int8_t)q;
      }
    }
  B.ready = true;
}

void sm_setup(sm_state *s, int players) {
  board_init();
  if (players < 2 || players > SM_MAX_P) CW_FATAL("saltmark: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->players = players;
  s->phase = SM_PH_ACT;
  s->cur = 0;
  s->round = 1;
  s->rounds = sm_rounds_for(players);
  s->lifted = -1;
  s->claim = -1;
  s->bumped = -1;
  s->bump_route = -1;
  for (int i = 0; i < players; i++) {
    s->p[i].supply = (int16_t)(5 + i); /* later seats start with more, as their first turn comes later */
    s->p[i].reserve = (int16_t)(SM_TRADERS - s->p[i].supply);
  }
  memset(s->post, -1, sizeof s->post);
  memset(s->slot, -1, sizeof s->slot);
  s->acts = sm_actions(s, 0);
  s->last_kind = 0, s->last_seat = -1;
}

int sm_rounds_for(int players) { return players <= 2 ? 15 : players == 3 ? 13 : 12; }

int sm_turn(const sm_state *s) {
  if (s->phase == SM_PH_OVER) return -1;
  if (s->phase == SM_PH_BUMP) return s->bumped;
  return s->cur;
}

/* ── towns ─────────────────────────────────────────────────────────── */
int sm_town_offices(const sm_state *s, int town, int seat) {
  int n = 0;
  for (int k = 0; k < SM_TOWNS[town].nslot; k++) n += s->slot[SM_TOWNS[town].slot0 + k] == seat;
  return n;
}
int sm_town_controller(const sm_state *s, int town) {
  int cnt[SM_MAX_P] = { 0 }, last[SM_MAX_P] = { -1, -1, -1, -1 };
  const sm_town_def *t = &SM_TOWNS[town];
  for (int k = 0; k < t->nslot; k++) {
    int o = s->slot[t->slot0 + k];
    if (o >= 0) cnt[o]++, last[o] = k;
  }
  int best = -1;
  for (int p = 0; p < s->players; p++)
    if (cnt[p] > 0 && (best < 0 || cnt[p] > cnt[best] || (cnt[p] == cnt[best] && last[p] > last[best]))) best = p;
  return best;
}
int sm_town_next_slot(const sm_state *s, int town) {
  const sm_town_def *t = &SM_TOWNS[town];
  for (int k = 0; k < t->nslot; k++)
    if (s->slot[t->slot0 + k] < 0) return t->slot0 + k;
  return -1;
}
bool sm_town_full(const sm_state *s, int town) { return sm_town_next_slot(s, town) < 0; }
int sm_full_towns(const sm_state *s) {
  int n = 0;
  for (int t = 0; t < SM_NTOWN; t++) n += sm_town_full(s, t);
  return n;
}
int sm_controlled(const sm_state *s, int seat) {
  int n = 0;
  for (int t = 0; t < SM_NTOWN; t++) n += sm_town_controller(s, t) == seat;
  return n;
}
int sm_offices(const sm_state *s, int seat) {
  int n = 0;
  for (int k = 0; k < SM_NSLOT; k++) n += s->slot[k] == seat;
  return n;
}
int sm_network(const sm_state *s, int seat) {
  board_init();
  bool has[SM_NTOWN], seen[SM_NTOWN];
  for (int t = 0; t < SM_NTOWN; t++) has[t] = sm_town_offices(s, t, seat) > 0, seen[t] = false;
  int best = 0;
  for (int t = 0; t < SM_NTOWN; t++) {
    if (!has[t] || seen[t]) continue;
    int stack[SM_NTOWN], sp = 0, n = 0;
    stack[sp++] = t, seen[t] = true;
    while (sp) {
      int c = stack[--sp];
      n++;
      for (int k = 0; k < B.town_nnb[c]; k++) {
        int o = B.town_nb[c][k];
        if (has[o] && !seen[o]) seen[o] = true, stack[sp++] = o;
      }
    }
    if (n > best) best = n;
  }
  return best;
}
int sm_traders_on_board(const sm_state *s, int seat) {
  int n = 0;
  for (int k = 0; k < SM_NPOST; k++) n += s->post[k] == seat;
  return n;
}
bool sm_route_claimable(const sm_state *s, int route, int seat) {
  const sm_route_def *r = &SM_ROUTES[route];
  for (int k = 0; k < r->npost; k++)
    if (s->post[r->post0 + k] != seat) return false;
  return true;
}

static bool any_empty(const sm_state *s, int except) {
  for (int k = 0; k < SM_NPOST; k++)
    if (k != except && s->post[k] < 0) return true;
  return false;
}

/* the routes `ring` steps from route r (1: sharing a town); out[] marks them */
static void ring_routes(int r, int ring, bool *out) {
  board_init();
  int dist[SM_NROUTE];
  for (int q = 0; q < SM_NROUTE; q++) dist[q] = -1, out[q] = false;
  int queue[SM_NROUTE], qh = 0, qt = 0;
  dist[r] = 0, queue[qt++] = r;
  while (qh < qt) {
    int c = queue[qh++];
    for (int k = 0; k < B.route_nnb[c]; k++) {
      int q = B.route_nb[c][k];
      if (dist[q] < 0) dist[q] = dist[c] + 1, queue[qt++] = q;
    }
  }
  for (int q = 0; q < SM_NROUTE; q++) out[q] = dist[q] == ring;
}
static int ring_empty(const sm_state *s, int route, int ring) {
  bool on[SM_NROUTE];
  ring_routes(route, ring, on);
  int n = 0;
  for (int k = 0; k < SM_NPOST; k++) n += s->post[k] < 0 && on[SM_POST_ROUTE[k]];
  return n;
}
bool sm_bump_ok(const sm_state *s, int post) {
  if (s->phase != SM_PH_BUMP || post < 0 || post >= SM_NPOST || s->post[post] >= 0) return false;
  bool on[SM_NROUTE];
  ring_routes(s->bump_route, s->bump_ring, on);
  return on[SM_POST_ROUTE[post]];
}

/* ── scoring ───────────────────────────────────────────────────────── */
sm_breakdown sm_score_breakdown(const sm_state *s, int seat) {
  sm_breakdown b = { 0 };
  const sm_player *p = &s->p[seat];
  b.points = p->points;
  for (int a = 0; a < SM_ABILITIES; a++) b.abilities += p->ab[a] == AB_LEVELS[a] - 1 ? SM_AB_TOP_POINTS : 0;
  b.towns = SM_TOWN_POINTS * sm_controlled(s, seat);
  b.network = sm_network(s, seat) * AB_VALUES[SM_AB_NETWORK][p->ab[SM_AB_NETWORK]];
  b.total = b.points + b.abilities + b.towns + b.network;
  return b;
}
int sm_final_score(const sm_state *s, int seat) { return sm_score_breakdown(s, seat).total; }

/* a better than b at the end */
static bool ahead(const sm_state *s, int a, int b) {
  int fa = sm_final_score(s, a), fb = sm_final_score(s, b);
  if (fa != fb) return fa > fb;
  if (s->p[a].points != s->p[b].points) return s->p[a].points > s->p[b].points;
  int oa = sm_offices(s, a), ob = sm_offices(s, b);
  if (oa != ob) return oa > ob;
  return a > b; /* the later seat had fewer turns */
}
int sm_standing(const sm_state *s, int8_t *out) {
  int n = s->players;
  for (int i = 0; i < n; i++) out[i] = (int8_t)i;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && ahead(s, out[j], out[j - 1]); j--) {
      int8_t t = out[j];
      out[j] = out[j - 1], out[j - 1] = t;
    }
  return n;
}
int sm_winner(const sm_state *s) {
  if (s->phase != SM_PH_OVER) return -1;
  int8_t o[SM_MAX_P];
  sm_standing(s, o);
  return o[0];
}

/* ── moves ─────────────────────────────────────────────────────────── */
/* canonical: list a route's interchangeable posts once (the first such post of the route) */
static int gen_moves(const sm_state *s, bk_move *out, int cap, bool canonical) {
  int n = 0;
#define ADD(m)                                                              \
  do {                                                                      \
    if (n >= cap) CW_FATAL("saltmark: more than %d moves", cap);            \
    out[n++] = (m);                                                         \
  } while (0)
  const int me = sm_turn(s);
  switch (s->phase) {
  case SM_PH_ACT: {
    const sm_player *p = &s->p[me];
    ADD(sm_mv(SM_MV_END, 0));
    if (p->reserve > 0) ADD(sm_mv(SM_MV_INCOME, 0));
    for (int r = 0; r < SM_NROUTE; r++) {
      const sm_route_def *rt = &SM_ROUTES[r];
      bool placed = false, pushed[SM_MAX_P] = { false };
      for (int k = 0; k < rt->npost; k++) {
        int post = rt->post0 + k, o = s->post[post];
        if (o < 0 && p->supply >= 1 && !(canonical && placed)) { ADD(sm_mv(SM_MV_PLACE, post)); placed = true; }
        if (o >= 0 && o != me && p->supply >= SM_PUSH_COST && !(canonical && pushed[o])) { ADD(sm_mv(SM_MV_PUSH, post)); pushed[o] = true; }
      }
    }
    bool lifted_route[SM_NROUTE] = { false };
    for (int k = 0; k < SM_NPOST; k++)
      if (s->post[k] == me && any_empty(s, k) && !(canonical && lifted_route[SM_POST_ROUTE[k]]))
        { ADD(sm_mv(SM_MV_LIFT, k)); lifted_route[SM_POST_ROUTE[k]] = true; }
    for (int r = 0; r < SM_NROUTE; r++)
      if (sm_route_claimable(s, r, me)) ADD(sm_mv(SM_MV_CLAIM, r));
    break;
  }
  case SM_PH_DROP: {
    bool done[SM_NROUTE] = { false };
    for (int k = 0; k < SM_NPOST; k++)
      if (s->post[k] < 0 && k != s->lifted && !(canonical && done[SM_POST_ROUTE[k]])) { ADD(sm_mv(SM_MV_DROP, k)); done[SM_POST_ROUTE[k]] = true; }
    break;
  }
  case SM_PH_MOVEON: {
    ADD(sm_mv(SM_MV_STOP, 0));
    bool done[SM_NROUTE] = { false };
    for (int k = 0; k < SM_NPOST; k++)
      if (s->post[k] == me && any_empty(s, k) && !(canonical && done[SM_POST_ROUTE[k]])) { ADD(sm_mv(SM_MV_LIFT, k)); done[SM_POST_ROUTE[k]] = true; }
    break;
  }
  case SM_PH_REWARD: {
    const sm_route_def *rt = &SM_ROUTES[s->claim];
    int ends[2] = { rt->a, rt->b };
    for (int e = 0; e < 2; e++) {
      int slot = sm_town_next_slot(s, ends[e]);
      if (slot >= 0 && SM_SLOT_RANK[slot] <= AB_VALUES[SM_AB_RANK][s->p[me].ab[SM_AB_RANK]]) ADD(sm_mv(SM_MV_OFFICE, ends[e]));
    }
    for (int e = 0; e < 2; e++) {
      int ab = SM_TOWNS[ends[e]].ability;
      if (ab >= 0 && s->p[me].ab[ab] < AB_LEVELS[ab] - 1) ADD(sm_mv(SM_MV_LEARN, ends[e]));
    }
    ADD(sm_mv(SM_MV_POINT, 0));
    break;
  }
  case SM_PH_BUMP: {
    bool on[SM_NROUTE], done[SM_NROUTE] = { false };
    ring_routes(s->bump_route, s->bump_ring, on);
    for (int k = 0; k < SM_NPOST; k++) {
      int r = SM_POST_ROUTE[k];
      if (s->post[k] < 0 && on[r] && !(canonical && done[r])) { ADD(sm_mv(SM_MV_BUMP, k)); done[r] = true; }
    }
    if (n == 0) CW_FATAL("saltmark: a push left nowhere to set a trader");
    break;
  }
  default: break;
  }
#undef ADD
  return n;
}
static int moves_all(const void *st, bk_move *out, int cap, void *u) { (void)u; return gen_moves(st, out, cap, false); }
static int moves_cpu(const void *st, bk_move *out, int cap, void *u) {
  (void)u;
  int n = gen_moves(st, out, cap, true);
  /* the search never ends a turn early while anything else is open (END is listed first in the act phase) */
  if (n > 1 && sm_mv_kind(out[0]) == SM_MV_END) { memmove(out, out + 1, sizeof out[0] * (size_t)(n - 1)); n--; }
  return n;
}

/* the next seat's turn, or the round's end (and maybe the game's) */
static void next_turn(sm_state *s) {
  s->phase = SM_PH_ACT;
  s->lifted = -1, s->moves_left = 0, s->claim = -1;
  if (s->cur == s->players - 1) {
    bool done = s->round >= s->rounds || sm_full_towns(s) >= SM_FULL_TOWNS;
    for (int p = 0; p < s->players; p++) done = done || s->p[p].points >= SM_WIN_POINTS;
    if (done) { s->phase = SM_PH_OVER; return; }
    s->round++;
    s->cur = 0;
  } else s->cur++;
  s->acts = sm_actions(s, s->cur);
}
static void spend_action(sm_state *s) {
  if (--s->acts <= 0) next_turn(s);
  else s->phase = SM_PH_ACT;
}
/* where the push's traders go: the nearest ring with room, or home to the supply when the board is full */
static void start_bump(sm_state *s, int route, int seat, int n) {
  s->bump_route = route, s->bumped = seat, s->bump_n = n;
  for (int ring = 1; ring < SM_NROUTE; ring++)
    if (ring_empty(s, route, ring) > 0) {
      s->bump_ring = ring;
      s->phase = SM_PH_BUMP;
      return;
    }
  /* nowhere: the traders go back to the supply (the extra one never left the reserve) */
  s->p[seat].supply = (int16_t)(s->p[seat].supply + n);
  s->bumped = -1, s->bump_n = 0;
  spend_action(s);
}

static void apply(void *st, bk_move m, void *u) {
  (void)u;
  sm_state *s = st;
  board_init();
  int k = sm_mv_kind(m), a = sm_mv_a(m), me = sm_turn(s);
  sm_player *p = &s->p[me];
  s->decisions++;
  s->last_kind = k, s->last_seat = me, s->last_a = a, s->last_b = 0;
  switch (k) {
  case SM_MV_END: next_turn(s); break;
  case SM_MV_INCOME: {
    int n = AB_VALUES[SM_AB_INCOME][p->ab[SM_AB_INCOME]];
    if (n > p->reserve) n = p->reserve;
    p->reserve = (int16_t)(p->reserve - n), p->supply = (int16_t)(p->supply + n);
    s->last_b = n;
    spend_action(s);
    break;
  }
  case SM_MV_PLACE:
    s->post[a] = (int8_t)me, p->supply--;
    spend_action(s);
    break;
  case SM_MV_PUSH: {
    int victim = s->post[a];
    s->post[a] = (int8_t)me;
    p->supply -= SM_PUSH_COST, p->reserve += SM_PUSH_COST - 1;
    s->last_b = victim;
    /* the pushed trader plus one from the victim's reserve (else supply) as compensation */
    int n = 1;
    if (s->p[victim].reserve > 0) s->p[victim].reserve--, n++;
    else if (s->p[victim].supply > 0) s->p[victim].supply--, n++;
    start_bump(s, SM_POST_ROUTE[a], victim, n);
    break;
  }
  case SM_MV_LIFT:
    if (s->phase == SM_PH_ACT) s->moves_left = AB_VALUES[SM_AB_MOVES][p->ab[SM_AB_MOVES]];
    s->post[a] = -1;
    s->lifted = a;
    s->phase = SM_PH_DROP;
    break;
  case SM_MV_DROP:
    s->post[a] = (int8_t)me;
    s->last_b = s->lifted;
    s->lifted = -1;
    if (--s->moves_left > 0 && sm_traders_on_board(s, me) > 0) s->phase = SM_PH_MOVEON;
    else spend_action(s);
    break;
  case SM_MV_STOP: s->moves_left = 0, spend_action(s); break;
  case SM_MV_CLAIM: s->claim = a, s->phase = SM_PH_REWARD; break;
  case SM_MV_OFFICE:
  case SM_MV_LEARN:
  case SM_MV_POINT: {
    const sm_route_def *rt = &SM_ROUTES[s->claim];
    int back = rt->npost;
    if (k == SM_MV_OFFICE) s->slot[sm_town_next_slot(s, a)] = (int8_t)me, back--;
    else if (k == SM_MV_LEARN) p->ab[SM_TOWNS[a].ability]++;
    else p->points += SM_CLAIM_POINTS;
    for (int i = 0; i < rt->npost; i++) s->post[rt->post0 + i] = -1;
    p->reserve = (int16_t)(p->reserve + back);
    int ends[2] = { rt->a, rt->b };
    for (int e = 0; e < 2; e++) {
      int c = sm_town_controller(s, ends[e]);
      if (c >= 0) s->p[c].points += SM_CLAIM_POINTS;
    }
    s->last_b = s->claim;
    s->claim = -1;
    spend_action(s);
    break;
  }
  case SM_MV_BUMP:
    s->post[a] = (int8_t)me;
    if (--s->bump_n > 0) {
      if (ring_empty(s, s->bump_route, s->bump_ring) == 0) {
        int r = s->bump_ring;
        while (r < SM_NROUTE && ring_empty(s, s->bump_route, r) == 0) r++;
        if (r >= SM_NROUTE) { p->supply = (int16_t)(p->supply + s->bump_n), s->bump_n = 0; }
        else s->bump_ring = r;
      }
    }
    if (s->bump_n <= 0) {
      s->bumped = -1, s->bump_route = -1, s->bump_ring = 0;
      spend_action(s); /* the pusher's action ends here */
    }
    break;
  default: CW_FATAL("saltmark: move kind %d", k);
  }
}

static int turn_cb(const void *st, void *u) { (void)u; return sm_turn(st); }
static bool terminal(const void *st, void *u) { (void)u; return ((const sm_state *)st)->phase == SM_PH_OVER; }

/* ── evaluation ────────────────────────────────────────────────────── */
/* a seat's expected final score: the count now, plus what its position is worth for the rounds left */
static float seat_value(const sm_state *s, int i) {
  const sm_player *p = &s->p[i];
  sm_breakdown b = sm_score_breakdown(s, i);
  /* how much game is left: the leader's points and the full towns bring the end closer */
  int lead = 0;
  for (int q = 0; q < s->players; q++) if (s->p[q].points > lead) lead = s->p[q].points;
  float left = 1.0f - fmaxf(fmaxf((float)lead / SM_WIN_POINTS, (float)sm_full_towns(s) / SM_FULL_TOWNS), (float)(s->round - 1) / (float)s->rounds);
  if (left < 0) left = 0;
  float v = (float)b.total;
  /* abilities: more actions and income are worth more the longer the game runs; progress toward a top level */
  v += left * (7.0f * p->ab[SM_AB_ACTIONS] + 3.0f * p->ab[SM_AB_INCOME] + 2.2f * p->ab[SM_AB_RANK] + 1.5f * p->ab[SM_AB_MOVES]);
  v += left * 1.5f * p->ab[SM_AB_NETWORK] * (1 + sm_network(s, i) * 0.3f);
  for (int a = 0; a < SM_ABILITIES; a++) v += 1.2f * (float)p->ab[a] / (AB_LEVELS[a] - 1) * (1 - left * 0.5f);
  /* routes: one held whole is a claim waiting; one held mostly is a claim coming */
  for (int r = 0; r < SM_NROUTE; r++) {
    const sm_route_def *rt = &SM_ROUTES[r];
    int mine = 0, theirs = 0;
    for (int k = 0; k < rt->npost; k++) mine += s->post[rt->post0 + k] == i, theirs += s->post[rt->post0 + k] >= 0 && s->post[rt->post0 + k] != i;
    if (mine == 0) continue;
    float frac = (float)mine / rt->npost;
    v += theirs ? 0.15f * mine : (mine == rt->npost ? 1.6f : 0.9f * frac * frac);
  }
  /* traders: those ready in the supply are tempo */
  v += 0.12f * (p->supply < 8 ? p->supply : 8);
  return v;
}
static void evaluate(const void *st, float *score, void *u) {
  (void)u;
  const sm_state *s = st;
  if (s->phase == SM_PH_OVER) {
    int w = sm_winner(s);
    for (int i = 0; i < s->players; i++) score[i] = (i == w ? BK_WIN : BK_LOSS) - (float)s->decisions + (float)sm_final_score(s, i);
    return;
  }
  float v[SM_MAX_P];
  for (int i = 0; i < s->players; i++) v[i] = seat_value(s, i);
  for (int i = 0; i < s->players; i++) score[i] = v[i];
}

/* ── a quick heuristic for the cursor start and the playouts ────────── */
float sm_move_value(const sm_state *s, bk_move m) {
  board_init();
  int k = sm_mv_kind(m), a = sm_mv_a(m), me = sm_turn(s);
  if (me < 0) return 0;
  const sm_player *p = &s->p[me];
  switch (k) {
  case SM_MV_END: return -5.0f;
  case SM_MV_INCOME: return p->supply <= 1 ? 4.0f : p->supply <= 3 ? 1.5f : -1.0f;
  case SM_MV_CLAIM: return 6.0f;
  case SM_MV_PLACE:
  case SM_MV_PUSH:
  case SM_MV_DROP:
  case SM_MV_BUMP: {
    int r = SM_POST_ROUTE[a];
    const sm_route_def *rt = &SM_ROUTES[r];
    int mine = 0, theirs = 0;
    for (int i = 0; i < rt->npost; i++) {
      int o = s->post[rt->post0 + i];
      if (i + rt->post0 == a) continue;
      mine += o == me, theirs += o >= 0 && o != me;
    }
    float v = 1.0f + 1.2f * mine - 1.5f * theirs + (mine == rt->npost - 1 && !theirs ? 2.0f : 0);
    /* towns at either end that teach an ability we still want, or have an office square we can take */
    int ends[2] = { rt->a, rt->b };
    for (int e = 0; e < 2; e++) {
      int ab = SM_TOWNS[ends[e]].ability;
      if (ab >= 0 && p->ab[ab] < AB_LEVELS[ab] - 1) v += ab == SM_AB_ACTIONS ? 1.5f : 0.8f;
      int sl = sm_town_next_slot(s, ends[e]);
      if (sl >= 0 && SM_SLOT_RANK[sl] <= AB_VALUES[SM_AB_RANK][p->ab[SM_AB_RANK]]) v += 0.5f;
      if (sm_town_offices(s, ends[e], me) > 0) v += 0.4f;
    }
    if (k == SM_MV_PUSH) v -= 1.0f;
    if (k == SM_MV_DROP && s->lifted >= 0) {
      /* moving off a route we nearly hold is a loss */
      int lr = SM_POST_ROUTE[s->lifted];
      if (lr == r) v -= 3.0f;
    }
    return v;
  }
  case SM_MV_LIFT: {
    int r = SM_POST_ROUTE[a];
    const sm_route_def *rt = &SM_ROUTES[r];
    int theirs = 0;
    for (int i = 0; i < rt->npost; i++) theirs += s->post[rt->post0 + i] >= 0 && s->post[rt->post0 + i] != me;
    return theirs ? 1.0f : -2.0f;
  }
  case SM_MV_STOP: return 0.0f;
  case SM_MV_OFFICE: {
    float v = 3.0f;
    int c = sm_town_controller(s, a);
    if (c < 0 || c == me) v += 1.0f;
    return v + 0.3f * sm_town_offices(s, a, me);
  }
  case SM_MV_LEARN: {
    int ab = SM_TOWNS[a].ability;
    static const float W[SM_ABILITIES] = { 4.0f, 3.0f, 2.6f, 2.0f, 2.4f };
    return W[ab] - 0.2f * (float)s->round / 4.0f;
  }
  case SM_MV_POINT: return 1.0f;
  default: return 0;
  }
}

static float priority(const void *st, bk_move m, void *u) { (void)u; return sm_move_value(st, m); }
static bk_move playout(const void *st, const bk_move *mv, int n, cw_rng *rng, void *u) {
  (void)u;
  if (cw_rng_int(rng, 0, 99) < 15) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    float v = sm_move_value(st, mv[i]) + cw_rng_float(rng) * 1.5f;
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

uint64_t sm_hash(const sm_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

#define SM_GAME(n, mv) { .players = n, .state_size = sizeof(sm_state), .moves = mv, .apply = apply, .turn = turn_cb, \
                         .terminal = terminal, .evaluate = evaluate, .priority = priority, .playout = playout }
const bk_game SM_RULES[SM_MAX_P + 1] = { SM_GAME(2, moves_all), SM_GAME(2, moves_all), SM_GAME(2, moves_all), SM_GAME(3, moves_all), SM_GAME(4, moves_all) };
const bk_game SM_CPU_RULES[SM_MAX_P + 1] = { SM_GAME(2, moves_cpu), SM_GAME(2, moves_cpu), SM_GAME(2, moves_cpu), SM_GAME(3, moves_cpu), SM_GAME(4, moves_cpu) };

void sm_move_label(const void *st, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const sm_state *s = st;
  int k = sm_mv_kind(m), a = sm_mv_a(m);
  const sm_route_def *rt;
  switch (k) {
  case SM_MV_END: snprintf(buf, cap, "end the turn"); break;
  case SM_MV_INCOME: snprintf(buf, cap, "bring traders from home"); break;
  case SM_MV_PLACE:
  case SM_MV_PUSH:
  case SM_MV_LIFT:
  case SM_MV_DROP:
  case SM_MV_BUMP:
    rt = &SM_ROUTES[SM_POST_ROUTE[a]];
    snprintf(buf, cap, "%s %s-%s", k == SM_MV_PLACE ? "place" : k == SM_MV_PUSH ? "push" : k == SM_MV_LIFT ? "pick up" : "set down",
             SM_TOWNS[rt->a].name, SM_TOWNS[rt->b].name);
    break;
  case SM_MV_STOP: snprintf(buf, cap, "stop moving"); break;
  case SM_MV_CLAIM: rt = &SM_ROUTES[a]; snprintf(buf, cap, "claim %s-%s", SM_TOWNS[rt->a].name, SM_TOWNS[rt->b].name); break;
  case SM_MV_OFFICE: snprintf(buf, cap, "office in %s", SM_TOWNS[a].name); break;
  case SM_MV_LEARN: snprintf(buf, cap, "learn %s in %s", SM_AB_NAMES[SM_TOWNS[a].ability], SM_TOWNS[a].name); break;
  case SM_MV_POINT: snprintf(buf, cap, "take 1 point"); break;
  default: snprintf(buf, cap, "?"); break;
  }
  (void)s;
}

void sm_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->playout_depth = 30;
  o->reward_scale = 3.0f;
}
