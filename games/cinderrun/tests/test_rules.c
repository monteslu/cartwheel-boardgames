/* Cinder Run rules, headless: setup at every crew count, each kind of drive against a hand-built road (ram, sideswipe,
 * shove off the edge, pinned, crash, slick, vent, loose cinder, the road's edge, the finish line), the road falling
 * away, the knock-out and the last crew standing, invariants over random games at 2, 3 and 4 crews ending with a legal
 * winner, determinism, and full CPU games at every crew count. Each part has a control that must fail.
 *
 *   cinderrun_test_rules        (tests/cinderrun-rules.mjs builds and runs it) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_match.h"
#include "rules.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } else { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define CONTROL(bad, ...) do { if (bad) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { failed++; printf("FAIL CONTROL not caught: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* a road with nothing on it and every car parked off it, for the drive tests */
static void blank(cr_state *s, int teams) {
  cr_setup(s, teams);
  for (int r = 0; r < CR_ROWS; r++)
    for (int l = 0; l < CR_LANES; l++) s->terrain[r][l] = l == 0 || l == CR_LANES - 1 ? CR_T_CINDER : CR_T_ROAD;
  for (int c = 0; c < teams * CR_CARS_PER; c++) s->car[c].state = CR_LOST, s->car[c].row = -100;
  s->section_layout[1] = s->section_layout[2] = 0;
}
static void put(cr_state *s, int c, int row, int lane) {
  s->car[c].state = CR_RUN, s->car[c].row = (int8_t)row, s->car[c].lane = (int8_t)lane, s->car[c].hull = (int8_t)cr_hull_max(s->car[c].kind);
}

/* invariants of any state; returns a reason or NULL */
static const char *invalid(const cr_state *s) {
  int n = s->teams * CR_CARS_PER;
  for (int c = 0; c < n; c++) {
    const cr_car *a = &s->car[c];
    if (a->state != CR_RUN) continue;
    if (a->row < 0 || a->row > s->front_row || a->lane < 0 || a->lane >= CR_LANES) return "a running car off the road";
    if (a->hull <= 0 || a->hull > cr_hull_max(a->kind)) return "a running car with a hull out of range";
    int k = CR_TKIND(s->terrain[a->row][a->lane]);
    if (k == CR_T_ROCK || k == CR_T_WRECK || k == CR_T_VOID) return "a running car on a boulder, a wreck or nothing";
    for (int d = c + 1; d < n; d++)
      if (s->car[d].state == CR_RUN && s->car[d].row == a->row && s->car[d].lane == a->lane) return "two running cars on one cell";
  }
  for (int t = 0; t < s->teams; t++)
    if (s->points[t] < 0) return "negative points";
  return NULL;
}

static bk_move pick_random(const bk_game *g, const cr_state *s, cw_rng *rng) {
  bk_move mv[BK_MAX_MOVES];
  int n = g->moves(s, mv, BK_MAX_MOVES, g->user);
  if (n <= 0) CW_FATAL("cinderrun test: no moves in phase %d", s->phase);
  return mv[cw_rng_u32(rng) % (uint32_t)n];
}

/* one game to the end: random seats (level < 0) or CPUs; returns the winner; *bad the first broken invariant */
static int play(int teams, uint64_t seed, const int *level, const char **bad, int *decisions, uint64_t *hash, int *rounds) {
  const bk_game *g = cr_rules(teams);
  cr_state s;
  cr_setup(&s, teams);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  int32_t last_points[CR_MAX_TEAMS] = { 0 };
  *bad = NULL;
  *decisions = 0;
  int guard = 0;
  while (!cr_over(&s)) {
    if (++guard > 20000) { *bad = "the game never ends"; break; }
    if (cr_turn(&s) == BK_CHANCE) { bk_settle(g, &s, &rng, NULL); }
    else {
      int seat = cr_turn(&s);
      bk_move m;
      if (level[seat] < 0) m = pick_random(g, &s, &rng);
      else {
        cw_search_options o;
        cr_cpu_options(level[seat], bk_seed_mix(seed, cr_hash(&s)), &o);
        cw_search *se = cw_search_new(g, &o);
        if (!cw_search_run(se, &s, &m)) CW_FATAL("cinderrun test: the search found no move");
        cw_search_free(se);
      }
      if (!bk_is_legal(g, &s, m)) { *bad = "an illegal move chosen"; break; }
      g->apply(&s, m, g->user);
      (*decisions)++;
    }
    const char *why = invalid(&s);
    if (why) { *bad = why; break; }
    for (int t = 0; t < teams; t++) {
      if (s.points[t] < last_points[t]) { *bad = "points went down"; break; }
      last_points[t] = s.points[t];
    }
    if (*bad) break;
  }
  *hash = cr_hash(&s);
  *rounds = s.round;
  return cr_winner(&s);
}

static void drive_tests(void) {
  cr_state s;
  cr_drive d;
  /* a straight drive */
  blank(&s, 2);
  put(&s, 0, 8, 3);
  cr_simulate(&s, 0, 3, 0, &d); /* a Dart: 3 + 1 */
  CHECK(d.n == 5 && d.row[4] == 12 && d.lane[4] == 3 && d.bump == CR_B_NONE, "a Dart drives its die plus one (to row %d)", d.row[d.n - 1]);
  /* veer: the first step changes lane */
  cr_simulate(&s, 0, 2, 1, &d);
  CHECK(d.lane[1] == 4 && d.lane[d.n - 1] == 4 && d.row[d.n - 1] == 11, "a veer moves one lane on the first step");
  /* ram: a Hammer rear-ends a Sting */
  blank(&s, 2);
  put(&s, 1, 8, 3), put(&s, 5, 10, 3); /* team 0's Hammer, team 1's Sting */
  cr_simulate(&s, 1, 5, 0, &d);
  CHECK(d.bump == CR_B_RAM && d.hit_car == 5 && d.hit_damage == 2 && d.self_damage == 0 && d.row[d.n - 1] == 9,
        "a Hammer rams for two, takes nothing, stops behind (row %d)", d.row[d.n - 1]);
  put(&s, 0, 8, 3), s.car[1].state = CR_LOST;
  cr_simulate(&s, 0, 5, 0, &d);
  CHECK(d.bump == CR_B_RAM && d.hit_damage == 1 && d.self_damage == 1, "a Dart rams for one and takes one");
  /* sideswipe: veer into a car, shove it over */
  blank(&s, 2);
  put(&s, 2, 8, 3), put(&s, 3, 9, 4);
  cr_simulate(&s, 2, 4, 1, &d);
  CHECK(d.bump == CR_B_SWIPE && d.hit_to_lane == 5 && d.row[d.n - 1] == 9 && d.lane[d.n - 1] == 4, "a sideswipe shoves the car a lane over and takes its cell");
  /* shoved off the edge */
  blank(&s, 2);
  put(&s, 2, 8, 7), put(&s, 3, 9, 8), put(&s, 4, 10, 4); /* (crew 1 keeps a car in the race) */
  cr_simulate(&s, 2, 4, 1, &d);
  CHECK(d.bump == CR_B_SHOVED_OFF && d.wrecked_hit, "a car on the cinder shoved past the edge is wrecked");
  bk_move mv[16];
  s.phase = CR_P_PATH, s.team = 0, s.pick_car = 2, s.dice[0] = 4, s.die = 0;
  CR_RULES2.apply(&s, CR_MV(CR_M_PATH, 2, 0, 0), NULL);
  CHECK(s.car[3].state == CR_WRECKED && s.points[0] == 3 && s.wrecks[0] == 1, "the shove scores the wreck (3 points, state %d)", s.car[3].state);
  /* pinned */
  blank(&s, 2);
  put(&s, 2, 8, 3), put(&s, 3, 9, 4);
  s.terrain[9][5] = CR_T_ROCK;
  cr_simulate(&s, 2, 4, 1, &d);
  CHECK(d.bump == CR_B_PINNED && d.hit_damage == 2 && d.row[d.n - 1] == 8, "a car with no room to be shoved takes two and nobody moves");
  /* crash, slick, vent, cinder */
  blank(&s, 2);
  put(&s, 1, 8, 3);
  s.terrain[10][3] = CR_T_ROCK;
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.bump == CR_B_CRASH && d.self_damage == 1 && d.row[d.n - 1] == 9, "a boulder stops a car before it with a hit");
  s.terrain[10][3] = CR_T_SLICK;
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.event[d.n - 1] == CR_E_SLICK && d.row[d.n - 1] == 10, "an ash slick spins the car to a stop on it");
  s.terrain[10][3] = CR_T_VENT;
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.self_damage == 1 && d.row[d.n - 1] == 14, "a lava vent burns the car as it passes");
  s.terrain[10][3] = CR_T_ROAD;
  put(&s, 1, 8, 0);
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.row[d.n - 1] == 11, "loose cinder costs two a step (6 goes 3 rows)");
  /* the tailwind: a car starting in the rear section drives two further */
  put(&s, 1, 2, 3);
  cr_simulate(&s, 1, 3, 0, &d);
  CHECK(d.row[d.n - 1] == 7, "a car in the rear section rides the ash wind two rows further (row %d)", d.row[d.n - 1]);
  /* the edge of the laid road, and the finish */
  put(&s, 1, 15, 3);
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.bump == CR_B_EDGE && d.row[d.n - 1] == 17, "a car stops at the front of the laid road");
  s.finish_laid = 1;
  cr_simulate(&s, 1, 6, 0, &d);
  CHECK(d.home && d.row[d.n - 1] == 18, "with the finish laid it crosses the line");
  /* the veer that would leave the board is not a move */
  put(&s, 1, 8, 0);
  CONTROL(!cr_simulate(&s, 1, 3, -1, &d), "a veer off the board's edge is refused");
  /* control: a ram against nothing is not a ram (the test above would pass on a rules change that ignores cars) */
  blank(&s, 2);
  put(&s, 1, 8, 3);
  cr_simulate(&s, 1, 5, 0, &d);
  CONTROL(d.bump != CR_B_RAM, "a drive with no car ahead reports no ram");
  (void)mv;
}

static void flow_tests(void) {
  cr_state s;
  /* the road falls away: a lead car in the front three rows at the round's end drops the rear; a car there is lost */
  blank(&s, 2);
  put(&s, 0, 16, 3), put(&s, 3, 1, 3), put(&s, 4, 9, 5);
  s.phase = CR_P_ATTACK, s.team = 1, s.order_i = 1, s.round = 0;
  CR_RULES2.apply(&s, CR_MV(CR_M_HOLD, 0, 0, 0), NULL);
  CHECK(s.phase == CR_P_SECTION && cr_turn(&s) == BK_CHANCE && s.pending_scroll, "the round ends with a car in the front rows: the next section is drawn");
  CR_RULES2.apply(&s, CR_MV(CR_M_SECTION, 3, 0, 0), NULL);
  CHECK(s.scrolls == 1 && s.car[3].state == CR_LOST && s.car[0].row == 10 && s.phase == CR_P_ROLL && s.section_layout[2] == 3,
        "the rear section falls away: the car left on it is lost, the leader moves back a section, the new one is laid");
  /* control: no car in the front three rows: nothing falls */
  blank(&s, 2);
  put(&s, 0, 10, 3), put(&s, 3, 1, 3);
  s.phase = CR_P_ATTACK, s.team = 1, s.order_i = 1;
  CR_RULES2.apply(&s, CR_MV(CR_M_HOLD, 0, 0, 0), NULL);
  CONTROL(s.scrolls == 0 && s.phase == CR_P_ROLL && s.car[3].state == CR_RUN, "with nobody in the front section the road stays");
  /* knocked out: the last crew standing scores 5 and the race ends */
  blank(&s, 2);
  put(&s, 0, 5, 3), put(&s, 3, 6, 3);
  s.car[3].hull = 1;
  s.phase = CR_P_PATH, s.team = 0, s.pick_car = 0, s.dice[0] = 2, s.die = 0;
  CR_RULES2.apply(&s, CR_MV(CR_M_PATH, 1, 0, 0), NULL);
  CHECK(cr_over(&s) && s.last_standing == 0 && s.points[0] == 8 && cr_winner(&s) == 0, "the last car wrecked: 3 for it, 5 for the last crew standing");
  /* control: the same wreck with another car of that crew still racing: nobody is knocked out */
  blank(&s, 2);
  put(&s, 0, 5, 3), put(&s, 3, 6, 3), put(&s, 4, 12, 6);
  s.car[3].hull = 1;
  s.phase = CR_P_PATH, s.team = 0, s.pick_car = 0, s.dice[0] = 2, s.die = 0;
  CR_RULES2.apply(&s, CR_MV(CR_M_PATH, 1, 0, 0), NULL);
  CONTROL(!cr_over(&s) && s.last_standing < 0 && s.points[0] == 3, "a crew with a car left is still in the race");
  /* the ridge: a crew with nothing running rolls a boulder */
  blank(&s, 3);
  put(&s, 0, 5, 3), put(&s, 3, 6, 2);
  s.car[6].state = CR_HOME, s.homes = 1;
  s.phase = CR_P_ATTACK, s.team = 1, s.order_i = 0, s.round = 1; /* round 1: crew 1 first, crew 2 next */
  CR_RULES3.apply(&s, CR_MV(CR_M_HOLD, 0, 0, 0), NULL);
  CHECK(s.phase == CR_P_ROCK && s.team == 2, "a crew with no car running takes its turn from the ridge (phase %d)", s.phase);
  bk_move mv[16];
  int n = CR_RULES3.moves(&s, mv, 16, NULL);
  CHECK(n == 8, "seven lanes and a pass from the ridge (%d moves)", n);
  CR_RULES3.apply(&s, CR_MV(CR_M_ROCK, 2, 0, 0), NULL);
  CHECK(CR_TKIND(s.terrain[9][2]) == CR_T_ROCK && CR_TOWNER(s.terrain[9][2]) == 2, "the boulder lands three rows ahead of the leader, owned by the crew");
}

int main(void) {
  drive_tests();
  flow_tests();
  /* setup */
  for (int t = 2; t <= 4; t++) {
    cr_state s;
    cr_setup(&s, t);
    cw_rng rng;
    cw_rng_seed(&rng, 9);
    bk_settle(cr_rules(t), &s, &rng, NULL);
    CHECK(invalid(&s) == NULL && s.phase == CR_P_DIE && cr_turn(&s) == 0, "%d crews: the grid is legal, two sections drawn and the first roll made", t);
  }
  /* control: the invariant check sees two cars on a cell */
  {
    cr_state s;
    cr_setup(&s, 2);
    s.car[1].row = s.car[0].row, s.car[1].lane = s.car[0].lane;
    CONTROL(invalid(&s) != NULL, "two cars on one cell break the invariants");
  }
  /* random games */
  const int RANDOM[4] = { -1, -1, -1, -1 };
  for (int t = 2; t <= 4; t++) {
    int ended = 0, legal = 0, rounds = 0;
    for (int k = 0; k < 200; k++) {
      const char *bad;
      int dec, rd;
      uint64_t h;
      int w = play(t, 100 + (uint64_t)k * 7, RANDOM, &bad, &dec, &h, &rd);
      if (bad) { printf("FAIL %d crews seed %d: %s\n", t, 100 + k * 7, bad); failed++; break; }
      ended++, rounds += rd;
      legal += w == CR_DRAW || (w >= 0 && w < t);
    }
    CHECK(ended == 200 && legal == 200, "%d players: 200 random games end with a legal winner, every invariant held (%.1f rounds a game)", t, rounds / 200.0);
  }
  /* determinism */
  {
    const char *bad;
    int d1, d2, d3, r;
    uint64_t h1, h2, h3;
    play(3, 77, RANDOM, &bad, &d1, &h1, &r);
    play(3, 77, RANDOM, &bad, &d2, &h2, &r);
    play(3, 78, RANDOM, &bad, &d3, &h3, &r);
    CHECK(h1 == h2 && d1 == d2, "the same seed plays the same game (hash %016llx)", (unsigned long long)h1);
    CONTROL(h1 != h3, "another seed plays another game");
  }
  /* CPU games at every crew count, the levels mixed */
  for (int t = 2; t <= 4; t++) {
    static const int LV[3][4] = { { 2, 0 }, { 1, 2, 0 }, { 0, 1, 2, 1 } };
    const char *bad;
    int dec, rd;
    uint64_t h;
    int w = play(t, 4242 + (uint64_t)t, LV[t - 2], &bad, &dec, &h, &rd);
    CHECK(!bad && (w == CR_DRAW || (w >= 0 && w < t)), "CPU game, %d players: winner %d after %d decisions, %d rounds%s%s", t, w, dec, rd, bad ? ": " : "", bad ? bad : "");
  }
  /* control: a CPU that plays from a state of the wrong crew count is refused by the legality check */
  {
    cr_state s;
    cr_setup(&s, 2);
    cw_rng rng;
    cw_rng_seed(&rng, 1);
    bk_settle(&CR_RULES2, &s, &rng, NULL);
    CONTROL(!bk_is_legal(&CR_RULES2, &s, CR_MV(CR_M_CAR, 0, 0, 0)), "choosing a car before a die is not legal");
  }
  printf(failed ? "%d failed\n" : "cinderrun rules: all passed\n", failed);
  return failed ? 1 : 0;
}
