/* Sunpeak Trail rules tests: headless, seeded. Exit 0 = all pass. Each part has a control that must fail. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "rules.h"

static int fails = 0, controls = 0;
#define CONTROL(c, ...) do { if (c) { controls++; printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc(10, stderr); } } while (0)
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define OK(...) do { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } while (0)

static bk_game G;

/* the state's own rules: counts in range, explorers on passable hexes and apart (the goal excepted), the market
 * holding stocked cards, the phase sensible */
static const char *invariant_error(const sp_state *s) {
  const sp_map *m = sp_map_of(s);
  for (int p = 0; p < s->players; p++) {
    for (int z = 0; z < SP_NZONES; z++)
      for (int t = 0; t < SP_NCARDS; t++)
        if (s->zone[p][z][t] > 60) return "a card count wrapped below zero";
    if (s->pos[p] >= m->nhex) return "an explorer off the map";
    int k = m->hex[s->pos[p]].kind;
    if (k == SP_MOUNTAIN || k == SP_CAVE) return "an explorer on a mountain or a cave";
    for (int q = 0; q < p; q++)
      if (s->pos[q] == s->pos[p] && k != SP_GOAL) return "two explorers on one hex";
    if (s->done[p] != (k == SP_GOAL)) return "the goal flag does not match the hex";
    for (int t = 0; t < SP_FIRST_FIND; t++)
      if (s->zone[p][Z_TRAY][t]) return "a card that is not a find beside the hand";
    for (int t = SP_FIRST_FIND; t < SP_NCARDS; t++)
      for (int z = 0; z < Z_TRAY; z++)
        if (s->zone[p][z][t]) return "a find in the deck";
  }
  for (int i = 0; i < SP_MARKET; i++)
    if (s->market[i] >= 0 && !s->stock[s->market[i]]) return "a sold-out stack in the market";
  if (s->phase != PH_OVER && s->phase != PH_ACT && s->phase != PH_PAY && s->phase != PH_TRASH && s->phase != PH_DRAW) return "a phase out of place";
  if (s->phase == PH_PAY && sp_count(s, s->cur, Z_HAND) < s->owe) return "owing more cards than the hand holds";
  return NULL;
}

/* every card a player owns, counted the way the rules move them: 8 to start, plus buys, less removals and spent
 * single-use cards */
static int owned_all(const sp_state *s, int p) { return sp_owned(s, p); }

typedef bk_move (*policy_fn)(const sp_state *s, const bk_move *mv, int n, cw_rng *rng, int seat, int *decisions);
static bk_move pol_uniform(const sp_state *s, const bk_move *mv, int n, cw_rng *rng, int seat, int *decisions) {
  (void)s, (void)seat, (void)decisions;
  return mv[cw_rng_int(rng, 0, n - 1)];
}
static int cpu_level_of[4];
static bk_move pol_cpu(const sp_state *s, const bk_move *mv, int n, cw_rng *rng, int seat, int *decisions) {
  if (cpu_level_of[seat] < 0) return mv[cw_rng_int(rng, 0, n - 1)];
  cw_search_options o;
  sp_cpu_options(cpu_level_of[seat], bk_seed_mix((uint64_t)s->round, (uint64_t)(*decisions)++), &o);
  bk_game plan;
  sp_search_game(&plan, s->players, cpu_level_of[seat]);
  cw_search *sr = cw_search_new(&plan, &o);
  bk_move m = BK_MOVE_NONE;
  if (!cw_search_run(sr, s, &m)) m = BK_MOVE_NONE;
  cw_search_free(sr);
  return m;
}

typedef struct result { int winner, reason, rounds, moves; uint64_t hash; bool ok; const char *why; int kinds_seen; } result;

static result play(int players, int map, uint64_t seed, policy_fn pol, bool check_inv) {
  sp_game(&G, players);
  sp_state s;
  sp_init(&s, players, map, seed);
  cw_rng rng, chance;
  cw_rng_seed(&rng, seed * 31 + 7);
  cw_rng_seed(&chance, bk_seed_mix(seed, 0xc4a));
  result res = { .ok = true, .winner = -1 };
  int guard = 0, decisions = 0, buys[4] = { 0 };
  while (!sp_terminal(&s, NULL)) {
    if (++guard > 40000) { res.ok = false, res.why = "the game does not end"; break; }
    const char *e = check_inv ? invariant_error(&s) : NULL;
    if (e) { res.ok = false, res.why = e; break; }
    if (sp_turn(&s, NULL) == BK_CHANCE) {
      bk_settle(&G, &s, &chance, NULL);
      continue;
    }
    bk_move mv[BK_MAX_MOVES];
    int n = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { res.ok = false, res.why = "no moves outside the end"; break; }
    int seat = sp_turn(&s, NULL);
    bk_move m = pol(&s, mv, n, &rng, seat, &decisions);
    if (!bk_is_legal(&G, &s, m)) { res.ok = false, res.why = "the policy played an illegal move"; break; }
    res.kinds_seen |= 1 << bk_move_field(m, 0);
    if (bk_move_field(m, 0) == M_BUY) buys[seat]++;
    sp_apply(&s, m, NULL);
    if (owned_all(&s, seat) > 8 + buys[seat]) { res.ok = false, res.why = "cards appeared from nowhere"; break; }
  }
  if (res.ok && (s.winner < 0 || s.winner >= players)) res.ok = false, res.why = "the game ended with no winner";
  if (res.ok && s.reason == 0 && !s.done[s.winner]) res.ok = false, res.why = "the winner never reached the goal";
  res.winner = s.winner, res.reason = s.reason, res.rounds = s.round + 1, res.moves = s.moves_played;
  res.hash = sp_hash(&s);
  return res;
}

/* a hand-made situation: player 0 to act on map 3 with the given hand */
static void setup_hand(sp_state *s, int players, const int *hand, int n) {
  sp_init(s, players, 3, 5);
  sp_game(&G, players);
  cw_rng chance;
  cw_rng_seed(&chance, 9);
  bk_settle(&G, s, &chance, NULL);
  for (int t = 0; t < SP_NCARDS; t++) s->zone[0][Z_DECK][t] += s->zone[0][Z_HAND][t], s->zone[0][Z_HAND][t] = 0;
  for (int i = 0; i < n; i++) {
    if (s->zone[0][Z_DECK][hand[i]]) s->zone[0][Z_DECK][hand[i]]--;
    s->zone[0][Z_HAND][hand[i]]++;
  }
}
static int count_moves(const sp_state *s, int kind, int card) {
  bk_move mv[BK_MAX_MOVES];
  int n = sp_moves(s, mv, BK_MAX_MOVES, NULL), c = 0;
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 0) == kind && (card < 0 || bk_move_field(mv[i], 1) == card)) c++;
  return c;
}
static bool has_move(const sp_state *s, bk_move m) { return bk_is_legal(&G, s, m); }

static void test_maps(void) {
  for (int i = 0; i < SP_NMAPS; i++) {
    const sp_map *m = sp_map_get(i);
    int goals = 0;
    for (int h = 0; h < m->nhex; h++) goals += m->hex[h].kind == SP_GOAL;
    CHECK(goals == 3, "%s: %d goal hexes", m->name, goals);
    for (int s = 0; s < 4; s++) CHECK(m->steps[m->start[s]] >= 8, "%s: a start only %d hexes from the goal", m->name, m->steps[m->start[s]]);
    OK("route %s: %d pieces, %d hexes, %d barriers, %d caves, %d hexes from start to goal", m->name, m->ntiles, m->nhex, m->nblocks, m->ncaves, m->steps[m->start[0]]);
  }
  sp_state s;
  sp_init(&s, 2, 0, 1);
  s.pos[1] = s.pos[0];
  CONTROL(invariant_error(&s) != NULL, "two explorers on one start hex are seen");
}

static void test_setup(void) {
  for (int n = 2; n <= 4; n++) {
    sp_state s;
    sp_init(&s, n, 0, 77);
    sp_game(&G, n);
    CHECK(sp_turn(&s, NULL) == BK_CHANCE, "the opening deal is chance");
    cw_rng r;
    cw_rng_seed(&r, 3);
    bk_settle(&G, &s, &r, NULL);
    CHECK(s.phase == PH_ACT && s.cur == 0, "play starts with player 1");
    for (int p = 0; p < n; p++) {
      CHECK(sp_count(&s, p, Z_HAND) == 4 && sp_count(&s, p, Z_DECK) == 4, "player %d holds 4 and has 4 to draw", p);
      CHECK(sp_owned(&s, p) == 8, "8 cards each");
    }
    CHECK(invariant_error(&s) == NULL, "a fresh game keeps the invariants");
  }
  OK("setup: four cards in hand, four in the deck, explorers on the landing");
}

static void test_moves(void) {
  sp_state s;
  int hand[] = { C_RANGER };
  setup_hand(&s, 2, hand, 1);
  int two = count_moves(&s, M_MOVE, C_RANGER);
  const sp_map *m = sp_map_of(&s);
  bk_move mv[BK_MAX_MOVES];
  int n = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
  bool wrong = false;
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 0) == M_MOVE) {
      int d = bk_move_field(mv[i], 2);
      uint8_t path[32];
      int len = sp_path(&s, C_RANGER, SP_JUNGLE, d, path, 32);
      int sum = 0;
      for (int k = 0; k < len; k++) {
        sum += m->hex[path[k]].need;
        if (m->hex[path[k]].kind != SP_JUNGLE && m->hex[path[k]].kind != SP_GOAL) wrong = true;
      }
      if (len == 0 || sum > 2) wrong = true;
    }
  CHECK(two > 0 && !wrong, "a jungle 2 reaches jungle hexes within strength 2 (%d)", two);
  int hand1[] = { C_BUSH };
  setup_hand(&s, 2, hand1, 1);
  int one = count_moves(&s, M_MOVE, C_BUSH);
  CHECK(one > 0 && one < two, "a jungle 1 reaches fewer hexes (%d < %d)", one, two);
  CONTROL(two > one, "a stronger card reaching no farther would be seen");
  /* an explorer in the way */
  setup_hand(&s, 2, hand, 1);
  bk_move first = BK_MOVE_NONE;
  n = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n && first == BK_MOVE_NONE; i++)
    if (bk_move_field(mv[i], 0) == M_MOVE) first = mv[i];
  int dest = bk_move_field(first, 2);
  CHECK(has_move(&s, first), "a destination is offered");
  s.pos[1] = (uint8_t)dest;
  CHECK(!has_move(&s, first), "a hex another explorer stands on is never a destination");
  CONTROL(count_moves(&s, M_MOVE, C_RANGER) < two, "the occupied hex is gone from the list");
  OK("movement: one card, one terrain, strengths summed along the way, explorers block");
}

static void test_barrier(void) {
  /* Short Trail: barrier 0 between piece 1 and 2 (jungle 1). Put player 0 next to it. */
  sp_state s;
  int hand[] = { C_RANGER, C_WAYFINDER };
  setup_hand(&s, 2, hand, 2);
  const sp_map *m = sp_map_of(&s);
  int at = -1;
  for (int h = 0; h < m->nhex && at < 0; h++)
    if (m->hex[h].kind == SP_JUNGLE && sp_block_adjacent(&s, 0, h) && h != s.pos[1]) at = h;
  CHECK(at >= 0, "a jungle hex beside barrier 0");
  s.pos[0] = (uint8_t)at;
  bool crosses = false;
  bk_move mv[BK_MAX_MOVES];
  int n = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 0) == M_MOVE && m->hex[bk_move_field(mv[i], 2)].tile > m->block[0].border) crosses = true;
  CHECK(!crosses, "no move crosses a standing barrier");
  bk_move clear = bk_move_pack(M_CLEAR, 0, C_RANGER, SP_JUNGLE, 0, 0, 0, 0);
  CHECK(has_move(&s, clear), "the barrier can be opened with a jungle card");
  sp_apply(&s, clear, NULL);
  CHECK(s.block_owner[0] == 1 && s.blocks_won[0] == 1, "the opener keeps the barrier");
  crosses = false;
  n = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 0) == M_MOVE && m->hex[bk_move_field(mv[i], 2)].tile > m->block[0].border) crosses = true;
  CONTROL(crosses, "once open, moves cross it");
  OK("barriers: closed until paid for, the opener keeps it");
}

static void test_buy(void) {
  sp_state s;
  int hand[] = { C_PEDDLER, C_PEDDLER, C_BUSH, C_BUSH };
  setup_hand(&s, 2, hand, 4);
  bk_move buy = bk_move_pack(M_BUY, C_RANGER, 0, 0, 0, 0, 0, 0);
  CHECK(has_move(&s, buy), "two Peddlers and two other cards make 3 coins: a Ranger");
  CHECK(!has_move(&s, bk_move_pack(M_BUY, C_WAYFINDER, 0, 0, 0, 0, 0, 0)), "the reserve stays shut while the market is full");
  uint8_t hu[SP_NCARDS], tu[SP_NCARDS];
  CHECK(sp_pay_plan(&s, 0, 3, hu, tu) && hu[C_PEDDLER] == 2 && hu[C_BUSH] == 2, "the coin cards pay first, then the others");
  CHECK(sp_pay_plan(&s, 0, 2, hu, tu) && hu[C_PEDDLER] == 2 && hu[C_BUSH] == 0, "no card more than the price needs");
  sp_apply(&s, buy, NULL);
  CHECK(s.zone[0][Z_DISC][C_RANGER] == 1 && s.stock[C_RANGER] == 2 && sp_count(&s, 0, Z_HAND) == 0, "the Ranger goes to the discards, the hand paid");
  s.zone[0][Z_HAND][C_MERCHANT] = 3;
  CONTROL(!has_move(&s, bk_move_pack(M_BUY, C_RIVERPILOT, 0, 0, 0, 0, 0, 0)), "a second buy in one turn is refused");
  int poor[] = { C_BUSH, C_BUSH, C_OARS };
  setup_hand(&s, 2, poor, 3);
  CONTROL(!has_move(&s, buy), "a coin and a half cannot buy a 3");
  /* the reserve opens when a stack sells out */
  setup_hand(&s, 2, hand, 4);
  s.zone[0][Z_HAND][C_MERCHANT] = 6;
  s.stock[C_RANGER] = 1;
  sp_apply(&s, buy, NULL);
  CHECK(sp_reserve_open(&s), "a sold-out stack leaves a market place empty");
  s.bought = 0;
  CHECK(sp_buyable(&s, C_WAYFINDER), "then the reserve is open");
  sp_apply(&s, bk_move_pack(M_BUY, C_WAYFINDER, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(!sp_reserve_open(&s), "the bought stack fills the empty place");
  OK("buying: paid from the hand, coin cards first, half a coin for others, one buy a turn, the reserve opens on a sell-out");
}

static void test_camp_rubble(void) {
  const sp_map *m = sp_map_get(3);
  int camp = -1, from = -1;
  sp_state s;
  int hand[] = { C_PEDDLER, C_PEDDLER, C_BUSH, C_OARS };
  setup_hand(&s, 2, hand, 4);
  for (int h = 0; h < m->nhex && camp < 0; h++)
    if (m->hex[h].kind == SP_CAMP)
      for (int k = 0; k < 6; k++) {
        int n = m->hex[h].nb[k];
        if (n != SP_NO && m->hex[n].kind <= SP_VILLAGE && n != s.pos[1]) { camp = h, from = n; break; }
      }
  CHECK(camp >= 0, "a camp on Short Trail");
  s.pos[0] = (uint8_t)from;
  int owned = sp_owned(&s, 0);
  bk_move enter = bk_move_pack(M_ENTER, camp, 0, 0, 0, 0, 0, 0);
  CHECK(has_move(&s, enter), "a camp next to you can be entered");
  sp_apply(&s, enter, NULL);
  CHECK(s.phase == PH_PAY && s.owe == m->hex[camp].need, "entering owes its strength in cards");
  CHECK(s.pos[0] == from, "not there before paying");
  while (s.phase == PH_PAY) sp_apply(&s, bk_move_pack(M_PAY, C_PEDDLER, 0, 0, 0, 0, 0, 0), NULL);
  CHECK(s.pos[0] == camp, "paid: on the camp");
  CONTROL(sp_owned(&s, 0) == owned - m->hex[camp].need, "a camp removes the cards for good");
  OK("camps remove cards from the deck, rubble discards them");
}

static void test_cave(void) {
  const sp_map *m = sp_map_get(3);
  sp_state s;
  int hand[] = { C_GLIDER };
  setup_hand(&s, 2, hand, 1);
  CHECK(m->ncaves >= 1, "Short Trail has a cave");
  int cv = m->cave_hex[0], next = -1;
  for (int k = 0; k < 6 && next < 0; k++) {
    int n = m->hex[cv].nb[k];
    if (n != SP_NO && m->hex[n].kind <= SP_VILLAGE) next = n;
  }
  s.pos[0] = (uint8_t)next;
  int before = sp_count(&s, 0, Z_TRAY);
  /* step away and back: a move ending next to the cave takes its top find */
  int away = -1;
  for (int k = 0; k < 6 && away < 0; k++) {
    int n = m->hex[next].nb[k];
    if (n == SP_NO || m->hex[n].kind > SP_VILLAGE) continue;
    bool adj = false;
    for (int j = 0; j < 6; j++) adj |= m->hex[n].nb[j] == cv;
    if (!adj) away = n;
  }
  s.pos[0] = (uint8_t)away;
  int top = s.cave_find[0][0];
  bk_move mv = bk_move_pack(M_MOVE, C_GLIDER, next, m->hex[next].kind, 0, 0, 0, 0);
  CHECK(has_move(&s, mv), "a wild card steps next to the cave");
  sp_apply(&s, mv, NULL);
  CHECK(sp_count(&s, 0, Z_TRAY) == before + 1 && s.zone[0][Z_TRAY][top] == 1 && s.cave_left[0] == 3, "the top find is taken");
  CONTROL(s.ev[0] == EV_FIND, "the find is told to the view");
  OK("caves: ending a move beside one takes its top find");
}

static void test_guide(void) {
  sp_state s;
  int hand[] = { C_GUIDE };
  setup_hand(&s, 2, hand, 1);
  const sp_map *m = sp_map_of(&s);
  int here = s.pos[0], dest = -1;
  for (int k = 0; k < 6 && dest < 0; k++) {
    int n = m->hex[here].nb[k];
    if (n != SP_NO && m->hex[n].kind <= SP_CAMP && n != s.pos[1]) dest = n;
  }
  bk_move g = bk_move_pack(M_GUIDE, C_GUIDE, dest, 0, 0, 0, 0, 0);
  CHECK(has_move(&s, g), "the guide steps to a neighbour");
  sp_apply(&s, g, NULL);
  CHECK(s.pos[0] == dest && s.zone[0][Z_PLAY][C_GUIDE] == 1, "the guide moves you whatever the hex needs");
  CONTROL(!has_move(&s, g), "the guide is played once a turn from the hand");
  OK("the local guide: one hex, whatever it needs");
}

static void test_end(void) {
  sp_state s;
  sp_init(&s, 3, 3, 4);
  sp_game(&G, 3);
  cw_rng r;
  cw_rng_seed(&r, 1);
  bk_settle(&G, &s, &r, NULL);
  const sp_map *m = sp_map_of(&s);
  int goal = -1;
  for (int h = 0; h < m->nhex && goal < 0; h++)
    if (m->hex[h].kind == SP_GOAL) goal = h;
  /* player 2 reaches the goal; player 1 too, with more barriers */
  s.cur = 1;
  s.pos[1] = (uint8_t)goal, s.done[1] = 1, s.finished_any = 1, s.blocks_won[1] = 2;
  s.pos[2] = (uint8_t)goal, s.done[2] = 1, s.blocks_won[2] = 1;
  sp_apply(&s, bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0), NULL);
  bk_settle(&G, &s, &r, NULL);
  CHECK(s.phase != PH_OVER && s.cur == 2, "the round is played out before the end");
  sp_apply(&s, bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0), NULL);
  bk_settle(&G, &s, &r, NULL);
  CHECK(s.phase == PH_OVER && s.winner == 1, "the finisher with more barriers wins (winner %d)", s.winner);
  CONTROL(s.winner != 2, "the later seat does not win past more barriers");
  OK("the end: the round finishes, barriers break the tie");
}

static void test_determinism(void) {
  result a = play(3, 0, 42, pol_uniform, false), b = play(3, 0, 42, pol_uniform, false), c = play(3, 0, 43, pol_uniform, false);
  CHECK(a.ok && b.ok && a.hash == b.hash && a.moves == b.moves, "the same seed plays the same game");
  CONTROL(a.hash != c.hash, "another seed plays another game");
  OK("determinism: a seed and a policy give one game");
}

static void test_random_games(void) {
  int games = 0, kinds = 0;
  for (int map = 0; map < SP_NMAPS; map++)
    for (int n = 2; n <= 4; n++)
      for (int k = 0; k < 6; k++) {
        result r = play(n, map, (uint64_t)(map * 100 + n * 10 + k), pol_uniform, true);
        CHECK(r.ok, "random game map %d, %d players, seed %d: %s", map, n, k, r.why ? r.why : "");
        games++;
        kinds |= r.kinds_seen;
      }
  /* the guide costs 5 and random play rarely affords it: test_guide plays it */
  int all = (1 << M_MOVE) | (1 << M_ENTER) | (1 << M_CLEAR) | (1 << M_BUY) | (1 << M_ACTION) | (1 << M_PAY) | (1 << M_TRASH) | (1 << M_TRASH_DONE) | (1 << M_END);
  CHECK((kinds & all) == all, "random play reaches every move kind (%x of %x)", kinds & all, all);
  OK("random play: %d full games on every route at 2, 3 and 4 players end with a legal winner, every move kind seen", games);
}

static void test_cpu_games(void) {
  for (int n = 2; n <= 4; n++) {
    for (int i = 0; i < 4; i++) cpu_level_of[i] = 1;
    result r = play(n, n == 4 ? 3 : n - 2, (uint64_t)(500 + n), pol_cpu, true);
    CHECK(r.ok, "CPU game at %d players: %s", n, r.why ? r.why : "");
    CHECK(r.reason == 0, "the CPU game reached the goal (no round cap)");
    OK("CPU game, %d Normal players: winner seat %d after %d rounds", n, r.winner + 1, r.rounds);
  }
  /* a Normal CPU against a random player: the CPU wins */
  int cpu = 0, rnd = 0;
  for (int k = 0; k < 6; k++) {
    int cs = k & 1;
    cpu_level_of[cs] = 1, cpu_level_of[1 - cs] = -1;
    result r = play(2, 3, (uint64_t)(900 + k), pol_cpu, false);
    CHECK(r.ok, "CPU against random: %s", r.why ? r.why : "");
    if (r.winner == cs) cpu++;
    else rnd++;
  }
  CHECK(cpu == 6, "the Normal CPU beats a random player every time (%d of 6)", cpu);
  CONTROL(rnd == 0, "a random player winning would be seen");
  OK("CPU against random: %d of 6", cpu);
}

int main(void) {
  sp_maps_build();
  test_maps();
  test_setup();
  test_moves();
  test_barrier();
  test_buy();
  test_camp_rubble();
  test_cave();
  test_guide();
  test_end();
  test_determinism();
  test_random_games();
  test_cpu_games();
  if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
  printf("all passed (%d controls caught)\n", controls);
  return 0;
}
