/* Atlas March rules (rules.h). */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const char *const AM_DESIGN_NAMES[4] = { "Foot", "Horse", "Cannon", "Wild" };

static int popc(uint64_t v) { return __builtin_popcountll(v); }

/* ── facts ─────────────────────────────────────────────────────────── */
int am_card_design(int card) { return card < AM_NTERR ? AM_TERRS[card].design : AM_WILD; }
int am_hand_count(uint64_t hand) { return popc(hand); }
bool am_adjacent(int a, int b) { return (AM_ADJ[a] >> b) & 1u; }
int am_seat_owner(const am_state *s, int t) { return s->owner[t]; }
int am_regions_of(const am_state *s, int who) {
  int n = 0;
  for (int t = 0; t < AM_NTERR; t++) n += s->owner[t] == who;
  return n;
}
int am_troops_of(const am_state *s, int who) {
  int n = 0;
  for (int t = 0; t < AM_NTERR; t++)
    if (s->owner[t] == who) n += s->troops[t];
  return n;
}
bool am_holds_continent(const am_state *s, int who, int c) {
  const am_cont_def *d = &AM_CONTS[c];
  for (int t = d->first; t < d->first + d->count; t++)
    if (s->owner[t] != who) return false;
  return true;
}
int am_income(const am_state *s, int who) {
  int n = am_regions_of(s, who) / 3;
  if (n < 3) n = 3;
  for (int c = 0; c < AM_NCONT; c++)
    if (am_holds_continent(s, who, c)) n += AM_CONTS[c].bonus;
  return n;
}
int am_set_value(int sets_traded) {
  static const int V[6] = { 4, 6, 8, 10, 12, 15 };
  return sets_traded < 6 ? V[sets_traded] : 15 + 5 * (sets_traded - 5);
}
bool am_is_set(int a, int b, int c) {
  if (a == b || b == c || a == c) return false;
  int d[3] = { am_card_design(a), am_card_design(b), am_card_design(c) }, wild = 0;
  for (int i = 0; i < 3; i++) wild += d[i] == AM_WILD;
  if (wild) return true;
  return (d[0] == d[1] && d[1] == d[2]) || (d[0] != d[1] && d[1] != d[2] && d[0] != d[2]);
}
bool am_hand_has_set(uint64_t hand) {
  int n[4] = { 0 };
  for (int c = 0; c < AM_NCARDS; c++)
    if ((hand >> c) & 1u) n[am_card_design(c)]++;
  int total = n[0] + n[1] + n[2] + n[3];
  if (total < 3) return false;
  if (n[3]) return true;
  return n[0] >= 3 || n[1] >= 3 || n[2] >= 3 || (n[0] && n[1] && n[2]);
}
int am_alive(const am_state *s) {
  int n = 0;
  for (int p = 0; p < s->players; p++) n += !s->out[p];
  return n;
}
uint64_t am_reach(const am_state *s, int from) {
  int who = s->owner[from];
  uint64_t seen = 1ull << from, front = seen;
  while (front) {
    uint64_t next = 0;
    for (int t = 0; t < AM_NTERR; t++)
      if ((front >> t) & 1u) next |= AM_ADJ[t];
    uint64_t mine = 0;
    for (int t = 0; t < AM_NTERR; t++)
      if (((next >> t) & 1u) && s->owner[t] == who) mine |= 1ull << t;
    front = mine & ~seen;
    seen |= mine;
  }
  return seen & ~(1ull << from);
}
int am_capitals_held(const am_state *s, int who) {
  int n = 0;
  for (int p = 0; p < s->players; p++)
    if (p != who && s->capital[p] >= 0 && s->owner[s->capital[p]] == who) n++;
  return n;
}
int am_score(const am_state *s, int who) {
  return s->goal == AM_GOAL_CAPITALS ? am_capitals_held(s, who) * 100 + am_regions_of(s, who) : am_regions_of(s, who);
}
/* the order at the end: the winner, then those still in by score, then those out, the last out first */
int am_standing(const am_state *s, int8_t *out) {
  int n = 0;
  if (s->winner >= 0) out[n++] = (int8_t)s->winner;
  int8_t in[AM_MAX_P];
  int k = 0;
  for (int p = 0; p < s->players; p++)
    if (!s->out[p] && p != s->winner) in[k++] = (int8_t)p;
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0; j--) {
      int a = in[j - 1], b = in[j];
      int sa = am_score(s, a), sb = am_score(s, b);
      if (sb > sa || (sb == sa && am_troops_of(s, b) > am_troops_of(s, a))) in[j - 1] = (int8_t)b, in[j] = (int8_t)a;
    }
  for (int i = 0; i < k; i++) out[n++] = in[i];
  for (int i = s->players - 1; i >= 0; i--)
    if (s->out_order[i] >= 0) out[n++] = s->out_order[i];
  return n;
}

/* ── setup ──────────────────────────────────────────────────────────── */
void am_setup(am_state *s, int players, int goal, int chooser) {
  memset(s, 0, sizeof *s);
  if (players == 2) goal = AM_GOAL_WORLD; /* (capitals is a game for three or more) */
  s->players = players;
  s->goal = goal < 0 ? AM_GOAL_WORLD : goal;
  s->chooser = chooser;
  s->phase = goal < 0 ? AM_PH_MODE : AM_PH_DEAL;
  s->cur = chooser;
  s->winner = -1;
  s->bat_from = s->bat_to = s->occ_from = s->occ_to = -1;
  s->roll_seat = -1;
  s->last_seat = -1;
  for (int t = 0; t < AM_NTERR; t++) s->owner[t] = -1;
  for (int p = 0; p < AM_MAX_P; p++) s->capital[p] = -1, s->out_order[p] = -1;
  s->deck = (1ull << AM_NCARDS) - 1;
}

/* the deal: the regions shuffled into equal shares (two players: three, the third the neutral army's), the first
 * player drawn, then the starting troops (one already on each region) */
static void deal(am_state *s, cw_rng *rng) {
  int order[AM_NTERR];
  for (int i = 0; i < AM_NTERR; i++) order[i] = i;
  for (int i = AM_NTERR - 1; i > 0; i--) {
    int j = cw_rng_int(rng, 0, i);
    int t = order[i]; order[i] = order[j]; order[j] = t;
  }
  int shares = s->players == 2 ? 3 : s->players;
  s->first = cw_rng_int(rng, 0, s->players - 1);
  for (int i = 0; i < AM_NTERR; i++) {
    int k = (s->first + i) % shares; /* the first player is dealt first (with four, the first two get 11) */
    int who = s->players == 2 && k == 2 ? AM_NEUTRAL : k;
    s->owner[order[i]] = (int8_t)who;
    s->troops[order[i]] = 1;
  }
  static const int START[5] = { 0, 0, 40, 35, 30 };
  for (int p = 0; p < s->players; p++) s->setup_left[p] = (int16_t)(START[s->players] - am_regions_of(s, p));
  if (s->players == 2) s->setup_left[AM_NEUTRAL] = (int16_t)(40 - am_regions_of(s, AM_NEUTRAL));
  s->cur = s->first;
  s->setup_step = 0;
  s->phase = AM_PH_SETUP;
}

/* ── turns ──────────────────────────────────────────────────────────── */
static int next_seat(const am_state *s, int p) {
  for (int k = 1; k <= s->players; k++) {
    int q = (p + k) % s->players;
    if (!s->out[q]) return q;
  }
  return p;
}
static void begin_turn(am_state *s) {
  s->took = 0;
  s->forced = 0;
  s->pending = am_income(s, s->cur);
  s->phase = am_hand_has_set(s->hand[s->cur]) ? AM_PH_TRADE : AM_PH_PLACE;
}
static void finish(am_state *s, int winner) {
  s->winner = winner;
  s->phase = AM_PH_OVER;
}
/* the most regions (then troops) wins a war that runs too long */
static void time_up(am_state *s) {
  int best = -1;
  for (int p = 0; p < s->players; p++) {
    if (s->out[p]) continue;
    if (best < 0 || am_score(s, p) > am_score(s, best) || (am_score(s, p) == am_score(s, best) && am_troops_of(s, p) > am_troops_of(s, best))) best = p;
  }
  finish(s, best);
}
static void end_turn(am_state *s) {
  int n = next_seat(s, s->cur);
  s->turns++;
  int P = s->players, dc = (s->cur - s->first + P) % P, dn = (n - s->first + P) % P;
  if (dn <= dc) s->round++; /* the turn came round past the first player's seat */
  s->cur = n;
  s->bat_from = s->bat_to = -1;
  if (s->round >= AM_MAX_ROUNDS) { time_up(s); return; }
  begin_turn(s);
}
static void after_setup(am_state *s) {
  s->round = 0;
  if (s->goal == AM_GOAL_CAPITALS) {
    s->phase = AM_PH_CAPITAL;
    s->cur = s->first;
    return;
  }
  s->cur = s->first;
  begin_turn(s);
}
/* the next to set a starting troop down (two players: two of yours, one neutral, then the other player) */
static void setup_next(am_state *s) {
  if (s->players == 2) {
    for (int guard = 0; guard < 8; guard++) {
      if (s->setup_left[0] + s->setup_left[1] + s->setup_left[AM_NEUTRAL] == 0) { after_setup(s); return; }
      if (++s->setup_step > 2) s->setup_step = 0, s->cur = 1 - s->cur;
      if (s->setup_left[s->setup_step == 2 ? AM_NEUTRAL : s->cur] > 0) return;
    }
    return;
  }
  for (int k = 1; k <= s->players; k++) {
    int q = (s->cur + k) % s->players;
    if (s->setup_left[q] > 0) { s->cur = q; return; }
  }
  after_setup(s);
}
static bool won_by_capitals(const am_state *s, int who) {
  if (s->goal != AM_GOAL_CAPITALS || s->capital[who] < 0 || s->owner[s->capital[who]] != who) return false;
  for (int p = 0; p < s->players; p++)
    if (p != who && (s->capital[p] < 0 || s->owner[s->capital[p]] != who)) return false;
  return true;
}
static void check_win(am_state *s) {
  if (s->phase == AM_PH_OVER) return;
  if (am_alive(s) == 1) {
    for (int p = 0; p < s->players; p++)
      if (!s->out[p]) finish(s, p);
    return;
  }
  if (won_by_capitals(s, s->cur)) finish(s, s->cur);
}
/* a region changes hands: maybe its old owner is out, and their cards go to the taker */
static void taken(am_state *s, int t, int from_owner) {
  s->took++;
  if (from_owner < AM_MAX_P && from_owner >= 0 && am_regions_of(s, from_owner) == 0) {
    s->out[from_owner] = 1;
    for (int i = 0; i < AM_MAX_P; i++)
      if (s->out_order[i] < 0) { s->out_order[i] = (int8_t)from_owner; break; }
    s->hand[s->cur] |= s->hand[from_owner];
    s->hand[from_owner] = 0;
  }
  (void)t;
}
/* after the troops moved in: the end, a forced trade, or more attacks */
static void after_take(am_state *s) {
  check_win(s);
  if (s->phase == AM_PH_OVER) return;
  if (am_hand_count(s->hand[s->cur]) >= 6) {
    s->forced = 1;
    s->pending = 0;
    s->phase = AM_PH_TRADE;
    return;
  }
  s->phase = AM_PH_ATTACK;
}
static void occupy(am_state *s, int n) {
  s->troops[s->occ_from] = (int16_t)(s->troops[s->occ_from] - n);
  s->troops[s->occ_to] = (int16_t)(s->troops[s->occ_to] + n);
  s->last_kind = AM_MV_OCCUPY, s->last_seat = s->cur, s->last_a = s->occ_from, s->last_b = s->occ_to, s->last_n = n;
  s->occ_from = s->occ_to = -1;
  after_take(s);
}
/* the battle after its dice: a region taken, or the attack over, or (rolling till it falls) another roll */
static void battle_after(am_state *s, int dice) {
  int f = s->bat_from, t = s->bat_to;
  if (s->troops[t] == 0) {
    int old = s->owner[t];
    s->owner[t] = (int8_t)s->cur;
    taken(s, t, old);
    s->occ_from = f, s->occ_to = t;
    int mx = s->troops[f] - 1, mn = dice < mx ? dice : mx;
    s->occ_min = mn;
    s->bat_from = s->bat_to = -1;
    if (mn >= mx) occupy(s, mx);
    else s->phase = AM_PH_OCCUPY;
    return;
  }
  if (s->bat_blitz && s->troops[f] >= 2) return; /* roll again */
  s->phase = AM_PH_ATTACK;
}
static int sort3(int8_t *d, int n) {
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && d[j] > d[j - 1]; j--) { int8_t x = d[j]; d[j] = d[j - 1]; d[j - 1] = x; }
  return n;
}
static int att_dice(const am_state *s) {
  int a = s->bat_blitz ? 3 : s->bat_dice;
  if (a > s->troops[s->bat_from] - 1) a = s->troops[s->bat_from] - 1;
  return a < 1 ? 1 : a > 3 ? 3 : a;
}
static int def_dice(const am_state *s) { return s->troops[s->bat_to] >= 2 ? 2 : 1; }
/* one roll with real dice (the match) */
static void roll(am_state *s, cw_rng *rng) {
  int a = att_dice(s), d = def_dice(s);
  memset(s->dice_a, 0, sizeof s->dice_a);
  memset(s->dice_d, 0, sizeof s->dice_d);
  for (int i = 0; i < a; i++) s->dice_a[i] = (int8_t)cw_rng_int(rng, 1, 6);
  for (int i = 0; i < d; i++) s->dice_d[i] = (int8_t)cw_rng_int(rng, 1, 6);
  sort3(s->dice_a, a), sort3(s->dice_d, d);
  int la = 0, ld = 0, pairs = a < d ? a : d;
  for (int i = 0; i < pairs; i++) {
    if (s->dice_a[i] > s->dice_d[i]) ld++;
    else la++;
  }
  s->troops[s->bat_from] = (int16_t)(s->troops[s->bat_from] - la);
  s->troops[s->bat_to] = (int16_t)(s->troops[s->bat_to] - ld);
  s->rolls++, s->lost_a += la, s->lost_d += ld, s->roll_serial++;
  s->roll_seat = (int8_t)s->cur;
  battle_after(s, a);
}

/* ── the odds of one roll, counted over every die face once ────────────── */
/* W[a][d][k]: ways (of 6^(a+d)) that the defender loses k (the attacker loses pairs - k) */
static uint32_t W[4][3][3];
static bool w_ready;
static void odds_init(void) {
  if (w_ready) return;
  memset(W, 0, sizeof W);
  for (int a = 1; a <= 3; a++)
    for (int d = 1; d <= 2; d++) {
      int n = a + d, total = 1;
      for (int i = 0; i < n; i++) total *= 6;
      for (int code = 0; code < total; code++) {
        int8_t da[3] = { 0 }, dd[2] = { 0 };
        int c = code;
        for (int i = 0; i < a; i++) da[i] = (int8_t)(c % 6 + 1), c /= 6;
        for (int i = 0; i < d; i++) dd[i] = (int8_t)(c % 6 + 1), c /= 6;
        sort3(da, a), sort3(dd, d);
        int ld = 0, pairs = a < d ? a : d;
        for (int i = 0; i < pairs; i++) ld += da[i] > dd[i];
        W[a][d][ld]++;
      }
    }
  w_ready = true;
}
/* the end of rolling till it falls from (A attacking troops on the region, D defending): probability of each end */
#define BLITZ_MAX 600
static int blitz_ends(int A, int D, bk_move *out, uint32_t *wt, int cap) {
  odds_init();
  static double P[BLITZ_MAX + 1][BLITZ_MAX + 1];
  if (A > BLITZ_MAX) A = BLITZ_MAX;
  if (D > BLITZ_MAX) D = BLITZ_MAX;
  for (int a = 0; a <= A; a++)
    for (int d = 0; d <= D; d++) P[a][d] = 0;
  P[A][D] = 1;
  /* states go down in a + d: walk from the top */
  for (int sum = A + D; sum >= 2; sum--)
    for (int a = A; a >= 2; a--) {
      int d = sum - a;
      if (d < 1 || d > D || P[a][d] == 0) continue;
      int na = a - 1 < 3 ? a - 1 : 3, nd = d < 2 ? d : 2, pairs = na < nd ? na : nd;
      double total = 0;
      for (int k = 0; k <= pairs; k++) total += W[na][nd][k];
      for (int k = 0; k <= pairs; k++) {
        if (!W[na][nd][k]) continue;
        int ra = a - (pairs - k), rd = d - k;
        P[ra][rd] += P[a][d] * (double)W[na][nd][k] / total;
      }
      P[a][d] = (a >= 2 && d >= 1) ? P[a][d] : P[a][d];
    }
  int n = 0;
  /* the ends: the defender gone (a >= 1, d = 0), or one attacker left (a = 1, d >= 1) */
  for (int a = 1; a <= A && n < cap; a++) {
    double p = P[a][0];
    uint32_t w = (uint32_t)llround(p * 16777216.0);
    if (w) out[n] = bk_move_pack(AM_OC_BLITZ, a & 0xff, a >> 8, 0, 0, 0, 0, 0), wt[n++] = w;
  }
  for (int d = 1; d <= D && n < cap; d++) {
    double p = P[1][d];
    uint32_t w = (uint32_t)llround(p * 16777216.0);
    if (w) out[n] = bk_move_pack(AM_OC_BLITZ, 1, 0, d & 0xff, d >> 8, 0, 0, 0), wt[n++] = w;
  }
  return n;
}

/* ── the moves ──────────────────────────────────────────────────────── */
static bool can_attack_from(const am_state *s, int t) {
  if (s->owner[t] != s->cur || s->troops[t] < 2) return false;
  for (int u = 0; u < AM_NTERR; u++)
    if (am_adjacent(t, u) && s->owner[u] != s->cur) return true;
  return false;
}
static bool trade_ok(const am_state *s, int a, int b, int c, int bonus) {
  uint64_t h = s->hand[s->cur];
  if (a < 0 || b < 0 || c < 0 || a >= AM_NCARDS || b >= AM_NCARDS || c >= AM_NCARDS) return false;
  if (!((h >> a) & 1u) || !((h >> b) & 1u) || !((h >> c) & 1u) || !(a < b && b < c) || !am_is_set(a, b, c)) return false;
  /* the bonus: a held region on one of the cards, or none when no card shows one */
  int held = 0;
  int cs[3] = { a, b, c };
  for (int i = 0; i < 3; i++) held += cs[i] < AM_NTERR && s->owner[cs[i]] == s->cur;
  if (bonus == 0) return held == 0;
  int r = bonus - 1;
  return (r == a || r == b || r == c) && r < AM_NTERR && s->owner[r] == s->cur;
}
bool am_legal(const am_state *s, bk_move m) {
  if (s->phase == AM_PH_OVER || am_turn(s) < 0) return false;
  int k = am_mv_kind(m), a = am_mv_a(m), b = am_mv_b(m);
  switch (s->phase) {
  case AM_PH_MODE: return k == AM_MV_MODE && (a == AM_GOAL_WORLD || a == AM_GOAL_CAPITALS) && m == am_mv(k, a, 0, 0, 0);
  case AM_PH_SETUP: {
    if (k != AM_MV_SETUP || a >= AM_NTERR || m != am_mv(k, a, 0, 0, 0)) return false;
    int who = s->players == 2 && s->setup_step == 2 ? AM_NEUTRAL : s->cur;
    return s->owner[a] == who;
  }
  case AM_PH_CAPITAL: return k == AM_MV_CAPITAL && a < AM_NTERR && s->owner[a] == s->cur && m == am_mv(k, a, 0, 0, 0);
  case AM_PH_TRADE:
    if (k == AM_MV_KEEP) return m == am_mv(k, 0, 0, 0, 0) && (s->forced ? am_hand_count(s->hand[s->cur]) <= 4 : am_hand_count(s->hand[s->cur]) < 5);
    return k == AM_MV_TRADE && m == am_mv(k, a, b, am_mv_c(m), am_mv_d(m)) && trade_ok(s, a, b, am_mv_c(m), am_mv_d(m)) &&
           !(s->forced && am_hand_count(s->hand[s->cur]) <= 4);
  case AM_PH_PLACE: {
    int n = am_mv_place_n(m);
    return k == AM_MV_PLACE && a < AM_NTERR && s->owner[a] == s->cur && n >= 1 && n <= s->pending && m == am_mv_place(a, n);
  }
  case AM_PH_ATTACK:
    if (k == AM_MV_STOP) return m == am_mv(k, 0, 0, 0, 0);
    if (k != AM_MV_ATTACK && k != AM_MV_BLITZ) return false;
    if (a >= AM_NTERR || b >= AM_NTERR || s->owner[a] != s->cur || s->owner[b] == s->cur || !am_adjacent(a, b) || s->troops[a] < 2) return false;
    if (k == AM_MV_BLITZ) return m == am_mv(k, a, b, 0, 0);
    return m == am_mv(k, a, b, am_mv_c(m), 0) && am_mv_c(m) >= 1 && am_mv_c(m) <= 3 && am_mv_c(m) <= s->troops[a] - 1;
  case AM_PH_OCCUPY: {
    int n = am_mv_occupy_n(m);
    return k == AM_MV_OCCUPY && m == am_mv_occupy(n) && n >= s->occ_min && n <= s->troops[s->occ_from] - 1;
  }
  case AM_PH_FORTIFY: {
    if (k == AM_MV_END) return m == am_mv(k, 0, 0, 0, 0);
    int n = am_mv_count(m);
    return k == AM_MV_FORTIFY && a < AM_NTERR && b < AM_NTERR && a != b && s->owner[a] == s->cur && s->troops[a] >= 2 && n >= 1 &&
           n <= s->troops[a] - 1 && ((am_reach(s, a) >> b) & 1u) && m == am_mv_cnt(AM_MV_FORTIFY, a, b, n);
  }
  default: return false;
  }
}

/* a region is on the front when a rival's (or the neutral army's) region is next to it */
static bool front(const am_state *s, int t) {
  for (int u = 0; u < AM_NTERR; u++)
    if (am_adjacent(t, u) && s->owner[u] != s->owner[t]) return true;
  return false;
}
static int push(bk_move *out, int n, int cap, bk_move m) {
  if (n >= cap) return n;
  for (int i = 0; i < n; i++)
    if (out[i] == m) return n;
  out[n] = m;
  return n + 1;
}
int am_moves(const am_state *s, bk_move *out, int cap) {
  int n = 0;
  switch (s->phase) {
  case AM_PH_MODE:
    n = push(out, n, cap, am_mv(AM_MV_MODE, AM_GOAL_WORLD, 0, 0, 0));
    n = push(out, n, cap, am_mv(AM_MV_MODE, AM_GOAL_CAPITALS, 0, 0, 0));
    break;
  case AM_PH_SETUP: {
    int who = s->players == 2 && s->setup_step == 2 ? AM_NEUTRAL : s->cur;
    for (int t = 0; t < AM_NTERR; t++)
      if (s->owner[t] == who) n = push(out, n, cap, am_mv(AM_MV_SETUP, t, 0, 0, 0));
    break;
  }
  case AM_PH_CAPITAL:
    for (int t = 0; t < AM_NTERR; t++)
      if (s->owner[t] == s->cur) n = push(out, n, cap, am_mv(AM_MV_CAPITAL, t, 0, 0, 0));
    break;
  case AM_PH_TRADE: {
    /* (the table shows the twelve lowest cards of a hand: sets are listed from those; any five hold a set) */
    uint64_t h = 0, all = s->hand[s->cur];
    for (int k = 0, shown = 0; k < AM_NCARDS && shown < 12; k++)
      if ((all >> k) & 1u) h |= 1ull << k, shown++;
    bool may_trade = !(s->forced && am_hand_count(all) <= 4);
    for (int a = 0; may_trade && a < AM_NCARDS; a++)
      if ((h >> a) & 1u)
        for (int b = a + 1; b < AM_NCARDS; b++)
          if ((h >> b) & 1u)
            for (int c = b + 1; c < AM_NCARDS; c++)
              if (((h >> c) & 1u) && am_is_set(a, b, c)) {
                int cs[3] = { a, b, c }, any = 0;
                for (int i = 0; i < 3; i++)
                  if (cs[i] < AM_NTERR && s->owner[cs[i]] == s->cur) n = push(out, n, cap, am_mv(AM_MV_TRADE, a, b, c, cs[i] + 1)), any = 1;
                if (!any) n = push(out, n, cap, am_mv(AM_MV_TRADE, a, b, c, 0));
              }
    if (am_legal(s, am_mv(AM_MV_KEEP, 0, 0, 0, 0))) n = push(out, n, cap, am_mv(AM_MV_KEEP, 0, 0, 0, 0));
    break;
  }
  case AM_PH_PLACE: {
    bool any_front = false;
    for (int t = 0; t < AM_NTERR; t++) any_front |= s->owner[t] == s->cur && front(s, t);
    for (int t = 0; t < AM_NTERR; t++) {
      if (s->owner[t] != s->cur || (any_front && !front(s, t))) continue;
      n = push(out, n, cap, am_mv_place(t, s->pending));
      if (s->pending >= 4) n = push(out, n, cap, am_mv_place(t, (s->pending + 1) / 2));
      if (s->pending >= 2) n = push(out, n, cap, am_mv_place(t, 1));
    }
    break;
  }
  case AM_PH_ATTACK:
    for (int f = 0; f < AM_NTERR; f++) {
      if (!can_attack_from(s, f)) continue;
      for (int t = 0; t < AM_NTERR; t++) {
        if (!am_adjacent(f, t) || s->owner[t] == s->cur) continue;
        int dice = s->troops[f] - 1 < 3 ? s->troops[f] - 1 : 3;
        n = push(out, n, cap, am_mv(AM_MV_ATTACK, f, t, dice, 0));
        if (s->troops[f] >= 3) n = push(out, n, cap, am_mv(AM_MV_BLITZ, f, t, 0, 0));
      }
    }
    n = push(out, n, cap, am_mv(AM_MV_STOP, 0, 0, 0, 0));
    break;
  case AM_PH_OCCUPY: {
    int mx = s->troops[s->occ_from] - 1, mn = s->occ_min;
    n = push(out, n, cap, am_mv_occupy(mx));
    n = push(out, n, cap, am_mv_occupy(mn));
    if (mx - mn >= 2) n = push(out, n, cap, am_mv_occupy((mx + mn) / 2));
    break;
  }
  case AM_PH_FORTIFY:
    for (int f = 0; f < AM_NTERR; f++) {
      if (s->owner[f] != s->cur || s->troops[f] < 2) continue;
      uint64_t r = am_reach(s, f);
      bool ff = front(s, f);
      for (int t = 0; t < AM_NTERR; t++) {
        if (!((r >> t) & 1u)) continue;
        bool ft = front(s, t);
        if (!ft && ff) continue; /* (into the back country from the front: never listed; legal all the same) */
        n = push(out, n, cap, am_mv_cnt(AM_MV_FORTIFY, f, t, s->troops[f] - 1));
        if (ff && s->troops[f] >= 5) n = push(out, n, cap, am_mv_cnt(AM_MV_FORTIFY, f, t, (s->troops[f] - 1) / 2));
      }
    }
    n = push(out, n, cap, am_mv(AM_MV_END, 0, 0, 0, 0));
    break;
  default: break;
  }
  return n;
}

int am_turn(const am_state *s) {
  switch (s->phase) {
  case AM_PH_OVER: return -1;
  case AM_PH_DEAL:
  case AM_PH_BATTLE:
  case AM_PH_DRAW: return BK_CHANCE;
  default: return s->cur;
  }
}

static void draw_card(am_state *s, int card) {
  s->deck &= ~(1ull << card);
  s->hand[s->cur] |= 1ull << card;
  s->last_kind = AM_EV_CARD, s->last_seat = s->cur, s->last_a = card;
  s->phase = AM_PH_FORTIFY;
}
static void to_fortify(am_state *s) {
  if (s->took > 0) {
    if (!s->deck && s->used) s->deck = s->used, s->used = 0;
    if (s->deck) { s->phase = AM_PH_DRAW; return; }
  }
  s->phase = AM_PH_FORTIFY;
}

void am_apply(am_state *s, bk_move m) {
  int k = am_mv_kind(m), a = am_mv_a(m), b = am_mv_b(m);
  if (am_turn(s) == BK_CHANCE) {
    if (s->phase == AM_PH_DRAW) { draw_card(s, a); return; }
    if (s->phase == AM_PH_BATTLE && k == AM_OC_ROLL) {
      int dice = att_dice(s);
      s->troops[s->bat_from] = (int16_t)(s->troops[s->bat_from] - a);
      s->troops[s->bat_to] = (int16_t)(s->troops[s->bat_to] - b);
      s->rolls++, s->lost_a += a, s->lost_d += b, s->roll_serial++;
      s->roll_seat = (int8_t)s->cur;
      memset(s->dice_a, 0, sizeof s->dice_a), memset(s->dice_d, 0, sizeof s->dice_d);
      battle_after(s, dice);
      return;
    }
    if (s->phase == AM_PH_BATTLE && k == AM_OC_BLITZ) {
      int ra = a | b << 8, rd = am_mv_c(m) | am_mv_d(m) << 8;
      s->lost_a += s->troops[s->bat_from] - ra, s->lost_d += s->troops[s->bat_to] - rd;
      s->troops[s->bat_from] = (int16_t)ra, s->troops[s->bat_to] = (int16_t)rd;
      s->rolls++, s->roll_serial++;
      s->roll_seat = (int8_t)s->cur;
      memset(s->dice_a, 0, sizeof s->dice_a), memset(s->dice_d, 0, sizeof s->dice_d);
      s->bat_blitz = 0; /* (the end is reached: no roll after) */
      battle_after(s, ra - 1 < 3 ? (ra - 1 > 0 ? ra - 1 : 1) : 3);
      return;
    }
    return;
  }
  s->decisions++;
  s->last_kind = k, s->last_seat = s->cur, s->last_a = a, s->last_b = b, s->last_n = 0;
  switch (k) {
  case AM_MV_MODE:
    s->goal = a;
    s->phase = AM_PH_DEAL;
    break;
  case AM_MV_SETUP: {
    int who = s->owner[a];
    s->troops[a]++;
    s->setup_left[who]--;
    s->last_n = who;
    setup_next(s);
    break;
  }
  case AM_MV_CAPITAL:
    s->capital[s->cur] = (int8_t)a;
    {
      int nx = (s->cur + 1) % s->players;
      if (nx == s->first) { s->cur = s->first; begin_turn(s); }
      else s->cur = nx;
    }
    break;
  case AM_MV_TRADE: {
    int c = am_mv_c(m), bonus = am_mv_d(m);
    s->hand[s->cur] &= ~((1ull << a) | (1ull << b) | (1ull << c));
    s->used |= (1ull << a) | (1ull << b) | (1ull << c);
    int v = am_set_value(s->sets_traded++);
    s->pending += v;
    if (bonus) s->troops[bonus - 1] = (int16_t)(s->troops[bonus - 1] + 2);
    s->last_n = v, s->last_b = bonus;
    if (s->forced) {
      if (am_hand_count(s->hand[s->cur]) <= 4) s->phase = AM_PH_PLACE;
    } else if (!am_hand_has_set(s->hand[s->cur])) s->phase = AM_PH_PLACE;
    break;
  }
  case AM_MV_KEEP:
    s->phase = s->forced && s->pending == 0 ? AM_PH_ATTACK : AM_PH_PLACE;
    break;
  case AM_MV_PLACE: {
    int n = am_mv_place_n(m);
    s->troops[a] = (int16_t)(s->troops[a] + n);
    s->pending -= n;
    s->last_n = n;
    if (s->pending == 0) {
      s->phase = AM_PH_ATTACK;
      s->forced = 0;
    }
    break;
  }
  case AM_MV_ATTACK:
  case AM_MV_BLITZ:
    if (s->bat_from != a || s->bat_to != b) s->rolls = s->lost_a = s->lost_d = 0;
    s->bat_from = a, s->bat_to = b;
    s->bat_dice = k == AM_MV_ATTACK ? am_mv_c(m) : 0;
    s->bat_blitz = k == AM_MV_BLITZ;
    s->last_n = s->bat_dice;
    s->phase = AM_PH_BATTLE;
    break;
  case AM_MV_STOP:
    s->bat_from = s->bat_to = -1;
    to_fortify(s);
    break;
  case AM_MV_OCCUPY: occupy(s, am_mv_occupy_n(m)); break;
  case AM_MV_FORTIFY: {
    int n = am_mv_count(m);
    s->troops[a] = (int16_t)(s->troops[a] - n);
    s->troops[b] = (int16_t)(s->troops[b] + n);
    s->last_n = n;
    end_turn(s);
    break;
  }
  case AM_MV_END: end_turn(s); break;
  default: break;
  }
}

/* ── the bk_game ────────────────────────────────────────────────────── */
static int g_moves(const void *st, bk_move *out, int cap, void *user) {
  (void)user;
  return am_moves(st, out, cap);
}
static void g_apply(void *st, bk_move m, void *user) {
  (void)user;
  am_apply(st, m);
}
static int g_turn(const void *st, void *user) {
  (void)user;
  return am_turn(st);
}
static bool g_terminal(const void *st, void *user) {
  (void)user;
  return ((const am_state *)st)->phase == AM_PH_OVER;
}
static void g_chance(void *st, cw_rng *rng, void *user) {
  (void)user;
  am_state *s = st;
  if (s->phase == AM_PH_DEAL) deal(s, rng);
  else if (s->phase == AM_PH_BATTLE) roll(s, rng);
  else if (s->phase == AM_PH_DRAW) {
    int pick = cw_rng_int(rng, 0, popc(s->deck) - 1);
    for (int c = 0; c < AM_NCARDS; c++)
      if ((s->deck >> c) & 1u && pick-- == 0) { draw_card(s, c); break; }
  }
}
static int g_outcomes(const void *st, bk_move *out, uint32_t *wt, int cap, void *user) {
  (void)user;
  const am_state *s = st;
  int n = 0;
  if (s->phase == AM_PH_DRAW) {
    for (int c = 0; c < AM_NCARDS && n < cap; c++)
      if ((s->deck >> c) & 1u) out[n] = bk_move_pack(AM_OC_CARD, c, 0, 0, 0, 0, 0, 0), wt[n++] = 1;
    return n;
  }
  if (s->phase == AM_PH_BATTLE) {
    if (s->bat_blitz) return blitz_ends(s->troops[s->bat_from], s->troops[s->bat_to], out, wt, cap);
    odds_init();
    int a = att_dice(s), d = def_dice(s), pairs = a < d ? a : d;
    for (int k = 0; k <= pairs && n < cap; k++)
      if (W[a][d][k]) out[n] = bk_move_pack(AM_OC_ROLL, pairs - k, k, 0, 0, 0, 0, 0), wt[n++] = W[a][d][k];
    return n;
  }
  return 0;
}
static void g_evaluate(const void *st, float score[BK_MAX_SEATS], void *user) { am_evaluate(st, score, (int)(intptr_t)user); }
static float g_priority(const void *st, bk_move m, void *user) {
  (void)user;
  return am_move_value(st, m);
}

#define RULES_FOR(n)                                                                                                     \
  { .players = n, .state_size = sizeof(am_state), .moves = g_moves, .apply = g_apply, .turn = g_turn, .terminal = g_terminal, \
    .evaluate = g_evaluate, .chance = g_chance, .outcomes = g_outcomes, .priority = g_priority, .user = (void *)(intptr_t)2 }
const bk_game AM_RULES[AM_MAX_P + 1] = { { 0 }, { 0 }, RULES_FOR(2), RULES_FOR(3), RULES_FOR(4) };

uint64_t am_hash(const am_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

/* ── the CPU's view of a position ───────────────────────────────────── */
/* For each player: troops coming in (territory and continents, weighted most), troops and regions held, how near
 * each continent is to being held whole (more when few rival troops stand in it), how well the front is held
 * (Hard: the troops a region has against the rival troops next to it, worse on a continent held whole; every level
 * but Easy keeps its capital over the stack next door plus that rival's turn of troops, and in a capital game minds
 * only its capital), cards and the sets they make (a card owed for a region taken this turn too). Each player's score is
 * its own value less half the best rival's and half the rivals' mean. */
static float player_value(const am_state *s, int p, int level) {
  if (s->out[p]) return -500.0f;
  float v = 0;
  int regions = 0, troops = 0;
  for (int t = 0; t < AM_NTERR; t++)
    if (s->owner[t] == p) regions++, troops += s->troops[t];
  float inc = (float)(regions / 3 < 3 ? 3 : regions / 3);
  float whole = 0;
  for (int c = 0; c < AM_NCONT; c++)
    if (am_holds_continent(s, p, c)) whole += (float)AM_CONTS[c].bonus;
  /* troops owed count as troops: the next turn's income for everyone, or what is left to set down this turn (so the
   * value is the same before and after a turn starts, a set is traded or a troop lands) */
  float owed = p == s->cur && (s->phase == AM_PH_TRADE || s->phase == AM_PH_PLACE) ? (float)s->pending : inc + whole;
  v += 0.35f * ((float)troops + owed) + 1.6f * (float)regions;
  for (int c = 0; c < AM_NCONT; c++) {
    const am_cont_def *d = &AM_CONTS[c];
    int mine = 0, rival = 0;
    for (int t = d->first; t < d->first + d->count; t++) {
      if (s->owner[t] == p) mine++;
      else rival += s->troops[t];
    }
    if (mine == d->count) inc += (float)d->bonus;
    else if (level >= 1) {
      float f = (float)mine / (float)d->count;
      v += (float)d->bonus * f * f * 2.2f / (1.0f + 0.08f * (float)rival);
    }
  }
  v += 3.0f * inc;
  if (level >= 1) {
    /* the front: each region against the strongest rival stack next to it, a bounded worry (a region facing a huge
     * stack is lost either way, it is worth no more than a region) */
    for (int t = 0; t < AM_NTERR; t++) {
      if (s->owner[t] != p || (s->phase == AM_PH_OCCUPY && t == s->occ_to)) continue;
      bool cap = s->goal == AM_GOAL_CAPITALS && s->capital[p] == t;
      if ((level < 2 || s->goal == AM_GOAL_CAPITALS) && !cap) continue; /* (Normal, and any level racing for capitals, minds its capital only) */
      if (cap) { /* the capital: its loss ends a capital game, so it is kept well over the biggest stack next door plus all
                  * the troops that rival could set down there on its turn */
        int worst = 0;
        for (int u = 0; u < AM_NTERR; u++) {
          int o = s->owner[u];
          if (!am_adjacent(t, u) || o == p || o < 0 || o >= AM_MAX_P) continue;
          int threat = s->troops[u] - 1 + am_income(s, o);
          if (threat > worst) worst = threat;
        }
        float g2 = (float)(worst - s->troops[t]) + 3;
        v -= 2.5f * (g2 < 0 ? 0 : g2 > 16 ? 16 : g2);
        continue;
      }
      int press = 0;
      for (int u = 0; u < AM_NTERR; u++)
        if (am_adjacent(t, u) && s->owner[u] != p && s->owner[u] != AM_NEUTRAL && s->owner[u] >= 0 && s->troops[u] - 1 > press) press = s->troops[u] - 1;
      if (!press) continue;
      float w = (am_holds_continent(s, p, AM_TERRS[t].cont) ? 1.0f : 0.4f);
      float gap = (float)(press - s->troops[t]);
      if (gap > 0) v -= w * (gap * 0.3f < 3.0f ? gap * 0.3f : 3.0f);
      else v += w * 0.1f * (-gap < 5.0f ? -gap : 5.0f);
    }
    /* where the next attack can come from (the player to move, setting troops down): the best odds against a weak
     * rival region next door, more for one in a continent being taken */
    if (level >= 2 && s->goal == AM_GOAL_WORLD && p == s->cur && (s->phase == AM_PH_PLACE || s->phase == AM_PH_TRADE)) {
      float best = 0;
      for (int t = 0; t < AM_NTERR; t++) {
        if (s->owner[t] != p) continue;
        for (int u = 0; u < AM_NTERR; u++) {
          if (!am_adjacent(t, u) || s->owner[u] == p) continue;
          float edge = (float)(s->troops[t] - 1 - s->troops[u]);
          if (edge > 8) edge = 8;
          int c = AM_TERRS[u].cont, mine = 0;
          for (int k = AM_CONTS[c].first; k < AM_CONTS[c].first + AM_CONTS[c].count; k++) mine += s->owner[k] == p;
          float worth = 1.0f + (float)AM_CONTS[c].bonus * (float)(mine + 1) / (float)AM_CONTS[c].count;
          if (edge * worth > best) best = edge * worth;
        }
      }
      v += 0.3f * best;
    }
  }
  /* a card is worth about a third of the next set; one is owed for a region taken this turn */
  float card = (float)am_set_value(s->sets_traded) / 3.0f;
  if (card < 1.5f) card = 1.5f;
  int cards = am_hand_count(s->hand[p]);
  if (p == s->cur && s->took > 0 && (s->phase == AM_PH_ATTACK || s->phase == AM_PH_OCCUPY || s->phase == AM_PH_BATTLE || s->forced)) cards++;
  v += card * (float)cards;
  if (am_hand_has_set(s->hand[p])) v += 0.3f * (float)am_set_value(s->sets_traded);
  /* a player down to a few regions is near the end (and their cards near another's hand) */
  if (regions < 8) v -= 0.7f * (float)((8 - regions) * (8 - regions)) * (1.0f + 0.15f * (float)cards);
  if (s->goal == AM_GOAL_CAPITALS && level >= 1 && s->capital[p] < 0) {
    /* a capital to come: one strong stack to name (setting the starting troops down) */
    int most = 0;
    for (int t = 0; t < AM_NTERR; t++)
      if (s->owner[t] == p && s->troops[t] > most) most = s->troops[t];
    v += 0.6f * (float)most;
  }
  if (s->goal == AM_GOAL_CAPITALS) {
    v += 30.0f * (float)am_capitals_held(s, p);
    if (s->capital[p] >= 0 && s->owner[s->capital[p]] != p) v -= 25.0f;
  }
  return v;
}
void am_evaluate(const am_state *s, float score[BK_MAX_SEATS], int level) {
  for (int p = 0; p < BK_MAX_SEATS; p++) score[p] = 0;
  if (s->phase == AM_PH_OVER) {
    for (int p = 0; p < s->players; p++) score[p] = p == s->winner ? BK_WIN - (float)s->decisions : BK_LOSS + (float)s->decisions;
    return;
  }
  float v[AM_MAX_P];
  for (int p = 0; p < s->players; p++) v[p] = player_value(s, p, level);
  for (int p = 0; p < s->players; p++) {
    float best = -1e9f, sum = 0;
    int n = 0;
    for (int q = 0; q < s->players; q++)
      if (q != p && !s->out[q]) sum += v[q], n++, best = v[q] > best ? v[q] : best;
    score[p] = n ? v[p] - (0.25f * best + 0.75f * sum / (float)n) : v[p];
  }
}

/* a quick rating for the table's suggestion and move ordering */
float am_move_value(const am_state *s, bk_move m) {
  int k = am_mv_kind(m), a = am_mv_a(m), b = am_mv_b(m);
  switch (k) {
  case AM_MV_SETUP:
  case AM_MV_PLACE: {
    int threat = 0;
    for (int u = 0; u < AM_NTERR; u++)
      if (am_adjacent(a, u) && s->owner[u] != s->owner[a]) threat += s->troops[u];
    return (float)threat - (float)s->troops[a] * 0.5f + (k == AM_MV_PLACE ? 0.01f * (float)am_mv_place_n(m) : 0);
  }
  case AM_MV_CAPITAL: return (float)s->troops[a] - 0.5f * (float)front(s, a);
  case AM_MV_TRADE: return 10.0f + (am_mv_d(m) ? 2.0f : 0);
  case AM_MV_KEEP: return 0;
  case AM_MV_ATTACK:
  case AM_MV_BLITZ: return (float)(s->troops[a] - s->troops[b]) + (k == AM_MV_ATTACK ? 0.5f : 0);
  case AM_MV_STOP: return 0.2f;
  case AM_MV_OCCUPY: return (float)am_mv_occupy_n(m) * 0.01f;
  case AM_MV_FORTIFY: return (float)am_mv_count(m) * (front(s, b) ? 1.0f : 0.2f);
  case AM_MV_END: return 0.1f;
  case AM_MV_MODE: return a == AM_GOAL_WORLD ? 1.0f : 0.5f;
  default: return 0;
  }
}

void am_cpu_options(int level, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->kind = CW_SEARCH_MINIMAX;
  o->tt_entries = 4096;
  if (level <= 0) o->max_depth = 1, o->mistake = 0.3f, o->mistake_spread = 4, o->max_nodes = 20000;
  else if (level == 1) o->max_depth = 1, o->mistake = 0.06f, o->mistake_spread = 2, o->max_nodes = 60000;
  else o->max_depth = 2, o->mistake = 0, o->max_nodes = 120000; /* (two of its own decisions ahead: an attack and what follows) */
}

void am_move_label(const void *state, bk_move m, char *buf, size_t cap, void *user) {
  (void)state, (void)user;
  int k = am_mv_kind(m), a = am_mv_a(m), b = am_mv_b(m);
  switch (k) {
  case AM_MV_MODE: snprintf(buf, cap, "goal %s", a ? "capitals" : "world"); break;
  case AM_MV_SETUP: snprintf(buf, cap, "setup %s", AM_TERRS[a].name); break;
  case AM_MV_CAPITAL: snprintf(buf, cap, "capital %s", AM_TERRS[a].name); break;
  case AM_MV_TRADE: snprintf(buf, cap, "trade %d %d %d bonus %d", a, b, am_mv_c(m), am_mv_d(m) - 1); break;
  case AM_MV_KEEP: snprintf(buf, cap, "keep cards"); break;
  case AM_MV_PLACE: snprintf(buf, cap, "place %d on %s", am_mv_place_n(m), AM_TERRS[a].name); break;
  case AM_MV_ATTACK: snprintf(buf, cap, "attack %s -> %s with %d", AM_TERRS[a].name, AM_TERRS[b].name, am_mv_c(m)); break;
  case AM_MV_BLITZ: snprintf(buf, cap, "blitz %s -> %s", AM_TERRS[a].name, AM_TERRS[b].name); break;
  case AM_MV_STOP: snprintf(buf, cap, "stop attacking"); break;
  case AM_MV_OCCUPY: snprintf(buf, cap, "move in %d", am_mv_occupy_n(m)); break;
  case AM_MV_FORTIFY: snprintf(buf, cap, "fortify %s -> %s %d", AM_TERRS[a].name, AM_TERRS[b].name, am_mv_count(m)); break;
  case AM_MV_END: snprintf(buf, cap, "end turn"); break;
  default: snprintf(buf, cap, "move %llx", (unsigned long long)m); break;
  }
}

void am_rules_for(int players, int level, bk_game *out) {
  *out = AM_RULES[players];
  out->user = (void *)(intptr_t)level;
}
