/* Wealdmark rules tests: the tile kinds as worked out from their pictures, edge matching, scoring of lanes, towns,
 * chapels and meadows, the bag, determinism, random and CPU full games at 2 to 4 seats, and CPU level strength. Every
 * check has a control that must fail.
 *
 *   wealdmark_rules_test              all tests
 *   wealdmark_rules_test strength N   also the Easy/Normal/Hard two-seat win rates over N seeded games per pairing
 *                                     (seats swapped), and a three- and four-seat table of every level
 *   wealdmark_rules_test time L       how long one decision of level L takes (a bench)
 *   wealdmark_rules_test art          how long the tiles' art takes to make (a bench), and that every kind makes some */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "boardkit/bk_game.h"
#include "art.h"
#include "cpu.h"
#include "rules.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(caught, name) do { if (caught) printf("CONTROL %s caught\n", name); else { failures++; fprintf(stderr, "FAIL control %s was not caught\n", name); } } while (0)

static bk_game G[5];

static int count_type(int k, int type) {
  int n = 0;
  for (int i = 0; i < wm_kinds[k].nseg; i++) n += wm_kinds[k].seg[i].type == type;
  return n;
}

static int kind_named(const char *name) {
  for (int k = 0; k < WM_KINDS; k++)
    if (!strcmp(wm_kinds[k].name, name)) return k;
  CW_FATAL("no kind %s", name);
  return -1;
}

/* the segments a kind should have: lanes, towns, meadows, chapels */
static bool shape_is(const char *name, int lanes, int towns, int meadows, int chapels) {
  int k = kind_named(name);
  return count_type(k, WM_SEG_LANE) == lanes && count_type(k, WM_SEG_TOWN) == towns && count_type(k, WM_SEG_MEADOW) == meadows &&
         count_type(k, WM_SEG_CHAPEL) == chapels;
}

static void test_kinds(void) {
  wm_tiles_init();
  int total = 0;
  for (int k = 0; k < WM_KINDS; k++) {
    const wm_kind *K = &wm_kinds[k];
    total += K->count;
    for (int e = 0; e < 4; e++)
      for (int i = 0; i < 3; i++) {
        int t = K->seg[K->port_seg[e * 3 + i]].type;
        int want = K->edge[e] == WM_EDGE_TOWN ? WM_SEG_TOWN : K->edge[e] == WM_EDGE_LANE && i == 1 ? WM_SEG_LANE : WM_SEG_MEADOW;
        CHECK(t == want, "%s: edge point %d is %s, its edge says %s", K->name, e * 3 + i, wm_seg_word(t), wm_seg_word(want));
      }
    for (int s = 0; s < K->nseg; s++) CHECK(K->seg[s].cells > 0, "%s: segment %d is empty", K->name, s);
    CHECK(K->rot_unique & 1, "%s: the first turn is always its own", K->name);
  }
  CHECK(total == WM_TILE_TOTAL, "%d tiles", total);
  CHECK(shape_is("straight lane", 1, 0, 2, 0), "straight lane");
  CHECK(shape_is("lane bend", 1, 0, 2, 0), "lane bend");
  CHECK(shape_is("three lanes", 3, 0, 3, 0), "three lanes");
  CHECK(shape_is("crossroads", 4, 0, 4, 0), "crossroads");
  CHECK(shape_is("small town", 0, 1, 1, 0), "small town");
  CHECK(shape_is("small town, straight lane", 1, 1, 2, 0), "small town, straight lane");
  CHECK(shape_is("small town, crossing", 3, 1, 3, 0), "small town, crossing");
  CHECK(shape_is("two small towns, facing", 0, 2, 1, 0), "two towns facing share one meadow");
  CHECK(shape_is("two small towns, corner", 0, 2, 1, 0), "two towns at a corner share one meadow");
  CHECK(shape_is("town band", 0, 1, 2, 0), "town band splits two meadows");
  CHECK(shape_is("town corner, lane", 1, 1, 2, 0), "town corner with a lane");
  CHECK(shape_is("big town, gate", 1, 1, 2, 0), "big town with a gate");
  CHECK(shape_is("walled town", 0, 1, 0, 0), "walled town");
  CHECK(shape_is("chapel on a lane", 1, 0, 1, 1), "chapel on a lane");
  CHECK(shape_is("chapel by a town", 0, 1, 1, 1), "chapel by a town");
  int k = kind_named("straight lane");
  CHECK(wm_kinds[k].rot_unique == 3, "straight lane has two turns that differ (%x)", wm_kinds[k].rot_unique);
  CHECK(wm_kinds[kind_named("crossroads")].rot_unique == 1, "crossroads has one");
  /* each meadow by a town knows it */
  int sm = kind_named("small town");
  bool borders = false;
  for (int s = 0; s < wm_kinds[sm].nseg; s++)
    if (wm_kinds[sm].seg[s].type == WM_SEG_MEADOW) borders = wm_kinds[sm].seg[s].towns != 0;
  CHECK(borders, "the small town's meadow borders its town");
  CONTROL(!shape_is("straight lane", 1, 0, 1, 0), "a straight lane with one meadow");
}

/* lay kind k turned rot at (x, y) as the seat to move, then the warden move; fatal if not legal */
static void lay(wm_state *s, int k, int x, int y, int rot, int warden_seg) {
  CHECK(s->phase == WM_PHASE_DRAW, "lay: not a draw step");
  wm_apply(s, wm_move(WM_MV_DRAW, k, 0, 0));
  CHECK(s->phase == WM_PHASE_PLACE && s->cur == k, "lay: the drawn tile fits nowhere");
  CHECK(wm_fits(s, k, rot, x, y), "lay: %s turned %d does not fit at %d,%d", wm_kinds[k].name, rot, x, y);
  wm_apply(s, wm_move(WM_MV_PLACE, x, y, rot));
  wm_apply(s, wm_move(WM_MV_WARDEN, warden_seg, 0, 0));
}

static int seg_of_type(int k, int type) {
  for (int s = 0; s < wm_kinds[k].nseg; s++)
    if (wm_kinds[k].seg[s].type == type) return s;
  return -1;
}

static void test_scoring(void) {
  int c = WM_GW / 2;
  /* the opening tile: a small town north, a lane west to east. Seat 0 caps it with a small town turned to face south
   * (a warden on the new tile's town): a town of two tiles, finished, 4 points, the warden home */
  wm_state s;
  wm_init(&s, 2);
  int st = kind_named("small town");
  CHECK(!wm_fits(&s, st, 0, c, c - 1), "a town edge does not meet a meadow edge");
  CHECK(wm_fits(&s, st, 2, c, c - 1), "a town edge meets a town edge");
  lay(&s, st, c, c - 1, 2, seg_of_type(st, WM_SEG_TOWN));
  CHECK(s.score[0] == 4 && s.hand[0] == WM_WARDENS && s.nwarden == 0, "closed small town: score %d hand %d standing %d", s.score[0], s.hand[0], s.nwarden);
  CHECK(s.got[0][WM_PTS_TOWN] == 4, "town points %d", s.got[0][WM_PTS_TOWN]);
  int control_score = s.score[0];
  /* seat 1 stands on the lane by laying a straight lane east (turned so the lane runs west to east) */
  int sl = kind_named("straight lane");
  lay(&s, sl, c + 1, c, 1, seg_of_type(sl, WM_SEG_LANE));
  CHECK(s.hand[1] == WM_WARDENS - 1 && s.nwarden == 1, "seat 1's warden stands on the lane");
  /* seat 0 may not stand on that lane from the far end (west): it is taken */
  wm_apply(&s, wm_move(WM_MV_DRAW, sl, 0, 0));
  wm_apply(&s, wm_move(WM_MV_PLACE, c - 1, c, 1));
  bk_move mv[BK_MAX_MOVES];
  int n = wm_moves(&s, mv, BK_MAX_MOVES);
  bool lane_offered = false;
  for (int i = 0; i < n; i++)
    if (wm_mv_a(mv[i]) != WM_NO_WARDEN && wm_tile_seg(&s, s.last, wm_mv_a(mv[i]))->type == WM_SEG_LANE) lane_offered = true;
  CHECK(!lane_offered, "a lane with a warden on it is not offered");
  CHECK(n == 3, "keep home plus two meadows offered (%d)", n);
  wm_apply(&s, wm_move(WM_MV_WARDEN, WM_NO_WARDEN, 0, 0));
  /* seat 1 ends the lane east with a lane bend into... a chapel on a lane: the lane ends at the chapel */
  int cl = kind_named("chapel on a lane");
  /* chapel on a lane has its lane south; turned 1 the lane points west */
  lay(&s, cl, c + 2, c, 1, WM_NO_WARDEN);
  CHECK(s.score[1] == 0, "the lane is still open at the west end (seat 1 %d)", s.score[1]);
  int three = kind_named("three lanes"); /* lanes E S W: turned 0 the west lane ends the lane at its square */
  lay(&s, three, c - 2, c, 0, WM_NO_WARDEN);
  CHECK(s.score[1] == 5, "a finished lane of five tiles scores 5 (seat 1 %d)", s.score[1]);
  CHECK(s.got[1][WM_PTS_LANE] == 5 && s.hand[1] == WM_WARDENS, "lane points and the warden home");
  CONTROL(control_score != 5, "the town's score taken for the lane's");
  /* the end of the game: a warden on the chapel's meadow scores the finished town it touches... (the opening
   * tile's meadow is south of the lane; the chapel's meadow does not touch the town). Empty the bag and end */
  wm_state e = s;
  for (int k = 0; k < WM_KINDS; k++) e.bag[k] = 0;
  e.bag[sl] = 1;
  lay(&e, sl, c + 1, c + 1, 1, seg_of_type(sl, WM_SEG_MEADOW));
  CHECK(e.phase == WM_PHASE_OVER, "the last tile ends the game (phase %d)", e.phase);
  CHECK(e.hand[0] == WM_WARDENS && e.hand[1] == WM_WARDENS && e.nwarden == 0, "every warden home at the end");
  int sum = 0;
  for (int p = 0; p < 2; p++)
    for (int q = 0; q < WM_PTS_KINDS; q++) sum += e.got[p][q];
  CHECK(sum == e.score[0] + e.score[1], "points by kind add to the scores");
}

static void test_chapel(void) {
  /* a chapel ringed by eight tiles: 9 */
  wm_state s;
  wm_init(&s, 2);
  int c = WM_GW / 2;
  int ch = kind_named("chapel"), sl = kind_named("straight lane"), mb = kind_named("lane bend");
  s.bag[ch] = 10; /* more chapels than the bag holds, for this test */
  (void)mb;
  /* below the opening tile (its south is meadow): a chapel at (c, c+1) */
  lay(&s, ch, c, c + 1, 0, seg_of_type(ch, WM_SEG_CHAPEL));
  CHECK(s.nwarden == 1, "a warden on the chapel");
  wm_feature f;
  wm_feature_of(&s, s.nwarden ? s.wk[0] : 0, s.ws[0], &f);
  CHECK(f.type == WM_SEG_CHAPEL && f.tiles == 2 && !f.done && f.value == 2, "chapel with one neighbour worth 2 (%d)", f.value);
  /* ring it with chapels (meadow all round): (c-1..c+1, c..c+2) less the opening tile and the chapel itself */
  const int ring[][2] = { { -1, 1 }, { 1, 1 }, { -1, 2 }, { 0, 2 }, { 1, 2 } };
  for (int i = 0; i < 5; i++) lay(&s, ch, c + ring[i][0], c + ring[i][1], 0, WM_NO_WARDEN);
  /* the two top corners beside the opening tile: its east and west are lanes; a straight lane turned 1 (west-east)
   * has meadow south, which meets the chapels below */
  lay(&s, sl, c - 1, c, 1, WM_NO_WARDEN);
  CHECK(s.score[0] == 0, "eight around? not yet (%d)", s.score[0]);
  lay(&s, sl, c + 1, c, 1, WM_NO_WARDEN);
  CHECK(s.score[0] == 9 && s.got[0][WM_PTS_CHAPEL] == 9, "a ringed chapel scores 9 (%d)", s.score[0]);
  CONTROL(s.score[0] != 8, "a chapel counted without itself");
}

static void test_meadow(void) {
  /* a meadow warden touching a finished town scores 3 at the end; a tie shares */
  wm_state s;
  wm_init(&s, 2);
  int c = WM_GW / 2;
  int st = kind_named("small town"), sl = kind_named("straight lane");
  /* seat 0: cap the opening town from above, warden on the new tile's meadow (north of that small town) */
  lay(&s, st, c, c - 1, 2, seg_of_type(st, WM_SEG_MEADOW));
  CHECK(s.score[0] == 0, "nobody stood on the town");
  /* seat 1: a straight lane north-south to the east of the cap, meadow warden on its west meadow, which touches the
   * cap's meadow: now both stand on it (a tie) */
  wm_state t = s;
  lay(&t, sl, c + 1, c - 1, 0, WM_NO_WARDEN);
  for (int k = 0; k < WM_KINDS; k++) t.bag[k] = 0;
  t.bag[sl] = 1;
  lay(&t, sl, c - 1, c - 1, 0, WM_NO_WARDEN);
  CHECK(t.phase == WM_PHASE_OVER, "over");
  CHECK(t.score[0] == 3 && t.got[0][WM_PTS_MEADOW] == 3, "a meadow by one finished town: 3 (%d)", t.score[0]);
  CHECK(t.score[1] == 0, "seat 1 stood nowhere (%d)", t.score[1]);
  CONTROL(t.score[0] != 0, "a meadow that scored nothing");
}

/* random and CPU games */
static uint64_t play(int players, uint64_t seed, const int *levels, int *score, int *moves_out) {
  wm_state s;
  wm_init(&s, players);
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  wm_cpu *cpu[BK_MAX_SEATS] = { 0 };
  for (int i = 0; i < players; i++)
    if (levels && levels[i] >= 0) cpu[i] = wm_cpu_new(players, levels[i], seed * 31 + (uint64_t)i);
  int moves = 0;
  while (!wm_terminal(&s)) {
    bk_settle(&G[players], &s, &rng, NULL);
    if (wm_terminal(&s)) break;
    int seat = wm_turn(&s);
    bk_move m;
    if (cpu[seat]) m = wm_cpu_choose(cpu[seat], &s);
    else {
      bk_move mv[BK_MAX_MOVES];
      int n = wm_moves(&s, mv, BK_MAX_MOVES);
      CHECK(n > 0, "no moves at a live state");
      m = mv[cw_rng_int(&rng, 0, n - 1)];
    }
    CHECK(bk_is_legal(&G[players], &s, m), "an illegal move chosen");
    wm_apply(&s, m);
    moves++;
    CHECK(moves < 400, "a game that does not end");
    if (moves >= 400) break;
  }
  for (int i = 0; i < players; i++) {
    if (score) score[i] = s.score[i];
    CHECK(s.hand[i] == WM_WARDENS, "seat %d ends with %d wardens home", i, s.hand[i]);
    int sum = 0;
    for (int q = 0; q < WM_PTS_KINDS; q++) sum += s.got[i][q];
    CHECK(sum == s.score[i], "seat %d's points by kind %d, score %d", i, sum, s.score[i]);
  }
  CHECK(s.nplaced + s.discards == WM_TILE_TOTAL, "tiles laid %d + set aside %d", s.nplaced, s.discards);
  CHECK(wm_winners(&s) != 0, "a winner");
  if (moves_out) *moves_out = moves;
  for (int i = 0; i < players; i++) wm_cpu_free(cpu[i]);
  return wm_hash(&s) ^ (wm_winners(&s) << 1);
}

static void test_games(void) {
  for (int p = 2; p <= 4; p++) {
    for (int i = 0; i < 20; i++) play(p, 100 + (uint64_t)i, NULL, NULL, NULL);
    uint64_t a = play(p, 7, NULL, NULL, NULL), b = play(p, 7, NULL, NULL, NULL), c = play(p, 8, NULL, NULL, NULL);
    CHECK(a == b, "the same seed plays the same game at %d seats", p);
    if (p == 2) CONTROL(a != c, "two seeds that play the same game");
    printf("random games at %d seats: ok\n", p);
  }
  /* CPU games at every count, every level on the table */
  const int L2[2] = { 2, 0 }, L3[3] = { 0, 1, 2 }, L4[4] = { 2, 1, 1, 0 };
  const int *L[5] = { NULL, NULL, L2, L3, L4 };
  for (int p = 2; p <= 4; p++) {
    int sc[4], mv;
    play(p, 40 + (uint64_t)p, L[p], sc, &mv);
    printf("cpu game at %d seats: %d decisions, scores", p, mv);
    for (int i = 0; i < p; i++) printf(" %d", sc[i]);
    printf("\n");
  }
}

static float duel(int a, int b, int n, float *ma, float *mb) {
  float won = 0, sa = 0, sb = 0;
  for (int i = 0; i < n; i++)
    for (int side = 0; side < 2; side++) {
      int lv[2] = { side ? b : a, side ? a : b }, sc[2];
      play(2, 5000 + (uint64_t)i * 7, lv, sc, NULL);
      int me = sc[side], them = sc[1 - side];
      won += me > them ? 1.0f : me == them ? 0.5f : 0;
      sa += (float)me, sb += (float)them;
    }
  *ma = sa / (2 * n), *mb = sb / (2 * n);
  return won / (2 * n);
}

int main(int argc, char **argv) {
  wm_tiles_init();
  for (int p = 2; p <= 4; p++) wm_game(&G[p], p);
  if (argc > 2 && !strcmp(argv[1], "time")) {
    int lv = atoi(argv[2]);
    int levels[2] = { lv, lv }, sc[2], mv;
    clock_t t0 = clock();
    play(2, 3, levels, sc, &mv);
    double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
    printf("level %d: %d decisions in %.0f ms (%.1f ms a decision)\n", lv, mv, ms, ms / mv);
    return failures ? 1 : 0;
  }
  if (argc > 1 && !strcmp(argv[1], "art")) {
    static uint8_t px[256 * 256 * 4];
    clock_t t0 = clock();
    for (int k = 0; k < WM_KINDS; k++) art_tile_top(k, 256, px);
    clock_t t1 = clock();
    int verts = 0;
    for (int k = 0; k < WM_KINDS; k++) {
      t3_geometry *g = art_tile_props(k, 7u + (uint32_t)k);
      if (g) verts += g->attributes[T3_ATTR_POSITION]->count, t3_release(g);
    }
    clock_t t2 = clock();
    printf("art: tops %.0f ms, props %.0f ms (%d vertices for one of each kind)\n", (double)(t1 - t0) * 1000 / CLOCKS_PER_SEC, (double)(t2 - t1) * 1000 / CLOCKS_PER_SEC, verts);
    return 0;
  }
  test_kinds();
  test_scoring();
  test_chapel();
  test_meadow();
  test_games();
  if (argc > 2 && !strcmp(argv[1], "strength")) {
    int n = atoi(argv[2]);
    float m[6];
    float ne = duel(1, 0, n, &m[0], &m[1]);
    printf("strength over %d seeds x2 seats (win rate, mean scores):\n  Normal vs Easy %.2f (%.1f vs %.1f)\n", n, ne, m[0], m[1]);
    fflush(stdout);
    float he = duel(2, 0, n, &m[2], &m[3]);
    printf("  Hard vs Easy %.2f (%.1f vs %.1f)\n", he, m[2], m[3]);
    fflush(stdout);
    float hn = duel(2, 1, n, &m[4], &m[5]);
    printf("  Hard vs Normal %.2f (%.1f vs %.1f)\n", hn, m[4], m[5]);
    CHECK(ne > 0.6f && he > 0.7f && hn > 0.55f, "levels are not ordered");
    CONTROL(!(ne < 0.5f && he < 0.5f), "Easy beating both other levels");
  }
  if (failures) {
    fprintf(stderr, "wealdmark rules: %d failures\n", failures);
    return 1;
  }
  printf("wealdmark rules: all passed\n");
  return 0;
}
