/* Tideholm rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   tideholm_test_rules [games-per-count] [cpu-games-per-count]   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static const th_geo *G;
static int MAP = TH_MAP_WILD; /* the map every setup here deals (main runs the suite on each) */

static bool listed(const th_state *s, bk_move m) {
  bk_move mv[BK_MAX_MOVES];
  int n = TH_RULES[s->players].moves(s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}
static bool chance_ok(const th_state *s, bk_move m) {
  bk_move mv[16];
  uint32_t w[16];
  int n = TH_RULES[s->players].outcomes(s, mv, w, 16, NULL);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}
static void play(th_state *s, bk_move m) {
  if (th_turn(s) == BK_CHANCE ? !chance_ok(s, m) : !th_legal(s, m, NULL)) {
    char b[64];
    th_move_label(s, m, b, sizeof b);
    CW_FATAL("test: illegal move %s in phase %d", b, s->phase);
  }
  TH_RULES[s->players].apply(s, m, NULL);
}
static void put_res(th_state *s, int seat, int t, int c, int k, int sa, int b) {
  int8_t want[TH_RES] = { (int8_t)t, (int8_t)c, (int8_t)k, (int8_t)sa, (int8_t)b };
  for (int r = 0; r < TH_RES; r++) {
    s->bank[r] = (int8_t)(s->bank[r] + s->p[seat].res[r] - want[r]);
    s->p[seat].res[r] = want[r];
  }
}

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const th_state *s) {
  int n = s->players;
  for (int r = 0; r < TH_RES; r++) {
    int tot = s->bank[r];
    for (int p = 0; p < n; p++) {
      if (s->p[p].res[r] < 0) return "a negative hand";
      tot += s->p[p].res[r];
    }
    if (tot != TH_BANK) return "cards made or lost";
    if (s->bank[r] < 0) return "a negative bank";
  }
  static const int DECK[TH_CHARTS] = { 14, 2, 2, 2, 5 };
  for (int k = 0; k < TH_CHARTS; k++) {
    int tot = s->deck[k];
    for (int p = 0; p < n; p++) {
      tot += s->p[p].charts[k];
      if (s->p[p].fresh[k] > s->p[p].charts[k]) return "more fresh charts than held";
    }
    if (k == TH_C_PRIVATEER)
      for (int p = 0; p < n; p++) tot += s->p[p].played_privateers;
    if (k != TH_C_PRIVATEER && k != TH_C_LANDMARK) { /* played ones leave the game */
      if (tot > DECK[k]) return "too many of a chart";
    } else if (tot != DECK[k]) return "privateers or landmarks made or lost";
  }
  int ham[TH_MAX_PLAYERS] = { 0 }, town[TH_MAX_PLAYERS] = { 0 }, path[TH_MAX_PLAYERS] = { 0 };
  for (int v = 0; v < G->nv; v++) {
    if (!s->vbuild[v]) {
      if (s->vowner[v] != -1) return "an owner on an empty corner";
      continue;
    }
    if (s->vowner[v] < 0 || s->vowner[v] >= n) return "a building without an owner";
    if (!th_vertex_land(s, v)) return "a building out at sea";
    for (int i = 0; i < 3; i++)
      if (G->v_nbr[v][i] >= 0 && s->vbuild[G->v_nbr[v][i]]) return "two buildings on neighbouring corners";
    if (s->vbuild[v] == TH_B_HAMLET) ham[s->vowner[v]]++;
    else town[s->vowner[v]]++;
  }
  for (int e = 0; e < G->ne; e++)
    if (s->eowner[e] >= 0) {
      if (!th_edge_land(s, e)) return "a path out at sea";
      path[s->eowner[e]]++;
    }
  for (int p = 0; p < n; p++) {
    if (ham[p] + town[p] != TH_HAMLETS - s->p[p].hamlets_left + (TH_TOWNS - s->p[p].towns_left)) return "hamlet supply does not match the board";
    if (town[p] != TH_TOWNS - s->p[p].towns_left) return "town supply does not match the board";
    if (path[p] != TH_PATHS - s->p[p].paths_left) return "path supply does not match the board";
    if (s->p[p].path_len != th_longest_path(s, p)) return "a stale path length";
  }
  if (s->longest >= 0 && s->p[s->longest].path_len < 5) return "Longest Path held under five";
  if (s->fleet >= 0 && s->p[s->fleet].played_privateers < 3) return "Largest Fleet held under three";
  if (s->corsair < 0 || !th_land(s, s->corsair)) return "the corsair off the land";
  if (s->phase == TH_PH_OVER) {
    if (s->winner < 0 || s->winner >= n) return "over without a winner";
    if (s->turns < TH_TURN_CAP && th_points(s, s->winner) < TH_WIN) return "a winner under ten points";
  }
  return NULL;
}

/* ── the island ── */
static int adjacent_hot(const th_state *s) {
  int bad = 0;
  for (int c = 0; c < TH_CELLS; c++) {
    if (s->number[c] != 6 && s->number[c] != 8) continue;
    for (int e = 0; e < 6; e++) {
      int o = -1, edge = G->cell_e[c][e];
      o = G->e_cell[edge][0] == c ? G->e_cell[edge][1] : G->e_cell[edge][0];
      if (o >= 0 && (s->number[o] == 6 || s->number[o] == 8)) bad++;
    }
  }
  return bad;
}
static const char *island_error(const th_state *s) {
  int kinds[7] = { 0 }, numbers = 0, coast = 0;
  for (int c = 0; c < TH_CELLS; c++) {
    kinds[s->terrain[c]]++;
    if (s->number[c]) numbers++;
    if (s->number[c] && (s->terrain[c] == TH_T_SEA || s->terrain[c] == TH_T_DUNES)) return "a number on sea or dunes";
  }
  if (kinds[1] != 4 || kinds[2] != 3 || kinds[3] != 4 || kinds[4] != 4 || kinds[5] != 3 || kinds[6] != 1) return "the wrong mix of lands";
  if (numbers != 18) return "not 18 number tokens";
  if (adjacent_hot(s)) return "a 6 or 8 beside another";
  if (s->terrain[s->corsair] != TH_T_DUNES) return "the corsair not on the dunes at the start";
  /* the land is one piece */
  int seen[TH_CELLS] = { 0 }, stack[TH_CELLS], sp = 0, reached = 0;
  for (int c = 0; c < TH_CELLS && !sp; c++)
    if (th_land(s, c)) stack[sp++] = c, seen[c] = 1;
  while (sp) {
    int c = stack[--sp];
    reached++;
    for (int e = 0; e < 6; e++) {
      int edge = G->cell_e[c][e];
      int o = G->e_cell[edge][0] == c ? G->e_cell[edge][1] : G->e_cell[edge][0];
      if (o >= 0 && th_land(s, o) && !seen[o]) seen[o] = 1, stack[sp++] = o;
    }
  }
  if (reached != TH_LAND) return "the island is in pieces";
  for (int h = 0; h < TH_HARBOURS; h++) {
    int e = s->harbour_edge[h];
    if (th_land(s, G->e_cell[e][0]) == th_land(s, G->e_cell[e][1])) return "a harbour off the coast";
    if (s->harbour[G->e_v[e][0]] != s->harbour_kind[h]) return "a harbour's corner without its kind";
    coast++;
  }
  if (coast != TH_HARBOURS) return "not nine harbours";
  if (s->map == TH_MAP_CLASSIC) {
    for (int c = 0; c < TH_CELLS; c++) {
      float x, z;
      th_cell_xz(c, &x, &z);
      bool inner = x * x + z * z < 4.0f * 4.0f; /* the centre and the two rings round it (ring two reaches 3.46 m, ring three starts at 4.5) */
      if (inner != th_land(s, c)) return "the classic island is not the hexagon of rows 3-4-5-4-3";
    }
    for (int h = 0; h < TH_HARBOURS; h++)
      for (int g = h + 1; g < TH_HARBOURS; g++)
        for (int a = 0; a < 2; a++)
          for (int b = 0; b < 2; b++)
            if (G->e_v[s->harbour_edge[h]][a] == G->e_v[s->harbour_edge[g]][b]) return "two classic harbours share a corner";
  }
  return NULL;
}

static void test_geometry(void) {
  CHECK(G->nv == 96 && G->ne == 132, "corners %d (96), sides %d (132)", G->nv, G->ne);
  int bad = 0;
  for (int c = 0; c < TH_CELLS; c++)
    for (int i = 0; i < 6; i++)
      for (int j = i + 1; j < 6; j++) bad += G->cell_v[c][i] == G->cell_v[c][j];
  CHECK(!bad, "a cell with a repeated corner");
  int deg3 = 0;
  for (int v = 0; v < G->nv; v++) deg3 += G->v_nbr[v][2] >= 0;
  CHECK(deg3 > 40, "inner corners with three sides: %d", deg3);
  printf("ok   geometry: %d corners, %d sides\n", G->nv, G->ne);
  for (uint64_t seed = 1; seed <= 300; seed++) {
    th_state s;
    th_setup(&s, 4, seed, MAP);
    const char *err = island_error(&s);
    CHECK(!err, "seed %llu island: %s", (unsigned long long)seed, err);
    if (err) break;
  }
  th_state a, b;
  th_setup(&a, 3, 11, MAP);
  th_setup(&b, 3, 12, MAP);
  CHECK(memcmp(a.terrain, b.terrain, sizeof a.terrain) || memcmp(a.number, b.number, sizeof a.number), "two seeds, one island");
  printf("ok   300 random islands keep the land mix, the numbers, one piece and nine coastal harbours\n");
  /* CONTROL: an island with two 8s side by side, and one with a lost land kind */
  th_state c = a;
  for (int x = 0; x < TH_CELLS; x++)
    if (c.number[x] && c.number[x] != 8) {
      for (int e = 0; e < 6; e++) {
        int edge = G->cell_e[x][e];
        int o = G->e_cell[edge][0] == x ? G->e_cell[edge][1] : G->e_cell[edge][0];
        if (o >= 0 && c.number[o] && c.number[o] != 6) { c.number[x] = 8, c.number[o] = 8; goto done; }
      }
    }
done:
  CONTROL(island_error(&c) != NULL, "two 8s side by side are refused (%s)", island_error(&c));
  c = a;
  for (int x = 0; x < TH_CELLS; x++)
    if (c.terrain[x] == 1) { c.terrain[x] = 2; break; }
  CONTROL(island_error(&c) != NULL, "a pinewood turned to clay is refused (%s)", island_error(&c));
  if (MAP == TH_MAP_CLASSIC) { /* a land cell moved off the hexagon: not the classic island */
    c = a;
    int in = -1, out = -1;
    for (int x = 0; x < TH_CELLS; x++) {
      float px, pz;
      th_cell_xz(x, &px, &pz);
      if (th_land(&c, x) && px * px + pz * pz > 3.0f * 3.0f && in < 0) in = x;
      if (!th_land(&c, x) && out < 0) out = x;
    }
    c.terrain[out] = c.terrain[in], c.terrain[in] = 0, c.number[out] = c.number[in], c.number[in] = 0;
    CONTROL(island_error(&c) != NULL, "a classic island with a land moved off the hexagon is refused (%s)", island_error(&c));
  }
}

/* a state through setup: each seat's hamlets on the best corners the CPU's own value would pick, quickly */
static th_state set_up(int players, uint64_t seed) {
  th_state s;
  th_setup(&s, players, seed, MAP);
  bk_match *m = bk_match_new(&TH_RULES[players], &s, seed);
  bk_match_set_legal(m, th_legal, NULL);
  while (((const th_state *)bk_match_state(m))->phase <= TH_PH_SETUP_PATH) {
    const th_state *t = bk_match_state(m);
    bk_move mv[BK_MAX_MOVES], best = BK_MOVE_NONE;
    int n = bk_match_moves(m, mv, BK_MAX_MOVES);
    float bv = -1e30f;
    for (int i = 0; i < n; i++) {
      float v = th_move_value(t, mv[i]);
      if (v > bv) bv = v, best = mv[i];
    }
    if (!bk_match_play(m, best)) CW_FATAL("setup refused");
  }
  s = *(const th_state *)bk_match_state(m);
  bk_match_free(m);
  return s;
}
static int find_vertex(const th_state *s, int seat, int build) {
  for (int v = 0; v < G->nv; v++)
    if (s->vowner[v] == seat && s->vbuild[v] == build) return v;
  return -1;
}

static void test_setup_and_builds(void) {
  th_state s;
  th_setup(&s, 3, 5, MAP);
  /* setup order: 0 1 2 2 1 0, hamlet then path */
  int order[6], k = 0;
  while (s.phase <= TH_PH_SETUP_PATH) {
    bk_move mv[BK_MAX_MOVES];
    int n = TH_RULES[3].moves(&s, mv, BK_MAX_MOVES, NULL);
    if (s.phase == TH_PH_SETUP_HAMLET) order[k++] = s.turn;
    if (s.phase == TH_PH_SETUP_HAMLET && k == 6) {
      int before = th_cards(&s, s.turn);
      play(&s, mv[n / 2]);
      int v = th_mv_a(mv[n / 2]), want = 0;
      for (int i = 0; i < 3; i++) {
        int c = G->v_cell[v][i];
        want += c >= 0 && s.terrain[c] >= 1 && s.terrain[c] <= 5;
      }
      CHECK(th_cards(&s, s.turn) - before == want, "the second hamlet takes a card per land around it (%d, want %d)", th_cards(&s, s.turn) - before, want);
      continue;
    }
    play(&s, mv[n / 2]);
  }
  CHECK(order[0] == 0 && order[1] == 1 && order[2] == 2 && order[3] == 2 && order[4] == 1 && order[5] == 0, "setup order %d %d %d %d %d %d", order[0], order[1], order[2], order[3], order[4], order[5]);
  CHECK(s.phase == TH_PH_ROLL && s.turn == 0, "after setup seat 1 rolls (phase %d turn %d)", s.phase, s.turn);
  printf("ok   setup goes out and back, the second hamlet pays a card per land\n");
  /* distance rule */
  int v0 = find_vertex(&s, 0, TH_B_HAMLET);
  int nb = G->v_nbr[v0][0];
  CHECK(!th_hamlet_ok(&s, 0, nb, true), "a hamlet beside a hamlet is refused");
  int far = -1;
  for (int v = 0; v < G->nv && far < 0; v++)
    if (th_hamlet_ok(&s, 1, v, true)) far = v;
  CONTROL(far >= 0, "a free corner away from every building is allowed (the check refuses only neighbours)");

  /* builds and their costs, one by one */
  s.phase = TH_PH_MAIN;
  put_res(&s, 0, 1, 1, 0, 0, 0);
  int e = -1;
  for (int x = 0; x < G->ne && e < 0; x++)
    if (th_path_ok(&s, 0, x)) e = x;
  CHECK(e >= 0 && listed(&s, th_mv(TH_MV_PATH, e, 0)), "a path is offered with timber and clay");
  int pl = s.p[0].paths_left;
  play(&s, th_mv(TH_MV_PATH, e, 0));
  CHECK(th_cards(&s, 0) == 0 && s.p[0].paths_left == pl - 1 && s.eowner[e] == 0, "a path costs timber and clay");
  CONTROL(!listed(&s, th_mv(TH_MV_PATH, e, 0)) && !th_legal(&s, th_mv(TH_MV_PATH, e, 0), NULL), "a path with no cards is refused");
  put_res(&s, 0, 0, 0, 0, 2, 3);
  int pts = th_points(&s, 0);
  play(&s, th_mv(TH_MV_TOWN, v0, 0));
  CHECK(s.vbuild[v0] == TH_B_TOWN && th_cards(&s, 0) == 0 && th_points(&s, 0) == pts + 1, "a town costs two salt and three basalt and adds a point");
  put_res(&s, 0, 0, 0, 1, 1, 1);
  play(&s, th_mv(TH_MV_BUY, 0, 0));
  CHECK(s.phase == TH_PH_DRAW && th_turn(&s) == BK_CHANCE && th_cards(&s, 0) == 0, "drawing a chart costs kelp, salt and basalt and is a chance draw");
  play(&s, th_mv(TH_MV_CARD, TH_C_LEVY, 0));
  CHECK(s.p[0].charts[TH_C_LEVY] == 1 && s.p[0].fresh[TH_C_LEVY] == 1 && !listed(&s, th_mv(TH_MV_PLAY, TH_C_LEVY, 0)), "a chart drawn this turn cannot be played this turn");
  printf("ok   paths, towns and charts cost what they say\n");
}

static void test_production_and_seven(void) {
  th_state s = set_up(3, 21);
  /* find a numbered land touching seat 0's hamlet */
  int v = find_vertex(&s, 0, TH_B_HAMLET), cell = -1;
  for (int i = 0; i < 3 && cell < 0; i++) {
    int c = G->v_cell[v][i];
    if (c >= 0 && s.number[c]) cell = c;
  }
  CHECK(cell >= 0, "a numbered land by the hamlet");
  int r = s.terrain[cell] - 1, num = s.number[cell];
  s.phase = TH_PH_ROLL, s.turn = 1;
  if (s.corsair == cell) s.corsair = -1;
  /* move the corsair off: put it on the dunes */
  for (int c = 0; c < TH_CELLS; c++)
    if (s.terrain[c] == TH_T_DUNES) s.corsair = (int8_t)c;
  int before = s.p[0].res[r], same = 0;
  for (int c = 0; c < TH_CELLS; c++) /* other lands with the number by the same hamlet */
    if (c != cell && s.number[c] == num && s.terrain[c] - 1 == r)
      for (int i = 0; i < 6; i++) same += s.vowner[G->cell_v[c][i]] == 0;
  for (int i = 0; i < 3; i++) {
    int c = G->v_cell[v][i];
    (void)c;
  }
  play(&s, th_mv(TH_MV_ROLL, 0, 0));
  th_state t = s;
  play(&t, th_mv(TH_MV_DICE, num, 0));
  CHECK(t.p[0].res[r] >= before + 1, "a roll of %d yields %s to the hamlet (%d -> %d)", num, TH_RES_NAMES[r], before, t.p[0].res[r]);
  CHECK(t.phase == TH_PH_MAIN, "after the roll the main phase");
  /* the corsair blocks it */
  th_state u = s;
  u.corsair = (int8_t)cell;
  int got_blocked = 0;
  {
    th_state w = u;
    play(&w, th_mv(TH_MV_DICE, num, 0));
    got_blocked = w.p[0].res[r] - before;
  }
  int got_open = t.p[0].res[r] - before;
  CHECK(got_blocked < got_open, "the corsair stops its land's yield (%d with it, %d without)", got_blocked, got_open);
  (void)same;
  /* a town yields two */
  th_state w = s;
  w.vbuild[v] = TH_B_TOWN, w.p[0].towns_left--, w.p[0].hamlets_left++;
  play(&w, th_mv(TH_MV_DICE, num, 0));
  CHECK(w.p[0].res[r] - before == 2 * got_open, "a town yields twice (%d against %d)", w.p[0].res[r] - before, got_open);
  CONTROL(got_open > 0 && got_blocked != got_open, "a blocked land and an open one differ");
  printf("ok   rolls yield one a hamlet, two a town, none under the corsair\n");

  /* a seven: discard half of more than seven, then the corsair and a take */
  th_state x = s;
  put_res(&x, 0, 3, 3, 3, 0, 0); /* 9 cards: give back 4 */
  put_res(&x, 2, 1, 1, 1, 1, 1); /* 5: keeps them */
  play(&x, th_mv(TH_MV_DICE, 7, 0));
  CHECK(x.phase == TH_PH_DISCARD && th_turn(&x) == 0 && x.p[0].discard == 4 && x.p[2].discard == 0, "a 7: nine cards give back four (phase %d, discard %d)", x.phase, x.p[0].discard);
  for (int i = 0; i < 4; i++) play(&x, th_mv(TH_MV_DISCARD, i % 3, 0));
  CHECK(th_cards(&x, 0) == 5 && x.phase == TH_PH_CORSAIR && th_turn(&x) == 1, "after the discards the roller moves the corsair (cards %d, phase %d)", th_cards(&x, 0), x.phase);
  CONTROL(!listed(&x, th_mv(TH_MV_CORSAIR, x.corsair, 0)), "the corsair cannot stay where it is");
  /* to a land beside seat 0's hamlet: seat 0 is the only one there, so the take is chance at once */
  int target = cell;
  bool shared = false;
  for (int i = 0; i < 6; i++) shared |= x.vowner[G->cell_v[target][i]] == 2;
  play(&x, th_mv(TH_MV_CORSAIR, target, 0));
  if (!shared) {
    CHECK(x.phase == TH_PH_TAKE && x.steal_from == 0, "one rival at the land: the take is drawn from them (phase %d)", x.phase);
    int c0 = th_cards(&x, 0), c1 = th_cards(&x, 1);
    play(&x, th_mv(TH_MV_TAKEN, 0, 0));
    CHECK(th_cards(&x, 0) == c0 - 1 && th_cards(&x, 1) == c1 + 1 && x.phase == TH_PH_MAIN, "the corsair takes one card");
  }
  printf("ok   a seven: half of a big hand back, the corsair moves and takes a card\n");
}

static void test_charts(void) {
  th_state s = set_up(4, 33);
  s.phase = TH_PH_MAIN, s.turn = 0;
  /* Privateer: the corsair moves, a third makes the fleet */
  s.p[0].charts[TH_C_PRIVATEER] = 3, s.deck[TH_C_PRIVATEER] -= 3;
  int moves0 = 0;
  for (int k = 0; k < 3; k++) {
    s.chart_played = 0;
    play(&s, th_mv(TH_MV_PLAY, TH_C_PRIVATEER, 0));
    CHECK(s.phase == TH_PH_CORSAIR, "a Privateer moves the corsair");
    bk_move mv[BK_MAX_MOVES];
    int n = TH_RULES[4].moves(&s, mv, BK_MAX_MOVES, NULL);
    play(&s, mv[0]);
    while (s.phase == TH_PH_STEAL || s.phase == TH_PH_TAKE) {
      n = TH_RULES[4].moves(&s, mv, BK_MAX_MOVES, NULL);
      if (s.phase == TH_PH_TAKE) {
        uint32_t w[8];
        n = TH_RULES[4].outcomes(&s, mv, w, 8, NULL);
      }
      play(&s, mv[0]);
    }
    moves0++;
  }
  CHECK(s.fleet == 0 && s.p[0].played_privateers == 3, "three Privateers make the Largest Fleet (holder %d)", s.fleet);
  CHECK(!listed(&s, th_mv(TH_MV_PLAY, TH_C_PRIVATEER, 0)), "one chart a turn");
  /* Causeway: two free paths */
  th_state c = s;
  c.chart_played = 0;
  c.p[0].charts[TH_C_CAUSEWAY] = 1, c.deck[TH_C_CAUSEWAY]--;
  put_res(&c, 0, 0, 0, 0, 0, 0);
  int pl = c.p[0].paths_left;
  play(&c, th_mv(TH_MV_PLAY, TH_C_CAUSEWAY, 0));
  CHECK(c.phase == TH_PH_FREE_PATH, "a Causeway asks for paths");
  for (int k = 0; k < 2 && c.phase == TH_PH_FREE_PATH; k++) {
    bk_move mv[BK_MAX_MOVES];
    TH_RULES[4].moves(&c, mv, BK_MAX_MOVES, NULL);
    play(&c, mv[0]);
  }
  CHECK(c.p[0].paths_left == pl - 2 && c.phase == TH_PH_MAIN && th_cards(&c, 0) == 0, "a Causeway lays two paths for nothing");
  /* Bounty: two from the bank */
  th_state b = s;
  b.chart_played = 0;
  b.p[0].charts[TH_C_BOUNTY] = 1, b.deck[TH_C_BOUNTY]--;
  int cards = th_cards(&b, 0);
  play(&b, th_mv(TH_MV_PLAY, TH_C_BOUNTY, 0));
  play(&b, th_mv(TH_MV_PICK, TH_R_BASALT, 0));
  play(&b, th_mv(TH_MV_PICK, TH_R_SALT, 0));
  CHECK(th_cards(&b, 0) == cards + 2 && b.phase == TH_PH_MAIN, "a Bounty takes two cards from the bank");
  /* Levy: everyone's kelp */
  th_state l = s;
  l.chart_played = 0;
  l.p[0].charts[TH_C_LEVY] = 1, l.deck[TH_C_LEVY]--;
  put_res(&l, 1, 0, 0, 2, 0, 0);
  put_res(&l, 2, 0, 0, 1, 0, 0);
  put_res(&l, 3, 0, 0, 0, 0, 0);
  int kelp = l.p[0].res[TH_R_KELP];
  play(&l, th_mv(TH_MV_PLAY, TH_C_LEVY, 0));
  play(&l, th_mv(TH_MV_PICK, TH_R_KELP, 0));
  CHECK(l.p[0].res[TH_R_KELP] == kelp + 3 && l.p[1].res[TH_R_KELP] == 0 && l.p[2].res[TH_R_KELP] == 0, "a Levy takes every rival's kelp");
  /* Landmark: a point, shown and never played */
  th_state m = s;
  int pts = th_points(&m, 0);
  m.p[0].charts[TH_C_LANDMARK] = 1, m.deck[TH_C_LANDMARK]--;
  CHECK(th_points(&m, 0) == pts + 1 && !listed(&m, th_mv(TH_MV_PLAY, TH_C_LANDMARK, 0)), "a Landmark is a point and is never played");
  CONTROL(th_points(&s, 0) == pts && !(th_cards(&b, 0) == cards), "without the chart the points and cards stay");
  printf("ok   Privateer, Causeway, Bounty, Levy and Landmark each do what the chart says\n");
}

static void test_trades(void) {
  th_state s = set_up(3, 41);
  s.phase = TH_PH_MAIN, s.turn = 0;
  put_res(&s, 0, 4, 0, 0, 0, 0);
  put_res(&s, 1, 0, 2, 0, 0, 0);
  put_res(&s, 2, 0, 0, 1, 0, 0);
  int ra = th_ratio(&s, 0, TH_R_TIMBER);
  CHECK(ra >= 2 && ra <= 4, "a ratio of 2 to 4");
  play(&s, th_mv(TH_MV_BANK, TH_R_TIMBER, TH_R_SALT));
  CHECK(s.p[0].res[TH_R_TIMBER] == 4 - ra && s.p[0].res[TH_R_SALT] == 1, "the bank trades %d timber for a salt", ra);
  /* a harbour: give seat 0 a two-for-one corner */
  th_state h = s;
  int hv = -1;
  for (int v = 0; v < G->nv && hv < 0; v++)
    if (h.harbour[v] == 2 + TH_R_KELP && !h.vbuild[v]) hv = v;
  if (hv >= 0) {
    int old = find_vertex(&h, 0, TH_B_HAMLET);
    h.vbuild[old] = 0, h.vowner[old] = -1;
    h.vbuild[hv] = TH_B_HAMLET, h.vowner[hv] = 0;
    CHECK(th_ratio(&h, 0, TH_R_KELP) == 2 && th_ratio(&h, 0, TH_R_CLAY) >= 3, "a kelp harbour trades two kelp for one");
  }
  /* offers */
  put_res(&s, 0, 2, 0, 0, 0, 0);
  int8_t give[TH_RES] = { 1, 0, 0, 0, 0 }, get[TH_RES] = { 0, 1, 0, 0, 0 };
  bk_move off = th_mv_offer(1, give, get);
  CHECK(th_offer_ok(&s, off), "a timber for a clay to seat 2 is a fair ask");
  int8_t g2[TH_RES] = { 0, 0, 0, 0, 1 };
  CONTROL(!th_offer_ok(&s, th_mv_offer(1, g2, get)), "an offer of basalt seat 1 does not hold is refused");
  int8_t get2[TH_RES] = { 0, 3, 0, 0, 0 };
  CONTROL(!th_offer_ok(&s, th_mv_offer(1, give, get2)), "asking for more clay than seat 2 holds is refused");
  CONTROL(!th_offer_ok(&s, th_mv_offer(0, give, get)), "an offer to yourself is refused");
  play(&s, off);
  CHECK(s.phase == TH_PH_REPLY && th_turn(&s) == 1, "the asked seat answers");
  th_state acc = s;
  play(&acc, th_mv(TH_MV_ACCEPT, 0, 0));
  CHECK(acc.p[0].res[TH_R_TIMBER] == 1 && acc.p[0].res[TH_R_CLAY] == 1 && acc.p[1].res[TH_R_CLAY] == 1 && acc.p[1].res[TH_R_TIMBER] == 1 &&
            acc.phase == TH_PH_MAIN && th_turn(&acc) == 0, "an accepted offer swaps the cards and the turn goes back");
  play(&s, th_mv(TH_MV_DECLINE, 0, 0));
  CHECK(s.p[0].res[TH_R_TIMBER] == 2 && !th_offer_ok(&s, off), "a declined offer changes nothing and that seat is not asked again this turn");
  int8_t get3[TH_RES] = { 0, 0, 1, 0, 0 };
  bk_move off2 = th_mv_offer(2, give, get3);
  CHECK(th_offer_ok(&s, off2), "another seat may still be asked");
  play(&s, off2);
  play(&s, th_mv(TH_MV_DECLINE, 0, 0));
  CONTROL(!th_offer_ok(&s, off2) && s.offers_made == TH_MAX_OFFERS, "a third offer in one turn is refused");
  printf("ok   bank and harbour rates, offers asked, accepted, declined, and at most two a turn\n");
}

static void test_longest(void) {
  th_state s = set_up(3, 51);
  s.phase = TH_PH_MAIN, s.turn = 0;
  /* lay free paths for seat 0 until it runs five */
  for (int k = 0; k < 6; k++) {
    int e = -1;
    int best = -1;
    for (int x = 0; x < G->ne; x++)
      if (th_path_ok(&s, 0, x)) {
        th_state t = s;
        t.eowner[x] = 0;
        int l = th_longest_path(&t, 0);
        if (l > best) best = l, e = x;
      }
    put_res(&s, 0, 1, 1, 0, 0, 0);
    play(&s, th_mv(TH_MV_PATH, e, 0));
  }
  CHECK(s.p[0].path_len >= 5 && s.longest == 0, "a run of five takes Longest Path (run %d, holder %d)", s.p[0].path_len, s.longest);
  CHECK(th_points(&s, 0) == 2 + 2, "Longest Path is two points (%d)", th_points(&s, 0));
  CONTROL(invariant_error(&s) == NULL && s.longest == 0, "the holder's state is consistent");
  printf("ok   Longest Path goes to a run of five\n");
}

typedef bk_move (*policy_fn)(const th_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx);
static bk_move pol_mixed(const th_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx) {
  (void)ctx;
  /* mostly the rules' favourite move, sometimes any: a random but purposeful game */
  if (cw_rng_int(rng, 0, 3) == 0) return mv[cw_rng_int(rng, 0, n - 1)];
  float bv = -1e30f;
  bk_move best = mv[0];
  for (int i = 0; i < n; i++) {
    float v = th_move_value(s, mv[i]) + cw_rng_float(rng);
    if (v > bv) bv = v, best = mv[i];
  }
  return best;
}
static bk_move pol_cpu(const th_state *s, const bk_move *mv, int n, cw_rng *rng, void *ctx) {
  (void)mv, (void)n, (void)rng;
  const int *lv = ctx;
  int seat = th_turn(s);
  cw_search_options o;
  th_cpu_options(lv[seat], &o);
  o.seed = bk_seed_mix(0x5eedu + (uint64_t)seat, bk_hash(&TH_RULES[s->players], s));
  cw_search *se = cw_search_new(&TH_RULES[s->players], &o);
  bk_move m;
  if (!cw_search_run(se, s, &m)) CW_FATAL("search refused a seat's turn");
  cw_search_free(se);
  return m;
}

typedef struct result { int winner, moves, turns, kinds; uint64_t hash; bool ok; } result;
static result run_game(int players, uint64_t seed, policy_fn pol, void *ctx, bool inv) {
  th_state s0;
  th_setup(&s0, players, seed, MAP);
  bk_match *m = bk_match_new(&TH_RULES[players], &s0, seed);
  bk_match_set_legal(m, th_legal, NULL);
  cw_rng rng;
  cw_rng_seed(&rng, seed * 31 + 7);
  result r = { .ok = true };
  bool kinds[TH_MV_KINDS] = { 0 };
  while (!bk_match_over(m)) {
    const th_state *s = bk_match_state(m);
    bk_move mv[BK_MAX_MOVES];
    int n = bk_match_moves(m, mv, BK_MAX_MOVES);
    if (n <= 0) { fprintf(stderr, "no moves in phase %d\n", s->phase); r.ok = false; break; }
    bk_move pick = pol(s, mv, n, &rng, ctx);
    kinds[th_mv_kind(pick)] = true;
    if (!bk_match_play(m, pick)) { fprintf(stderr, "refused\n"); r.ok = false; break; }
    if (inv) {
      const char *e = invariant_error(bk_match_state(m));
      if (e) { fprintf(stderr, "seed %llu: %s\n", (unsigned long long)seed, e); r.ok = false; break; }
    }
  }
  const th_state *s = bk_match_state(m);
  r.winner = s->winner, r.moves = s->moves, r.turns = s->turns, r.hash = bk_match_hash(m);
  for (int k = 1; k < TH_MV_KINDS; k++) r.kinds += kinds[k];
  if (r.ok && (s->phase != TH_PH_OVER || s->winner < 0 || th_points(s, s->winner) < TH_WIN)) {
    fprintf(stderr, "seed %llu: no legal winner (turns %d, points %d)\n", (unsigned long long)seed, s->turns, s->winner >= 0 ? th_points(s, s->winner) : -1);
    r.ok = false;
  }
  bk_match_free(m);
  return r;
}

int main(int argc, char **argv) {
  int games = argc > 1 ? atoi(argv[1]) : 12;
  int cpu_games = argc > 2 ? atoi(argv[2]) : 1;
  G = th_geometry();
  for (MAP = 0; MAP < TH_MAPS; MAP++) {
  printf("--   the %s map\n", TH_MAP_DEFS[MAP].name);
  test_geometry();
  test_setup_and_builds();
  test_production_and_seven();
  test_charts();
  test_trades();
  test_longest();
  /* invariants: a mutated state must be caught */
  {
    th_state s = set_up(3, 61);
    CHECK(invariant_error(&s) == NULL, "a fresh game is consistent (%s)", invariant_error(&s));
    th_state t = s;
    t.p[1].res[0]++;
    CONTROL(invariant_error(&t) != NULL, "a card from nowhere breaks an invariant (%s)", invariant_error(&t));
    t = s;
    int v = find_vertex(&t, 0, TH_B_HAMLET);
    t.vbuild[G->v_nbr[v][0]] = TH_B_HAMLET, t.vowner[G->v_nbr[v][0]] = 1;
    CONTROL(invariant_error(&t) != NULL, "two hamlets side by side break an invariant (%s)", invariant_error(&t));
  }
  int total = 0, okc = 0, kinds_min = 99;
  for (int players = 3; players <= 4; players++)
    for (int i = 0; i < games; i++) {
      result r = run_game(players, 1000u + (uint64_t)i * 13 + (uint64_t)players, pol_mixed, NULL, true);
      total++, okc += r.ok;
      if (r.kinds < kinds_min) kinds_min = r.kinds;
    }
  CHECK(okc == total, "%d of %d mixed-policy games ended with a legal winner and every invariant held", okc, total);
  printf("ok   %d mixed-policy games at three and four players: invariants after every move, a legal winner each (at least %d kinds of move a game)\n", total, kinds_min);
  /* determinism */
  result a = run_game(4, 77, pol_mixed, NULL, false), b = run_game(4, 77, pol_mixed, NULL, false), c = run_game(4, 78, pol_mixed, NULL, false);
  CHECK(a.hash == b.hash && a.moves == b.moves, "one seed, one game");
  CONTROL(a.hash != c.hash, "another seed plays another game");
  printf("ok   a seed replays exactly\n");
  for (int players = 3; players <= 4; players++)
    for (int i = 0; i < cpu_games; i++) {
      int lv[4] = { 2, 1, 0, 1 };
      result r = run_game(players, 500u + (uint64_t)i * 7 + (uint64_t)players, pol_cpu, lv, true);
      CHECK(r.ok, "CPU game %d at %d players", i, players);
      printf("ok   CPU game at %d players (Hard, Normal, Easy%s): seat %d wins after %d turns, %d decisions\n", players, players == 4 ? ", Normal" : "", r.winner + 1, r.turns, r.moves);
    }
  }
  if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
  printf("tideholm rules: all passed\n");
  return 0;
}
