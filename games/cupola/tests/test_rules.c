/* Cupola rules tests: setting out, every step and build rule with a control that must come out the other way,
 * every gift (and the same position without it as the control), the side that cannot move, random games at every
 * seat count with and without gifts, seeded CPU games, and with an argument N the CPU level ladder over N seeded games
 * a pair, without gifts and with them (each level must beat the one below it clearly). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"
#include "cartwheel/search.h"

static int fails = 0;
#define CHECK(cond, ...)                                                                                       \
  do {                                                                                                         \
    if (!(cond)) {                                                                                             \
      fails++;                                                                                                 \
      fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                                     \
      fprintf(stderr, __VA_ARGS__);                                                                            \
      fprintf(stderr, "\n");                                                                                   \
    }                                                                                                          \
  } while (0)
#define CONTROL(cond, what)                                                                                    \
  do {                                                                                                         \
    if (cond) printf("CONTROL %s: caught\n", what);                                                            \
    else { fails++; fprintf(stderr, "FAIL control %s\n", what); }                                              \
  } while (0)

static int C(int row, int col) { return row * CU_N + col; }

/* a position in play: seat 0 to step, builders where given (side 0: a0, a1; side 1: b0, b1), gift for seat 0 */
static cu_state pos(int gift, int a0, int a1, int b0, int b1) {
  cu_state s;
  uint8_t g[4] = { (uint8_t)gift, 0, 0, 0 };
  cu_init(&s, 2, g, 0);
  int cells[4] = { a0, b0, a1, b1 }; /* placement order: seat 0 places both, then seat 1 */
  cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, a0));
  cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, a1));
  cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, b0));
  cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, b1));
  (void)cells;
  return s;
}
static bool legal(const cu_state *s, int kind, int b, int from, int to) { return cu_is_legal(s, cu_move_make(kind, b, from, to)); }
static int count_kind(const cu_state *s, int kind) {
  cu_move m[CU_MAX_MOVES];
  int n = cu_moves(s, m, CU_MAX_MOVES), c = 0;
  for (int i = 0; i < n; i++) c += cu_mk(m[i]) == kind;
  return c;
}

static void test_setting_out(void) {
  for (int p = 2; p <= 4; p++) {
    cu_state s;
    cu_init(&s, p, NULL, 0);
    cu_move m[CU_MAX_MOVES];
    CHECK(cu_moves(&s, m, CU_MAX_MOVES) == 25, "%d players: 25 places to set the first builder", p);
    int placed = 0, seats[8];
    while (s.phase == CU_PH_PLACE) {
      seats[placed] = s.seat;
      cu_moves(&s, m, CU_MAX_MOVES);
      CHECK(cu_moves(&s, m, CU_MAX_MOVES) == 25 - placed, "%d players: %d open places after %d builders", p, 25 - placed, placed);
      cu_apply(&s, m[0]);
      placed++;
    }
    CHECK(placed == (p == 3 ? 6 : 4), "%d players placed %d builders", p, placed);
    CHECK(s.phase == CU_PH_MOVE && s.seat == 0, "%d players: the first seat steps first", p);
    if (p == 4) CHECK(seats[0] == 0 && seats[1] == 1 && seats[2] == 2 && seats[3] == 3, "4 players: one builder a seat, in seat order");
    if (p == 2) CHECK(seats[0] == 0 && seats[1] == 0 && seats[2] == 1 && seats[3] == 1, "2 players: each seat places both");
  }
}

static void test_steps_and_builds(void) {
  cu_state s = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
  CHECK(count_kind(&s, CU_MK_MOVE) == 8 + 3, "open terrace: 8 steps from the middle, 3 from the corner (%d)", count_kind(&s, CU_MK_MOVE));
  s.h[C(1, 1)] = 2;
  s.h[C(1, 2)] = 1;
  s.h[C(1, 3)] = CU_DOME;
  CHECK(legal(&s, CU_MK_MOVE, 0, C(2, 2), C(1, 2)), "up one level is a step");
  CHECK(!legal(&s, CU_MK_MOVE, 0, C(2, 2), C(1, 1)), "up two levels is not");
  CHECK(!legal(&s, CU_MK_MOVE, 0, C(2, 2), C(1, 3)), "nobody stands on a cupola");
  CHECK(!legal(&s, CU_MK_MOVE, 0, C(2, 2), C(4, 4)), "a far space is not a step");
  CONTROL(legal(&s, CU_MK_MOVE, 0, C(2, 2), C(1, 2)) != legal(&s, CU_MK_MOVE, 0, C(2, 2), C(1, 1)), "a climb of one and a climb of two come out differently");
  cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(1, 2)));
  CHECK(s.phase == CU_PH_BUILD, "after the step comes the build");
  CHECK(legal(&s, CU_MK_BUILD, 0, C(1, 2), C(2, 2)), "build where it came from");
  CHECK(!legal(&s, CU_MK_BUILD, 0, C(1, 2), C(1, 3)), "no build on a cupola");
  CHECK(!legal(&s, CU_MK_BUILD, 0, C(1, 2), C(3, 3)), "no build two spaces away");
  CHECK(!legal(&s, CU_MK_DOME, 0, C(1, 2), C(2, 2)), "no cupola on a low level without Reef");
  s.h[C(0, 2)] = 3;
  cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(1, 2), C(0, 2)));
  CHECK(s.h[C(0, 2)] == CU_DOME, "a build on level 3 is a cupola");
  CHECK(s.phase == CU_PH_MOVE && s.seat == 1, "then the next seat steps");
}

static void test_climb_win(void) {
  cu_state s = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
  s.h[C(2, 2)] = 2;
  s.h[C(2, 3)] = 3;
  s.h[C(0, 1)] = 3; /* the corner builder on level 0: not a climb it can make */
  CHECK(cu_threats(&s, 0) == 1, "a builder on 2 beside an open 3 is a threat");
  cu_state t = s;
  cu_apply(&t, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
  CHECK(t.phase == CU_PH_OVER && t.winner == 1 && t.win_how == CU_WIN_CLIMB, "stepping up onto 3 wins at once");
  CONTROL(!legal(&s, CU_MK_MOVE, 1, C(0, 0), C(0, 1)), "from the ground level 3 is out of reach");
  cu_state d = s;
  d.h[C(2, 3)] = 2; /* level to level: no win */
  cu_apply(&d, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
  CONTROL(d.phase == CU_PH_BUILD, "a step along level 2 does not win");
  /* a seat that cannot step when its turn begins: in two seats the other side wins */
  cu_state b = pos(0, C(0, 0), C(4, 4), C(2, 2), C(3, 3));
  b.h[C(0, 1)] = b.h[C(1, 0)] = b.h[C(1, 1)] = CU_DOME;
  b.h[C(4, 3)] = b.h[C(3, 4)] = 2;
  /* seat 0 steps 4,4? it is boxed by the 2s and builder at 3,3: give it one way out, then shut it */
  b.h[C(4, 3)] = b.h[C(3, 4)] = CU_DOME;
  cu_state bb = b;
  /* hand the turn to seat 1, then back: seat 0 now has no step */
  bb.seat = 1;
  cu_apply(&bb, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 1)));
  cu_apply(&bb, cu_move_make(CU_MK_BUILD, 0, C(2, 1), C(2, 0)));
  CHECK(bb.phase == CU_PH_OVER && bb.winner == 2 && bb.win_how == CU_WIN_BLOCKED, "a side with no step loses (phase %d, winner %d)", bb.phase, bb.winner);
}

/* each gift: a position where the gift opens a move, and the same position without it */
static void test_gifts(void) {
  /* Gull: a second step, never back */
  {
    cu_state s = pos(CU_GULL, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(s.phase == CU_PH_MOVE2, "Gull: a second step is offered");
    CHECK(legal(&s, CU_MK_MOVE, 0, C(2, 3), C(2, 4)), "Gull: on to the next space");
    CHECK(!legal(&s, CU_MK_MOVE, 0, C(2, 3), C(2, 2)), "Gull: not back to the start");
    CHECK(legal(&s, CU_MK_SKIP, 0, CU_NO_CELL, CU_NO_CELL), "Gull: the second step may be skipped");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CONTROL(n.phase == CU_PH_BUILD, "Gull: without it the build follows the first step");
  }
  /* Mason: a second level on the same space */
  {
    cu_state s = pos(CU_MASON, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CHECK(s.phase == CU_PH_BUILD2 && legal(&s, CU_MK_BUILD, 0, C(2, 3), C(1, 3)), "Mason: the same space again");
    CHECK(!legal(&s, CU_MK_BUILD, 0, C(2, 3), C(1, 4)), "Mason: not another space");
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CHECK(s.h[C(1, 3)] == 2 && s.seat == 1, "Mason: two levels at once");
    cu_state t = pos(CU_MASON, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    t.h[C(1, 3)] = 2;
    cu_apply(&t, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&t, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CHECK(t.seat == 1, "Mason: no second build that would be a cupola");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&n, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CONTROL(n.seat == 1 && n.h[C(1, 3)] == 1, "Mason: without it one level only");
  }
  /* Potter: a second build elsewhere */
  {
    cu_state s = pos(CU_POTTER, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CHECK(s.phase == CU_PH_BUILD2 && legal(&s, CU_MK_BUILD, 0, C(2, 3), C(1, 4)), "Potter: another space");
    CHECK(!legal(&s, CU_MK_BUILD, 0, C(2, 3), C(1, 3)), "Potter: not the same space");
    cu_state n = pos(CU_MASON, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&n, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CONTROL(!legal(&n, CU_MK_BUILD, 0, C(2, 3), C(1, 4)), "Potter: Mason may not build elsewhere");
  }
  /* Diver: down two wins */
  {
    cu_state s = pos(CU_DIVER, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    s.h[C(2, 2)] = 2;
    cu_state n = s;
    n.gift[0] = 0;
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(s.phase == CU_PH_OVER && s.winner == 1 && s.win_how == CU_WIN_DIVE, "Diver: down two levels wins");
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CONTROL(n.phase == CU_PH_BUILD, "Diver: without it the drop is a plain step");
  }
  /* Tide: swap */
  {
    cu_state s = pos(CU_TIDE, C(2, 2), C(0, 0), C(2, 3), C(4, 0));
    CHECK(legal(&s, CU_MK_MOVE, 0, C(2, 2), C(2, 3)), "Tide: onto a rival");
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(s.at[0][0] == C(2, 3) && s.at[1][0] == C(2, 2), "Tide: the rival takes the space left");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(2, 3), C(4, 0));
    CONTROL(!legal(&n, CU_MK_MOVE, 0, C(2, 2), C(2, 3)), "Tide: without it a rival blocks");
  }
  /* Surf: push */
  {
    cu_state s = pos(CU_SURF, C(2, 2), C(0, 0), C(2, 3), C(4, 0));
    CHECK(legal(&s, CU_MK_MOVE, 0, C(2, 2), C(2, 3)), "Surf: onto a rival with room beyond");
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(s.at[0][0] == C(2, 3) && s.at[1][0] == C(2, 4), "Surf: the rival pushed straight on");
    cu_state e = pos(CU_SURF, C(2, 3), C(0, 0), C(2, 4), C(4, 0));
    CHECK(!legal(&e, CU_MK_MOVE, 0, C(2, 3), C(2, 4)), "Surf: no push off the terrace");
    cu_state d = pos(CU_SURF, C(2, 2), C(0, 0), C(2, 3), C(4, 0));
    d.h[C(2, 4)] = CU_DOME;
    CONTROL(!legal(&d, CU_MK_MOVE, 0, C(2, 2), C(2, 3)), "Surf: no push into a cupola");
  }
  /* Reef: cupola anywhere */
  {
    cu_state s = pos(CU_REEF, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(legal(&s, CU_MK_DOME, 0, C(2, 3), C(1, 3)), "Reef: a cupola on the ground");
    cu_apply(&s, cu_move_make(CU_MK_DOME, 0, C(2, 3), C(1, 3)));
    CHECK(s.h[C(1, 3)] == CU_DOME, "Reef: capped");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CONTROL(!legal(&n, CU_MK_DOME, 0, C(2, 3), C(1, 3)), "Reef: without it no low cupola");
  }
  /* Rigger: build first, then no step up */
  {
    cu_state s = pos(CU_RIGGER, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    s.h[C(2, 3)] = 1;
    CHECK(legal(&s, CU_MK_PREBUILD, 0, C(2, 2), C(1, 2)), "Rigger: build before stepping");
    cu_apply(&s, cu_move_make(CU_MK_PREBUILD, 0, C(2, 2), C(1, 2)));
    CHECK(s.phase == CU_PH_MOVE && s.h[C(1, 2)] == 1, "Rigger: the step follows");
    CHECK(!legal(&s, CU_MK_MOVE, 0, C(2, 2), C(2, 3)), "Rigger: that step may not go up");
    CHECK(!legal(&s, CU_MK_MOVE, 1, C(0, 0), C(0, 1)), "Rigger: the builder that built must step");
    CHECK(legal(&s, CU_MK_MOVE, 0, C(2, 2), C(3, 2)), "Rigger: a level step is fine");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    CONTROL(count_kind(&n, CU_MK_PREBUILD) == 0, "Rigger: without it nothing is built first");
  }
  /* Keeper: build under itself */
  {
    cu_state s = pos(CU_KEEPER, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CHECK(legal(&s, CU_MK_BUILD, 0, C(2, 3), C(2, 3)), "Keeper: under itself");
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(2, 3)));
    CHECK(s.h[C(2, 3)] == 1 && s.at[0][0] == C(2, 3), "Keeper: risen with its builder on it");
    cu_state t = pos(CU_KEEPER, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    t.h[C(2, 3)] = 2;
    t.h[C(2, 2)] = 2;
    cu_apply(&t, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&t, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(2, 3)));
    CHECK(t.phase != CU_PH_OVER && t.h[C(2, 3)] == 3, "Keeper: rising to 3 this way does not win");
    cu_state n = pos(0, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    CONTROL(!legal(&n, CU_MK_BUILD, 0, C(2, 3), C(2, 3)), "Keeper: without it no build underfoot");
  }
  /* Sirocco: rivals may not step up after it stepped up */
  {
    cu_state s = pos(CU_SIROCCO, C(2, 2), C(0, 0), C(4, 4), C(4, 0));
    s.h[C(2, 3)] = 1;
    s.h[C(3, 3)] = 1;
    cu_state n = s;
    n.gift[0] = 0;
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CHECK(s.seat == 1 && !legal(&s, CU_MK_MOVE, 0, C(4, 4), C(3, 3)), "Sirocco: the rival may not step up");
    CHECK(legal(&s, CU_MK_MOVE, 0, C(4, 4), C(4, 3)), "Sirocco: a level step is still fine");
    cu_apply(&n, cu_move_make(CU_MK_MOVE, 0, C(2, 2), C(2, 3)));
    cu_apply(&n, cu_move_make(CU_MK_BUILD, 0, C(2, 3), C(1, 3)));
    CONTROL(legal(&n, CU_MK_MOVE, 0, C(4, 4), C(3, 3)), "Sirocco: without it the rival steps up");
    /* the block lifts when Sirocco's own next turn begins */
    cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(4, 4), C(4, 3)));
    cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(4, 3), C(4, 2)));
    CHECK(s.seat == 0 && s.up_blocked == 0, "Sirocco: the block lifts at its next turn");
  }
  /* dealt gifts: distinct, one a seat, the same from the same seed */
  {
    uint8_t a[4], b[4], c[4];
    cu_deal_gifts(5, 4, a);
    cu_deal_gifts(5, 4, b);
    cu_deal_gifts(6, 4, c);
    bool distinct = true, inrange = true;
    for (int i = 0; i < 4; i++) {
      inrange = inrange && a[i] >= 1 && a[i] < CU_GIFTS;
      for (int j = 0; j < i; j++) distinct = distinct && a[i] != a[j];
    }
    CHECK(distinct && inrange && !memcmp(a, b, 4), "gifts dealt distinct and repeatable");
    CONTROL(memcmp(a, c, 4) != 0, "gifts: another seed deals other gifts");
  }
}

/* three seats: a side that cannot move is out, its builders leave, the last side standing wins */
static void test_three(void) {
  cu_state s;
  cu_init(&s, 3, NULL, 0);
  int cells[6] = { C(0, 0), C(0, 4), C(2, 2), C(2, 3), C(4, 0), C(4, 4) };
  for (int i = 0; i < 6; i++) cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, cells[i]));
  CHECK(s.phase == CU_PH_MOVE && s.seat == 0 && s.at[2][1] == C(4, 4), "3 players placed");
  /* box side 1 in: domes all round its two builders except where side 0 will step */
  for (int c = 0; c < CU_CELLS; c++) {
    bool keep = c == C(0, 0) || c == C(0, 4) || c == C(2, 2) || c == C(2, 3) || c == C(4, 0) || c == C(4, 4) || c == C(1, 0) || c == C(3, 0) ||
                c == C(3, 1) || c == C(4, 1) || c == C(4, 3) || c == C(3, 3) || c == C(0, 1);
    if (!keep) s.h[c] = CU_DOME;
  }
  /* side 0 steps 0,0 to 1,0, builds back on 0,0; side 1 (2,2 / 2,3) then has only 3,3 (and 3,1?): shut those too */
  s.h[C(3, 3)] = CU_DOME;
  s.h[C(3, 1)] = CU_DOME;
  cu_apply(&s, cu_move_make(CU_MK_MOVE, 0, C(0, 0), C(1, 0)));
  cu_apply(&s, cu_move_make(CU_MK_BUILD, 0, C(1, 0), C(0, 0)));
  CHECK(!(s.alive & 2) && s.at[1][0] < 0 && s.seat == 2 && s.phase == CU_PH_MOVE, "3 players: the boxed side is out and the turn passes on (alive %d, seat %d)", s.alive, s.seat);
  CONTROL(s.alive & 1 && s.alive & 4, "3 players: the other two play on");
}

/* random games: every seat count, with and without gifts, end with a legal winner */
static void test_random_games(int n) {
  uint64_t x = 99;
  int done[3][2] = { { 0 } };
  for (int g = 0; g < n; g++) {
    int p = 2 + g % 3, gifts = (g / 3) % 2;
    uint8_t gf[4];
    cu_deal_gifts((uint64_t)g * 7 + 1, p, gf);
    cu_state s;
    cu_init(&s, p, gifts ? gf : NULL, g % p);
    int guard = 0;
    while (!cu_terminal(&s) && guard++ < 2000) {
      cu_move m[CU_MAX_MOVES];
      int k = cu_moves(&s, m, CU_MAX_MOVES);
      if (k <= 0) { fails++; fprintf(stderr, "FAIL random game %d: no moves at ply %d phase %d\n", g, s.ply, s.phase); break; }
      x = x * 6364136223846793005ull + 1442695040888963407ull;
      cu_apply(&s, m[(x >> 33) % (uint64_t)k]);
    }
    CHECK(cu_terminal(&s) && s.winner >= 1 && s.winner <= s.nsides, "random game %d (%d players, gifts %d) ended with winner %d", g, p, gifts, s.winner);
    if (cu_terminal(&s)) done[p - 2][gifts]++;
  }
  printf("random games: %d/%d/%d without gifts, %d/%d/%d with (2, 3, 4 players)\n", done[0][0], done[1][0], done[2][0], done[0][1], done[1][1], done[2][1]);
}

/* ── the CPU ─────────────────────────────────────────────────────────── */

static int64_t total_nodes, total_searches;

/* one CPU game: level[seat]; returns the winning side (0-based) */
static int play(int players, const int *level, bool gifts, uint64_t seed, int first, int *plies, uint64_t *hash) {
  const bk_game *g = cupola_bk_game(players);
  uint8_t gf[4];
  cu_deal_gifts(seed, players, gf);
  cu_state s;
  cu_init(&s, players, gifts ? gf : NULL, first);
  while (!cu_terminal(&s)) {
    cw_search_options o;
    cupola_level_options(level[s.seat], players, &o);
    o.seed = bk_seed_mix(seed + (uint64_t)s.seat, bk_hash(g, &s));
    cw_search *ss = cw_search_new(g, &o);
    bk_move m = BK_MOVE_NONE;
    if (!ss || !cw_search_run(ss, &s, &m)) m = BK_MOVE_NONE;
    cw_search_stats st;
    cw_search_get_stats(ss, &st);
    cw_search_free(ss);
    total_nodes += st.nodes;
    total_searches++;
    if (m == BK_MOVE_NONE || !cu_is_legal(&s, m)) {
      fails++;
      fprintf(stderr, "FAIL illegal cpu move at ply %d\n", s.ply);
      return -1;
    }
    cu_apply(&s, m);
  }
  if (plies) *plies = s.ply;
  if (hash) *hash = bk_hash(g, &s);
  return s.winner - 1;
}

static void test_cpu_games(void) {
  for (int p = 2; p <= 4; p++)
    for (int gifts = 0; gifts < 2; gifts++) {
      int lv[4] = { 1, 0, 1, 0 }, plies = 0;
      uint64_t h1 = 0, h2 = 0;
      int w = play(p, lv, gifts, 7, 0, &plies, &h1);
      CHECK(w >= 0 && w < (p == 3 ? 3 : 2), "cpu game %d players gifts %d: winner side %d", p, gifts, w);
      int w2 = play(p, lv, gifts, 7, 0, NULL, &h2);
      CHECK(w == w2 && h1 == h2, "cpu game %d players: the same seed plays the same game", p);
      printf("cpu game: %d players, gifts %d: side %d won after %d decisions\n", p, gifts, w, plies);
    }
  int lv[4] = { 1, 0, 1, 0 };
  uint64_t a = 0, b = 0;
  play(2, lv, false, 7, 0, NULL, &a);
  play(2, lv, false, 8, 0, NULL, &b);
  CONTROL(a != b, "cpu: another seed plays another game");
}

/* the level ladder over n games a pair, gifts off and on. Two seats: one side at each level, the first seat
 * alternating. Four seats: one team at each level. Three seats: one side at the stronger level against two at the
 * weaker, the stronger side's seat rotating (an even game would win a third of the time) */
static void test_levels(int n, int players) {
  const char *name[3] = { "Easy", "Normal", "Hard" };
  int pairs[3][2] = { { 1, 0 }, { 2, 1 }, { 2, 0 } };
  for (int gifts = 0; gifts < 2; gifts++)
    for (int p = 0; p < 3; p++) {
      int a = pairs[p][0], b = pairs[p][1], win = 0, loss = 0, plysum = 0;
      for (int g = 0; g < n; g++) {
        int lv[4], ply = 0;
        /* side A: seats of one side play level a; the first seat alternates */
        int aside = g % (players == 3 ? 3 : 2);
        for (int s = 0; s < players; s++) {
          int side = players == 4 ? (s & 1) : s;
          lv[s] = side == aside ? a : b;
        }
        int w = play(players, lv, gifts, 1000 + (uint64_t)g, (g / 2) % players, &ply, NULL);
        plysum += ply;
        if (w == aside) win++;
        else loss++;
      }
      printf("LEVELS %d players, gifts %s: %s vs %s over %d games: %d wins, %d losses (%d%%, avg %d decisions, %lld nodes a search)\n", players,
             gifts ? "on" : "off", name[a], name[b], n, win, loss, 100 * win / n, plysum / n, (long long)(total_nodes / (total_searches ? total_searches : 1)));
      if (players == 3) CHECK(win * 2 >= n, "%s did not win half its games against two %s seats (%d of %d, gifts %d)", name[a], name[b], win, n, gifts);
      else CHECK(win >= 2 * loss, "%s did not beat %s clearly (%d players, gifts %d)", name[a], name[b], players, gifts);
      total_nodes = total_searches = 0;
    }
}

int main(int argc, char **argv) {
  test_setting_out();
  test_steps_and_builds();
  test_climb_win();
  test_gifts();
  test_three();
  test_random_games(600);
  test_cpu_games();
  int lv = argc > 1 ? atoi(argv[1]) : 0;
  if (lv > 0) test_levels(lv, argc > 2 ? atoi(argv[2]) : 2);
  if (fails) {
    fprintf(stderr, "%d failures\n", fails);
    return 1;
  }
  printf("all cupola rules tests passed\n");
  return 0;
}
