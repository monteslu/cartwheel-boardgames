/* Hoardwake: the rules. See rules.h. */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const int RAGE[7] = { 2, 2, 3, 3, 4, 4, 5 };
enum { THEN_DRAW, THEN_ADVANCE };

/* ── queries ───────────────────────────────────────────────────────── */

int hw_count(const hw_state *s, int p, int zone) {
  int n = 0;
  for (int t = 0; t < HW_NCARDS; t++) n += s->zone[p][zone][t];
  return n;
}
int hw_owned(const hw_state *s, int p) { return hw_count(s, p, Z_DECK) + hw_count(s, p, Z_HAND) + hw_count(s, p, Z_PLAY) + hw_count(s, p, Z_DISC); }
int hw_card_pts(const hw_state *s, int p) {
  int n = 0;
  for (int z = 0; z < HW_NZONES; z++)
    for (int t = 0; t < HW_NCARDS; t++) n += s->zone[p][z][t] * HW_CARD[t].pts;
  return n;
}
int hw_carried(const hw_state *s, int p) { return (s->carry[p][0] != HW_NO) + (s->carry[p][1] != HW_NO); }
int hw_carry_value(const hw_state *s, int p) {
  int v = 0;
  for (int i = 0; i < 2; i++)
    if (s->carry[p][i] != HW_NO) v += HW_ROOM[s->carry[p][i]].value;
  return v;
}
int hw_score(const hw_state *s, int p) {
  if (s->status[p] == ST_OUT && s->ko_deep[p]) return 0;
  return hw_card_pts(s, p) + s->gold[p] + s->cache_pts[p] + s->crown_pts[p] + hw_carry_value(s, p) + (s->status[p] == ST_ESCAPED ? HW_ESCAPE_BONUS : 0);
}
int hw_rage_value(const hw_state *s) { return RAGE[s->rage < 0 ? 0 : s->rage > 6 ? 6 : s->rage]; }
int hw_danger(const hw_state *s) {
  int n = 0;
  for (int i = 0; i < HW_ROW; i++)
    if (s->row[i] >= 0 && HW_CARD[s->row[i]].danger) n++;
  return n;
}
int hw_wake_size(const hw_state *s, int extra) { return hw_rage_value(s) + hw_danger(s) + extra; }

bool hw_edge_from(int e, int from, int *to) {
  const hw_edge *d = &HW_EDGE[e];
  if (d->a == from) { *to = d->b; return true; }
  if (d->b == from && !d->oneway) { *to = d->a; return true; }
  return false;
}

/* all-pairs cheapest ways (boots plus one per fang), without and with a key */
static uint8_t DIST[2][HW_ROOMS + 1][HW_ROOMS + 1];
static bool dist_made;
static void make_dist(void) {
  for (int k = 0; k < 2; k++) {
    for (int i = 0; i <= HW_ROOMS; i++)
      for (int j = 0; j <= HW_ROOMS; j++) DIST[k][i][j] = i == j ? 0 : 200;
    for (int e = 0; e < HW_NEDGES; e++) {
      const hw_edge *d = &HW_EDGE[e];
      if (d->locked && !k) continue;
      int c = d->boots + d->fangs;
      if (c < DIST[k][d->a][d->b]) DIST[k][d->a][d->b] = (uint8_t)c;
      if (!d->oneway && c < DIST[k][d->b][d->a]) DIST[k][d->b][d->a] = (uint8_t)c;
    }
    for (int m = 0; m <= HW_ROOMS; m++)
      for (int i = 0; i <= HW_ROOMS; i++)
        for (int j = 0; j <= HW_ROOMS; j++)
          if (DIST[k][i][m] + DIST[k][m][j] < DIST[k][i][j]) DIST[k][i][j] = (uint8_t)(DIST[k][i][m] + DIST[k][m][j]);
  }
  dist_made = true;
}
int hw_room_distance(int a, int b, bool key) {
  if (!dist_made) make_dist();
  if (a < 0 || a > HW_ROOMS || b < 0 || b > HW_ROOMS) return 200;
  return DIST[key ? 1 : 0][a][b];
}
int hw_exit_cost(int room, bool key) { return hw_room_distance(room, HW_OUTSIDE, key); }

static int pile_total(const hw_state *s) {
  int n = 0;
  for (int p = 0; p < s->players; p++) n += s->pile[p];
  return n;
}
static int bag_total(const hw_state *s) {
  int n = s->bag_dragon;
  for (int p = 0; p < s->players; p++) n += s->bag[p];
  return n;
}

/* ── setup ─────────────────────────────────────────────────────────── */

static void ev(hw_state *s, int kind, int a, int b, int c) { s->ev[0] = (int16_t)kind, s->ev[1] = (int16_t)a, s->ev[2] = (int16_t)b, s->ev[3] = (int16_t)c; }
static void settle(hw_state *s);

static void start_draw(hw_state *s, int p, int n, int after) {
  s->phase = PH_DRAW;
  s->drawer = (int16_t)p;
  s->draw_left = (int16_t)n;
  s->after_draw = (int16_t)after;
}

void hw_init(hw_state *s, int players) {
  memset(s, 0, sizeof *s);
  if (players < 2) players = 2;
  if (players > HW_MAX_P) players = HW_MAX_P;
  s->players = (int16_t)players;
  s->winner = -1, s->cd_holder = -1, s->secret_room = -1, s->refill_slot = 0;
  s->rage = (int16_t)(players == 2 ? 2 : players == 3 ? 1 : 0);
  for (int p = 0; p < HW_MAX_P; p++) s->carry[p][0] = s->carry[p][1] = HW_NO, s->room[p] = HW_NO;
  for (int p = 0; p < players; p++) {
    s->room[p] = HW_OUTSIDE;
    s->status[p] = ST_IN;
    s->supply[p] = HW_CUBES;
    for (int t = C_PILFER; t <= C_SCURRY; t++) s->zone[p][Z_DECK][t] = HW_CARD[t].copies;
    /* going first is worth something: the early seats start with noise in the pile */
    int start_noise = 3 - p;
    s->pile[p] = (uint8_t)start_noise, s->supply[p] = (uint8_t)(HW_CUBES - start_noise);
  }
  s->bag_dragon = HW_DRAGON_CUBES;
  for (int t = HW_FIRST_DUNGEON; t < HW_NCARDS; t++) s->warren[t] = HW_CARD[t].copies;
  for (int i = 0; i < 3; i++) s->stock[i] = HW_CARD[C_SELLSWORD + i].copies;
  for (int r = 0; r < HW_ROOMS; r++) {
    s->treasure[r] = HW_ROOM[r].kind == RM_TREASURE;
    s->cache[r] = HW_ROOM[r].kind == RM_MINOR || HW_ROOM[r].kind == RM_MAJOR;
  }
  for (int k = 0; k < HW_NSECRETS; k++) s->pool[k] = HW_SECRET[k].count;
  s->goods[G_KEY] = 2, s->goods[G_SATCHEL] = 2, s->goods[G_CROWN] = 3;
  for (int i = 0; i < HW_ROW; i++) s->row[i] = -1;
  s->phase = PH_REFILL; /* the opening row, then the deal */
  settle(s);
}

void hw_test_kit(hw_state *s) {
  for (int p = 0; p < s->players; p++) {
    s->zone[p][Z_DECK][C_SMOKE]++, s->zone[p][Z_DECK][C_CLEANSER]++, s->zone[p][Z_DECK][C_LADDER]++;
    s->gold[p] = (uint8_t)(s->gold[p] + HW_GOLD_ITEM);
  }
}

/* ── noise, wounds, the dragon ─────────────────────────────────────── */

/* player p makes n noise (n < 0: hushes); `hushable` for the player whose turn it is */
static void noise(hw_state *s, int p, int n, bool hushable) {
  if (s->status[p] != ST_IN) return;
  if (n > 0) {
    if (hushable) {
      int a = n < s->hush ? n : s->hush;
      s->hush = (int16_t)(s->hush - a), n -= a;
    }
    if (n > s->supply[p]) n = s->supply[p];
    s->pile[p] = (uint8_t)(s->pile[p] + n), s->supply[p] = (uint8_t)(s->supply[p] - n);
  } else if (n < 0) {
    int a = -n < s->pile[p] ? -n : s->pile[p];
    s->pile[p] = (uint8_t)(s->pile[p] - a), s->supply[p] = (uint8_t)(s->supply[p] + a);
    if (hushable) s->hush = (int16_t)(s->hush + (-n - a));
  }
}

static void start_countdown(hw_state *s, int p) {
  if (s->cd_holder < 0) s->cd_holder = (int16_t)p, s->cd_step = 0;
}

static bool anyone_in(const hw_state *s) {
  for (int p = 0; p < s->players; p++)
    if (s->status[p] == ST_IN) return true;
  return false;
}

static void game_over(hw_state *s) {
  int best = -1, bs = -1, bv = -1;
  for (int p = 0; p < s->players; p++) {
    int sc = hw_score(s, p), v = s->status[p] == ST_OUT && s->ko_deep[p] ? 0 : hw_carry_value(s, p);
    if (sc > bs || (sc == bs && v >= bv)) best = p, bs = sc, bv = v; /* later seats win the last tie */
  }
  s->winner = (int16_t)best;
  s->phase = PH_OVER;
}

static void knock_out(hw_state *s, int p) {
  if (s->status[p] != ST_IN) return;
  s->status[p] = ST_OUT;
  s->ko_deep[p] = s->room[p] < HW_ROOMS && HW_ROOM[s->room[p]].deep;
  ev(s, EV_KO, p, s->ko_deep[p], 0);
  start_countdown(s, p);
}

/* a wound from the supply (a fang) */
static void wound(hw_state *s, int p, int n) {
  for (int i = 0; i < n && s->status[p] == ST_IN; i++) {
    s->wounds[p]++;
    /* the wound cube comes from the supply, else from the pile or the bag (every cube is somewhere) */
    if (s->supply[p]) s->supply[p]--;
    else if (s->pile[p]) s->pile[p]--;
    else if (s->bag[p]) s->bag[p]--;
    if (s->wounds[p] >= HW_HEALTH) knock_out(s, p);
  }
}
static void heal(hw_state *s, int p, int n) {
  int a = n < s->wounds[p] ? n : s->wounds[p];
  s->wounds[p] = (uint8_t)(s->wounds[p] - a), s->supply[p] = (uint8_t)(s->supply[p] + a);
}

static void start_wake(hw_state *s, int extra, int then) {
  for (int p = 0; p < s->players; p++) s->bag[p] = (uint8_t)(s->bag[p] + s->pile[p]), s->pile[p] = 0;
  s->wake_left = (int16_t)hw_wake_size(s, extra);
  s->wake_then = (int16_t)then;
  s->wake_pending = 0;
  s->phase = PH_WAKE;
  ev(s, EV_WAKE, s->wake_left, extra, 0);
}

/* ── turns ─────────────────────────────────────────────────────────── */

static void play_card(hw_state *s, int p, int t) {
  const hw_card *c = &HW_CARD[t];
  s->zone[p][Z_HAND][t]--;
  s->zone[p][Z_PLAY][t]++;
  s->played[t]++;
  s->skill = (int16_t)(s->skill + c->skill), s->sword = (int16_t)(s->sword + c->sword), s->boot = (int16_t)(s->boot + c->boot);
  s->rune = (int16_t)(s->rune + c->rune), s->trash_left = (int16_t)(s->trash_left + c->trash);
  s->gold[p] = (uint8_t)(s->gold[p] + c->gold);
  if (c->heal) heal(s, p, c->heal);
  if (c->noise) noise(s, p, c->noise, true);
  if (c->kind == K_HERO) {
    if (c->fx == FX_RINGLEADER) s->skill = (int16_t)(s->skill + s->heroes), s->leaders++;
    else s->skill = (int16_t)(s->skill + s->leaders);
    s->heroes++;
  }
  s->draw_left = (int16_t)(s->draw_left + c->draw);
}

/* after the hand (and what it drew) is played: removals first, then free choices */
static void to_act(hw_state *s) {
  int p = s->cur;
  if (s->trash_left > 0 && hw_count(s, p, Z_PLAY) + hw_count(s, p, Z_DISC) > 0) s->phase = PH_TRASH;
  else s->trash_left = 0, s->phase = PH_ACT;
}

static void end_turn(hw_state *s);

void hw_begin_turn(hw_state *s, int p) {
  s->cur = (int16_t)p;
  s->turns++;
  s->skill = s->sword = s->boot = s->rune = s->hush = s->trash_left = s->stopped = s->heroes = s->leaders = 0;
  s->ending = 0, s->draw_left = 0;
  memset(s->played, 0, sizeof s->played);
  if (s->turns > HW_TURN_CAP) { /* the guard: everyone still inside is knocked out */
    for (int q = 0; q < s->players; q++) knock_out(s, q);
    game_over(s);
    return;
  }
  /* the whole open hand is played, in card order */
  for (int t = 0; t < HW_NCARDS; t++)
    while (s->zone[p][Z_HAND][t]) play_card(s, p, t);
  ev(s, EV_PLAYED, p, 0, 0);
  if (s->draw_left > 0) start_draw(s, p, s->draw_left, AFTER_PLAY);
  else to_act(s);
}

/* the next seat inside; the countdown holder's seat ticks the countdown */
static void advance(hw_state *s) {
  if (!anyone_in(s)) { game_over(s); return; }
  int from = s->cur;
  for (int k = 1; k <= s->players; k++) {
    int q = (from + k) % s->players;
    if (s->status[q] == ST_IN) { hw_begin_turn(s, q); return; }
    if (q == s->cd_holder) {
      s->cur = (int16_t)q;
      s->cd_step++;
      ev(s, EV_COUNTDOWN, q, s->cd_step, 0);
      if (s->cd_step >= 4) {
        for (int r = 0; r < s->players; r++) knock_out(s, r);
        game_over(s);
        return;
      }
      start_wake(s, s->cd_step, THEN_ADVANCE);
      return;
    }
  }
  game_over(s);
}

static void after_refill(hw_state *s) {
  if (!s->first_turn_done) { /* setup: the opening row came up, now the deal */
    s->deal_p = 0;
    start_draw(s, 0, HW_HAND, AFTER_DEAL);
    return;
  }
  if (s->wake_pending) { start_wake(s, 0, THEN_DRAW); return; }
  if (s->status[s->cur] == ST_IN) start_draw(s, s->cur, HW_HAND, AFTER_TURN);
  else advance(s);
}

static void settle(hw_state *s) {
  for (int guard = 0; guard < 64; guard++) {
    switch (s->phase) {
    case PH_DRAW: {
      int p = s->drawer;
      if (s->draw_left > 0 && !hw_count(s, p, Z_DECK)) {
        if (!hw_count(s, p, Z_DISC)) s->draw_left = 0;
        else {
          for (int t = 0; t < HW_NCARDS; t++) s->zone[p][Z_DECK][t] = s->zone[p][Z_DISC][t], s->zone[p][Z_DISC][t] = 0;
          ev(s, EV_RESHUFFLE, p, 0, 0);
        }
      }
      if (s->draw_left > 0) return;
      if (s->after_draw == AFTER_DEAL) {
        s->deal_p++;
        if (s->deal_p < s->players) start_draw(s, s->deal_p, HW_HAND, AFTER_DEAL);
        else { s->first_turn_done = 1; s->cur = 0; s->turns = 0; hw_begin_turn(s, 0); }
      } else if (s->after_draw == AFTER_TURN) advance(s);
      else to_act(s);
      break;
    }
    case PH_REFILL: {
      int slot = -1, left = 0;
      for (int i = 0; i < HW_ROW && slot < 0; i++)
        if (s->row[i] < 0) slot = i;
      for (int t = 0; t < HW_NCARDS; t++) left += s->warren[t];
      if (slot >= 0 && left > 0) { s->refill_slot = (int16_t)slot; return; }
      s->refill_slot = -1;
      after_refill(s);
      break;
    }
    case PH_WAKE:
      if (s->wake_left > 0 && bag_total(s) > 0) return;
      s->wake_left = 0;
      if (!anyone_in(s) && s->wake_then == THEN_DRAW) { game_over(s); return; }
      if (s->wake_then == THEN_DRAW) {
        if (s->status[s->cur] == ST_IN) start_draw(s, s->cur, HW_HAND, AFTER_TURN);
        else advance(s);
      } else advance(s);
      break;
    default: return;
    }
  }
}

static void end_turn(hw_state *s) {
  int p = s->cur;
  for (int t = 0; t < HW_NCARDS; t++) {
    s->zone[p][Z_DISC][t] = (uint8_t)(s->zone[p][Z_DISC][t] + s->zone[p][Z_PLAY][t] + s->zone[p][Z_HAND][t]);
    s->zone[p][Z_PLAY][t] = s->zone[p][Z_HAND][t] = 0;
  }
  s->ending = 1;
  s->trash_left = 0;
  s->wake_pending = 0;
  s->phase = PH_REFILL;
  settle(s);
}

/* ── moves ─────────────────────────────────────────────────────────── */

static int carry_cap(const hw_state *s, int p) { return 1 + (s->satchels[p] ? 1 : 0); }

/* the one way into room `to` along edge e the table offers: a walk when it costs no wound, else a rune step when
 * there is one, else a walk that wounds; BK_MOVE_NONE when neither is allowed */
static bk_move tunnel_move(const hw_state *s, int e, int to) {
  int p = s->cur;
  const hw_edge *d = &HW_EDGE[e];
  if (d->locked && !s->keys[p]) return BK_MOVE_NONE;
  if (to == HW_OUTSIDE && !hw_carried(s, p)) return BK_MOVE_NONE;
  bool walk = !s->stopped && s->boot >= d->boots;
  bool rune = s->rune > 0;
  int hurt = d->fangs > s->sword ? d->fangs - s->sword : 0;
  if (walk && !hurt) return bk_move_pack(M_GO, e, to, 0, 0, 0, 0, 0);
  if (rune) return bk_move_pack(M_RUNE, e, to, 0, 0, 0, 0, 0);
  if (walk) return bk_move_pack(M_GO, e, to, 0, 0, 0, 0, 0);
  return BK_MOVE_NONE;
}

#define PUSH(m)                                    \
  do {                                             \
    if (n < cap) out[n] = (m);                     \
    n++;                                           \
  } while (0)

int hw_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  const hw_state *s = state;
  int n = 0, p = s->cur;
  if (s->phase == PH_TRASH) {
    for (int t = 0; t < HW_NCARDS; t++)
      if (s->zone[p][Z_PLAY][t] || s->zone[p][Z_DISC][t]) PUSH(bk_move_pack(M_TRASH, t, 0, 0, 0, 0, 0, 0));
    PUSH(bk_move_pack(M_TRASH_DONE, 0, 0, 0, 0, 0, 0, 0));
    return n < cap ? n : cap;
  }
  if (s->phase != PH_ACT) return 0;
  /* the row: each card type once (its first slot) */
  for (int i = 0; i < HW_ROW; i++) {
    int t = s->row[i];
    if (t < 0) continue;
    bool dup = false;
    for (int j = 0; j < i; j++) dup |= s->row[j] == t;
    if (dup) continue;
    const hw_card *c = &HW_CARD[t];
    if (c->kind == K_MONSTER) { if (s->sword >= c->cost) PUSH(bk_move_pack(M_FIGHT, i, 0, 0, 0, 0, 0, 0)); }
    else if (c->kind == K_DEVICE) { if (s->skill >= c->cost) PUSH(bk_move_pack(M_DEVICE, i, 0, 0, 0, 0, 0, 0)); }
    else if (s->skill >= c->cost) PUSH(bk_move_pack(M_BUY, i, 0, 0, 0, 0, 0, 0));
  }
  for (int c = C_SELLSWORD; c <= C_LEDGER; c++)
    if (s->stock[c - C_SELLSWORD] && s->skill >= HW_CARD[c].cost) PUSH(bk_move_pack(M_RESERVE, c, 0, 0, 0, 0, 0, 0));
  if (s->sword >= HW_CARD[C_RAT].cost) PUSH(bk_move_pack(M_RAT, 0, 0, 0, 0, 0, 0, 0));
  /* tunnels */
  int here = s->room[p];
  for (int e = 0; e < HW_NEDGES; e++) {
    int to;
    if (!hw_edge_from(e, here, &to)) continue;
    bk_move m = tunnel_move(s, e, to);
    if (m != BK_MOVE_NONE) PUSH(m);
  }
  if (here < HW_ROOMS && s->treasure[here] && hw_carried(s, p) < carry_cap(s, p)) PUSH(bk_move_pack(M_TAKE, here, 0, 0, 0, 0, 0, 0));
  if (here < HW_ROOMS && HW_ROOM[here].kind == RM_SHOP && s->gold[p] >= HW_GOLD_ITEM) {
    if (s->goods[G_KEY] && !s->keys[p]) PUSH(bk_move_pack(M_SHOP, G_KEY, 0, 0, 0, 0, 0, 0));
    if (s->goods[G_SATCHEL] && !s->satchels[p]) PUSH(bk_move_pack(M_SHOP, G_SATCHEL, 0, 0, 0, 0, 0, 0));
    if (s->goods[G_CROWN]) PUSH(bk_move_pack(M_SHOP, G_CROWN, 0, 0, 0, 0, 0, 0));
  }
  PUSH(bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0));
  return n < cap ? n : cap;
}

int hw_turn(const void *state, void *user) {
  (void)user;
  const hw_state *s = state;
  switch (s->phase) {
  case PH_DRAW: return s->draw_left > 0 ? BK_CHANCE : s->cur;
  case PH_REFILL: case PH_WAKE: case PH_SECRET: return BK_CHANCE;
  default: return s->cur;
  }
}

bool hw_terminal(const void *state, void *user) {
  (void)user;
  return ((const hw_state *)state)->phase == PH_OVER;
}

int hw_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user) {
  (void)user;
  const hw_state *s = state;
  int n = 0;
  switch (s->phase) {
  case PH_DRAW:
    for (int t = 0; t < HW_NCARDS && n < cap; t++)
      if (s->zone[s->drawer][Z_DECK][t]) out[n] = bk_move_pack(M_DRAW, t, 0, 0, 0, 0, 0, 0), weight[n++] = s->zone[s->drawer][Z_DECK][t];
    break;
  case PH_REFILL:
    for (int t = 0; t < HW_NCARDS && n < cap; t++)
      if (s->warren[t]) out[n] = bk_move_pack(M_REVEAL, s->refill_slot, t, 0, 0, 0, 0, 0), weight[n++] = s->warren[t];
    break;
  case PH_WAKE:
    for (int p = 0; p < s->players && n < cap; p++)
      if (s->bag[p]) out[n] = bk_move_pack(M_CUBE, p, 0, 0, 0, 0, 0, 0), weight[n++] = s->bag[p];
    if (s->bag_dragon && n < cap) out[n] = bk_move_pack(M_CUBE, HW_MAX_P, 0, 0, 0, 0, 0, 0), weight[n++] = s->bag_dragon;
    break;
  case PH_SECRET: {
    bool major = s->secret_room >= 0 && HW_ROOM[s->secret_room].kind == RM_MAJOR;
    for (int k = major ? HW_FIRST_MAJOR : 0; k < (major ? HW_NSECRETS : HW_FIRST_MAJOR) && n < cap; k++)
      if (s->pool[k]) out[n] = bk_move_pack(M_SECRET, k, 0, 0, 0, 0, 0, 0), weight[n++] = s->pool[k];
    break;
  }
  default: break;
  }
  return n;
}

/* ── applying ──────────────────────────────────────────────────────── */

static void arrive(hw_state *s, int p, int to) {
  s->room[p] = (uint8_t)to;
  if (to == HW_OUTSIDE) {
    s->status[p] = ST_ESCAPED;
    ev(s, EV_ESCAPE, p, hw_carry_value(s, p), 0);
    start_countdown(s, p);
    end_turn(s);
    return;
  }
  if (HW_ROOM[to].kind == RM_CRYSTAL) s->stopped = 1;
  if (s->cache[to]) {
    bool major = HW_ROOM[to].kind == RM_MAJOR;
    int left = 0;
    for (int k = major ? HW_FIRST_MAJOR : 0; k < (major ? HW_NSECRETS : HW_FIRST_MAJOR); k++) left += s->pool[k];
    if (left) {
      s->secret_room = (int16_t)to;
      s->phase = PH_SECRET;
    } else s->cache[to] = 0;
  }
}

static void secret(hw_state *s, int k) {
  int p = s->cur, r = s->secret_room;
  const hw_secret *x = &HW_SECRET[k];
  if (s->pool[k]) s->pool[k]--;
  if (r >= 0) s->cache[r] = 0;
  s->gold[p] = (uint8_t)(s->gold[p] + x->gold);
  if (x->heal) heal(s, p, x->heal);
  s->skill = (int16_t)(s->skill + x->skill), s->boot = (int16_t)(s->boot + x->boot);
  s->cache_pts[p] = (uint8_t)(s->cache_pts[p] + x->pts);
  ev(s, EV_SECRET, p, k, r);
  s->secret_room = -1;
  s->phase = PH_ACT;
}

/* a card's reward or device effect that draws: the drawn cards are played at once */
static void reward(hw_state *s, int p, const hw_card *c, bool device) {
  s->gold[p] = (uint8_t)(s->gold[p] + c->gold);
  if (c->heal) heal(s, p, c->heal);
  if (device) s->rune = (int16_t)(s->rune + c->rune);
  if (c->fx == FX_GONG)
    for (int q = 0; q < s->players; q++)
      if (q != p) noise(s, q, HW_GONG_NOISE, false);
  if (c->draw) {
    s->draw_left = 0;
    start_draw(s, p, c->draw, AFTER_PLAY);
    settle(s);
  }
}

void hw_apply(void *state, bk_move mv, void *user) {
  (void)user;
  hw_state *s = state;
  int kind = bk_move_field(mv, 0), a = bk_move_field(mv, 1), b = bk_move_field(mv, 2);
  int p = s->cur;
  switch (kind) {
  case M_DRAW: {
    int d = s->drawer;
    if (!s->zone[d][Z_DECK][a]) return;
    s->zone[d][Z_DECK][a]--;
    s->zone[d][Z_HAND][a]++;
    s->draw_left--;
    ev(s, EV_DRAW, d, a, s->after_draw);
    if (s->after_draw == AFTER_PLAY) play_card(s, d, a);
    settle(s);
    return;
  }
  case M_REVEAL:
    if (a < HW_ROW && b < HW_NCARDS && s->warren[b]) {
      s->warren[b]--;
      s->row[a] = (int8_t)b;
      if (HW_CARD[b].mark && s->first_turn_done) s->wake_pending = 1;
      ev(s, EV_REVEAL, a, b, HW_CARD[b].mark);
    }
    settle(s);
    return;
  case M_CUBE:
    if (a < HW_MAX_P) {
      if (s->bag[a]) s->bag[a]--;
      if (s->status[a] == ST_IN) {
        s->wounds[a]++;
        if (s->wounds[a] >= HW_HEALTH) knock_out(s, a);
      } else s->supply[a]++;
    } else if (s->bag_dragon) s->bag_dragon--;
    s->wake_left--;
    ev(s, EV_CUBE, a, s->wake_left, 0);
    settle(s);
    return;
  case M_SECRET:
    secret(s, a);
    return;
  default: break;
  }
  s->moves_played++;
  s->ev[0] = EV_NONE;
  switch (kind) {
  case M_BUY: {
    int t = s->row[a];
    s->skill = (int16_t)(s->skill - HW_CARD[t].cost);
    s->zone[p][Z_DISC][t]++;
    s->row[a] = -1;
    if (HW_CARD[t].acq_noise) noise(s, p, HW_CARD[t].acq_noise, true);
    ev(s, EV_BUY, p, t, a);
    break;
  }
  case M_DEVICE: {
    int t = s->row[a];
    s->skill = (int16_t)(s->skill - HW_CARD[t].cost);
    s->row[a] = -1;
    ev(s, EV_DEVICE, p, t, a);
    reward(s, p, &HW_CARD[t], true);
    break;
  }
  case M_FIGHT: {
    int t = s->row[a];
    s->sword = (int16_t)(s->sword - HW_CARD[t].cost);
    s->row[a] = -1;
    ev(s, EV_FIGHT, p, t, a);
    reward(s, p, &HW_CARD[t], false);
    break;
  }
  case M_RESERVE:
    s->skill = (int16_t)(s->skill - HW_CARD[a].cost);
    s->stock[a - C_SELLSWORD]--;
    s->zone[p][Z_DISC][a]++;
    ev(s, EV_BUY, p, a, -1);
    break;
  case M_RAT:
    s->sword = (int16_t)(s->sword - HW_CARD[C_RAT].cost);
    ev(s, EV_FIGHT, p, C_RAT, -1);
    reward(s, p, &HW_CARD[C_RAT], false);
    break;
  case M_GO: {
    const hw_edge *d = &HW_EDGE[a];
    int from = s->room[p];
    s->boot = (int16_t)(s->boot - d->boots);
    int hurt = d->fangs > s->sword ? d->fangs - s->sword : 0;
    s->sword = (int16_t)(s->sword - (d->fangs - hurt));
    ev(s, EV_GO, p, from, b);
    s->room[p] = (uint8_t)b;
    if (hurt) wound(s, p, hurt);
    if (s->status[p] != ST_IN) { end_turn(s); break; }
    arrive(s, p, b);
    break;
  }
  case M_RUNE: {
    int from = s->room[p];
    s->rune--;
    ev(s, EV_RUNE, p, from, b);
    arrive(s, p, b);
    break;
  }
  case M_TAKE: {
    int slot = s->carry[p][0] == HW_NO ? 0 : 1;
    s->carry[p][slot] = (uint8_t)a;
    s->treasure[a] = 0;
    if (s->rage < 6) s->rage++;
    ev(s, EV_TAKE, p, a, HW_ROOM[a].value);
    break;
  }
  case M_SHOP: {
    s->gold[p] = (uint8_t)(s->gold[p] - HW_GOLD_ITEM);
    if (a == G_KEY) s->keys[p]++;
    else if (a == G_SATCHEL) s->satchels[p]++;
    else s->crown_pts[p] = (uint8_t)(s->crown_pts[p] + 10 - (3 - s->goods[G_CROWN]));
    s->goods[a]--;
    ev(s, EV_SHOP, p, a, 0);
    break;
  }
  case M_TRASH:
    if (s->zone[p][Z_PLAY][a]) s->zone[p][Z_PLAY][a]--;
    else if (s->zone[p][Z_DISC][a]) s->zone[p][Z_DISC][a]--;
    ev(s, EV_TRASH, p, a, 0);
    s->trash_left--;
    to_act(s);
    break;
  case M_TRASH_DONE:
    s->trash_left = 0;
    s->phase = PH_ACT;
    break;
  case M_END:
    ev(s, EV_END, p, 0, 0);
    end_turn(s);
    break;
  default: break;
  }
}

/* ── the CPU's view ────────────────────────────────────────────────── */

/* what a turn of this player's deck gives on average: skill, swords, boots per turn */
static void deck_rate(const hw_state *s, int p, float *skill, float *sword, float *boot, float *gold) {
  float n = 0, sk = 0, sw = 0, bo = 0, go = 0, dr = 0;
  for (int z = 0; z < HW_NZONES; z++)
    for (int t = 0; t < HW_NCARDS; t++) {
      float c = (float)s->zone[p][z][t];
      if (!c) continue;
      const hw_card *d = &HW_CARD[t];
      n += c, sk += c * d->skill, sw += c * d->sword, bo += c * (d->boot + 1.5f * d->rune), go += c * d->gold, dr += c * d->draw;
    }
  if (n < 1) n = 1;
  float hand = (float)HW_HAND * (1.0f + dr / n);
  *skill = hand * sk / n, *sword = hand * sw / n, *boot = hand * bo / n, *gold = hand * go / n;
}

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* the points this player should end with, as the CPU estimates it */
static float expect(const hw_state *s, int p) {
  float now = (float)(hw_card_pts(s, p) + s->gold[p] + s->cache_pts[p] + s->crown_pts[p]);
  if (s->status[p] == ST_ESCAPED) return now + (float)hw_carry_value(s, p) + HW_ESCAPE_BONUS;
  if (s->status[p] == ST_OUT) return s->ko_deep[p] ? 0.0f : now + (float)hw_carry_value(s, p);
  float sk, sw, bo, go;
  deck_rate(s, p, &sk, &sw, &bo, &go);
  float pace = fmaxf(1.2f, bo + 0.25f * sw); /* boots a turn (swords pay fangs) */
  int key = s->keys[p] > 0, room = s->room[p];
  /* the danger: this player's share of the cubes the dragon will draw from, a wake about every other turn */
  float mine = (float)(s->pile[p] + s->bag[p]), all = (float)(pile_total(s) + bag_total(s));
  float per_turn = all > 0 ? 0.55f * (float)hw_wake_size(s, 0) * mine / all : 0;
  float life = (float)(HW_HEALTH - s->wounds[p]);
  /* turns left before the countdown ends the game */
  float clock = s->cd_holder >= 0 ? (float)(4 - s->cd_step) : 99.0f;
  float future = 2.2f * (sk * 0.45f + sw * 0.25f + go) * fminf(clock, 6.0f) / 6.0f; /* what the deck still earns */
  bool deep_now = room < HW_ROOMS && HW_ROOM[room].deep;
  float best;
  int carried = hw_carried(s, p);
  if (carried) {
    float turns = (float)hw_exit_cost(room, key) / pace;
    float hits = turns * per_turn;
    float live = clampf(1.15f - hits / fmaxf(life, 0.5f), 0, 1);
    if (turns > clock) live *= clampf(1.0f - (turns - clock) * 0.6f, 0, 1);
    float keep = now + (float)hw_carry_value(s, p);
    best = live * (keep + HW_ESCAPE_BONUS + future * 0.4f) + (1 - live) * (deep_now ? 0.05f * keep : keep);
    /* a second treasure with a satchel */
    if (carried < carry_cap(s, p))
      for (int r = 0; r < HW_ROOMS; r++) {
        if (!s->treasure[r]) continue;
        float tt = (float)(hw_room_distance(room, r, key) + hw_exit_cost(r, key)) / pace;
        float lv = clampf(1.15f - tt * per_turn / fmaxf(life, 0.5f), 0, 1);
        if (tt > clock) lv *= clampf(1.0f - (tt - clock) * 0.6f, 0, 1);
        float v = lv * (keep + HW_ROOM[r].value + HW_ESCAPE_BONUS + future * 0.4f) + (1 - lv) * (HW_ROOM[r].deep ? 0.05f * keep : keep);
        if (v > best) best = v;
      }
  } else {
    best = now * (deep_now ? 0.3f : 1.0f) + future * 0.3f; /* no treasure: a rescue at most */
    for (int r = 0; r < HW_ROOMS; r++) {
      if (!s->treasure[r]) continue;
      float tt = (float)(hw_room_distance(room, r, key) + hw_exit_cost(r, key)) / pace + 0.4f;
      float lv = clampf(1.15f - tt * per_turn / fmaxf(life, 0.5f), 0, 1);
      if (tt > clock) lv *= clampf(1.0f - (tt - clock) * 0.6f, 0, 1);
      /* a long road costs: the others get out and start the countdown first */
      float v = lv * (now + HW_ROOM[r].value + HW_ESCAPE_BONUS + future) + (1 - lv) * (HW_ROOM[r].deep ? 0.05f * now : now) - 1.6f * tt;
      if (v > best) best = v;
    }
  }
  return best;
}

void hw_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) {
  const hw_state *s = state;
  (void)user;
  for (int p = 0; p < BK_MAX_SEATS; p++) score[p] = 0;
  if (s->phase == PH_OVER) {
    for (int p = 0; p < s->players; p++) score[p] = p == s->winner ? BK_WIN - (float)s->moves_played : BK_LOSS;
    return;
  }
  for (int p = 0; p < s->players; p++) score[p] = expect(s, p);
}

/* the playout: a sensible burglar (take, fight, buy dear, walk toward the goal, then end) */
bk_move hw_playout(const void *state, const bk_move *moves, int n, cw_rng *rng, void *user) {
  (void)user;
  const hw_state *s = state;
  if (cw_rng_float(rng) < 0.15f) return moves[cw_rng_int(rng, 0, n - 1)];
  int p = s->cur, key = s->keys[p] > 0, room = s->room[p];
  int goal = HW_OUTSIDE;
  if (!hw_carried(s, p)) {
    int bd = 999;
    for (int r = 0; r < HW_ROOMS; r++)
      if (s->treasure[r]) {
        int d = hw_room_distance(room, r, key) * 3 - HW_ROOM[r].value / 5;
        if (d < bd) bd = d, goal = r;
      }
  }
  int best = 0;
  float bs = -1e9f;
  for (int i = 0; i < n; i++) {
    int k = bk_move_field(moves[i], 0), a = bk_move_field(moves[i], 1), b = bk_move_field(moves[i], 2);
    float v = 0;
    switch (k) {
    case M_TAKE: v = 30; break;
    case M_FIGHT: v = 14 + HW_CARD[s->row[a]].gold; break;
    case M_RAT: v = 9; break;
    case M_BUY: v = 8 + HW_CARD[s->row[a]].cost; break;
    case M_DEVICE: v = 6; break;
    case M_RESERVE: v = 5 + HW_CARD[a].cost * 0.5f; break;
    case M_GO: case M_RUNE: {
      int d0 = hw_room_distance(room, goal, key), d1 = hw_room_distance(b, goal, key);
      v = d1 < d0 ? 12 + (float)(d0 - d1) : 1;
      break;
    }
    case M_SHOP: v = a == G_CROWN ? 7 : 4; break;
    case M_TRASH: v = a == C_CLATTER ? 9 : a == C_PILFER ? 4 : -2; break;
    case M_TRASH_DONE: v = 3; break;
    case M_END: v = 2; break;
    default: break;
    }
    if (v > bs) bs = v, best = i;
  }
  return moves[best];
}

static const char *room_name(int r) { return r == HW_OUTSIDE ? "the gate" : r < HW_ROOMS ? HW_ROOM[r].name : "?"; }

void hw_label(const void *state, bk_move mv, char *buf, size_t cap, void *user) {
  (void)user;
  const hw_state *s = state;
  int k = bk_move_field(mv, 0), a = bk_move_field(mv, 1), b = bk_move_field(mv, 2);
  switch (k) {
  case M_BUY: snprintf(buf, cap, "buy %s", s->row[a] >= 0 ? HW_CARD[s->row[a]].name : "?"); break;
  case M_FIGHT: snprintf(buf, cap, "fight %s", s->row[a] >= 0 ? HW_CARD[s->row[a]].name : "?"); break;
  case M_DEVICE: snprintf(buf, cap, "use %s", s->row[a] >= 0 ? HW_CARD[s->row[a]].name : "?"); break;
  case M_RESERVE: snprintf(buf, cap, "buy %s", HW_CARD[a].name); break;
  case M_RAT: snprintf(buf, cap, "fight the Cave Rat"); break;
  case M_GO: snprintf(buf, cap, "walk to %s", room_name(b)); break;
  case M_RUNE: snprintf(buf, cap, "rune step to %s", room_name(b)); break;
  case M_TAKE: snprintf(buf, cap, "take the treasure (%d)", HW_ROOM[a].value); break;
  case M_SHOP: snprintf(buf, cap, "buy a %s", HW_GOOD_NAME[a]); break;
  case M_TRASH: snprintf(buf, cap, "remove %s", HW_CARD[a].name); break;
  case M_TRASH_DONE: snprintf(buf, cap, "remove nothing more"); break;
  case M_END: snprintf(buf, cap, "end the turn"); break;
  case M_DRAW: snprintf(buf, cap, "draw %s", HW_CARD[a].name); break;
  case M_REVEAL: snprintf(buf, cap, "row %d: %s", a, b < HW_NCARDS ? HW_CARD[b].name : "?"); break;
  case M_CUBE: snprintf(buf, cap, "the dragon draws %s cube", a < HW_MAX_P ? "a burglar's" : "its own"); break;
  case M_SECRET: snprintf(buf, cap, "cache: %s", HW_SECRET[a].name); break;
  default: snprintf(buf, cap, "move %d", k);
  }
}

uint64_t hw_hash(const hw_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

void hw_game(bk_game *g, int players) {
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(hw_state);
  g->moves = hw_moves;
  g->apply = hw_apply;
  g->turn = hw_turn;
  g->terminal = hw_terminal;
  g->evaluate = hw_evaluate;
  g->outcomes = hw_outcomes;
  g->playout = hw_playout;
}

/* the planner: the current burglar's turn alone, to its end */
static bool plan_terminal(const void *state, void *user) {
  (void)user;
  const hw_state *s = state;
  return s->phase == PH_OVER || s->ending;
}
static const int LEVELS[3] = { 0, 1, 2 };

void hw_search_game(bk_game *g, int players, int level) {
  hw_game(g, players);
  g->user = (void *)&LEVELS[level < 0 ? 0 : level > 2 ? 2 : level];
  g->terminal = plan_terminal;
}

float hw_tune[6];

void hw_cpu_options(int level, uint64_t seed, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->seed = seed;
  o->kind = CW_SEARCH_MCTS;
  o->playout_depth = -1;
  o->reward_scale = 8.0f;
  o->uct_c = 0.9f;
  if (level <= 0) o->max_nodes = 150, o->mistake = 0.45f, o->mistake_spread = 5;
  else if (level == 1) o->max_nodes = 600, o->mistake = 0.2f, o->mistake_spread = 3;
  else o->max_nodes = 20000, o->mistake = 0.0f;
  if (hw_tune[0] > 0) {
    int l = level < 0 ? 0 : level > 2 ? 2 : level;
    o->max_nodes = (int64_t)hw_tune[l * 2], o->mistake = hw_tune[l * 2 + 1];
  }
  o->tree_nodes = 16384;
}
