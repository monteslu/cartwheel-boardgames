/* Sunpeak Trail CPU bench: CPUs of given levels race over seeded games, the seats turned each game so no level
 * keeps the first seat; prints each level's wins, the average rounds and the search time per decision.
 *
 *   sunpeaktrail_cpu_bench <games> <map 0..3> <levels, e.g. 0,2 or 1,1,2> [first seed (1000)]
 *
 * A level is 0 Easy, 1 Normal, 2 Hard, or r for a seat that plays at random (a control: it must lose). The search
 * runs on node budgets only, so a run is the same on every host. Exit 1 when a game breaks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rules.h"

static double now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  if (argc >= 3 && !strcmp(argv[1], "map")) { /* sunpeaktrail_cpu_bench map <i>: the route in letters, far edge on top */
    sp_maps_lenient = true;
    const sp_map *m = sp_map_get(atoi(argv[2]));
    int r0 = 99, r1 = -99, x0 = 999, x1 = -999;
    for (int i = 0; i < m->nhex; i++) {
      int r = m->hex[i].r, x = 2 * m->hex[i].q + r;
      r0 = r < r0 ? r : r0, r1 = r > r1 ? r : r1, x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
    }
    for (int r = r0; r <= r1; r++) {
      for (int x = x0; x <= x1 + 1; x++) {
        int h = -1;
        for (int i = 0; i < m->nhex; i++) if (m->hex[i].r == r && 2 * m->hex[i].q + r == x) h = i;
        if (h < 0) { printf(" "); continue; }
        static const char K[] = "jwvrcMOG";
        const sp_hex *e = &m->hex[h];
        printf("%c", e->start != SP_NO ? (char)(0x30 + e->start) : e->kind >= SP_MOUNTAIN ? K[e->kind] : (char)(K[e->kind] - (e->need > 1 ? 32 : 0)));
      }
      printf("\n");
    }
    if (argc > 3) {
      sp_state st;
      sp_init(&st, 2, atoi(argv[2]), 1);
      for (int i = 0; i < m->nhex; i++) {
        printf("hex %d tile %d kind %d need %d steps %d nb", i, m->hex[i].tile, m->hex[i].kind, m->hex[i].need, m->steps[i]);
        for (int k = 0; k < 6; k++) printf(" %d", m->hex[i].nb[k] == SP_NO ? -1 : m->hex[i].nb[k]);
        for (int b2 = 0; b2 < m->nblocks; b2++) if (sp_block_adjacent(&st, b2, i)) printf(" [barrier %d]", b2);
        printf("\n");
      }
    }
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "dbg")) {
    sp_state s; sp_init(&s, 2, 0, 1); bk_game gg; sp_game(&gg, 2); cw_rng r; cw_rng_seed(&r, 1); bk_settle(&gg, &s, &r, NULL);
    for (int t = 0; t < SP_NCARDS; t++) s.zone[0][Z_HAND][t] = 0;
    s.zone[0][Z_HAND][C_VINEBLADE] = 1; s.pos[0] = 74; s.block_owner[0] = 1;
    bk_move mv[512]; int nn = sp_moves(&s, mv, 512, NULL);
    for (int i = 0; i < nn; i++) { char l[96]; sp_label(&s, mv[i], l, 96, NULL); printf("%s\n", l); }
    printf("adj %d nblocks %d b1 border %d kind %d need %d\n", sp_block_adjacent(&s, 1, 74), sp_map_of(&s)->nblocks, sp_map_of(&s)->block[1].border, sp_map_of(&s)->block[1].kind, sp_map_of(&s)->block[1].need);
    return 0;
  }
  if (argc < 4) { fprintf(stderr, "usage: sunpeaktrail_cpu_bench <games> <map> <levels> [seed]\n"); return 2; }
  int games = atoi(argv[1]), map = atoi(argv[2]);
  int lv[4], n = 0;
  for (const char *p = argv[3]; *p && n < 4; p++) {
    if (*p == ',') continue;
    lv[n++] = *p == 'r' ? -1 : *p - '0';
  }
  uint64_t seed0 = argc > 4 ? strtoull(argv[4], NULL, 10) : 1000;
  if (n < 2 || map < 0 || map >= SP_NMAPS) { fprintf(stderr, "out of range\n"); return 2; }
  if (getenv("SP_TUNE")) sscanf(getenv("SP_TUNE"), "%f,%f,%f,%f,%f,%f", &sp_tune[0], &sp_tune[1], &sp_tune[2], &sp_tune[3], &sp_tune[4], &sp_tune[5]);
  bk_game g, plan[3];
  sp_game(&g, n);
  for (int l = 0; l < 3; l++) sp_search_game(&plan[l], n, l);
  int wins[4] = { 0 }, seat_wins[4] = { 0 }, rounds = 0, decisions = 0, capped = 0;
  double think = 0;
  for (int k = 0; k < games; k++) {
    int seat_lv[4];
    for (int i = 0; i < n; i++) seat_lv[i] = lv[(i + k) % n]; /* seat i plays level slot (i + k) % n */
    sp_state s;
    sp_init(&s, n, map, seed0 + (uint64_t)k);
    cw_rng chance, rnd;
    cw_rng_seed(&chance, bk_seed_mix(seed0 + (uint64_t)k, 0x5eed));
    cw_rng_seed(&rnd, bk_seed_mix(seed0 + (uint64_t)k, 0x7a7d));
    int guard = 0;
    while (!sp_terminal(&s, NULL)) {
      if (++guard > 20000) { fprintf(stderr, "game %d does not end\n", k); return 1; }
      if (sp_turn(&s, NULL) == BK_CHANCE) {
        bk_settle(&g, &s, &chance, NULL);
        continue;
      }
      int who = sp_turn(&s, NULL);
      bk_move mv[BK_MAX_MOVES];
      int nm = sp_moves(&s, mv, BK_MAX_MOVES, NULL);
      if (nm <= 0) { fprintf(stderr, "game %d: no moves at phase %d\n", k, s.phase); return 1; }
      bk_move m;
      if (seat_lv[who] < 0) m = mv[cw_rng_int(&rnd, 0, nm - 1)];
      else {
        cw_search_options o;
        sp_cpu_options(seat_lv[who], bk_seed_mix(seed0 + (uint64_t)k, (uint64_t)decisions), &o);
        cw_search *sr = cw_search_new(&plan[seat_lv[who]], &o);
        double t0 = now_ms();
        if (!sr || !cw_search_run(sr, &s, &m)) { fprintf(stderr, "game %d: no search answer\n", k); return 1; }
        if (getenv("SP_BENCH_ROOT")) {
          cw_search_root_move rm[64];
          int nr = cw_search_root_moves(sr, rm, 64);
          for (int i = 0; i < nr; i++) { char l3[96]; sp_label(&s, rm[i].move, l3, sizeof l3, NULL); sp_state c2 = s; sp_apply(&c2, rm[i].move, NULL); float e2[4]; plan[2].evaluate(&c2, e2, plan[2].user); printf("    root %-32s %.3f x%d  then term %d eval %.1f %.1f\n", l3, rm[i].value, rm[i].visits, plan[2].terminal(&c2, NULL), e2[0], e2[1]); }
          printf("    hand:"); for (int t = 0; t < SP_NCARDS; t++) for (int c = 0; c < s.zone[who][Z_HAND][t]; c++) printf(" %s", SP_CARDS[t].name); float sc[4]; sp_evaluate(&s, sc, NULL); printf("  eval %.1f %.1f  tray %d deck %d disc %d\n", sc[0], sc[1], sp_count(&s, who, Z_TRAY), sp_count(&s, who, Z_DECK), sp_count(&s, who, Z_DISC));
          printf("    owned:"); for (int t = 0; t < SP_NCARDS; t++) { int c = s.zone[who][Z_DECK][t] + s.zone[who][Z_DISC][t] + s.zone[who][Z_TRAY][t]; if (c) printf(" %dx%s", c, SP_CARDS[t].name); } printf("\n");
        }
        if (getenv("SP_BENCH_STATS")) {
          cw_search_stats st;
          cw_search_get_stats(sr, &st);
          printf("  stats: nodes %lld iterations %lld root %d tree %d best %.3f\n", (long long)st.nodes, (long long)st.iterations, st.root_moves, st.tree_nodes, st.best_value);
        }
        think += now_ms() - t0;
        cw_search_free(sr);
        decisions++;
      }
      if (!bk_is_legal(&g, &s, m)) { fprintf(stderr, "game %d: an illegal move\n", k); return 1; }
      if (getenv("SP_BENCH_MOVES") && (!getenv("SP_BENCH_ONLY") || atoi(getenv("SP_BENCH_ONLY")) == k)) {
        char lab[96];
        sp_label(&s, m, lab, sizeof lab, NULL);
        if (getenv("SP_BENCH_MOVES")[0] == 0x32) for (int i = 0; i < nm; i++) { char l2[96]; sp_label(&s, mv[i], l2, sizeof l2, NULL); printf("      [%s]\n", l2); }
        printf("r%d p%d at %d (togo %d, turns %.1f) hand %d: %s\n", s.round, who, s.pos[who], sp_goal_distance(&s, who), sp_turns_left(&s, who), sp_count(&s, who, Z_HAND), lab);
      }
      sp_apply(&s, m, NULL);
    }
    if (s.winner < 0 || s.winner >= n) { fprintf(stderr, "game %d: no winner\n", k); return 1; }
    rounds += s.round + 1;
    capped += s.reason == 1;
    seat_wins[s.winner]++;
    wins[(s.winner + k) % n]++;
    if (getenv("SP_BENCH_TRACE")) printf("game %d: winner seat %d (level %d), %d rounds\n", k, s.winner, seat_lv[s.winner], s.round + 1);
  }
  printf("map %d, %d games, %d seats:", map, games, n);
  for (int i = 0; i < n; i++) printf(" slot %d level %c won %d;", i, lv[i] < 0 ? 'r' : '0' + lv[i], wins[i]);
  printf(" by seat");
  for (int i = 0; i < n; i++) printf(" %d", seat_wins[i]);
  printf("; rounds %.1f avg, %d capped; %.1f ms a decision\n", (double)rounds / games, capped, decisions ? think / decisions : 0);
  return 0;
}
