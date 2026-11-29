/* Northlight Fair rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <string.h>

#include "boardkit/bk_pieces.h"

#define NF_PASSED 0xff /* bid[]: asked and passed (or could not beat the best bid) */

static const uint8_t BAG0[NF_KINDS] = {
  [NF_AMBER] = 5, [NF_BANNER] = 25, [NF_FIELD] = 25, [NF_RAIN] = 12,
  [NF_CRAFT0] = 5, [NF_CRAFT0 + 1] = 5, [NF_CRAFT0 + 2] = 5, [NF_CRAFT0 + 3] = 5, [NF_CRAFT0 + 4] = 5,
  [NF_LAND0] = 5, [NF_LAND0 + 1] = 5, [NF_LAND0 + 2] = 5, [NF_LAND0 + 3] = 5,
  [NF_LAND0 + 4] = 5, [NF_LAND0 + 5] = 5, [NF_LAND0 + 6] = 5, [NF_LAND0 + 7] = 5,
  [NF_LIGHT] = 16, [NF_FEUD] = 2, [NF_FROST] = 2, [NF_RAID] = 4, [NF_STORM] = 2,
};

/* the seal stones each seat starts with, by player count (the middle starts with 1) */
static const uint8_t STONES2[2][NF_TOKENS] = { { 9, 6, 5, 2 }, { 8, 7, 4, 3 } };
static const uint8_t STONES3[3][NF_TOKENS] = { { 13, 10, 7, 4 }, { 12, 9, 6, 3 }, { 11, 8, 5, 2 } };
static const uint8_t STONES4[4][NF_TOKENS] = { { 13, 9, 5, 0 }, { 12, 8, 4, 0 }, { 11, 7, 3, 0 }, { 10, 6, 2, 0 } };

static const char *const NAMES[NF_KINDS] = {
  "Amber", "Banner", "Field", "Rain", "Weaving", "Smithing", "Pottery", "Carving", "Brewing",
  "Hall", "Standing stone", "Bridge", "Tower", "Mill", "Pier", "Cairn", "Beacon",
  "Northern light", "Feud", "Frost", "Raid", "Storm",
};
const char *nf_kind_name(int kind) { return kind >= 0 && kind < NF_KINDS ? NAMES[kind] : "?"; }

int nf_bag_total(const nf_state *s) { return bk_bag_total(s->bag, NF_KINDS); }

int nf_up_count(const nf_state *s, int seat) {
  int n = 0;
  for (int i = 0; i < s->ntok; i++) n += !s->used[seat][i];
  return n;
}
int nf_stone_total(const nf_state *s, int seat) {
  int n = 0;
  for (int i = 0; i < s->ntok; i++) n += s->tok[seat][i];
  return n;
}
static int best_up(const nf_state *s, int seat) {
  int b = 0;
  for (int i = 0; i < s->ntok; i++)
    if (!s->used[seat][i] && s->tok[seat][i] > b) b = s->tok[seat][i];
  return b;
}

void nf_setup(nf_state *s, int players) {
  if (players < 2 || players > NF_MAX_SEATS) CW_FATAL("northlightfair: %d players (2 to 4)", players);
  memset(s, 0, sizeof *s);
  s->players = players;
  memcpy(s->bag, BAG0, sizeof s->bag);
  s->ntok = players == 4 ? 3 : 4;
  for (int p = 0; p < players; p++) {
    const uint8_t *row = players == 2 ? STONES2[p] : players == 3 ? STONES3[p] : STONES4[p];
    memcpy(s->tok[p], row, NF_TOKENS);
    s->score[p] = NF_START_SCORE;
  }
  s->centre = 1;
  s->high_seat = -1;
  s->last_winner = s->last_drawn = s->last_seat = -1;
  s->turn = 0; /* the highest stone opens every season: seat 0 holds it at the start */
  s->phase = NF_ACT;
}

/* ── scoring ── */

static int craft_kinds(const uint8_t *h) {
  int d = 0;
  for (int i = 0; i < NF_CRAFTS; i++) d += h[NF_CRAFT0 + i] > 0;
  return d;
}
static int land_points(const uint8_t *h) {
  int d = 0, pts = 0;
  for (int i = 0; i < NF_LANDS; i++) {
    int c = h[NF_LAND0 + i];
    d += c > 0;
    pts += c >= 5 ? 15 : c == 4 ? 10 : c == 3 ? 5 : 0;
  }
  pts += d == 8 ? 15 : d == 7 ? 10 : d;
  return pts;
}

/* most +hi, fewest +lo, over v[0..n-1]; nothing when all are equal */
static void majority(const int *v, int n, int hi, int lo, int out[NF_MAX_SEATS]) {
  int mx = v[0], mn = v[0];
  for (int i = 1; i < n; i++) mx = v[i] > mx ? v[i] : mx, mn = v[i] < mn ? v[i] : mn;
  for (int i = 0; i < n; i++) out[i] = mx == mn ? 0 : v[i] == mx ? hi : v[i] == mn ? lo : 0;
}

void nf_season_lines(const nf_state *s, bool final_season, int out[NF_MAX_SEATS][NF_SC_LINES]) {
  memset(out, 0, sizeof(int) * NF_MAX_SEATS * NF_SC_LINES);
  int P = s->players, v[NF_MAX_SEATS], m[NF_MAX_SEATS];
  for (int p = 0; p < P; p++) v[p] = s->have[p][NF_BANNER];
  majority(v, P, 5, -2, m);
  for (int p = 0; p < P; p++) {
    const uint8_t *h = s->have[p];
    out[p][NF_SC_AMBER] = 3 * h[NF_AMBER];
    out[p][NF_SC_BANNER] = m[p];
    out[p][NF_SC_FIELD] = h[NF_RAIN] ? h[NF_FIELD] + h[NF_RAIN] : 0;
    int d = craft_kinds(h);
    out[p][NF_SC_CRAFT] = d == 0 ? -5 : d == 3 ? 5 : d == 4 ? 10 : d == 5 ? 15 : 0;
    if (final_season) out[p][NF_SC_LAND] = land_points(h);
  }
  if (final_season) {
    for (int p = 0; p < P; p++) v[p] = nf_stone_total(s, p);
    majority(v, P, 5, -5, m);
    for (int p = 0; p < P; p++) out[p][NF_SC_STONES] = m[p];
  }
}

int nf_projected(const nf_state *s, int seat) {
  int l[NF_MAX_SEATS][NF_SC_LINES];
  nf_season_lines(s, true, l);
  int t = s->score[seat];
  for (int i = 0; i < NF_SC_LINES; i++) t += l[seat][i];
  return t;
}

/* ── hazards ── */

static int lose_most(uint8_t *h, int first, int n, int count) {
  int lost = 0;
  for (int k = 0; k < count; k++) {
    int best = -1;
    for (int i = 0; i < n; i++)
      if (h[first + i] && (best < 0 || h[first + i] > h[first + best])) best = i;
    if (best < 0) return lost;
    h[first + best]--;
    lost++;
  }
  return lost;
}

/* the lot on the row goes to seat w: goods first, then each hazard strikes */
static int take_lot(uint8_t *h, const uint8_t *track, int n) {
  int lost = 0;
  for (int i = 0; i < n; i++)
    if (!nf_is_hazard(track[i]) && track[i] != NF_LIGHT) h[track[i]]++;
  for (int i = 0; i < n; i++) {
    if (nf_is_hazard(track[i])) lost++; /* the hazard tile itself */
    switch (track[i]) {
    case NF_FEUD: {
      int k = h[NF_BANNER] < 2 ? h[NF_BANNER] : 2;
      h[NF_BANNER] -= k, lost += k;
      break;
    }
    case NF_FROST:
      for (int k = 0; k < 2; k++) {
        if (h[NF_RAIN]) h[NF_RAIN]--, lost++;
        else if (h[NF_FIELD]) h[NF_FIELD]--, lost++;
      }
      break;
    case NF_RAID: lost += lose_most(h, NF_CRAFT0, NF_CRAFTS, 2); break;
    case NF_STORM: lost += lose_most(h, NF_LAND0, NF_LANDS, 2); break;
    default: break;
    }
  }
  return lost;
}

void nf_lot_worth(const nf_state *s, int out[NF_MAX_SEATS]) {
  for (int p = 0; p < NF_MAX_SEATS; p++) out[p] = 0;
  if (s->track_n == 0) return;
  for (int p = 0; p < s->players; p++) {
    nf_state t;
    memcpy(&t, s, sizeof t);
    take_lot(t.have[p], t.track, t.track_n);
    out[p] = nf_projected(&t, p) - nf_projected(s, p);
  }
}

/* ── flow ── */

static int next_up_seat(const nf_state *s, int from) {
  for (int k = 1; k <= s->players; k++) {
    int q = (from + k) % s->players;
    if (nf_up_count(s, q)) return q;
  }
  return -1;
}

static void end_season(nf_state *s, int ev);

/* the seat to act after `from`; ends the season when nobody can act */
static void hand_on(nf_state *s, int from) {
  s->phase = NF_ACT;
  int q = next_up_seat(s, from);
  if (q < 0) { end_season(s, NF_EV_SEASON_STONES); return; }
  s->turn = q;
  if (s->track_n == 0 && nf_bag_total(s) == 0) end_season(s, NF_EV_SEASON_BAG);
}

static void end_season(nf_state *s, int ev) {
  bool final_season = s->season == NF_SEASONS - 1;
  int l[NF_MAX_SEATS][NF_SC_LINES];
  nf_season_lines(s, final_season, l);
  for (int p = 0; p < s->players; p++) {
    for (int i = 0; i < NF_SC_LINES; i++) s->score[p] += l[p][i], s->last_season_gain[p][i] = l[p][i];
    uint8_t *h = s->have[p];
    s->spent += h[NF_AMBER] + h[NF_RAIN];
    h[NF_AMBER] = h[NF_RAIN] = 0;
    for (int i = 0; i < NF_CRAFTS; i++) s->spent += h[NF_CRAFT0 + i], h[NF_CRAFT0 + i] = 0;
    memset(s->used[p], 0, NF_TOKENS);
  }
  s->last_event = ev;
  s->spent += s->track_n;
  s->track_n = 0;
  memset(s->track, 0, sizeof s->track);
  s->lights = 0;
  s->high = 0, s->high_seat = -1, s->ask = 0, s->forced = 0;
  memset(s->bid, 0, sizeof s->bid);
  if (final_season) { s->phase = NF_OVER; return; }
  s->season++;
  /* the seat holding the highest stone opens the new season */
  int best = -1, bv = -1;
  for (int p = 0; p < s->players; p++)
    if (best_up(s, p) > bv) bv = best_up(s, p), best = p;
  s->turn = best;
  s->phase = NF_ACT;
  if (nf_bag_total(s) == 0) end_season(s, NF_EV_SEASON_BAG);
}

static void resolve_sale(nf_state *s) {
  int w = s->high_seat;
  if (w >= 0) {
    s->spent += take_lot(s->have[w], s->track, s->track_n);
    for (int i = 0; i < s->ntok; i++)
      if (!s->used[w][i] && s->tok[w][i] == s->high) {
        s->tok[w][i] = s->centre;
        s->used[w][i] = 1;
        break;
      }
    s->centre = (uint8_t)s->high;
    s->track_n = 0;
    memset(s->track, 0, sizeof s->track);
    s->last_event = NF_EV_SOLD;
    s->sales++;
  } else if (s->track_n == NF_TRACK) {
    s->spent += s->track_n;
    s->track_n = 0;
    memset(s->track, 0, sizeof s->track);
    s->last_event = NF_EV_DISCARDED;
  } else s->last_event = NF_EV_UNSOLD;
  s->last_winner = w;
  int caller = s->caller;
  s->high = 0, s->high_seat = -1, s->ask = 0, s->forced = 0;
  memset(s->bid, 0, sizeof s->bid);
  hand_on(s, caller);
}

static bool can_bid(const nf_state *s, int seat) { return best_up(s, seat) > s->high; }

/* the next seat asked in this sale, or the sale resolves */
static void next_bidder(nf_state *s) {
  while (s->ask < s->players) {
    int q = (s->caller + 1 + s->ask) % s->players;
    if (can_bid(s, q)) { s->bidder = q; s->phase = NF_BID; return; }
    s->bid[q] = NF_PASSED;
    s->ask++;
  }
  resolve_sale(s);
}

static void start_sale(nf_state *s, int caller, int forced) {
  s->caller = caller;
  s->forced = forced;
  s->high = 0, s->high_seat = -1, s->ask = 0;
  memset(s->bid, 0, sizeof s->bid);
  next_bidder(s);
}

/* ── the bk_game ── */

int nf_turn(const nf_state *s) {
  if (s->phase == NF_DRAW) return BK_CHANCE;
  if (s->phase == NF_BID) return s->bidder;
  return s->turn;
}
bool nf_terminal(const nf_state *s) { return s->phase == NF_OVER; }

int nf_moves(const nf_state *s, bk_move *out, int cap) {
  int n = 0;
  if (cap < NF_TOKENS + 2) CW_FATAL("northlightfair: a move list of %d", cap);
  if (s->phase == NF_ACT) {
    if (s->track_n < NF_TRACK && nf_bag_total(s) > 0) out[n++] = NF_MV_DRAW;
    if (s->track_n > 0) out[n++] = NF_MV_CALL;
  } else if (s->phase == NF_BID) {
    int b = s->bidder;
    for (int i = 0; i < s->ntok; i++)
      if (!s->used[b][i] && s->tok[b][i] > s->high) out[n++] = NF_MV_BID(i);
    bool must = b == s->caller && !s->forced && s->high == 0;
    if (!must) out[n++] = NF_MV_PASS;
  }
  return n;
}

void nf_apply(nf_state *s, bk_move m) {
  switch (s->phase) {
  case NF_ACT:
    s->moves++;
    s->last_seat = s->turn;
    if (m == NF_MV_DRAW) s->phase = NF_DRAW;
    else if (m == NF_MV_CALL) start_sale(s, s->turn, 0);
    else CW_FATAL("northlightfair: move %llu to act", (unsigned long long)m);
    break;
  case NF_DRAW: {
    int k = (int)(m - NF_MV_GOOD(0));
    if (k < 0 || k >= NF_KINDS || !s->bag[k]) CW_FATAL("northlightfair: drew good %d (none in the bag)", k);
    s->bag[k]--;
    s->last_drawn = k;
    if (k == NF_LIGHT) {
      s->lights++, s->lights_total++;
      if (s->lights >= NF_LIGHTS) end_season(s, NF_EV_SEASON_LIGHTS);
      else start_sale(s, s->turn, 1);
    } else {
      s->track[s->track_n++] = (uint8_t)k;
      hand_on(s, s->turn);
    }
    break;
  }
  case NF_BID: {
    s->moves++;
    int b = s->bidder;
    s->last_seat = b;
    if (m == NF_MV_PASS) s->bid[b] = NF_PASSED;
    else if (nf_mv_is_bid(m)) {
      int slot = (int)(m - NF_MV_BID(0));
      s->bid[b] = s->tok[b][slot];
      s->high = s->tok[b][slot];
      s->high_seat = b;
    } else CW_FATAL("northlightfair: move %llu to bid", (unsigned long long)m);
    s->ask++;
    next_bidder(s);
    break;
  }
  default: CW_FATAL("northlightfair: a move in phase %d", s->phase);
  }
}

int nf_winners(const nf_state *s) {
  if (s->phase != NF_OVER) return 0;
  int best = s->score[0];
  for (int p = 1; p < s->players; p++) best = s->score[p] > best ? s->score[p] : best;
  int mask = 0;
  for (int p = 0; p < s->players; p++)
    if (s->score[p] == best) mask |= 1 << p;
  return mask;
}

static int g_turn(const void *st, void *u) { (void)u; return nf_turn(st); }
static bool g_terminal(const void *st, void *u) { (void)u; return nf_terminal(st); }
static int g_moves(const void *st, bk_move *out, int cap, void *u) { (void)u; return nf_moves(st, out, cap); }
static void g_apply(void *st, bk_move m, void *u) { (void)u; nf_apply(st, m); }

static bk_move good_code(int k) { return NF_MV_GOOD(k); }
static int g_outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u;
  const nf_state *s = st;
  if (s->phase != NF_DRAW) return 0;
  return bk_bag_outcomes(s->bag, NF_KINDS, out, w, cap, good_code);
}

static void g_evaluate(const void *st, float *score, void *u) {
  (void)u;
  const nf_state *s = st;
  if (s->phase == NF_OVER) {
    int w = nf_winners(s);
    float band = BK_WIN - (float)s->moves;
    for (int p = 0; p < s->players; p++) score[p] = (w >> p) & 1 ? band : -band;
    return;
  }
  /* the points if the game ended now, plus a little for each face-up stone (a lot still to win) */
  for (int p = 0; p < s->players; p++) score[p] = (float)nf_projected(s, p) + 1.5f * (float)nf_up_count(s, p);
}

#define NF_GAME(P) { .players = P, .state_size = sizeof(nf_state), .moves = g_moves, .apply = g_apply, .turn = g_turn, \
                     .terminal = g_terminal, .evaluate = g_evaluate, .outcomes = g_outcomes }
const bk_game NF_RULES2 = NF_GAME(2), NF_RULES3 = NF_GAME(3), NF_RULES4 = NF_GAME(4);
const bk_game *nf_rules(int players) { return players == 2 ? &NF_RULES2 : players == 3 ? &NF_RULES3 : &NF_RULES4; }
