/* Northlight Fair rules, headless: stones are conserved (every stone stays in a seat's hand or the middle), goods
 * are conserved (bag + row + held + spent), legality (a bid must beat the best, a ringer nobody answered must bid),
 * hazards, the season's scoring lines on hand-built tables, random full games at 2, 3 and 4 seats that end after the
 * third season with a legal winner, and the same seed playing the same game. Each part has a control that must fail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(cond, ...) do { CHECK(cond, __VA_ARGS__); if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } } while (0)

/* the multiset of stone numbers (seats and the middle) as a count per number */
static void stone_counts(const nf_state *s, int out[16]) {
  memset(out, 0, sizeof(int) * 16);
  for (int p = 0; p < s->players; p++)
    for (int i = 0; i < s->ntok; i++) out[s->tok[p][i]]++;
  out[s->centre]++;
}
static bool stones_same(const int *a, const int *b) { return !memcmp(a, b, sizeof(int) * 16); }

/* goods outside the bag: on the row and held (spent goods leave the count; checked per step) */
static int goods_out(const nf_state *s) {
  int n = s->track_n;
  for (int p = 0; p < s->players; p++)
    for (int k = 0; k < NF_KINDS; k++) n += s->have[p][k];
  return n;
}

static bk_move random_move(const nf_state *s, uint32_t *r) {
  bk_move mv[BK_MAX_MOVES];
  int n = nf_moves(s, mv, BK_MAX_MOVES);
  *r = *r * 1664525u + 1013904223u;
  return mv[(*r >> 8) % (uint32_t)n];
}

typedef struct { int winners, moves, seasons, sales; uint64_t hash; bool stones_ok, goods_ok, legal_ok; } run;

static run random_game(int players, uint64_t seed) {
  const bk_game *g = nf_rules(players);
  nf_state s;
  nf_setup(&s, players);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  uint32_t r = (uint32_t)seed * 2654435761u + 7;
  int c0[16], c[16];
  stone_counts(&s, c0);
  run out = { 0, 0, 0, 0, 0, true, true, true };
  int bag0 = nf_bag_total(&s), season = 0;
  for (int steps = 0; !nf_terminal(&s); steps++) {
    if (steps > 20000) { CHECK(0, "%dp seed %llu: the game never ended", players, (unsigned long long)seed); break; }
    if (nf_turn(&s) == BK_CHANCE) bk_settle(g, &s, &rng, NULL);
    else {
      bk_move m = random_move(&s, &r);
      if (!bk_is_legal(g, &s, m)) out.legal_ok = false;
      nf_apply(&s, m);
    }
    stone_counts(&s, c);
    if (!stones_same(c0, c)) out.stones_ok = false;
    /* every good is in the bag, on the row, held, spent, or a light drawn */
    if (nf_bag_total(&s) + goods_out(&s) + s.spent + s.lights_total != bag0) out.goods_ok = false;
    if (s.season != season) season = s.season, out.seasons++;
  }
  out.seasons += nf_terminal(&s);
  out.winners = nf_winners(&s);
  out.moves = s.moves;
  out.sales = s.sales;
  out.hash = bk_hash(g, &s);
  return out;
}

static void hand_built(void) {
  nf_state s;
  nf_setup(&s, 3);
  /* seat 0: 2 amber, 4 banners, 3 fields 1 rain, crafts of three kinds; seat 1: 1 banner, no crafts; seat 2: 4 banners, all five crafts */
  s.have[0][NF_AMBER] = 2, s.have[0][NF_BANNER] = 4, s.have[0][NF_FIELD] = 3, s.have[0][NF_RAIN] = 1;
  s.have[0][NF_CRAFT0] = 2, s.have[0][NF_CRAFT0 + 2] = 1, s.have[0][NF_CRAFT0 + 4] = 1;
  s.have[1][NF_BANNER] = 1, s.have[1][NF_FIELD] = 5; /* fields without rain score nothing */
  s.have[2][NF_BANNER] = 4;
  for (int i = 0; i < NF_CRAFTS; i++) s.have[2][NF_CRAFT0 + i] = 1;
  /* landmarks: seat 0 three of one kind and two more kinds; seat 2 all eight once */
  s.have[0][NF_LAND0] = 3, s.have[0][NF_LAND0 + 1] = 1, s.have[0][NF_LAND0 + 5] = 1;
  for (int i = 0; i < NF_LANDS; i++) s.have[2][NF_LAND0 + i] = 1;
  int l[NF_MAX_SEATS][NF_SC_LINES];
  nf_season_lines(&s, false, l);
  CHECK(l[0][NF_SC_AMBER] == 6 && l[1][NF_SC_AMBER] == 0, "amber 3 each (%d, %d)", l[0][NF_SC_AMBER], l[1][NF_SC_AMBER]);
  CHECK(l[0][NF_SC_BANNER] == 5 && l[2][NF_SC_BANNER] == 5 && l[1][NF_SC_BANNER] == -2, "banners: the two most +5 each, the fewest -2 (%d %d %d)",
        l[0][NF_SC_BANNER], l[1][NF_SC_BANNER], l[2][NF_SC_BANNER]);
  CHECK(l[0][NF_SC_FIELD] == 4 && l[1][NF_SC_FIELD] == 0, "fields and rain: 4 with rain, nothing without (%d, %d)", l[0][NF_SC_FIELD], l[1][NF_SC_FIELD]);
  CHECK(l[0][NF_SC_CRAFT] == 5 && l[1][NF_SC_CRAFT] == -5 && l[2][NF_SC_CRAFT] == 15, "crafts: three kinds +5, none -5, five +15 (%d %d %d)",
        l[0][NF_SC_CRAFT], l[1][NF_SC_CRAFT], l[2][NF_SC_CRAFT]);
  CHECK(l[0][NF_SC_LAND] == 0, "landmarks score only in the last season (%d)", l[0][NF_SC_LAND]);
  nf_season_lines(&s, true, l);
  CHECK(l[0][NF_SC_LAND] == 3 + 5 && l[2][NF_SC_LAND] == 15 && l[1][NF_SC_LAND] == 0, "landmarks: three kinds and a triple 8, all eight 15 (%d %d %d)",
        l[0][NF_SC_LAND], l[2][NF_SC_LAND], l[1][NF_SC_LAND]);
  /* stones: 3 players, seat 0 holds 13+10+7+4 = 34, seat 2 11+8+5+2 = 26 */
  CHECK(l[0][NF_SC_STONES] == 5 && l[2][NF_SC_STONES] == -5 && l[1][NF_SC_STONES] == 0, "stones: the highest total +5, the lowest -5 (%d %d %d)",
        l[0][NF_SC_STONES], l[1][NF_SC_STONES], l[2][NF_SC_STONES]);
  /* control: a table where every seat holds the same banners gets no banner points (a rule that gave them would be caught) */
  nf_state e = s;
  for (int p = 0; p < 3; p++) e.have[p][NF_BANNER] = 2;
  nf_season_lines(&e, false, l);
  CONTROL(l[0][NF_SC_BANNER] == 0 && l[1][NF_SC_BANNER] == 0, "banners all equal: a majority line that paid anyone");
}

static void legality(void) {
  nf_state s;
  nf_setup(&s, 2);
  const bk_game *g = nf_rules(2);
  CHECK(!bk_is_legal(g, &s, NF_MV_CALL), "an empty row cannot be put up for sale");
  CHECK(bk_is_legal(g, &s, NF_MV_DRAW), "drawing is open at the start");
  /* a good on the row, then seat 1 rings */
  s.phase = NF_DRAW;
  nf_apply(&s, NF_MV_GOOD(NF_AMBER));
  CHECK(s.track_n == 1 && s.turn == 1 && s.phase == NF_ACT, "a drawn good goes on the row and the turn passes (row %d turn %d)", s.track_n, s.turn);
  nf_apply(&s, NF_MV_CALL);
  CHECK(s.phase == NF_BID && s.bidder == 0, "a sale asks the seat on the ringer's left first (bidder %d)", s.bidder);
  /* seat 0 bids its 5 (slot 2) */
  CHECK(bk_is_legal(g, &s, NF_MV_BID(2)), "a bid of 5 over nothing is open");
  nf_apply(&s, NF_MV_BID(2));
  CHECK(s.high == 5 && s.bidder == 1, "the best bid is 5, the ringer bids last (high %d bidder %d)", s.high, s.bidder);
  /* seat 1 holds 8 7 4 3: 4 and 3 cannot beat 5 */
  CONTROL(!bk_is_legal(g, &s, NF_MV_BID(2)), "a bid of 4 under the best bid of 5");
  CHECK(bk_is_legal(g, &s, NF_MV_BID(0)) && bk_is_legal(g, &s, NF_MV_PASS), "8 beats 5 and a ringer answered may pass");
  nf_apply(&s, NF_MV_PASS);
  CHECK(s.have[0][NF_AMBER] == 1 && s.centre == 5 && s.tok[0][2] == 1 && s.used[0][2] == 1 && s.phase == NF_ACT && s.turn == 0,
        "seat 0 won the amber, its 5 went to the middle and it took the 1 face down; seat 0 acts next (have %d centre %d tok %d used %d turn %d)",
        s.have[0][NF_AMBER], s.centre, s.tok[0][2], s.used[0][2], s.turn);
  /* a ringer nobody answered must bid */
  s.phase = NF_DRAW;
  nf_apply(&s, NF_MV_GOOD(NF_FIELD));
  nf_apply(&s, NF_MV_CALL); /* seat 1 rings */
  nf_apply(&s, NF_MV_PASS); /* seat 0 passes */
  CHECK(s.bidder == 1, "the ringer is asked last");
  CONTROL(!bk_is_legal(g, &s, NF_MV_PASS), "a ringer nobody answered passing");
  /* a light: the drawer may pass, and nobody bidding leaves the row */
  nf_apply(&s, NF_MV_BID(3)); /* seat 1's 3 */
  s.phase = NF_DRAW;
  int turn = s.turn;
  nf_apply(&s, NF_MV_GOOD(NF_RAIN));
  s.phase = NF_DRAW;
  nf_apply(&s, NF_MV_GOOD(NF_LIGHT));
  CHECK(s.phase == NF_BID && s.forced && s.caller == (turn + 1) % 2 && s.lights == 1, "a light starts a sale called by its drawer (caller %d forced %d)", s.caller, s.forced);
  while (s.phase == NF_BID) nf_apply(&s, NF_MV_PASS);
  CHECK(s.track_n == 1 && s.last_event == NF_EV_UNSOLD, "nobody bid: the row stays (row %d event %d)", s.track_n, s.last_event);
  /* hazards strike the winner */
  nf_state h;
  nf_setup(&h, 2);
  h.have[0][NF_BANNER] = 3, h.have[0][NF_CRAFT0] = 2, h.have[0][NF_CRAFT0 + 1] = 1, h.have[0][NF_RAIN] = 1, h.have[0][NF_FIELD] = 4;
  h.track[0] = NF_FEUD, h.track[1] = NF_RAID, h.track[2] = NF_FROST, h.track[3] = NF_CRAFT0 + 3, h.track_n = 4;
  h.turn = 1;
  nf_apply(&h, NF_MV_CALL);
  nf_apply(&h, NF_MV_BID(0)); /* seat 0's 9: seat 1 cannot beat it, so the sale ends */
  CHECK(h.phase == NF_ACT, "a ringer who cannot beat the best bid is not asked (phase %d)", h.phase);
  const uint8_t *hv = h.have[0];
  CHECK(hv[NF_BANNER] == 1 && hv[NF_CRAFT0] == 0 && hv[NF_CRAFT0 + 1] == 1 && hv[NF_CRAFT0 + 3] == 1 && hv[NF_RAIN] == 0 && hv[NF_FIELD] == 3,
        "feud -2 banners, raid -2 crafts from the kinds held most, frost takes rain then a field (banners %d crafts %d %d %d rain %d fields %d)",
        hv[NF_BANNER], hv[NF_CRAFT0], hv[NF_CRAFT0 + 1], hv[NF_CRAFT0 + 3], hv[NF_RAIN], hv[NF_FIELD]);
  /* the lot's worth: a lot with a feud is worth less to a banner holder than to a seat with no banners */
  nf_state w;
  nf_setup(&w, 2);
  w.have[0][NF_BANNER] = 2, w.have[1][NF_BANNER] = 1;
  w.track[0] = NF_FEUD, w.track[1] = NF_AMBER, w.track_n = 2;
  int worth[NF_MAX_SEATS];
  nf_lot_worth(&w, worth);
  CHECK(worth[0] == 3 - 7 && worth[1] == 3, "a lot of amber and a feud: -4 to the banner leader (it loses the lead), +3 to the other (%d, %d)", worth[0], worth[1]);
  CONTROL(worth[0] != worth[1], "a lot worth the same to both seats");
}

static void fourth_light(void) {
  nf_state s;
  nf_setup(&s, 4);
  s.lights = 3;
  s.have[0][NF_AMBER] = 1;
  s.used[1][0] = 1;
  s.track[0] = NF_BANNER, s.track_n = 1;
  s.phase = NF_DRAW;
  nf_apply(&s, NF_MV_GOOD(NF_LIGHT));
  CHECK(s.season == 1 && s.lights == 0 && s.track_n == 0 && s.score[0] == NF_START_SCORE + 3 - 5 && s.have[0][NF_AMBER] == 0 && s.used[1][0] == 0 &&
          s.last_event == NF_EV_SEASON_LIGHTS,
        "the fourth light ends the season: scored (seat 0 %d), amber spent, the row cleared, stones face up again", s.score[0]);
  /* every stone spent ends the season too */
  nf_state t;
  nf_setup(&t, 2);
  for (int i = 0; i < 4; i++) t.used[1][i] = 1;
  for (int i = 0; i < 3; i++) t.used[0][i] = 1;
  t.track[0] = NF_AMBER, t.track_n = 1;
  nf_apply(&t, NF_MV_CALL); /* seat 0 rings with its last stone */
  CHECK(t.phase == NF_BID && t.bidder == 0, "only the ringer can bid (bidder %d)", t.bidder);
  nf_apply(&t, NF_MV_BID(3));
  CHECK(t.season == 1 && t.last_event == NF_EV_SEASON_STONES, "the last stone spent ends the season (season %d event %d)", t.season, t.last_event);
}

int main(void) {
  hand_built();
  legality();
  fourth_light();
  for (int players = 2; players <= 4; players++) {
    int ok = 0;
    for (int i = 0; i < 200; i++) {
      run r = random_game(players, 77 + (uint64_t)i * 31 + (uint64_t)players);
      bool good = r.winners && r.winners < (1 << players) && r.seasons == 3 && r.stones_ok && r.goods_ok && r.legal_ok;
      if (!good)
        CHECK(0, "%dp game %d: winners %d seasons %d stones %d goods %d legal %d", players, i, r.winners, r.seasons, r.stones_ok, r.goods_ok, r.legal_ok);
      ok += good;
      if (i == 0) printf("%dp random game: %d moves, %d sales, winners %d\n", players, r.moves, r.sales, r.winners);
    }
    printf("%dp: %d of 200 random games end after three seasons with a legal winner, stones and goods conserved\n", players, ok);
    run a = random_game(players, 5), b = random_game(players, 5), c = random_game(players, 6);
    CHECK(a.hash == b.hash, "%dp: the same seed plays the same game", players);
    CONTROL(a.hash != c.hash, "%dp: another seed playing the very same game", players);
  }
  /* control for the conservation check: a stone swapped for a different number is seen */
  nf_state s;
  nf_setup(&s, 3);
  int c0[16], c1[16];
  stone_counts(&s, c0);
  s.tok[1][0] = 1;
  stone_counts(&s, c1);
  CONTROL(!stones_same(c0, c1), "a stone that changed its number");
  if (fails) { printf("%d failed\n", fails); return 1; }
  printf("northlightfair rules: all passed\n");
  return 0;
}
