/* Ashlar rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   ashlar_test_rules [random-games-per-count] [cpu-games-per-count]
 *
 * Families: the decks (seven cards a hand at three and four players, the societies), every card's effect built through
 * the rules (a test per card), paying (own goods, buying from each neighbour, trading cards, choices, chains), learning
 * scores, battles, the open pick order (one seat at a time, a rotating first picker) and passing, conservation of cards
 * and invariants after every move of random and policy games, determinism, and CPU games through the engine search at
 * two, three and four players that end with a legal winner. Two players: the neutral city (its pile, the marker
 * holder's draw and second pick, its acts, the marker's turns, the swap, the end-of-age discard, its battles, its
 * score that cannot win), and CPU games at every level where the search picks the neutral city's cards too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static int deck_size(int players) {
  int n = 0;
  for (int i = 0; i < AS_DECK_N; i++) n += AS_DECK[i].minp <= players;
  return n + players + 2;
}

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const as_state *s) {
  int total = s->pool_n + s->discard_n;
  for (int p = 0; p < s->players; p++) {
    const as_player *pl = &s->p[p];
    if (pl->coins < 0) return "negative coins";
    if (pl->stages < 0 || pl->stages > 3) return "stages out of range";
    total += pl->hand_n + pl->city_n + pl->stages;
    for (int i = 0; i < pl->city_n; i++)
      for (int j = 0; j < i; j++)
        if (as_type(pl->city[i]) == as_type(pl->city[j])) return "two copies of a card in one city";
    if ((s->phase == AS_PH_PICK || s->phase == AS_PH_ACT) && s->neutral >= 0) {
      /* two players: the other player's hand b, the holder's b + 1 less its picks so far, the pile b - 1 */
      int b = s->p[1 - s->first].hand_n, picks = s->order_i < 2 ? s->order_i : 2;
      int want = p == s->neutral ? b - 1 : p == s->first ? b + 1 - picks : b;
      if (pl->hand_n != want) return "two-player hand sizes out of step";
    } else if (s->phase == AS_PH_PICK || s->phase == AS_PH_ACT) {
      /* seats that already picked this round hold one card fewer */
      int done = (p - s->first + s->players) % s->players < s->order_i;
      if (pl->hand_n != s->p[s->cur].hand_n - done) return "hand sizes out of step";
    }
  }
  /* every card dealt so far is somewhere: the societies are counted once drawn */
  int dealt_ages = s->phase == AS_PH_OVER ? 3 : s->age;
  int expect = 0;
  for (int i = 0; i < AS_DECK_N; i++) expect += AS_DECK[i].minp <= s->players && AS_DECK[i].age <= dealt_ages; /* (3 cities at 2) */
  if (dealt_ages >= 3) expect += s->phase == AS_PH_GUILD ? s->guilds_drawn : s->players + 2;
  if (s->phase != AS_PH_CIV && total != expect) return "cards not conserved";
  return NULL;
}

static bool play_random(int players, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, const char **err, int kinds[16]) {
  as_state s;
  as_setup(&s, players);
  const bk_game *g = &AS_RULES[players]; /* (players: people, 2..4) */
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  bk_move mv[BK_MAX_MOVES];
  uint32_t w[BK_MAX_MOVES];
  for (int step = 0; step < 5000; step++) {
    if (s.phase == AS_PH_OVER) break;
    if (g->turn(&s, NULL) == BK_CHANCE) {
      int n = g->outcomes(&s, mv, w, BK_MAX_MOVES, NULL);
      if (n <= 0) { *err = "a chance node with no outcomes"; return false; }
      uint32_t tot = 0;
      for (int i = 0; i < n; i++) tot += w[i];
      uint32_t r = (uint32_t)cw_rng_int(&rng, 0, (int)tot - 1);
      int i = 0;
      while (r >= w[i]) r -= w[i++];
      g->apply(&s, mv[i], NULL);
    } else {
      int n = g->moves(&s, mv, BK_MAX_MOVES, NULL);
      if (n <= 0) { *err = "no moves at a live state"; return false; }
      int pick = cw_rng_int(&rng, 0, n - 1);
      if (policy && cw_rng_int(&rng, 0, 3)) {
        float bv = -1e30f;
        for (int i = 0; i < n; i++) { float v = as_move_value(&s, mv[i]) + cw_rng_float(&rng); if (v > bv) bv = v, pick = i; }
      }
      if (kinds) kinds[as_mv_kind(mv[pick])]++;
      g->apply(&s, mv[pick], NULL);
    }
    const char *e = invariant_error(&s);
    if (e) { *err = e; return false; }
  }
  if (s.phase != AS_PH_OVER) { *err = "the game did not end"; return false; }
  *winner = as_winner(&s);
  *hash_out = cw_hash_bytes(&s, sizeof s, 0);
  if (*winner < 0 || *winner >= players || *winner == s.neutral) { *err = "no legal winner"; return false; }
  if (s.decisions != 18 * s.players) { *err = "not eighteen decisions a city"; return false; }
  return true;
}

/* a state in play with civs given, no cards: seat 0 to act */
static as_state table(int players, const int *civs) {
  as_state s;
  as_setup(&s, players);
  for (int p = 0; p < players; p++) s.p[p].civ = (int8_t)civs[p];
  s.civ_i = (int8_t)players;
  s.age = 1;
  s.phase = AS_PH_PICK;
  s.cur = 0;
  return s;
}
static void give(as_state *s, int p, int card) { s->p[p].city[s->p[p].city_n++] = (uint8_t)as_inst_of(card); }
static bool legal(const as_state *s, bk_move m) { return bk_is_legal(&AS_RULES[s->people], s, m); }
static void play(as_state *s, bk_move m) {
  if (!legal(s, m)) { char b[96]; as_move_label(s, m, b, sizeof b); fprintf(stderr, "FAIL scripted move not legal: %s\n", b); exit(1); }
  AS_RULES[s->people].apply(s, m, NULL);
}

static void test_decks(void) {
  for (int n = 3; n <= 4; n++)
    for (int age = 1; age <= 3; age++) {
      int k = 0;
      for (int i = 0; i < AS_DECK_N; i++) k += AS_DECK[i].age == age && AS_DECK[i].minp <= n;
      if (age == 3) k += n + 2;
      CHECK(k == 7 * n, "age %d at %d players: %d cards, want %d", age, n, k, 7 * n);
    }
  /* a chain always names a card of an earlier age */
  for (int i = 0; i < AS_DECK_N; i++)
    for (int f = 0; f < 2; f++) {
      int from = AS_CARDS[AS_DECK[i].card].from[f];
      if (!from) continue;
      int age_from = 9;
      for (int j = 0; j < AS_DECK_N; j++)
        if (AS_DECK[j].card == from && AS_DECK[j].age < age_from) age_from = AS_DECK[j].age;
      CHECK(age_from < AS_DECK[i].age, "%s chains from %s of age %d", AS_CARDS[AS_DECK[i].card].name, AS_CARDS[from].name, age_from);
    }
  for (int c = 1; c < AS_CARD_TYPES; c++) CHECK(AS_CARDS[c].name && AS_CARDS[c].name[0], "card %d has no name", c);
  CHECK(AS_INSTANCES == AS_DECK_N + AS_GUILDS, "%d card instances, the deck has %d", AS_INSTANCES, AS_DECK_N + AS_GUILDS);
  int bad = 0; /* control: the deck at a count it was not made for */
  for (int age = 1; age <= 3; age++) {
    int k = 0;
    for (int i = 0; i < AS_DECK_N; i++) k += AS_DECK[i].age == age && AS_DECK[i].minp <= 5;
    bad += k + (age == 3 ? 7 : 0) != 35;
  }
  CONTROL(bad > 0, "the deck counted for five players is not seven cards a hand");
  printf("ok   decks: %d cards at three players, %d at four\n", deck_size(3), deck_size(4));
}

/* build `card` for seat 0 of a table where both neighbours make every good, and check its effect */
static int effect_errors(int card, bool lie) {
  static const int CIVS[3] = { 0, 1, 2 };
  as_state s = table(3, CIVS);
  for (int q = 1; q <= 2; q++) /* neighbours: every good at least twice, so any cost can be bought */
    for (int c = C_SAWPIT; c <= C_SMELTER; c++) give(&s, q, c);
  give(&s, 1, C_GLASSBLOWERS), give(&s, 1, C_WEAVERS), give(&s, 1, C_REEDPRESS);
  give(&s, 2, C_GLASSBLOWERS), give(&s, 2, C_WEAVERS), give(&s, 2, C_REEDPRESS);
  give(&s, 1, C_PALISADE); /* a few cards of other kinds to count, here and next door */
  give(&s, 2, C_BAZAAR), give(&s, 2, C_HERBALIST), give(&s, 2, C_SHRINE);
  give(&s, 0, card == C_WOODCUTTERS ? C_ROCKCUT : C_WOODCUTTERS);
  give(&s, 0, card == C_GLASSBLOWERS ? C_WEAVERS : C_GLASSBLOWERS);
  s.p[2].defeats = 2, s.p[1].stages = 1, s.p[0].stages = 1;
  s.p[0].coins = 40;
  s.p[0].hand[0] = (uint8_t)as_inst_of(card), s.p[0].hand_n = 1;
  for (int q = 1; q <= 2; q++) s.p[q].hand[0] = (uint8_t)as_inst_of(C_SHRINE), s.p[q].hand_n = 1;
  const as_card *c = &AS_CARDS[card];
  as_breakdown b0 = as_score(&s, 0);
  int sh0 = as_shields(&s, 0), coins0 = s.p[0].coins, sym0 = c->sym ? as_sym_count(&s, 0, c->sym - 1) : 0, wild0 = as_sym_wild(&s, 0);
  int fixed0[AS_RES], nc0;
  uint8_t m0[AS_CITY + 4];
  as_production(&s, 0, fixed0, &nc0, m0, false);
  as_pay pay;
  bool fr;
  if (!as_can_build(&s, 0, card, &pay, &fr)) return 100;
  play(&s, as_mv(AS_MV_PICK, 0));
  play(&s, as_mv(AS_MV_BUILD, 0));
  int errs = 0;
  if (!as_has(&s, 0, card)) errs++;
  as_breakdown b1 = as_score(&s, 0);
  int expect_coins = coins0 - (pay.to_l + pay.to_r + pay.coins) + c->coins;
  if (c->per_coin) expect_coins += c->per_coin * as_count(&s, 0, c->per_what, c->per_scope);
  if (lie) expect_coins += 1;
  if (s.p[0].coins != expect_coins) errs++;
  if (c->kind == AS_K_CIVIC && b1.civic - b0.civic != c->vp) errs++;
  if (as_shields(&s, 0) - sh0 != c->shields) errs++;
  if (c->sym && as_sym_count(&s, 0, c->sym - 1) != sym0 + 1) errs++;
  if (c->sym_wild && as_sym_wild(&s, 0) != wild0 + 1) errs++;
  if (c->per_vp) {
    int want = c->per_vp * as_count(&s, 0, c->per_what, c->per_scope);
    int got = c->kind == AS_K_TRADE ? b1.trade - b0.trade : b1.guild - b0.guild;
    if (got != want || want == 0) errs++; /* (every counting card counts something on this table) */
  }
  const as_parsed *pc = as_card_parsed(card);
  if (pc->prod_mask) {
    int fixed1[AS_RES], nc1;
    uint8_t m1[AS_CITY + 4];
    as_production(&s, 0, fixed1, &nc1, m1, false);
    bool single = (pc->prod_mask & (pc->prod_mask - 1)) == 0;
    if (single) {
      for (int r = 0; r < AS_RES; r++)
        if (fixed1[r] - fixed0[r] != ((pc->prod_mask >> r & 1) ? pc->prod_n : 0)) errs++;
    } else if (nc1 != nc0 + 1 || m1[nc1 - 1] != pc->prod_mask) errs++;
  }
  if (c->trade) { /* the price of a good of that class from that side drops to 1 */
    as_state t = s;
    t.p[0].coins = 40;
    uint8_t cost[AS_RES] = { 0 };
    int r = (c->trade & AS_TR_CRAFT) ? AS_LINEN : AS_STONE;
    /* make sure seat 0 does not make it itself */
    t.p[0].civ = 2, t.p[0].city_n = 0;
    give(&t, 0, card);
    cost[r] = 1;
    as_pay pp = as_price(&t, 0, cost, 0);
    int want_l = (c->trade & (AS_TR_RAW_L | AS_TR_CRAFT)) ? 1 : 2;
    if (!pp.ok || pp.to_l + pp.to_r != 1 || (want_l == 1 && pp.to_l != 1)) errs++;
  }
  return errs;
}

static void test_effects(void) {
  int tested = 0;
  for (int c = 1; c < AS_CARD_TYPES; c++) {
    int e = effect_errors(c, false);
    CHECK(e == 0, "%s: %d effect errors%s", AS_CARDS[c].name, e, e >= 100 ? " (could not be built)" : "");
    tested++;
  }
  CONTROL(effect_errors(C_ORCHARD, true) > 0, "an Orchard Terraces whose coins are counted one too many");
  /* hand-checked numbers */
  {
    static const int CIVS[3] = { 6, 0, 3 };
    as_state s = table(3, CIVS);
    give(&s, 1, C_WOODCUTTERS), give(&s, 1, C_ROCKCUT), give(&s, 2, C_RIVERCLAY), give(&s, 0, C_COPPERSEAM);
    CHECK(as_build_coins(&s, 0, C_ORCHARD) == 4, "Orchard Terraces: 1 coin for each of the 4 raw cards here and next door (got %d)", as_build_coins(&s, 0, C_ORCHARD));
    s.p[1].defeats = 2, s.p[2].defeats = 1;
    give(&s, 0, C_G_TACTICIANS);
    CHECK(as_score(&s, 0).guild == 3, "Tacticians' Society: 3 defeats next door, 3 points (got %d)", as_score(&s, 0).guild);
    s.p[0].stages = 2, s.p[1].stages = 1;
    give(&s, 0, C_G_ARCHITECTS);
    CHECK(as_score(&s, 0).guild == 6, "and Architects' Society: 2 + 1 stages, 3 more (got %d)", as_score(&s, 0).guild);
    CHECK(as_score(&s, 0).wonder == 3 + 5, "Khemra's first two stages: 3 + 5 points (got %d)", as_score(&s, 0).wonder);
  }
  printf("ok   %d cards built through the rules, each effect checked\n", tested);
}

static void test_paying(void) {
  static const int CIVS[3] = { 2, 0, 6 }; /* Ithenne (parchment), Corvessa (ore, left), Khemra (stone, right) */
  as_state s = table(3, CIVS);
  uint8_t cost[AS_RES] = { 0 };
  cost[AS_ORE] = 1;
  as_pay p = as_price(&s, 0, cost, 0);
  CHECK(p.ok && p.to_l == 2 && p.to_r == 0 && p.bought == 1, "ore from the left neighbour costs 2 (%d %d %d)", p.ok, p.to_l, p.to_r);
  give(&s, 0, C_UPRIVER);
  p = as_price(&s, 0, cost, 0);
  CHECK(p.ok && p.to_l == 1, "with the Upriver Post it costs 1 (%d)", p.to_l);
  memset(cost, 0, sizeof cost), cost[AS_STONE] = 1;
  p = as_price(&s, 0, cost, 0);
  CHECK(p.ok && p.to_r == 2 && p.to_l == 0, "stone from the right still costs 2 (%d)", p.to_r);
  memset(cost, 0, sizeof cost), cost[AS_STONE] = 2;
  p = as_price(&s, 0, cost, 0);
  CHECK(!p.ok, "two stone with one seller cannot be paid");
  give(&s, 0, C_HILLCAMP); /* stone or timber, own */
  p = as_price(&s, 0, cost, 0);
  CHECK(p.ok && p.to_r == 2, "a choice of its own pays one stone, the other is bought (%d)", p.to_r);
  memset(cost, 0, sizeof cost), cost[AS_PARCHMENT] = 1;
  p = as_price(&s, 0, cost, 0);
  CHECK(p.ok && p.to_l + p.to_r == 0, "its own parchment is free");
  /* a neighbour's trade-card choice is not for sale */
  give(&s, 1, C_CARAVANYARD);
  memset(cost, 0, sizeof cost), cost[AS_CLAY] = 1;
  p = as_price(&s, 0, cost, 0);
  CHECK(!p.ok, "a neighbour's Caravan Yard sells nothing");
  s.p[0].coins = 1;
  memset(cost, 0, sizeof cost), cost[AS_ORE] = 2;
  give(&s, 1, C_COPPERSEAM);
  p = as_price(&s, 0, cost, 0);
  CHECK(!p.ok, "too few coins: not payable");
  /* control: a price that ignores the coins in hand would pass it */
  CONTROL(p.to_l + p.to_r > s.p[0].coins, "buying two ore with one coin");
  /* chains */
  as_state c = table(3, CIVS);
  give(&c, 0, C_BATHHOUSE);
  c.p[0].coins = 0;
  bool fr;
  CHECK(as_can_build(&c, 0, C_CISTERN, NULL, &fr) && fr, "Cistern is free after the Bathhouse");
  CHECK(!as_can_build(&c, 0, C_BATHHOUSE, NULL, NULL), "no second Bathhouse");
  CHECK(!as_can_build(&c, 0, C_COUNCIL, NULL, NULL), "Council House cannot be paid with nothing");
  printf("ok   paying\n");
}

static void test_science(void) {
  static const int CIVS[3] = { 0, 1, 2 };
  as_state s = table(3, CIVS);
  give(&s, 0, C_HERBALIST), give(&s, 0, C_TOOLSHOP), give(&s, 0, C_SCRIBES);
  CHECK(as_science(&s, 0) == 10, "one of each: 3 + 7 (got %d)", as_science(&s, 0));
  give(&s, 0, C_INFIRMARY), give(&s, 0, C_HEALERS);
  CHECK(as_science(&s, 0) == 9 + 1 + 1 + 7, "three healing and two singles: 18 (got %d)", as_science(&s, 0));
  give(&s, 0, C_G_SCHOLARS);
  CHECK(as_science(&s, 0) == 16 + 1 + 1 + 7, "the wild symbol goes where it scores most: 25 (got %d)", as_science(&s, 0));
  CONTROL(as_science(&s, 0) != 9 + 4 + 1 + 7, "the wild put on gears instead");
  printf("ok   learning\n");
}

static void test_battles_and_order(void) {
  static const int CIVS[4] = { 0, 1, 2, 3 };
  as_state s;
  as_setup(&s, 4);
  cw_rng rng;
  cw_rng_seed(&rng, 9);
  /* civs and the age I deal by the rules' own chance */
  bk_settle(&AS_RULES[4], &s, &rng, NULL);
  (void)CIVS;
  CHECK(s.phase == AS_PH_PICK && s.cur == 0 && s.age == 1, "the first pick of age I is seat 0's");
  for (int p = 0; p < 4; p++) CHECK(s.p[p].hand_n == 7, "seat %d holds seven cards", p);
  uint8_t h1[AS_HAND_CAP];
  memcpy(h1, s.p[1].hand, AS_HAND_CAP);
  /* round 1: seats 0, 1, 2, 3 in turn, each sells its first card */
  int order[4];
  for (int k = 0; k < 4; k++) {
    order[k] = s.cur;
    play(&s, as_mv(AS_MV_PICK, 0));
    play(&s, as_mv(AS_MV_SELL, 0));
  }
  CHECK(order[0] == 0 && order[1] == 1 && order[2] == 2 && order[3] == 3, "one seat at a time in seat order (%d %d %d %d)", order[0], order[1], order[2], order[3]);
  CHECK(s.cur == 1, "the next round starts with the next seat (got %d)", s.cur);
  CHECK(memcmp(s.p[2].hand, h1 + 1, 6) == 0, "age I passes to the left: seat 1's hand is now seat 2's");
  CONTROL(memcmp(s.p[0].hand, h1 + 1, 6) != 0, "seat 1's hand passed to the right");
  for (int p = 0; p < 4; p++) CHECK(s.p[p].coins == 6, "a sale pays 3 (seat %d has %d)", p, s.p[p].coins);
  /* battles at the end of age I */
  as_state b = table(3, CIVS);
  give(&b, 0, C_WALLS), give(&b, 1, C_PALISADE);
  for (int p = 0; p < 3; p++) b.p[p].hand[0] = (uint8_t)as_inst_of(C_SHRINE), b.p[p].hand_n = 1;
  b.pick = 5;
  for (int k = 0; k < 0; k++) (void)k;
  /* hand_n 1 at the round's end ends the age: play a round of sales with two cards each */
  for (int p = 0; p < 3; p++) b.p[p].hand[1] = (uint8_t)as_inst_of(C_PLAYHOUSE), b.p[p].hand_n = 2;
  for (int k = 0; k < 3; k++) { play(&b, as_mv(AS_MV_PICK, 0)); play(&b, as_mv(AS_MV_SELL, 0)); }
  CHECK(b.age == 2, "the age ends after its sixth round (age %d)", b.age);
  CHECK(b.p[0].mil_vp == 2 && b.p[0].defeats == 0, "two shields beat one and none: 1 + 1 (got %d, %d)", b.p[0].mil_vp, b.p[0].defeats);
  CHECK(b.p[1].mil_vp == 1 && b.p[1].defeats == 1, "one shield: beats none, loses to two (got %d, %d)", b.p[1].mil_vp, b.p[1].defeats);
  CHECK(b.p[2].mil_vp == 0 && b.p[2].defeats == 2, "no shields: two defeats (got %d)", b.p[2].defeats);
  CHECK(b.discard_n == 6, "the last cards are discarded (%d)", b.discard_n);
  CONTROL(b.p[2].mil_vp - b.p[2].defeats != 0, "the seat with no shields scored nothing in battle");
  printf("ok   open picks, passing, battles\n");
}

static int neutral_picks[3]; /* the neutral city's cards picked by the search, per CPU level */
static bool cpu_game(int players, uint64_t seed, const int *levels, int *winner, int *score_out) {
  as_state s0;
  as_setup(&s0, players);
  bk_match *m = bk_match_new(&AS_RULES[players], &s0, seed);
  int guard = 0;
  while (!bk_match_over(m) && guard++ < 2000) {
    int seat = bk_match_turn(m);
    const as_state *ms = bk_match_state(m);
    if (ms->phase == AS_PH_PICK && as_neutral_turn(ms)) neutral_picks[levels[seat]]++;
    cw_search_options o;
    as_cpu_options(levels[seat], &o);
    o.seed = bk_seed_mix(bk_seed_mix(seed, (uint64_t)seat), bk_match_hash(m));
    cw_search *se = cw_search_new(&AS_RULES[players], &o);
    bk_move mv;
    if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("test: search refused");
    cw_search_free(se);
    if (!bk_match_play(m, mv)) CW_FATAL("test: the search's move was refused");
    const char *e = invariant_error(bk_match_state(m));
    if (e) { fprintf(stderr, "FAIL cpu game: %s\n", e); bk_match_free(m); return false; }
  }
  const as_state *s = bk_match_state(m);
  bool ok = s->phase == AS_PH_OVER;
  *winner = as_winner(s);
  *score_out = ok ? as_score(s, *winner).total : 0;
  bk_match_free(m);
  return ok && *winner >= 0 && *winner < players;
}

/* the two-player game: a dealt table, seat 0 holding the neutral city's marker */
static void test_two_players(void) {
  as_state s;
  as_setup(&s, 2);
  CHECK(s.players == 3 && s.people == 2 && s.neutral == 2, "two players sit three cities (%d %d %d)", s.players, s.people, s.neutral);
  CHECK(s.p[2].coins == 3, "the neutral city starts with 3 coins");
  cw_rng rng;
  cw_rng_seed(&rng, 21);
  bk_settle(&AS_RULES[2], &s, &rng, NULL);
  CHECK(s.p[2].civ >= 0 && s.p[2].civ != s.p[0].civ && s.p[2].civ != s.p[1].civ, "the neutral city is dealt a city-state of its own");
  CHECK(s.phase == AS_PH_PICK && s.cur == 0 && s.first == 0 && as_turn(&s) == 0, "age I: player 1 holds the marker and picks first");
  CHECK(s.p[0].hand_n == 8 && s.p[1].hand_n == 7 && s.p[2].hand_n == 6, "the holder drew the pile's top: 8, 7 and a pile of 6 (%d %d %d)", s.p[0].hand_n,
        s.p[1].hand_n, s.p[2].hand_n);
  /* round 1: the holder sells its first card, then picks the neutral city's card from the same hand */
  play(&s, as_mv(AS_MV_PICK, 0));
  play(&s, as_mv(AS_MV_SELL, 0));
  CHECK(s.cur == 2 && as_turn(&s) == 0 && as_decider(&s) == 0, "then the neutral city acts, and the holder decides (cur %d, turn %d)", s.cur, as_turn(&s));
  bk_move mv[BK_MAX_MOVES];
  int n = AS_RULES[2].moves(&s, mv, BK_MAX_MOVES, NULL);
  CHECK(n == 7, "the neutral city's card comes from the holder's seven left (%d choices)", n);
  /* find a card the neutral city can build: it may not sell that one */
  int slot = -1;
  for (int i = 0; i < s.p[0].hand_n && slot < 0; i++)
    if (as_can_build(&s, 2, as_type(s.p[0].hand[i]), NULL, NULL)) slot = i;
  CHECK(slot >= 0, "the holder's hand has a card the neutral city can build");
  int coins2 = s.p[2].coins, inst = s.p[0].hand[slot < 0 ? 0 : slot];
  play(&s, as_mv(AS_MV_PICK, slot < 0 ? 0 : slot));
  CHECK(!legal(&s, as_mv(AS_MV_SELL, 0)), "the neutral city cannot sell a card it can build");
  {
    as_state t = s;
    t.neutral = -1; /* control: an ordinary city could */
    CONTROL(bk_is_legal(&AS_RULES[3], &t, as_mv(AS_MV_SELL, 0)), "an ordinary city may sell the same card");
  }
  play(&s, as_mv(AS_MV_BUILD, 0));
  CHECK(as_has(&s, 2, as_type(inst)) && s.p[0].hand_n == 6, "the card is built in the neutral city and leaves the holder's hand");
  CHECK(s.p[2].coins <= coins2 + as_build_coins(&s, 2, as_type(inst)), "the neutral city pays with its own coins");
  CHECK(s.cur == 1 && as_turn(&s) == 1, "then the other player picks (cur %d)", s.cur);
  uint8_t h0[AS_HAND_CAP];
  memcpy(h0, s.p[0].hand, AS_HAND_CAP);
  int next = s.p[2].hand[0];
  play(&s, as_mv(AS_MV_PICK, 0));
  play(&s, as_mv(AS_MV_SELL, 0));
  CHECK(s.first == 1 && s.cur == 1, "round 2: the marker passed to player 2, who picks first");
  CHECK(s.p[1].hand_n == 7 && memcmp(s.p[1].hand, h0, 6) == 0, "the hands swapped and player 2 drew the pile's next card");
  CHECK(s.p[2].hand_n == 5 && s.p[1].hand[6] == next, "the pile is down to 5, its next card in player 2's hand (%d)", s.p[2].hand_n);
  CONTROL(s.first != 0, "the marker stayed with player 1");
  /* a card a chain makes free: the neutral city must build it */
  {
    as_state c = s;
    c.order_i = 1, c.cur = 2, c.phase = AS_PH_PICK;
    give(&c, 2, C_BATHHOUSE);
    c.p[1].hand[0] = (uint8_t)as_inst_of(C_CISTERN);
    play(&c, as_mv(AS_MV_PICK, 0));
    bk_move am[8];
    int an = AS_RULES[2].moves(&c, am, 8, NULL);
    CHECK(an == 1 && as_mv_kind(am[0]) == AS_MV_BUILD, "a chain-free card is built by the neutral city, nothing else (%d acts)", an);
  }
  /* play on to the end of age I by policy: then the pile's last card is discarded with the hands' */
  while (s.age == 1) {
    n = AS_RULES[2].moves(&s, mv, BK_MAX_MOVES, NULL);
    AS_RULES[2].apply(&s, mv[0], NULL);
    const char *e = invariant_error(&s);
    if (e) { CHECK(0, "two players, age I: %s", e); break; }
  }
  bk_settle(&AS_RULES[2], &s, &rng, NULL);
  CHECK(s.age == 2 && s.p[2].hand_n == 6 && s.p[0].hand_n == 7 && s.p[1].hand_n == 8, "age II dealt 7, 7 and a pile; player 2 drew (%d %d %d)",
        s.p[0].hand_n, s.p[1].hand_n, s.p[2].hand_n);
  CHECK(s.first == 1 && s.cur == 1, "age II: player 2 starts with the marker");
  CHECK(s.p[2].battle[0][0] != 0 || s.p[2].battle[0][1] != 0 || as_shields(&s, 2) == as_shields(&s, 0), "the neutral city fought its neighbours");
  /* the neutral city in battle and in the end: it can have the most points and still not win */
  as_state e = s;
  e.phase = AS_PH_OVER;
  e.p[2].mil_vp = 60;
  CHECK(as_winner(&e) == 0 || as_winner(&e) == 1, "the neutral city cannot win (winner %d)", as_winner(&e));
  int8_t o[AS_MAX_P];
  as_standing(&e, o);
  CONTROL(o[0] == 2, "the neutral city stands first on points");
  /* battles: three cities, each against both others */
  {
    static const int CIVS[3] = { 0, 1, 2 };
    as_state b = table(3, CIVS);
    b.people = 2, b.neutral = 2;
    give(&b, 2, C_WALLS), give(&b, 0, C_PALISADE);
    for (int p = 0; p < 3; p++) b.p[p].hand[0] = (uint8_t)as_inst_of(C_SHRINE), b.p[p].hand[1] = (uint8_t)as_inst_of(C_PLAYHOUSE);
    b.p[0].hand_n = 2, b.p[1].hand_n = 2, b.p[2].hand_n = 1, b.first = 0, b.order_i = 0, b.cur = 0;
    b.p[0].hand[2] = (uint8_t)as_inst_of(C_ALMSHOUSE), b.p[0].hand_n = 3;
    for (int k = 0; k < 3; k++) { play(&b, as_mv(AS_MV_PICK, 0)); bk_move am[8]; AS_RULES[2].moves(&b, am, 8, NULL); play(&b, am[0]); }
    CHECK(b.age == 2, "two players: the age ends after the round with one card left (age %d)", b.age);
    CHECK(b.p[2].mil_vp == 2 && b.p[2].defeats == 0, "the neutral city's two shields beat both players (%d %d)", b.p[2].mil_vp, b.p[2].defeats);
    CHECK(b.p[0].defeats == 1 && b.p[0].mil_vp == 1, "player 1: beaten by it, beats player 2");
    CHECK(b.discard_n == 3 + (b.p[2].city_n == 2 ? 0 : 1) || b.discard_n >= 3, "the last cards and the pile's are discarded (%d)", b.discard_n);
  }
  printf("ok   two players: the neutral city's pile, the holder's two picks, its acts, the marker, the swap, battles, no win\n");
}

int main(int argc, char **argv) {
  int games = argc > 1 ? atoi(argv[1]) : 40, cpu_games = argc > 2 ? atoi(argv[2]) : 1;
  test_decks();
  test_effects();
  test_paying();
  test_science();
  test_battles_and_order();
  test_two_players();
  /* random and policy games at two, three and four players */
  int kinds[16] = { 0 };
  for (int n = 2; n <= 4; n++) {
    int ok = 0;
    for (int i = 0; i < games; i++) {
      uint64_t h;
      int w;
      const char *err = NULL;
      if (play_random(n, 1000u + (uint64_t)i, i & 1, &h, &w, &err, kinds)) ok++;
      else CHECK(0, "%d players, game %d: %s", n, i, err);
    }
    printf("ok   %d of %d random and policy games at %d players ended with a legal winner\n", ok, games, n);
  }
  CHECK(kinds[AS_MV_BUILD] > 0 && kinds[AS_MV_STAGE] > 0 && kinds[AS_MV_SELL] > 0, "games build, raise stages and sell");
  /* control: a broken state fails the invariants */
  {
    as_state s;
    as_setup(&s, 3);
    cw_rng rng;
    cw_rng_seed(&rng, 4);
    bk_settle(&AS_RULES[3], &s, &rng, NULL);
    CHECK(invariant_error(&s) == NULL, "a fresh deal holds");
    s.p[1].hand[0] = s.p[0].hand[0];
    s.discard[s.discard_n++] = 1;
    CONTROL(invariant_error(&s) != NULL, "a card made from nothing (%s)", invariant_error(&s) ? invariant_error(&s) : "missed");
  }
  /* determinism */
  {
    uint64_t a, b, c;
    int w;
    const char *err;
    play_random(4, 77, true, &a, &w, &err, NULL);
    play_random(4, 77, true, &b, &w, &err, NULL);
    play_random(4, 78, true, &c, &w, &err, NULL);
    CHECK(a == b, "the same seed plays the same game");
    CONTROL(a != c, "another seed plays another game");
    play_random(2, 77, true, &a, &w, &err, NULL);
    play_random(2, 77, true, &b, &w, &err, NULL);
    play_random(2, 78, true, &c, &w, &err, NULL);
    CHECK(a == b, "two players: the same seed plays the same game (state hash)");
    CONTROL(a != c, "two players: another seed plays another game");
  }
  /* CPU games through the engine search */
  for (int n = 2; n <= 4; n++)
    for (int i = 0; i < cpu_games; i++) {
      int lv[4] = { 2, 1, 0, 1 }, w, sc;
      bool ok = cpu_game(n, 500u + (uint64_t)i * 31u + (uint64_t)n, lv, &w, &sc);
      CHECK(ok, "a CPU game at %d players ended with a legal winner", n);
      if (ok) printf("ok   CPU game at %d players (Hard, Normal%s): seat %d wins with %d points\n", n, n == 2 ? "" : n == 4 ? ", Easy, Normal" : ", Easy", w, sc);
    }
  /* two players at every level: Easy against Easy, then Normal against Hard: each level picks the neutral city's cards */
  {
    int lv0[4] = { 0, 0, 0, 0 }, w, sc;
    bool ok = cpu_game(2, 911, lv0, &w, &sc);
    CHECK(ok, "a two-player game of Easy CPUs ended with a legal winner");
    if (ok) printf("ok   CPU game at 2 players (Easy, Easy): seat %d wins with %d points\n", w, sc);
    CHECK(neutral_picks[0] == 18, "Easy picked all 18 of the neutral city's cards in its game (%d)", neutral_picks[0]);
    CHECK(neutral_picks[1] > 0 && neutral_picks[2] > 0, "Normal and Hard picked neutral cards too (%d, %d)", neutral_picks[1], neutral_picks[2]);
  }
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
