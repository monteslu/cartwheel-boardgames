/* Sunpeak Trail: the rules. See rules.h. */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const sp_card SP_CARDS[SP_NCARDS] = {
  [C_BUSH] = { "Bushwalker", SP_K_JUNGLE, 1, 0, 0, 0, 0, 0, "jungle 1" },
  [C_PEDDLER] = { "Peddler", SP_K_COIN, 1, 0, 0, 0, 0, 0, "1 coin" },
  [C_OARS] = { "Oarsman", SP_K_WATER, 1, 0, 0, 0, 0, 0, "water 1" },
  [C_RANGER] = { "Ranger", SP_K_JUNGLE, 2, 3, 0, 0, 0, 0, "jungle 2" },
  [C_WAYFINDER] = { "Wayfinder", SP_K_JUNGLE, 3, 5, 0, 0, 0, 0, "jungle 3" },
  [C_VINEBLADE] = { "Vine Blade", SP_K_JUNGLE, 6, 3, 1, 0, 0, 0, "jungle 6, once" },
  [C_RIVERPILOT] = { "River Pilot", SP_K_WATER, 2, 2, 0, 0, 0, 0, "water 2" },
  [C_CANOE] = { "Canoe Crew", SP_K_WATER, 4, 4, 0, 0, 0, 0, "water 4" },
  [C_MERCHANT] = { "Merchant", SP_K_COIN, 2, 2, 0, 0, 0, 0, "2 coins" },
  [C_BANKER] = { "Banker", SP_K_COIN, 3, 4, 0, 0, 0, 0, "3 coins" },
  [C_GOLDCACHE] = { "Gold Cache", SP_K_COIN, 4, 3, 1, 0, 0, 0, "4 coins, once" },
  [C_DRIFTER] = { "Drifter", SP_K_WILD, 1, 2, 0, 0, 0, 0, "any terrain 1" },
  [C_WANDERER] = { "Wanderer", SP_K_WILD, 2, 4, 0, 0, 0, 0, "any terrain 2" },
  [C_GLIDER] = { "Glider", SP_K_WILD, 4, 4, 1, 0, 0, 0, "any terrain 4, once" },
  [C_LOOKOUT] = { "Lookout", SP_K_ACTION, 0, 4, 0, 2, 0, 0, "draw 2 cards" },
  [C_ALMANAC] = { "Almanac", SP_K_ACTION, 0, 2, 1, 3, 0, 0, "draw 3 cards, once" },
  [C_BOTANIST] = { "Botanist", SP_K_ACTION, 0, 4, 0, 1, 1, 0, "draw 1, then remove 1" },
  [C_DIARY] = { "Field Diary", SP_K_ACTION, 0, 3, 1, 2, 2, 0, "draw 2, remove up to 2, once" },
  [C_GUIDE] = { "Local Guide", SP_K_ACTION, 0, 5, 0, 0, 0, 1, "move 1 hex, any need" },
  [C_FIND_VINE] = { "Vine Find", SP_K_JUNGLE, 2, 0, 1, 0, 0, 0, "jungle 2, once" },
  [C_FIND_PADDLE] = { "Paddle Find", SP_K_WATER, 2, 0, 1, 0, 0, 0, "water 2, once" },
  [C_FIND_COIN] = { "Coin Find", SP_K_COIN, 2, 0, 1, 0, 0, 0, "2 coins, once" },
  [C_FIND_CHARM] = { "Charm Find", SP_K_WILD, 1, 0, 1, 0, 0, 0, "any terrain 1, once" },
};

static const int START_MARKET[SP_MARKET] = { C_RANGER, C_RIVERPILOT, C_MERCHANT, C_DRIFTER, C_ALMANAC, C_BOTANIST };
enum { AFTER_ACT = PH_ACT, AFTER_TRASH = PH_TRASH, AFTER_END = 20, AFTER_DEAL = 21 };

const sp_map *sp_map_of(const sp_state *s) { return sp_map_get(s->map); }

int sp_count(const sp_state *s, int p, int zone) {
  int n = 0;
  for (int t = 0; t < SP_NCARDS; t++) n += s->zone[p][zone][t];
  return n;
}
int sp_owned(const sp_state *s, int p) { return sp_count(s, p, Z_DECK) + sp_count(s, p, Z_HAND) + sp_count(s, p, Z_PLAY) + sp_count(s, p, Z_DISC); }

int sp_card_half(int t) {
  const sp_card *c = &SP_CARDS[t];
  return c->kind == SP_K_COIN || c->kind == SP_K_WILD ? 2 * c->power : 1;
}
int sp_card_power(int t, int kind) {
  const sp_card *c = &SP_CARDS[t];
  if (c->kind == SP_K_WILD) return c->power;
  if (kind == SP_JUNGLE && c->kind == SP_K_JUNGLE) return c->power;
  if (kind == SP_WATER && c->kind == SP_K_WATER) return c->power;
  if (kind == SP_VILLAGE && c->kind == SP_K_COIN) return c->power;
  return 0;
}

bool sp_occupied(const sp_state *s, int hex, int except) {
  for (int p = 0; p < s->players; p++)
    if (p != except && s->pos[p] == hex) return true;
  return false;
}

bool sp_reserve_open(const sp_state *s) {
  for (int i = 0; i < SP_MARKET; i++)
    if (s->market[i] < 0) return true;
  return false;
}
static bool in_market(const sp_state *s, int t) {
  for (int i = 0; i < SP_MARKET; i++)
    if (s->market[i] == t) return true;
  return false;
}
bool sp_buyable(const sp_state *s, int t) {
  if (t < SP_FIRST_MARKET || t > SP_LAST_MARKET || !s->stock[t]) return false;
  return in_market(s, t) || sp_reserve_open(s);
}

/* ── setup ─────────────────────────────────────────────────────────── */

static void start_draw(sp_state *s, int p, int n, int after) {
  s->phase = PH_DRAW;
  s->drawer = (int16_t)p;
  s->draw_left = (int16_t)n;
  s->after_draw = (int16_t)after;
}
static void settle(sp_state *s);

void sp_init(sp_state *s, int players, int map, uint64_t seed) {
  memset(s, 0, sizeof *s);
  if (players < 2) players = 2;
  if (players > SP_MAX_P) players = SP_MAX_P;
  if (map < 0 || map >= SP_NMAPS) map = 0;
  const sp_map *m = sp_map_get(map);
  s->players = (int16_t)players, s->map = (int16_t)map;
  s->winner = -1, s->owe_hex = -1, s->owe_block = -1;
  for (int p = 0; p < players; p++) {
    s->pos[p] = m->start[p];
    s->zone[p][Z_DECK][C_BUSH] = 3, s->zone[p][Z_DECK][C_PEDDLER] = 4, s->zone[p][Z_DECK][C_OARS] = 1;
  }
  for (int p = players; p < SP_MAX_P; p++) s->pos[p] = SP_NO;
  for (int t = SP_FIRST_MARKET; t <= SP_LAST_MARKET; t++) s->stock[t] = SP_STOCK;
  for (int i = 0; i < SP_MARKET; i++) s->market[i] = (int8_t)START_MARKET[i];
  cw_rng r;
  cw_rng_seed(&r, seed ^ 0x5a9b0c4ull);
  for (int c = 0; c < m->ncaves; c++) {
    s->cave_left[c] = SP_CAVE_FINDS;
    for (int k = 0; k < SP_CAVE_FINDS; k++) s->cave_find[c][k] = (uint8_t)(SP_FIRST_FIND + cw_rng_int(&r, 0, 3));
  }
  s->deal_p = 0;
  start_draw(s, 0, SP_HAND, AFTER_DEAL);
  settle(s);
}

/* a test start (the play tests): every explorer also holds a guide, a botanist and a field diary in its deck */
void sp_test_kit(sp_state *s) {
  for (int p = 0; p < s->players; p++) s->zone[p][Z_DECK][C_GUIDE]++, s->zone[p][Z_DECK][C_BOTANIST]++, s->zone[p][Z_DECK][C_DIARY]++;
}

/* ── movement ──────────────────────────────────────────────────────── */

static bool crosses_standing(const sp_state *s, const sp_map *m, int a, int b) {
  for (int k = 0; k < m->nblocks; k++)
    if (!s->block_owner[k] && sp_step_crosses(m, a, b, k)) return true;
  return false;
}

/* the cheapest cost to each hex a card of `power` takes the current player to over terrain `kind` (255 not
 * reached); parent for the path */
static void reach(const sp_state *s, int power, int kind, uint8_t cost[SP_MAX_HEX], uint8_t parent[SP_MAX_HEX]) {
  const sp_map *m = sp_map_of(s);
  memset(cost, 255, SP_MAX_HEX);
  int from = s->pos[s->cur];
  cost[from] = 0;
  parent[from] = SP_NO;
  uint8_t bucket[8][SP_MAX_HEX];
  int bn[8] = { 0 };
  bucket[0][bn[0]++] = (uint8_t)from;
  for (int c = 0; c <= power && c < 8; c++)
    for (int i = 0; i < bn[c]; i++) {
      int h = bucket[c][i];
      if (cost[h] != c) continue;
      if (h != from && m->hex[h].kind == SP_GOAL) continue; /* the goal ends a move */
      for (int k = 0; k < 6; k++) {
        int n = m->hex[h].nb[k];
        if (n == SP_NO) continue;
        const sp_hex *hn = &m->hex[n];
        if (hn->kind != kind && hn->kind != SP_GOAL) continue;
        if (hn->kind != SP_GOAL && sp_occupied(s, n, s->cur)) continue;
        if (crosses_standing(s, m, h, n)) continue;
        int nc = c + hn->need;
        if (nc > power || nc >= cost[n]) continue;
        cost[n] = (uint8_t)nc;
        parent[n] = (uint8_t)h;
        bucket[nc][bn[nc]++] = (uint8_t)n;
      }
    }
}

int sp_path(const sp_state *s, int type, int kind, int dest, uint8_t *out, int cap) {
  uint8_t cost[SP_MAX_HEX], parent[SP_MAX_HEX];
  int pw = sp_card_power(type, kind);
  if (pw <= 0 || dest < 0 || dest >= SP_MAX_HEX) return 0;
  reach(s, pw, kind, cost, parent);
  if (cost[dest] == 255 || dest == s->pos[s->cur]) return 0;
  uint8_t rev[SP_MAX_HEX];
  int n = 0;
  for (int h = dest; h != SP_NO && h != s->pos[s->cur]; h = parent[h]) rev[n++] = (uint8_t)h;
  if (n > cap) return 0;
  for (int i = 0; i < n; i++) out[i] = rev[n - 1 - i];
  return n;
}

bool sp_block_adjacent(const sp_state *s, int b, int hex) {
  const sp_map *m = sp_map_of(s);
  for (int k = 0; k < 6; k++) {
    int n = m->hex[hex].nb[k];
    if (n == SP_NO) continue;
    int nk = m->hex[n].kind;
    if (nk == SP_MOUNTAIN || nk == SP_CAVE) continue;
    if (sp_step_crosses(m, hex, n, b)) return true;
  }
  return false;
}

static bool can_step_to(const sp_state *s, int from, int to) {
  const sp_map *m = sp_map_of(s);
  int k = m->hex[to].kind;
  if (k == SP_MOUNTAIN || k == SP_CAVE) return false;
  if (k != SP_GOAL && sp_occupied(s, to, s->cur)) return false;
  return !crosses_standing(s, m, from, to);
}

/* ── moves ─────────────────────────────────────────────────────────── */

static int hand_or_tray(const sp_state *s, int p, int t) { return s->zone[p][Z_HAND][t] + s->zone[p][Z_TRAY][t]; }

/* the cards a buy spends from the hand (and the finds beside it), chosen for the player: coin cards first (the
 * smallest first), then wild cards, then the other cards, the weakest first, each worth half a coin; then any card
 * the total does not need is handed back (the strongest first). False when the hand cannot pay. */
bool sp_pay_plan(const sp_state *s, int p, int cost, uint8_t hand_used[SP_NCARDS], uint8_t tray_used[SP_NCARDS]) {
  memset(hand_used, 0, SP_NCARDS), memset(tray_used, 0, SP_NCARDS);
  int need = 2 * cost, got = 0;
  if (need <= 0) return true;
  /* rank: coin cards by coins, then wild, then the rest by strength (actions last) */
  int order[SP_NCARDS], n = 0;
  for (int pass = 0; pass < 3; pass++)
    for (int pw = 0; pw <= 6; pw++)
      for (int t = 0; t < SP_NCARDS; t++) {
        const sp_card *c = &SP_CARDS[t];
        int cls = c->kind == SP_K_COIN ? 0 : c->kind == SP_K_WILD ? 1 : 2;
        int strength = c->kind == SP_K_ACTION ? 6 : c->power;
        if (cls == pass && strength == pw) order[n++] = t;
      }
  int pick_t[64], pick_tray[64], np = 0;
  for (int i = 0; i < n && got < need; i++) {
    int t = order[i];
    for (int z = 0; z < 2 && got < need; z++) {
      int have = z ? s->zone[p][Z_TRAY][t] : s->zone[p][Z_HAND][t];
      for (int k = 0; k < have && got < need; k++) {
        got += sp_card_half(t);
        if (z) tray_used[t]++;
        else hand_used[t]++;
        pick_t[np] = t, pick_tray[np++] = z;
      }
    }
  }
  if (got < need) return false;
  for (int i = np - 1; i >= 0; i--) { /* hand back what is not needed, the strongest picks first */
    int t = pick_t[i], h = sp_card_half(t);
    if (got - h >= need) {
      got -= h;
      if (pick_tray[i]) tray_used[t]--;
      else hand_used[t]--;
    }
  }
  return true;
}


#define PUSH(m)                                    \
  do {                                             \
    if (n < cap) out[n] = (m);                     \
    n++;                                           \
  } while (0)

int sp_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  const sp_state *s = state;
  int n = 0, p = s->cur;
  const sp_map *m = sp_map_of(s);
  if (s->phase == PH_PAY) {
    for (int t = 0; t < SP_NCARDS; t++)
      if (s->zone[p][Z_HAND][t]) PUSH(bk_move_pack(M_PAY, t, 0, 0, 0, 0, 0, 0));
    return n < cap ? n : cap;
  }
  if (s->phase == PH_TRASH) {
    for (int t = 0; t < SP_NCARDS; t++)
      if (s->zone[p][Z_HAND][t]) PUSH(bk_move_pack(M_TRASH, t, 0, 0, 0, 0, 0, 0));
    PUSH(bk_move_pack(M_TRASH_DONE, 0, 0, 0, 0, 0, 0, 0));
    return n < cap ? n : cap;
  }
  if (s->phase != PH_ACT) return 0;
  int here = s->pos[p];
  int hand = sp_count(s, p, Z_HAND);
  /* moves with a card */
  for (int t = 0; t < SP_NCARDS; t++) {
    if (!hand_or_tray(s, p, t)) continue;
    const sp_card *c = &SP_CARDS[t];
    if (c->kind > SP_K_WILD || s->done[p]) continue;
    bool seen[SP_MAX_HEX] = { false };
    for (int kind = SP_JUNGLE; kind <= SP_VILLAGE; kind++) {
      int pw = sp_card_power(t, kind);
      if (pw <= 0) continue;
      uint8_t cost[SP_MAX_HEX], parent[SP_MAX_HEX];
      reach(s, pw, kind, cost, parent);
      for (int h = 0; h < m->nhex; h++)
        if (h != here && cost[h] != 255 && !seen[h]) {
          seen[h] = true;
          PUSH(bk_move_pack(M_MOVE, t, h, kind, 0, 0, 0, 0));
        }
      for (int b = 0; b < m->nblocks; b++)
        if (!s->block_owner[b] && m->block[b].kind == kind && pw >= m->block[b].need && sp_block_adjacent(s, b, here))
          PUSH(bk_move_pack(M_CLEAR, b, t, kind, 0, 0, 0, 0));
    }
  }
  if (!s->done[p]) {
    /* a rockfall barrier: discard */
    for (int b = 0; b < m->nblocks; b++)
      if (!s->block_owner[b] && m->block[b].kind == SP_RUBBLE && hand >= m->block[b].need && sp_block_adjacent(s, b, here))
        PUSH(bk_move_pack(M_CLEAR, b, SP_NO, SP_RUBBLE, 0, 0, 0, 0));
    /* rubble and camps next to you */
    for (int k = 0; k < 6; k++) {
      int h = m->hex[here].nb[k];
      if (h == SP_NO) continue;
      int hk = m->hex[h].kind;
      if ((hk == SP_RUBBLE || hk == SP_CAMP) && hand >= m->hex[h].need && can_step_to(s, here, h)) PUSH(bk_move_pack(M_ENTER, h, 0, 0, 0, 0, 0, 0));
    }
  }
  /* actions */
  for (int t = SP_FIRST_MARKET; t <= SP_LAST_MARKET; t++) {
    if (!s->zone[p][Z_HAND][t] || SP_CARDS[t].kind != SP_K_ACTION) continue;
    if (SP_CARDS[t].guide) {
      if (s->done[p]) continue;
      for (int k = 0; k < 6; k++) {
        int h = m->hex[here].nb[k];
        if (h != SP_NO && can_step_to(s, here, h)) PUSH(bk_move_pack(M_GUIDE, t, h, 0, 0, 0, 0, 0));
      }
    } else PUSH(bk_move_pack(M_ACTION, t, 0, 0, 0, 0, 0, 0));
  }
  /* the buy, paid from the hand */
  if (!s->bought) {
    uint8_t hu[SP_NCARDS], tu[SP_NCARDS];
    for (int t = SP_FIRST_MARKET; t <= SP_LAST_MARKET; t++)
      if (sp_buyable(s, t) && sp_pay_plan(s, p, SP_CARDS[t].cost, hu, tu)) PUSH(bk_move_pack(M_BUY, t, 0, 0, 0, 0, 0, 0));
  }
  PUSH(bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0));
  if (hand) PUSH(bk_move_pack(M_END, 1, 0, 0, 0, 0, 0, 0));
  return n < cap ? n : cap;
}

int sp_turn(const void *state, void *user) {
  (void)user;
  const sp_state *s = state;
  if (s->phase == PH_DRAW && s->draw_left > 0) return BK_CHANCE;
  return s->cur;
}

bool sp_terminal(const void *state, void *user) {
  (void)user;
  return ((const sp_state *)state)->phase == PH_OVER;
}

int sp_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user) {
  (void)user;
  const sp_state *s = state;
  int n = 0;
  for (int t = 0; t < SP_NCARDS && n < cap; t++)
    if (s->zone[s->drawer][Z_DECK][t]) out[n] = bk_move_pack(M_DRAW, t, 0, 0, 0, 0, 0, 0), weight[n++] = s->zone[s->drawer][Z_DECK][t];
  return n;
}

/* ── applying ──────────────────────────────────────────────────────── */

static void ev(sp_state *s, int kind, int a, int b, int c) { s->ev[0] = (int16_t)kind, s->ev[1] = (int16_t)a, s->ev[2] = (int16_t)b, s->ev[3] = (int16_t)c; }

/* a card leaves the hand (or the finds beside it) for the play area, or the game when it is single-use */
static void play_card(sp_state *s, int p, int t) {
  if (s->zone[p][Z_HAND][t]) s->zone[p][Z_HAND][t]--;
  else if (s->zone[p][Z_TRAY][t]) s->zone[p][Z_TRAY][t]--;
  else return;
  if (!SP_CARDS[t].single) s->zone[p][Z_PLAY][t]++;
}

static void arrive(sp_state *s, int p, int hex) {
  const sp_map *m = sp_map_of(s);
  s->pos[p] = (uint8_t)hex;
  if (m->hex[hex].kind == SP_GOAL && !s->done[p]) {
    s->done[p] = 1;
    s->finished_any = 1;
    ev(s, EV_GOAL, p, hex, 0);
  }
  for (int k = 0; k < 6; k++) {
    int n = m->hex[hex].nb[k];
    if (n == SP_NO || m->hex[n].cave == SP_NO) continue;
    int c = m->hex[n].cave;
    if (!s->cave_left[c] || (s->cave_mask & (1u << c))) continue;
    s->cave_mask |= (uint8_t)(1u << c);
    int idx = SP_CAVE_FINDS - s->cave_left[c];
    int t = s->cave_find[c][idx];
    s->cave_left[c]--;
    s->zone[p][Z_TRAY][t]++;
    if (s->ev[0] != EV_GOAL) ev(s, EV_FIND, p, t, c);
  }
}

static int nearest_player(const sp_state *s) {
  int best = -1;
  float bd = 1e9f;
  for (int p = 0; p < s->players; p++) {
    float d = (float)sp_goal_distance(s, p);
    if (d <= bd) bd = d, best = p; /* later seats win ties */
  }
  return best;
}

static void game_over(sp_state *s, int reason) {
  int best = -1;
  if (reason == 0) {
    for (int p = 0; p < s->players; p++) {
      if (!s->done[p]) continue;
      if (best < 0 || s->blocks_won[p] > s->blocks_won[best] ||
          (s->blocks_won[p] == s->blocks_won[best] && s->block_value[p] >= s->block_value[best]))
        best = p;
    }
  } else best = nearest_player(s);
  s->winner = (int16_t)best;
  s->reason = (int16_t)reason;
  s->phase = PH_OVER;
}

static void advance(sp_state *s) {
  if (s->cur == s->players - 1) {
    if (s->finished_any) { game_over(s, 0); return; }
    s->round++;
    if (s->round >= SP_ROUND_CAP) { game_over(s, 1); return; }
  }
  s->cur = (int16_t)((s->cur + 1) % s->players);
  s->pool_half = 0, s->bought = 0, s->cave_mask = 0;
  s->phase = PH_ACT;
}

/* chance bookkeeping: reshuffle when the draw pile is empty, then go on once the draws are done */
static void settle(sp_state *s) {
  for (int guard = 0; guard < 16 && s->phase == PH_DRAW; guard++) {
    int p = s->drawer;
    if (s->draw_left > 0 && !sp_count(s, p, Z_DECK)) {
      if (!sp_count(s, p, Z_DISC)) s->draw_left = 0;
      else {
        for (int t = 0; t < SP_NCARDS; t++) s->zone[p][Z_DECK][t] = s->zone[p][Z_DISC][t], s->zone[p][Z_DISC][t] = 0;
        ev(s, EV_RESHUFFLE, p, 0, 0);
      }
    }
    if (s->draw_left > 0) return;
    switch (s->after_draw) {
    case AFTER_DEAL:
      s->deal_p++;
      if (s->deal_p < s->players) start_draw(s, s->deal_p, SP_HAND, AFTER_DEAL);
      else s->phase = PH_ACT, s->cur = 0;
      break;
    case AFTER_END: advance(s); break;
    case AFTER_TRASH: s->phase = s->trash_left > 0 && sp_count(s, s->cur, Z_HAND) ? PH_TRASH : PH_ACT; break;
    default: s->phase = PH_ACT;
    }
  }
}

static void pay_done(sp_state *s) {
  int p = s->cur;
  const sp_map *m = sp_map_of(s);
  if (s->owe_hex >= 0) arrive(s, p, s->owe_hex);
  if (s->owe_block >= 0) {
    int b = s->owe_block;
    s->block_owner[b] = (uint8_t)(p + 1);
    s->blocks_won[p]++;
    s->block_value[p] = (uint8_t)(s->block_value[p] + m->block[b].need);
  }
  s->owe_hex = s->owe_block = -1;
  s->owe = 0;
  s->phase = PH_ACT;
}

void sp_apply(void *state, bk_move mv, void *user) {
  (void)user;
  sp_state *s = state;
  const sp_map *m = sp_map_of(s);
  int kind = bk_move_field(mv, 0), a = bk_move_field(mv, 1), b = bk_move_field(mv, 2), c = bk_move_field(mv, 3);
  int p = s->cur;
  if (kind == M_DRAW) {
    int d = s->drawer;
    if (!s->zone[d][Z_DECK][a]) return;
    s->zone[d][Z_DECK][a]--;
    s->zone[d][Z_HAND][a]++;
    s->draw_left--;
    ev(s, EV_DRAW, d, a, 0);
    settle(s);
    return;
  }
  s->moves_played++;
  s->ev[0] = EV_NONE;
  switch (kind) {
  case M_MOVE: {
    int from = s->pos[p];
    play_card(s, p, a);
    ev(s, EV_MOVE, p, from, a);
    arrive(s, p, b);
    (void)c;
    break;
  }
  case M_CLEAR:
    if (b == SP_NO) {
      s->phase = PH_PAY;
      s->owe = m->block[a].need, s->owe_trash = 0, s->owe_hex = -1, s->owe_block = (int16_t)a;
      ev(s, EV_CLEAR, p, a, -1);
    } else {
      play_card(s, p, b);
      s->block_owner[a] = (uint8_t)(p + 1);
      s->blocks_won[p]++;
      s->block_value[p] = (uint8_t)(s->block_value[p] + m->block[a].need);
      ev(s, EV_CLEAR, p, a, b);
    }
    break;
  case M_ENTER:
    s->phase = PH_PAY;
    s->owe = m->hex[a].need, s->owe_trash = m->hex[a].kind == SP_CAMP, s->owe_hex = (int16_t)a, s->owe_block = -1;
    ev(s, EV_ENTER, p, a, s->owe_trash);
    break;
  case M_PAY:
    if (s->zone[p][Z_HAND][a]) {
      s->zone[p][Z_HAND][a]--;
      if (!s->owe_trash) s->zone[p][Z_DISC][a]++;
    }
    ev(s, EV_PAY, p, a, s->owe_trash);
    if (--s->owe <= 0) {
      int from = s->pos[p];
      bool hex = s->owe_hex >= 0;
      pay_done(s);
      if (hex) { if (s->ev[0] == EV_PAY) ev(s, EV_MOVE, p, from, SP_NO); }
    }
    break;
  case M_BUY: {
    uint8_t hu[SP_NCARDS], tu[SP_NCARDS];
    if (!sp_pay_plan(s, p, SP_CARDS[a].cost, hu, tu)) return;
    for (int t = 0; t < SP_NCARDS; t++) {
      for (int k = 0; k < hu[t]; k++) { s->zone[p][Z_HAND][t]--; if (!SP_CARDS[t].single) s->zone[p][Z_PLAY][t]++; }
      s->zone[p][Z_TRAY][t] = (uint8_t)(s->zone[p][Z_TRAY][t] - tu[t]);
    }
    s->stock[a]--;
    s->zone[p][Z_DISC][a]++;
    s->bought = 1;
    s->pool_half = 0;
    int slot = -1;
    for (int i = 0; i < SP_MARKET; i++)
      if (s->market[i] == a) slot = i;
    if (slot >= 0) {
      if (!s->stock[a]) s->market[slot] = -1;
    } else
      for (int i = 0; i < SP_MARKET; i++)
        if (s->market[i] < 0) { s->market[i] = (int8_t)a; break; }
    ev(s, EV_BUY, p, a, 0);
    break;
  }
  case M_ACTION: {
    play_card(s, p, a);
    s->trash_left = SP_CARDS[a].trash;
    ev(s, EV_ACTION, p, a, 0);
    start_draw(s, p, SP_CARDS[a].draw, SP_CARDS[a].trash ? AFTER_TRASH : AFTER_ACT);
    settle(s);
    break;
  }
  case M_GUIDE: {
    int from = s->pos[p];
    play_card(s, p, a);
    ev(s, EV_MOVE, p, from, a);
    arrive(s, p, b);
    break;
  }
  case M_TRASH:
    if (s->zone[p][Z_HAND][a]) s->zone[p][Z_HAND][a]--;
    ev(s, EV_TRASH, p, a, 0);
    if (--s->trash_left <= 0 || !sp_count(s, p, Z_HAND)) s->trash_left = 0, s->phase = PH_ACT;
    break;
  case M_TRASH_DONE:
    s->trash_left = 0;
    s->phase = PH_ACT;
    break;
  case M_END:
    for (int t = 0; t < SP_NCARDS; t++) {
      s->zone[p][Z_DISC][t] = (uint8_t)(s->zone[p][Z_DISC][t] + s->zone[p][Z_PLAY][t]), s->zone[p][Z_PLAY][t] = 0;
      if (!a) s->zone[p][Z_DISC][t] = (uint8_t)(s->zone[p][Z_DISC][t] + s->zone[p][Z_HAND][t]), s->zone[p][Z_HAND][t] = 0;
    }
    ev(s, EV_END, p, a, 0);
    s->pool_half = 0;
    start_draw(s, p, SP_HAND - sp_count(s, p, Z_HAND) > 0 ? SP_HAND - sp_count(s, p, Z_HAND) : 0, AFTER_END);
    settle(s);
    break;
  default: break;
  }
}

/* ── the CPU's view ────────────────────────────────────────────────── */

int sp_goal_distance(const sp_state *s, int p) {
  if (s->done[p]) return 0;
  return sp_map_of(s)->steps[s->pos[p]];
}

/* Turns an explorer still needs: the cheapest way to a goal hex for this explorer's own deck, each hex costing its
 * strength over how much of that terrain a turn's hand gives on average (four cards, more with draw cards), plus a
 * turn for a hex stronger than any card it owns (a card must be bought first), and the barriers still standing on
 * the way. Other explorers are left out (they move). */
float sp_turns_left(const sp_state *s, int p) { return sp_turns_left_by(s, p, true); }

float sp_turns_left_by(const sp_state *s, int p, bool by_terrain) {
  if (s->done[p]) return 0;
  const sp_map *m = sp_map_of(s);
  float n = 0, pw[3] = { 0, 0, 0 }, draws = 0, single = 0;
  int top[3] = { 0, 0, 0 };
  for (int z = Z_DECK; z <= Z_TRAY; z++)
    for (int t = 0; t < SP_NCARDS; t++) {
      float c = (float)s->zone[p][z][t];
      if (c == 0) continue;
      bool once = SP_CARDS[t].single;
      if (z != Z_TRAY) n += c;
      int qmax = 0;
      for (int k = 0; k < 3; k++) {
        int q = sp_card_power(t, k);
        if (!once) pw[k] += c * (float)q;
        if (q > top[k]) top[k] = q;
        qmax = q > qmax ? q : qmax;
      }
      /* a single-use card is a one-time jump, not part of the deck rate */
      (void)qmax;
      if (!once) draws += c * (float)SP_CARDS[t].draw;
    }
  if (n < 1) n = 1;
  float hand = (float)SP_HAND * (1.0f + draws / n);
  float per[5]; /* turns per point of strength: jungle, water, coins, cards, the goal */
  for (int k = 0; k < 3; k++) {
    float rate = 0.8f * hand * pw[k] / n;
    per[k] = 1.0f / (rate > 0.12f ? rate : 0.12f);
  }
  if (!by_terrain) { /* the plain estimate (Easy and Normal): every terrain at the deck's overall pace, no card too weak */
    float rate = 0.8f * hand * (pw[0] + pw[1] + pw[2]) / (3.0f * n);
    for (int k = 0; k < 3; k++) per[k] = 1.0f / (rate > 0.12f ? rate : 0.12f);
    for (int k = 0; k < 3; k++) top[k] = 9;
  }
  per[3] = 1.0f / (hand * 0.45f);
  per[4] = fminf(per[0], fminf(per[1], per[2]));
  /* single-use cards: a one-time jump of part of their strength (using one moves the explorer its whole strength,
   * so spending it always beats keeping it) */
  for (int z = Z_DECK; z <= Z_TRAY; z++)
    for (int t = 0; t < SP_NCARDS; t++) {
      if (!s->zone[p][z][t] || !SP_CARDS[t].single) continue;
      const sp_card *cd = &SP_CARDS[t];
      float per_k = cd->kind == SP_K_JUNGLE ? per[0] : cd->kind == SP_K_WATER ? per[1] : cd->kind == SP_K_COIN ? per[2] : per[4];
      single += (float)s->zone[p][z][t] * 0.3f * ((float)cd->power * per_k + (float)cd->draw * per[4]);
    }
  float cost[SP_MAX_HEX];
  bool done[SP_MAX_HEX];
  for (int i = 0; i < m->nhex; i++) cost[i] = 1e9f, done[i] = false;
  /* a binary heap of (cost, hex) */
  float hk[SP_MAX_HEX * 6];
  uint8_t hv[SP_MAX_HEX * 6];
  int hn = 0;
  int from = s->pos[p];
  cost[from] = 0;
  hk[0] = 0, hv[0] = (uint8_t)from, hn = 1;
  float best = 1e9f;
  while (hn > 0) {
    float c = hk[0];
    int v = hv[0];
    hn--;
    hk[0] = hk[hn], hv[0] = hv[hn];
    for (int i = 0;;) {
      int l = 2 * i + 1, r = l + 1, mn = i;
      if (l < hn && hk[l] < hk[mn]) mn = l;
      if (r < hn && hk[r] < hk[mn]) mn = r;
      if (mn == i) break;
      float tk = hk[mn]; hk[mn] = hk[i]; hk[i] = tk;
      uint8_t tv = hv[mn]; hv[mn] = hv[i]; hv[i] = tv;
      i = mn;
    }
    if (done[v] || c > cost[v]) continue;
    done[v] = true;
    if (m->hex[v].kind == SP_GOAL) {
      best = c - single;
      if (best < 0.5f * c) best = 0.5f * c;
      break;
    }
    for (int k = 0; k < 6; k++) {
      int u = m->hex[v].nb[k];
      if (u == SP_NO || done[u]) continue;
      const sp_hex *hu = &m->hex[u];
      float w;
      switch (hu->kind) {
      case SP_JUNGLE: case SP_WATER: case SP_VILLAGE:
        w = (float)hu->need * per[hu->kind] + (hu->need > top[hu->kind] ? 1.0f : 0.0f);
        break;
      case SP_RUBBLE: case SP_CAMP: w = (float)hu->need * per[3]; break;
      case SP_GOAL: w = per[4]; break;
      default: continue;
      }
      for (int b = 0; b < m->nblocks; b++)
        if (!s->block_owner[b] && sp_step_crosses(m, v, u, b)) {
          int bk = m->block[b].kind;
          w += bk == SP_RUBBLE ? (float)m->block[b].need * per[3] : (float)m->block[b].need * per[bk] + (m->block[b].need > top[bk] ? 1.0f : 0.0f);
        }
      if (c + w < cost[u] && hn < SP_MAX_HEX * 6) {
        cost[u] = c + w;
        int i = hn++;
        hk[i] = cost[u], hv[i] = (uint8_t)u;
        while (i > 0 && hk[(i - 1) / 2] > hk[i]) {
          int q = (i - 1) / 2;
          float tk = hk[q]; hk[q] = hk[i]; hk[i] = tk;
          uint8_t tv = hv[q]; hv[q] = hv[i]; hv[i] = tv;
          i = q;
        }
      }
    }
  }
  return best;
}

void sp_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) {
  const sp_state *s = state;
  bool by_terrain = !user || *(const int *)user >= 2;
  for (int p = 0; p < BK_MAX_SEATS; p++) score[p] = 0;
  if (s->phase == PH_OVER) {
    for (int p = 0; p < s->players; p++) score[p] = p == s->winner ? BK_WIN - (float)s->moves_played : BK_LOSS;
    return;
  }
  for (int p = 0; p < s->players; p++) {
    /* the race: the round this explorer should reach the goal in, the turns it has had plus the turns it still
     * needs (a turn ended without getting closer costs a whole turn) */
    float had = (float)s->round + (p < s->cur ? 1.0f : 0.0f);
    float t = had + sp_turns_left_by(s, p, by_terrain);
    score[p] = -10.0f * t + 0.6f * (float)s->blocks_won[p];
    if (s->done[p]) score[p] += 40.0f + 2.0f * (float)s->blocks_won[p];
  }
}

/* the playout: a quick sensible explorer (moves that get closest first, then buys, coins, the end) */
static float togo_sum(const sp_map *m, int h) { return m->togo[h][0] + m->togo[h][1] + m->togo[h][2] + m->togo[h][3]; }

bk_move sp_playout(const void *state, const bk_move *moves, int n, cw_rng *rng, void *user) {
  (void)user;
  const sp_state *s = state;
  const sp_map *m = sp_map_of(s);
  if (cw_rng_float(rng) < 0.2f) return moves[cw_rng_int(rng, 0, n - 1)];
  float here = togo_sum(m, s->pos[s->cur]);
  int best = 0;
  float bs = -1e9f;
  for (int i = 0; i < n; i++) {
    int k = bk_move_field(moves[i], 0), a = bk_move_field(moves[i], 1), b = bk_move_field(moves[i], 2);
    float v = 0;
    switch (k) {
    case M_MOVE: v = 10 + 3 * (here - togo_sum(m, b)) - 0.3f * (float)SP_CARDS[a].power; break;
    case M_GUIDE: v = 9 + 3 * (here - togo_sum(m, b)); break;
    case M_CLEAR: v = 14; break;
    case M_ENTER: v = 8 + 3 * (here - togo_sum(m, a)) - (m->hex[a].kind == SP_RUBBLE ? 2.0f * m->hex[a].need : -1.0f); break;
    case M_ACTION: v = 12; break;
    case M_BUY: v = 6 + (float)SP_CARDS[a].cost + (SP_CARDS[a].kind == SP_K_COIN ? -1.5f : 0); break;
    case M_PAY: case M_TRASH: v = a == C_PEDDLER ? 9 : a == C_BUSH || a == C_OARS ? 7 : 2 - 0.2f * SP_CARDS[a].cost; break;
    case M_TRASH_DONE: v = 5; break;
    case M_END: v = a ? 1.5f : 2; break;
    default: break;
    }
    if (v > bs) bs = v, best = i;
  }
  return moves[best];
}

void sp_label(const void *state, bk_move mv, char *buf, size_t cap, void *user) {
  (void)state, (void)user;
  int k = bk_move_field(mv, 0), a = bk_move_field(mv, 1), b = bk_move_field(mv, 2);
  switch (k) {
  case M_MOVE: snprintf(buf, cap, "%s to hex %d", SP_CARDS[a].name, b); break;
  case M_ENTER: snprintf(buf, cap, "enter hex %d", a); break;
  case M_CLEAR: snprintf(buf, cap, "open barrier %d%s%s", a, b == SP_NO ? "" : " with ", b == SP_NO ? "" : SP_CARDS[b].name); break;
  case M_BUY: snprintf(buf, cap, "buy %s", SP_CARDS[a].name); break;
  case M_ACTION: snprintf(buf, cap, "play %s", SP_CARDS[a].name); break;
  case M_GUIDE: snprintf(buf, cap, "%s to hex %d", SP_CARDS[a].name, b); break;
  case M_PAY: snprintf(buf, cap, "pay with %s", SP_CARDS[a].name); break;
  case M_TRASH: snprintf(buf, cap, "remove %s", SP_CARDS[a].name); break;
  case M_TRASH_DONE: snprintf(buf, cap, "remove no more"); break;
  case M_END: snprintf(buf, cap, a ? "end turn, keep hand" : "end turn"); break;
  case M_DRAW: snprintf(buf, cap, "draw %s", SP_CARDS[a].name); break;
  default: snprintf(buf, cap, "move %d", k);
  }
}

uint64_t sp_hash(const sp_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

void sp_game(bk_game *g, int players) {
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(sp_state);
  g->moves = sp_moves;
  g->apply = sp_apply;
  g->turn = sp_turn;
  g->terminal = sp_terminal;
  g->evaluate = sp_evaluate;
  g->outcomes = sp_outcomes;
  g->playout = sp_playout;
}

/* the CPU's planner: the current explorer's turn alone, to its end (the end of the turn is terminal), each plan
 * scored by the turns the explorer will still need after it (sp_turns_left), so the search compares whole turns:
 * where the cards take it, what it buys, what it removes, the barriers it opens */
static bool plan_terminal(const void *state, void *user) {
  (void)user;
  const sp_state *s = state;
  return s->phase == PH_OVER || (s->phase == PH_DRAW && s->after_draw == AFTER_END);
}
static void plan_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) { sp_evaluate(state, score, user); }
static const int LEVELS[3] = { 0, 1, 2 };

/* the planner never keeps its hand: a kept hand that cannot move would come back the same next turn */
static int plan_moves(const void *state, bk_move *out, int cap, void *user) {
  int n = sp_moves(state, out, cap, user), k = 0;
  for (int i = 0; i < n; i++)
    if (!(bk_move_field(out[i], 0) == M_END && bk_move_field(out[i], 1))) out[k++] = out[i];
  return k;
}

void sp_search_game(bk_game *g, int players, int level) {
  sp_game(g, players);
  g->user = (void *)&LEVELS[level < 0 ? 0 : level > 2 ? 2 : level];
  g->moves = plan_moves;
  g->terminal = plan_terminal;
  g->evaluate = plan_evaluate;
}

float sp_tune[6];

void sp_cpu_options(int level, uint64_t seed, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->seed = seed;
  o->kind = CW_SEARCH_MCTS;
  o->playout_depth = -1; /* the planner ends at the end of the turn */
  o->reward_scale = 30.0f;
  o->uct_c = 0.9f;
  if (level <= 0) o->max_nodes = 250, o->mistake = 0.45f, o->mistake_spread = 5;
  else if (level == 1) o->max_nodes = 600, o->mistake = 0.35f, o->mistake_spread = 4;
  else o->max_nodes = 20000, o->mistake = 0.0f;
  if (sp_tune[0] > 0) { /* the bench tunes the levels (sp_tune: nodes and mistake per level) */
    int l = level < 0 ? 0 : level > 2 ? 2 : level;
    o->max_nodes = (int64_t)sp_tune[l * 2], o->mistake = sp_tune[l * 2 + 1];
  }
  o->tree_nodes = 16384;
}
