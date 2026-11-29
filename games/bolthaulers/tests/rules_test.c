/* Bolt Haulers rules tests: headless, seeded. Each check names what it proves; each group has a control that must
 * fail (CONTROL ... caught). tests/bolthaulers-rules.mjs builds and runs this. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "rules.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(cond, ...) do { CHECK(cond, __VA_ARGS__); if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } } while (0)

static const bk_game *G = &BH_RULES;

static int bag_total0(void) {
  int n = 0;
  for (int d = 0; d < BH_DESIGNS; d++) n += bh_designs[d].count;
  return n;
}

/* the laws of a state: hulls hold together, tiles are conserved, the phase is sane */
static bool invariants(const bh_state *st, char *why, size_t cap) {
  if (st->phase > BH_P_OVER) { snprintf(why, cap, "phase %d", st->phase); return false; }
  bool building = st->phase == BH_P_PICK || st->phase == BH_P_PLACE || st->phase == BH_P_REFILL;
  int tiles = 0;
  for (int s = 0; s < st->players; s++) {
    const bh_seat *p = &st->s[s];
    for (int c = 0; c < BH_CELLS; c++) {
      const bh_cell *x = &p->cell[c];
      if (x->design == BH_NONE) continue;
      if (x->design != BH_D_COCKPIT) tiles++;
      if (st->phase != BH_P_OVER && !bh_in_frame(st->round, c)) { snprintf(why, cap, "seat %d tile outside the frame at %d", s, c); return false; }
      int r = c / BH_W, col = c % BH_W;
      for (int d = 0; d < 4; d++) {
        int nr = r + (d == BH_S) - (d == BH_N), nc = col + (d == BH_E) - (d == BH_WEST);
        if (nr < 0 || nr >= BH_H || nc < 0 || nc >= BH_W) continue;
        const bh_cell *y = &p->cell[nr * BH_W + nc];
        if (y->design == BH_NONE) continue;
        int a = bh_side_of(x, d), b = bh_side_of(y, (d + 2) & 3);
        bool ok = (a == 0) == (b == 0);
        if (!ok) { snprintf(why, cap, "seat %d cells %d and %d clash (%d vs %d)", s, c, nr * BH_W + nc, a, b); return false; }
        if (bh_barrel_dir(x) == d) { snprintf(why, cap, "seat %d: a tile past the nozzle or barrel at %d", s, c); return false; }
      }
      const bh_design *dz = &bh_designs[x->design];
      if ((dz->kind == BH_K_CABIN || dz->kind == BH_K_COCKPIT) && x->crew > dz->cap) { snprintf(why, cap, "crew over the bunks"); return false; }
      if (dz->kind == BH_K_BATTERY && x->charge > dz->cap) { snprintf(why, cap, "charge over the cap"); return false; }
      if ((dz->kind == BH_K_ENGINE || dz->kind == BH_K_ENGINE2) && x->turn != 0) { snprintf(why, cap, "a turned thruster"); return false; }
    }
    if (building && p->cell[BH_COCKPIT_CELL].design != BH_D_COCKPIT) { snprintf(why, cap, "seat %d lost its cockpit while building", s); return false; }
    if (st->phase == BH_P_DECIDE || st->phase == BH_P_ROLL || st->phase == BH_P_DRAW) {
      if (p->flying && p->cell[BH_COCKPIT_CELL].design != BH_D_COCKPIT) { snprintf(why, cap, "seat %d flies without a cockpit", s); return false; }
    }
  }
  if (building) {
    int lost = 0;
    for (int s = 0; s < st->players; s++) lost += st->s[s].lost;
    int t = tiles + st->scrapped + lost + (st->held != BH_NONE);
    for (int i = 0; i < BH_YARD; i++) t += st->yard[i] != BH_NONE;
    for (int d = 0; d < BH_DESIGNS; d++) t += st->bag[d];
    if (t != bag_total0()) { snprintf(why, cap, "tiles %d, expected %d", t, bag_total0()); return false; }
    if (st->phase == BH_P_PICK && st->s[st->seat].locked) { snprintf(why, cap, "a locked seat to pick"); return false; }
  }
  return true;
}

static bk_move random_move(const bh_state *st, cw_rng *r) {
  bk_move mv[BK_MAX_MOVES];
  int n = bh_moves(st, mv, BK_MAX_MOVES, NULL);
  if (n <= 0) { fprintf(stderr, "no moves in phase %d\n", st->phase); exit(2); }
  /* lean on taking tiles over locking so random hulls grow */
  if (st->phase == BH_P_PICK && n > 1 && cw_rng_int(r, 0, 9) > 0) return mv[cw_rng_int(r, 0, n - 2)];
  if (st->phase == BH_P_PLACE && n > 1 && cw_rng_int(r, 0, 9) > 0) return mv[cw_rng_int(r, 0, n - 2)];
  return mv[cw_rng_int(r, 0, n - 1)];
}

/* a whole game of random moves: every state keeps the laws, every listed move is legal, the game ends */
static int random_game(int players, uint64_t seed, bool corrupt, int *moves_out) {
  bh_state st;
  bh_new(&st, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  bk_settle(G, &st, &r, NULL);
  char why[160];
  int moves = 0;
  while (!bh_terminal(&st, NULL)) {
    if (!invariants(&st, why, sizeof why)) { if (!corrupt) fprintf(stderr, "seed %llu move %d: %s\n", (unsigned long long)seed, moves, why); return -1; }
    bk_move m = random_move(&st, &r);
    if (!bk_is_legal(G, &st, m)) { fprintf(stderr, "listed move not legal\n"); return -1; }
    bh_apply(&st, m, NULL);
    bk_settle(G, &st, &r, NULL);
    if (corrupt && st.phase == BH_P_PICK && moves > 10) { /* a tile bolted against a smooth side */
      bh_seat *p = &st.s[st.seat];
      p->cell[BH_COCKPIT_CELL - BH_W].design = 22; /* a cannon whose barrel points into the cockpit */
      p->cell[BH_COCKPIT_CELL - BH_W].turn = 2;
    }
    if (++moves > 20000) { fprintf(stderr, "game too long\n"); return -1; }
  }
  if (!invariants(&st, why, sizeof why)) return -1;
  *moves_out = moves;
  return bh_winners(&st);
}

static void test_setup(void) {
  CHECK(bh_frame_cells(0) == 12 && bh_frame_cells(1) == 18 && bh_frame_cells(2) == 27, "frames 12/18/27 cells (%d %d %d)", bh_frame_cells(0), bh_frame_cells(1), bh_frame_cells(2));
  for (int r = 0; r < 3; r++) CHECK(bh_in_frame(r, BH_COCKPIT_CELL), "the cockpit cell is in frame %d", r);
  for (int pl = 2; pl <= 4; pl++) {
    bh_state st;
    bh_new(&st, pl);
    cw_rng r;
    cw_rng_seed(&r, 7);
    int n = bk_settle(G, &st, &r, NULL);
    int y = 0;
    for (int i = 0; i < BH_YARD; i++) y += st.yard[i] != BH_NONE;
    CHECK(n == BH_YARD && y == BH_YARD && st.phase == BH_P_PICK, "%d players: the yard opens with %d tiles after %d draws", pl, y, n);
    char why[160];
    CHECK(invariants(&st, why, sizeof why), "%d players: setup keeps the laws (%s)", pl, why);
  }
  /* the design table: a nozzle or barrel side is smooth, every tile has a clamp */
  for (int d = 0; d < BH_DESIGNS; d++) {
    const bh_design *x = &bh_designs[d];
    int clamps = x->side[0] + x->side[1] + x->side[2] + x->side[3];
    CHECK(clamps > 0, "design %d has a clamp", d);
    if (x->kind == BH_K_ENGINE || x->kind == BH_K_ENGINE2) CHECK(x->side[BH_S] == 0, "design %d: the nozzle side is smooth", d);
    if (x->kind == BH_K_CANNON || x->kind == BH_K_CANNON2) CHECK(x->side[BH_N] == 0, "design %d: the barrel side is smooth", d);
  }
  for (int rd = 0; rd < 3; rd++) {
    int n = 0;
    for (int i = 0; i < BH_NCARDS; i++) n += bh_cards[i].round_mask >> rd & 1;
    CHECK(n >= bh_route_cards(rd), "round %d deck holds %d cards for %d draws", rd, n, bh_route_cards(rd));
  }
  printf("ok   setup\n");
}

/* an empty hull to test placement on (round 3's frame) */
static void bare(bh_state *st) {
  bh_new(st, 2);
  st->round = 2;
  st->phase = BH_P_PLACE;
}

static void test_placement(void) {
  bh_state st;
  bare(&st);
  /* design 1: a bunk with single clamps all round, joins the cockpit's universal port */
  CHECK(bh_can_place(&st, 0, 1, BH_COCKPIT_CELL - 1, 0), "a bunk bolts on west of the cockpit");
  CHECK(!bh_can_place(&st, 0, 1, 0, 0), "a tile far from the hull is refused");
  /* design 3 (N uni, E one, S smooth, W one) turned so its smooth side faces the cockpit: refused */
  int smooth_to_east = -1;
  for (int t = 0; t < 4; t++)
    if (bh_designs[3].side[(BH_E - t) & 3] == BH_SMOOTH) smooth_to_east = t;
  CHECK(smooth_to_east >= 0 && !bh_can_place(&st, 0, 3, BH_COCKPIT_CELL - 1, smooth_to_east), "a smooth side against a clamp is refused");
  /* a thruster only with its nozzle back, and nothing behind it */
  int eng = 9; /* N one, W one */
  CHECK(bh_can_place(&st, 0, eng, BH_COCKPIT_CELL + BH_W, 0) && !bh_can_place(&st, 0, eng, BH_COCKPIT_CELL + BH_W, 1), "a thruster bolts on nozzle back only");
  bh_cell *x = &st.s[0].cell[BH_COCKPIT_CELL + BH_W];
  x->design = (uint8_t)eng, x->turn = 0;
  /* the cell behind the nozzle stays open: a girder with clamps everywhere cannot go there */
  CHECK(!bh_can_place(&st, 0, 44, BH_COCKPIT_CELL + 2 * BH_W, 0), "the cell behind a nozzle stays open");
  /* a bunk with a smooth west side next to a clamp is refused there, and fits turned */
  bh_state s2;
  bare(&s2);
  s2.s[0].cell[BH_COCKPIT_CELL - 1].design = 2; /* clamps all round */
  CHECK(!bh_can_place(&s2, 0, 6, BH_COCKPIT_CELL - 2, 1) && bh_can_place(&s2, 0, 1, BH_COCKPIT_CELL - 2, 0), "a smooth side never meets a clamp; clamps bolt together");
  /* the canonical list leaves no two turns of a symmetric tile */
  bk_move mv[BK_MAX_MOVES];
  int n = bh_place_options(&st, 0, 44, mv, BK_MAX_MOVES); /* the all-universal girder */
  int at_west = 0;
  for (int i = 0; i < n; i++) at_west += bk_move_field(mv[i], 1) == BH_COCKPIT_CELL - 1;
  CHECK(at_west == 1, "a symmetric girder has one placement per cell (%d)", at_west);
  /* CONTROL: a game whose hull gets a tile bolted against the wrong side must break the laws */
  int moves;
  CONTROL(random_game(3, 11, true, &moves) == -1, "a clashing tile breaks the hull laws");
  printf("ok   placement\n");
}

/* knock off through the real flow: a Rock Squall pebble down the column of an open clamp */
static void test_knock_flow(void) {
  bh_state st;
  bh_new(&st, 2);
  st.round = 2;
  for (int s = 0; s < 2; s++) {
    bh_seat *p = &st.s[s];
    for (int k = 1; k <= 2; k++) p->cell[BH_COCKPIT_CELL - BH_W * k].design = 44; /* girders north, column 3 */
    p->cell[BH_COCKPIT_CELL - BH_W * 2 - 1].design = 1;                           /* a bunk west of the top girder */
    p->cell[BH_COCKPIT_CELL + BH_W].design = 12;                                   /* a thruster behind */
    p->lock_rank = (uint8_t)s, p->locked = 1;
  }
  st.nlocked = 2;
  /* fly: Boulder Line (card 7): a boulder from the north then a pebble from the south */
  memset(st.yard, BH_NONE, sizeof st.yard);
  memset(st.bag, 0, sizeof st.bag);
  st.phase = BH_P_PICK;
  st.seat = 0;
  /* both locked: the next builder call starts the flight */
  bh_apply(&st, bh_mv(BH_MV_PASS, 0, 0), NULL); /* seat 0 already locked: pass keeps it so and starts the flight */
  CHECK(st.phase == BH_P_DRAW && st.s[0].flying && st.s[0].pos == 6 && st.s[1].pos == 4, "the flight opens in lock order (pos %d %d)", st.s[0].pos, st.s[1].pos);
  CHECK(st.s[0].cell[BH_COCKPIT_CELL].crew == 2 && st.s[0].cell[BH_COCKPIT_CELL - 2 * BH_W - 1].crew == 2, "bunks fill with two crew");
  bh_apply(&st, bh_mv(BH_MV_CARD, 7, 0), NULL);
  CHECK(st.phase == BH_P_ROLL, "a rock card rolls for its line");
  bh_apply(&st, bh_mv(BH_MV_LINE, 7, 0), NULL); /* column 3: the top girder */
  bh_seat *p = &st.s[0];
  CHECK(p->cell[BH_COCKPIT_CELL - 2 * BH_W].design == BH_NONE && p->hit_kind == BH_HIT_KNOCK, "the boulder knocks off the top girder");
  CHECK(p->cell[BH_COCKPIT_CELL - 2 * BH_W - 1].design == BH_NONE && p->lost == 2, "the bunk joined only through it drifts away (lost %d)", p->lost);
  CONTROL(p->cell[BH_COCKPIT_CELL - BH_W].design != BH_NONE, "the girder still joined to the cockpit stays (a split that took it would be caught)");
  CHECK(st.phase == BH_P_ROLL, "the second rock rolls");
  bh_apply(&st, bh_mv(BH_MV_LINE, 7, 0), NULL); /* pebble from the south, column 3: the thruster's nozzle side is smooth */
  CHECK(p->hit_kind == BH_HIT_GLANCE && p->cell[BH_COCKPIT_CELL + BH_W].design != BH_NONE, "a pebble glances off a smooth side");
  printf("ok   knock and split\n");
}

static void test_random_games(void) {
  for (int pl = 2; pl <= 4; pl++) {
    int ok = 0, total_moves = 0;
    for (int g = 0; g < 60; g++) {
      int moves = 0, w = random_game(pl, 1000u * (uint64_t)pl + (uint64_t)g, false, &moves);
      CHECK(w > 0 && w < (1 << pl), "%d players game %d ends with a legal winner (%d)", pl, g, w);
      ok += w > 0, total_moves += moves;
    }
    printf("ok   %d players: %d random games end with a winner (%d moves each)\n", pl, ok, total_moves / 60);
  }
}

static uint64_t cpu_game(int players, const int *levels, uint64_t seed, int *winners, int *credits, int *moves_out) {
  bh_state st;
  bh_new(&st, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  bk_settle(G, &st, &r, NULL);
  int moves = 0;
  char why[160];
  while (!bh_terminal(&st, NULL)) {
    bk_move m = bh_cpu_move(&st, levels[st.seat], bk_seed_mix(seed, (uint64_t)moves), NULL);
    if (!bk_is_legal(G, &st, m)) { fprintf(stderr, "cpu move not legal\n"); exit(2); }
    bh_state before = st;
    bh_apply(&st, m, NULL);
    bk_settle(G, &st, &r, NULL);
    if (!invariants(&st, why, sizeof why)) { fprintf(stderr, "cpu game: %s\n", why); exit(2); }
    moves++;
    if (getenv("BH_TRACE")) {
      static int prev = -1;
      char lab[96];
      int k = bh_mv_kind(m);
      if (k == BH_MV_SCRAP && getenv("BH_TRACE")[0] == 0x33) { static int shown; bk_move t[BK_MAX_MOVES]; if (!bh_place_options(&before, before.seat, before.held, t, BK_MAX_MOVES) && shown++ < 3) {
          const bh_seat *p = &before.s[before.seat]; printf("round %d seat %d forced scrap of design %d (kind %d sides %d%d%d%d); open %d\n", before.round, before.seat, before.held, bh_designs[before.held].kind, bh_designs[before.held].side[0],bh_designs[before.held].side[1],bh_designs[before.held].side[2],bh_designs[before.held].side[3], bh_open_cells(&before, before.seat));
          for (int r = 0; r < BH_H; r++) { for (int q = 0; q < 3; q++) { for (int cc = 0; cc < BH_W; cc++) { const bh_cell *x = &p->cell[r*BH_W+cc]; if (x->design == BH_NONE) { printf(bh_in_frame(before.round, r*BH_W+cc) ? " . . " : "     "); continue; }
            int n = bh_side_of(x,0), e = bh_side_of(x,1), s = bh_side_of(x,2), w = bh_side_of(x,3);
            if (q == 0) printf("  %c  ", n ? 0x23 : 0x2d); else if (q == 1) printf("%c %d %c", w ? 0x23 : 0x7c, bh_designs[x->design].kind, e ? 0x23 : 0x7c); else printf("  %c  ", s ? 0x23 : 0x2d); } printf("\n"); } }
          printf("yard:"); for (int i = 0; i < BH_YARD; i++) if (before.yard[i] != BH_NONE) printf(" %d(k%d %d%d%d%d)", before.yard[i], bh_designs[before.yard[i]].kind, bh_designs[before.yard[i]].side[0], bh_designs[before.yard[i]].side[1], bh_designs[before.yard[i]].side[2], bh_designs[before.yard[i]].side[3]); printf("\n"); } }
      if (k == BH_MV_SCRAP) { bk_move t[BK_MAX_MOVES]; static int forced, chosen; if (bh_place_options(&before, before.seat, before.held, t, BK_MAX_MOVES)) chosen++; else forced++; if (getenv("BH_TRACE")[0] == 0x32) printf("scraps forced %d chosen %d\n", forced, chosen); }
      if (k != BH_MV_PLACE && k != BH_MV_PICK) { bh_label(&st, m, lab, sizeof lab, NULL); printf("    seat %d: %s\n", st.seat, lab); }
      bool b_now = st.phase <= BH_P_REFILL, b_prev = prev >= 0 && prev <= BH_P_REFILL;
      if (b_prev && !b_now) {
        printf("round %d launch:", st.round + 1);
        for (int s = 0; s < players; s++) { bh_stats h; bh_hull_stats(&st.s[s], &h); printf(" [s%d rank %d tiles %d thrust %d+%d fire %d crew %d holds %d exp %d turns %d]", s, st.s[s].lock_rank, h.tiles, h.thrust1, h.engines2, h.fire_half, h.crew, h.holds, h.exposed, st.s[s].turns); }
        printf("\n");
      }
      if (!b_prev && prev >= 0 && b_now) {
        printf("payday:"); for (int s = 0; s < players; s++) printf(" [s%d credits %d place %d tidy %d cargo %d lost %d]", s, st.s[s].credits, st.s[s].pay_place, st.s[s].pay_tidy, st.s[s].pay_cargo, st.s[s].pay_lost); printf("\n");
      }
      if (st.card != BH_NONE && st.phase != BH_P_DRAW) { static int lc = -1; if (lc != st.card) printf("  card %s\n", bh_cards[st.card].name); lc = st.card; }
      prev = st.phase;
    }
  }
  *winners = bh_winners(&st);
  for (int s = 0; s < players; s++) credits[s] = st.s[s].credits;
  *moves_out = moves;
  return bk_hash(G, &st);
}

static void test_cpu_games(void) {
  for (int pl = 2; pl <= 4; pl++) {
    int lv[4] = { 2, 1, 0, 1 }, w, cr[4], mv;
    uint64_t h1 = cpu_game(pl, lv, 77, &w, cr, &mv);
    CHECK(w > 0 && w < (1 << pl), "%d players: a CPU game ends with a legal winner", pl);
    int w2, cr2[4], mv2;
    uint64_t h2 = cpu_game(pl, lv, 77, &w2, cr2, &mv2);
    CHECK(h1 == h2 && w == w2, "%d players: the same seed plays the same game", pl);
    int w3, cr3[4], mv3;
    uint64_t h3 = cpu_game(pl, lv, 78, &w3, cr3, &mv3);
    CONTROL(h3 != h1, "%d players: another seed plays another game", pl);
    printf("ok   %d players CPU game: winners %x, credits %d %d %d %d, %d moves\n", pl, w, cr[0], cr[1], pl > 2 ? cr[2] : 0, pl > 3 ? cr[3] : 0, mv);
  }
}

/* win rates: level a against level b, seats swapped, N games each way */
static void strength(int players, int a, int b, int n) {
  int wins_a = 0, wins_b = 0, draws = 0;
  for (int g = 0; g < n; g++) {
    int lv[4];
    for (int s = 0; s < players; s++) lv[s] = ((s + g) % 2 == 0) ? a : b;
    int w, cr[4], mv;
    cpu_game(players, lv, 5000u + (uint64_t)g, &w, cr, &mv);
    int wa = 0, wb = 0;
    for (int s = 0; s < players; s++)
      if (w >> s & 1) { if (lv[s] == a) wa = 1; else wb = 1; }
    if (getenv("BH_SHOW")) printf("  game %d: credits %d %d %d %d levels %d %d moves %d\n", g, cr[0], cr[1], players > 2 ? cr[2] : 0, players > 3 ? cr[3] : 0, lv[0], lv[1], mv);
    if (wa && wb) draws++;
    else wins_a += wa, wins_b += wb;
  }
  printf("strength %d players: level %d vs level %d over %d games: %d wins to %d (%d shared)\n", players, a, b, n, wins_a, wins_b, draws);
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "--probe2")) {
    bh_state st; bh_new(&st, 3); cw_rng r; cw_rng_seed(&r, 77); bk_settle(G, &st, &r, NULL);
    int shown = 0;
    for (int i = 0; i < 400 && !bh_terminal(&st, NULL) && shown < 2; i++) {
      bk_move m = bh_cpu_move(&st, 2, bk_seed_mix(77, (uint64_t)i), NULL);
      if (st.phase == BH_P_PICK && bh_mv_kind(m) == BH_MV_PICK) {
        bk_move t[BK_MAX_MOVES];
        if (!bh_place_options(&st, st.seat, st.yard[bk_move_field(m, 1)], t, BK_MAX_MOVES)) {
          shown++;
          cw_search_options o; bh_cpu_options(2, 3, &o); o.seed = 1; if (getenv("BH_NODES")) o.max_nodes = atoll(getenv("BH_NODES")); if (getenv("BH_DEPTH")) o.max_depth = atoi(getenv("BH_DEPTH")); cw_search *s = cw_search_new(bh_rules_for_level(2), &o); bk_move x; cw_search_run(s, &st, &x);
          cw_search_root_move rm[16]; int n = cw_search_root_moves(s, rm, 16); cw_search_stats ss; cw_search_get_stats(s, &ss);
          printf("depth %d nodes %lld\n", ss.depth, (long long)ss.nodes);
          for (int k = 0; k < n; k++) { int d = bk_move_field(rm[k].move, 1); printf("  %s slot %d design %d placeable %d value %.3f\n", bh_mv_kind(rm[k].move) == BH_MV_PASS ? "PASS" : "pick", d, st.yard[d], bh_mv_kind(rm[k].move) == BH_MV_PASS ? -1 : bh_place_options(&st, st.seat, st.yard[d], t, BK_MAX_MOVES), rm[k].value); }
          cw_search_free(s);
        }
      }
      bh_apply(&st, m, NULL); bk_settle(G, &st, &r, NULL);
    }
    return 0;
  }
  if (argc > 1 && !strcmp(argv[1], "--probe")) {
    bh_state st; bh_new(&st, 3); cw_rng r; cw_rng_seed(&r, 5); bk_settle(G, &st, &r, NULL);
    for (int i = 0; i < 40 && !bh_terminal(&st, NULL); i++) {
      bk_move m = bh_cpu_move(&st, 2, (uint64_t)i, NULL);
      if (st.phase == BH_P_PLACE) {
        bk_move mv[BK_MAX_MOVES]; int n = bh_moves(&st, mv, BK_MAX_MOVES, NULL);
        float base[4]; bh_evaluate(&st, base, NULL);
        printf("seat %d holds design %d (kind %d), %d options; base %.2f\n", st.seat, st.held, bh_designs[st.held].kind, n, base[st.seat]);
        for (int k = 0; k < n; k++) { bh_state c2 = st; bh_apply(&c2, mv[k], NULL); float sc[4]; bh_evaluate(&c2, sc, NULL); char lab[96]; bh_label(&st, mv[k], lab, sizeof lab, NULL); if (k < 4 || k == n - 1 || mv[k] == m) printf("   %s %.2f%s\n", lab, sc[st.seat], mv[k] == m ? " <= chosen" : ""); }
      }
      bh_apply(&st, m, NULL); bk_settle(G, &st, &r, NULL);
    }
    return 0;
  }
  if (argc > 1 && !strcmp(argv[1], "--trace")) {
    int lv[4] = { 2, 1, 0, 1 }, w, cr[4], mv, pl = argc > 2 ? atoi(argv[2]) : 2;
    if (argc > 3) for (int s = 0; s < 4; s++) lv[s] = atoi(argv[3]);
    cpu_game(pl, lv, 77, &w, cr, &mv);
    printf("winners %x moves %d\n", w, mv);
    return 0;
  }
  if (argc > 1 && !strcmp(argv[1], "--strength")) {
    int n = argc > 2 ? atoi(argv[2]) : 40;
    int players = argc > 3 ? atoi(argv[3]) : 2;
    strength(players, 2, 0, n);
    strength(players, 2, 1, n);
    strength(players, 1, 0, n);
    return 0;
  }
  test_setup();
  test_placement();
  test_knock_flow();
  test_random_games();
  test_cpu_games();
  if (fails) { fprintf(stderr, "%d FAILED\n", fails); return 1; }
  printf("all ok\n");
  return 0;
}
