/* Ochre Row rules tests: headless, seeded. Each check names what it proves; the controls (a broken case that must be
 * refused or must come out different) print "CONTROL ... caught". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(cond, ...) do { CHECK(cond, __VA_ARGS__); if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } } while (0)

static bk_game G[5];

/* every card and commission in exactly one place, the rows packed and marked, coins kept, chests within ten between turns */
static bool invariants(const or_state *st, char *why, size_t cap) {
  int inrow = 0;
  bool gap = false;
  for (int i = 0; i < OR_ROW; i++) {
    if (st->row[i] == OR_NONE) { gap = true; continue; }
    if (gap) { snprintf(why, cap, "trade row not packed"); return false; }
    if (st->where[st->row[i]] != OR_AT_ROW) { snprintf(why, cap, "row card %d not marked", st->row[i]); return false; }
    inrow++;
  }
  for (int i = 0; i < OR_ROW; i++)
    if (st->row[i] == OR_NONE && (st->row_goods[i][0] | st->row_goods[i][1] | st->row_goods[i][2] | st->row_goods[i][3])) {
      snprintf(why, cap, "cubes on an empty slot");
      return false;
    }
  int marked = 0, indeck = 0;
  for (int c = 0; c < OR_CARDS; c++) {
    if (st->where[c] == OR_AT_ROW) marked++;
    if (st->where[c] == OR_AT_DECK) indeck++;
    if ((st->where[c] == OR_AT_HAND || st->where[c] == OR_AT_PLAYED) && st->owner[c] >= st->players) { snprintf(why, cap, "card %d held by no seat", c); return false; }
  }
  if (marked != inrow || indeck != st->tdeck_n) { snprintf(why, cap, "trade card places row %d/%d deck %d/%d", marked, inrow, indeck, st->tdeck_n); return false; }
  int crow = 0, cmarked = 0, claimed = 0, cdeck = 0;
  gap = false;
  for (int i = 0; i < OR_CROW; i++) {
    if (st->crow[i] == OR_NONE) { gap = true; continue; }
    if (gap) { snprintf(why, cap, "commission row not packed"); return false; }
    crow++;
  }
  for (int k = 0; k < OR_COMMS; k++) {
    if (st->cwhere[k] == OR_COMM_ROW) cmarked++;
    if (st->cwhere[k] == OR_COMM_CLAIMED) claimed++;
    if (st->cwhere[k] == OR_COMM_DECK) cdeck++;
  }
  int nc = 0, gold = st->gold, silver = st->silver, pts[BK_MAX_SEATS] = {0};
  for (int p = 0; p < st->players; p++) nc += st->s[p].ncomm, gold += st->s[p].gold, silver += st->s[p].silver;
  for (int k = 0; k < OR_COMMS; k++)
    if (st->cwhere[k] == OR_COMM_CLAIMED) pts[st->cowner[k]] += or_comm_of(k)->points;
  if (crow != cmarked || claimed != nc || cdeck != st->cdeck_n) { snprintf(why, cap, "commission places"); return false; }
  for (int p = 0; p < st->players; p++)
    if (pts[p] != st->s[p].comm_points) { snprintf(why, cap, "seat %d commission points %d != %d", p, st->s[p].comm_points, pts[p]); return false; }
  if (gold != 2 * st->players || silver != 2 * st->players) { snprintf(why, cap, "coins %d gold %d silver", gold, silver); return false; }
  if (st->phase == OR_PH_ACT)
    for (int p = 0; p < st->players; p++)
      if (or_chest(&st->s[p]) > OR_CHEST) { snprintf(why, cap, "seat %d holds %d cubes between turns", p, or_chest(&st->s[p])); return false; }
  return true;
}

/* a settled table for tests: dealt, seat 0 to act */
static void dealt(or_state *st, int players, uint64_t seed) {
  or_new(st, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  bk_settle(&G[players], st, &r, NULL);
}
static bk_move find(const or_state *st, int kind, int a) {
  bk_move mv[BK_MAX_MOVES];
  int n = or_moves(st, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (or_kind_of(mv[i]) == kind && (a < 0 || bk_move_field(mv[i], 1) == a)) return mv[i];
  return BK_MOVE_NONE;
}
static void give(or_state *st, int seat, int c, int where) { st->where[c] = (uint8_t)where, st->owner[c] = (uint8_t)seat, st->seq[c] = st->next_seq++; }
/* the deck card whose definition swaps `in` for `out`, or of a kind (in NULL) */
static int deck_card(int kind, const char *in, const char *out) {
  for (int c = OR_STARTERS; c < OR_CARDS; c++) {
    const or_trade *t = or_trade_of(c);
    if (t->kind != kind) continue;
    if (!in && !out) return c;
    char a[8] = "", b[8] = "";
    for (int g = 0; g < OR_GOODS; g++) {
      snprintf(a + strlen(a), 8 - strlen(a), "%d", t->in[g]);
      snprintf(b + strlen(b), 8 - strlen(b), "%d", t->out[g]);
    }
    if ((!in || !strcmp(a, in)) && (!out || !strcmp(b, out))) return c;
  }
  fprintf(stderr, "no deck card %d %s %s\n", kind, in ? in : "-", out ? out : "-");
  exit(2);
}

static void test_setup(void) {
  for (int n = 2; n <= 4; n++) {
    or_state st;
    dealt(&st, n, 7);
    char why[128] = "";
    CHECK(invariants(&st, why, sizeof why), "setup %d: %s", n, why);
    CHECK(st.phase == OR_PH_ACT && st.seat == 0 && !st.setup, "setup %d: seat 0 to act", n);
    CHECK(st.row[OR_ROW - 1] != OR_NONE && st.crow[OR_CROW - 1] != OR_NONE, "setup %d: both rows full", n);
    CHECK(st.gold == 2 * n && st.silver == 2 * n, "setup %d: two gold and two silver a trader", n);
    CHECK(st.goal == (n == 4 ? 5 : 6), "setup %d: the goal", n);
    int hand = 0;
    for (int c = 0; c < OR_CARDS; c++) hand += st.where[c] == OR_AT_HAND;
    CHECK(hand == 2 * n, "setup %d: two starting cards each (%d)", n, hand);
    CHECK(st.s[0].goods[0] == 3 && st.s[1].goods[0] == 4 && (n < 4 || (st.s[3].goods[0] == 3 && st.s[3].goods[1] == 1)), "setup %d: opening chests", n);
  }
}

static void test_gather(void) {
  or_state st;
  dealt(&st, 2, 1);
  bk_move m = find(&st, OR_MV_GATHER, 0);
  CHECK(m != BK_MOVE_NONE, "the starting gather card is playable");
  or_apply(&st, m, NULL);
  CHECK(st.s[0].goods[0] == 5 && st.where[0] == OR_AT_PLAYED && st.seat == 1, "gather two ochre: 5 ochre, card played, next seat");
  CONTROL(find(&st, OR_MV_GATHER, 0) == BK_MOVE_NONE, "a played card cannot be played again before a rest");
  /* every gather card in the deck adds exactly its pigments */
  for (int c = OR_STARTERS; c < OR_CARDS; c++) {
    if (or_trade_of(c)->kind != OR_GATHER) continue;
    or_state t;
    dealt(&t, 2, 1);
    give(&t, 0, c, OR_AT_HAND);
    uint8_t before[OR_GOODS];
    memcpy(before, t.s[0].goods, OR_GOODS);
    or_apply(&t, or_mv(OR_MV_GATHER, c, 0, 0, 0), NULL);
    bool ok = true;
    for (int g = 0; g < OR_GOODS; g++) ok &= t.s[0].goods[g] == before[g] + or_trade_of(c)->out[g];
    CHECK(ok, "gather card %d adds its pigments", c);
  }
}

static void test_refine(void) {
  or_state st;
  dealt(&st, 2, 1);
  st.s[0].goods[0] = 1, st.s[0].goods[1] = 1;
  /* one ochre raised twice: to malachite (ochre step then cinnabar step) */
  uint8_t u[3] = {1, 1, 0}, res[OR_GOODS];
  CHECK(or_refine_result(st.s[0].goods, u, res) && res[0] == 0 && res[1] == 1 && res[2] == 1, "refine: an ochre and a cinnabar step");
  bk_move mv[BK_MAX_MOVES];
  int n = or_moves(&st, mv, BK_MAX_MOVES, NULL), refines = 0;
  for (int i = 0; i < n; i++) refines += or_kind_of(mv[i]) == OR_MV_REFINE;
  /* goods (1,1,0,0), two steps: ochre up, cinnabar up, both, or the cinnabar twice */
  int want = 0;
  for (int a = 0; a <= 2; a++)
    for (int b = 0; a + b <= 2; b++)
      for (int d = 0; a + b + d <= 2; d++) {
        uint8_t uu[3] = {(uint8_t)a, (uint8_t)b, (uint8_t)d};
        if (a + b + d && or_refine_result(st.s[0].goods, uu, res)) want++;
      }
  CHECK(refines == want && want == 4, "refine 2 from one ochre and one cinnabar: %d choices (want %d, 4)", refines, want);
  or_apply(&st, or_mv(OR_MV_REFINE, 1, 1, 1, 0), NULL);
  CHECK(st.s[0].goods[0] == 0 && st.s[0].goods[1] == 1 && st.s[0].goods[2] == 1 && st.where[1] == OR_AT_PLAYED, "refine played: 0 1 1 0");
  or_state t;
  dealt(&t, 2, 1);
  t.s[0].goods[0] = 1;
  CONTROL(!or_legal(&t, or_mv(OR_MV_REFINE, 1, 2, 0, 0), NULL), "refining two ochre from one is refused");
  CONTROL(!or_legal(&t, or_mv(OR_MV_REFINE, 1, 1, 1, 1), NULL), "three steps from a refine-2 card is refused");
  t.s[0].goods[0] = 0, t.s[0].goods[3] = 2;
  CHECK(find(&t, OR_MV_REFINE, 1) == BK_MOVE_NONE, "nothing to refine (only lapis): the card is not playable");
}

static void test_swap(void) {
  or_state st;
  dealt(&st, 2, 1);
  int c = deck_card(OR_SWAP, "2000", "0010"); /* two ochre for a malachite */
  give(&st, 0, c, OR_AT_HAND);
  st.s[0].goods[0] = 5;
  bk_move mv[BK_MAX_MOVES];
  int n = or_moves(&st, mv, BK_MAX_MOVES, NULL), most = 0;
  for (int i = 0; i < n; i++)
    if (or_kind_of(mv[i]) == OR_MV_SWAP && bk_move_field(mv[i], 1) == c && bk_move_field(mv[i], 2) > most) most = bk_move_field(mv[i], 2);
  CHECK(most == 2, "five ochre pay two ochre twice, not three times (%d)", most);
  CONTROL(!or_legal(&st, or_mv(OR_MV_SWAP, c, 3, 0, 0), NULL), "a third swap that cannot be paid is refused");
  or_apply(&st, or_mv(OR_MV_SWAP, c, 2, 0, 0), NULL);
  CHECK(st.s[0].goods[0] == 1 && st.s[0].goods[2] == 2, "two swaps: 1 ochre, 2 malachite");
}

static void test_take(void) {
  or_state st;
  dealt(&st, 2, 3);
  st.row_goods[3][2] = 1; /* a malachite lies on the fourth card */
  int card = st.row[3], c4 = st.row[4];
  uint8_t pay[5] = {0, 0, 0};
  st.s[0].goods[0] = 2, st.s[0].goods[1] = 1;
  CONTROL(!or_legal(&st, or_mv_take(3, (uint8_t[]){1, 1, 0}), NULL), "a take paying two cinnabar from one is refused");
  CONTROL(!or_legal(&st, or_mv_take(3, (uint8_t[]){0, 0}), NULL), "a take leaving too few cubes is refused");
  uint8_t ord[3] = {1, 0, 0}; /* cinnabar on the first card, ochre on the next two: any order the trader likes */
  CHECK(or_legal(&st, or_mv_take(3, ord), NULL), "the cubes may go in any order");
  or_apply(&st, or_mv_take(3, ord), NULL);
  CHECK(st.where[card] == OR_AT_HAND && st.owner[card] == 0, "the fourth card is in seat 0's hand");
  CHECK(st.row_goods[0][1] == 1 && st.row_goods[1][0] == 1 && st.row_goods[2][0] == 1, "one cube on each card before it, as chosen");
  CHECK(st.s[0].goods[0] == 0 && st.s[0].goods[1] == 0 && st.s[0].goods[2] == 1, "the malachite on the card came along");
  CHECK(st.row[3] == c4 && st.phase == OR_PH_DEAL_TRADE, "the row closes up and a new card is dealt");
  cw_rng r;
  cw_rng_seed(&r, 9);
  bk_settle(&G[2], &st, &r, NULL);
  char why[128] = "";
  CHECK(st.row[OR_ROW - 1] != OR_NONE && invariants(&st, why, sizeof why) && st.seat == 1, "dealt and next seat: %s", why);
  (void)pay;
  /* the first card is free */
  or_state t;
  dealt(&t, 2, 3);
  memset(t.s[0].goods, 0, OR_GOODS);
  CHECK(find(&t, OR_MV_TAKE, 0) != BK_MOVE_NONE && find(&t, OR_MV_TAKE, 1) == BK_MOVE_NONE, "with no cubes only the first card can be taken");
}

static void test_rest(void) {
  or_state st;
  dealt(&st, 2, 1);
  CHECK(find(&st, OR_MV_REST, -1) == BK_MOVE_NONE, "nothing played: no rest");
  or_apply(&st, find(&st, OR_MV_GATHER, 0), NULL);
  or_apply(&st, find(&st, OR_MV_TAKE, 0), NULL);
  cw_rng r;
  cw_rng_seed(&r, 2);
  bk_settle(&G[2], &st, &r, NULL);
  CHECK(st.seat == 0 && find(&st, OR_MV_REST, -1) != BK_MOVE_NONE, "after playing: rest is offered");
  or_apply(&st, find(&st, OR_MV_REST, -1), NULL);
  CHECK(st.where[0] == OR_AT_HAND, "rest: the gather card is back in hand");
}

static void test_claim(void) {
  or_state st;
  dealt(&st, 2, 5);
  int comm = st.crow[0];
  const or_comm *c = or_comm_of(comm);
  CONTROL(!or_legal(&st, or_mv(OR_MV_CLAIM, 0, 0, 0, 0), NULL), "a commission without its cubes is refused");
  memcpy(st.s[0].goods, c->cost, OR_GOODS);
  or_apply(&st, or_mv(OR_MV_CLAIM, 0, 0, 0, 0), NULL);
  CHECK(st.s[0].gold == 1 && st.gold == 3 && st.s[0].comm_points == c->points && or_chest(&st.s[0]) == 0, "first commission: its points and a gold coin");
  /* the gold runs out: silver moves to the first commission */
  or_state t;
  dealt(&t, 2, 5);
  t.gold = 0;
  CHECK(or_coin_at(&t, 0) == 1 && or_coin_at(&t, 1) == 0, "no gold: silver on the first commission, nothing on the second");
  t.gold = 1;
  CHECK(or_coin_at(&t, 0) == 2 && or_coin_at(&t, 1) == 1 && or_coin_at(&t, 2) == 0, "gold first, silver second");
  t.silver = 0;
  CHECK(or_coin_at(&t, 1) == 0, "no silver left: nothing on the second");
  /* scoring counts every cube but ochre */
  t.s[1].goods[0] = 4, t.s[1].goods[1] = 1, t.s[1].goods[3] = 2;
  t.s[1].gold = 1, t.s[1].silver = 2;
  t.s[1].comm_points = 10;
  CHECK(or_score(&t, 1) == 10 + 3 + 2 + 3, "score: commissions, gold 3, silver 1, a point a non-ochre cube (%d)", or_score(&t, 1));
}

static void test_drop(void) {
  or_state st;
  dealt(&st, 2, 1);
  st.s[0].goods[0] = 9;
  or_apply(&st, find(&st, OR_MV_GATHER, 0), NULL);
  CHECK(st.phase == OR_PH_DROP && st.seat == 0, "eleven cubes: the same trader puts cubes back");
  CHECK(find(&st, OR_MV_GATHER, -1) == BK_MOVE_NONE && find(&st, OR_MV_DROP, 0) != BK_MOVE_NONE, "only put-backs are offered");
  or_apply(&st, find(&st, OR_MV_DROP, 0), NULL);
  CHECK(st.phase == OR_PH_ACT && st.seat == 1 && or_chest(&st.s[0]) == 10, "back to ten: next seat");
}

static void test_end(void) {
  for (int n = 2; n <= 4; n++) {
    or_state st;
    dealt(&st, n, 11);
    /* seat 1 claims its goal-th commission: the round plays out to the last seat, then the game ends */
    st.seat = 1;
    st.s[1].ncomm = (uint8_t)(st.goal - 1);
    memcpy(st.s[1].goods, or_comm_of(st.crow[2])->cost, OR_GOODS);
    or_apply(&st, or_mv(OR_MV_CLAIM, 2, 0, 0, 0), NULL);
    cw_rng r;
    cw_rng_seed(&r, 3);
    bk_settle(&G[n], &st, &r, NULL);
    CHECK(st.end_called && st.phase == (n == 2 ? OR_PH_OVER : OR_PH_ACT), "%d players: the goal reached by seat 1 (phase %d)", n, st.phase);
    while (st.phase != OR_PH_OVER) {
      CHECK(st.seat > 1, "%d players: only later seats play after the goal (seat %d)", n, st.seat);
      bk_move m = find(&st, OR_MV_TAKE, 0);
      or_apply(&st, m, NULL);
      bk_settle(&G[n], &st, &r, NULL);
      while (st.phase == OR_PH_DROP) or_apply(&st, find(&st, OR_MV_DROP, -1), NULL);
    }
    CHECK(or_winner(&st) >= 0, "%d players: a winner", n);
  }
  /* ties go to the later seat */
  or_state t;
  dealt(&t, 3, 1);
  t.phase = OR_PH_OVER;
  for (int s = 0; s < 3; s++) memset(t.s[s].goods, 0, OR_GOODS), t.s[s].comm_points = 20;
  CHECK(or_winner(&t) == 2, "a three-way tie: the last seat wins");
  t.s[2].comm_points = 19;
  CONTROL(or_winner(&t) == 1, "one point less for the last seat: the tie of the other two goes to the later of them");
}

typedef enum { PICK_RANDOM, PICK_GREEDY } pick_kind;
static bk_move pick(const or_state *st, pick_kind kind, cw_rng *rng) {
  bk_move mv[BK_MAX_MOVES];
  int n = or_moves(st, mv, BK_MAX_MOVES, NULL);
  if (n <= 0) { fprintf(stderr, "no moves\n"); exit(2); }
  if (kind == PICK_RANDOM) return mv[cw_rng_int(rng, 0, n - 1)];
  int best = 0;
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    or_state c = *st;
    or_apply(&c, mv[i], NULL);
    cw_rng r2;
    cw_rng_seed(&r2, 77);
    bk_settle(&G[st->players], &c, &r2, NULL);
    float sc[BK_MAX_SEATS];
    or_evaluate(&c, sc, NULL);
    float other = -1e30f;
    for (int p = 0; p < st->players; p++)
      if (p != st->seat && sc[p] > other) other = sc[p];
    float v = sc[st->seat] - other;
    if (v > bv) bv = v, best = i;
  }
  return mv[best];
}

/* a full game through bk_match: every move legal, invariants after every move; returns turns, -1 on a failure */
static int play_game(int players, uint64_t seed, pick_kind kind, uint64_t *hash_out, int *winner) {
  or_state s0;
  or_new(&s0, players);
  bk_match *m = bk_match_new(&G[players], &s0, seed);
  bk_match_set_legal(m, or_legal, NULL);
  cw_rng rng;
  cw_rng_seed(&rng, seed * 31 + 7);
  char why[128];
  int moves = 0;
  while (!bk_match_over(m)) {
    const or_state *st = bk_match_state(m);
    bk_move mv = pick(st, kind, &rng);
    if (!bk_match_play(m, mv)) { fprintf(stderr, "refused move\n"); bk_match_free(m); return -1; }
    if (!invariants(bk_match_state(m), why, sizeof why)) { fprintf(stderr, "seed %llu: %s\n", (unsigned long long)seed, why); bk_match_free(m); return -1; }
    if (++moves > 5000) { fprintf(stderr, "no end\n"); bk_match_free(m); return -1; }
  }
  const or_state *st = bk_match_state(m);
  int turns = st->turns;
  *winner = or_winner(st);
  *hash_out = bk_match_hash(m);
  bk_match_free(m);
  return turns;
}

static void test_full_games(void) {
  for (int n = 2; n <= 4; n++)
    for (int kind = 0; kind < 2; kind++) {
      int games = kind == PICK_RANDOM ? 60 : 30, ok = 0, capped = 0, sum = 0, wins[4] = {0};
      for (int g = 0; g < games; g++) {
        uint64_t h;
        int w;
        int t = play_game(n, 1000 + (uint64_t)g, (pick_kind)kind, &h, &w);
        if (t < 0) continue;
        ok++;
        sum += t;
        capped += t >= OR_MAX_TURNS;
        if (w >= 0 && w < n) wins[w]++;
      }
      CHECK(ok == games, "%d players %s: %d of %d games ended legally", n, kind ? "greedy" : "random", ok, games);
      if (kind == PICK_GREEDY) CHECK(capped == 0, "%d players greedy: no game stalls to the turn cap (%d)", n, capped);
      printf("%d players %s: %d games, %.1f turns a game, wins by seat %d %d %d %d\n", n, kind ? "greedy" : "random", ok, ok ? (double)sum / ok : 0, wins[0], wins[1], wins[2], wins[3]);
    }
  uint64_t h1, h2, h3;
  int w;
  play_game(3, 42, PICK_GREEDY, &h1, &w);
  play_game(3, 42, PICK_GREEDY, &h2, &w);
  play_game(3, 43, PICK_GREEDY, &h3, &w);
  CHECK(h1 == h2, "the same seed plays the same game");
  CONTROL(h1 != h3, "another seed plays another game");
}

static void test_card_set(void) {
  int gather = 0, refine = 0, swap = 0;
  for (int c = OR_STARTERS; c < OR_CARDS; c++) {
    const or_trade *t = or_trade_of(c);
    gather += t->kind == OR_GATHER, refine += t->kind == OR_REFINE, swap += t->kind == OR_SWAP;
    if (t->kind == OR_SWAP) {
      int gain = 0;
      for (int g = 0; g < OR_GOODS; g++) gain += (g + 1) * (t->out[g] - t->in[g]);
      CHECK(gain >= 1 && gain <= 5, "swap card %d gains %d", c, gain);
    }
  }
  CHECK(gather == 8 && refine == 2 && swap == 33, "the deck: 8 gather, 2 refine, 33 swap (%d %d %d)", gather, refine, swap);
}

int main(void) {
  for (int n = 2; n <= 4; n++) or_rules(&G[n], n);
  test_card_set();
  test_setup();
  test_gather();
  test_refine();
  test_swap();
  test_take();
  test_rest();
  test_claim();
  test_drop();
  test_end();
  test_full_games();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
