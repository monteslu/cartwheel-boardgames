/* Ochre Row: the rules (rules.h). */
#include "rules.h"

#include <stdio.h>
#include <string.h>

#include "boardkit/bk_pieces.h"
#include "cards_data.h"

static const char *const PIG[OR_GOODS] = {"ochre", "cinnabar", "malachite", "lapis"};

const or_trade *or_trade_of(int card) {
  if (card < 0 || card >= OR_CARDS) CW_FATAL("ochrerow: no trade card %d", card);
  return &OR_TRADE_DEFS[card < OR_STARTERS ? card & 1 : 2 + card - OR_STARTERS];
}
const or_comm *or_comm_of(int comm) {
  if (comm < 0 || comm >= OR_COMMS) CW_FATAL("ochrerow: no commission %d", comm);
  return &OR_COMM_DEFS[comm];
}

int or_goal(int players) { return players >= 4 ? 5 : 6; }

int or_chest(const or_seat *p) { return p->goods[0] + p->goods[1] + p->goods[2] + p->goods[3]; }

int or_score(const or_state *st, int seat) {
  const or_seat *p = &st->s[seat];
  return p->comm_points + 3 * p->gold + p->silver + p->goods[1] + p->goods[2] + p->goods[3];
}

int or_winner(const or_state *st) {
  if (st->phase != OR_PH_OVER) return -1;
  int best = 0;
  for (int s = 1; s < st->players; s++)
    if (or_score(st, s) >= or_score(st, best)) best = s; /* a tie: the later seat */
  return best;
}

int or_coin_at(const or_state *st, int slot) {
  if (slot == 0) return st->gold ? 2 : st->silver ? 1 : 0;
  if (slot == 1) return st->gold && st->silver ? 1 : 0;
  return 0;
}

bool or_can_pay(const or_seat *p, const uint8_t *cost, int times) {
  for (int g = 0; g < OR_GOODS; g++)
    if (p->goods[g] < cost[g] * times) return false;
  return true;
}

int or_cards_at(const or_state *st, int seat, int where, uint8_t *out) {
  int n = 0;
  for (int c = 0; c < OR_CARDS; c++)
    if (st->where[c] == where && st->owner[c] == seat) out[n++] = (uint8_t)c;
  for (int i = 1; i < n; i++) /* by the order they came */
    for (int j = i; j > 0 && st->seq[out[j - 1]] > st->seq[out[j]]; j--) {
      uint8_t t = out[j];
      out[j] = out[j - 1];
      out[j - 1] = t;
    }
  return n;
}

bool or_refine_result(const uint8_t *goods, const uint8_t *u, uint8_t *out) {
  int g0 = goods[0], g1 = goods[1], g2 = goods[2], g3 = goods[3];
  if (u[0] > g0) return false;
  g0 -= u[0], g1 += u[0];
  if (u[1] > g1) return false;
  g1 -= u[1], g2 += u[1];
  if (u[2] > g2) return false;
  g2 -= u[2], g3 += u[2];
  out[0] = (uint8_t)g0, out[1] = (uint8_t)g1, out[2] = (uint8_t)g2, out[3] = (uint8_t)g3;
  return true;
}

bk_move or_mv_take(int slot, const uint8_t *pay) {
  int f[5];
  for (int j = 0; j < 5; j++) f[j] = j < slot ? pay[j] : OR_NONE;
  return bk_move_pack(OR_MV_TAKE, slot, f[0], f[1], f[2], f[3], f[4], 0);
}

/* ── setup ─────────────────────────────────────────────────────────────────────────────────────── */

void or_new(or_state *st, int players) {
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("ochrerow: %d players (two to four)", players);
  memset(st, 0, sizeof *st);
  st->players = (uint8_t)players;
  st->goal = (uint8_t)or_goal(players);
  st->gold = st->silver = (uint8_t)(2 * players);
  st->phase = OR_PH_DEAL_TRADE;
  st->setup = 1;
  memset(st->row, OR_NONE, sizeof st->row);
  memset(st->crow, OR_NONE, sizeof st->crow);
  memset(st->owner, OR_NONE, sizeof st->owner);
  memset(st->cowner, OR_NONE, sizeof st->cowner);
  memset(st->cseq, OR_NONE, sizeof st->cseq);
  for (int c = 0; c < OR_STARTERS; c++) {
    int s = c / 2;
    if (s < players) {
      st->where[c] = OR_AT_HAND;
      st->owner[c] = (uint8_t)s;
      st->seq[c] = (uint16_t)(c & 1);
    } else st->where[c] = OR_AT_OUT;
  }
  st->next_seq = OR_SETUP_SEQ;
  for (int c = OR_STARTERS; c < OR_CARDS; c++) st->tdeck[st->tdeck_n++] = (uint16_t)c;
  for (int k = 0; k < OR_COMMS; k++) st->cdeck[st->cdeck_n++] = (uint16_t)k;
  /* the opening chests: later seats start a little richer, as the first trader moves first */
  static const uint8_t START[BK_MAX_SEATS][OR_GOODS] = {{3, 0, 0, 0}, {4, 0, 0, 0}, {4, 0, 0, 0}, {3, 1, 0, 0}};
  for (int s = 0; s < players; s++) memcpy(st->s[s].goods, START[s], OR_GOODS);
}

/* ── the callbacks ─────────────────────────────────────────────────────────────────────────────── */

int or_turn(const void *state, void *user) {
  (void)user;
  const or_state *st = state;
  return st->phase == OR_PH_DEAL_TRADE || st->phase == OR_PH_DEAL_COMM ? BK_CHANCE : st->seat;
}
bool or_terminal(const void *state, void *user) {
  (void)user;
  return ((const or_state *)state)->phase == OR_PH_OVER;
}

static int row_len(const uint8_t *row, int n) {
  int k = 0;
  while (k < n && row[k] != OR_NONE) k++;
  return k;
}

static bool push(bk_move *out, int *n, int cap, bk_move m) {
  if (*n >= cap) CW_FATAL("ochrerow: more than %d legal moves", cap);
  out[(*n)++] = m;
  return true;
}

/* the multisets of `size` cubes from goods, cheapest first on the earlier slots (one order per set) */
static void list_takes(const uint8_t *goods, int slot, bk_move *out, int *n, int cap) {
  uint8_t pay[5];
  /* nested by grade: a[0] ochre, a[1] cinnabar, a[2] malachite, the rest lapis */
  for (int a = 0; a <= slot && a <= goods[0]; a++)
    for (int b = 0; a + b <= slot && b <= goods[1]; b++)
      for (int c = 0; a + b + c <= slot && c <= goods[2]; c++) {
        int d = slot - a - b - c;
        if (d > goods[3]) continue;
        int k = 0;
        for (int i = 0; i < a; i++) pay[k++] = 0;
        for (int i = 0; i < b; i++) pay[k++] = 1;
        for (int i = 0; i < c; i++) pay[k++] = 2;
        for (int i = 0; i < d; i++) pay[k++] = 3;
        push(out, n, cap, or_mv_take(slot, pay));
      }
}

int or_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  const or_state *st = state;
  int n = 0;
  if (st->phase == OR_PH_DROP) {
    for (int g = 0; g < OR_GOODS; g++)
      if (st->s[st->seat].goods[g]) push(out, &n, cap, or_mv(OR_MV_DROP, g, 0, 0, 0));
    return n;
  }
  if (st->phase != OR_PH_ACT) return 0;
  const or_seat *p = &st->s[st->seat];
  bool any_played = false;
  for (int c = 0; c < OR_CARDS; c++) {
    if (st->owner[c] != st->seat) continue;
    if (st->where[c] == OR_AT_PLAYED) any_played = true;
    if (st->where[c] != OR_AT_HAND) continue;
    const or_trade *t = or_trade_of(c);
    if (t->kind == OR_GATHER) push(out, &n, cap, or_mv(OR_MV_GATHER, c, 0, 0, 0));
    else if (t->kind == OR_REFINE) {
      for (int a = 0; a <= t->steps; a++)
        for (int b = 0; a + b <= t->steps; b++)
          for (int d = 0; a + b + d <= t->steps; d++) {
            if (a + b + d == 0) continue;
            uint8_t u[3] = {(uint8_t)a, (uint8_t)b, (uint8_t)d}, res[OR_GOODS];
            if (or_refine_result(p->goods, u, res)) push(out, &n, cap, or_mv(OR_MV_REFINE, c, a, b, d));
          }
    } else
      for (int k = 1; k <= OR_CHEST * 2 && or_can_pay(p, t->in, k); k++) push(out, &n, cap, or_mv(OR_MV_SWAP, c, k, 0, 0));
  }
  int rl = row_len(st->row, OR_ROW), have = or_chest(p);
  for (int slot = 0; slot < rl && slot <= have; slot++) list_takes(p->goods, slot, out, &n, cap);
  for (int slot = 0; slot < OR_CROW; slot++)
    if (st->crow[slot] != OR_NONE && or_can_pay(p, or_comm_of(st->crow[slot])->cost, 1)) push(out, &n, cap, or_mv(OR_MV_CLAIM, slot, 0, 0, 0));
  if (any_played) push(out, &n, cap, or_mv(OR_MV_REST, 0, 0, 0, 0));
  if (n == 0) push(out, &n, cap, or_mv(OR_MV_PASS, 0, 0, 0, 0));
  return n;
}

bool or_legal(const void *state, bk_move m, void *user) {
  const or_state *st = state;
  if (or_kind_of(m) == OR_MV_TAKE && st->phase == OR_PH_ACT) {
    int slot = bk_move_field(m, 1);
    if (slot >= row_len(st->row, OR_ROW)) return false;
    uint8_t need[OR_GOODS] = {0, 0, 0, 0};
    for (int j = 0; j < 5; j++) {
      int g = bk_move_field(m, 2 + j);
      if (j < slot) {
        if (g >= OR_GOODS) return false;
        need[g]++;
      } else if (g != OR_NONE) return false;
    }
    if (bk_move_field(m, 7) != 0) return false;
    return or_can_pay(&st->s[st->seat], need, 1);
  }
  bk_move mv[BK_MAX_MOVES];
  int n = or_moves(state, mv, BK_MAX_MOVES, user);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}

/* the end of a seat's turn: hand back cubes past ten first, then the next seat (the round played out after the goal) */
static void finish_turn(or_state *st) {
  if (or_chest(&st->s[st->seat]) > OR_CHEST) {
    st->phase = OR_PH_DROP;
    return;
  }
  st->turns++;
  st->seat = (uint8_t)((st->seat + 1) % st->players);
  st->phase = OR_PH_ACT;
  if ((st->end_called && st->seat == 0) || st->turns >= OR_MAX_TURNS) st->phase = OR_PH_OVER;
}

static void deal_or_finish(or_state *st, bool trade) {
  if (trade && st->tdeck_n > 0) st->phase = OR_PH_DEAL_TRADE;
  else if (!trade && st->cdeck_n > 0) st->phase = OR_PH_DEAL_COMM;
  else finish_turn(st);
}

void or_apply(void *state, bk_move m, void *user) {
  (void)user;
  or_state *st = state;
  int k = or_kind_of(m), a = bk_move_field(m, 1);
  or_seat *p = &st->s[st->seat];
  switch (k) {
  case OR_MV_DEAL_TRADE: {
    if (st->phase != OR_PH_DEAL_TRADE || !bk_deck_remove(st->tdeck, &st->tdeck_n, (uint16_t)a)) CW_FATAL("ochrerow: dealt trade card %d out of turn", a);
    int slot = row_len(st->row, OR_ROW);
    if (slot >= OR_ROW) CW_FATAL("ochrerow: a trade card dealt to a full row");
    st->row[slot] = (uint8_t)a;
    memset(st->row_goods[slot], 0, OR_GOODS);
    st->where[a] = OR_AT_ROW;
    if (st->setup) {
      if (slot + 1 < OR_ROW) return;
      st->phase = OR_PH_DEAL_COMM;
      return;
    }
    finish_turn(st);
    return;
  }
  case OR_MV_DEAL_COMM: {
    if (st->phase != OR_PH_DEAL_COMM || !bk_deck_remove(st->cdeck, &st->cdeck_n, (uint16_t)a)) CW_FATAL("ochrerow: dealt commission %d out of turn", a);
    int slot = row_len(st->crow, OR_CROW);
    if (slot >= OR_CROW) CW_FATAL("ochrerow: a commission dealt to a full row");
    st->crow[slot] = (uint8_t)a;
    st->cwhere[a] = OR_COMM_ROW;
    if (st->setup) {
      if (slot + 1 < OR_CROW) return;
      st->setup = 0;
      st->phase = OR_PH_ACT;
      return;
    }
    finish_turn(st);
    return;
  }
  case OR_MV_GATHER: {
    const or_trade *t = or_trade_of(a);
    for (int g = 0; g < OR_GOODS; g++) p->goods[g] = (uint8_t)(p->goods[g] + t->out[g]);
    st->where[a] = OR_AT_PLAYED;
    finish_turn(st);
    return;
  }
  case OR_MV_REFINE: {
    uint8_t u[3] = {(uint8_t)bk_move_field(m, 2), (uint8_t)bk_move_field(m, 3), (uint8_t)bk_move_field(m, 4)}, res[OR_GOODS];
    if (!or_refine_result(p->goods, u, res)) CW_FATAL("ochrerow: a refine past the chest");
    memcpy(p->goods, res, OR_GOODS);
    st->where[a] = OR_AT_PLAYED;
    finish_turn(st);
    return;
  }
  case OR_MV_SWAP: {
    const or_trade *t = or_trade_of(a);
    int times = bk_move_field(m, 2);
    for (int g = 0; g < OR_GOODS; g++) p->goods[g] = (uint8_t)(p->goods[g] - t->in[g] * times + t->out[g] * times);
    st->where[a] = OR_AT_PLAYED;
    finish_turn(st);
    return;
  }
  case OR_MV_TAKE: {
    int slot = a, card = st->row[slot];
    for (int j = 0; j < slot; j++) {
      int g = bk_move_field(m, 2 + j);
      p->goods[g]--;
      st->row_goods[j][g]++;
    }
    for (int g = 0; g < OR_GOODS; g++) p->goods[g] = (uint8_t)(p->goods[g] + st->row_goods[slot][g]);
    st->where[card] = OR_AT_HAND;
    st->owner[card] = st->seat;
    st->seq[card] = st->next_seq++;
    for (int j = slot; j + 1 < OR_ROW; j++) {
      st->row[j] = st->row[j + 1];
      memcpy(st->row_goods[j], st->row_goods[j + 1], OR_GOODS);
    }
    st->row[OR_ROW - 1] = OR_NONE;
    memset(st->row_goods[OR_ROW - 1], 0, OR_GOODS);
    deal_or_finish(st, true);
    return;
  }
  case OR_MV_CLAIM: {
    int comm = st->crow[a];
    const or_comm *c = or_comm_of(comm);
    for (int g = 0; g < OR_GOODS; g++) p->goods[g] = (uint8_t)(p->goods[g] - c->cost[g]);
    int coin = or_coin_at(st, a);
    if (coin == 2) st->gold--, p->gold++;
    else if (coin == 1) st->silver--, p->silver++;
    st->cwhere[comm] = OR_COMM_CLAIMED;
    st->cowner[comm] = st->seat;
    st->cseq[comm] = p->ncomm;
    p->ncomm++;
    p->comm_points = (uint16_t)(p->comm_points + c->points);
    if (p->ncomm >= st->goal) st->end_called = 1;
    for (int j = a; j + 1 < OR_CROW; j++) st->crow[j] = st->crow[j + 1];
    st->crow[OR_CROW - 1] = OR_NONE;
    deal_or_finish(st, false);
    return;
  }
  case OR_MV_REST:
    for (int c = 0; c < OR_CARDS; c++)
      if (st->owner[c] == st->seat && st->where[c] == OR_AT_PLAYED) st->where[c] = OR_AT_HAND;
    finish_turn(st);
    return;
  case OR_MV_DROP:
    if (st->phase != OR_PH_DROP || !p->goods[a]) CW_FATAL("ochrerow: a drop out of turn");
    p->goods[a]--;
    finish_turn(st);
    return;
  case OR_MV_PASS: finish_turn(st); return;
  default: CW_FATAL("ochrerow: move kind %d", k);
  }
}

static bk_move deal_trade(uint16_t c) { return or_mv(OR_MV_DEAL_TRADE, c, 0, 0, 0); }
static bk_move deal_comm(uint16_t c) { return or_mv(OR_MV_DEAL_COMM, c, 0, 0, 0); }

int or_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user) {
  (void)user;
  const or_state *st = state;
  if (st->phase == OR_PH_DEAL_TRADE) return bk_deck_outcomes(st->tdeck, st->tdeck_n, out, weight, cap, deal_trade);
  if (st->phase == OR_PH_DEAL_COMM) return bk_deck_outcomes(st->cdeck, st->cdeck_n, out, weight, cap, deal_comm);
  return 0;
}

/* ── evaluation: points banked, plus what the chest and the cards are likely to become ──────────── */

static const float GRADE[OR_GOODS] = {1, 2, 3, 4};

static float seat_value(const or_state *st, int s) {
  const or_seat *p = &st->s[s];
  /* how far the game has run: the leader's commissions toward the goal */
  int lead = 0;
  for (int i = 0; i < st->players; i++)
    if (st->s[i].ncomm > lead) lead = st->s[i].ncomm;
  float late = (float)lead / (float)st->goal;
  if (st->end_called) late = 1;
  float v = (float)(p->comm_points + 3 * p->gold + p->silver);
  /* cubes: worth most of their grade while there is time to spend them, a point each (not ochre) at the end */
  for (int g = 0; g < OR_GOODS; g++) {
    float mid = GRADE[g] * 0.72f, end = g ? 1.0f : 0.0f;
    v += (float)p->goods[g] * (mid * (1 - late) + end * late);
  }
  /* a commission within reach is worth part of its points */
  float near = 0;
  for (int i = 0; i < OR_CROW; i++) {
    if (st->crow[i] == OR_NONE) continue;
    const or_comm *c = or_comm_of(st->crow[i]);
    int miss = 0;
    for (int g = 0; g < OR_GOODS; g++) miss += c->cost[g] > p->goods[g] ? (c->cost[g] - p->goods[g]) * (g + 1) : 0;
    float f = miss == 0 ? 0.35f : miss <= 2 ? 0.15f : 0;
    if (f * (float)c->points > near) near = f * (float)c->points;
  }
  v += near;
  /* the trade cards: what each makes per play, less while played (a rest turn to get it back), less late */
  float cards = 0;
  for (int c = 0; c < OR_CARDS; c++) {
    if (st->owner[c] != s || (st->where[c] != OR_AT_HAND && st->where[c] != OR_AT_PLAYED)) continue;
    const or_trade *t = or_trade_of(c);
    float w;
    if (t->kind == OR_GATHER) {
      w = 0;
      for (int g = 0; g < OR_GOODS; g++) w += GRADE[g] * (float)t->out[g];
      w *= 0.32f;
    } else if (t->kind == OR_REFINE) w = 0.42f * (float)t->steps;
    else {
      float gain = 0;
      for (int g = 0; g < OR_GOODS; g++) gain += GRADE[g] * ((float)t->out[g] - (float)t->in[g]);
      bool can = or_can_pay(p, t->in, 1);
      w = 0.3f * gain + (can ? 0.35f : 0.1f);
    }
    if (st->where[c] == OR_AT_PLAYED) w *= 0.7f;
    cards += w;
  }
  v += cards * (1 - late);
  return v;
}

void or_evaluate(const void *state, float score[BK_MAX_SEATS], void *user) {
  (void)user;
  const or_state *st = state;
  if (st->phase == OR_PH_OVER) {
    int w = or_winner(st);
    for (int s = 0; s < st->players; s++)
      score[s] = s == w ? BK_WIN - (float)st->turns : BK_LOSS + (float)or_score(st, s) + (float)st->turns * 0.001f;
    for (int s = st->players; s < BK_MAX_SEATS; s++) score[s] = 0;
    return;
  }
  for (int s = 0; s < BK_MAX_SEATS; s++) score[s] = s < st->players ? seat_value(st, s) : 0;
}

/* ── labels ────────────────────────────────────────────────────────────────────────────────────── */

static int goods_words(const uint8_t *g, char *b, size_t cap) {
  int n = 0;
  b[0] = 0;
  for (int i = 0; i < OR_GOODS; i++) {
    if (!g[i]) continue;
    n += snprintf(b + n, cap > (size_t)n ? cap - (size_t)n : 0, "%s%d %s", n ? " " : "", g[i], PIG[i]);
  }
  if (!n) snprintf(b, cap, "nothing");
  return n;
}

void or_label(const void *state, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const or_state *st = state;
  int k = or_kind_of(m), a = bk_move_field(m, 1);
  char w1[64], w2[64];
  switch (k) {
  case OR_MV_GATHER: goods_words(or_trade_of(a)->out, w1, sizeof w1); snprintf(buf, cap, "gather %s", w1); break;
  case OR_MV_REFINE: {
    int u0 = bk_move_field(m, 2), u1 = bk_move_field(m, 3), u2 = bk_move_field(m, 4);
    snprintf(buf, cap, "refine %d step%s", u0 + u1 + u2, u0 + u1 + u2 == 1 ? "" : "s");
    break;
  }
  case OR_MV_SWAP: {
    const or_trade *t = or_trade_of(a);
    int times = bk_move_field(m, 2);
    uint8_t in[OR_GOODS], out[OR_GOODS];
    for (int g = 0; g < OR_GOODS; g++) in[g] = (uint8_t)(t->in[g] * times), out[g] = (uint8_t)(t->out[g] * times);
    goods_words(in, w1, sizeof w1), goods_words(out, w2, sizeof w2);
    snprintf(buf, cap, "swap %s for %s", w1, w2);
    break;
  }
  case OR_MV_TAKE: {
    static const char *const NTH[OR_ROW] = {"first", "second", "third", "fourth", "fifth", "sixth"};
    if (a) snprintf(buf, cap, "take the %s trade card, leaving %d cube%s", NTH[a < OR_ROW ? a : OR_ROW - 1], a, a == 1 ? "" : "s");
    else snprintf(buf, cap, "take the first trade card");
    break;
  }
  case OR_MV_CLAIM: {
    int comm = st->crow[a] == OR_NONE ? -1 : st->crow[a];
    snprintf(buf, cap, "claim a commission for %d points", comm >= 0 ? or_comm_of(comm)->points : 0);
    break;
  }
  case OR_MV_REST: snprintf(buf, cap, "rest: played cards back to hand"); break;
  case OR_MV_DROP: snprintf(buf, cap, "put back one %s", PIG[a < OR_GOODS ? a : 0]); break;
  case OR_MV_PASS: snprintf(buf, cap, "pass"); break;
  case OR_MV_DEAL_TRADE: snprintf(buf, cap, "a trade card is dealt"); break;
  case OR_MV_DEAL_COMM: snprintf(buf, cap, "a commission is dealt"); break;
  default: snprintf(buf, cap, "move %d", k);
  }
}

static float priority(const void *state, bk_move m, void *user) {
  (void)state, (void)user;
  switch (or_kind_of(m)) {
  case OR_MV_CLAIM: return 5;
  case OR_MV_SWAP: return 3 + 0.1f * (float)bk_move_field(m, 2);
  case OR_MV_REFINE: return 2.5f + 0.1f * (float)(bk_move_field(m, 2) + bk_move_field(m, 3) + bk_move_field(m, 4));
  case OR_MV_GATHER: return 2;
  case OR_MV_TAKE: return 1.5f - 0.2f * (float)bk_move_field(m, 1);
  case OR_MV_REST: return 1;
  default: return 0;
  }
}

void or_rules(bk_game *g, int players) {
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(or_state);
  g->moves = or_moves;
  g->apply = or_apply;
  g->turn = or_turn;
  g->terminal = or_terminal;
  g->evaluate = or_evaluate;
  g->outcomes = or_outcomes;
  g->priority = priority;
}
