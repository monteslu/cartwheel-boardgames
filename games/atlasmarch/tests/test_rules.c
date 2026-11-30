/* Atlas March rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   atlasmarch_test_rules [games-per-count] [cpu-games-per-count] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* what must hold in every state where a player decides; NULL when it does */
static const char *invariant_error(const am_state *s) {
  uint64_t all = s->deck | s->used;
  int cards = am_hand_count(s->deck) + am_hand_count(s->used);
  for (int p = 0; p < AM_MAX_P; p++) {
    if (p >= s->players && s->hand[p]) return "a card in an empty seat's hand";
    all |= s->hand[p], cards += am_hand_count(s->hand[p]);
  }
  if (cards != AM_NCARDS || all != (1ull << AM_NCARDS) - 1) return "the cards are not all there once";
  if (s->phase <= AM_PH_DEAL) return NULL;
  for (int t = 0; t < AM_NTERR; t++) {
    int o = s->owner[t];
    if (o < 0 || (o >= s->players && o != AM_NEUTRAL) || (o == AM_NEUTRAL && s->players != 2)) return "a region with no owner";
    if (s->troops[t] < 1 && !(s->phase == AM_PH_OCCUPY && t == s->occ_to)) return "a region with no troops";
    if (o < AM_MAX_P && s->out[o]) return "a region held by a player who is out";
  }
  for (int p = 0; p < s->players; p++) {
    if (s->out[p] && s->hand[p]) return "a player who is out still holds cards";
    if (!s->out[p] && am_regions_of(s, p) == 0 && s->phase != AM_PH_OVER) return "a player with no regions is still in";
  }
  if (s->pending < 0) return "troops owed below zero";
  if (s->phase == AM_PH_PLACE && s->pending < 1) return "setting down nothing";
  if (s->phase == AM_PH_OVER && s->winner < 0) return "the end with no winner";
  return NULL;
}

static int total_setup(const am_state *s, int who) {
  return am_troops_of(s, who);
}

/* one game: moves from the listed sample, picked at random (policy: by the quick rating half the time) */
static bool play_random(int players, int goal, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, int *rounds, const char **err) {
  am_state s0;
  am_setup(&s0, players, goal, 0);
  bk_match *m = bk_match_new(&AM_RULES[players], &s0, seed);
  cw_rng rng;
  cw_rng_seed(&rng, seed * 31 + 7);
  bk_move mv[BK_MAX_MOVES];
  for (int step = 0; step < 60000 && !bk_match_over(m); step++) {
    const am_state *s = bk_match_state(m);
    const char *e = invariant_error(s);
    if (e) { *err = e; bk_match_free(m); return false; }
    int n = bk_match_moves(m, mv, BK_MAX_MOVES);
    if (n <= 0) { *err = "no moves at a live state"; bk_match_free(m); return false; }
    int pick = cw_rng_int(&rng, 0, n - 1);
    /* a random player mostly attacks while it can, then stops (else games crawl) */
    if (policy || cw_rng_int(&rng, 0, 1)) {
      float bv = -1e30f;
      for (int i = 0; i < n; i++) {
        float v = am_move_value(s, mv[i]);
        if (v > bv) bv = v, pick = i;
      }
    }
    for (int i = 0; i < n; i++)
      if (!am_legal(s, mv[i])) { *err = "a listed move is not legal"; bk_match_free(m); return false; }
    if (!bk_match_play(m, mv[pick])) { *err = "a listed move was refused"; bk_match_free(m); return false; }
  }
  const am_state *s = bk_match_state(m);
  *hash_out = bk_match_hash(m);
  *winner = s->winner;
  *rounds = s->round;
  bool over = s->phase == AM_PH_OVER;
  const char *e = invariant_error(s);
  bk_match_free(m);
  if (e) { *err = e; return false; }
  if (!over) { *err = "the game did not end"; return false; }
  return true;
}

/* a state at the start of seat 0's turn with a hand-made map: seat 0 holds `mine` regions, seat 1 the rest */
static void board(am_state *s, int players, const int *mine, int n) {
  am_setup(s, players, AM_GOAL_WORLD, 0);
  for (int t = 0; t < AM_NTERR; t++) s->owner[t] = 1, s->troops[t] = 1;
  for (int i = 0; i < n; i++) s->owner[mine[i]] = 0, s->troops[mine[i]] = 3;
  if (players > 2) s->owner[AM_NTERR - 1] = 2;
  if (players > 3) s->owner[AM_NTERR - 2] = 3;
  s->first = 0, s->cur = 0, s->phase = AM_PH_PLACE, s->pending = 3;
}
static int find(const char *name) {
  for (int t = 0; t < AM_NTERR; t++)
    if (strcmp(AM_TERRS[t].name, name) == 0) return t;
  CW_FATAL("no region %s", name);
  return -1;
}

static void test_setup(void) {
  for (int players = 2; players <= 4; players++) {
    am_state s0;
    am_setup(&s0, players, -1, 0);
    bk_match *m = bk_match_new(&AM_RULES[players], &s0, 77);
    if (players == 2) {
      CHECK(s0.phase == AM_PH_DEAL && s0.goal == AM_GOAL_WORLD, "2p: no goal to choose (conquer the world)");
      CONTROL(!am_legal(&s0, am_mv(AM_MV_MODE, AM_GOAL_CAPITALS, 0, 0, 0)), "2p: capitals is refused");
    } else {
      CHECK(am_turn(&s0) == 0 && s0.phase == AM_PH_MODE, "%dp: the chooser picks the goal first", players);
      CHECK(bk_match_play(m, am_mv(AM_MV_MODE, AM_GOAL_WORLD, 0, 0, 0)), "the goal is chosen");
    }
    const am_state *s = bk_match_state(m);
    CHECK(s->phase == AM_PH_SETUP, "%dp: the deal is done at once", players);
    int shares = players == 2 ? 3 : players, lo = 99, hi = 0;
    for (int p = 0; p < shares; p++) {
      int who = players == 2 && p == 2 ? AM_NEUTRAL : p, r = am_regions_of(s, who);
      lo = r < lo ? r : lo, hi = r > hi ? r : hi;
    }
    CHECK(hi - lo <= 1 && hi * shares >= AM_NTERR, "%dp: the regions dealt evenly (%d..%d)", players, lo, hi);
    /* set every starting troop down with the first listed move */
    bk_move mv[BK_MAX_MOVES];
    int steps = 0;
    while (((const am_state *)bk_match_state(m))->phase == AM_PH_SETUP && steps < 400) {
      int n = bk_match_moves(m, mv, BK_MAX_MOVES);
      if (!bk_match_play(m, mv[n - 1])) break;
      steps++;
    }
    s = bk_match_state(m);
    static const int START[5] = { 0, 0, 40, 35, 30 };
    for (int p = 0; p < players; p++) CHECK(total_setup(s, p) == START[players], "%dp: player %d has %d troops after setup", players, p, total_setup(s, p));
    if (players == 2) CHECK(am_troops_of(s, AM_NEUTRAL) == 40, "2p: the neutral army has %d", am_troops_of(s, AM_NEUTRAL));
    CHECK(s->phase == AM_PH_PLACE && s->cur == s->first && s->pending == am_income(s, s->first), "%dp: the first turn begins with the troops owed", players);
    bk_match_free(m);
  }
  /* two players: two of your own, then one neutral */
  {
    am_state s0;
    am_setup(&s0, 2, AM_GOAL_WORLD, 0);
    bk_match *m = bk_match_new(&AM_RULES[2], &s0, 5);
    const am_state *s = bk_match_state(m);
    int first = s->first, seq[6];
    bk_move mv[BK_MAX_MOVES];
    for (int i = 0; i < 6; i++) {
      s = bk_match_state(m);
      seq[i] = s->setup_step == 2 ? 9 : s->cur;
      bk_match_moves(m, mv, BK_MAX_MOVES);
      bk_match_play(m, mv[0]);
    }
    CHECK(seq[0] == first && seq[1] == first && seq[2] == 9 && seq[3] == 1 - first && seq[4] == 1 - first && seq[5] == 9,
          "2p setup order: own, own, neutral, other, other, neutral (%d %d %d %d %d %d)", seq[0], seq[1], seq[2], seq[3], seq[4], seq[5]);
    s = bk_match_state(m);
    am_state bad = *s;
    int neutral = -1;
    for (int t = 0; t < AM_NTERR; t++) if (bad.owner[t] == AM_NEUTRAL) neutral = t;
    CONTROL(!am_legal(&bad, am_mv(AM_MV_SETUP, neutral, 0, 0, 0)) || bad.setup_step == 2, "a player's own setup step refuses a neutral region");
    bk_match_free(m);
  }
}

static void test_income_and_cards(void) {
  am_state s;
  int sa[] = { find("Llanos"), find("Andes"), find("Amazonia"), find("Cerrado"), find("Pampas"), find("Sahel"), find("Nile") };
  board(&s, 2, sa, 7);
  CHECK(am_holds_continent(&s, 0, 1), "South America held whole");
  CHECK(am_income(&s, 0) == 3 + AM_CONTS[1].bonus, "income: 7 regions = 3, + South America %d = %d (got %d)", AM_CONTS[1].bonus, 3 + AM_CONTS[1].bonus, am_income(&s, 0));
  s.owner[sa[0]] = 1;
  CHECK(am_income(&s, 0) == 3, "income without the whole continent: 3 (got %d)", am_income(&s, 0));
  CONTROL(am_income(&s, 0) != 3 + AM_CONTS[1].bonus, "a continent short of one region pays no bonus");
  int many[30];
  for (int i = 0; i < 30; i++) many[i] = i;
  board(&s, 2, many, 30);
  int bonus = 0;
  for (int c = 0; c < AM_NCONT; c++) if (am_holds_continent(&s, 0, c)) bonus += AM_CONTS[c].bonus;
  CHECK(am_income(&s, 0) == 10 + bonus, "income: 30 regions = 10 + continents %d (got %d)", bonus, am_income(&s, 0));
  /* set values */
  static const int V[9] = { 4, 6, 8, 10, 12, 15, 20, 25, 30 };
  for (int i = 0; i < 9; i++) CHECK(am_set_value(i) == V[i], "set %d is worth %d (got %d)", i + 1, V[i], am_set_value(i));
  /* sets */
  int foot[3], n = 0, horse = -1, cannon = -1;
  for (int c = 0; c < AM_NTERR; c++) {
    if (am_card_design(c) == 0 && n < 3) foot[n++] = c;
    if (am_card_design(c) == 1 && horse < 0) horse = c;
    if (am_card_design(c) == 2 && cannon < 0) cannon = c;
  }
  CHECK(am_is_set(foot[0], foot[1], foot[2]), "three of one design are a set");
  CHECK(am_is_set(foot[0], horse, cannon), "one of each is a set");
  CHECK(am_is_set(foot[0], horse, 42), "two with a wild are a set");
  CONTROL(!am_is_set(foot[0], foot[1], horse), "two foot and a horse are no set");
  /* trading: forced at five, +2 on a held region, values climb across players */
  am_setup(&s, 2, AM_GOAL_WORLD, 0);
  board(&s, 2, sa, 7);
  s.phase = AM_PH_TRADE;
  s.hand[0] = (1ull << foot[0]) | (1ull << foot[1]) | (1ull << foot[2]) | (1ull << horse) | (1ull << cannon);
  s.deck &= ~s.hand[0];
  CHECK(!am_legal(&s, am_mv(AM_MV_KEEP, 0, 0, 0, 0)), "five cards: keeping them is refused");
  s.owner[foot[1]] = 0;
  int before = s.troops[foot[1]], pend = s.pending;
  bk_move t = am_mv(AM_MV_TRADE, foot[0] < foot[1] ? foot[0] : foot[1], foot[0] < foot[1] ? foot[1] : foot[0], foot[2], foot[1] + 1);
  if (!(foot[1] < foot[2])) t = am_mv(AM_MV_TRADE, foot[0], foot[1], foot[2], foot[1] + 1);
  CHECK(am_legal(&s, t), "a set with a held region trades with its 2 extra troops there");
  am_apply(&s, t);
  CHECK(s.troops[foot[1]] == before + 2 && s.pending == pend + 4 && s.sets_traded == 1, "the first set gives 4 and 2 on the held region");
  CHECK(am_legal(&s, am_mv(AM_MV_KEEP, 0, 0, 0, 0)) || s.phase == AM_PH_PLACE, "two cards left: on to setting troops down");
  CHECK(invariant_error(&s) == NULL, "cards still all there after a trade (%s)", invariant_error(&s));
  am_state dup = s;
  dup.hand[1] |= 1ull << foot[0];
  CONTROL(invariant_error(&dup) != NULL, "a traded card back in a hand breaks the count");
}

static void test_attack_and_fortify(void) {
  am_state s;
  int a = find("Iberia"), b = find("Maghreb"), g = find("Gallia");
  int mine[] = { a, g };
  board(&s, 2, mine, 2);
  s.phase = AM_PH_ATTACK;
  s.troops[a] = 3;
  CHECK(am_legal(&s, am_mv(AM_MV_ATTACK, a, b, 2, 0)), "3 troops roll 2 dice");
  CHECK(!am_legal(&s, am_mv(AM_MV_ATTACK, a, b, 3, 0)), "3 troops may not roll 3 dice");
  CONTROL(!am_legal(&s, am_mv(AM_MV_ATTACK, a, find("Honshu"), 1, 0)), "an attack on a region that is not next door is refused");
  CHECK(!am_legal(&s, am_mv(AM_MV_ATTACK, a, g, 1, 0)), "an attack on your own region is refused");
  /* roll until it falls against 1 defender with 10: the region falls (the odds make it all but certain) */
  s.troops[a] = 10, s.troops[b] = 1;
  bk_match *m = bk_match_new(&AM_RULES[2], &s, 11);
  CHECK(bk_match_play(m, am_mv(AM_MV_BLITZ, a, b, 0, 0)), "roll till it falls");
  const am_state *r = bk_match_state(m);
  CHECK(r->owner[b] == 0 || r->troops[a] == 1, "the attack ends taken or spent");
  if (r->owner[b] == 0) {
    CHECK(r->phase == AM_PH_OCCUPY && r->occ_min >= 1, "a region taken: troops move in (at least %d)", r->occ_min);
    CHECK(!bk_match_play(m, am_mv_occupy(r->troops[a])), "moving every troop in is refused (one stays)");
    CHECK(bk_match_play(m, am_mv_occupy(r->troops[a] - 1)), "moving all but one in");
    r = bk_match_state(m);
    CHECK(r->troops[a] == 1 && r->took == 1, "one stays behind, one region taken");
    CHECK(bk_match_play(m, am_mv(AM_MV_STOP, 0, 0, 0, 0)), "stop attacking");
    r = bk_match_state(m);
    CHECK(r->phase == AM_PH_FORTIFY && am_hand_count(r->hand[0]) == 1, "a region taken earns one card (%d)", am_hand_count(r->hand[0]));
  }
  bk_match_free(m);
  /* the defender rolls two only with two troops */
  board(&s, 2, mine, 2);
  s.phase = AM_PH_ATTACK, s.troops[a] = 4, s.troops[b] = 1;
  am_apply(&s, am_mv(AM_MV_ATTACK, a, b, 3, 0));
  cw_rng rng;
  cw_rng_seed(&rng, 3);
  AM_RULES[2].chance(&s, &rng, NULL);
  CHECK(s.dice_d[1] == 0 && s.dice_a[2] > 0, "one defender rolls one die against three");
  /* the dice are fair six-sided dice: every face, about a sixth each, over many rolls */
  {
    int faces[8] = { 0 };
    cw_rng rr;
    cw_rng_seed(&rr, 99);
    for (int n = 0; n < 2000; n++) {
      board(&s, 2, mine, 2);
      s.phase = AM_PH_ATTACK, s.troops[a] = 4, s.troops[b] = 3;
      am_apply(&s, am_mv(AM_MV_ATTACK, a, b, 3, 0));
      AM_RULES[2].chance(&s, &rr, NULL);
      for (int i = 0; i < 3; i++) faces[s.dice_a[i]]++;
      for (int i = 0; i < 2; i++) faces[s.dice_d[i]]++;
    }
    int lo = 1 << 30, hi = 0;
    for (int f = 1; f <= 6; f++) lo = faces[f] < lo ? faces[f] : lo, hi = faces[f] > hi ? faces[f] : hi;
    CHECK(faces[0] == 0 && faces[7] == 0 && lo > 10000 / 6 * 0.9 && hi < 10000 / 6 * 1.1, "dice faces 1..6 each about a sixth (%d %d %d %d %d %d)", faces[1], faces[2], faces[3], faces[4], faces[5], faces[6]);
    /* control: the same tally over a die cast from a float range (the slip that rolls 1..5) must fail the check */
    int bad[8] = { 0 };
    for (int n = 0; n < 10000; n++) bad[(int)cw_rng_range(&rr, 1, 6)]++;
    int blo = 1 << 30;
    for (int f = 1; f <= 6; f++) blo = bad[f] < blo ? bad[f] : blo;
    CONTROL(!(blo > 10000 / 6 * 0.9), "a die rolled from a float range never shows a 6 (%d sixes)", bad[6]);
  }
  /* fortify: only through your own regions */
  int ns[] = { find("Cascadia"), find("Appalachia"), find("Laurentia") };
  board(&s, 2, ns, 3);
  s.phase = AM_PH_FORTIFY, s.troops[ns[0]] = 5;
  CHECK(am_legal(&s, am_mv_cnt(AM_MV_FORTIFY, ns[0], ns[2], 4)), "a move along your own regions (Cascadia to Laurentia)");
  s.owner[ns[1]] = 1;
  CONTROL(!am_legal(&s, am_mv_cnt(AM_MV_FORTIFY, ns[0], ns[2], 4)), "a move through a rival's region is refused");
  /* an elimination hands the cards over */
  int one[] = { a };
  board(&s, 3, one, 1);
  s.owner[b] = 2, s.owner[AM_NTERR - 1] = 1; /* seat 2 holds only Maghreb */
  s.troops[a] = 30, s.troops[b] = 1, s.phase = AM_PH_ATTACK;
  s.hand[2] = (1ull << 5) | (1ull << 6);
  s.deck &= ~s.hand[2];
  m = bk_match_new(&AM_RULES[3], &s, 4);
  bk_match_play(m, am_mv(AM_MV_BLITZ, a, b, 0, 0));
  r = bk_match_state(m);
  if (r->phase == AM_PH_OCCUPY) bk_match_play(m, am_mv_occupy(r->occ_min)), r = bk_match_state(m);
  CHECK(r->out[2] && am_hand_count(r->hand[0]) == 2 && r->hand[2] == 0, "a player taken out: out, and the taker has their cards");
  bk_match_free(m);
}

static void test_capitals(void) {
  am_state s;
  int mine[] = { find("Iberia"), find("Gallia") };
  board(&s, 3, mine, 2);
  s.goal = AM_GOAL_CAPITALS;
  s.capital[0] = (int8_t)mine[0], s.capital[1] = (int8_t)find("Maghreb"), s.capital[2] = (int8_t)(AM_NTERR - 1);
  s.owner[find("Maghreb")] = 0;
  s.phase = AM_PH_ATTACK;
  am_state t = s;
  am_apply(&t, am_mv(AM_MV_STOP, 0, 0, 0, 0));
  CONTROL(t.phase != AM_PH_OVER, "one rival capital of two held: no win");
  s.owner[AM_NTERR - 1] = 0, s.troops[AM_NTERR - 1] = 2, s.owner[find("Adriatic")] = 2;
  s.troops[find("Danubia")] = 5, s.owner[find("Danubia")] = 0, s.troops[find("Adriatic")] = 1;
  bk_match *m = bk_match_new(&AM_RULES[3], &s, 9);
  /* take any region: the win check runs after a region falls */
  bk_match_play(m, am_mv(AM_MV_BLITZ, find("Danubia"), find("Adriatic"), 0, 0));
  const am_state *r = bk_match_state(m);
  if (r->phase == AM_PH_OCCUPY) bk_match_play(m, am_mv_occupy(r->occ_min)), r = bk_match_state(m);
  CHECK(r->phase == AM_PH_OVER && r->winner == 0, "holding every rival capital and your own wins (phase %d winner %d)", r->phase, r->winner);
  bk_match_free(m);
}

static void test_random_games(int games) {
  for (int players = 2; players <= 4; players++)
    for (int goal = 0; goal < 2; goal++) {
      int done = 0, winners[AM_MAX_P] = { 0 }, rmax = 0;
      long rsum = 0;
      for (int gi = 0; gi < games; gi++) {
        uint64_t h;
        int w, rounds;
        const char *err = NULL;
        if (!play_random(players, goal, 1000 + (uint64_t)gi * 13 + (uint64_t)players * 101 + (uint64_t)goal, gi % 2, &h, &w, &rounds, &err)) {
          CHECK(false, "%dp goal %d game %d: %s", players, goal, gi, err);
          continue;
        }
        CHECK(w >= 0 && w < players, "%dp: a legal winner (%d)", players, w);
        if (w >= 0) winners[w]++;
        done++, rsum += rounds, rmax = rounds > rmax ? rounds : rmax;
      }
      printf("ok   %dp %s: %d random games end with a legal winner (wins %d %d %d %d; rounds mean %.1f, most %d)\n", players,
             goal ? "capitals" : "world", done, winners[0], winners[1], winners[2], winners[3], (double)rsum / (done ? done : 1), rmax);
    }
  uint64_t ha, hb, hc;
  int w, r;
  const char *err;
  play_random(3, 0, 42, true, &ha, &w, &r, &err);
  play_random(3, 0, 42, true, &hb, &w, &r, &err);
  play_random(3, 0, 43, true, &hc, &w, &r, &err);
  CHECK(ha == hb, "the same seed plays the same game");
  CONTROL(ha != hc, "two seeds give two different games");
}

/* CPU games through the engine's search, as the game runs them (per-level evaluation, seeded per decision) */
static void test_cpu_games(int games) {
  for (int players = 2; players <= 4; players++)
    for (int gi = 0; gi < games; gi++) {
      int goal = gi % 2;
      am_state s0;
      am_setup(&s0, players, goal, 0);
      uint64_t seed = 300 + (uint64_t)gi * 7 + (uint64_t)players;
      bk_match *m = bk_match_new(&AM_RULES[players], &s0, seed);
      int decisions = 0;
      while (!bk_match_over(m) && decisions < 40000) {
        int seat = bk_match_turn(m), lv = (seat + gi) % 3;
        bk_game g;
        am_rules_for(players, lv, &g);
        cw_search_options o;
        am_cpu_options(lv, &o);
        o.seed = bk_seed_mix(bk_seed_mix(seed, (uint64_t)seat), bk_match_hash(m));
        cw_search *se = cw_search_new(&g, &o);
        bk_move mv;
        if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("search refused");
        cw_search_free(se);
        if (!bk_match_play(m, mv)) CW_FATAL("the search's move was refused");
        const char *e = invariant_error(bk_match_state(m));
        if (e) { CHECK(false, "%dp cpu game %d: %s", players, gi, e); break; }
        decisions++;
      }
      const am_state *s = bk_match_state(m);
      CHECK(s->phase == AM_PH_OVER && s->winner >= 0 && s->winner < players, "%dp cpu game %d ends with a legal winner", players, gi);
      printf("ok   %dp %s CPU game %d: winner %d after %d rounds, %d decisions\n", players, goal ? "capitals" : "world", gi, s->winner, s->round, decisions);
      bk_match_free(m);
    }
}

int main(int argc, char **argv) {
  if (argc > 3 && strcmp(argv[1], "--first") == 0) { /* who the deal draws to begin: --first <players> <seed> (the gates pick seeds by it) */
    am_state s0;
    am_setup(&s0, atoi(argv[2]), AM_GOAL_WORLD, 0);
    bk_match *m = bk_match_new(&AM_RULES[atoi(argv[2])], &s0, strtoull(argv[3], NULL, 10));
    printf("%d\n", ((const am_state *)bk_match_state(m))->first);
    bk_match_free(m);
    return 0;
  }
  int games = argc > 1 ? atoi(argv[1]) : 20, cpu = argc > 2 ? atoi(argv[2]) : 2;
  test_setup();
  test_income_and_cards();
  test_attack_and_fortify();
  test_capitals();
  test_random_games(games);
  test_cpu_games(cpu);
  if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
  printf("atlasmarch rules: all passed\n");
  return 0;
}
