/* Bottleworks rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <stdio.h>
#include <string.h>

#include "boardkit/bk_pieces.h"

/* ── the tiles ──────────────────────────────────────────────────────── */
#define START_RACK { BW_RACK, 0, 0, 1, 0, 0, 2, BW_TF_START }
#define START_BOTTLER { BW_BOTTLER, 0, 1, 0, 2, 2, 2, BW_TF_START }
#define START_SET START_RACK, START_RACK, START_RACK, START_BOTTLER, START_BOTTLER
/* kind, cost, bottle, store, power, crew, players, flags */
#define RACK(st, c, n) { BW_RACK, c, 0, st, 0, 0, n, 0 }
#define BOTTLER(b, pw, cr, c, n) { BW_BOTTLER, c, b, 0, pw, cr, n, 0 }
#define ARM(b, pw, c, n) { BW_ARM, c, b, 0, pw, 0, n, 0 }
#define CREWBOT(cut, pw, c, n) { BW_CREWBOT, c, 0, 0, pw, cut, n, 0 }
#define DESK(cut, b, pw, c, n) { BW_DESK, c, b, 0, pw, cut, n, 0 }
#define SAVER(sv, c, n) { BW_SAVER, c, 0, 0, sv, 0, n, 0 }
const bw_tile_def BW_TILE[] = {
  START_SET, START_SET, START_SET, START_SET, /* 0..19: seat p owns 5p..5p+4 */
  RACK(2, 5, 2), RACK(2, 6, 3), RACK(3, 9, 2), RACK(3, 10, 4), RACK(4, 13, 2), RACK(4, 15, 3), RACK(5, 18, 2), RACK(5, 20, 4),
  RACK(6, 23, 2), RACK(6, 25, 3), RACK(7, 29, 2), RACK(8, 33, 3),
  BOTTLER(2, 2, 2, 10, 2), BOTTLER(2, 2, 2, 11, 3), BOTTLER(2, 3, 1, 13, 2), BOTTLER(3, 3, 2, 16, 2), BOTTLER(3, 3, 2, 17, 4),
  BOTTLER(3, 2, 2, 19, 2), BOTTLER(4, 4, 2, 22, 3), BOTTLER(4, 3, 2, 25, 2), BOTTLER(4, 3, 1, 28, 4), BOTTLER(5, 4, 2, 32, 2),
  BOTTLER(5, 3, 1, 36, 3),
  ARM(1, 1, 7, 2), ARM(1, 1, 8, 3), ARM(2, 2, 12, 2), ARM(2, 1, 15, 2), ARM(2, 1, 16, 4), ARM(3, 2, 20, 2), ARM(3, 1, 24, 3), ARM(4, 2, 29, 2),
  CREWBOT(1, 1, 6, 2), CREWBOT(1, 1, 7, 3), CREWBOT(1, 0, 10, 2), CREWBOT(2, 1, 13, 2), CREWBOT(2, 1, 14, 4), CREWBOT(2, 0, 17, 2),
  CREWBOT(3, 1, 22, 3),
  DESK(1, 1, 1, 10, 2), DESK(1, 1, 0, 13, 3), DESK(2, 1, 1, 16, 2), DESK(2, 2, 1, 21, 2), DESK(3, 2, 1, 26, 4),
  SAVER(1, 6, 2), SAVER(2, 10, 2), SAVER(2, 11, 4), SAVER(3, 15, 2), SAVER(4, 20, 3), SAVER(5, 26, 2),
  /* the spares: one of each kind, three of them dealt into the first market */
  { BW_RACK, 11, 0, 4, 0, 0, 2, BW_TF_SPARE }, { BW_BOTTLER, 14, 3, 0, 3, 2, 2, BW_TF_SPARE }, { BW_ARM, 12, 2, 0, 1, 0, 2, BW_TF_SPARE },
  { BW_CREWBOT, 8, 0, 0, 0, 1, 2, BW_TF_SPARE }, { BW_DESK, 9, 1, 0, 1, 1, 2, BW_TF_SPARE }, { BW_SAVER, 8, 0, 0, 2, 0, 2, BW_TF_SPARE },
};
const int BW_NTILE = (int)(sizeof BW_TILE / sizeof BW_TILE[0]);
#define FIRST_SPARE (BW_NTILE - BW_KINDS)

static const char *const KIND_NAME[BW_KINDS] = { "crate rack", "bottler", "robot arm", "crew bot", "control desk", "power saver" };
static const char *const KIND_PLURAL[BW_KINDS] = { "crate racks", "bottlers", "robot arms", "crew bots", "control desks", "power savers" };
const char *bw_kind_name(int k) { return k >= 0 && k < BW_KINDS ? KIND_NAME[k] : "?"; }
const char *bw_kind_plural(int k) { return k >= 0 && k < BW_KINDS ? KIND_PLURAL[k] : "?"; }

/* order tiles: the start tiles dealt, and the draw stack, by player count */
static const int16_t START_TILES[BW_MAX_P + 1] = { 0, 0, (1 << 2) | (1 << 10), (1 << 5) | (1 << 7) | (1 << 8),
                                                   (1 << 7) | (1 << 8) | (1 << 9) | (1 << 10) };
static const int16_t STACK_TILES[BW_MAX_P + 1] = { 0, 0, (1 << 1) | (1 << 4) | (1 << 6) | (1 << 8),
                                                   (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 6),
                                                   (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 6) };
static const int8_t DISCOUNT[BW_ORDER_TILES + 1] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4 };
int bw_discount(int t) { return t >= 0 && t <= BW_ORDER_TILES ? DISCOUNT[t] : 0; }
int bw_extra_tiles(int players) { return players - 2; }
int bw_pay_mult(int round) { return round >= BW_ROUNDS ? 2 : 1; }

/* ── queries ────────────────────────────────────────────────────────── */
int bw_turn(const bw_state *s) {
  switch (s->phase) {
  case BW_PH_SETUP:
  case BW_PH_DRAW:
  case BW_PH_POWER: return BK_CHANCE;
  case BW_PH_OVER: return -1;
  default: return s->cur;
  }
}
int bw_total_crew(const bw_state *s, int p) { return BW_CREW + s->p[p].temps; }
int bw_free_crew(const bw_state *s, int p) {
  const bw_player *q = &s->p[p];
  int f = bw_total_crew(s, p) - q->crew_in - q->bid - q->used;
  return f > 0 ? f : 0;
}
int bw_max_bid(const bw_state *s, int p) {
  int f = bw_free_crew(s, p) - 1;
  return f > 0 ? f : 0;
}
int bw_price(const bw_state *s, int p, int tile) {
  int c = BW_TILE[tile].cost - bw_discount(s->p[p].tile);
  return c > 0 ? c : 0;
}
int bw_temp_price(const bw_state *s, int p) {
  int c = BW_TEMP_COST - bw_discount(s->p[p].tile);
  return c > 0 ? c : 0;
}
int bw_column_top(const bw_state *s, int kind) {
  int best = -1;
  for (int t = 0; t < BW_NTILE; t++)
    if (s->loc[t] == BW_L_SUPPLY && BW_TILE[t].kind == kind && (best < 0 || BW_TILE[t].cost < BW_TILE[best].cost)) best = t;
  return best;
}
int bw_column_count(const bw_state *s, int kind) {
  int n = 0;
  for (int t = 0; t < BW_NTILE; t++) n += s->loc[t] == BW_L_SUPPLY && BW_TILE[t].kind == kind;
  return n;
}
int bw_bay_kind(int bay) { return bay == BW_BAY_DESK ? BW_DESK : bay == BW_BAY_SAVER ? BW_SAVER : -1; }
static bool bay_fits(int tile, int bay) {
  int k = BW_TILE[tile].kind, bk = bw_bay_kind(bay);
  return bk >= 0 ? k == bk : (k != BW_DESK && k != BW_SAVER);
}
static bool bay_needs_opening(const bw_player *q, int bay) {
  return bay >= BW_PAID_BAY && bay < BW_FLOOR && !(q->opened & (1 << (bay - BW_PAID_BAY)));
}
static bool bay_ok_cash(const bw_state *s, int p, int tile, int bay, int cash) {
  const bw_player *q = &s->p[p];
  if (bay < 0 || bay >= BW_BAYS || q->bay[bay] >= 0 || !bay_fits(tile, bay)) return false;
  if (bay_needs_opening(q, bay) && cash < BW_BAY_COST) return false;
  return true;
}
static int tile_gain(const bw_state *s, int p, int tile);
bool bw_bay_ok(const bw_state *s, int p, int tile, int bay) { return bay_ok_cash(s, p, tile, bay, s->p[p].cash); }
/* a bay the tile could go in with this much cash left */
static bool any_bay_cash(const bw_state *s, int p, int tile, int cash) {
  for (int b = 0; b < BW_BAYS; b++)
    if (bay_ok_cash(s, p, tile, b, cash)) return true;
  return false;
}
static bool any_bay(const bw_state *s, int p, int tile) { return any_bay_cash(s, p, tile, s->p[p].cash); }
static int kept_free(const bw_player *q) {
  for (int k = 0; k < BW_KEEP; k++)
    if (q->kept[k] < 0) return k;
  return -1;
}

/* ── the shift: meters and run plans ────────────────────────────────── */
void bw_meters(const bw_state *s, int p, int mask, int *bottle, int *store, int *power, int *crew) {
  const bw_player *q = &s->p[p];
  int b = 0, st = 0, pw = 0, need = 0, cut = 0, save = 0;
  for (int i = 0; i < BW_BAYS; i++) {
    int t = q->bay[i];
    if (t < 0) continue;
    const bw_tile_def *d = &BW_TILE[t];
    switch (d->kind) {
    case BW_RACK: st += d->store; break;
    case BW_SAVER: save += d->power; break;
    case BW_DESK: b += d->bottle, pw += d->power, cut += d->crew; break;
    default:
      if (!(mask & (1 << i))) break;
      b += d->bottle, pw += d->power;
      if (d->kind == BW_BOTTLER) need += d->crew;
      if (d->kind == BW_CREWBOT) cut += d->crew;
      break;
    }
  }
  pw -= save;
  if (pw < 1) pw = 1;
  need -= cut;
  if (need < 0) need = 0;
  if (bottle) *bottle = b;
  if (store) *store = st;
  if (power) *power = pw;
  if (crew) *crew = need;
}

static int plan_pay(int bottle, int store, int power, int price) { return 10 * (bottle < store ? bottle : store) - power * price; }

/* every way to run the works, kept as the best pay for each crew count: bottlers in any subset, then the best robot
 * arms and crew bots up to one robot per running bottler */
int bw_plans(const bw_state *s, int p, int price, bw_plan *out, int cap) {
  const bw_player *q = &s->p[p];
  int bot[BW_FLOOR], arm[BW_FLOOR], cb[BW_FLOOR], nb = 0, na = 0, nc = 0;
  for (int i = 0; i < BW_FLOOR; i++) {
    int t = q->bay[i];
    if (t < 0) continue;
    int k = BW_TILE[t].kind;
    if (k == BW_BOTTLER) bot[nb++] = i;
    else if (k == BW_ARM) arm[na++] = i;
    else if (k == BW_CREWBOT) cb[nc++] = i;
  }
  /* robots best first: arms by batches then less power, crew bots by crew cut then less power (insertion sorts) */
  for (int i = 1; i < na; i++)
    for (int j = i; j > 0; j--) {
      const bw_tile_def *a = &BW_TILE[q->bay[arm[j]]], *b = &BW_TILE[q->bay[arm[j - 1]]];
      if (a->bottle > b->bottle || (a->bottle == b->bottle && a->power < b->power)) { int x = arm[j]; arm[j] = arm[j - 1]; arm[j - 1] = x; }
      else break;
    }
  for (int i = 1; i < nc; i++)
    for (int j = i; j > 0; j--) {
      const bw_tile_def *a = &BW_TILE[q->bay[cb[j]]], *b = &BW_TILE[q->bay[cb[j - 1]]];
      if (a->crew > b->crew || (a->crew == b->crew && a->power < b->power)) { int x = cb[j]; cb[j] = cb[j - 1]; cb[j - 1] = x; }
      else break;
    }
  int limit = bw_total_crew(s, p) - 1;
  bw_plan best[BW_CREW + BW_TEMPS + 1];
  bool have[BW_CREW + BW_TEMPS + 1] = { 0 };
  for (int sub = 0; sub < (1 << nb); sub++) {
    int mb = 0, n = 0;
    for (int i = 0; i < nb; i++)
      if (sub & (1 << i)) mb |= 1 << bot[i], n++;
    for (int ka = 0; ka <= na && ka <= n; ka++) {
      int ma = mb;
      for (int i = 0; i < ka; i++) ma |= 1 << arm[i];
      for (int kc = 0; kc <= nc && ka + kc <= n; kc++) {
        int m = ma;
        for (int i = 0; i < kc; i++) m |= 1 << cb[i];
        int b, st, pw, cr;
        bw_meters(s, p, m, &b, &st, &pw, &cr);
        if (cr > limit) continue;
        int pay = plan_pay(b, st, pw, price);
        bw_plan *x = &best[cr];
        if (!have[cr] || pay > x->pay || (pay == x->pay && pw < x->power)) {
          have[cr] = true;
          *x = (bw_plan){ (int16_t)m, (int16_t)cr, (int16_t)b, (int16_t)st, (int16_t)pw, (int16_t)pay };
        }
      }
    }
  }
  /* the frontier: fewer crew, or more pay */
  bw_plan front[BW_CREW + BW_TEMPS + 1];
  int nf = 0;
  for (int c = 0; c <= limit && c <= BW_CREW + BW_TEMPS; c++)
    if (have[c] && (nf == 0 || best[c].pay > front[nf - 1].pay)) front[nf++] = best[c];
  if (nf == 0) CW_FATAL("bottleworks: no way to run seat %d's works", p); /* (all off always fits) */
  int from = nf > cap ? nf - cap : 0;
  for (int i = from; i < nf; i++) out[i - from] = front[i];
  return nf - from;
}
int bw_best_pay(const bw_state *s, int p, int price) {
  bw_plan pl[BW_PLAN_MAX];
  int n = bw_plans(s, p, price, pl, BW_PLAN_MAX);
  return pl[n - 1].pay;
}
int bw_round_pay(const bw_state *s, int p, const bw_plan *pl) {
  (void)p;
  return plan_pay(pl->bottle, pl->store, pl->power, s->price) * bw_pay_mult(s->round);
}

/* ── setup ──────────────────────────────────────────────────────────── */
void bw_setup(bw_state *s, int players) {
  if (players < 2 || players > BW_MAX_P) CW_FATAL("bottleworks: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->players = (int16_t)players;
  s->phase = BW_PH_SETUP;
  s->round = 1;
  s->price = 1;
  s->cur = 0;
  s->picker = s->auc_slot = s->auc_leader = -1;
  s->to_place = s->place_from = -1;
  s->power_left[0] = 2, s->power_left[1] = 4, s->power_left[2] = 2;
  s->last_kind = 0, s->last_seat = -1;
  memset(s->market, -1, sizeof s->market);
  for (int t = 0; t < BW_NTILE; t++) {
    const bw_tile_def *d = &BW_TILE[t];
    s->loc[t] = BW_L_BOX;
    if (d->flags & BW_TF_START) {
      int owner = t / 5;
      if (owner < players) s->loc[t] = BW_L_OWNED;
    } else if (!(d->flags & BW_TF_SPARE) && d->players <= players)
      s->loc[t] = BW_L_SUPPLY;
  }
  for (int p = 0; p < BW_MAX_P; p++) {
    bw_player *q = &s->p[p];
    memset(q->bay, -1, sizeof q->bay);
    memset(q->kept, -1, sizeof q->kept);
    if (p >= players) continue;
    q->cash = BW_START_CASH;
    for (int i = 0; i < 5; i++) q->bay[i] = (int8_t)(5 * p + i);
    q->run_mask = (1 << 3) | (1 << 4);
    q->crew_in = 4;
  }
  s->in_stack = STACK_TILES[players];
}

/* ── moves ──────────────────────────────────────────────────────────── */
static int seats_without_tile(const bw_state *s) {
  int n = 0;
  for (int p = 0; p < s->players; p++) n += s->p[p].tile == 0;
  return n;
}
static int next_picker(const bw_state *s) {
  int best = -1;
  for (int p = 0; p < s->players; p++)
    if (s->p[p].tile == 0 && (best < 0 || s->p[p].old_tile > s->p[best].old_tile)) best = p;
  return best;
}

static int moves_impl(const bw_state *s, bk_move *out, bool cpu) {
  int n = 0, c = s->cur;
  const bw_player *q = c >= 0 && c < BW_MAX_P ? &s->p[c] : NULL;
  switch (s->phase) {
  case BW_PH_PICK:
    for (int i = 0; i < s->ndrawn; i++)
      if (s->drawn[i]) out[n++] = bw_mv(BW_MV_PICK, i);
    break;
  case BW_PH_BID: {
    int mx = bw_max_bid(s, c);
    for (int b = s->auc_high + 1; b <= mx; b++) out[n++] = bw_mv(BW_MV_BID, b);
    if (s->auc_high >= 0) out[n++] = bw_mv(BW_MV_PASS, 0);
    break;
  }
  case BW_PH_PLEDGE: {
    int mx = bw_max_bid(s, c);
    for (int b = 0; b <= mx; b++) out[n++] = bw_mv(BW_MV_PLEDGE, b);
    break;
  }
  case BW_PH_MARKET:
  case BW_PH_EXTRA:
    for (int k = 0; k < BW_KINDS; k++)
      if (bw_column_top(s, k) >= 0) out[n++] = bw_mv(BW_MV_COLUMN, k);
    if (s->phase == BW_PH_EXTRA) out[n++] = bw_mv(BW_MV_ENOUGH, 0);
    break;
  case BW_PH_BUILD: {
    bool crew = bw_free_crew(s, c) > 0;
    if (crew)
      for (int i = 0; i < s->nmarket; i++) {
        int t = s->market[i];
        if (q->cash >= bw_price(s, c, t) && (any_bay_cash(s, c, t, q->cash - bw_price(s, c, t)) || kept_free(q) >= 0)) {
          /* (two market tiles alike are one choice to the CPU) */
          bool dup = false;
          if (cpu)
            for (int j = 0; j < i && !dup; j++) {
              const bw_tile_def *a = &BW_TILE[s->market[j]], *b = &BW_TILE[t];
              dup = a->kind == b->kind && a->cost == b->cost && a->bottle == b->bottle && a->store == b->store && a->power == b->power &&
                    a->crew == b->crew;
            }
          /* (in the last round the CPU buys only what pays for itself in the doubled pay) */
          if (!dup && cpu && s->round == BW_ROUNDS && 2 * tile_gain(s, c, t) < bw_price(s, c, t)) dup = true;
          if (!dup) out[n++] = bw_mv(BW_MV_BUY, i);
        }
      }
    for (int k = 0; k < BW_KEEP; k++)
      if (q->kept[k] >= 0 && any_bay(s, c, q->kept[k])) out[n++] = bw_mv(BW_MV_SETKEPT, k);
    if (crew) {
      /* (the CPU tears down only to make room: a floor with no empty bay, or a special bay whose kind is for sale) */
      bool floor_full = true;
      for (int b = 0; b < BW_FLOOR; b++) floor_full = floor_full && (q->bay[b] >= 0 || bay_needs_opening(q, b));
      for (int b = 0; b < BW_BAYS; b++) {
        if (q->bay[b] < 0) continue;
        if (cpu) {
          int bk = bw_bay_kind(b);
          bool want = b < BW_FLOOR ? floor_full : false;
          for (int i = 0; bk >= 0 && i < s->nmarket && !want; i++) want = BW_TILE[(int)s->market[i]].kind == bk;
          if (!want) continue;
        }
        out[n++] = bw_mv(BW_MV_TEAR, b);
      }
    }
    out[n++] = bw_mv(BW_MV_DONE, 0);
    break;
  }
  case BW_PH_PLACE: {
    bool free_floor = false, paid[2] = { false, false };
    for (int b = 0; b < BW_BAYS; b++) {
      if (!bw_bay_ok(s, c, s->to_place, b)) continue;
      if (cpu && b < BW_FLOOR) { /* empty floor bays are alike: the first free one, and each unopened one once */
        if (bay_needs_opening(q, b)) {
          if (paid[0] || paid[1]) continue;
          paid[b - BW_PAID_BAY] = true;
        } else {
          if (free_floor) continue;
          free_floor = true;
        }
      }
      out[n++] = bw_mv(BW_MV_PLACE, b);
    }
    if (s->place_from < 0 && kept_free(q) >= 0 && !(cpu && s->round == BW_ROUNDS && n > 0)) out[n++] = bw_mv(BW_MV_KEEP, 0);
    break;
  }
  case BW_PH_HIRE: {
    int pr = bw_temp_price(s, c);
    for (int k = 0; k <= BW_TEMPS; k++)
      if (k * pr <= q->cash) out[n++] = bw_mv(BW_MV_HIRE, k);
    break;
  }
  case BW_PH_RUN:
    for (int i = cpu && q->nplan > 2 ? q->nplan - 2 : 0; i < q->nplan; i++) out[n++] = bw_mv(BW_MV_RUN, i); /* (the CPU weighs the two best) */
    break;
  default: break;
  }
  return n;
}
static int moves_all(const void *st, bk_move *out, int cap, void *u) { (void)u, (void)cap; return moves_impl(st, out, false); }
static int moves_cpu(const void *st, bk_move *out, int cap, void *u) { (void)u, (void)cap; return moves_impl(st, out, true); }

static int outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u, (void)cap;
  const bw_state *s = st;
  int n = 0;
  switch (s->phase) {
  case BW_PH_SETUP:
    if (s->spares_dealt == 0 && seats_without_tile(s) > 0) {
      int dealt = 0;
      for (int p = 0; p < s->players; p++)
        if (s->p[p].tile) dealt |= 1 << s->p[p].tile;
      for (int t = 1; t <= BW_ORDER_TILES; t++)
        if ((START_TILES[s->players] & (1 << t)) && !(dealt & (1 << t))) out[n] = bw_mv(BW_MV_DEAL, t), w[n++] = 1;
    } else
      for (int k = 0; k < BW_KINDS; k++)
        if (s->loc[FIRST_SPARE + k] == BW_L_BOX) out[n] = bw_mv(BW_MV_SPARE, k), w[n++] = 1;
    break;
  case BW_PH_DRAW:
    for (int t = 1; t <= BW_ORDER_TILES; t++)
      if (s->in_stack & (1 << t)) out[n] = bw_mv(BW_MV_DRAW, t), w[n++] = 1;
    break;
  case BW_PH_POWER:
    for (int v = 0; v < 3; v++)
      if (s->power_left[v] > 0) out[n] = bw_mv(BW_MV_POWERUP, v), w[n++] = (uint32_t)s->power_left[v];
    break;
  default: break;
  }
  return n;
}

/* ── apply ──────────────────────────────────────────────────────────── */
static void begin_market(bw_state *s);
static void begin_build(bw_state *s);
static void market_next(bw_state *s);
static void begin_run(bw_state *s);

static void begin_round(bw_state *s) {
  for (int p = 0; p < s->players; p++) {
    bw_player *q = &s->p[p];
    q->old_tile = q->tile;
    q->tile = 0;
    q->bid = q->used = 0;
  }
  s->ndrawn = 0;
  memset(s->drawn, 0, sizeof s->drawn);
  s->phase = BW_PH_DRAW;
}

static void end_auction(bw_state *s) {
  /* the order: by the new tiles, lowest first */
  for (int i = 0; i < s->players; i++) s->order[i] = (int16_t)i;
  for (int i = 1; i < s->players; i++)
    for (int j = i; j > 0 && s->p[s->order[j]].tile < s->p[s->order[j - 1]].tile; j--) {
      int16_t x = s->order[j];
      s->order[j] = s->order[j - 1], s->order[j - 1] = x;
    }
  /* the old tiles and the undrawn ones make the next stack */
  int held = 0;
  for (int p = 0; p < s->players; p++) held |= 1 << s->p[p].tile;
  s->in_stack = (int16_t)((START_TILES[s->players] | STACK_TILES[s->players]) & ~held);
  s->ndrawn = 0;
  s->picker = s->auc_slot = s->auc_leader = -1;
  begin_market(s);
}

static void next_auction(bw_state *s) {
  int left = seats_without_tile(s);
  if (left == 0) { end_auction(s); return; }
  if (left == 1) {
    int p = next_picker(s);
    for (int i = 0; i < s->ndrawn; i++)
      if (s->drawn[i]) { s->p[p].tile = s->drawn[i], s->drawn[i] = 0; break; }
    s->cur = (int16_t)p;
    s->phase = BW_PH_PLEDGE;
    return;
  }
  s->cur = s->picker;
  s->phase = BW_PH_PICK;
}

static int next_bidder(const bw_state *s, int from) {
  for (int k = 1; k <= s->players; k++) {
    int p = (from + k) % s->players;
    if (s->auc_in & (1 << p)) return p;
  }
  return from;
}

static void win_auction(bw_state *s) {
  int w = s->auc_leader;
  s->p[w].tile = s->drawn[s->auc_slot];
  s->p[w].bid = s->auc_high;
  s->drawn[s->auc_slot] = 0;
  s->last_kind = BW_MV_BID, s->last_seat = (int16_t)w, s->last_a = s->auc_high, s->last_b = s->p[w].tile;
  if (w == s->picker) s->picker = (int16_t)next_picker(s);
  next_auction(s);
}

static void begin_market(bw_state *s) {
  s->phase = BW_PH_MARKET;
  s->oi = 0;
  s->cur = s->order[0];
  s->picks_left = (int16_t)bw_free_crew(s, s->cur);
  s->extra_left = (int16_t)bw_extra_tiles(s->players);
  market_next(s);
}
static bool supply_empty(const bw_state *s) {
  for (int k = 0; k < BW_KINDS; k++)
    if (bw_column_top(s, k) >= 0) return false;
  return true;
}
/* after a market pick (or at the start): whose pick, or on to building */
static void market_next(bw_state *s) {
  if (supply_empty(s)) { begin_build(s); return; }
  if (s->phase == BW_PH_EXTRA) {
    if (s->extra_left <= 0) begin_build(s);
    return;
  }
  while (s->picks_left <= 0) {
    if (++s->oi >= s->players) {
      if (s->extra_left > 0) {
        s->phase = BW_PH_EXTRA;
        s->cur = s->order[s->players - 1];
      } else
        begin_build(s);
      return;
    }
    s->cur = s->order[s->oi];
    s->picks_left = (int16_t)bw_free_crew(s, s->cur);
  }
}

static void begin_build(bw_state *s) {
  s->phase = BW_PH_BUILD;
  s->oi = 0;
  s->cur = s->order[0];
}

static void begin_run(bw_state *s) {
  /* the market's leftovers go back to their columns */
  for (int i = 0; i < s->nmarket; i++) s->loc[(int)s->market[i]] = BW_L_SUPPLY;
  memset(s->market, -1, sizeof s->market);
  s->nmarket = 0;
  for (int p = 0; p < s->players; p++) {
    bw_player *q = &s->p[p];
    q->bid = q->used = 0, q->crew_in = 0;
    q->nplan = (int16_t)bw_plans(s, p, s->price, q->plan, BW_PLAN_MAX);
  }
  s->phase = BW_PH_RUN;
  s->oi = 0;
  s->cur = s->order[0];
}

static void pay_day(bw_state *s) {
  for (int p = 0; p < s->players; p++) {
    bw_player *q = &s->p[p];
    int b, st, pw;
    bw_meters(s, p, q->run_mask, &b, &st, &pw, NULL);
    int pay = plan_pay(b, st, pw, s->price) * bw_pay_mult(s->round);
    q->last_pay = (int16_t)pay;
    q->cash = (int16_t)(q->cash + pay < 0 ? 0 : q->cash + pay);
  }
  if (++s->round > BW_ROUNDS) {
    s->round = BW_ROUNDS;
    s->phase = BW_PH_OVER;
    return;
  }
  begin_round(s);
}

static void apply_one(bw_state *s, bk_move m) {
  int k = bw_mv_kind(m), a = bw_mv_a(m), c = s->cur;
  bw_player *q = &s->p[c];
  if (k < BW_MV_KINDS) {
    s->decisions++;
    s->last_kind = (int16_t)k, s->last_seat = (int16_t)c, s->last_a = (int16_t)a, s->last_b = 0;
  }
  switch (k) {
  case BW_MV_DEAL: {
    for (int p = 0; p < s->players; p++)
      if (!s->p[p].tile) { s->p[p].tile = (int16_t)a; break; }
    break;
  }
  case BW_MV_SPARE: {
    int t = FIRST_SPARE + a;
    s->loc[t] = BW_L_MARKET;
    s->market[s->nmarket++] = (int8_t)t;
    if (++s->spares_dealt == 3) begin_round(s);
    break;
  }
  case BW_MV_DRAW:
    s->in_stack &= (int16_t)~(1 << a);
    s->drawn[s->ndrawn++] = (int16_t)a;
    if (s->ndrawn == s->players) {
      /* sorted, so the table shows them in order */
      for (int i = 1; i < s->ndrawn; i++)
        for (int j = i; j > 0 && s->drawn[j] < s->drawn[j - 1]; j--) {
          int16_t x = s->drawn[j];
          s->drawn[j] = s->drawn[j - 1], s->drawn[j - 1] = x;
        }
      s->picker = (int16_t)next_picker(s);
      next_auction(s);
    }
    break;
  case BW_MV_POWERUP:
    s->power_left[a]--;
    s->power_drawn++;
    s->price = (int16_t)(s->price + a);
    s->last_power = (int16_t)a;
    pay_day(s);
    break;
  case BW_MV_PICK:
    s->auc_slot = (int16_t)a;
    s->auc_high = -1;
    s->auc_leader = -1;
    s->auc_in = 0;
    for (int p = 0; p < s->players; p++)
      if (!s->p[p].tile) s->auc_in |= (int16_t)(1 << p);
    s->last_b = s->drawn[a];
    s->phase = BW_PH_BID;
    break;
  case BW_MV_BID:
    s->auc_high = (int16_t)a;
    s->auc_leader = (int16_t)c;
    s->last_b = s->drawn[s->auc_slot];
    s->cur = (int16_t)next_bidder(s, c);
    if (s->cur == c) win_auction(s);
    break;
  case BW_MV_PASS:
    s->auc_in &= (int16_t)~(1 << c);
    s->last_b = s->drawn[s->auc_slot];
    s->cur = (int16_t)next_bidder(s, c);
    if (s->cur == s->auc_leader) win_auction(s);
    break;
  case BW_MV_PLEDGE:
    q->bid = (int16_t)a;
    s->last_b = q->tile;
    end_auction(s);
    break;
  case BW_MV_COLUMN: {
    int t = bw_column_top(s, a);
    if (t < 0) CW_FATAL("bottleworks: the %s column is empty", bw_kind_name(a));
    s->loc[t] = BW_L_MARKET;
    s->market[s->nmarket++] = (int8_t)t;
    s->last_b = (int16_t)t;
    if (s->phase == BW_PH_EXTRA) s->extra_left--;
    else s->picks_left--;
    market_next(s);
    break;
  }
  case BW_MV_ENOUGH: begin_build(s); break;
  case BW_MV_BUY: {
    int t = s->market[a];
    int pr = bw_price(s, c, t);
    q->cash = (int16_t)(q->cash - pr);
    q->used++;
    s->loc[t] = BW_L_OWNED;
    memmove(&s->market[a], &s->market[a + 1], (size_t)(s->nmarket - a - 1));
    s->market[--s->nmarket] = -1;
    s->to_place = (int16_t)t, s->place_from = -1;
    s->last_b = (int16_t)t;
    s->phase = BW_PH_PLACE;
    break;
  }
  case BW_MV_SETKEPT:
    s->to_place = q->kept[a], s->place_from = (int16_t)a;
    q->kept[a] = -1;
    s->last_b = s->to_place;
    s->phase = BW_PH_PLACE;
    break;
  case BW_MV_PLACE:
    if (bay_needs_opening(q, a)) q->cash -= BW_BAY_COST, q->opened |= (int16_t)(1 << (a - BW_PAID_BAY));
    q->bay[a] = (int8_t)s->to_place;
    q->run_mask &= (int16_t)~(1 << a); /* (a new tile runs from the next shift) */
    s->last_b = s->to_place;
    s->to_place = s->place_from = -1;
    s->phase = BW_PH_BUILD;
    break;
  case BW_MV_KEEP:
    q->kept[kept_free(q)] = (int8_t)s->to_place;
    s->last_b = s->to_place;
    s->to_place = s->place_from = -1;
    s->phase = BW_PH_BUILD;
    break;
  case BW_MV_TEAR:
    s->last_b = q->bay[a];
    s->loc[(int)q->bay[a]] = BW_L_BOX;
    q->bay[a] = -1;
    q->run_mask &= (int16_t)~(1 << a);
    q->used++;
    { /* a robot left without a running bottler stops */
      int bot = 0, rob = 0;
      for (int b = 0; b < BW_FLOOR; b++)
        if (q->bay[b] >= 0 && (q->run_mask & (1 << b))) {
          int kk = BW_TILE[(int)q->bay[b]].kind;
          bot += kk == BW_BOTTLER, rob += kk == BW_ARM || kk == BW_CREWBOT;
        }
      for (int b = BW_FLOOR - 1; b >= 0 && rob > bot; b--)
        if (q->bay[b] >= 0 && (q->run_mask & (1 << b)) && (BW_TILE[(int)q->bay[b]].kind == BW_ARM || BW_TILE[(int)q->bay[b]].kind == BW_CREWBOT))
          q->run_mask &= (int16_t)~(1 << b), rob--;
    }
    break;
  case BW_MV_DONE: s->phase = BW_PH_HIRE; break;
  case BW_MV_HIRE:
    q->cash = (int16_t)(q->cash - a * bw_temp_price(s, c));
    q->temps = (int16_t)a;
    /* building is over for this seat: its crew come back from the auction and the market, and the canteen keeps
     * only as many as the works still has (temps that leave go now) */
    q->used = q->bid = 0;
    if (q->crew_in > bw_total_crew(s, c)) q->crew_in = (int16_t)bw_total_crew(s, c);
    if (++s->oi >= s->players) begin_run(s);
    else s->cur = s->order[s->oi], s->phase = BW_PH_BUILD;
    break;
  case BW_MV_RUN: {
    const bw_plan *pl = &q->plan[a];
    q->run_mask = pl->mask;
    q->crew_in = pl->crew;
    s->last_b = pl->pay;
    if (++s->oi >= s->players) s->phase = BW_PH_POWER;
    else s->cur = s->order[s->oi];
    break;
  }
  default: CW_FATAL("bottleworks: move kind %d in phase %d", k, s->phase);
  }
}

static void apply(void *st, bk_move m, void *u) {
  (void)u;
  bw_state *s = st;
  apply_one(s, m);
  /* a decision with only one way to go plays itself (a raise nobody can make, a single plan, no tile to buy) */
  for (int guard = 0; guard < 64; guard++) {
    if (s->phase == BW_PH_OVER || bw_turn(s) == BK_CHANCE) return;
    bk_move mv[BK_MAX_MOVES];
    int n = moves_impl(s, mv, false);
    if (n == 0) CW_FATAL("bottleworks: no move in phase %d", s->phase);
    if (n > 1) return;
    int d = s->decisions;
    int16_t lk = s->last_kind, ls = s->last_seat, la = s->last_a, lb = s->last_b;
    apply_one(s, mv[0]);
    /* (a forced move is not a decision: the last decision stays what the view shows) */
    if (bw_mv_kind(mv[0]) < BW_MV_KINDS) s->decisions = (int16_t)d, s->last_kind = lk, s->last_seat = ls, s->last_a = la, s->last_b = lb;
  }
  CW_FATAL("bottleworks: forced moves did not settle");
}

static int turn_cb(const void *st, void *u) { (void)u; return bw_turn(st); }
static bool terminal(const void *st, void *u) { (void)u; return ((const bw_state *)st)->phase == BW_PH_OVER; }

int bw_winner(const bw_state *s) {
  if (s->phase != BW_PH_OVER) return -1;
  int w = 0;
  for (int p = 1; p < s->players; p++)
    if (s->p[p].cash > s->p[w].cash || (s->p[p].cash == s->p[w].cash && s->p[p].last_pay > s->p[w].last_pay)) w = p;
  return w;
}

/* ── evaluation ─────────────────────────────────────────────────────── */
/* the pays still to come from the works as it stands (best plan), with the price rising about one a round */
static float seat_value(const bw_state *s, int p) {
  const bw_player *q = &s->p[p];
  bw_plan pl[BW_PLAN_MAX];
  int n = bw_plans(s, p, s->price, pl, BW_PLAN_MAX);
  const bw_plan *b = &pl[n - 1];
  float left = (float)(s->power_left[0] + s->power_left[1] + s->power_left[2]);
  float rise = left > 0 ? (float)(s->power_left[1] + 2 * s->power_left[2]) / left : 0;
  float v = (float)q->cash, earn = 10.0f * (float)(b->bottle < b->store ? b->bottle : b->store);
  int r0 = s->round;
  /* a seat that has chosen its shift this round is paid for what it runs, not for its best */
  bool chosen = s->phase == BW_PH_POWER;
  if (s->phase == BW_PH_RUN)
    for (int i = 0; i < s->oi; i++) chosen = chosen || s->order[i] == p;
  int cb, cs, cp;
  bw_meters(s, p, q->run_mask, &cb, &cs, &cp, NULL);
  for (int r = r0; r <= BW_ROUNDS; r++) {
    float price = (float)s->price + rise * (float)(r - r0 + (s->phase < BW_PH_POWER ? 1 : 0));
    float pay = earn - (float)b->power * price;
    if (r == r0 && chosen) pay = 10.0f * (float)(cb < cs ? cb : cs) - (float)cp * price;
    v += pay * (float)bw_pay_mult(r) * (r == r0 ? 1.0f : 0.85f); /* (later rounds a little less sure) */
  }
  /* a kept tile is worth part of its price, a tile in hand all of it */
  for (int k = 0; k < BW_KEEP; k++)
    if (q->kept[k] >= 0) v += 0.5f * (float)BW_TILE[(int)q->kept[k]].cost;
  if (s->cur == p && s->to_place >= 0) v += 0.8f * (float)BW_TILE[s->to_place].cost;
  return v;
}
static void evaluate(const void *st, float *score, void *u) {
  (void)u;
  const bw_state *s = st;
  if (s->phase == BW_PH_OVER) {
    int w = bw_winner(s);
    for (int i = 0; i < s->players; i++) score[i] = (i == w ? BK_WIN : BK_LOSS) - (float)s->decisions + (float)s->p[i].cash;
    return;
  }
  for (int i = 0; i < s->players; i++) score[i] = seat_value(s, i);
}

/* ── the quick heuristic ────────────────────────────────────────────── */
static int rounds_weight(const bw_state *s) {
  int w = 0;
  for (int r = s->round; r <= BW_ROUNDS; r++) w += bw_pay_mult(r);
  return w;
}
/* what a tile adds to the seat's best pay, placed in the first bay it fits */
static int tile_gain(const bw_state *s, int p, int tile) {
  bw_state t;
  memcpy(&t, s, sizeof t);
  int before = bw_best_pay(&t, p, s->price + 1);
  for (int b = 0; b < BW_BAYS; b++)
    if (t.p[p].bay[b] < 0 && bay_fits(tile, b)) { t.p[p].bay[b] = (int8_t)tile; break; }
  return bw_best_pay(&t, p, s->price + 1) - before;
}
float bw_move_value(const bw_state *s, bk_move m) {
  int k = bw_mv_kind(m), a = bw_mv_a(m), me = bw_turn(s);
  if (me < 0) return 0;
  const bw_player *q = &s->p[me];
  int b, st, pw, cr;
  bw_meters(s, me, 0xffff, &b, &st, &pw, &cr);
  switch (k) {
  case BW_MV_PICK: {
    int t = s->drawn[a];
    return 0.6f * (float)bw_discount(t) - 0.1f * (float)t + (s->round == 1 ? 0.2f * (float)(BW_ORDER_TILES - t) : 0);
  }
  case BW_MV_BID: return -(float)a - (s->auc_high < 0 ? 0 : 0.5f);
  case BW_MV_PASS: return -0.4f;
  case BW_MV_PLEDGE: return -(float)a;
  case BW_MV_COLUMN: {
    /* the column that fills the seat's weakest meter, at a price it can pay */
    int t = bw_column_top(s, a);
    if (t < 0) return -9;
    float v = 0.15f * (float)tile_gain(s, me, t);
    if (bw_price(s, me, t) > q->cash) v -= 1.0f;
    return v;
  }
  case BW_MV_ENOUGH: return 0.5f;
  case BW_MV_BUY: {
    int t = s->market[a];
    float gain = (float)tile_gain(s, me, t) * (float)rounds_weight(s);
    return 0.1f * (gain - 1.1f * (float)bw_price(s, me, t));
  }
  case BW_MV_SETKEPT: return 3.0f;
  case BW_MV_PLACE: return bay_needs_opening(q, a) ? -2.0f : 1.0f - 0.01f * (float)a;
  case BW_MV_KEEP: return -1.5f;
  case BW_MV_TEAR: {
    int t = q->bay[a];
    const bw_tile_def *d = &BW_TILE[t];
    bool full = true;
    for (int i = 0; i < BW_PAID_BAY; i++) full = full && q->bay[i] >= 0;
    return (full ? -1.0f : -4.0f) - 0.3f * (float)(d->bottle + d->store + d->crew) + (d->flags & BW_TF_START ? 1.0f : 0);
  }
  case BW_MV_DONE: return 0.0f;
  case BW_MV_HIRE: {
    /* temps pay when the works needs more crew than it has */
    int short_by = cr - (bw_total_crew(s, me) - q->temps - 1);
    int want = short_by < 0 ? 0 : short_by > BW_TEMPS ? BW_TEMPS : short_by;
    return a == want ? 1.0f : -0.5f * (float)(a > want ? a - want : want - a);
  }
  case BW_MV_RUN: return 0.05f * (float)q->plan[a].pay + 0.01f * (float)a;
  default: return 0;
  }
}

static float priority(const void *st, bk_move m, void *u) { (void)u; return bw_move_value(st, m); }
static bk_move playout(const void *st, const bk_move *mv, int n, cw_rng *rng, void *u) {
  (void)u;
  if (cw_rng_int(rng, 0, 99) < 12) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    float v = bw_move_value(st, mv[i]) + cw_rng_float(rng) * 0.8f;
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

uint64_t bw_hash(const bw_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

#define BW_GAME(n, mv) { .players = n, .state_size = sizeof(bw_state), .moves = mv, .apply = apply, .turn = turn_cb, .terminal = terminal, \
                         .evaluate = evaluate, .priority = priority, .playout = playout, .outcomes = outcomes }
const bk_game BW_RULES[BW_MAX_P + 1] = { BW_GAME(2, moves_all), BW_GAME(2, moves_all), BW_GAME(2, moves_all), BW_GAME(3, moves_all), BW_GAME(4, moves_all) };
const bk_game BW_CPU_RULES[BW_MAX_P + 1] = { BW_GAME(2, moves_cpu), BW_GAME(2, moves_cpu), BW_GAME(2, moves_cpu), BW_GAME(3, moves_cpu), BW_GAME(4, moves_cpu) };

void bw_move_label(const void *st, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const bw_state *s = st;
  int k = bw_mv_kind(m), a = bw_mv_a(m), c = s->cur;
  switch (k) {
  case BW_MV_PICK: snprintf(buf, cap, "auction order tile %d", s->drawn[a]); break;
  case BW_MV_BID: snprintf(buf, cap, "bid %d crew", a); break;
  case BW_MV_PASS: snprintf(buf, cap, "drop out"); break;
  case BW_MV_PLEDGE: snprintf(buf, cap, "leave %d crew on the last tile", a); break;
  case BW_MV_COLUMN: snprintf(buf, cap, "bring a %s to market", bw_kind_name(a)); break;
  case BW_MV_ENOUGH: snprintf(buf, cap, "add no more"); break;
  case BW_MV_BUY: snprintf(buf, cap, "buy a %s for %d", bw_kind_name(BW_TILE[(int)s->market[a]].kind), bw_price(s, c, s->market[a])); break;
  case BW_MV_PLACE: snprintf(buf, cap, "set it in bay %d", a + 1); break;
  case BW_MV_KEEP: snprintf(buf, cap, "keep it for later"); break;
  case BW_MV_SETKEPT: snprintf(buf, cap, "set a kept %s", bw_kind_name(BW_TILE[(int)s->p[c].kept[a]].kind)); break;
  case BW_MV_TEAR: snprintf(buf, cap, "tear down a %s", bw_kind_name(BW_TILE[(int)s->p[c].bay[a]].kind)); break;
  case BW_MV_DONE: snprintf(buf, cap, "done building"); break;
  case BW_MV_HIRE: snprintf(buf, cap, "hire %d temps", a); break;
  case BW_MV_RUN: snprintf(buf, cap, "run plan %d (pay %d)", a, s->p[c].plan[a].pay); break;
  default: snprintf(buf, cap, "?"); break;
  }
}

void bw_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MCTS, o);
  o->playout_depth = 40;
  o->reward_scale = 12.0f;
}

int bw_best_pay_with(const bw_state *s, int p, int tile, int price) {
  bw_state t;
  memcpy(&t, s, sizeof t);
  for (int b = 0; b < BW_BAYS; b++)
    if (t.p[p].bay[b] < 0 && bay_fits(tile, b)) { t.p[p].bay[b] = (int8_t)tile; break; }
  return bw_best_pay(&t, p, price);
}
int bw_best_pay_without(const bw_state *s, int p, int bay, int price) {
  bw_state t;
  memcpy(&t, s, sizeof t);
  t.p[p].bay[bay] = -1;
  return bw_best_pay(&t, p, price);
}
