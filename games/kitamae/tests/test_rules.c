/* Kitamae rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   kitamae_test_rules [games-per-count]   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const ki_state *s) {
  if (s->phase == KI_PH_SETUP) return NULL;
  int seen[KI_NLINK];
  for (int l = 0; l < KI_NLINK; l++) seen[l] = 0;
  for (int q = 0; q < s->players; q++) {
    const ki_player *p = &s->p[q];
    if (p->money < 0) return "negative coins";
    int houses = 0;
    for (int t = 0; t < KI_NTOWN; t++) houses += ki_has_house(s, t, q);
    if (houses != p->houses) return "houses miscounted";
    if (p->houses > KI_MAX_HOUSES) return "more than fifteen houses";
    if (ki_has_house(s, KI_CAPITAL, q)) return "a house in the capital";
    for (int g = 0; g < KI_GOODS; g++)
      if (p->goods[g] < 0) return "negative goods";
    if (ki_store_used(s, q) > KI_STORE) return "an overfull storehouse";
    for (int i = 0; i < KI_TRAVELLERS; i++) {
      int l = p->loc[i];
      if (l == KI_LOC_STORE) continue;
      if (l >= KI_LOC_TOWN) {
        int t = l - KI_LOC_TOWN;
        if (t < 0 || t >= KI_NTOWN) return "a traveller in no town";
        continue;
      }
      if (l < 0 || l >= KI_NLINK) return "a traveller nowhere";
      if (KI_LINKS[l].sea != (i >= 3)) return "a porter at sea or a boat on a road";
      if (seen[l]++) return "two travellers on one link";
    }
  }
  for (int t = 1; t < KI_NTOWN; t++)
    if (s->good[t] < 0 || s->good[t] >= KI_GOODS) return "a town without a good";
  int inmarket = 0;
  for (int k = 0; k < KI_MARKET; k++) {
    int c = s->market[k];
    if (c < 0) continue;
    inmarket++;
    if (s->where[c] != KI_W_MARKET + k) return "a market card that thinks it is elsewhere";
  }
  for (int c = 0; c < KI_NCARD; c++) {
    int w = s->where[c];
    if (w >= KI_W_MARKET && w < KI_W_MARKET + KI_MARKET && s->market[w - KI_W_MARKET] != c) return "a card in a market slot that holds another";
    if (w >= KI_W_HAND + s->players && w < KI_W_HAND + 10) return "a card in an absent hand";
  }
  /* the market keeps its cards to the left */
  for (int k = 1; k < KI_MARKET; k++)
    if (s->market[k] >= 0 && s->market[k - 1] < 0) return "a gap in the market";
  if (s->refill == 0 && ki_deck_left(s) > 0 && inmarket < KI_MARKET) return "a market not refilled";
  if (s->phase != KI_PH_OVER && (s->cur < 0 || s->cur >= s->players)) return "no one to move";
  if (s->phase == KI_PH_DROP && (s->lifted < 0 || s->p[s->cur].loc[s->lifted] == KI_LOC_STORE)) return "a drop with nothing lifted";
  if (s->chief < 0 || s->chief >= s->players) return "the chief's seal with no one";
  return NULL;
}

static void settle(ki_state *s, cw_rng *rng) { bk_settle(&KI_RULES[s->players], s, rng, NULL); }

/* one game: every move from the full list, picked at random (policy: by the heuristic half the time) */
static bool play_random(int players, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, int *turns, const char **err) {
  ki_state s;
  ki_setup(&s, players);
  const bk_game *g = &KI_RULES[players];
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  bk_move mv[BK_MAX_MOVES];
  for (int step = 0; step < 60000; step++) {
    settle(&s, &rng);
    const char *e = invariant_error(&s);
    if (e) { *err = e; return false; }
    if (s.phase == KI_PH_OVER) break;
    int n = g->moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { *err = "no moves at a live state"; return false; }
    int pick = cw_rng_int(&rng, 0, n - 1);
    if (policy && cw_rng_int(&rng, 0, 1)) {
      float bv = -1e30f;
      for (int i = 0; i < n; i++) { float v = ki_move_value(&s, mv[i]) + cw_rng_float(&rng); if (v > bv) bv = v, pick = i; }
    }
    g->apply(&s, mv[pick], NULL);
  }
  if (s.phase != KI_PH_OVER) { *err = "the game did not end"; return false; }
  *winner = ki_winner(&s);
  *hash_out = ki_hash(&s);
  *turns = s.turns;
  if (*winner < 0 || *winner >= players) { *err = "no legal winner"; return false; }
  if (s.bonus < 0 && s.turns < s.rounds * players) { *err = "the game ended early without the bonus card going to anyone"; return false; }
  if (s.turns > s.rounds * players + players) { *err = "the game ran past its last round"; return false; }
  return true;
}

/* a set board: every town's good from a seeded setup, the market filled, the first turn */
static ki_state fresh(int players, uint64_t seed) {
  ki_state s;
  ki_setup(&s, players);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  settle(&s, &rng);
  return s;
}
static bool legal(const ki_state *s, bk_move m) { return bk_is_legal(&KI_RULES[s->players], s, m); }
static void play(ki_state *s, bk_move m) {
  if (!legal(s, m)) { char b[96]; ki_move_label(s, m, b, sizeof b, NULL); fprintf(stderr, "FAIL scripted move not legal: %s (phase %d)\n", b, s->phase); exit(1); }
  KI_RULES[s->players].apply(s, m, NULL);
}
/* a card of a type in the seat's hand (or -1) */
static int in_hand(const ki_state *s, int seat, int type) {
  for (int c = 0; c < KI_NCARD; c++)
    if (s->where[c] == KI_W_HAND + seat && KI_CARD[c].type == type) return c;
  return -1;
}
/* give the seat a market card of a type straight into the hand (a scripted test's shortcut) */
static int give(ki_state *s, int seat, int type, int tier_min) {
  for (int c = KI_MAX_P * KI_START_CARDS; c < KI_NCARD; c++)
    if (KI_CARD[c].type == type && KI_CARD[c].tier >= tier_min && (s->where[c] == KI_W_DECK || s->where[c] == KI_W_GONE)) { s->where[c] = (int8_t)(KI_W_HAND + seat); return c; }
  /* from the market: a deck card takes its slot */
  for (int c = KI_MAX_P * KI_START_CARDS; c < KI_NCARD; c++)
    if (KI_CARD[c].type == type && s->where[c] >= KI_W_MARKET && s->where[c] < KI_W_MARKET + KI_MARKET) {
      int k = s->where[c] - KI_W_MARKET;
      for (int d = KI_MAX_P * KI_START_CARDS; d < KI_NCARD; d++)
        if (s->where[d] == KI_W_DECK) { s->market[k] = (int8_t)d; s->where[d] = (int8_t)(KI_W_MARKET + k); s->where[c] = (int8_t)(KI_W_HAND + seat); return c; }
    }
  fprintf(stderr, "FAIL no card of type %d to give\n", type);
  exit(1);
}
static int link_between(int a, int b) {
  for (int l = 0; l < KI_NLINK; l++)
    if ((KI_LINKS[l].a == a && KI_LINKS[l].b == b) || (KI_LINKS[l].a == b && KI_LINKS[l].b == a)) return l;
  return -1;
}
static int town(const char *name) {
  for (int t = 0; t < KI_NTOWN; t++)
    if (!strcmp(KI_TOWNS[t].name, name)) return t;
  fprintf(stderr, "FAIL no town %s\n", name);
  exit(1);
}

/* every card's rule words (the tooltips read them): there, with its numbers from the rules' table, and short enough
 * that the rule and the patron's scoring fit the tooltip's lines (cut at 108 characters, six lines) */
static int tip_lines(const char *w) {
  int n = 0;
  size_t len = strlen(w);
  for (size_t at = 0; at < len; n++) {
    size_t cut = len - at;
    const char *s = w + at;
    if (cut > 108) {
      cut = 0;
      for (size_t i = 40; i < 108; i++)
        if ((s[i] == '.' || s[i] == ';' || s[i] == ':' || s[i] == ',' || s[i] == ')') && s[i + 1] == ' ') cut = i + 1;
      if (cut == 0) { cut = 108; while (cut > 0 && s[cut] != ' ') cut--; }
    }
    at += cut;
    while (w[at] == ' ') at++;
  }
  return n;
}
static void test_card_words(void) {
  char w[512], p[200], num[16];
  for (int c = 0; c < KI_NCARD; c++) {
    ki_card_words(c, w, sizeof w);
    ki_patron_words(c, p, sizeof p);
    char pl[260];
    snprintf(pl, sizeof pl, "%s patron: %s", KI_PATRON_NAMES[KI_CARD[c].patron], p);
    CHECK(strlen(w) > 40 && strlen(w) < sizeof w - 1 && strlen(p) > 20, "card %d has its rule in words (%zu, %zu)", c, strlen(w), strlen(p));
    CHECK(tip_lines(w) + tip_lines(pl) <= 6, "card %d's rule and patron fit six tooltip lines (%d + %d)", c, tip_lines(w), tip_lines(pl));
    if (KI_CARD[c].type == KI_C_MERCHANT) {
      snprintf(num, sizeof num, "Take %d coins", ki_merchant_coins(c));
      CHECK(strstr(w, num) != NULL, "a Merchant's words name its coins (%s)", w);
    }
  }
}

static void test_setup(void) {
  ki_state s = fresh(3, 1);
  CHECK(s.phase == KI_PH_PLAY && s.cur == 0, "setup ends on seat 0 to play (phase %d)", s.phase);
  int cnt[KI_GOODS] = { 0 };
  for (int t = 1; t < KI_NTOWN; t++) cnt[s.good[t]]++;
  CHECK(cnt[0] == 6 && cnt[1] == 6 && cnt[2] == 6 && cnt[3] == 5 && cnt[4] == 5, "the towns' goods come from the pools (%d %d %d %d %d)", cnt[0], cnt[1], cnt[2], cnt[3], cnt[4]);
  for (int k = 0; k < KI_MARKET; k++) CHECK(s.market[k] >= 0 && KI_CARD[s.market[k]].tier == 1, "the first market is tier-one cards");
  int8_t h[KI_NCARD];
  CHECK(ki_hand(&s, 0, h) == 7 && ki_hand(&s, 2, h) == 7, "seven cards each");
  CHECK(s.p[0].money == 5 && s.p[2].money == 7, "coins by seat (%d, %d)", s.p[0].money, s.p[2].money);
  CHECK(ki_on_board(&s, 0) == 2 && ki_store_used(&s, 0) == 10, "two travellers in Osaka, four in store with six goods (%d, %d)", ki_on_board(&s, 0), ki_store_used(&s, 0));
  CHECK(s.chief == 2, "the last seat holds the chief's seal");
  for (int p = 0; p < KI_NPROV; p++) {
    int best = 0;
    for (int t = 1; t < KI_NTOWN; t++) if (KI_TOWNS[t].prov == p && s.good[t] > best) best = s.good[t];
    CHECK(s.prov_bonus[p] == best && s.prov_up[p], "province %d's seal shows its best good, up", p);
  }
  ki_state o = fresh(3, 2);
  CONTROL(memcmp(o.good, s.good, sizeof s.good) != 0, "another seed deals the towns' goods differently");
}

/* Builder: steps, passing over taken links, building costs */
static void test_builder(void) {
  ki_state s = fresh(2, 3);
  int osaka = KI_CAPITAL, kyoto = town("Kyoto"), himeji = town("Himeji");
  int l_ok = link_between(osaka, kyoto), l_fh = link_between(kyoto, town("Fukui"));
  CHECK(l_ok >= 0 && l_fh >= 0, "the roads exist");
  /* seat 1's porter sits on Osaka-Kyoto: seat 0 passes over it for free */
  s.p[1].loc[0] = (int8_t)l_ok;
  CHECK(ki_steps_to(&s, 0, 0, l_fh) == 1, "a taken road is passed over for free (%d steps)", ki_steps_to(&s, 0, 0, l_fh));
  CHECK(ki_steps_to(&s, 0, 0, l_ok) == -1, "a taken road is never a place to stop");
  CHECK(ki_steps_to(&s, 0, 3, l_fh) == -1, "a boat never takes a road");
  CONTROL(ki_steps_to(&s, 0, 0, l_ok) != 1, "stopping on a taken road is refused");
  int c = in_hand(&s, 0, KI_C_BUILDER);
  int money0 = s.p[0].money;
  play(&s, ki_mv(KI_MV_PLAY, c, 0));
  CHECK(s.phase == KI_PH_MOVE && s.mp == 2, "the Builder gives one step per traveller on the board (%d)", s.mp);
  play(&s, ki_mv(KI_MV_LIFT, 0, 0));
  play(&s, ki_mv(KI_MV_DROP, l_fh, 0));
  CHECK(s.mp == 1 && s.p[0].loc[0] == l_fh, "the porter walks to Kyoto-Fukui for one step");
  play(&s, ki_mv(KI_MV_BUILDNOW, 0, 0));
  int goods[KI_GOODS], fukui = town("Fukui");
  int cost = ki_build_cost(&s, kyoto, goods);
  CHECK(cost == KI_BASE[s.good[kyoto]], "the first house costs the base (%d)", cost);
  CHECK(legal(&s, ki_mv(KI_MV_BUILD, kyoto, 0)) == (s.p[0].money >= cost && s.p[0].goods[KI_TIMBER] >= 1), "a town at the end of the road may be built in");
  CHECK(!legal(&s, ki_mv(KI_MV_BUILD, himeji, 0)), "a town no traveller stands next to may not");
  /* make sure there is enough to build both ends, then build */
  s.p[0].money = 40;
  for (int g = 0; g < KI_GOODS; g++) s.p[0].goods[g] = 2;
  s.house[fukui] |= 2, s.p[1].houses++;
  int cf = ki_build_cost(&s, fukui, goods);
  CHECK(cf == 2 * KI_BASE[s.good[fukui]], "a town with one house already costs twice the base (%d)", cf);
  CHECK(goods[KI_TIMBER] == (s.good[fukui] == KI_TIMBER ? 1 : 1) && (s.good[fukui] == KI_TIMBER ? goods[KI_RICE] == 1 : goods[s.good[fukui]] == 1),
        "a house costs timber and the town's good (rice in a timber town)");
  int before = s.p[0].money;
  play(&s, ki_mv(KI_MV_BUILD, fukui, 0));
  CHECK(s.p[0].money == before - cf && ki_has_house(&s, fukui, 0) && s.p[0].houses == 1, "building pays and places a house");
  CHECK(!legal(&s, ki_mv(KI_MV_BUILD, fukui, 0)), "one house a player a town");
  CONTROL(!legal(&s, ki_mv(KI_MV_BUILD, KI_CAPITAL, 0)), "a house in the capital is refused");
  (void)money0;
}

/* Steward: production, the bonus and the chief's seal, then the coins */
static void test_steward(void) {
  ki_state s = fresh(3, 4);
  int t = town("Matsue"), pr = KI_TOWNS[t].prov;
  s.house[t] |= 1 | 4, s.p[0].houses++, s.p[2].houses++;
  s.cur = 2; /* the chief's seal is with seat 2 */
  for (int q = 0; q < 3; q++) for (int g = 0; g < KI_GOODS; g++) s.p[q].goods[g] = 0;
  int c = in_hand(&s, 2, KI_C_STEWARD);
  play(&s, ki_mv(KI_MV_PLAY, c, 0));
  play(&s, ki_mv(KI_MV_PROD, pr, 0));
  int g = s.good[t], b = s.prov_bonus[pr];
  CHECK(s.p[0].goods[g] == 1, "a house in the province gives its owner the town's good");
  CHECK(s.p[2].goods[g] == 1 + (g == b ? 2 : 0) && (g == b || s.p[2].goods[b] == 2), "the chief takes the bonus twice");
  CHECK(s.chief == 1, "the seal passes to the seat before (%d)", s.chief);
  CHECK(!s.prov_up[pr], "the province's seal turns down");
  CHECK(s.cur == 0, "the turn passes");
  /* seat 0: the coins */
  c = in_hand(&s, 0, KI_C_STEWARD);
  int want = ki_prov_coins(&s), m0 = s.p[0].money;
  CHECK(want == (b <= KI_RICE ? 1 : 2), "coins for every seal down (%d)", want);
  play(&s, ki_mv(KI_MV_PLAY, c, 0));
  CONTROL(!legal(&s, ki_mv(KI_MV_PROD, pr, 0)), "a province whose seal is down cannot make goods");
  play(&s, ki_mv(KI_MV_COINS, 0, 0));
  CHECK(s.p[0].money == m0 + want && s.prov_up[pr], "the coins are paid and every seal turns up");
}

/* Merchant: coins, at most two kinds, no buying back what was sold */
static void test_merchant(void) {
  ki_state s = fresh(2, 5);
  int c = in_hand(&s, 0, KI_C_MERCHANT), m0 = s.p[0].money;
  play(&s, ki_mv(KI_MV_PLAY, c, 0));
  CHECK(s.p[0].money == m0 + 3, "a starting Merchant gives 3 coins");
  play(&s, ki_mv(KI_MV_SELL, KI_SILK, 0));
  CHECK(s.p[0].money == m0 + 3 + KI_PRICE[KI_SILK] && s.p[0].goods[KI_SILK] == 0, "silk sells for its price");
  CHECK(!legal(&s, ki_mv(KI_MV_BUY, KI_SILK, 0)), "what was sold is not bought back");
  play(&s, ki_mv(KI_MV_BUY, KI_IRON, 0));
  CHECK(s.p[0].goods[KI_IRON] == 2, "iron bought");
  CONTROL(!legal(&s, ki_mv(KI_MV_SELL, KI_SAKE, 0)), "a third kind of good is refused");
  play(&s, ki_mv(KI_MV_DONE, 0, 0));
  /* a bought Merchant gives 5 */
  ki_state t = fresh(2, 5);
  int mc = give(&t, 0, KI_C_MERCHANT, 1), tm = t.p[0].money;
  play(&t, ki_mv(KI_MV_PLAY, mc, 0));
  CHECK(t.p[0].money == tm + 5, "a bought Merchant gives 5 coins");
  /* the storehouse: nothing bought past twelve */
  ki_state u = fresh(2, 5);
  u.p[0].money = 99;
  u.p[0].goods[KI_TIMBER] = (int8_t)(u.p[0].goods[KI_TIMBER] + ki_store_room(&u, 0));
  play(&u, ki_mv(KI_MV_PLAY, in_hand(&u, 0, KI_C_MERCHANT), 0));
  CHECK(!legal(&u, ki_mv(KI_MV_BUY, KI_RICE, 0)), "a full storehouse buys nothing");
}

/* Envoy: copies the top of another pile, never an Envoy */
static void test_envoy(void) {
  ki_state s = fresh(2, 6);
  CHECK(!legal(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_ENVOY), 0)), "an Envoy with nothing to copy cannot be played");
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_MERCHANT), 0));
  play(&s, ki_mv(KI_MV_DONE, 0, 0));
  int m1 = s.p[1].money;
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 1, KI_C_ENVOY), 0));
  CHECK(s.phase == KI_PH_ENVOY, "the Envoy asks whose card");
  play(&s, ki_mv(KI_MV_COPY, 0, 0));
  CHECK(s.action == KI_C_MERCHANT && s.p[1].money == m1 + 3, "the copy is a Merchant: 3 coins and a trade");
  play(&s, ki_mv(KI_MV_DONE, 0, 0));
  /* seat 0 now: seat 1's top is an Envoy, so no copy */
  CONTROL(!legal(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_ENVOY), 0)), "an Envoy on top cannot be copied");
}

/* Broker and Agent: buying from the market, the slot's extra good, the refill */
static void test_market(void) {
  ki_state s = fresh(2, 7);
  for (int g = 0; g < KI_GOODS; g++) s.p[0].goods[g] = 2;
  int c6 = s.market[6];
  int goods[KI_GOODS];
  ki_card_cost(&s, 6, true, goods);
  int need_silk = KI_CARD[c6].cost[KI_SILK] + 1;
  CHECK(goods[KI_SILK] == need_silk, "slot 7 adds a silk (%d)", goods[KI_SILK]);
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_BROKER), 0));
  int c0 = s.market[0], deck = ki_deck_left(&s);
  bool can0 = legal(&s, ki_mv(KI_MV_CARD, 0, 0));
  CHECK(can0, "the first slot's card can be bought");
  play(&s, ki_mv(KI_MV_CARD, 0, 0));
  CHECK(s.where[c0] == KI_W_HAND + 0, "the card goes to the hand");
  CHECK(s.refill == 1 && ki_turn(&s) == BK_CHANCE, "the market waits on a draw");
  cw_rng rng;
  cw_rng_seed(&rng, 9);
  settle(&s, &rng);
  CHECK(s.market[KI_MARKET - 1] >= 0 && ki_deck_left(&s) == deck - 1, "the market refills from the right");
  CHECK(s.cur == 0 && s.phase == KI_PH_BUYCARD, "a Broker buys a second card");
  play(&s, ki_mv(KI_MV_DONE, 0, 0));
  CHECK(s.cur == 1, "done ends the turn");
  /* the Agent skips the extra */
  ki_state t = fresh(2, 7);
  int ag = give(&t, 0, KI_C_AGENT, 1);
  for (int g = 0; g < KI_GOODS; g++) t.p[0].goods[g] = 0;
  for (int g = 0; g < KI_GOODS; g++) t.p[0].goods[g] = (int8_t)KI_CARD[t.market[6]].cost[g];
  play(&t, ki_mv(KI_MV_PLAY, ag, 0));
  CHECK(legal(&t, ki_mv(KI_MV_CARD, 6, 0)), "the Agent pays only the card's own goods");
  ki_state u = t;
  u.surcharge = 1;
  CONTROL(!bk_is_legal(&KI_RULES[2], &u, ki_mv(KI_MV_CARD, 6, 0)), "with the slot's extra the same goods fall short");
}

/* Magistrate: cards back, a coin each past three, one hire */
static void test_magistrate(void) {
  ki_state s = fresh(2, 8);
  s.p[0].money = 0;
  int8_t ids[KI_NCARD];
  int n = ki_hand(&s, 0, ids);
  for (int i = 0; i < n; i++)
    if (KI_CARD[ids[i]].type != KI_C_MAGISTRATE) s.where[ids[i]] = KI_W_DISCARD + 0, s.order[ids[i]] = (int16_t)(++s.discard_seq);
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_MAGISTRATE), 0));
  CHECK(ki_hand(&s, 0, ids) == 7, "every card back in the hand");
  CHECK(s.p[0].money == 4, "seven cards back give 4 coins (%d)", s.p[0].money);
  CHECK(s.phase == KI_PH_HIRE, "a hire may follow");
  play(&s, ki_mv(KI_MV_HIRE, KI_CAPITAL, 1));
  CHECK(ki_on_board(&s, 0) == 3 && s.cur == 1, "one boat hired into Osaka, and the turn ends");
  CONTROL(s.p[0].goods[KI_RICE] == 1 && s.p[0].goods[KI_IRON] == 0, "the hire took a rice and an iron");
}

/* Settler: several hires, or coins */
static void test_settler(void) {
  ki_state s = fresh(2, 9);
  for (int g = 0; g < KI_GOODS; g++) s.p[0].goods[g] = 2;
  int c = give(&s, 0, KI_C_SETTLER, 1);
  int kyoto = town("Kyoto");
  play(&s, ki_mv(KI_MV_PLAY, c, 0));
  CHECK(!legal(&s, ki_mv(KI_MV_HIRE, kyoto, 0)), "no hire into a town without your house");
  play(&s, ki_mv(KI_MV_HIRE, KI_CAPITAL, 0));
  CHECK(!legal(&s, ki_mv(KI_MV_COINS, 0, 0)), "coins or hires, not both");
  play(&s, ki_mv(KI_MV_HIRE, KI_CAPITAL, 1));
  CHECK(ki_on_board(&s, 0) == 4 && s.cur == 1, "two hired; out of rice and iron the turn ends (on board %d, seat %d)", ki_on_board(&s, 0), s.cur);
  ki_state t = fresh(2, 9);
  c = give(&t, 0, KI_C_SETTLER, 1);
  int m0 = t.p[0].money;
  play(&t, ki_mv(KI_MV_PLAY, c, 0));
  play(&t, ki_mv(KI_MV_COINS, 0, 0));
  CHECK(t.p[0].money == m0 + 5 + 2, "coins: 5 and one per traveller on the board");
  CONTROL(t.p[0].money != m0 + 5, "the travellers' coins are counted");
}

/* the makers: each house in a town of the good makes one */
static void test_makers(void) {
  for (int g = 0; g < KI_GOODS; g++) {
    ki_state s = fresh(2, 10 + (uint64_t)g);
    for (int q = 0; q < KI_GOODS; q++) s.p[0].goods[q] = 0;
    int n = 0;
    for (int t = 1; t < KI_NTOWN && n < 2; t++)
      if (s.good[t] == g) s.house[t] |= 1, s.p[0].houses++, n++;
    int other = -1;
    for (int t = 1; t < KI_NTOWN; t++) if (s.good[t] != g && other < 0) other = t;
    s.house[other] |= 1, s.p[0].houses++;
    int c = give(&s, 0, KI_C_FORESTER + g, 1);
    play(&s, ki_mv(KI_MV_PLAY, c, 0));
    CHECK(s.p[0].goods[g] == n, "the %s maker makes %d (%d)", KI_CTYPE_NAMES[KI_C_FORESTER + g], n, s.p[0].goods[g]);
    int sum = 0;
    for (int q = 0; q < KI_GOODS; q++) sum += s.p[0].goods[q];
    if (g == 0) CONTROL(sum == n, "a house of another good makes nothing");
  }
}

/* scoring by patron */
static void test_score(void) {
  ki_state s = fresh(2, 11);
  int8_t ids[KI_NCARD];
  ki_hand(&s, 0, ids);
  /* the opening hand: Road, Town x2, Province x2, Trade, Coin */
  s.p[0].money = 25;
  for (int g = 0; g < KI_GOODS; g++) s.p[0].goods[g] = 0;
  s.p[0].goods[KI_SILK] = 1; /* 25 + 7 = 32: Coin 3 */
  int t1 = -1, t2 = -1;
  for (int t = 1; t < KI_NTOWN; t++) {
    if (s.good[t] == KI_TIMBER && t1 < 0) t1 = t;
    if (s.good[t] == KI_SILK && t2 < 0) t2 = t;
  }
  s.house[t1] |= 1, s.house[t2] |= 1, s.p[0].houses = 2;
  ki_breakdown b = ki_score(&s, 0);
  int prov = KI_TOWNS[t1].prov == KI_TOWNS[t2].prov ? 1 : 2;
  CHECK(b.patron[KI_P_COIN] == 3, "Coin: 32 in coins and goods is 3 (%d)", b.patron[KI_P_COIN]);
  CHECK(b.patron[KI_P_TOWN] == 2, "Town: one house outside timber towns, two cards (%d)", b.patron[KI_P_TOWN]);
  CHECK(b.patron[KI_P_PROVINCE] == 2 * prov, "Province: two cards (%d)", b.patron[KI_P_PROVINCE]);
  CHECK(b.patron[KI_P_TRADE] == 4, "Trade: two kinds made (%d)", b.patron[KI_P_TRADE]);
  CHECK(b.patron[KI_P_ROAD] == 4, "Road: two travellers on the board (%d)", b.patron[KI_P_ROAD]);
  int f = give(&s, 0, KI_C_FORESTER, 1);
  (void)f;
  CHECK(ki_score(&s, 0).patron[KI_P_CRAFT] == 3, "Craft: a Forester scores 3 for one timber town");
  s.bonus = 0;
  CHECK(ki_score(&s, 0).bonus == KI_BONUS_POINTS, "the bonus card is 7");
  CONTROL(ki_score(&s, 1).bonus == 0, "only its owner has the bonus");
}

/* the end: the fifteenth house, then one turn for each other player */
static void test_end(void) {
  ki_state s = fresh(3, 12);
  int built = 0;
  for (int t = 1; t < KI_NTOWN && built < 14; t++) s.house[t] |= 1, built++;
  s.p[0].houses = 14;
  /* a porter next to a free town, and the means to build there */
  int free_t = -1;
  for (int t = 1; t < KI_NTOWN; t++) if (!ki_has_house(&s, t, 0)) { free_t = t; break; }
  int l = -1;
  for (int k = 0; k < KI_NLINK; k++) if (!KI_LINKS[k].sea && (KI_LINKS[k].a == free_t || KI_LINKS[k].b == free_t)) { l = k; break; }
  if (l < 0) for (int k = 0; k < KI_NLINK; k++) if (KI_LINKS[k].a == free_t || KI_LINKS[k].b == free_t) { l = k; break; }
  s.p[0].loc[KI_LINKS[l].sea ? 3 : 0] = (int8_t)l;
  s.p[0].money = 60;
  for (int g = 0; g < KI_GOODS; g++) s.p[0].goods[g] = 1;
  s.p[0].goods[KI_TIMBER] = 2;
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_BUILDER), 0));
  if (s.phase == KI_PH_MOVE) play(&s, ki_mv(KI_MV_BUILDNOW, 0, 0));
  play(&s, ki_mv(KI_MV_BUILD, free_t, 0));
  CHECK(s.p[0].houses == 15 && s.end_by == 0 && s.bonus == 0, "the fifteenth house ends the game and takes the bonus card");
  CHECK(s.phase != KI_PH_OVER && s.cur == 1, "the others still play");
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 1, KI_C_STEWARD), 0));
  play(&s, ki_mv(KI_MV_COINS, 0, 0));
  CONTROL(s.phase != KI_PH_OVER, "the game is not over before the last seat's turn");
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 2, KI_C_STEWARD), 0));
  play(&s, ki_mv(KI_MV_COINS, 0, 0));
  CHECK(s.phase == KI_PH_OVER && ki_winner(&s) >= 0, "after one turn each the game is over");
}

/* the last round: the game ends after it with no bonus card */
static void test_round_limit(void) {
  ki_state s = fresh(2, 14);
  s.turns = s.rounds * 2 - 2;
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 0, KI_C_STEWARD), 0));
  play(&s, ki_mv(KI_MV_COINS, 0, 0));
  CONTROL(s.phase != KI_PH_OVER, "the game goes on before the last seat's turn of the last round");
  play(&s, ki_mv(KI_MV_PLAY, in_hand(&s, 1, KI_C_STEWARD), 0));
  play(&s, ki_mv(KI_MV_COINS, 0, 0));
  CHECK(s.phase == KI_PH_OVER && s.bonus < 0 && ki_winner(&s) >= 0, "the last round ends the game, no bonus card");
}

/* a full game by the engine's search on every seat (Easy, Normal, Hard mixed) */
static bool cpu_game(int players, uint64_t seed, int *winner, int *turns) {
  ki_state s0;
  ki_setup(&s0, players);
  bk_match *m = bk_match_new(&KI_RULES[players], &s0, seed);
  int lv[KI_MAX_P] = { 0, 1, 2, 1 };
  int decisions = 0;
  while (!bk_match_over(m)) {
    int seat = bk_match_turn(m);
    cw_search_options o;
    ki_cpu_options(lv[seat], &o);
    o.max_nodes = o.max_nodes / 8; /* (the tests run many) */
    o.seed = bk_seed_mix(bk_seed_mix(seed, (uint64_t)seat), bk_match_hash(m));
    cw_search *se = cw_search_new(&KI_CPU_RULES[players], &o);
    bk_move mv;
    if (!cw_search_run(se, bk_match_state(m), &mv)) { cw_search_free(se); bk_match_free(m); return false; }
    cw_search_free(se);
    if (!bk_match_play(m, mv)) { bk_match_free(m); return false; }
    const char *e = invariant_error(bk_match_state(m));
    if (e) { fprintf(stderr, "FAIL cpu game: %s\n", e); bk_match_free(m); return false; }
    if (++decisions > 6000) { bk_match_free(m); return false; }
  }
  *winner = ki_winner(bk_match_state(m));
  *turns = ((const ki_state *)bk_match_state(m))->turns;
  bk_match_free(m);
  return *winner >= 0 && *winner < players;
}

int main(int argc, char **argv) {
  int per = argc > 1 ? atoi(argv[1]) : 20;
  test_setup();
  test_builder();
  test_steward();
  test_merchant();
  test_envoy();
  test_market();
  test_magistrate();
  test_settler();
  test_makers();
  test_score();
  test_end();
  test_round_limit();
  test_card_words();
  /* random and policy games: invariants after every move, a legal winner */
  for (int players = 2; players <= KI_MAX_P; players++) {
    int ok = 0, turns = 0;
    for (int i = 0; i < per; i++) {
      uint64_t h;
      int w, tn;
      const char *err = "";
      bool r = play_random(players, 1000u + (uint64_t)i * 31u + (uint64_t)players, i % 2, &h, &w, &tn, &err);
      CHECK(r, "%d players, game %d: %s", players, i, err);
      ok += r, turns += tn;
    }
    printf("ok   %d random/policy games at %d players (%.1f turns each)\n", ok, players, (double)turns / (per ? per : 1));
  }
  /* determinism */
  {
    uint64_t h1, h2, h3;
    int w, t;
    const char *e;
    play_random(3, 77, true, &h1, &w, &t, &e);
    play_random(3, 77, true, &h2, &w, &t, &e);
    play_random(3, 78, true, &h3, &w, &t, &e);
    CHECK(h1 == h2, "the same seed plays the same game");
    CONTROL(h1 != h3, "another seed plays another game");
  }
  /* the invariant check itself */
  {
    ki_state s = fresh(2, 13);
    s.p[1].loc[0] = s.p[0].loc[0] = 5;
    CONTROL(invariant_error(&s) != NULL, "two travellers on one link are seen");
  }
  /* CPU games */
  for (int players = 2; players <= KI_MAX_P; players++) {
    int w, t;
    bool r = cpu_game(players, 500u + (uint64_t)players, &w, &t);
    CHECK(r, "a CPU game at %d players ends with a legal winner", players);
    if (r) printf("ok   CPU game at %d players: seat %d wins after %d turns\n", players, w, t);
  }
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
